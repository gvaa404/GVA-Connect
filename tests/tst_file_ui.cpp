#include "ui/RemoteFiles.h"
#include "ui/Style.h"
#include "ui/TransferPage.h"
#include "media/Player.h"
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QTreeWidget>
#include <QtTest>

using namespace Files;

class FileUiTest : public QObject {
    Q_OBJECT
    void snapshot(QWidget *page, QString name) {
        const auto directory = qEnvironmentVariable("GVA_SNAPSHOT_DIR");
        if (!directory.isEmpty()) QVERIFY(page->grab().save(directory + "/" + name + ".png"));
    }
private slots:
    void browseAndPreview() {
        QTemporaryDir data, folder;
        QVERIFY(data.isValid() && folder.isValid());
        qputenv("XDG_DATA_HOME", data.path().toUtf8());
        Ui::applyTheme("Dark");
        auto settings = Settings::defaults();
        Player player;
        TransferPage transfers;
        transfers.resize(845, 500);
        RemoteFiles remote(settings, &player, &transfers);
        remote.resize(845, 500);
        remote.show();
        auto peer = Identity::load(data.filePath("b"));
        Glp::Link left(Identity::load(data.filePath("a")), "Workstation");
        Glp::Link right(peer, "Laptop");
        Channel host(&left), client(&right);
        right.join(left.host(QHostAddress::LocalHost, 0, peer.fingerprint()));
        QTRY_VERIFY(client.online() && host.online());
        QVERIFY(QDir(folder.path()).mkdir("Documents"));
        QFile file(folder.filePath("Documents/Readme.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("GLP preview verified");
        file.close();
        QVERIFY(host.share(folder.path(), {"Browse files","Read files"}));
        remote.attach(&client);
        auto action = [&](QString title) -> QPushButton * {
            for (auto *item : remote.findChildren<QPushButton *>())
                if (item->accessibleName() == title) return item;
            return nullptr;
        };
        auto *tree = remote.findChild<QTreeWidget *>();
        auto *refresh = action("Refresh");
        QVERIFY(refresh && tree && refresh->isEnabled());
        refresh->click();
        QTRY_COMPARE(tree->topLevelItemCount(), 1);
        QCOMPARE(tree->topLevelItem(0)->text(0), "Documents");
        QVERIFY(!action("Upload…")->isEnabled());
        QVERIFY(!action("Manage")->isEnabled());
        tree->itemActivated(tree->topLevelItem(0), 0);
        QTRY_COMPARE(tree->topLevelItem(0)->text(0), "Readme.txt");
        tree->setCurrentItem(tree->topLevelItem(0));
        auto *preview = action("Preview");
        QVERIFY(preview && preview->isEnabled());
        QVERIFY(action("Download…")->isEnabled());
        snapshot(&remote, "connected-files");
        QString text;
        QTimer poll;
        connect(&poll, &QTimer::timeout, this, [&] {
            auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            if (!dialog) return;
            auto *view = dialog->findChild<QPlainTextEdit *>();
            if (view) {
                text = view->toPlainText();
                dialog->accept();
            }
        });
        poll.start(20);
        QTimer::singleShot(8000, &remote, [] {
            if (auto *widget = QApplication::activeModalWidget()) widget->close();
        });
        preview->click();
        QTRY_COMPARE_WITH_TIMEOUT(text, "GLP preview verified", 10000);
        poll.stop();
        auto *jobs = transfers.findChild<QTreeWidget *>();
        QVERIFY(jobs);
        QCOMPARE(jobs->topLevelItemCount(), 1);
        QCOMPARE(jobs->topLevelItem(0)->text(4), "Verified");
        transfers.show();
        snapshot(&transfers, "transfers");
        action("Up")->click();
        QTRY_COMPARE(tree->topLevelItem(0)->text(0), "Documents");
        left.stop();
        QTRY_VERIFY(!refresh->isEnabled());
        QCOMPARE(tree->topLevelItemCount(), 0);
    }
    void ownerApproval() {
        QTemporaryDir data, folder;
        QVERIFY(data.isValid() && folder.isValid());
        qputenv("XDG_DATA_HOME", data.path().toUtf8());
        auto settings = Settings::defaults();
        Player player;
        TransferPage transfers;
        RemoteFiles owner(settings, &player, &transfers);
        owner.show();
        auto peer = Identity::load(data.filePath("peer"));
        Glp::Link left(Identity::load(data.filePath("owner")), "Owner");
        Glp::Link right(peer, "Guest");
        Channel host(&left), client(&right);
        right.join(left.host(QHostAddress::LocalHost, 0, peer.fingerprint()));
        QTRY_VERIFY(client.online() && host.online());
        owner.attach(&host);
        QVERIFY(host.share(folder.path(), {"Browse files","Write files"}));
        QString root;
        client.request("FILE_LIST", {{"root",""},{"path",""},{"next",false}}, [&](Result result) {
            root = result.fields["root"].toString();
        });
        QTRY_VERIFY(!root.isEmpty());
        for (auto answer : {QMessageBox::No, QMessageBox::Yes}) {
            bool finished = false;
            Result reply;
            client.request("FILE_MANAGE", {{"root",root},{"path","Projects"},{"target",""},{"action","mkdir"}},
                           [&](Result result) { reply = result; finished = true; });
            QTRY_VERIFY(qobject_cast<QMessageBox *>(QApplication::activeModalWidget()));
            auto *prompt = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            QVERIFY(prompt->text().contains("Projects") && prompt->text().contains("Guest"));
            QCOMPARE(prompt->defaultButton(), prompt->button(QMessageBox::No));
            QVERIFY(!QFileInfo::exists(folder.filePath("Projects")));
            prompt->button(answer)->click();
            QTRY_VERIFY(finished);
            QCOMPARE(reply.ok(), answer == QMessageBox::Yes);
            QCOMPARE(QFileInfo(folder.filePath("Projects")).isDir(), answer == QMessageBox::Yes);
        }
        for (auto *button : owner.findChildren<QPushButton *>())
            if (button->accessibleName() == "Stop sharing") button->click();
        QVERIFY(!host.sharing());
        QVERIFY(client.online());
        left.stop();
    }
};
QTEST_MAIN(FileUiTest)
#include "tst_file_ui.moc"
