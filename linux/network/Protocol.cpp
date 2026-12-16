#include "Protocol.h"
#include "Interfaces.h"
#include <QJsonDocument>
#include <QRegularExpression>
#include <QtEndian>
#include <openssl/rand.h>

namespace Glp {
QString randomToken() {
    unsigned char data[32];
    if (RAND_bytes(data, sizeof(data)) != 1) return {};
    return QString::fromLatin1(QByteArray(reinterpret_cast<char *>(data), sizeof(data)).toHex());
}

bool validName(const QString &value) {
    static const QRegularExpression pattern(R"(\A[^<>\p{C}]{1,48}\z)");
    return pattern.match(value).hasMatch() && value == value.trimmed();
}

bool validPin(const QString &value) {
    static const QRegularExpression pattern(R"(\A[a-f0-9]{64}\z)");
    return pattern.match(value).hasMatch();
}

bool reachable(const QHostAddress &address) {
    if (!localAddress(address)) return false;
    if (address.isLoopback()) return true;
    for (const auto &entry : interfaces())
        if (address.isInSubnet(entry.address, entry.prefix)) return true;
    return false;
}

QString Invitation::encode() const {
    return QString("GLP1|%1|%2|%3|%4").arg(address.toString(), QString::number(port), pin, token);
}

Invitation Invitation::parse(const QString &data) {
    if (data.size() > 240) return {};
    const auto fields = data.split('|');
    if (fields.size() != 5 || fields[0] != "GLP1") return {};
    Invitation invite{QHostAddress(fields[1]), fields[2].toUShort(), fields[3], fields[4]};
    return invite.valid() && invite.encode() == data ? invite : Invitation{};
}

bool Invitation::valid() const {
    return localAddress(address) && port >= 1024 && validPin(pin) && validPin(token);
}

QByteArray frame(QString type, QString id, QJsonObject payload) {
    QJsonObject message{{"version", 1}, {"type", type}, {"request_id", id}, {"payload", payload}};
    auto bytes = QJsonDocument(message).toJson(QJsonDocument::Compact);
    if (bytes.size() > limit) return {};
    quint32 length = qToBigEndian(quint32(bytes.size()));
    return QByteArray(reinterpret_cast<char *>(&length), 4) + bytes;
}

QByteArray blockFrame(bool upload, quint64 number, qint64 offset, const QByteArray &data) {
    if (!number || offset < 0 || data.isEmpty() || data.size() > blockSize) return {};
    QByteArray header(21, Qt::Uninitialized);
    qToBigEndian<quint32>(0x80000000U | quint32(17 + data.size()), header.data());
    header[4] = upload ? 'U' : 'D';
    qToBigEndian(number, header.data() + 5);
    qToBigEndian(quint64(offset), header.data() + 13);
    return header + data;
}

bool Decoder::append(QByteArray bytes, QList<QJsonObject> &messages) {
    QList<Record> records;
    if (!receive(std::move(bytes), records)) return false;
    for (const auto &record : records) {
        if (!record.data.isEmpty()) return false;
        messages.append(record.message);
    }
    return true;
}

bool Decoder::receive(QByteArray bytes, QList<Record> &messages) {
    if (bytes.size() > limit + 4) return false;
    pending += bytes;
    static const QRegularExpression op(R"(\A[A-Z][A-Z_]{0,31}\z)");
    static const QRegularExpression request(R"(\A[0-9a-zA-Z_-]{1,64}\z)");
    while (pending.size() >= 4) {
        const auto header = qFromBigEndian<quint32>(pending.constData());
        const auto length = header & 0x7fffffffU;
        const bool binary = (header >> 31) != 0;
        if (messages.size() >= 32 || (binary && (length <= 17 || length > blockSize + 17))) return false;
        if (!length || length > limit) return false;
        if (pending.size() < length + 4) break;
        const auto data = pending.mid(4, length);
        pending.remove(0, length + 4);
        if (binary) {
            const auto id = qFromBigEndian<quint64>(data.constData() + 1);
            const auto offset = qFromBigEndian<qint64>(data.constData() + 9);
            if (!id || offset < 0 || (data[0] != 'U' && data[0] != 'D')) return false;
            QJsonObject message{{"version", 1}, {"type", data[0] == 'U' ? "FILE_PUT" : "FILE_BLOCK"},
                                {"request_id", "f" + QString::number(id)},
                                {"payload", QJsonObject{{"offset", QString::number(offset)}}}};
            messages.append(Record{message, data.mid(17)});
            continue;
        }
        auto object = QJsonDocument::fromJson(data).object();
        if (object.size() != 4 || object.value("version").toInt() != 1 ||
            !object.value("payload").isObject() ||
            !op.match(object.value("type").toString()).hasMatch() ||
            !request.match(object.value("request_id").toString()).hasMatch()) return false;
        if (object["type"] == "FILE_PUT" || object["type"] == "FILE_BLOCK") return false;
        messages.append(Record{object, {}});
    }
    return true;
}
}
