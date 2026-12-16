#include "Style.h"
#include <QApplication>
#include <QFile>
#include <QFrame>
#include <QPixmap>

namespace {
QString accent, muted;
const QHash<QString, QString> paths{
    {"Overview", "M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 14h7v7h-7z"},
    {"Devices", "M11 17H3V4h16v3 M6 20h5 M8 17v3 M14 9h8v13h-8z M17 19h2"},
    {"Files", "M2 6q0-2 2-2h5l3 3h8q2 0 2 2v9q0 2-2 2H4q-2 0-2-2z M2 10h20"},
    {"Media", "M21 12a9 9 0 1 1-18 0 9 9 0 1 1 18 0 M10 8l6 4-6 4z"},
    {"Remote Control", "M2 4h20v13H2z M8 21h8 M12 17v4 M8 8l3 3-3 3 M13 14h4"},
    {"Clipboard", "M8 5H5v16h14V5h-3 M8 3h8v4H8z M9 12h6 M9 16h4"},
    {"Notifications", "M3 17h18l-2-3v-4a7 7 0 0 0-14 0v4z M10 20q2 3 4 0 M12 2v1"},
    {"Transfers", "M6 3v17m-4-4 4 4 4-4 M18 21V4m-4 4 4-4 4 4"},
    {"Settings", "M4 7h5m4 0h7 M4 17h9m4 0h3 M13 7a2 2 0 1 1-4 0 2 2 0 1 1 4 0 M17 17a2 2 0 1 1-4 0 2 2 0 1 1 4 0"},
    {"Network", "M2 8q10-9 20 0 M5 12q7-6 14 0 M8 16q4-3 8 0 M12 20h.1"},
    {"Back", "M15 5l-7 7 7 7"}, {"Forward", "M9 5l7 7-7 7"},
    {"Up", "M5 11l7-7 7 7 M12 4v16"},
    {"Home", "M3 11l9-8 9 8v10h-7v-7h-4v7H3z"},
    {"Plus", "M4 12h16 M12 4v16"},
    {"Disk", "M3 14l3-9h12l3 9v5H3z M3 14h18 M17 16.5h.1"},
    {"List", "M4 6h1m4 0h11M4 12h1m4 0h11M4 18h1m4 0h11"}
};
}

QIcon Ui::icon(const QString &name, const QString &color) {
    const QString svg = QString("<svg xmlns='http://www.w3.org/2000/svg' width='48' height='48' viewBox='0 0 24 24'>"
        "<path fill='none' stroke='%1' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round' d='%2'/></svg>")
        .arg(color.isEmpty() ? accent : color, paths.value(name));
    QPixmap pix;
    pix.loadFromData(svg.toUtf8(), "SVG");
    QIcon result(pix);
    result.addPixmap(pix, QIcon::Disabled);
    return result;
}

static void paintIcon(QPushButton *b) {
    const auto symbol = b->property("symbol").toString();
    if (symbol.isEmpty()) return;
    auto color = b->objectName() == "primary" ? "#ffffff" : accent;
    if (b->objectName() == "nav" && !b->isChecked()) color = muted;
    b->setIcon(Ui::icon(symbol, color));
}

void Ui::applyTheme(const QString &name) {
    static const auto system = qApp->palette();
    const bool dark = name == "Dark" || (name == "System" && system.window().color().lightness() < 128);
    QFile source(":/theme.qss");
    source.open(QIODevice::ReadOnly);
    QString sheet = QString::fromUtf8(source.readAll());
    auto token = [&](QString key, QString night, QString day) {
        QString color = dark ? night : day;
        sheet.replace("@" + key, color);
        return QColor(color);
    };
    QPalette palette = system;
    const auto fg = token("fg", "#eef2f8", "#182338");
    const auto bg = token("bg", "#12151b", "#f4f6fa");
    const auto field = token("field", "#191e26", "#ffffff");
    const auto button = token("button", "#252c37", "#f7f9fc");
    const auto disabled = token("disabled", "#8791a1", "#657082");
    token("panel", "#1a1f28", "#ffffff");
    token("line", "#303744", "#d7deea");
    token("hero", "#192437", "#eaf2ff");
    token("edge", "#2c4161", "#c9dcff");
    token("selected", "#223b62", "#deebff");
    token("hover", "#293342", "#edf2fa");
    accent = token("accent", "#8bbaff", "#174fb6").name();
    muted = token("muted", "#acb7c9", "#506079").name();
    palette.setColor(QPalette::Window, bg);
    palette.setColor(QPalette::Base, field);
    palette.setColor(QPalette::Button, button);
    for (auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) {
        palette.setColor(role, fg);
        palette.setColor(QPalette::Disabled, role, disabled);
    }
    palette.setColor(QPalette::Highlight, QColor("#2662dc"));
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::PlaceholderText, QColor(muted));
    qApp->setPalette(palette);
    qApp->setStyleSheet(sheet);
    for (auto *w : qApp->allWidgets())
        if (auto *b = qobject_cast<QPushButton *>(w)) paintIcon(b);
}

QLabel *Ui::label(const QString &text, const QString &role) {
    auto *l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setObjectName(role);
    return l;
}

QPushButton *Ui::button(const QString &text, const QString &symbol, const QString &role) {
    auto *b = new QPushButton((!text.isEmpty() && !symbol.isEmpty() ? "  " : "") + text);
    b->setObjectName(role);
    b->setAccessibleName(text.isEmpty() ? symbol : text);
    b->setCursor(Qt::PointingHandCursor);
    b->setProperty("symbol", symbol);
    b->setIconSize(role == "action" ? QSize(24, 24) : QSize(19, 19));
    paintIcon(b);
    QObject::connect(b, &QPushButton::toggled, b, [b] { paintIcon(b); });
    return b;
}

QVBoxLayout *Ui::panel(QBoxLayout *layout) {
    auto *frame = new QFrame;
    frame->setObjectName("panel");
    layout->addWidget(frame, 1);
    auto *box = new QVBoxLayout(frame);
    box->setContentsMargins(20, 18, 20, 18);
    box->setSpacing(10);
    return box;
}
