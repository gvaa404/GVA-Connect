#pragma once

#include <QSettings>
#include <QStringList>

struct Settings {
    QString name;
    QString theme;
    QString downloads;
    quint16 port = 45820;
    bool tray = true;
    bool minimizeToTray = false;

    static Settings defaults();
    static Settings read(const QString &path);
    bool write(const QString &path) const;
    static QString configPath();
    static QString dataPath();
    static QString statePath();
};
