#include "ui/Devices.h"
#include "ui/Code.h"
#include "network/Discovery.h"
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QtTest>

class PairingUiTest : public QObject {
    Q_OBJECT
private slots:
    void desktopInvitation() {
        QTemporaryDir work;
        QVERIFY(work.isValid());
        qputenv("XDG_DATA_HOME", work.path().toUtf8());
        auto settings = Settings::defaults();
        settings.port = 0; // Pick an ephemeral unprivileged test port.
        settings.name = "Test host";
        Devices panel(settings);
        panel.show();
        auto find = [&](QString name) -> QPushButton * {
            for (auto *button : panel.findChildren<QPushButton *>())
                if (button->accessibleName() == name) return button;
            return nullptr;
        };
        auto *start = find("Create invitation");
        QVERIFY(start);
        start->click();
        auto *field = panel.findChild<QLineEdit *>();
        QVERIFY(field);
        auto code = Glp::Invitation::parse(field->text());
        QVERIFY(code.valid() && code.address.isLoopback());
        auto image = renderCode(code.encode());
        QVERIFY(!image.isNull());
        QCOMPARE(image.pixelColor(0, 0), QColor(Qt::white));
        auto peer = Identity::load(work.filePath("peer"));
        Glp::Link client(peer, "Linux UI test");
        QSignalSpy change(&panel, &Devices::connectionChanged);
        client.join(code);
        QTRY_VERIFY(panel.findChild<QMessageBox *>() != nullptr);
        auto *box = panel.findChild<QMessageBox *>();
        QVERIFY(box->text().contains(peer.fingerprint().left(8)));
        QVERIFY(!client.online());
        box->button(QMessageBox::Yes)->click();
        QTRY_VERIFY(client.online());
        QTRY_VERIFY(change.size() > 0);
        QCOMPARE(change.first().first().toString(), "Linux UI test");
        Trust trust(Settings::dataPath());
        QVERIFY(trust.ids().contains(peer.fingerprint()));
        QVERIFY(trust.grants(peer.fingerprint()).isEmpty());
        auto *disconnect = find("Disconnect");
        QVERIFY(disconnect);
        disconnect->click();
        QTRY_VERIFY(!client.online());
        QVERIFY(start->isEnabled());
        start->click();
        QTRY_VERIFY(find("Cancel invitation") != nullptr);
        find("Cancel invitation")->click();
        QTRY_VERIFY(start->isEnabled());
    }
};
QTEST_MAIN(PairingUiTest)
#include "tst_pairing_ui.moc"
