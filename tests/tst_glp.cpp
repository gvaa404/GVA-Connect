#include "network/Link.h"
#include "network/Discovery.h"
#include <QtTest>

using namespace Glp;

class GlpTest : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    Identity one, two;
private slots:
    void initTestCase() {
        QVERIFY(tmp.isValid());
        one = Identity::load(tmp.filePath("one"));
        two = Identity::load(tmp.filePath("two"));
        QVERIFY(one.valid());
        QVERIFY(Identity::selfSigned(one.certificate));
        QVERIFY(two.valid());
    }
    void identity() {
        QVERIFY(one.fingerprint() != two.fingerprint());
        QCOMPARE(Identity::load(tmp.filePath("one")).fingerprint(), one.fingerprint());
        auto path = tmp.filePath("one/identity.pem");
        auto mode = QFile::permissions(path);
        QVERIFY(!(mode & (QFile::ReadOther | QFile::ReadGroup | QFile::WriteGroup | QFile::WriteOther)));
        QVERIFY(QFile::setPermissions(path, mode | QFile::ReadGroup));
        QVERIFY(!Identity::load(tmp.filePath("one")).valid());
        QVERIFY(QFile::setPermissions(path, mode));
    }
    void trust() {
        Trust trust(tmp.filePath("one"));
        auto id = two.fingerprint();
        QVERIFY(!trust.setGrants(id, {"Clipboard"}));
        QVERIFY(trust.remember(id, "peer"));
        QVERIFY(trust.grants(id).isEmpty());
        QVERIFY(!trust.setGrants(id, {"Shell"}));
        QVERIFY(trust.setGrants(id, {"Clipboard"}));
        QCOMPARE(Trust(tmp.filePath("one")).grants(id), QStringList{"Clipboard"});
        QVERIFY(trust.forget(id));
        QVERIFY(trust.grants(id).isEmpty());
        QVERIFY(!trust.ids().contains(id));
    }
    void vectors() {
        QFile file(QFINDTESTDATA("../shared/test-vectors/control.json"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto cases = QJsonDocument::fromJson(file.readAll()).array();
        QVERIFY(cases.size() >= 6);
        for (const QJsonValue entry : cases) {
            auto bytes = QByteArray::fromHex(entry["wire"].toString().toLatin1());
            Decoder decoder;
            QList<QJsonObject> messages;
            const bool valid = entry["decoded"].isObject();
            QCOMPARE(decoder.append(bytes, messages), valid);
            if (valid) {
                QCOMPARE(messages.first(), entry["decoded"].toObject());
                const auto message = messages.first();
                QCOMPARE(frame(message["type"].toString(), message["request_id"].toString(),
                               message["payload"].toObject()), bytes);
            }
        }
    }
    void stream() {
        Decoder decoder;
        auto frame1 = frame("PING", "1");
        QList<QJsonObject> messages;
        for (auto c : frame1.left(frame1.size() - 1)) {
            QVERIFY(decoder.append(QByteArray(1, c), messages));
            QVERIFY(messages.isEmpty());
        }
        QVERIFY(decoder.append(frame1.right(1) + frame("PONG", "1"), messages));
        QCOMPARE(messages.size(), 2);
        QVERIFY(frame("PAIR", "id", {{"name", QString(limit, 'a')}}).isEmpty());
    }
    void invitation() {
        Invitation input{QHostAddress::LocalHost, 45820, one.fingerprint(), randomToken()};
        QVERIFY(Invitation::parse(input.encode()).valid());
        input.address = QHostAddress::Any;
        QVERIFY(!Invitation::parse(input.encode()).valid());
        QVERIFY(!reachable(QHostAddress("203.0.113.8")));
        QVERIFY(!Invitation::parse("GLP1|invalid").valid());
        QVERIFY(!validName("peer\nbad"));
    }
    void discovery() {
        auto found = Endpoint::avahi("=;wlan0;IPv4;id;_gva-connect._tcp;local;host.local;192.168.1.2;45820;v=1");
        QVERIFY(found.valid());
        QCOMPARE(found.port, 45820);
        QVERIFY(!Endpoint::avahi("=;eth0;IPv4;other;_other._tcp;local;name.local;192.168.1.2;80;").valid());
        QVERIFY(!Endpoint::avahi("malformed").valid());
        QVERIFY(!Endpoint::broadcast(QHostAddress("203.0.113.8"), "GLP1|45820").valid());
        QVERIFY(!Endpoint::broadcast(found.address, "GLP1|45820extra").valid());
        QVERIFY(Endpoint::broadcast(found.address, "GLP1|45820").valid());
    }
    void pairing() {
        Link host(one, "Desktop"), client(two, "Second desktop");
        QSignalSpy approval(&host, &Link::approvalNeeded), pong(&client, &Link::latency);
        QSignalSpy lost(&host, &Link::ended);
        auto invitation = host.host(QHostAddress::LocalHost, 0);
        QVERIFY2(invitation.valid(), qPrintable(host.errorString()));
        client.join(invitation);
        QTRY_COMPARE(approval.count(), 1);
        QVERIFY(!host.online() && !client.online());
        QCOMPARE(host.peerId(), two.fingerprint());
        host.confirm(true);
        QTRY_COMPARE(pong.count(), 1);
        QVERIFY(host.online() && client.online());
        QCOMPARE(client.peerId(), one.fingerprint());
        client.stop();
        QTRY_COMPARE(lost.count(), 1);
        QVERIFY(!host.online());
    }
    void reconnect() {
        Link host(one, "Desktop"), client(two, "Second desktop");
        auto invitation = host.host(QHostAddress::LocalHost, 0, two.fingerprint());
        QVERIFY(invitation.token.isEmpty());
        QSignalSpy pong(&client, &Link::latency);
        client.join(invitation);
        QTRY_COMPARE(pong.count(), 1);
        QVERIFY(host.online());
    }
    void refused_data() {
        QTest::addColumn<QString>("reason");
        for (const auto *reason : {"pin", "token", "replay", "rejected", "foreign", "same-id", "untrusted-auth"})
            QTest::newRow(reason) << QString(reason);
    }
    void refused() {
        QFETCH(QString, reason);
        Link host(one, "Desktop"), client(reason == "same-id" ? one : two, "Requester");
        QSignalSpy approval(&host, &Link::approvalNeeded), ended(&client, &Link::ended);
        QSignalSpy success(&host, &Link::authenticated);
        auto invitation = host.host(QHostAddress::LocalHost, 0, reason == "foreign" ? randomToken() : QString());
        QVERIFY(invitation.port);
        if (reason == "pin") invitation.pin = randomToken();
        if (reason == "token") invitation.token = randomToken();
        if (reason == "untrusted-auth") invitation.token.clear();
        if (reason == "replay") {
            Link prior(one, "Desktop");
            auto old = prior.host(QHostAddress::LocalHost, 0);
            prior.stop();
            invitation.token = old.token;
        }
        connect(&host, &Link::approvalNeeded, &host, [&] { host.confirm(false); });
        client.join(invitation);
        QTRY_COMPARE(ended.size(), 1);
        QCOMPARE(success.size(), 0);
        QCOMPARE(approval.size(), reason == "rejected" ? 1 : 0);
    }
    void unauthorized_data() {
        QTest::addColumn<bool>("paired");
        QTest::newRow("file-list-before-auth") << false;
        QTest::newRow("repeated-heartbeat-after-auth") << true;
    }
    void unauthorized() {
        QFETCH(bool, paired);
        Link host(one, "Desktop");
        auto invite = host.host(QHostAddress::LocalHost, 0);
        QVERIFY(invite.valid());
        QSignalSpy approval(&host, &Link::approvalNeeded), ended(&host, &Link::ended);
        QSslSocket client;
        client.setProtocol(QSsl::TlsV1_3);
        client.setLocalCertificate(two.certificate);
        client.setPrivateKey(two.key);
        client.ignoreSslErrors({QSslError(QSslError::SelfSignedCertificate, one.certificate)});
        client.connectToHostEncrypted(invite.address.toString(), invite.port, "gva-connect.local");
        QTRY_VERIFY(client.isEncrypted());
        QCOMPARE(client.peerCertificate(), one.certificate);
        if (paired) {
            const auto id = randomToken();
            client.write(frame("PAIR", id, {{"name", "Peer"}, {"token", invite.token},
                                           {"capabilities", QJsonArray{"heartbeat"}}}));
            QTRY_COMPARE(approval.size(), 1);
            host.confirm(true);
            QTRY_VERIFY(client.bytesAvailable() > 0);
            client.readAll();
            client.write(frame("ACK", id) + frame("PING", "1"));
            QTRY_VERIFY(host.online());
            QTRY_VERIFY(client.bytesAvailable() > 0);
            client.write(frame("PING", "1"));
        } else {
            client.write(frame("FILE_LIST", randomToken()));
        }
        QTRY_COMPARE(ended.size(), 1);
        QVERIFY(!host.online());
        QCOMPARE(approval.size(), paired ? 1 : 0);
    }
    void externalPeer() {
        Link host(one, "Desktop");
        auto invitation = host.host(QHostAddress::LocalHost, 0);
        QVERIFY(invitation.valid());
        QProcess peer;
        peer.start(QCoreApplication::applicationDirPath() + "/gva-test-peer", QStringList{});
        QVERIFY(peer.waitForStarted());
        peer.write(invitation.encode().toUtf8() + '\n');
        peer.closeWriteChannel();
        QSignalSpy approval(&host, &Link::approvalNeeded);
        QTRY_COMPARE(approval.size(), 1);
        QTRY_VERIFY(peer.bytesAvailable() > 0);
        QVERIFY(peer.readAllStandardOutput().contains(host.peerId().toLatin1()));
        host.confirm(true);
        QTRY_COMPARE(peer.state(), QProcess::NotRunning);
        QCOMPARE(peer.exitCode(), 0);
        QVERIFY(peer.readAllStandardOutput().contains("Authenticated TLS 1.3 GLP heartbeat"));
    }
};
QTEST_GUILESS_MAIN(GlpTest)
#include "tst_glp.moc"
