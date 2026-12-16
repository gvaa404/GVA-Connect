#include "network/Link.h"
#include "files/Channel.h"
#include <QFile>
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QTextStream>
#include <termios.h>
#include <unistd.h>

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (geteuid() == 0) return 1;
    QTemporaryDir temp;
    if (!temp.isValid()) return 1;
    auto identity = Identity::load(temp.path());
    if (!identity.valid()) return 2;
    QTextStream out(stdout);
    out << "GVA CONNECT Linux development peer (one session)\n"
        << "Fingerprint " << identity.fingerprint() << "\n"
        << "Enter a private loopback invitation and press Return." << Qt::endl;
    termios original{};
    const bool tty = tcgetattr(STDIN_FILENO, &original) == 0;
    if (tty) {
        auto privateInput = original;
        privateInput.c_lflag &= ~ECHO;
        tcsetattr(STDIN_FILENO, TCSANOW, &privateInput);
    }
    auto invite = Glp::Invitation::parse(QTextStream(stdin).readLine(241));
    if (tty) tcsetattr(STDIN_FILENO, TCSANOW, &original);
    if (!invite.valid() || !invite.address.isLoopback()) {
        out << "Expected a valid loopback invitation." << Qt::endl;
        return 3;
    }
    Glp::Link link(identity, "Linux development peer");
    const bool files = app.arguments().contains("--files");
    QTemporaryDir fixture;
    if (files) {
        if (!fixture.isValid()) return 5;
        QFile sample(fixture.filePath("Welcome.txt"));
        if (!sample.open(QIODevice::NewOnly | QIODevice::WriteOnly) ||
            sample.write("GVA CONNECT Linux development peer\n") < 0) return 5;
        sample.close();
        auto *channel = new Files::Channel(&link);
        QObject::connect(&link, &Glp::Link::authenticated, channel, [&, channel] {
            if (!channel->share(fixture.path(), {"Browse files", "Read files", "Write files", "Stream media"}))
                app.exit(6);
            else out << "Sharing disposable test folder until disconnect" << Qt::endl;
        });
    }
    QObject::connect(&link, &Glp::Link::ended, &app, [&](const QString &reason) {
        out << reason << Qt::endl;
        app.exit(files && link.peerName().size() ? 0 : 4);
    });
    QObject::connect(&link, &Glp::Link::latency, &app, [&](int ms) {
        out << "Authenticated TLS 1.3 GLP heartbeat " << ms << " ms" << Qt::endl;
        if (!files) app.quit();
    });
    QTimer::singleShot(0, &link, [&] { link.join(invite); });
    return app.exec();
}
