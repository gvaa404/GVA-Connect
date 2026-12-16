#include "Remote.h"
#include <QRegularExpression>
#include <QSet>

namespace Glp {
namespace {
const QSet<QString> operations{
    "move", "left", "right", "double", "scroll_up", "scroll_down",
    "text", "backspace", "space", "arrow_left", "arrow_right",
    "previous", "play_pause", "next", "mute", "louder", "quieter",
    "dimmer", "brighter", "lock", "suspend", "restart", "shutdown", "files", "calculator"
};
}

bool RemoteAction::validGrant(const QStringList &actions) {
    QSet<QString> seen;
    for (const auto &op : actions) {
        if (!operations.contains(op) || seen.contains(op)) return false;
        seen.insert(op);
    }
    return true;
}

bool RemoteAction::parse(const QJsonObject &payload, RemoteAction &out) {
    const auto op = payload["op"].toString();
    static const QRegularExpression grant(R"(\Ag[1-9][0-9]{0,19}\z)");
    if ((!operations.contains(op) && op != "stop") || !grant.match(payload["grant"].toString()).hasMatch()) return false;
    out = {};
    out.op = op;
    if (op == "move") {
        out.x = payload["x"].toInt(513);
        out.y = payload["y"].toInt(513);
        return payload.size() == 4 && out.x >= -512 && out.x <= 512 && out.y >= -512 && out.y <= 512;
    }
    if (op != "text") return payload.size() == 2;
    out.text = payload["text"].toString();
    if (payload.size() != 3 || out.text.isEmpty() || out.text.toUtf8().size() > 256) return false;
    for (auto code : out.text.toUcs4())
        if (!QChar::isPrint(code) || code == 0x2028 || code == 0x2029) return false;
    return true;
}
}
