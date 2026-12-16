#pragma once
#include <QHostAddress>
#include <QProcess>
#include <QTimer>
#include <QUdpSocket>
#include <QSet>

namespace Glp {
struct Endpoint {
    QHostAddress address;
    quint16 port = 0;
    static Endpoint avahi(const QByteArray &line);
    static Endpoint broadcast(const QHostAddress &source, const QByteArray &data);
    bool valid() const;
};

class Discovery : public QObject {
    Q_OBJECT
public:
    explicit Discovery(QObject *parent = nullptr);
    ~Discovery() override;
    void publish(const QHostAddress &address, quint16 port, quint16 discoveryPort);
    void browse(const QHostAddress &address, quint16 discoveryPort);
    void stop();
signals:
    void found(QHostAddress address, quint16 port);
    void finished();
    void unavailable(QString message);
private:
    void consider(const Endpoint &endpoint);
    QHostAddress local, broadcast;
    int prefix = 0;
    QProcess avahi;
    QTimer timer;
    QUdpSocket udp;
    QSet<QString> seen;
    QByteArray buffer;
    bool scanning = false;
};
}
