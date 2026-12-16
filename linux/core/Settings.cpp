#include "Settings.h"
#include <QDir>
#include <QHostInfo>
#include <QStandardPaths>

QString Settings::configPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + "/gva-connect/settings.ini";
}

QString Settings::dataPath() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/gva-connect";
}

QString Settings::statePath() {
    auto state = qEnvironmentVariable("XDG_STATE_HOME");
    if (!QDir::isAbsolutePath(state)) state = QDir::homePath() + "/.local/state";
    return state + "/gva-connect";
}

Settings Settings::defaults() {
    auto downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (!QDir(downloads).exists()) downloads = QDir::homePath();
    auto host = QHostInfo::localHostName().left(48);
    return {host.isEmpty() ? "Linux" : host, "Dark", downloads};
}

Settings Settings::read(const QString &path) {
    QSettings file(path, QSettings::IniFormat);
    auto s = defaults();
    const auto name = file.value("device/name").toString().trimmed();
    if (!name.isEmpty()) s.name = name.left(48);
    const auto theme = file.value("ui/theme").toString();
    if (QStringList{"Dark", "Light", "System"}.contains(theme)) s.theme = theme;
    const auto download = file.value("files/downloads").toString();
    if (QDir::isAbsolutePath(download) && QDir(download).exists()) s.downloads = download;
    const auto port = file.value("network/port").toInt();
    if (port >= 1024 && port <= 65535) s.port = port;
    const auto udp = file.value("network/discoveryPort").toInt();
    if (udp >= 1024 && udp <= 65535) s.discoveryPort = udp;
    s.tray = file.value("ui/tray", true).toBool();
    s.minimizeToTray = s.tray && file.value("ui/minimize", false).toBool();
    return s;
}

bool Settings::write(const QString &path) const {
    QSettings file(path, QSettings::IniFormat);
    file.setValue("device/name", name);
    file.setValue("ui/theme", theme);
    file.setValue("ui/tray", tray);
    file.setValue("ui/minimize", minimizeToTray);
    file.setValue("files/downloads", downloads);
    file.setValue("network/port", port);
    file.setValue("network/discoveryPort", discoveryPort);
    file.sync();
    return file.status() == QSettings::NoError;
}
