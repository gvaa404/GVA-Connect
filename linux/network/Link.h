#pragma once

#include "Protocol.h"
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
    QString peerId() const { return peer; }
    QString peerName() const { return remoteName; }
    QString peerAddress() const;
    bool online() const;
signals:
    void approvalNeeded(QString name, QString fingerprint);
    void authenticated();
    void latency(int ms);
    void ended(QString reason);
private:
    enum class State { Idle, Listening, Handshake, Greeting, Approval, Accepted, Online, Ended };
    void incomingConnection(qintptr descriptor) override;
    void prepare();
    void encrypted();
    void read();
    bool receive(const QJsonObject &message);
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
    bool awaitingPong = false;
};
}
