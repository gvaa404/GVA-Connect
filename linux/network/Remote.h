#pragma once
#include <QJsonObject>
#include <QStringList>

namespace Glp {
struct RemoteAction {
    QString op;
    int x = 0, y = 0;
    QString text;
    static bool validGrant(const QStringList &actions);
    static bool parse(const QJsonObject &payload, RemoteAction &out);
};
}
