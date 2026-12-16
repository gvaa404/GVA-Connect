#include "RemotePanel.h"
#include "Style.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>
#include <QStandardPaths>

using namespace Ui;

namespace {
QLabel *hint(const QString &message) {
    auto *item = label(message, "muted");
    item->setWordWrap(true);
    return item;
}

QSpinBox *number(const QString &name, int minimum, int maximum, int value, const QString &unit) {
    auto *field = new QSpinBox;
    field->setAccessibleName(name);
    field->setRange(minimum, maximum);
    field->setValue(value);
    field->setSuffix(" " + unit);
    return field;
}
}

RemotePanel::RemotePanel(QWidget *parent) : QTabWidget(parent) {
    addTab(phonePage(), "Phone screen");
    addTab(computerPage(), "Control this computer");
    updatePhone();
    updateComputer();
}

void RemotePanel::showEvent(QShowEvent *event) {
    QTabWidget::showEvent(event);
    if (!mirror.active() && !mirror.busy()) mirror.refresh();
}

QWidget *RemotePanel::phonePage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 12, 0, 0);
    auto *box = panel(layout);
    auto *header = new QHBoxLayout;
    header->addWidget(label("Mirror an Android phone", "section"));
    header->addStretch();
    header->addWidget(tool = label("", "muted"));
    box->addLayout(header);
    box->addWidget(hint("Connect a USB data cable and approve debugging on the phone, or pair with Android Wireless debugging. This uses ADB separately from file sharing."));
    auto *deviceRow = new QHBoxLayout;
    deviceRow->addWidget(devices = new QComboBox, 1);
    devices->setAccessibleName("Authorized Android device");
    deviceRow->addWidget(reload = button("Refresh", "Network"));
    deviceRow->addWidget(connectWifi = button("Wireless debugging…"));
    box->addLayout(deviceRow);
    auto *quality = new QGridLayout;
    quality->addWidget(label("Longest edge"), 0, 0);
    quality->addWidget(label("Frame rate"), 0, 1);
    quality->addWidget(label("Video bitrate"), 0, 2);
    quality->addWidget(sizeLimit = number("Longest edge", 320, 4096, 1280, "px"), 1, 0);
    sizeLimit->setSingleStep(160);
    quality->addWidget(fps = number("Frame rate", 5, 120, 30, "fps"), 1, 1);
    fps->setSingleStep(5);
    quality->addWidget(bitrate = number("Video bitrate", 1, 50, 6, "Mbps"), 1, 2);
    box->addLayout(quality);
    auto *options = new QHBoxLayout;
    options->addWidget(input = new QCheckBox("Allow mouse and keyboard on the phone"));
    options->addWidget(fullscreen = new QCheckBox("Start fullscreen"));
    box->addLayout(options);
    box->addWidget(hint("View only by default. In the mirror, Left Alt + F toggles fullscreen. With input enabled, use Left Alt + H for Home, B for Back, S for Recents and R to rotate."));
    box->addStretch();
    box->addWidget(phoneState = hint("Check for an authorized phone."));
    auto *actions = new QHBoxLayout;
    actions->addWidget(start = button("Start mirror", "Remote Control", "primary"));
    actions->addWidget(capture = button("Save screenshot…"));
    actions->addStretch();
    actions->addWidget(finish = button("Stop mirror"));
    box->addLayout(actions);
    connect(&mirror, &Remote::Mirror::status, phoneState, &QLabel::setText);
    connect(&mirror, &Remote::Mirror::changed, this, &RemotePanel::updatePhone);
    connect(reload, &QPushButton::clicked, &mirror, &Remote::Mirror::refresh);
    connect(connectWifi, &QPushButton::clicked, this, &RemotePanel::wireless);
    connect(finish, &QPushButton::clicked, &mirror, &Remote::Mirror::stop);
    connect(start, &QPushButton::clicked, this, [this] {
        const auto serial = devices->currentData().toString();
        Remote::Options options{sizeLimit->value(), fps->value(), bitrate->value(),
                                fullscreen->isChecked(), input->isChecked()};
        if (options.input && QMessageBox::question(this, "Allow phone control?",
                "Allow mouse and keyboard input on " + devices->currentText() +
                " until the mirror closes? Only approve a device you recognize.",
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
        input->setChecked(false);
        mirror.start(serial, options);
    });
    connect(capture, &QPushButton::clicked, this, [this] {
        const auto directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        const auto path = QFileDialog::getSaveFileName(this, "Save phone screenshot to a new PNG",
            directory + "/GVA-screenshot.png", "PNG image (*.png)");
        if (!path.isEmpty()) mirror.capture(path.endsWith(".png", Qt::CaseInsensitive) ? path : path + ".png");
    });
    return page;
}

void RemotePanel::updatePhone() {
    const bool idle = !mirror.busy() && !mirror.active();
    const auto selected = devices->currentData().toString();
    devices->clear();
    for (const auto &phone : mirror.devices()) devices->addItem(phone.label, phone.serial);
    const bool found = devices->count() != 0;
    if (!found) devices->addItem("No authorized device");
    const int index = devices->findData(selected);
    if (index >= 0) devices->setCurrentIndex(index);
    tool->setText(mirror.version().isEmpty() ? QString() : "scrcpy " + mirror.version());
    devices->setEnabled(idle && found);
    reload->setEnabled(idle);
    connectWifi->setEnabled(idle);
    finish->setEnabled(mirror.active());
    capture->setEnabled(mirror.active() && !mirror.busy());
    start->setEnabled(idle && found && mirror.supports("--serial") && mirror.supports("--no-control"));
    input->setEnabled(idle && mirror.supports("--no-clipboard-autosync"));
    if (!input->isEnabled()) input->setChecked(false);
    fullscreen->setEnabled(idle && mirror.supports("--fullscreen"));
    sizeLimit->setEnabled(idle && mirror.supports("--max-size"));
    fps->setEnabled(idle && mirror.supports("--max-fps"));
    bitrate->setEnabled(idle && (mirror.supports("--video-bit-rate") || mirror.supports("--bit-rate")));
}

void RemotePanel::wireless() {
    QDialog dialog(this);
    dialog.setWindowTitle("Android Wireless debugging");
    dialog.setMinimumWidth(400);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(hint("Use Wireless debugging on a trusted Wi-Fi network. Pair with the temporary port and code first. For Connect, enter the separate port shown on the main debugging screen."));
    auto *form = new QFormLayout;
    auto *action = new QComboBox;
    action->addItem("Pair new device", "pair");
    action->addItem("Connect paired device", "connect");
    action->addItem("Disconnect wireless ADB", "disconnect");
    auto *endpoint = new QLineEdit;
    endpoint->setMaxLength(21);
    endpoint->setPlaceholderText("Private IPv4 address and port");
    auto *pairing = new QLineEdit;
    pairing->setMaxLength(6);
    pairing->setEchoMode(QLineEdit::Password);
    form->addRow("Action", action);
    form->addRow("IP and port", endpoint);
    form->addRow("Pairing code", pairing);
    connect(action, &QComboBox::currentIndexChanged, &dialog, [pairing](int row) {
        pairing->clear();
        pairing->setEnabled(row == 0);
    });
    layout->addLayout(form);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() == QDialog::Accepted) {
        mirror.wireless(action->currentData().toString(), endpoint->text().trimmed(), pairing->text());
        pairing->clear();
    }
}

QWidget *RemotePanel::computerPage() {
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 12, 0, 0);
    auto *box = panel(layout);
    box->addWidget(label("Use the phone as a remote", "section"));
    box->addWidget(hint("Choose what this connected phone can do for up to 10 minutes. Mouse and keyboard affect the focused desktop. System actions and opening apps require a second confirmation here."));
    auto *grid = new QGridLayout;
    for (const auto &group : Remote::Desktop::groups()) {
        auto *option = new QCheckBox(group.label);
        grid->addWidget(option, groups.size() / 2, groups.size() % 2);
        groups.append({option, group.actions});
    }
    box->addLayout(grid);
    box->addWidget(hint("Only installed controls appear. Touchpad and keyboard need X11 and xdotool. Media needs a running MPRIS player."));
    box->addStretch();
    box->addWidget(computerState = hint(""));
    auto *buttons = new QHBoxLayout;
    buttons->addWidget(allow = button("Allow for this session", "Remote Control", "primary"));
    buttons->addStretch();
    buttons->addWidget(revoke = button("Stop control"));
    box->addLayout(buttons);
    connect(revoke, &QPushButton::clicked, &desktop, &Remote::Desktop::stop);
    connect(allow, &QPushButton::clicked, this, [this] {
        QStringList actions, names;
        for (const auto &group : groups) if (group.first->isChecked()) {
            actions.append(group.second);
            names << group.first->text();
        }
        if (actions.isEmpty()) return computerState->setText("Choose at least one control.");
        if (!desktop.connected() || desktop.active()) return;
        auto *dialog = new QMessageBox(QMessageBox::Question, "Confirm remote control",
            "Allow " + desktop.peer() + " to use the following controls on this desktop for up to 10 minutes?\n\n" +
            names.join("\n"), QMessageBox::Yes | QMessageBox::No, this);
        dialog->setTextFormat(Qt::PlainText);
        dialog->setDefaultButton(QMessageBox::No);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        // A new session may have the same display name. Invalidate the prompt on any session change.
        connect(&desktop, &Remote::Desktop::changed, dialog, &QDialog::reject);
        connect(dialog, &QDialog::finished, this, [this, actions, dialog](int result) {
            disconnect(&desktop, nullptr, dialog, nullptr);
            if (result == QMessageBox::Yes) desktop.grant(actions);
        });
        QTimer::singleShot(30000, dialog, &QDialog::reject);
        dialog->open();
    });
    connect(&desktop, &Remote::Desktop::changed, this, &RemotePanel::updateComputer);
    connect(&desktop, &Remote::Desktop::status, computerState, &QLabel::setText);
    connect(&desktop, &Remote::Desktop::confirm, this, &RemotePanel::requestConfirmation);
    return page;
}

void RemotePanel::updateComputer() {
    const bool connected = desktop.connected(), active = desktop.active();
    for (const auto &group : groups) {
        group.first->setEnabled(connected && !active);
        if (!active) group.first->setChecked(false);
    }
    allow->setEnabled(connected && !active);
    revoke->setEnabled(active);
    computerState->setText(!connected ? "Connect an updated phone in Devices to enable these controls." :
        active ? "Remote control active for " + desktop.peer() + ". Use Stop control to revoke immediately." :
                 "Connected to " + desktop.peer() + ". Remote control is off.");
}

void RemotePanel::requestConfirmation(const QString &operation) {
    static const QHash<QString, QString> names{
        {"files","open the file manager"}, {"calculator","open Calculator"}, {"lock","lock the screen"},
        {"shutdown","shut down the computer"}, {"suspend","suspend the computer"}, {"restart","restart the computer"}};
    if (!names.contains(operation)) return;
    auto *dialog = new QMessageBox(QMessageBox::Question, "Confirm on this computer",
        desktop.peer() + " requested permission to " + names.value(operation) +
        ". Remote control has stopped. Continue?", QMessageBox::Yes | QMessageBox::No, this);
    dialog->setTextFormat(Qt::PlainText);
    dialog->setDefaultButton(QMessageBox::No);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    connect(&desktop, &Remote::Desktop::changed, dialog, &QDialog::reject);
    connect(dialog, &QDialog::finished, this, [this, operation](int result) {
        if (result == QMessageBox::Yes) desktop.confirmAction(operation);
    });
    QTimer::singleShot(30000, dialog, &QDialog::reject);
    dialog->open();
}
