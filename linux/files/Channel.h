#pragma once
#include "network/Link.h"
#include "Storage.h"
#include <functional>

namespace Files {
class Share;

class Channel : public QObject {
    Q_OBJECT
public:
    explicit Channel(Glp::Link *link);
    ~Channel() override;
    bool online() const;
    QString peerName() const;
    QString peerId() const;
    bool share(const QString &directory, const QStringList &permissions);
    void unshare();
    bool sharing() const { return bool(shared); }
    void confirmChange(bool accept);

    using Callback = std::function<void(Result)>;
    void request(const QString &operation, QJsonObject payload, Callback done, QByteArray data = {});
signals:
    void closed();
    void shareChanged();
    void approvalRequested(QString action, QString path, QString target);
    void approvalClosed();
    void incoming(QString path, QString mode, qint64 offset, qint64 size, QString state);
private:
    void receive(QString type, quint64 id, QJsonObject fields, QByteArray data);
    void serve(QString type, QJsonObject fields, QByteArray data);
    void respond(Result response);
    void disconnectFiles();
    Glp::Link *link;
    std::shared_ptr<Share> shared;
    quint64 outgoingId = 0, incomingId = 0;
    Callback pending;
    QTimer timeout, approvalTimeout;
    bool serving = false;
    QJsonObject change;
};
}
