#include "Preferences.h"
#include "Style.h"
#include "network/Protocol.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QSystemTrayIcon>

using namespace Ui;

Preferences::Preferences(const Settings &current, QWidget *parent) : QWidget(parent) {
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(16);
    auto *general = panel(box);
    general->addWidget(label("Desktop preferences", "section"));
    auto *form = new QFormLayout;
    form->setHorizontalSpacing(28);
    form->setVerticalSpacing(14);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    general->addLayout(form);
    auto *name = new QLineEdit;
    name->setMaxLength(48);
    name->setObjectName("deviceName");
    form->addRow("Device &name", name);
    auto *theme = new QComboBox;
    theme->addItems({"Dark", "Light", "System"});
    theme->setObjectName("theme");
    form->addRow("&Appearance", theme);
    auto *downloads = new QLineEdit;
    downloads->setReadOnly(true);
    downloads->setAccessibleName("Downloads location");
    auto *choose = button("Choose…");
    auto *row = new QHBoxLayout;
    row->addWidget(downloads);
    row->addWidget(choose);
    form->addRow("Downloads shortcut", row);
    connect(choose, &QPushButton::clicked, this, [=] {
        auto path = QFileDialog::getExistingDirectory(this, "Choose local downloads folder", downloads->text());
        if (!path.isEmpty()) downloads->setText(path);
    });
    auto *port = new QSpinBox;
    port->setRange(1024, 65535);
    port->setToolTip("Applied when starting the next invitation");
    auto *udp = new QSpinBox;
    udp->setRange(1024, 65535);
    form->addRow("GLP &port", port);
    form->addRow("Discovery UDP port", udp);
    auto *tray = new QCheckBox("Show the system tray icon");
    auto *minimize = new QCheckBox("Minimize to the tray");
    form->addRow("Desktop integration", tray);
    form->addRow("", minimize);
    connect(tray, &QCheckBox::toggled, minimize, &QCheckBox::setEnabled);
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        form->addRow("", label("This session has no system tray.", "small"));
    auto load = [=](Settings s) {
        name->setText(s.name);
        theme->setCurrentText(s.theme);
        downloads->setText(s.downloads);
        port->setValue(s.port);
        udp->setValue(s.discoveryPort);
        tray->setChecked(s.tray);
        minimize->setEnabled(s.tray);
        minimize->setChecked(s.minimizeToTray);
    };
    load(current);
    general->addStretch();
    auto *actions = new QHBoxLayout;
    auto *status = label("", "muted");
    auto *reset = button("Reset settings");
    auto *save = button("Save changes", "", "primary");
    actions->addWidget(reset);
    actions->addStretch();
    actions->addWidget(status);
    actions->addWidget(save);
    box->addLayout(actions);
    connect(save, &QPushButton::clicked, this, [=] {
        Settings value{name->text().trimmed(), theme->currentText(), downloads->text(),
                       quint16(port->value()), tray->isChecked(), tray->isChecked() && minimize->isChecked()};
        value.discoveryPort = quint16(udp->value());
        if (!Glp::validName(value.name)) {
            name->setFocus();
            return status->setText("Enter a valid device name.");
        }
        if (!QDir(value.downloads).exists()) return status->setText("Choose an existing folder.");
        if (!value.write(Settings::configPath())) return status->setText("Cannot write settings.");
        emit saved(value);
        status->setText("Settings saved");
    });
    connect(reset, &QPushButton::clicked, this, [=] {
        if (QMessageBox::question(this, "Reset settings", "Restore desktop defaults? Paired devices will be kept.",
                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes) {
            load(Settings::defaults());
            save->click();
        }
    });
}
