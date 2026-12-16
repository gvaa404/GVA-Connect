#include "files/Channel.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QTextStream>
#include <unistd.h>

// The JVM test owns both pipes. Never print an invitation to a terminal.
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (geteuid() == 0 || isatty(STDOUT_FILENO) || isatty(STDIN_FILENO)) return 1;
    const auto pin = QTextStream(stdin).readLine(65);
    if (!Glp::validPin(pin)) return 2;
    QTemporaryDir work, folder;
    if (!work.isValid() || !folder.isValid()) return 3;
    const auto identity = Identity::load(work.path());
    for (const bool trusted : {false, true}) {
        Glp::Link link(identity, "Qt interop host");
        Files::Channel files(&link);
        link.enableRemote();
        int delivered = 0;
        QObject::connect(&link, &Glp::Link::remoteAction, &link, [&](const Glp::RemoteAction &event) {
            // Test validation and dispatch only. Never start a desktop adapter here.
            if (event.op != "move" || event.x != -11 || event.y != 9) delivered = -100;
            ++delivered;
            link.grantRemote({});
        });
        QEventLoop wait;
        QTimer deadline;
        deadline.setSingleShot(true);
        bool accepted = false;
        bool privateByDefault = false;
        bool startedStream = false, completedStream = false;
        int blockIndex = 0;
        const QList<int> offsets{0, 5242879, 72003, 1234567, 1, 4000123, 151, 19};
        std::function<void()> readNext = [&] {
            if (blockIndex == offsets.size()) {
                files.request("FILE_CANCEL", {}, [&](Files::Result result) { completedStream = result.ok(); });
                return;
            }
            const int at = offsets[blockIndex++];
            files.request("FILE_GET", {{"offset", QString::number(at)}}, [&, at](Files::Result result) {
                if (!result.ok() || Files::number(result.fields["offset"]) != at ||
                    result.data != QByteArray(qMin<int>(Glp::blockSize, 5242880 - at), char(at))) return;
                readNext();
            });
        };
        QObject::connect(&link, &Glp::Link::fileMessage, &wait, [&](QString type, quint64, QJsonObject fields) {
            if (trusted || startedStream || type != "FILE_OPEN" || fields["mode"] != "stream") return;
            startedStream = true;
            files.request("FILE_LIST", {{"root", ""}, {"path", ""}, {"next", false}}, [&](Files::Result page) {
                if (!page.ok() || page.fields["entries"].toArray().size() != 1) return;
                files.request("FILE_OPEN", {{"root",page.fields["root"]}, {"path","sample.mp4"},
                              {"size","0"}, {"mode","stream"}}, [&](Files::Result opened) {
                    if (opened.ok() && Files::number(opened.fields["size"]) == 5242880) readNext();
                });
            });
        });
        QObject::connect(&link, &Glp::Link::approvalNeeded, &wait, [&](QString, QString id) {
            link.confirm(!trusted && pin == id);
        });
        QObject::connect(&link, &Glp::Link::authenticated, &wait, [&] {
            if (link.remoteActive() || !link.supportsRemote()) return link.stop();
            if (!trusted && !link.grantRemote({"move", "left"})) return link.stop();
            accepted = trusted || files.share(folder.path(), {"Browse files", "Read files", "Write files", "Stream media"});
            files.request("FILE_LIST", {{"root", ""}, {"path", ""}, {"next", false}},
                          [&](Files::Result result) { privateByDefault = result.error == "NOT_SHARED"; });
        });
        QObject::connect(&link, &Glp::Link::ended, &wait, &QEventLoop::quit);
        QObject::connect(&deadline, &QTimer::timeout, &wait, &QEventLoop::quit);
        auto invitation = link.host(QHostAddress::LocalHost, 0, trusted ? pin : QString());
        if (!invitation.port) return 6;
        QTextStream(stdout) << (trusted ? QString::number(invitation.port) : invitation.encode()) << Qt::endl;
        deadline.start(45000);
        wait.exec();
        if (!deadline.isActive()) return 7;
        if (!accepted) return 5;
        if (!privateByDefault) return 8;
        if (!trusted && !completedStream) return 9;
        if (delivered != (trusted ? 0 : 1)) return 10;
    }
    return 0;
}
