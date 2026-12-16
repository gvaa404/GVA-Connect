#include "ui/Window.h"
#include "services/Log.h"
#include <QApplication>
#include <QDir>
#include <QImageReader>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QTimer>
#include <sys/stat.h>
#include <unistd.h>

int main(int argc, char **argv) {
    if (geteuid() == 0) {
        qCritical("Run GVA CONNECT as your normal desktop user.");
        return 1;
    }
    umask(0077);
    QApplication app(argc, argv);
    app.setApplicationName("gva-connect");
    app.setApplicationDisplayName("GVA CONNECT");
    app.setDesktopFileName("gva-connect");
    app.setStyle("Fusion");
    QImageReader::setAllocationLimit(96);
    auto dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (dir.isEmpty()) dir = Settings::statePath();
    QDir().mkpath(dir);
    QLockFile lock(dir + "/gva-connect.lock");
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
        QMessageBox::information(nullptr, "GVA CONNECT", "Cannot start another instance. Check the tray and runtime directory.");
        return 1;
    }
    Log::record(Log::Event::Startup);
    Window window;
    window.show();
    QTimer::singleShot(0, &window, [] { Log::record(Log::Event::Ready); });
    const int result = app.exec();
    Log::record(Log::Event::Shutdown);
    return result;
}
