#include "Window.h"
#include "Style.h"
#include "Preferences.h"
#include "Devices.h"
#include "RemoteFiles.h"
#include "RemotePanel.h"
#include "TransferPage.h"
#include <QTabWidget>
#include "filemanager/Browser.h"
#include "network/Interfaces.h"
#include "services/Log.h"
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QFileDialog>
#include <QMenu>
#include <QProgressBar>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStorageInfo>
#include <QSystemTrayIcon>
#include <QTextDocument>
#include <QTimer>

using namespace Ui;

namespace {
const QStringList titles{"Overview", "Devices", "Files", "Media", "Remote Control",
                         "Clipboard", "Notifications", "Transfers", "Settings"};
QVBoxLayout *page(QWidget *widget) {
    auto *box = new QVBoxLayout(widget);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(14);
    return box;
}
}

Window::Window() {
    applyTheme(settings.theme);
    setWindowTitle("GVA CONNECT");
    setWindowIcon(QIcon(":/logo.svg"));
    resize(1100, 670);
    auto *base = new QWidget;
    base->setObjectName("base");
    setCentralWidget(base);
    auto *root = new QHBoxLayout(base);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);
    auto *rail = new QFrame;
    rail->setObjectName("rail");
    rail->setMinimumWidth(204);
    root->addWidget(rail);
    auto *side = new QVBoxLayout(rail);
    side->setContentsMargins(12, 16, 12, 16);
    side->setSpacing(5);
    auto *brand = new QHBoxLayout;
    brand->setContentsMargins(7, 0, 0, 20);
    brand->setSpacing(10);
    auto *logo = label("");
    logo->setPixmap(windowIcon().pixmap(34));
    brand->addWidget(logo);
    brand->addWidget(label("GVA CONNECT", "brand"), 1);
    side->addLayout(brand);
    nav = new QButtonGroup(this);
    for (int i = 0; i < titles.size(); ++i) {
        if (i == 8) side->addStretch();
        auto *b = button(titles[i], titles[i], "nav");
        side->addWidget(b);
        b->setCheckable(true);
        nav->addButton(b, i);
        if (i == 5 || i == 6) {
            b->setEnabled(false);
            b->setToolTip("Unavailable in this development build");
        } else {
            b->setShortcut(QKeySequence("Ctrl+" + QString::number(i+1)));
            b->setToolTip(titles[i] + "  (" + b->shortcut().toString() + ")");
        }
    }
    // Accessibility clients can toggle a navigation button without a mouse click.
    connect(nav, &QButtonGroup::idToggled, this, [this](int index, bool checked) {
        if (checked) selectPage(index);
    });
    auto *main = new QVBoxLayout;
    root->addLayout(main, 1);
    main->setSpacing(0);
    auto *header = new QFrame;
    header->setObjectName("bar");
    auto *top = new QHBoxLayout(header);
    top->setContentsMargins(26, 14, 26, 14);
    top->setSpacing(16);
    top->addWidget(title = label("", "title"));
    top->addStretch();
    top->addWidget(connection = label("●  Disconnected", "muted"));
    selector = new QComboBox;
    selector->setAccessibleName("Device");
    selector->setMinimumContentsLength(14);
    selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    selector->setMaximumWidth(260);
    selector->addItem("This computer");
    selector->addItem("Manage devices…");
    connect(selector, &QComboBox::activated, this, [this](int i) {
        if (i == 1) selectPage(1);
        if (i == 2) { selectPage(2); fileTabs->setCurrentIndex(1); }
        selector->setCurrentIndex(0);
    });
    top->addWidget(selector);
    main->addWidget(header);
    pages = new QStackedWidget;
    pages->setContentsMargins(26, 22, 26, 22);
    main->addWidget(pages, 1);
    pages->addWidget(overview());
    pages->addWidget(devices());
    auto *transfers = new TransferPage;
    fileTabs = new QTabWidget;
    fileTabs->addTab(browser = new Browser, "This computer");
    auto *remote = new RemoteFiles(settings, &player, transfers);
    fileTabs->addTab(remote, "Connected device");
    pages->addWidget(fileTabs);
    connect(devicePanel, &Devices::filesReady, this, [this, remote](Files::Channel *channel) {
        remote->attach(channel);
        fileTabs->setTabText(1, "Connected device");
    });
    connect(remote, &RemoteFiles::showTransfers, this, [this] { selectPage(7); });
    connect(remote, &RemoteFiles::showMedia, this, [this] { selectPage(3); });
    connect(browser, &Browser::mediaSelected, this, &Window::play);
    pages->addWidget(media());
    auto *controls = new RemotePanel;
    pages->addWidget(controls);
    connect(devicePanel, &Devices::controlsReady, &controls->desktop, &Remote::Desktop::attach);
    auto *prefs = new Preferences(settings);
    pages->addWidget(prefs);
    pages->addWidget(transfers);
    connect(prefs, &Preferences::saved, this, [this](Settings value) {
        settings = value;
        applyTheme(settings.theme);
        refresh();
    });
    tray = new QSystemTrayIcon(windowIcon(), this);
    tray->setToolTip("GVA CONNECT");
    auto *menu = new QMenu(this);
    auto restore = [this] { showNormal(); raise(); activateWindow(); };
    menu->addAction("Show GVA CONNECT", this, restore);
    menu->addAction("Quit", qApp, &QApplication::quit);
    tray->setContextMenu(menu);
    connect(tray, &QSystemTrayIcon::activated, this, [restore](auto reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) restore();
    });
    statusBar()->setSizeGripEnabled(false);
    statusBar()->addWidget(network = label(""), 1);
    auto *stopInput = button("Stop control");
    auto *stopMirror = button("Stop mirror");
    for (auto *stop : {stopInput, stopMirror}) {
        statusBar()->addPermanentWidget(stop);
        stop->hide();
    }
    connect(stopInput, &QPushButton::clicked, &controls->desktop, &Remote::Desktop::stop);
    connect(stopMirror, &QPushButton::clicked, &controls->mirror, &Remote::Mirror::stop);
    connect(&controls->desktop, &Remote::Desktop::changed, this, [controls, stopInput] {
        stopInput->setVisible(controls->desktop.active());
    });
    connect(&controls->mirror, &Remote::Mirror::running, stopMirror, &QWidget::setVisible);
    auto *panic = new QShortcut(QKeySequence("Ctrl+Shift+Esc"), this);
    connect(panic, &QShortcut::activated, &controls->desktop, &Remote::Desktop::stop);
    connect(panic, &QShortcut::activated, &controls->mirror, &Remote::Mirror::stop);
    shareIndicator = label("", "success");
    statusBar()->addPermanentWidget(shareIndicator);
    connect(remote, &RemoteFiles::sharingChanged, this, [this](QString description) {
        shareIndicator->setText(description.isEmpty() ? "" : "Sharing a folder");
        shareIndicator->setToolTip(description);
    });
    auto *activity = label("No active transfers");
    statusBar()->addPermanentWidget(activity);
    connect(transfers, &TransferPage::summary, this, [this, activity](QString status, QString latest) {
        activity->setText(status);
        recentTransfer->setText(latest.isEmpty() ? "No transfers yet" :
            recentTransfer->fontMetrics().elidedText(latest, Qt::ElideMiddle, 250));
        recentTransfer->setToolTip(latest.isEmpty() ? QString() : Qt::convertFromPlainText(latest));
    });
    selectPage(0);
}

void Window::changeEvent(QEvent *event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange && isMinimized() &&
        settings.minimizeToTray && tray->isVisible() && QSystemTrayIcon::isSystemTrayAvailable())
        QTimer::singleShot(0, this, [this] { if (isMinimized()) hide(); });
}

void Window::selectPage(int index) {
    if (!nav->button(index) || !nav->button(index)->isEnabled()) return;
    if (!nav->button(index)->isChecked()) return nav->button(index)->setChecked(true);
    title->setText(titles[index]);
    pages->setCurrentIndex(index == 8 ? 5 : index == 7 ? 6 : index);
    if (index == 0 || index == 1) refresh();
}

QWidget *Window::overview() {
    auto *widget = new QWidget;
    auto *box = page(widget);
    auto *hero = new QFrame;
    hero->setObjectName("hero");
    auto *row = new QHBoxLayout(hero);
    row->setContentsMargins(24, 15, 20, 15);
    auto *copy = new QVBoxLayout;
    copy->setSpacing(9);
    copy->addStretch();
    copy->addWidget(heroTitle = label("Connect a device", "headline"));
    heroDetail = label("Pair with a nearby desktop over a private network.", "muted");
    heroDetail->setWordWrap(true);
    copy->addWidget(heroDetail);
    copy->addSpacing(5);
    auto *manage = button("Manage devices", "Devices", "primary");
    copy->addWidget(manage, 0, Qt::AlignLeft);
    connect(manage, &QPushButton::clicked, this, [this] { selectPage(1); });
    copy->addStretch();
    row->addLayout(copy, 1);
    auto *art = label("");
    art->setPixmap(QIcon(":/connect.svg").pixmap(300, 141));
    row->addWidget(art);
    box->addWidget(hero);
    box->addSpacing(2);
    box->addWidget(label("Quick actions", "section"));
    auto *actions = new QHBoxLayout;
    actions->setSpacing(12);
    auto *files = button("Browse files", "Files", "action");
    auto *playMedia = button("Play media", "Media", "action");
    auto *downloads = button("Downloads", "Disk", "action");
    for (auto *b : {files, playMedia, downloads}) actions->addWidget(b, 1);
    box->addLayout(actions);
    connect(files, &QPushButton::clicked, this, [this] { selectPage(2); });
    connect(downloads, &QPushButton::clicked, this, [this] {
        fileTabs->setCurrentIndex(0);
        browser->navigate(settings.downloads);
        selectPage(2);
    });
    connect(playMedia, &QPushButton::clicked, this, &Window::pickMedia);
    box->addSpacing(2);
    auto *bottom = new QHBoxLayout;
    bottom->setSpacing(14);
    box->addLayout(bottom, 1);
    auto *local = panel(bottom);
    local->addWidget(label("This computer", "section"));
    local->addStretch();
    auto *os = label(QSysInfo::prettyProductName(), "muted");
    local->addWidget(os);
    local->addWidget(storage = label("", "muted"));
    capacity = new QProgressBar;
    capacity->setTextVisible(false);
    capacity->setAccessibleName("Home storage used");
    capacity->setFixedHeight(6);
    local->addWidget(capacity);
    local->addStretch();
    auto *recent = panel(bottom);
    recent->addWidget(label("Recent transfers", "section"));
    recent->addStretch();
    auto *empty = label("");
    empty->setPixmap(icon("Transfers", "#7c90af").pixmap(28));
    recent->addWidget(empty, 0, Qt::AlignHCenter);
    recent->addWidget(recentTransfer = label("No transfers yet", "muted"), 0, Qt::AlignHCenter);
    recent->addStretch();
    return widget;
}

QWidget *Window::devices() {
    devicePanel = new Devices(settings);
    connect(devicePanel, &Devices::connectionChanged, this, [this](QString name, QString details) {
        const bool online = !name.isEmpty();
        connection->setText(online ? "●  Connected" : "●  Disconnected");
        connection->setToolTip(details);
        heroTitle->setText(online ? "Device connected" : "Connect a device");
        heroDetail->setText(online ? details : "Pair with a nearby desktop over a private network.");
        if (selector->count() > 2) selector->removeItem(2);
        if (online) selector->addItem(name);
    });
    return devicePanel;
}

QWidget *Window::media() {
    auto *widget = new QWidget;
    auto *box = page(widget);
    auto *area = panel(box);
    area->addWidget(label("MPV playback", "section"));
    area->addWidget(label("Open local media or play a shared file from Files → Connected device.", "muted"));
    area->addStretch();
    playback = label("Choose a media file to begin.", "muted");
    playback->setWordWrap(true);
    area->addWidget(playback, 0, Qt::AlignHCenter);
    auto *buttons = new QHBoxLayout;
    auto *pick = button("Open media", "Media", "primary");
    auto *stop = button("Stop");
    stop->setEnabled(false);
    buttons->addStretch();
    buttons->addWidget(pick);
    buttons->addWidget(stop);
    buttons->addStretch();
    area->addLayout(buttons);
    area->addStretch();
    connect(pick, &QPushButton::clicked, this, &Window::pickMedia);
    connect(stop, &QPushButton::clicked, &player, &Player::stop);
    auto update = [=](const QString &text) {
        playback->setText(text);
        pick->setEnabled(!player.active());
        stop->setEnabled(player.active());
    };
    connect(&player, &Player::playing, this, [update](QString file) { update("MPV   ·   " + file); });
    connect(&player, &Player::stopped, this, [update] { update("Playback ended"); });
    connect(&player, &Player::failed, this, [update](QString error) {
        Log::record(Log::Event::PlaybackError);
        update(error);
    });
    return widget;
}

void Window::pickMedia() {
    if (player.active()) return selectPage(3);
    const auto path = QFileDialog::getOpenFileName(this, "Open media", {},
        "Audio and video (*.mp4 *.mkv *.webm *.mp3 *.wav *.flac *.m4a *.ogg *.mov *.avi);;All files (*)");
    if (!path.isEmpty()) play(path);
}

void Window::play(const QString &file) {
    selectPage(3);
    player.play(file);
}

void Window::refresh() {
    selector->setItemText(0, settings.name);
    selector->setToolTip(settings.name + " (this computer)");
    QStringList names;
    for (const auto &entry : interfaces()) names << entry.display();
    const auto summary = names.isEmpty() ? "No private network detected" : names.join("\n");
    network->setText(names.isEmpty() ? summary : names.first());
    network->setToolTip(summary);
    devicePanel->refresh();
    QStorageInfo home(QDir::homePath());
    if (home.isReady() && home.bytesTotal() > 0) {
        auto size = [](qint64 bytes) { return QLocale().formattedDataSize(bytes, 1); };
        storage->setText(size(home.bytesAvailable()) + " free of " + size(home.bytesTotal()));
        capacity->setValue(int(100.0 * (home.bytesTotal() - home.bytesAvailable()) / home.bytesTotal()));
    } else {
        storage->setText("Storage details unavailable");
        capacity->hide();
    }
    tray->setVisible(settings.tray && QSystemTrayIcon::isSystemTrayAvailable());
}
