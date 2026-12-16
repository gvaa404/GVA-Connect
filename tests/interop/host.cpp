#include "files/Channel.h"
#include <QCoreApplication>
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
        QEventLoop wait;
        QTimer deadline;
        deadline.setSingleShot(true);
        bool accepted = false;
        bool privateByDefault = false;
        QObject::connect(&link, &Glp::Link::approvalNeeded, &wait, [&](QString, QString id) {
            link.confirm(!trusted && pin == id);
        });
        QObject::connect(&link, &Glp::Link::authenticated, &wait, [&] {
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
    }
    return 0;
}
