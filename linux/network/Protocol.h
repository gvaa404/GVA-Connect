#pragma once
#include <QHostAddress>
#include <QJsonObject>

namespace Glp {
constexpr quint32 limit = 65536;
struct Invitation {
    QHostAddress address;
    quint16 port{};
    QString pin;
    QString token;
    QString encode() const;
    static Invitation parse(const QString &data);
    bool valid() const;
};
QString randomToken();
bool validName(const QString &value);
bool validPin(const QString &value);
bool reachable(const QHostAddress &address);
QByteArray frame(QString type, QString id, QJsonObject payload = {});
class Decoder {
public:
    bool append(QByteArray bytes, QList<QJsonObject> &messages);
private:
    QByteArray pending;
};
}
