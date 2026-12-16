#include "Discovery.h"
#include "Interfaces.h"
#include "Protocol.h"
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QNetworkProxy>

namespace Glp {
bool Endpoint::valid() const {
    return port >= 1024 && localAddress(address) && !address.isLoopback();
}

Endpoint Endpoint::avahi(const QByteArray &line) {
    if (line.size() > 2048) return {};
    const auto columns = line.split(';');
    if (columns.size() < 9 || columns[0] != "=" || columns[4] != "_gva-connect._tcp" ||
        columns[5] != "local") return {};
    return {QHostAddress(QString::fromLatin1(columns[7])), columns[8].trimmed().toUShort()};
}

Endpoint Endpoint::broadcast(const QHostAddress &source, const QByteArray &data) {
    if (data.size() > 10 || !data.startsWith("GLP1|")) return {};
    auto port = data.mid(5).toUShort();
    if (data.mid(5) != QByteArray::number(port)) return {};
    return {source, port};
}

namespace {
QNetworkAddressEntry entryFor(const QHostAddress &address) {
    for (const auto &iface : QNetworkInterface::allInterfaces())
        for (const auto &entry : iface.addressEntries())
            if (entry.ip() == address) return entry;
    return {};
}
}

Discovery::Discovery(QObject *parent) : QObject(parent) {
    avahi.setStandardErrorFile(QProcess::nullDevice());
    udp.setProxy(QNetworkProxy::NoProxy);
    connect(&avahi, &QProcess::errorOccurred, this, [this](auto error) {
        if (error == QProcess::FailedToStart)
            emit unavailable("Avahi tools unavailable. Use private invitation text or a trusted IP.");
    });
    connect(&avahi, &QProcess::finished, this, [this](int code) {
        if (code && timer.isActive()) emit unavailable("Avahi unavailable. Check the local discovery service.");
    });
    connect(&avahi, &QProcess::readyReadStandardOutput, this, [this] {
        const auto chunk = avahi.readAllStandardOutput();
        if (!scanning) return;
        buffer += chunk;
        if (buffer.size() > 65536) { buffer.clear(); return; }
        for (int pos; (pos = buffer.indexOf('\n')) != -1;) {
            consider(Endpoint::avahi(buffer.left(pos)));
            buffer.remove(0, pos + 1);
        }
    });
    connect(&udp, &QUdpSocket::readyRead, this, [this] {
        while (scanning && udp.hasPendingDatagrams()) {
            const auto packet = udp.receiveDatagram(16);
            consider(Endpoint::broadcast(packet.senderAddress(), packet.data()));
        }
    });
}

Discovery::~Discovery() { stop(); }

void Discovery::stop() {
    scanning = false;
    timer.stop();
    udp.close();
    if (avahi.state() != QProcess::NotRunning) avahi.terminate();
}

void Discovery::consider(const Endpoint &endpoint) {
    if (!endpoint.valid() || endpoint.address == local || prefix <= 0 ||
        !endpoint.address.isInSubnet(local, prefix) || seen.size() >= 32) return;
    const auto key = endpoint.address.toString() + "|" + QString::number(endpoint.port);
    if (seen.contains(key)) return;
    seen.insert(key);
    emit found(endpoint.address, endpoint.port);
}

void Discovery::publish(const QHostAddress &address, quint16 port, quint16 discoveryPort) {
    if (address.isLoopback() || !reachable(address)) return;
    auto entry = entryFor(address);
    if (entry.ip().isNull()) return;
    const auto service = "GVA-" + randomToken().left(12);
    avahi.start("avahi-publish-service", {service, "_gva-connect._tcp", QString::number(port), "v=1"});
    broadcast = entry.broadcast();
    if (broadcast.isNull() || !localAddress(broadcast) || entry.prefixLength() >= 31 ||
        !udp.bind(address, 0)) return;
    auto announce = [this, port, discoveryPort] {
        udp.writeDatagram("GLP1|" + QByteArray::number(port), broadcast, discoveryPort);
    };
    announce();
    connect(&timer, &QTimer::timeout, this, announce);
    timer.start(3000);
}

void Discovery::browse(const QHostAddress &address, quint16 discoveryPort) {
    if (address.isLoopback() || !reachable(address)) return emit finished();
    auto entry = entryFor(address);
    local = address;
    prefix = entry.prefixLength();
    scanning = true;
    avahi.start("avahi-browse", {"-rtplk", "_gva-connect._tcp"});
    broadcast = entry.broadcast();
    if (!broadcast.isNull() && localAddress(broadcast) && prefix < 31 &&
        !udp.bind(broadcast, discoveryPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
        emit unavailable("UDP discovery unavailable. Try a private invitation or a trusted IP.");
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, this, [this] {
        stop();
        emit finished();
    });
    timer.start(5500);
}
}
