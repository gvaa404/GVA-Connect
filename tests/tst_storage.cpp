#include "files/Storage.h"
#include "network/Protocol.h"
#include <QtTest>
#include <fcntl.h>
#include <unistd.h>

using namespace Files;
class StorageTest : public QObject {
    Q_OBJECT
    static bool put(QString path, QByteArray bytes) {
        QFile f(path);
        return f.open(QIODevice::WriteOnly | QIODevice::NewOnly) && f.write(bytes) == bytes.size();
    }
private slots:
    void framing() {
        const QByteArray content("a\0b", 3);
        auto bytes = Glp::blockFrame(true, 1, 3, content);
        QCOMPARE(bytes.toHex(), "800000145500000000000000010000000000000003610062");
        QList<Glp::Record> records;
        Glp::Decoder decoder;
        for (auto c : bytes) QVERIFY(decoder.receive(QByteArray(1, c), records));
        QCOMPARE(records.size(), 1);
        QCOMPARE(records.first().data, content);
        QCOMPARE(records.first().message["type"].toString(), "FILE_PUT");
        records.clear();
        QVERIFY(decoder.receive(Glp::frame("PING", "2") + Glp::blockFrame(false, 2, 9, content), records));
        QCOMPARE(records.size(), 2);
        QCOMPARE(records.last().message["payload"].toObject()["offset"].toString(), "9");
        QVERIFY(!decoder.receive(QByteArray::fromHex("80010000"), records));
        QVERIFY(Glp::blockFrame(true, 1, 0, QByteArray(Glp::blockSize + 1, 'a')).isEmpty());
        QVERIFY(!Glp::Decoder().receive(Glp::frame("FILE_BLOCK", "f1"), records));
    }
    void sharedVectors() {
        QFile examples(QFINDTESTDATA("../shared/test-vectors/files.json"));
        QVERIFY(examples.open(QIODevice::ReadOnly));
        auto cases = QJsonDocument::fromJson(examples.readAll()).array();
        QVERIFY(cases.size() >= 7);
        for (const QJsonValue item : cases) {
            const auto wire = QByteArray::fromHex(item["wire"].toString().toLatin1());
            QList<Glp::Record> result;
            QCOMPARE(Glp::Decoder().receive(wire, result), item["type"].isString());
            if (!item["type"].isString()) continue;
            QCOMPARE(result.size(), 1);
            const auto record = result.constFirst();
            QCOMPARE(record.message["request_id"].toString(), item["request_id"].toString());
            QCOMPARE(record.message["type"].toString(), item["type"].toString());
            QCOMPARE(record.message["payload"].toObject()["offset"].toString(), item["offset"].toString());
            QCOMPARE(record.data.toHex(), item["data_hex"].toString().toLatin1());
            QCOMPARE(Glp::blockFrame(item["type"].toString() == "FILE_PUT",
                                     item["request_id"].toString().mid(1).toULongLong(),
                                     number(item["offset"]), record.data), wire);
        }
    }
    void isolation() {
        QTemporaryDir temp;
        const auto base = temp.filePath("share");
        QVERIFY(QDir().mkdir(base));
        auto folder = std::make_shared<Folder>(base);
        QVERIFY(folder->valid());
        QVERIFY(!Folder("/").valid());
        QVERIFY(!Folder(QDir::homePath()).valid());
        for (auto path : {"", "/absolute", "../escape", "a/../b", "a//b", "a/.", ".ssh", "a\\b", "a\nb"})
            QVERIFY(!validPath(path));
        QVERIFY(!validPath(QString("a") + QChar(0) + "b"));
        const auto secret = temp.filePath("outside");
        QVERIFY(put(secret, "private"));
        QVERIFY(QFile::link(secret, base + "/link"));
        QVERIFY(QFile::link(temp.path(), base + "/escape"));
        QCOMPARE(::link(secret.toUtf8(), (base + "/hard").toUtf8()), 0);
        File source;
        QVERIFY(!source.openSource(*folder, "link").ok());
        QVERIFY(!source.openSource(*folder, "hard").ok());
        QVERIFY(!source.openSource(*folder, "escape/outside").ok());
        QVERIFY(!folder->manage("remove", "link", {}).ok());
        QVERIFY(!folder->manage("mkdir", "escape/sub", {}).ok());
        auto page = Listing().page(*folder, {}, false);
        QVERIFY(page.ok());
        QVERIFY(page.fields["entries"].toArray().isEmpty());
        QVERIFY(folder->manage("mkdir", "dir", {}).ok());
        File staged;
        QVERIFY(staged.openTarget(folder, "dir/output", 3).ok());
        QVERIFY(staged.write(0, "abc").ok());
        QVERIFY(QDir(base).rename("dir","moved"));
        QVERIFY(QFile::link(temp.path(), base + "/dir"));
        QVERIFY(!staged.finish(staged.digest()).ok());
        QVERIFY(!QFile::exists(temp.filePath("output")));
    }
    void publication() {
        QTemporaryDir temp;
        auto folder = std::make_shared<Folder>(temp.path());
        File target;
        QVERIFY(target.openTarget(folder, "sample", 3).ok());
        QVERIFY(!target.write(1, "abc").ok());
        QVERIFY(!target.write(0, "abcd").ok());
        QVERIFY(target.write(0, "abc").ok());
        QVERIFY(!QFile::exists(temp.filePath("sample")));
        QCOMPARE(target.finish(QString(64, '0')).error, "INTEGRITY");
        QVERIFY(put(temp.filePath("sample"), "original"));
        QCOMPARE(target.finish(target.digest()).error, "EXISTS");
        QFile existing(temp.filePath("sample"));
        QVERIFY(existing.open(QIODevice::ReadOnly));
        QCOMPARE(existing.readAll(), "original");
        File empty;
        QVERIFY(empty.openTarget(folder, "empty", 0).ok());
        QVERIFY(empty.finish(empty.digest()).ok());
        QVERIFY(!folder->manage("move", "empty", "sample").ok());
        QVERIFY(folder->manage("move", "empty", "new").ok());
        QVERIFY(folder->manage("remove", "new", {}).ok());
    }
    void largeOffsets() {
        QTemporaryDir temp;
        QFile sparse(temp.filePath("sparse.mp4"));
        QVERIFY(sparse.open(QIODevice::WriteOnly));
        const qint64 offset = 5LL * 1024 * 1024 * 1024;
        QVERIFY(sparse.seek(offset));
        QCOMPARE(sparse.write("tail"), 4);
        sparse.close();
        Folder root(temp.path());
        File stream;
        QVERIFY(stream.openSource(root, "sparse.mp4", true).ok());
        QCOMPARE(stream.size(), offset + 4);
        QCOMPARE(stream.read(offset).data, "tail");
        QCOMPARE(stream.read(0).data.size(), Glp::blockSize);
    }
    void sourceChanged() {
        QTemporaryDir temp;
        QFile source(temp.filePath("sample"));
        QVERIFY(source.open(QIODevice::ReadWrite));
        QCOMPARE(source.write("old"), 3);
        QVERIFY(source.flush());
        QVERIFY(source.setFileTime(QDateTime::fromSecsSinceEpoch(1000000000), QFileDevice::FileModificationTime));
        Folder root(temp.path());
        File reader;
        QVERIFY(reader.openSource(root, "sample").ok());
        QCOMPARE(reader.read(0).data, "old");
        QVERIFY(source.seek(0));
        QCOMPARE(source.write("new"), 3);
        QVERIFY(source.flush());
        QCOMPARE(reader.finish().error, "CHANGED");
    }
};
QTEST_GUILESS_MAIN(StorageTest)
#include "tst_storage.moc"
