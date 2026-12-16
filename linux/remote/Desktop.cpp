#include "Desktop.h"
#include <QApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QStandardPaths>

namespace Remote {
namespace {
bool tool(const QString &name) { return !QStandardPaths::findExecutable(name).isEmpty(); }
const QHash<QString, QString> systemCalls{
    {"suspend","Suspend"}, {"restart","Reboot"}, {"shutdown","PowerOff"}};
const QHash<QString, QString> applications{
    {"files","thunar"}, {"calculator","gnome-calculator"}, {"lock","xflock4"}};
}

QList<Group> Desktop::groups() {
    QList<Group> items;
    const bool x11 = QApplication::platformName() == "xcb" && tool("xdotool");
    if (x11) {
        items.append(Group{"Touchpad and clicks", {"move","left","right","double","scroll_up","scroll_down"}});
        items.append(Group{"Keyboard text", {"text","space","backspace","arrow_left","arrow_right"}});
    }
    if (tool("playerctl")) items.append(Group{"Media playback via MPRIS", {"play_pause","previous","next"}});
    if (tool("pactl")) items.append(Group{"Speaker volume", {"quieter","louder","mute"}});
    if (x11 && !QDir("/sys/class/backlight").entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty())
        items.append(Group{"Brightness keys", {"brighter","dimmer"}});
    QStringList launch;
    for (const auto &op : {"files", "calculator"}) if (tool(applications.value(op))) launch << op;
    if (!launch.isEmpty()) items.append(Group{"File manager or calculator", launch});
    if (tool("xflock4")) items.append(Group{"Lock screen", {"lock"}});
    if (QDBusConnection::systemBus().isConnected())
        items.append(Group{"Suspend, restart or shut down", {"suspend","restart","shutdown"}});
    return items;
}

Desktop::Desktop(QObject *parent) : QObject(parent) {
    expiry.setSingleShot(true);
    deadline.setSingleShot(true);
    connect(&expiry, &QTimer::timeout, this, &Desktop::stop);
    connect(&deadline, &QTimer::timeout, this, [this] { process.kill(); });
    process.setStandardErrorFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        deadline.stop();
        if (!cancelled && (code || exit != QProcess::NormalExit))
            emit status("Action failed. Check the active player, desktop session or output device.");
        QTimer::singleShot(0, this, &Desktop::next);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            deadline.stop();
            emit status("Desktop helper unavailable. Check your installation.");
            QTimer::singleShot(0, this, &Desktop::next);
        }
    });
    for (const auto &name : {"org.freedesktop.ScreenSaver", "org.gnome.ScreenSaver"})
        QDBusConnection::sessionBus().connect(name, {}, name, "ActiveChanged", this, SLOT(lockChanged(bool)));
}

Desktop::~Desktop() {
    process.disconnect(this);
    if (process.state() != QProcess::NotRunning) process.kill();
}

void Desktop::lockChanged(bool locked) { if (locked) stop(); }

void Desktop::attach(Glp::Link *session) {
    if (link) {
        disconnect(link, nullptr, this, nullptr);
        if (active()) link->grantRemote({});
        reset();
    }
    link = session;
    connect(session, &Glp::Link::remoteAction, this, &Desktop::enqueue);
    connect(session, &Glp::Link::remoteStopped, this, &Desktop::reset);
    connect(session, &Glp::Link::ended, this, [this, session] {
        if (link == session) { link.clear(); reset(); }
    });
    emit changed();
}

void Desktop::grant(const QStringList &actions) {
    if (!connected() || active() || actions.isEmpty()) return;
    QStringList supported;
    for (const auto &g : groups()) supported.append(g.actions);
    for (const auto &op : actions) if (!supported.contains(op)) return;
    requested.clear();
    if (link->grantRemote(actions)) {
        expiry.start(10 * 60 * 1000);
        emit changed();
    }
}

void Desktop::stop() {
    if (active()) link->grantRemote({});
    else reset();
}

void Desktop::reset() {
    expiry.stop();
    deadline.stop();
    requested.clear();
    queue.clear();
    cancelled = true;
    if (process.state() != QProcess::NotRunning) process.kill();
    emit changed();
}

QStringList Desktop::arguments(const Glp::RemoteAction &c) {
    const auto &op = c.op;
    if (op == "move" && c.x >= -512 && c.x <= 512 && c.y >= -512 && c.y <= 512)
        return {"xdotool","mousemove_relative","--",QString::number(c.x),QString::number(c.y)};
    if (op == "text") return {"xdotool","type","--delay","2","--file","-"};
    if (op == "double") return {"xdotool","click","--repeat","2","--delay","85","1"};
    static const QHash<QString, QString> clicks{
        {"left","1"}, {"right","3"}, {"scroll_up","4"}, {"scroll_down","5"}};
    static const QHash<QString, QString> keys{
        {"backspace","BackSpace"}, {"space","space"}, {"arrow_left","Left"}, {"arrow_right","Right"},
        {"dimmer","XF86MonBrightnessDown"}, {"brighter","XF86MonBrightnessUp"}};
    if (clicks.contains(op)) return {"xdotool","click",clicks.value(op)};
    if (keys.contains(op)) return {"xdotool","key",keys.value(op)};
    if (op == "mute") return {"pactl","set-sink-mute","@DEFAULT_SINK@","toggle"};
    if (op == "louder" || op == "quieter")
        return {"pactl","set-sink-volume","@DEFAULT_SINK@", op == "louder" ? "+3%" : "-3%"};
    if (op == "play_pause") return {"playerctl","play-pause"};
    if (op == "previous" || op == "next") return {"playerctl",op};
    return {};
}

void Desktop::enqueue(Glp::RemoteAction command) {
    if (!active() || QApplication::activeModalWidget() || QApplication::activePopupWidget()) return;
    if (systemCalls.contains(command.op) || applications.contains(command.op)) {
        // Revoke before asking. Queued pointer input cannot approve the dialog.
        stop();
        if (!connected()) return;
        requested = command.op;
        emit confirm(requested);
        return;
    }
    if (command.op == "move" && !queue.isEmpty() && queue.last().op == "move") {
        auto &last = queue.last();
        last.x = qBound(-512, last.x + command.x, 512);
        last.y = qBound(-512, last.y + command.y, 512);
    } else if (queue.size() < 12) queue.enqueue(command);
    next();
}

void Desktop::next() {
    if (!active() || queue.isEmpty() || process.state() != QProcess::NotRunning) return;
    if (QApplication::activeModalWidget() || QApplication::activePopupWidget()) {
        queue.clear();
        return;
    }
    const auto command = queue.dequeue();
    auto args = arguments(command);
    if (args.isEmpty()) return;
    const QString app = args.takeFirst();
    cancelled = false;
    deadline.start(3000);
    process.start(app, args);
    if (command.op == "text") process.write(command.text.toUtf8());
    process.closeWriteChannel();
}

void Desktop::confirmAction(QString operation) {
    if (!connected() || active() || operation != requested || operation.isEmpty()) return;
    requested.clear();
    if (applications.contains(operation)) {
        if (!QProcess::startDetached(applications.value(operation), {})) emit status("Cannot start the approved application.");
    } else if (systemCalls.contains(operation)) {
        auto request = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1",
            "org.freedesktop.login1.Manager", systemCalls.value(operation));
        request << false;
        auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(request, 5000), this);
        connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
            if (watcher->isError()) emit status("System action unavailable or denied by Linux.");
            watcher->deleteLater();
        });
    }
}
}
