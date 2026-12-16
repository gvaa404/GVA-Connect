#include "Mirror.h"
#include "network/Protocol.h"
#include <QFile>
#include <QRegularExpression>
#include <QStandardPaths>

namespace Remote {
namespace {
bool validSerial(const QString &serial) {
    static const QRegularExpression pattern(R"(\A[A-Za-z0-9][A-Za-z0-9_.:-]{0,159}\z)");
    return pattern.match(serial).hasMatch();
}
bool available(const QByteArray &help, const QByteArray &option) {
    return help.contains(" " + option + "=") || help.contains(" " + option + "\n") ||
           help.contains(" " + option + " ");
}
}

QList<Phone> Mirror::parseDevices(const QByteArray &lines, QString &problem) {
    QList<Phone> phones;
    problem.clear();
    for (const auto &line : lines.split('\n')) {
        const auto fields = line.simplified().split(' ');
        if (fields.size() < 2 || fields[0] == "List") continue;
        if (fields[1] == "unauthorized") problem = "Unlock the phone and approve USB debugging for this computer.";
        if (fields[1] == "offline") problem = "Phone offline. Reconnect it and refresh.";
        if (fields[1] == "no") problem = "ADB cannot access this phone. Check USB permissions.";
        const auto serial = QString::fromLatin1(fields[0]);
        if (fields[1] != "device" || !validSerial(serial) || phones.size() >= 32) continue;
        QString model = "Android";
        for (const auto &field : fields) if (field.startsWith("model:")) {
            const auto name = QString::fromLatin1(field.mid(6)).replace('_', ' ');
            if (Glp::validName(name)) model = name;
        }
        const bool wireless = serial.contains(':') || serial.contains("_adb-tls-connect");
        phones.append({serial, model + (wireless ? "   ·   Wireless" : "   ·   ADB") + "   ·   …" + serial.right(4)});
    }
    if (phones.isEmpty() && problem.isEmpty()) problem = "No authorized phone. Connect USB or use Wireless debugging.";
    return phones;
}

bool Mirror::validEndpoint(const QString &value) {
    const auto parts = value.split(':');
    if (parts.size() != 2) return false;
    const QHostAddress ip(parts.first());
    const int port = parts.last().toInt();
    return ip.protocol() == QAbstractSocket::IPv4Protocol && ip.toString() == parts.first() &&
           !ip.isLoopback() && Glp::reachable(ip) && port >= 1024 && port <= 65535 &&
           port != 5555 && QString::number(port) == parts.last();
}

QStringList Mirror::arguments(const QString &serial, const Options &options, const QByteArray &help) {
    if (!validSerial(serial) || !available(help, "--serial") ||
        options.size < 320 || options.size > 4096 || options.fps < 5 || options.fps > 120 ||
        options.bitrate < 1 || options.bitrate > 50) return {};
    QStringList args{"--serial=" + serial};
    if (!options.input) {
        if (!available(help, "--no-control")) return {};
        args << "--no-control";
    } else if (!available(help, "--no-clipboard-autosync")) return {};
    if (available(help, "--no-clipboard-autosync")) args << "--no-clipboard-autosync";
    if (available(help, "--no-audio")) args << "--no-audio";
    if (available(help, "--window-title")) args << "--window-title=GVA CONNECT • Phone";
    if (available(help, "--max-size")) args << "--max-size=" + QString::number(options.size);
    if (available(help, "--max-fps")) args << "--max-fps=" + QString::number(options.fps);
    for (const auto &flag : {"--video-bit-rate", "--bit-rate"}) {
        if (available(help, flag)) {
            args << QString(flag) + "=" + QString::number(options.bitrate) + "M";
            break;
        }
    }
    if (options.fullscreen && available(help, "--fullscreen")) args << "--fullscreen";
    return args;
}

bool Mirror::supports(const QByteArray &option) const { return available(capabilities, option); }

Mirror::Mirror(QObject *parent) : QObject(parent) {
    timeout.setSingleShot(true);
    probe.setStandardErrorFile(QProcess::nullDevice());
    connect(&timeout, &QTimer::timeout, this, [this] { probe.kill(); });
    connect(&probe, &QProcess::readyReadStandardOutput, this, &Mirror::collect);
    connect(&probe, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) complete(false);
    });
    connect(&probe, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        collect();
        complete(code == 0 && status == QProcess::NormalExit && !overflow);
    });
    player.setStandardErrorFile(QProcess::nullDevice());
    player.setStandardOutputFile(QProcess::nullDevice());
    connect(&player, &QProcess::started, this, [this] {
        emit running(true);
        emit status("scrcpy running. If a protected screen is blank, switch to an unprotected app on the phone.");
        emit changed();
    });
    connect(&player, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            emit status("Cannot start scrcpy. Check its installation.");
            emit changed();
        }
    });
    connect(&player, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        current.clear();
        emit running(false);
        emit status(stopping || (code == 0 && exit == QProcess::NormalExit)
            ? "Phone mirror closed." : "Mirror stopped. Check ADB authorization, USB or Wi-Fi and try a lower resolution.");
        emit changed();
    });
}

Mirror::~Mirror() {
    probe.disconnect(this);
    player.disconnect(this);
    if (busy()) probe.kill();
    if (active()) player.terminate();
}

void Mirror::run(Task next, const QString &tool, const QStringList &args, QByteArray input) {
    task = next;
    output.clear();
    overflow = false;
    waiting = true;
    timeout.start(task == Task::Pair ? 30000 : 14000);
    probe.start(tool, args);
    if (!input.isEmpty()) {
        probe.write(input);
        input.fill(0);
    }
    probe.closeWriteChannel();
    emit changed();
}

void Mirror::collect() {
    const auto data = probe.readAllStandardOutput();
    const int limit = task == Task::Screenshot ? 20 * 1024 * 1024 : 128 * 1024;
    if (output.size() + data.size() > limit) {
        overflow = true;
        probe.kill();
    } else output += data;
}

void Mirror::complete(bool ok) {
    if (!waiting) return;
    waiting = false;
    timeout.stop();
    if (task == Task::Version) {
        const auto match = QRegularExpression(R"(scrcpy ([0-9]+(?:\.[0-9]+)+))").match(QString::fromLatin1(output));
        installed = ok ? match.captured(1) : QString();
        if (!installed.isEmpty()) return run(Task::Help, "scrcpy", {"--help"});
    }
    if (task == Task::Help && ok) capabilities = output;
    if (task == Task::Help || task == Task::Version) return run(Task::Devices, "adb", {"devices", "-l"});
    if (task == Task::Devices) {
        QString problem;
        authorized = parseDevices(ok ? output : QByteArray(), problem);
        if (!ok) emit status("Could not query ADB. Check platform tools and try again.");
        else if (capabilities.isEmpty()) emit status("scrcpy is unavailable. Check the executable and server installation.");
        else if (!result.isEmpty()) emit status(result);
        else emit status(problem.isEmpty() ? "Authorized phone ready. Review the selected device before starting." : problem);
        result.clear();
    } else if (task == Task::Screenshot) {
        QFile file(outputPath);
        bool saved = ok && active() && output.startsWith(QByteArray::fromHex("89504e470d0a1a0a")) &&
                     output.endsWith(QByteArray::fromHex("49454e44ae426082")) &&
                     file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFile::ReadOwner | QFile::WriteOwner);
        if (saved && (file.write(output) != output.size() || !file.flush())) {
            file.remove();
            saved = false;
        }
        outputPath.clear();
        emit status(saved ? "Screenshot saved." : "Choose a new, writable PNG name and check the phone connection.");
    } else {
        if (task == Task::Pair) result = ok && output.contains("Successfully paired")
            ? "Paired. Connect using the phone's wireless debugging port." : "Pairing failed. Check the code and pairing port.";
        if (task == Task::Connect) result = ok && output.contains("connected to")
            ? "Wireless ADB connected." : "Connection failed. Use the connection port after pairing.";
        if (task == Task::Disconnect) result = ok ? "Wireless ADB disconnect requested." : "Could not disconnect wireless ADB.";
        return run(Task::Devices, "adb", {"devices", "-l"});
    }
    output.clear();
    emit changed();
}

void Mirror::refresh() {
    if (active() || busy()) return;
    authorized.clear();
    capabilities.clear();
    emit status("Checking scrcpy and authorized ADB devices…");
    run(Task::Version, "scrcpy", {"--version"});
}

void Mirror::wireless(const QString &op, const QString &address, const QString &code) {
    if (active() || busy()) return;
    if (!validEndpoint(address)) return emit status("Use the on-link private IPv4 and port shown by Wireless debugging.");
    if (op == "pair") {
        if (!QRegularExpression(R"(\A[0-9]{6}\z)").match(code).hasMatch())
            return emit status("Use the six-digit pairing code on your phone.");
        run(Task::Pair, "adb", {"pair", address}, code.toLatin1() + '\n');
    } else if (op == "connect" || op == "disconnect") {
        run(op == "connect" ? Task::Connect : Task::Disconnect, "adb", {op, address});
    }
}

void Mirror::start(const QString &serial, const Options &options) {
    if (active() || busy()) return;
    for (const auto &phone : authorized) if (phone.serial == serial) {
        const auto args = arguments(serial, options, capabilities);
        if (args.isEmpty()) return emit status("This scrcpy version does not support the requested mode.");
        stopping = false;
        current = serial;
        player.start("scrcpy", args);
        emit changed();
        return;
    }
    emit status("Select an authorized phone and refresh.");
}

void Mirror::capture(const QString &path) {
    if (!active() || busy() || path.isEmpty() || stopping) return;
    outputPath = path;
    run(Task::Screenshot, "adb", {"-s", current, "exec-out", "screencap", "-p"});
}

void Mirror::stop() {
    if (!active()) return;
    stopping = true;
    if (busy()) probe.kill();
    player.terminate();
    const auto pid = player.processId();
    QTimer::singleShot(2500, this, [this, pid] {
        if (stopping && active() && player.processId() == pid) player.kill();
    });
}
}
