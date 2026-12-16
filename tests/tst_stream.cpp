#include "media/Player.h"
#include "media/Stream.h"
#include <QNetworkProxy>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QtTest>

class StreamTest : public QObject {
    Q_OBJECT
private slots:
    void seekAndPlay() {
        QTemporaryDir temp, root;
        QVERIFY(temp.isValid() && root.isValid());
        Glp::Link left(Identity::load(temp.filePath("a")), "Left");
        auto remote = Identity::load(temp.filePath("b"));
        Glp::Link right(remote, "Right");
        Files::Channel host(&left), client(&right);
        auto invite = left.host(QHostAddress::LocalHost, 0, remote.fingerprint());
        QVERIFY(invite.port);
        right.join(invite);
        QTRY_VERIFY(client.online() && host.online());
        const auto video = root.filePath("movie.mp4");
        const auto mpv = QStandardPaths::findExecutable("mpv");
        if (mpv.isEmpty() || QStandardPaths::findExecutable("ffmpeg").isEmpty()) QSKIP("Requires MPV and FFmpeg");
        QCOMPARE(QProcess::execute("ffmpeg", {"-v","error","-f","lavfi","-i","testsrc2=s=640x360:d=1",
                                              "-vcodec","mpeg4","-q:v","3",video}), 0);
        QFile bytes(video);
        QVERIFY(bytes.open(QIODevice::ReadOnly));
        QVERIFY(bytes.size() > Glp::blockSize * 2);
        auto listing = [&] {
            QEventLoop loop;
            QString rootId;
            client.request("FILE_LIST", {{"root",""},{"path",""},{"next",false}}, [&](Files::Result response) {
                rootId = response.fields["root"].toString();
                loop.quit();
            });
            loop.exec();
            return rootId;
        };
        Stream stream(&client);
        QSignalSpy ready(&stream, &Stream::ready), ended(&stream, &Stream::ended);
        QVERIFY(host.share(root.path(), {"Browse files","Read files"}));
        stream.start(listing(), "movie.mp4");
        QTRY_COMPARE(ended.size(), 1);
        QCOMPARE(ended.first().first().toString(), "DENIED");
        QVERIFY(host.share(root.path(), {"Browse files","Read files","Stream media"}));
        stream.start(listing(), "movie.mp4");
        QTRY_COMPARE(ready.size(), 1);
        auto url = ready.first().first().toByteArray();
        auto token = ready.first().last().toByteArray();
        QNetworkAccessManager access;
        access.setProxy(QNetworkProxy::NoProxy);
        auto *other = access.get(QNetworkRequest(QUrl::fromEncoded(url)));
        QTRY_VERIFY(other->isFinished());
        QCOMPARE(other->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 403);
        for (int start : {73333, 0, 1024}) {
            QNetworkRequest request(QUrl::fromEncoded(url));
            request.setRawHeader("Authorization", "Bearer " + token);
            request.setRawHeader("Range", "bytes=" + QByteArray::number(start) + "-" + QByteArray::number(start + 8191));
            auto *result = access.get(request);
            QTRY_VERIFY(result->isFinished());
            QCOMPARE(result->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 206);
            QVERIFY(bytes.seek(start));
            QCOMPARE(result->readAll(), bytes.read(8192));
        }
        QFile wrapper(temp.filePath("mpv"));
        QVERIFY(wrapper.open(QIODevice::WriteOnly));
        wrapper.write("#!/bin/sh\nexec \"" + mpv.toUtf8() + "\" --vo=null --ao=null \"$@\"\n");
        wrapper.close();
        QVERIFY(wrapper.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
        const auto original = qgetenv("PATH");
        qputenv("PATH", temp.path().toUtf8() + ":" + original);
        Player player;
        QSignalSpy complete(&player, &Player::stopped), failed(&player, &Player::failed);
        QTest::qWait(100);
        QSignalSpy progress(&host, &Files::Channel::incoming);
        player.playStream("movie.mp4", url, token);
        qputenv("PATH", original);
        QTRY_VERIFY_WITH_TIMEOUT(!player.active(), 15000);
        QCOMPARE(failed.size(), 0);
        QCOMPARE(complete.size(), 1);
        QVERIFY(!progress.isEmpty());
        stream.stop();
        QTRY_COMPARE(ended.size(), 2);
        QVERIFY(!stream.active());
    }
};
QTEST_GUILESS_MAIN(StreamTest)
#include "tst_stream.moc"
