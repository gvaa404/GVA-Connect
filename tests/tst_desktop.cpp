#include "core/Settings.h"
#include "filemanager/Browser.h"
#include "filemanager/Preview.h"
#include "media/Player.h"
#include "ui/Window.h"
#include <QComboBox>
#include <QImage>
#include <QLineEdit>
#include <QPdfWriter>
#include <QPainter>
#include <QPushButton>
#include <QStackedWidget>
#include <QtTest>

class DesktopTest : public QObject {
    Q_OBJECT
    QTemporaryDir tmp;
    void snapshot(Window &window, QString name) {
        QCoreApplication::processEvents();
        auto dir = qEnvironmentVariable("GVA_SNAPSHOT_DIR");
        if (!dir.isEmpty()) QVERIFY(window.grab().save(dir + "/" + name + ".png"));
    }
private slots:
    void initTestCase() {
        QVERIFY(tmp.isValid());
        for (auto key : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME"})
            qputenv(key, tmp.path().toUtf8());
        qApp->setStyle("Fusion");
    }
    void settings() {
        const auto path = tmp.filePath("prefs.ini");
        auto settings = Settings::read(path);
        QCOMPARE(settings.theme, "Dark");
        settings.name = "My laptop";
        settings.theme = "Light";
        settings.minimizeToTray = true;
        settings.port = 52001;
        settings.discoveryPort = 52002;
        QVERIFY(settings.write(path));
        const auto roundtrip = Settings::read(path);
        QCOMPARE(roundtrip.name, settings.name);
        QCOMPARE(roundtrip.theme, "Light");
        QCOMPARE(roundtrip.port, 52001);
        QCOMPARE(roundtrip.discoveryPort, 52002);
        QVERIFY(roundtrip.minimizeToTray);
        QSettings(path, QSettings::IniFormat).setValue("network/port", -1);
        QCOMPARE(Settings::read(path).port, 45820);
    }
    void browser() {
        Browser browser;
        browser.navigate(tmp.path());
        QCOMPARE(browser.currentPath(), tmp.path());
        browser.navigate(tmp.filePath("missing"));
        QCOMPARE(browser.currentPath(), tmp.path());
    }
    void previews() {
        auto path = tmp.filePath("notes.txt");
        QFile text(path);
        QVERIFY(text.open(QIODevice::WriteOnly));
        text.write(QByteArray(Preview::textLimit * 2, 'a'));
        text.close();
        const auto preview = Preview::load(path);
        QVERIFY(preview.text.contains("limited"));
        QVERIFY(preview.text.size() < Preview::textLimit + 100);
        QVERIFY(!Preview::load(tmp.filePath("none.png")).error.isEmpty());
        QImage image(80, 54, QImage::Format_RGB32);
        image.fill(Qt::blue);
        for (auto type : {".png", ".jpg"}) {
            const auto picture = tmp.filePath(QString("test") + type);
            QVERIFY(image.save(picture));
            QCOMPARE(Preview::load(picture).image.size(), image.size());
        }
        if (!QStandardPaths::findExecutable("pdftoppm").isEmpty()) {
            const auto pdf = tmp.filePath("doc.pdf");
            {
                QPdfWriter writer(pdf);
                QPainter painter(&writer);
                painter.drawText(100, 100, "A document");
            }
            QVERIFY(!Preview::load(pdf).image.isNull());
        }
        if (!QStandardPaths::findExecutable("ffmpeg").isEmpty()) {
            const auto webp = tmp.filePath("doc.webp");
            QCOMPARE(QProcess::execute("ffmpeg", {"-loglevel","error","-i",tmp.filePath("test.png"),webp}), 0);
            QVERIFY(!Preview::load(webp).image.isNull());
        }
    }
    void media() {
        Player player;
        QSignalSpy failed(&player, &Player::failed);
        player.play(tmp.filePath("gone.mp3"));
        QCOMPARE(failed.size(), 1);
        const auto mpv = QStandardPaths::findExecutable("mpv");
        if (mpv.isEmpty() || QStandardPaths::findExecutable("ffmpeg").isEmpty()) QSKIP("Needs MPV and FFmpeg");
        auto video = tmp.filePath("a film ; &.mp4");
        QCOMPARE(QProcess::execute("ffmpeg", {"-loglevel","error","-f","lavfi","-i","color=s=64x64:d=0.3",video}), 0);
        // Keep the real MPV decoder and argument list but use headless outputs.
        QFile wrapper(tmp.filePath("mpv"));
        QVERIFY(wrapper.open(QIODevice::WriteOnly));
        wrapper.write("#!/bin/sh\nexec \"" + mpv.toUtf8() + "\" --vo=null --ao=null \"$@\"\n");
        wrapper.close();
        QVERIFY(wrapper.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        const auto old = qgetenv("PATH");
        qputenv("PATH", tmp.path().toUtf8() + ":" + old);
        QSignalSpy started(&player, &Player::playing), complete(&player, &Player::stopped);
        player.play(video);
        qputenv("PATH", old);
        QTRY_COMPARE(started.size(), 1);
        QTRY_VERIFY(!player.active());
        QCOMPARE(failed.size(), 1);
        QCOMPARE(complete.size(), 1);
    }
    void window() {
        Window window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QVERIFY(!window.windowIcon().pixmap(32).isNull());
        QVERIFY(window.width() <= 1366);
        QVERIFY(window.height() <= 720);
        auto *stack = window.findChild<QStackedWidget *>();
        QVERIFY(stack);
        // Opening the mirror page must not query real devices during the offscreen test.
        const auto previous = qgetenv("PATH");
        auto restore = qScopeGuard([previous] { qputenv("PATH", previous); });
        qputenv("PATH", tmp.path().toUtf8());
        for (auto *button : window.findChildren<QPushButton *>())
            if (button->accessibleName() == "Remote Control" && button->isCheckable()) button->toggle();
        QCOMPARE(stack->currentIndex(), 4);
        for (int i : {0, 1, 2, 3, 4, 7, 8}) {
            window.selectPage(i);
            QCOMPARE(stack->currentIndex(), i == 8 ? 5 : i == 7 ? 6 : i);
            snapshot(window, QString::number(i));
        }
        window.findChild<QLineEdit *>("deviceName")->setText("Test laptop");
        window.findChild<QComboBox *>("theme")->setCurrentText("Light");
        for (auto *b : window.findChildren<QPushButton *>())
            if (b->accessibleName() == "Save changes") b->click();
        QCOMPARE(Settings::read(Settings::configPath()).name, "Test laptop");
        QCOMPARE(Settings::read(Settings::configPath()).theme, "Light");
        window.selectPage(0);
        snapshot(window, "light");
    }
};
QTEST_MAIN(DesktopTest)
#include "tst_desktop.moc"
