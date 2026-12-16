#include "Interfaces.h"
#include <QNetworkInterface>

QString Interface::display() const { return name + "   ·   " + address.toString(); }

bool localAddress(const QHostAddress &ip) {
    if (ip.isLoopback()) return true;
    static const QStringList ranges{"10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16",
                                    "169.254.0.0/16", "fc00::/7"};
    for (const auto &range : ranges)
        if (ip.isInSubnet(QHostAddress::parseSubnet(range))) return true;
    return false;
}

QList<Interface> interfaces() {
    QList<Interface> result;
    for (const auto &iface : QNetworkInterface::allInterfaces()) {
        if (!iface.flags().testFlag(QNetworkInterface::IsUp) ||
            !iface.flags().testFlag(QNetworkInterface::IsRunning) ||
            iface.flags().testFlag(QNetworkInterface::IsLoopBack)) continue;
        for (const auto &entry : iface.addressEntries()) {
            if (localAddress(entry.ip()) && entry.prefixLength() > 0)
                result.append({iface.humanReadableName(), entry.ip(), entry.prefixLength()});
        }
    }
    return result;
}
