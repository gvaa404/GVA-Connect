#include "Player.h"
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>

Player::Player(QObject *parent) : QObject(parent) {
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    connect(&process, &QProcess::started, this, [this] {
        emit playing(streamName.isEmpty() ? QFileInfo(process.arguments().last()).fileName() : streamName);
    });
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) emit failed("Could not launch MPV. Check its installation.");
    });
    connect(&process, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        if (!stopping && (code || status != QProcess::NormalExit))
            emit failed("MPV could not play the selected file. Check its format and audio or video output.");
        else
            emit stopped();
    });
}

Player::~Player() {
    process.disconnect(this);
    if (active()) process.terminate();
}

bool Player::active() const { return process.state() != QProcess::NotRunning; }

bool Player::supports(const QString &path) {
    static const QStringList types{"mp4", "mkv", "webm", "mp3", "wav", "flac", "m4a", "ogg", "mov", "avi"};
    return types.contains(QFileInfo(path).suffix().toLower());
}

void Player::play(const QString &path) {
    if (active()) {
        emit failed("Stop the current playback before opening another file.");
        return;
    }
    const QFileInfo file(path);
    const auto executable = QStandardPaths::findExecutable("mpv");
    if (executable.isEmpty()) return emit failed("MPV is missing. Install mpv to play local media.");
    if (!file.isFile() || !file.isReadable() || !supports(path))
        return emit failed("Choose a readable local audio or video file.");
    stopping = false;
    streamName.clear();
    process.start(executable, {"--no-config", "--load-scripts=no", "--ytdl=no",
        "--access-references=no", "--force-window=yes", "--", file.absoluteFilePath()});
}

void Player::stop() {
    if (!active()) return;
    stopping = true;
    process.terminate();
    auto pid = process.processId();
    QTimer::singleShot(2000, this, [this, pid] {
        if (stopping && active() && process.processId() == pid) process.kill();
    });
}

void Player::playStream(const QString &name, const QByteArray &url, const QByteArray &token) {
    const auto executable = QStandardPaths::findExecutable("mpv");
    if (active() || executable.isEmpty()) return emit failed("Stop current playback or check the MPV installation.");
    streamName = name;
    stopping = false;
    auto environment = QProcessEnvironment::systemEnvironment();
    for (auto key : environment.keys())
        if (key.endsWith("_proxy", Qt::CaseInsensitive)) environment.remove(key);
    process.setProcessEnvironment(environment);
    process.start(executable, {"--no-config", "--load-scripts=no", "--ytdl=no", "--access-references=no",
        "--force-window=yes", "--no-resume-playback", "--cache-on-disk=no", "--demuxer-max-bytes=8MiB",
        "--demuxer-max-back-bytes=2MiB", "--force-media-title=GVA CONNECT", "--include=/dev/stdin", "--", QString::fromLatin1(url)});
    // Keep the private bearer token out of process arguments and logs.
    process.write("http-header-fields=\"Authorization: Bearer " + token + "\"\n");
    process.closeWriteChannel();
}
