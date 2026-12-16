#pragma once

#include "Protocol.h"
#include "Remote.h"
#include "security/Identity.h"
#include <QElapsedTimer>
#include <QSslSocket>
#include <QTcpServer>
#include <QTimer>

namespace Glp {
// One explicit session per object. A blocked or expired invitation cannot be reused.
class Link final : public QTcpServer {
    Q_OBJECT
public:
    Link(Identity identity, QString name, QObject *parent = nullptr);
    ~Link() override;
    Invitation host(QHostAddress address, quint16 port, QString trustedPeer = {});
    void join(const Invitation &invitation);
    void confirm(bool accept);
    void stop();
    void fileTimeout();
    QString peerId() const { return peer; }
    QString peerName() const { return remoteName; }
    QString peerAddress() const;
    bool online() const;
    void enableFiles();
    void enableRemote();
    bool supportsRemote() const { return online() && server && remoteNegotiated; }
    bool grantRemote(const QStringList &actions);
    bool remoteActive() const { return supportsRemote() && !allowed.isEmpty(); }
    bool supportsFiles() const { return online() && filesNegotiated; }
    bool sendFile(QString type, quint64 number, QJsonObject payload, QByteArray data = {});
signals:
    void approvalNeeded(QString name, QString fingerprint);
    void authenticated();
    void fileMessage(QString type, quint64 number, QJsonObject payload, QByteArray data);
    void latency(int ms);
    void remoteAction(Glp::RemoteAction command);
    void remoteStopped();
    void ended(QString reason);
private:
    enum class State { Idle, Listening, Handshake, Greeting, Approval, Accepted, Online, Ended };
    void incomingConnection(qintptr descriptor) override;
    void prepare();
    void encrypted();
    void read();
    bool receive(const Record &record);
    bool writeFrame(const QByteArray &bytes);
    bool send(const QString &type, const QString &request, const QJsonObject &payload = {});
    void ready();
    void ping();
    void fail(QString message);
    Identity local;
    QString name, peer, remoteName, pin, token, requestId;
    State state = State::Idle;
    QSslSocket socket;
    Decoder decoder;
    QTimer deadline, heartbeat;
    QElapsedTimer stopwatch;
    QElapsedTimer rateWindow;
    int framesInWindow = 0;
    quint64 sequence = 0;
    bool server = false;
    bool filesOffered = false;
    bool filesNegotiated = false;
    bool remoteEnabled = false, remoteNegotiated = false;
    QStringList allowed;
    quint64 grantId = 0, actionId = 0;
    int remoteFrames = 0;
    int fileFrames = 0;
    bool awaitingPong = false;
};
}
