#include "Stream.h"
#include <QNetworkProxy>
#include <QRegularExpression>

using namespace Files;

Stream::Stream(Channel *session) : QObject(session), channel(session) {
    server.setProxy(QNetworkProxy::NoProxy);
    server.setMaxPendingConnections(4);
    connect(&server, &QTcpServer::newConnection, this, &Stream::accept);
    connect(channel, &Channel::closed, this, [this] {
        if (running) finish("OFFLINE");
    });
}

void Stream::start(const QString &root, const QString &path) {
    if (running) return;
    running = pending = true;
    closing = false;
    channel->request("FILE_OPEN", {{"mode","stream"}, {"root",root}, {"path",path}, {"size","0"}},
                     [this](Result result) {
        pending = false;
        if (!running) return;
        if (!result.ok()) return finish(result.error);
        length = number(result.fields["size"]);
        resource = Glp::randomToken().toLatin1();
        if (closing || length <= 0 || resource.size() != 64 || !server.listen(QHostAddress::LocalHost, 0)) {
            if (!closing) length = 0;
            return stop();
        }
        const auto host = server.serverAddress().toString().toLatin1();
        emit ready("http://" + host + ":" + QByteArray::number(server.serverPort()) + "/media", resource);
    });
}

void Stream::accept() {
    while (auto *socket = server.nextPendingConnection()) {
        if (!socket->peerAddress().isLoopback() || server.findChildren<QTcpSocket *>().size() > 6) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        socket->setReadBufferSize(8192);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            ranges.removeIf([socket](const Range &range) { return range.socket == socket; });
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { parse(socket); });
        QTimer::singleShot(5000, socket, [this, socket] {
            if (!socket->property("authorized").toBool()) socket->abort();
        });
    }
}

void Stream::parse(QTcpSocket *socket) {
    auto reject = [socket] {
        socket->write("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        socket->disconnectFromHost();
    };
    if (socket->property("authorized").toBool()) return socket->abort();
    if (!running || closing || socket->bytesAvailable() >= 8192) return reject();
    if (!socket->peek(8192).contains("\r\n\r\n")) return;
    const auto lines = socket->readAll().split('\n');
    const auto start = lines.first().trimmed().split(' ');
    if (start.size() != 3 || (start[0] != "GET" && start[0] != "HEAD") || start[1] != "/media" ||
        !lines.contains("Authorization: Bearer " + resource + "\r"))
        return reject();
    qint64 first = 0, last = length - 1;
    bool range = false;
    static const QRegularExpression pattern(R"(^range:\s*bytes=([0-9]+)-([0-9]*)$)");
    for (const auto &line : lines) {
        const auto field = line.trimmed().toLower();
        if (!field.startsWith("range:")) continue;
        auto match = pattern.match(QString::fromLatin1(field));
        if (range || !match.hasMatch()) return reject();
        range = true;
        first = number(match.captured(1));
        if (!match.captured(2).isEmpty()) last = qMin(last, number(match.captured(2)));
        if (first < 0 || first > last) {
            socket->write("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */" +
                          QByteArray::number(length) + "\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            return socket->disconnectFromHost();
        }
    }
    QByteArray headers = range ? "HTTP/1.1 206 Partial Content\r\n" : "HTTP/1.1 200 OK\r\n";
    if (range) headers += "Content-Range: bytes " + QByteArray::number(first) + "-" +
                          QByteArray::number(last) + "/" + QByteArray::number(length) + "\r\n";
    headers += "Accept-Ranges: bytes\r\nContent-Type: application/octet-stream\r\nCache-Control: no-store\r\n";
    socket->write(headers + "Content-Length: " + QByteArray::number(last - first + 1) +
                  "\r\nConnection: close\r\n\r\n");
    if (start[0] == "HEAD") return socket->disconnectFromHost();
    socket->setProperty("authorized", true);
    ranges.append({socket, first, last + 1});
    connect(socket, &QTcpSocket::bytesWritten, this, &Stream::pump);
    pump();
}

void Stream::pump() {
    if (pending || closing || !running) return;
    // A seek may overlap the original request. Rotate the bounded set of
    // local readers, keeping one GLP block in flight across all of them.
    for (auto remaining = ranges.size(); remaining > 0; --remaining) {
        auto range = ranges.takeFirst();
        if (!range.socket || range.socket->state() != QAbstractSocket::ConnectedState) continue;
        if (range.socket->bytesToWrite() > 2 * Glp::blockSize) {
            ranges.append(range);
            continue;
        }
        pending = true;
        channel->request("FILE_GET", {{"offset", QString::number(range.offset)}},
                         [this, range](Result block) mutable {
            pending = false;
            if (!running) return;
            if (!block.ok()) return finish(block.error);
            if (closing) return stop();
            if (number(block.fields["offset"]) != range.offset || block.data.isEmpty() ||
                block.data.size() > length - range.offset) return stop();
            if (range.socket && range.socket->state() == QAbstractSocket::ConnectedState) {
                const auto count = qMin<qint64>(block.data.size(), range.end - range.offset);
                if (range.socket->write(block.data.constData(), count) != count) {
                    range.socket->abort();
                } else {
                    range.offset += count;
                    if (range.offset == range.end) range.socket->disconnectFromHost();
                    else ranges.append(range);
                }
            }
            pump();
        });
        return;
    }
}

void Stream::stop() {
    if (!running) return;
    closing = true;
    server.close();
    ranges.clear();
    for (auto *socket : server.findChildren<QTcpSocket *>()) socket->abort();
    if (pending) return;
    pending = true;
    channel->request("FILE_CANCEL", {}, [this](Result) { finish(length ? QString() : "IO"); });
}

void Stream::finish(QString error) {
    if (!running) return;
    running = false;
    server.close();
    for (auto *socket : server.findChildren<QTcpSocket *>()) socket->abort();
    ranges.clear();
    resource.clear();
    emit ended(error);
}
