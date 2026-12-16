#include "network/Discovery.h"
#include <QListWidget>
#include "Devices.h"
#include "files/Channel.h"
#include "Style.h"
#include "Code.h"
#include "network/Interfaces.h"
#include "services/Log.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QSpinBox>

using namespace Ui;
using namespace Glp;

namespace {
QString readable(QString id) {
    for (int i = 56; i > 0; i -= 8) id.insert(i, i == 32 ? "\n" : " ");
    return id;
}
}

Devices::Devices(const Settings &value, QWidget *parent)
    : QWidget(parent), settings(value), trust(Settings::dataPath()) {
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(14);
    auto *local = panel(box);
    local->addWidget(label("Local network", "section"));
    auto *top = new QHBoxLayout;
    local->addLayout(top);
    addresses = new QComboBox;
    addresses->setAccessibleName("Local listening interface");
    top->addWidget(addresses, 1);
    auto *reload = button("Refresh", "Network");
    top->addWidget(reload);
    scanButton = button("Find devices");
    top->addWidget(scanButton);
    connect(scanButton, &QPushButton::clicked, this, &Devices::scan);
    advertise = new QCheckBox("Advertise while listening on a private network");
    advertise->setToolTip("Avahi announces a random service name on local links. UDP uses the selected IPv4 subnet.");
    local->addWidget(advertise);
    connect(addresses, &QComboBox::currentIndexChanged, this, &Devices::updateControls);
    connect(reload, &QPushButton::clicked, this, &Devices::refresh);
    auto *actions = new QHBoxLayout;
    local->addLayout(actions);
    actions->addWidget(hostButton = button("Create invitation", "Plus", "primary"));
    actions->addWidget(joinButton = button("Enter invitation"));
    actions->addStretch();
    actions->addWidget(stopButton = button("Disconnect"));
    connect(hostButton, &QPushButton::clicked, this, [this] { invite(false); });
    connect(joinButton, &QPushButton::clicked, this, [this] { join(false); });
    connect(stopButton, &QPushButton::clicked, this, [this] { if (link) link->stop(); });
    status = label("Choose a private interface or use loopback for the Linux test peer.", "muted");
    status->setWordWrap(true);
    local->addWidget(status);
    local->addStretch();
    auto *known = panel(box);
    known->addWidget(label("Trusted devices", "section"));
    trusted = new QComboBox;
    trusted->setAccessibleName("Trusted device");
    known->addWidget(trusted);
    fingerprint = label("", "muted");
    fingerprint->setTextInteractionFlags(Qt::TextSelectableByMouse);
    known->addWidget(fingerprint);
    connect(trusted, &QComboBox::currentIndexChanged, this, &Devices::updateControls);
    auto *options = new QHBoxLayout;
    known->addLayout(options);
    options->addWidget(listenAgain = button("Listen for peer"));
    options->addWidget(connectAgain = button("Connect by IP"));
    options->addStretch();
    options->addWidget(grants = button("Permissions"));
    options->addWidget(remove = button("Forget"));
    connect(listenAgain, &QPushButton::clicked, this, [this] { invite(true); });
    connect(connectAgain, &QPushButton::clicked, this, [this] { join(true); });
    connect(grants, &QPushButton::clicked, this, &Devices::permissions);
    connect(remove, &QPushButton::clicked, this, &Devices::forget);
    known->addStretch();
    refresh();
}

void Devices::refresh() {
    auto current = addresses->currentData();
    addresses->clear();
    addresses->addItem("Loopback   ·   Linux development peer only", QHostAddress(QHostAddress::LocalHost).toString());
    for (const auto &entry : interfaces()) addresses->addItem(entry.display(), entry.address.toString());
    addresses->setCurrentIndex(qMax(0, addresses->findData(current)));
    auto selected = trusted->currentData();
    trusted->clear();
    for (const auto &id : trust.ids())
        if (validPin(id)) trusted->addItem(trust.name(id) + "   ·   " + id.left(12), id);
    if (!trusted->count()) trusted->addItem("No paired devices");
    trusted->setCurrentIndex(qMax(0, trusted->findData(selected)));
    updateControls();
}

void Devices::updateControls() {
    const auto id = trusted->currentData().toString();
    bool paired = validPin(id);
    trusted->setEnabled(paired);
    grants->setEnabled(paired);
    remove->setEnabled(paired);
    fingerprint->setText(paired ? readable(id) : "Pairing grants no access to files or remote controls.");
    for (auto *b : {hostButton, joinButton}) b->setEnabled(!link);
    for (auto *b : {listenAgain, connectAgain}) b->setEnabled(!link && paired);
    stopButton->setEnabled(bool(link));
    addresses->setEnabled(!link);
    const bool lan = addresses->currentIndex() > 0;
    scanButton->setEnabled(lan && !link);
    advertise->setEnabled(lan && !link);
}

Link *Devices::createLink() {
    if (link) return nullptr;
    auto identity = Identity::load(Settings::dataPath());
    if (!identity.valid()) {
        status->setText("Cannot open the desktop identity. Check ownership, key permissions and the system clock.");
        return nullptr;
    }
    link = new Link(identity, settings.name, this);
    link->enableRemote();
    auto *files = new Files::Channel(link);
    updateControls();
    connect(link, &Link::ended, this, [this](QString reason) {
        Log::record(Log::Event::LinkEnded);
        link->deleteLater();
        link.clear();
        status->setText(reason);
        emit connectionChanged({}, {});
        refresh();
    });
    connect(link, &Link::approvalNeeded, this, [this](QString name, QString pin) {
        auto *ask = new QMessageBox(QMessageBox::Question, "Verify the device",
            "Only approve if the fingerprint on the other screen matches exactly.\n\n"
            + name + "\n" + readable(pin), QMessageBox::Yes | QMessageBox::No, this);
        ask->setTextFormat(Qt::PlainText);
        ask->setDefaultButton(QMessageBox::No);
        ask->setAttribute(Qt::WA_DeleteOnClose);
        connect(ask, &QDialog::finished, link, [session = link](int result) {
            if (session) session->confirm(result == QMessageBox::Yes);
        });
        connect(link, &Link::ended, ask, &QDialog::reject);
        ask->open();
    });
    connect(link, &Link::authenticated, this, [this, files] {
        if (!trust.remember(link->peerId(), link->peerName())) {
            link->stop();
            status->setText("Could not save trust. Session closed.");
            return;
        }
        Log::record(Log::Event::LinkStarted);
        if (files->online()) emit filesReady(files);
        if (link->supportsRemote()) emit controlsReady(link);
        status->setText("Connected to " + link->peerName() + "   ·   " + link->peerAddress() + "   ·   TLS 1.3");
        emit connectionChanged(link->peerName(), status->text());
        refresh();
        trusted->setCurrentIndex(trusted->findData(link->peerId()));
    });
    connect(link, &Link::latency, this, [this](int ms) {
        status->setText(QString("Connected to %1   ·   %2   ·   TLS 1.3   ·   %3 ms")
                        .arg(link->peerName(), link->peerAddress()).arg(ms));
        emit connectionChanged(link->peerName(), status->text());
    });
    return link;
}

void Devices::invite(bool reconnect) {
    auto *session = createLink();
    if (!session) return;
    auto target = reconnect ? trusted->currentData().toString() : QString();
    const auto code = session->host(QHostAddress(addresses->currentData().toString()), settings.port, target);
    if (!code.port) return;
    status->setText("Listening for one connection on " + code.address.toString() + "   ·   Port " +
                    QString::number(code.port) + "   ·   Expires in two minutes");
    if (advertise->isChecked() && !code.address.isLoopback()) {
        auto *discovery = new Discovery(session);
        connect(session, &Link::approvalNeeded, discovery, &Discovery::stop);
        connect(session, &Link::authenticated, discovery, &Discovery::stop);
        connect(session, &Link::ended, discovery, &Discovery::stop);
        connect(discovery, &Discovery::unavailable, this, [this](QString warning) { status->setText(warning); });
        discovery->publish(code.address, code.port, settings.discoveryPort);
    }
    if (reconnect) return;
    auto *dialog = new QDialog(this);
    dialog->setWindowTitle("Private GLP invitation");
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    auto *box = new QVBoxLayout(dialog);
    auto *qr = label("");
    qr->setPixmap(QPixmap::fromImage(renderCode(code.encode())));
    qr->setAccessibleName("Single-use pairing QR code");
    box->addWidget(qr, 0, Qt::AlignHCenter);
    box->addWidget(label("Keep this code private. It expires in two minutes.", "section"));
    box->addWidget(label(code.address.toString() + "   ·   TCP " + QString::number(code.port), "muted"));
    auto *text = new QLineEdit(code.encode());
    text->setReadOnly(true);
    text->setAccessibleName("Private invitation text");
    box->addWidget(text);
    auto *cancel = button("Cancel invitation");
    box->addWidget(cancel);
    connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
    connect(session, &Link::approvalNeeded, dialog, &QDialog::accept);
    connect(session, &Link::ended, dialog, &QDialog::accept);
    connect(dialog, &QDialog::rejected, session, &Link::stop);
    dialog->open();
}

void Devices::join(bool reconnect) {
    auto local = Identity::load(Settings::dataPath());
    if (!local.valid()) return status->setText("Cannot open the local device identity.");
    QDialog dialog(this);
    dialog.setWindowTitle(reconnect ? "Connect to trusted device" : "Pair with another desktop");
    auto *box = new QVBoxLayout(&dialog);
    auto *text = new QLineEdit;
    auto *port = new QSpinBox;
    port->setRange(1024, 65535);
    port->setValue(settings.port);
    auto *form = new QFormLayout;
    box->addLayout(form);
    form->addRow(reconnect ? "Local IP address" : "Private invitation", text);
    if (reconnect) {
        form->addRow("Port", port);
        text->setText(lastAddress);
        if (lastPort) port->setValue(lastPort);
    }
    else {
        delete port;
        text->setEchoMode(QLineEdit::Password);
        text->setMaxLength(240);
    }
    box->addWidget(label("Your device fingerprint", "section"));
    box->addWidget(label(readable(local.fingerprint()), "muted"));
    box->addWidget(label("Verify this on the host before approval. Use only a trusted source.", "small"));
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    box->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    Invitation invite;
    if (reconnect) {
        invite = {QHostAddress(text->text().trimmed()), quint16(port->value()), trusted->currentData().toString(), {}};
    } else {
        invite = Invitation::parse(text->text().trimmed());
        if (!invite.valid()) return status->setText("Invalid invitation. Ask for a fresh code.");
    }
    auto *session = createLink();
    if (!session) return;
    status->setText("Waiting for confirmation. Your fingerprint is\n" + readable(local.fingerprint()));
    session->join(invite);
}

void Devices::permissions() {
    const auto id = trusted->currentData().toString();
    QDialog dialog(this);
    dialog.setWindowTitle("Device permissions");
    auto *box = new QVBoxLayout(&dialog);
    box->addWidget(label("Saved permissions for " + trust.name(id), "section"));
    box->addWidget(label("Changing permissions stops sharing. Select a folder in Files to share again.", "muted"));
    QList<QCheckBox *> options;
    const auto saved = trust.grants(id);
    for (const auto &grant : Trust::permissions()) {
        auto *option = new QCheckBox(grant);
        option->setChecked(saved.contains(grant));
        if (!QStringList{"Browse files", "Read files", "Write files", "Delete files", "Stream media"}.contains(grant)) {
            option->setEnabled(false);
            option->setToolTip(grant == "Remote input" || grant == "System power"
                ? "Use Remote Control to grant access for this session only." : "Unavailable in this build");
        }
        options.append(option);
        box->addWidget(option);
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
    box->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    QStringList chosen;
    for (auto *option : options) if (option->isChecked()) chosen << option->text();
    if (link && link->peerId() == id) {
        if (auto *session = link->findChild<Files::Channel *>()) session->unshare();
        if (link && link->remoteActive()) link->grantRemote({});
    }
    if (!trust.setGrants(id, chosen)) status->setText("Cannot save device permissions.");
}

void Devices::forget() {
    const auto id = trusted->currentData().toString();
    if (QMessageBox::question(this, "Forget device", "Revoke this device and clear its saved permissions?",
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    if (link) link->stop();
    if (!trust.forget(id)) status->setText("Cannot clear trust. Check local data permissions.");
    refresh();
}

void Devices::scan() {
    QDialog dialog(this);
    dialog.setWindowTitle("Find devices");
    auto *box = new QVBoxLayout(&dialog);
    auto *hint = label("Looking for nearby GLP listeners…", "section");
    box->addWidget(hint);
    auto *list = new QListWidget;
    list->setAccessibleName("Unverified local addresses");
    box->addWidget(list);
    box->addWidget(label("Addresses are unverified. Pair new devices with a private invitation.", "muted"));
    auto *use = button("Use address for trusted device");
    use->setEnabled(false);
    box->addWidget(use);
    auto *close = button("Close");
    box->addWidget(close);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::reject);
    connect(use, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(list, &QListWidget::currentRowChanged, &dialog, [=](int row) {
        use->setEnabled(row >= 0 && trusted->isEnabled());
    });
    Discovery discovery;
    connect(&discovery, &Discovery::found, &dialog, [=](QHostAddress address, quint16 port) {
        auto *entry = new QListWidgetItem(address.toString() + "   ·   Port " + QString::number(port), list);
        entry->setData(Qt::UserRole, address.toString());
        entry->setData(Qt::UserRole + 1, port);
    });
    connect(&discovery, &Discovery::unavailable, hint, &QLabel::setText);
    connect(&discovery, &Discovery::finished, &dialog, [=] {
        hint->setText(list->count() ? "Local listeners" : "No devices found. Try a private invitation.");
    });
    discovery.browse(QHostAddress(addresses->currentData().toString()), settings.discoveryPort);
    if (dialog.exec() != QDialog::Accepted || !list->currentItem()) return;
    lastAddress = list->currentItem()->data(Qt::UserRole).toString();
    lastPort = list->currentItem()->data(Qt::UserRole + 1).toUInt();
    join(true);
}
