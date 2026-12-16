#include "Link.h"
#include <QJsonArray>
#include <QNetworkProxy>
#include <QSslConfiguration>
#include <openssl/crypto.h>
#include <unistd.h>

namespace Glp {
namespace {
QJsonObject greeting(const QString &name, bool files, bool remote = false) {
    QJsonArray caps{"heartbeat"};
    if (files) caps.append("files-v1");
    if (remote) caps.append("remote-v1");
    return {{"name", name}, {"capabilities", caps}};
}

bool validGreeting(const QJsonObject &payload) {
    return payload.size() == 2 && validName(payload["name"].toString()) &&
           (payload["capabilities"].toArray() == QJsonArray{"heartbeat"} ||
            payload["capabilities"].toArray() == QJsonArray{"heartbeat", "files-v1"} ||
            payload["capabilities"].toArray() == QJsonArray{"heartbeat", "files-v1", "remote-v1"});
}
}

Link::Link(Identity identity, QString name, QObject *parent)
    : QTcpServer(parent), local(std::move(identity)), name(std::move(name)) {
    setProxy(QNetworkProxy::NoProxy);
    deadline.setSingleShot(true);
    connect(&deadline, &QTimer::timeout, this, [this] {
        fail(online() ? "Heartbeat timed out. Check the hotspot and reconnect."
                      : "Session timed out. Check the network and try again.");
    });
    connect(&heartbeat, &QTimer::timeout, this, &Link::ping);
}

Link::~Link() {
    socket.disconnect(this);
    socket.abort();
}

bool Link::online() const { return state == State::Online; }
QString Link::peerAddress() const { return socket.peerAddress().toString(); }

Invitation Link::host(QHostAddress address, quint16 port, QString trustedPeer) {
    if (state != State::Idle) return {};
    if (!local.valid() || !validName(name) || !reachable(address) ||
        (!trustedPeer.isEmpty() && !validPin(trustedPeer)) || (port && port < 1024)) {
        fail("Check the local identity, device name, address and port.");
        return {};
    }
    server = true;
    pin = trustedPeer;
    if (pin.isEmpty()) token = randomToken();
    if ((pin.isEmpty() && token.isEmpty()) || !listen(address, port)) {
        fail("Cannot start a local listener. Check the selected address and port.");
        return {};
    }
    state = State::Listening;
    deadline.start(120000);
    return {address, serverPort(), local.fingerprint(), token};
}

void Link::incomingConnection(qintptr descriptor) {
    if (state != State::Listening) {
        ::close(descriptor);
        return;
    }
    close();
    if (!socket.setSocketDescriptor(descriptor) || !reachable(socket.peerAddress()) ||
        socket.peerAddress().isLoopback() != socket.localAddress().isLoopback())
        return fail("Rejected a connection outside the local network.");
    prepare();
    socket.startServerEncryption();
}

void Link::join(const Invitation &invitation) {
    if (state != State::Idle) return;
    if (!local.valid() || !validName(name) || !reachable(invitation.address) ||
        invitation.port < 1024 || !validPin(invitation.pin) ||
        (!invitation.token.isEmpty() && !invitation.valid()))
        return fail("Invalid invitation or unreachable local network.");
    pin = invitation.pin;
    token = invitation.token;
    prepare();
    socket.connectToHostEncrypted(invitation.address.toString(), invitation.port, "gva-connect.local");
}

void Link::prepare() {
    state = State::Handshake;
    deadline.start(10000);
    socket.setProxy(QNetworkProxy::NoProxy);
    socket.setReadBufferSize(limit + 4);
    auto config = QSslConfiguration::defaultConfiguration();
    config.setLocalCertificate(local.certificate);
    config.setPrivateKey(local.key);
    config.setProtocol(QSsl::TlsV1_3);
    config.setPeerVerifyMode(QSslSocket::VerifyPeer);
    config.setPeerVerifyDepth(1);
    config.setSslOption(QSsl::SslOptionDisableSessionTickets, true);
    config.setSslOption(QSsl::SslOptionDisableSessionSharing, true);
    socket.setSslConfiguration(config);
    connect(&socket, &QSslSocket::sslErrors, this, [this](const QList<QSslError> &errors) {
        // A self-signed leaf is expected. All other TLS validation errors remain fatal.
        const auto cert = socket.peerCertificate();
        if (cert.isNull() || (!pin.isEmpty() && Identity::fingerprint(cert) != pin)) return;
        for (const auto &error : errors)
            if (error.error() != QSslError::SelfSignedCertificate || error.certificate() != cert) return;
        socket.ignoreSslErrors(errors);
    });
    connect(&socket, &QSslSocket::encrypted, this, &Link::encrypted);
    connect(&socket, &QSslSocket::readyRead, this, &Link::read);
    connect(&socket, &QSslSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
        if (error == QAbstractSocket::SslHandshakeFailedError)
            fail("TLS authentication failed. Verify the certificate fingerprint and both clocks.");
        else if (error == QAbstractSocket::ConnectionRefusedError)
            fail("Connection refused. Check that the invitation is still open.");
        else fail("Connection lost. Check the address, network and firewall.");
    });
    connect(&socket, &QSslSocket::disconnected, this, [this] { fail("The other device disconnected."); });
}

void Link::encrypted() {
    auto cert = socket.peerCertificate();
    peer = Identity::fingerprint(cert);
    if (state != State::Handshake || !socket.isEncrypted() || cert.isNull() ||
        socket.sessionProtocol() != QSsl::TlsV1_3 || !Identity::selfSigned(cert) ||
        peer == local.fingerprint() || (!pin.isEmpty() && peer != pin))
        return fail("Certificate fingerprint mismatch or invalid device identity.");
    socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
    state = State::Greeting;
    if (server) return;
    requestId = randomToken();
    auto payload = greeting(name, filesOffered);
    bool pairing = !token.isEmpty();
    if (pairing) payload.insert("token", token);
    token.clear();
    if (requestId.isEmpty() || !send(pairing ? "PAIR" : "AUTH", requestId, payload))
        return fail("Cannot send an authenticated greeting.");
    deadline.start(65000);
}

bool Link::send(const QString &type, const QString &id, const QJsonObject &payload) {
    return writeFrame(frame(type, id, payload));
}

void Link::enableFiles() {
    if (state == State::Idle) filesOffered = true;
}

void Link::enableRemote() {
    if (state == State::Idle) remoteEnabled = true;
}

bool Link::grantRemote(const QStringList &actions) {
    if (!supportsRemote() || !RemoteAction::validGrant(actions)) return false;
    allowed = actions;
    if (!send("REMOTE_STATE", "g" + QString::number(++grantId),
              {{"actions", QJsonArray::fromStringList(actions)}})) {
        fail("Could not update remote control. Session closed.");
        return false;
    }
    if (allowed.isEmpty()) emit remoteStopped();
    return true;
}

bool Link::sendFile(QString type, quint64 number, QJsonObject payload, QByteArray data) {
    if (!supportsFiles() || !number || !type.startsWith("FILE_")) return false;
    if (type == "FILE_PUT" || type == "FILE_BLOCK") {
        bool ok = false;
        const auto offset = payload["offset"].toString().toLongLong(&ok);
        return ok && writeFrame(blockFrame(type == "FILE_PUT", number, offset, data));
    }
    return data.isEmpty() && send(type, "f" + QString::number(number), payload);
}

bool Link::writeFrame(const QByteArray &bytes) {
    return !bytes.isEmpty() && socket.isEncrypted() &&
           socket.bytesToWrite() + socket.encryptedBytesToWrite() < 3 * limit &&
           socket.write(bytes) == bytes.size();
}

void Link::read() {
    if (state == State::Ended) return;
    if (!socket.isEncrypted()) return fail("TLS is required.");
    // One TLS notification can include the end of a block and a heartbeat.
    // Drain decrypted bytes in bounded batches without starving the event loop.
    for (int i = 0; i < 4 && socket.bytesAvailable() > 0; ++i) {
        QList<Record> messages;
        if (!decoder.receive(socket.read(limit + 4), messages))
            return fail("Invalid GLP frame or incompatible version.");
        for (const auto &message : messages) {
            if (!receive(message)) return fail("Unexpected GLP message or authentication failed.");
            if (state == State::Ended) return;
        }
    }
    if (socket.bytesAvailable() > 0) QTimer::singleShot(0, this, &Link::read);
}

bool Link::receive(const Record &record) {
    const auto &message = record.message;
    if (!rateWindow.isValid() || rateWindow.elapsed() >= 1000) {
        rateWindow.start();
        framesInWindow = fileFrames = remoteFrames = 0;
    }
    const auto type = message["type"].toString();
    const auto id = message["request_id"].toString();
    auto payload = message["payload"].toObject();
    if (supportsRemote() && type == "REMOTE_ACTION") {
        RemoteAction command;
        if (++remoteFrames > 96 || id != "a" + QString::number(++actionId) ||
            !RemoteAction::parse(payload, command)) return false;
        // A frame can already be in flight when the desktop revokes access.
        if (!remoteActive() || payload["grant"] != "g" + QString::number(grantId)) return true;
        if (command.op == "stop") return grantRemote({});
        if (allowed.contains(command.op)) emit remoteAction(command);
        return true;
    }
    if (supportsFiles() && type.startsWith("FILE_")) {
        const auto number = id.mid(1).toULongLong();
        if (!number || id != "f" + QString::number(number) || ++fileFrames > 8192) return false;
        emit fileMessage(type, number, payload, record.data);
        return true;
    }
    if (++framesInWindow > 16) return false;
    if (state == State::Greeting) {
        const bool requested = payload["capabilities"].toArray().contains("files-v1");
        const bool controls = payload["capabilities"].toArray().contains("remote-v1");
        if (controls && !server) return false;
        remoteNegotiated = controls && remoteEnabled && filesOffered;
        if (!server && requested && !filesOffered) return false;
        filesNegotiated = filesOffered && requested;
        if (server) {
            if (!validPin(id)) return false;
            if (pin.isEmpty()) {
                const auto supplied = payload.take("token").toString();
                if (type != "PAIR" || !validPin(supplied) || token.isEmpty() ||
                    CRYPTO_memcmp(supplied.toLatin1().constData(), token.toLatin1().constData(), 64) != 0)
                    return false;
                token.clear();
            } else if (type != "AUTH") return false;
            if (!validGreeting(payload)) return false;
            requestId = id;
            remoteName = payload["name"].toString();
            state = State::Approval;
            deadline.start(60000);
            if (pin.isEmpty()) emit approvalNeeded(remoteName, peer);
            else confirm(true);
        } else {
            if (type != "ACCEPT" || id != requestId || !validGreeting(payload)) return false;
            remoteName = payload["name"].toString();
            if (!send("ACK", id)) return false;
            ready();
        }
        return true;
    }
    if (state == State::Accepted && type == "ACK" && id == requestId && payload.isEmpty()) {
        ready();
        return true;
    }
    if (!online() || !payload.isEmpty()) return false;
    if (type == "PING" && server && id == QString::number(sequence + 1)) {
        ++sequence;
        deadline.start(25000);
        return send("PONG", id);
    }
    if (type == "PONG" && !server && awaitingPong && id == QString::number(sequence)) {
        awaitingPong = false;
        deadline.start(25000);
        emit latency(int(stopwatch.elapsed()));
        return true;
    }
    return false;
}

void Link::confirm(bool accept) {
    if (state != State::Approval) return;
    if (!accept) return fail("Pairing rejected.");
    state = State::Accepted;
    deadline.start(10000);
    if (!send("ACCEPT", requestId, greeting(name, filesNegotiated, remoteNegotiated))) fail("Failed to confirm the session.");
}

void Link::ready() {
    state = State::Online;
    deadline.start(25000);
    emit authenticated();
    if (!server && online()) {
        heartbeat.start(10000);
        ping();
    }
}

void Link::ping() {
    if (!online() || awaitingPong) return;
    awaitingPong = true;
    stopwatch.start();
    if (!send("PING", QString::number(++sequence))) fail("Heartbeat failed.");
}

void Link::stop() { fail("Disconnected"); }

void Link::fileTimeout() { fail("File request timed out. Check the shared folder and reconnect."); }

void Link::fail(QString message) {
    if (state == State::Ended) return;
    state = State::Ended;
    allowed.clear();
    deadline.stop();
    heartbeat.stop();
    close();
    token.clear();
    socket.abort();
    emit ended(message);
}
}
