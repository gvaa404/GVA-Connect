#include "network/Link.h"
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
    QObject::connect(&link, &Glp::Link::ended, &app, [&](const QString &reason) {
        out << reason << Qt::endl;
        app.exit(4);
    });
    QObject::connect(&link, &Glp::Link::latency, &app, [&](int ms) {
        out << "Authenticated TLS 1.3 GLP heartbeat " << ms << " ms" << Qt::endl;
        app.quit();
    });
    QTimer::singleShot(0, &link, [&] { link.join(invite); });
    return app.exec();
}
