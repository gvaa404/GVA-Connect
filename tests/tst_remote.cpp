#include "remote/Desktop.h"
#include "remote/Mirror.h"
#include "ui/RemotePanel.h"
#include <QCheckBox>
#include <QMessageBox>
#include <QPushButton>
#include <QtTest>

using namespace Remote;

class RemoteTest : public QObject {
    Q_OBJECT
private slots:
    void parseDevices() {
        QString message;
        auto phones = Mirror::parseDevices("List of devices attached\nusb-1 unauthorized\nusb-2 offline\n"
            "usb-3 device product:phone model:moto_g34_5G transport_id:1\n"
            "--help device model:bad\n10.1.2.3:37129 device model:Tablet\n", message);
        QCOMPARE(phones.size(), 2);
        QCOMPARE(phones.first().serial, "usb-3");
        QVERIFY(phones.first().label.contains("moto g34 5G"));
        QVERIFY(phones.last().label.contains("Wireless"));
        QVERIFY(Mirror::parseDevices("usb-1 unauthorized\n", message).isEmpty());
        QVERIFY(message.contains("approve"));
        for (auto endpoint : {"127.0.0.1:36631", "example.com:37000", "8.8.8.8:1234", "192.168.0.1:5555",
                              "192.168.1.1:12345;cmd", "192.168.0.1:65536", "192.168.0.1:80"})
            QVERIFY(!Mirror::validEndpoint(endpoint));
    }
    void scrcpyCapabilities() {
        const QByteArray v1 = " -s, --serial=serial\n -n, --no-control\n -b, --bit-rate=value\n";
        Options options;
        auto legacy = Mirror::arguments("usb-3", options, v1);
        QVERIFY(legacy.contains("--no-control") && legacy.contains("--bit-rate=6M"));
        QVERIFY(!legacy.contains("--no-audio"));
        options.input = true;
        QVERIFY(Mirror::arguments("usb-3", options, v1).isEmpty());
        const QByteArray v2 = v1 + " --no-audio\n --video-bit-rate=value\n --no-clipboard-autosync\n"
                                   " --fullscreen\n --max-size=value\n --max-fps=value\n";
        options.fullscreen = true;
        auto args = Mirror::arguments("usb-3", options, v2);
        QVERIFY(args.contains("--no-clipboard-autosync") && args.contains("--no-audio"));
        QVERIFY(args.contains("--video-bit-rate=6M") && args.contains("--max-size=1280"));
        QVERIFY(args.contains("--max-fps=30") && args.contains("--fullscreen"));
        QVERIFY(!args.contains("--no-control") && !args.contains("--bit-rate=6M"));
        QVERIFY(Mirror::arguments("--help", options, v2).isEmpty());
        options.fps = 500;
        QVERIFY(Mirror::arguments("usb-3", options, v2).isEmpty());
    }
    void inputValidation() {
        Glp::RemoteAction command;
        auto parse = [&](QJsonObject fields) {
            fields.insert("grant", "g1");
            return Glp::RemoteAction::parse(fields, command);
        };
        QVERIFY(!Glp::RemoteAction::validGrant({"move","move"}));
        QVERIFY(!Glp::RemoteAction::validGrant({"shell"}));
        for (auto id : {"", "g0", "g01", "g1\n", "a5"})
            QVERIFY(!Glp::RemoteAction::parse({{"op","left"},{"grant",id}}, command));
        QVERIFY(!parse({{"op","shell"}}));
        QVERIFY(!parse({{"op","shutdown"},{"args","unexpected"}}));
        QVERIFY(!parse({{"op","move"},{"x",512.5},{"y",1}}));
        QVERIFY(!parse({{"op","move"},{"x",0},{"y",-513}}));
        QVERIFY(!parse({{"op","text"},{"text","first\nsecond"}}));
        QVERIFY(!parse({{"op","text"},{"text",QString(257, 'a')}}));
        QVERIFY(parse({{"op","text"},{"text","Hello!"}}));
        QCOMPARE(Desktop::arguments(command),QStringList({"xdotool","type","--delay","2","--file","-"}));
        QVERIFY(parse({{"op","move"},{"x",-11},{"y",9}}));
        QCOMPARE(Desktop::arguments(command),QStringList({"xdotool","mousemove_relative","--","-11","9"}));
        for (auto op : {"suspend","shutdown","restart","lock","calculator","files"}) {
            QVERIFY(parse({{"op",op}}));
            QVERIFY(Desktop::arguments(command).isEmpty());
        }
    }
    void denyWithoutSession() {
        Mirror mirror;
        QSignalSpy status(&mirror, &Mirror::status);
        mirror.start("not-listed", Options{});
        QCOMPARE(status.size(), 1);
        QVERIFY(!mirror.active());
        Desktop desktop;
        desktop.grant({"left"});
        QVERIFY(!desktop.active());
        QTemporaryDir temp;
        Glp::Link link(Identity::load(temp.path()), "Test");
        link.enableRemote();
        QVERIFY(!link.grantRemote({"move"}));
        QVERIFY(!link.remoteActive());
    }
    void sessionConsent() {
        QTemporaryDir work;
        QVERIFY(work.isValid());
        const auto owner = Identity::load(work.filePath("owner"));
        const auto phone = Identity::load(work.filePath("phone"));
        // Expose a single installed helper without accessing a live desktop or ADB.
        QVERIFY(QFile::link("/bin/true", work.filePath("playerctl")));
        const auto previous = qgetenv("PATH");
        auto restore = qScopeGuard([previous] { qputenv("PATH", previous); });
        qputenv("PATH", work.path().toUtf8());
        RemotePanel panel;
        panel.setCurrentIndex(1);
        auto *option = panel.findChild<QCheckBox *>();
        for (auto *box : panel.findChildren<QCheckBox *>())
            if (box->text().contains("MPRIS")) option = box;
        QVERIFY(option && option->text().contains("MPRIS"));
        QPushButton *allow = nullptr;
        for (auto *button : panel.findChildren<QPushButton *>())
            if (button->accessibleName() == "Allow for this session") allow = button;
        QVERIFY(allow && !allow->isEnabled());
        for (int attempt = 0; attempt < 2; ++attempt) {
            Glp::Link host(owner, "Test host");
            host.enableFiles();
            host.enableRemote();
            auto invite = host.host(QHostAddress::LocalHost, 0, phone.fingerprint());
            QVERIFY(invite.port);
            QSslSocket client;
            client.setLocalCertificate(phone.certificate);
            client.setPrivateKey(phone.key);
            client.setProtocol(QSsl::TlsV1_3);
            client.ignoreSslErrors({QSslError(QSslError::SelfSignedCertificate, owner.certificate)});
            client.connectToHostEncrypted("127.0.0.1", invite.port, "gva-connect.local");
            QTRY_VERIFY(client.isEncrypted());
            QCOMPARE(client.peerCertificate(), owner.certificate);
            auto id = Glp::randomToken();
            client.write(Glp::frame("AUTH", id, {{"name","Phone"},
                {"capabilities",QJsonArray{"heartbeat","files-v1","remote-v1"}}}));
            QTRY_VERIFY(client.bytesAvailable() > 0);
            client.write(Glp::frame("ACK", id));
            QTRY_VERIFY(host.supportsRemote());
            panel.desktop.attach(&host);
            QVERIFY(!panel.desktop.active() && !option->isChecked());
            option->click();
            allow->click();
            auto *dialog = panel.findChild<QMessageBox *>();
            QVERIFY(dialog && dialog->isVisible());
            QCOMPARE(dialog->defaultButton(), dialog->button(QMessageBox::No));
            if (!attempt) {
                host.stop();
                QVERIFY(!dialog->isVisible());
                QTRY_VERIFY(!panel.findChild<QMessageBox *>());
                continue;
            }
            dialog->button(QMessageBox::Yes)->click();
            QVERIFY(panel.desktop.active());
            QVERIFY(QMetaObject::invokeMethod(&panel.desktop, "lockChanged", Q_ARG(bool, true)));
            QVERIFY(!panel.desktop.active());
            host.stop();
            QVERIFY(!allow->isEnabled());
        }
    }
    void viewOnlyLifecycle() {
        QTemporaryDir bin;
        auto executable = [&](const QString &name, const QByteArray &body) {
            QFile script(bin.filePath(name));
            QVERIFY(script.open(QIODevice::NewOnly | QIODevice::WriteOnly));
            script.write("#!/bin/sh\n" + body);
            script.close();
            QVERIFY(script.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        };
        executable("adb", "echo 'test-device device model:Test_device'\n");
        executable("scrcpy", "case \"$1\" in\n--version) echo 'scrcpy 2.7';;\n"
            "--help) echo ' --serial=name --no-control --no-audio --no-clipboard-autosync ';;\n"
            "--serial=test-device) [ \"$2\" = '--no-control' ] || exit 3; exec /bin/sleep 20;;\n*) exit 4;;\nesac\n");
        auto previous = qgetenv("PATH");
        auto restore = qScopeGuard([previous] { qputenv("PATH", previous); });
        qputenv("PATH",bin.path().toUtf8());
        Mirror mirror;
        QSignalSpy activity(&mirror, &Mirror::running);
        mirror.refresh();
        QTRY_COMPARE(mirror.devices().size(), 1);
        QCOMPARE(mirror.version(), "2.7");
        mirror.start(mirror.devices().first().serial, Options{});
        QTRY_COMPARE(activity.size(), 1);
        QCOMPARE(activity.first().first().toBool(),true);
        mirror.stop();
        QTRY_VERIFY(!mirror.active());
        QCOMPARE(activity.last().first().toBool(),false);
    }
};
QTEST_MAIN(RemoteTest)
#include "tst_remote.moc"
