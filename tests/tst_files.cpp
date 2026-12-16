#include "files/Transfers.h"
#include <QtTest>

using namespace Files;
using namespace Glp;

namespace {
Result ask(Channel &session, const QString &type, QJsonObject payload, QByteArray data = {}) {
    QEventLoop loop;
    Result response = Result::fail("TIMEOUT");
    bool finished = false;
    session.request(type, payload, [&](Result result) {
        response = result;
        finished = true;
        loop.quit();
    }, data);
    if (!finished) loop.exec();
    return response;
}

Result list(Channel &session, const QString &root = {}, const QString &path = {}, bool next = false) {
    return ask(session, "FILE_LIST", {{"root", root}, {"path", path}, {"next", next}});
}

QJsonObject openArgs(QString root, QString path, QString mode, qint64 size = 0) {
    return {{"root", root}, {"path", path}, {"mode", mode}, {"size", QString::number(size)}};
}

bool writeFile(QString path, const QByteArray &bytes) {
    QFile f(path);
    return f.open(QIODevice::NewOnly | QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
}

QByteArray readFile(QString path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray{};
}

const QStringList grants{"Browse files","Read files","Write files","Delete files","Stream media"};
}

class FileTest : public QObject {
    Q_OBJECT
    QTemporaryDir work;
    Identity a, b;
    Link *left = nullptr, *right = nullptr;
    Channel *client = nullptr, *host = nullptr;

private slots:
    void initTestCase() {
        a = Identity::load(work.filePath("one"));
        b = Identity::load(work.filePath("two"));
        QVERIFY(a.valid() && b.valid());
    }
    void init() {
        left = new Link(a, "Desktop A", this);
        right = new Link(b, "Desktop B", this);
        host = new Channel(left);
        client = new Channel(right);
        auto invite = left->host(QHostAddress::LocalHost, 0, b.fingerprint());
        QVERIFY2(invite.port, "Loopback unavailable");
        right->join(invite);
        QTRY_VERIFY(client->online() && host->online());
    }
    void cleanup() {
        delete left;
        delete right;
    }
    void access() {
        QTemporaryDir folder;
        QVERIFY(writeFile(folder.filePath("notes.txt"), "hello"));
        QCOMPARE(list(*client).error, "NOT_SHARED");
        QVERIFY(!host->share(folder.path(), {}));
        QVERIFY(host->share(folder.path(), {"Browse files"}));
        const auto page = list(*client);
        QVERIFY(page.ok());
        const QJsonObject browseOnly{{"read",false},{"stream",false},{"write",false},{"delete",false}};
        QCOMPARE(page.fields["access"].toObject(), browseOnly);
        auto id = page.fields["root"].toString();
        QCOMPARE(page.fields["entries"].toArray().size(), 1);
        for (auto mode : {"read", "write", "stream"})
            QCOMPARE(ask(*client, "FILE_OPEN", openArgs(id, "notes.txt", mode)).error, "DENIED");
        QCOMPARE(list(*client, id, "..").error, "PATH");
        QVERIFY(host->share(folder.path(), grants));
        QCOMPARE(ask(*client, "FILE_OPEN", openArgs(id, "notes.txt", "read")).error, "NOT_SHARED");
        id = list(*client).fields["root"].toString();
        QCOMPARE(ask(*client, "FILE_OPEN", openArgs(id, "notes.txt", "read", 4)).error, "INVALID");
        QVERIFY(ask(*client, "FILE_OPEN", openArgs(id, "notes.txt", "read")).ok());
        QCOMPARE(ask(*client, "FILE_OPEN", openArgs(id, "notes.txt", "read")).error, "BUSY");
        QCOMPARE(ask(*client, "FILE_GET", {{"offset","0"}}).data, QByteArray("hello"));
        host->unshare();
        QCOMPARE(ask(*client, "FILE_GET", {{"offset","0"}}).error, "NOT_SHARED");
        QVERIFY(!host->sharing());
        QVERIFY(client->online());
    }
    void pageAndManage() {
        QTemporaryDir folder;
        for (int i = 0; i < 70; ++i) QVERIFY(writeFile(folder.filePath(QString::number(i)), "file"));
        QVERIFY(host->share(folder.path(), grants));
        auto first = list(*client);
        const QJsonObject fullAccess{{"read",true},{"stream",true},{"write",true},{"delete",true}};
        QCOMPARE(first.fields["access"].toObject(), fullAccess);
        QCOMPARE(first.fields["entries"].toArray().size(), 64);
        QVERIFY(first.fields["more"].toBool());
        auto id = first.fields["root"].toString();
        auto second = list(*client, id, {}, true);
        QCOMPARE(second.fields["entries"].toArray().size(), 6);
        QCOMPARE(second.fields["access"].toObject(), fullAccess);
        bool yes = false;
        connect(host, &Channel::approvalRequested, this, [&] { host->confirmChange(yes); });
        auto manage = [&](QString action, QString path, QString target = {}) {
            return ask(*client, "FILE_MANAGE", {{"root", id}, {"action", action}, {"path", path}, {"target", target}});
        };
        QCOMPARE(manage("remove","1").error, "REJECTED");
        yes = true;
        QVERIFY(manage("mkdir","docs").ok());
        QVERIFY(manage("move","1","docs/new").ok());
        QCOMPARE(manage("move","2","docs/new").error, "EXISTS");
        QCOMPARE(manage("remove","../outside").error, "DENIED");
        QVERIFY(manage("remove","docs/new").ok());
        QVERIFY(manage("remove","docs").ok());
    }
    void corruptionAndLoss() {
        QTemporaryDir folder;
        QVERIFY(host->share(folder.path(), grants));
        const auto root = list(*client).fields["root"].toString();
        const auto upload = openArgs(root, "bad", "write", 4);
        QVERIFY(ask(*client, "FILE_OPEN", upload).ok());
        QVERIFY(ask(*client, "FILE_PUT", {{"offset","0"}}, "data").ok());
        QCOMPARE(ask(*client, "FILE_FINISH", {{"sha256", randomToken()}}).error, "INTEGRITY");
        QVERIFY(!QFile::exists(folder.filePath("bad")));
        QVERIFY(ask(*client, "FILE_OPEN", upload).ok());
        QVERIFY(ask(*client, "FILE_PUT", {{"offset","0"}}, "a").ok());
        right->stop();
        QTRY_VERIFY(!host->online());
        QVERIFY(!host->sharing());
        QVERIFY(QDir(folder.path()).isEmpty());
    }
    void queue() {
        QTemporaryDir folder, local;
        const QByteArray bytes = QByteArray(5 * 1024 * 1024 + 17, 'x') + QByteArray("\0tail", 5);
        const auto source = local.filePath("source");
        QVERIFY(writeFile(source, bytes));
        QVERIFY(writeFile(folder.filePath("empty"), {}));
        QVERIFY(host->share(folder.path(), grants));
        auto root = list(*client).fields["root"].toString();
        Transfers jobs(client);
        bool paused = false;
        connect(&jobs, &Transfers::changed, this, [&](int index) {
            const auto &job = jobs.jobs()[index];
            if (index == 0 && job.done > 0 && job.done < job.size && !paused) {
                paused = true;
                jobs.pause(true);
            }
        });
        QVERIFY(jobs.enqueue(Job::Upload, source, "transfer ü.bin", root));
        QVERIFY(jobs.enqueue(Job::Download, local.filePath("copy"), "transfer ü.bin", root));
        QVERIFY(jobs.enqueue(Job::Download, local.filePath("zero"), "empty", root));
        QVERIFY(jobs.enqueue(Job::Download, source, "empty", root));
        QVERIFY(jobs.enqueue(Job::Upload, source, "cancelled", root));
        jobs.cancel(4);
        QTRY_VERIFY_WITH_TIMEOUT(paused, 8000);
        const auto position = jobs.jobs().first().done;
        QTest::qWait(80);
        QCOMPARE(jobs.jobs().first().done, position);
        QVERIFY(!QFile::exists(folder.filePath("transfer ü.bin")));
        jobs.pause(false);
        QTRY_VERIFY_WITH_TIMEOUT(!jobs.busy(), 15000);
        for (int i : {0,1,2}) QVERIFY2(jobs.jobs()[i].state == Job::Complete, qPrintable(jobs.jobs()[i].error));
        QCOMPARE(jobs.jobs()[0].checksum, QString(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()));
        QCOMPARE(jobs.jobs()[3].error, "EXISTS");
        QCOMPARE(jobs.jobs()[4].state, Job::Cancelled);
        QCOMPARE(readFile(source), bytes);
        QCOMPARE(readFile(local.filePath("copy")), bytes);
        QVERIFY(QFile::exists(local.filePath("zero")));
        QVERIFY(!QFile::exists(folder.filePath("cancelled")));
        connect(&jobs, &Transfers::changed, this, [&](int index) {
            if (index == 5 && jobs.jobs()[index].state == Job::Active && jobs.jobs()[index].done > 0)
                jobs.pause(true);
        });
        QVERIFY(jobs.retry(4));
        QTRY_VERIFY(jobs.jobs().at(5).state == Job::Paused);
        jobs.cancel(5);
        QTRY_VERIFY(!jobs.busy());
        QCOMPARE(jobs.jobs()[5].state, Job::Cancelled);
        QVERIFY(QDir(folder.path()).entryList().filter("cancelled").isEmpty());
    }
    void simultaneousPeers() {
        QTemporaryDir first, second;
        const QByteArray aBytes(3 * blockSize + 17, 'a'), bBytes(4 * blockSize, 'b');
        QVERIFY(writeFile(first.filePath("a"), aBytes));
        QVERIFY(writeFile(second.filePath("b"), bBytes));
        QVERIFY(host->share(first.path(), grants));
        QVERIFY(client->share(second.path(), grants));
        const auto firstId = list(*client).fields["root"].toString();
        const auto secondId = list(*host).fields["root"].toString();
        Transfers fromFirst(host), fromSecond(client);
        QVERIFY(fromFirst.enqueue(Job::Upload, first.filePath("a"), "copy-a", secondId));
        QVERIFY(fromSecond.enqueue(Job::Upload, second.filePath("b"), "copy-b", firstId));
        QTRY_VERIFY(!fromFirst.busy() && !fromSecond.busy());
        QCOMPARE(fromFirst.jobs().first().state, Job::Complete);
        QCOMPARE(fromSecond.jobs().first().state, Job::Complete);
        QCOMPARE(readFile(first.filePath("copy-b")), bBytes);
        QCOMPARE(readFile(second.filePath("copy-a")), aBytes);
    }
    void external() {
        Link desktop(a, "Host");
        Channel channel(&desktop);
        auto invite = desktop.host(QHostAddress::LocalHost, 0);
        QVERIFY(invite.valid());
        QProcess peer;
        peer.start(QCoreApplication::applicationDirPath() + "/gva-test-peer", {"--files"});
        QVERIFY(peer.waitForStarted());
        peer.write(invite.encode().toLatin1() + '\n');
        peer.closeWriteChannel();
        QSignalSpy approval(&desktop, &Link::approvalNeeded);
        QTRY_COMPARE(approval.size(), 1);
        QVERIFY(peer.readAllStandardOutput().contains(desktop.peerId().toLatin1()));
        desktop.confirm(true);
        QTRY_VERIFY(channel.online());
        auto result = list(channel);
        QVERIFY(result.ok());
        auto id = result.fields["root"].toString();
        auto source = work.filePath("peer-test");
        QVERIFY(writeFile(source, "separate process"));
        Transfers jobs(&channel);
        QVERIFY(jobs.enqueue(Job::Upload, source, "transfer.bin", id));
        QVERIFY(jobs.enqueue(Job::Download, work.filePath("peer-copy"), "transfer.bin", id));
        QTRY_VERIFY(!jobs.busy());
        QCOMPARE(readFile(work.filePath("peer-copy")), "separate process");
        desktop.stop();
        QTRY_COMPARE(peer.state(), QProcess::NotRunning);
        QCOMPARE(peer.exitCode(), 0);
    }
};
QTEST_GUILESS_MAIN(FileTest)
#include "tst_files.moc"
