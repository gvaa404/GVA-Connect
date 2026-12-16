#pragma once

#include "files/Channel.h"
#include <QPointer>
#include <QTcpServer>

// Private, transient MPV adapter. Only GLP carries bytes between devices.
class Stream : public QObject {
    Q_OBJECT
public:
    explicit Stream(Files::Channel *channel);
    void start(const QString &root, const QString &path);
    void stop();
    bool active() const { return running; }
signals:
    void ready(QByteArray url, QByteArray token);
    void ended(QString error);
private:
    void accept();
    void parse(QTcpSocket *socket);
    void pump();
    void finish(QString code);
    Files::Channel *channel;
    QTcpServer server;
    struct Range {
        QPointer<QTcpSocket> socket;
        qint64 offset, end;
    };
    QList<Range> ranges;
    QByteArray resource;
    bool running = false, pending = false, closing = false;
    qint64 length = 0;
};
