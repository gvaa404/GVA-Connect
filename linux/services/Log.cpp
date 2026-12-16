#include "Log.h"
#include "core/Settings.h"
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>

void Log::record(Event event) {
    static const char *events[] = {"startup", "shutdown", "settings_error", "playback_error",
                                   "link_started", "link_ended", "ready"};
    const auto dir = Settings::statePath();
    if (!QDir().mkpath(dir)) return;
    QFile file(dir + "/desktop.log");
    if (file.size() >= 256 * 1024) {
        const auto old = file.fileName() + ".1";
        QFile::remove(old);
        if (!QFile::rename(file.fileName(), old)) return;
    }
    if (!file.open(QIODevice::Append)) return;
    const QJsonObject item{{"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
                           {"event", events[static_cast<int>(event)]}};
    file.write(QJsonDocument(item).toJson(QJsonDocument::Compact) + '\n');
}
