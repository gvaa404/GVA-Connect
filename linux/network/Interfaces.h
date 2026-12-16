#pragma once

#include <QHostAddress>
#include <QStringList>

struct Interface {
    QString name;
    QHostAddress address;
    int prefix;
    QString display() const;
};
QList<Interface> interfaces();
bool localAddress(const QHostAddress &ip);
