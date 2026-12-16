#include "RemoteFiles.h"
#include "TransferPage.h"
#include "Style.h"
#include "media/Player.h"
#include "filemanager/Preview.h"
#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonArray>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QTextDocument>
#include <QTreeWidget>

using namespace Ui;
using namespace Files;
namespace {
QStringList fileGrants() {
    return {"Browse files", "Read files", "Write files", "Delete files", "Stream media"};
}

bool component(const QString &text) { return validPath(text) && !text.contains('/'); }

class Item : public QTreeWidgetItem {
public:
    using QTreeWidgetItem::QTreeWidgetItem;
    bool operator<(const QTreeWidgetItem &other) const override {
        const int column = treeWidget()->sortColumn();
        if (column == 2 || column == 3)
            return data(column, Qt::UserRole).toLongLong() < other.data(column, Qt::UserRole).toLongLong();
        return QTreeWidgetItem::operator<(other);
    }
};
}

RemoteFiles::RemoteFiles(const Settings &settings, Player *player, TransferPage *transfers)
    : settings(settings), player(player), transfers(transfers) {
    setAcceptDrops(true);
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 12, 0, 0);
    box->setSpacing(10);
    auto *top = new QHBoxLayout;
    box->addLayout(top);
    top->addWidget(up = button("", "Up"));
    up->setToolTip("Parent folder");
    location = label("Shared folder", "section");
    location->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    top->addWidget(location, 1);
    search = new QLineEdit;
    search->setAccessibleName("Filter loaded files");
    search->setPlaceholderText("Filter loaded files");
    search->setClearButtonEnabled(true);
    search->setMaximumWidth(190);
    top->addWidget(search);
    top->addWidget(reload = button("Refresh"));
    auto *tools = new QHBoxLayout;
    box->addLayout(tools);
    tools->addWidget(send = button("Upload…", "", "primary"));
    tools->addWidget(save = button("Download…"));
    tools->addWidget(open = button("Preview"));
    tools->addWidget(edit = button("Manage"));
    auto *menu = new QMenu(edit);
    edit->setMenu(menu);
    createFolder = menu->addAction("New folder…", this, [this] { manage("mkdir"); });
    moveEntry = menu->addAction("Rename or move…", this, [this] { manage("move"); });
    deleteEntry = menu->addAction("Delete…", this, [this] { manage("remove"); });
    tools->addStretch();
    tools->addWidget(loadMore = button("Load more"));
    tree = new QTreeWidget;
    tree->setAccessibleName("Files shared by the connected device");
    tree->setRootIsDecorated(false);
    tree->setSelectionMode(QAbstractItemView::ExtendedSelection);
    tree->setHeaderLabels({"Name", "Type", "Size", "Modified"});
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->setColumnWidth(1, 90);
    tree->setColumnWidth(2, 110);
    tree->setColumnWidth(3, 160);
    tree->setSortingEnabled(true);
    tree->sortByColumn(0, Qt::AscendingOrder);
    box->addWidget(tree, 1);
    status = label("Connect a device in Devices to browse its shared folder.", "muted");
    status->setWordWrap(true);
    box->addWidget(status);
    auto *bottom = new QHBoxLayout;
    sharing = label("Your folders are private.", "muted");
    sharing->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    bottom->addWidget(sharing, 1);
    bottom->addWidget(shareButton = button("Share folder…", "Files"));
    box->addLayout(bottom);
    connect(shareButton, &QPushButton::clicked, this, &RemoteFiles::share);
    connect(reload, &QPushButton::clicked, this, [this] { load(current); });
    connect(loadMore, &QPushButton::clicked, this, [this] { load(current, true); });
    connect(up, &QPushButton::clicked, this, [this] { load(current.section('/', 0, -2)); });
    connect(search, &QLineEdit::textChanged, this, &RemoteFiles::filter);
    connect(tree, &QTreeWidget::itemSelectionChanged, this, &RemoteFiles::controls);
    connect(tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *item) {
        if (!channel || loading || queue->busy() || stream->active()) return;
        if (item->data(0, Qt::UserRole).toBool()) load(child(item->text(0)));
        else previewOrPlay();
    });
    connect(send, &QPushButton::clicked, this, [this] {
        auto *session = channel.data();
        auto paths = QFileDialog::getOpenFileNames(this, "Choose files to upload");
        if (session && session == channel) queueFiles(paths);
    });
    connect(save, &QPushButton::clicked, this, [this] { download(false); });
    connect(open, &QPushButton::clicked, this, &RemoteFiles::previewOrPlay);
    auto playbackEnded = [this] {
        if (remotePlayback && stream) stream->stop();
        remotePlayback = false;
        controls();
    };
    connect(player, &Player::stopped, this, playbackEnded);
    connect(player, &Player::failed, this, [this, playbackEnded] {
        // A rejected second Play action leaves the existing MPV process alive.
        if (!this->player->active()) playbackEnded();
    });
    controls();
}

void RemoteFiles::attach(Channel *session) {
    channel = session;
    queue = new Transfers(session);
    stream = new Stream(session);
    transfers->attach(queue, session);
    connect(queue, &Transfers::finished, this, &RemoteFiles::onFinished);
    connect(queue, &Transfers::idle, this, [this] {
        controls();
        if (dirty && channel) { dirty = false; load(current); }
    });
    connect(session, &Channel::approvalRequested, this, &RemoteFiles::requestChange);
    connect(session, &Channel::shareChanged, this, [this] {
        const bool active = channel->sharing();
        shareButton->setText(active ? "  Stop sharing" : "  Share folder…");
        shareButton->setAccessibleName(shareButton->text().trimmed());
        sharing->setText(active ? "Sharing " + sharedPath + " with " + channel->peerName() : "Your folders are private.");
        sharing->setToolTip(sharing->text());
        emit sharingChanged(active ? sharing->text() : QString());
    });
    connect(session, &Channel::closed, this, [this] {
        if (remotePlayback) player->stop();
        remotePlayback = loading = more = dirty = false;
        channel.clear();
        queue.clear();
        stream.clear();
        current.clear();
        root.clear();
        tree->clear();
        search->clear();
        location->setText("Shared folder");
        location->setToolTip({});
        status->setText("Disconnected. Connect a device to browse shared files.");
        controls();
    });
    connect(stream, &Stream::ready, this, [this](const QByteArray &url, const QByteArray &token) {
        remotePlayback = true;
        status->setText("Streaming in MPV. Use Media to stop playback.");
        emit showMedia();
        player->playStream(playing, url, token);
    });
    connect(stream, &Stream::ended, this, [this](QString error) {
        if (remotePlayback) player->stop();
        remotePlayback = false;
        status->setText(error.isEmpty() ? "Playback ended" : error == "UNSUPPORTED"
            ? "This provider cannot seek. Download a copy to play it locally." : description(error));
        controls();
    });
    controls();
    status->setText("Choose Refresh to browse the peer, or share a local folder.");
}

void RemoteFiles::controls() {
    const bool connected = channel && channel->online();
    const bool available = connected && !loading && !stream->active();
    const bool folder = available && !root.isEmpty();
    const auto items = tree->selectedItems();
    const bool oneFile = items.size() == 1 && !items.first()->data(0, Qt::UserRole).toBool();
    const bool idle = available && !queue->busy();
    shareButton->setEnabled(connected);
    up->setEnabled(idle && !current.isEmpty());
    reload->setEnabled(idle);
    search->setEnabled(connected);
    send->setEnabled(folder && canWrite);
    save->setEnabled(folder && canRead && !items.isEmpty() && std::all_of(items.begin(), items.end(),
        [](auto *item) { return !item->data(0, Qt::UserRole).toBool(); }));
    const bool media = oneFile && Player::supports(items.first()->text(0));
    open->setEnabled(oneFile && idle && folder && canRead && (!media || canStream));
    open->setText(media ? "Play" : "Preview");
    open->setToolTip(media && !canStream ? "Ask the owner to allow media streaming for this folder." : QString());
    open->setAccessibleName(open->text());
    edit->setEnabled(idle && folder && (canWrite || canDelete));
    createFolder->setEnabled(canWrite);
    moveEntry->setEnabled(canWrite && canDelete && items.size() == 1);
    deleteEntry->setEnabled(canDelete && items.size() == 1);
    loadMore->setVisible(more);
    loadMore->setEnabled(idle && tree->topLevelItemCount() < 4096);
}

void RemoteFiles::share() {
    if (!channel) return;
    if (channel->sharing()) return channel->unshare();
    QPointer<Channel> session = channel;
    const auto path = QFileDialog::getExistingDirectory(this, "Select one folder to share");
    if (path.isEmpty() || !session || session != channel) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Approve shared folder");
    auto *layout = new QVBoxLayout(&dialog);
    layout->addWidget(label("Share with " + session->peerName(), "section"));
    auto *selected = label(path, "muted");
    selected->setWordWrap(true);
    layout->addWidget(selected);
    auto *note = label("Applies to this folder and visible subfolders until you stop sharing or disconnect. "
                       "Write access lets the peer add new files. You will confirm moves and deletions.", "muted");
    note->setWordWrap(true);
    layout->addWidget(note);
    Trust trust(Settings::dataPath());
    const auto saved = trust.grants(session->peerId());
    QList<QCheckBox *> checks;
    for (const auto &grant : fileGrants()) {
        auto *option = new QCheckBox(grant);
        option->setChecked(grant == "Browse files" || saved.contains(grant));
        if (grant == "Browse files") option->setEnabled(false);
        layout->addWidget(option);
        checks.append(option);
    }
    checks.last()->setEnabled(checks[1]->isChecked());
    connect(checks[1], &QCheckBox::toggled, checks.last(), &QCheckBox::setEnabled);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText("Share folder");
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(session, &Channel::closed, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || !session || session != channel) return;
    QStringList rights;
    for (auto *item : checks)
        if (item->isChecked() && (item->isEnabled() || item == checks.first())) rights << item->text();
    sharedPath = path;
    if (!session->share(path, rights)) return status->setText("Choose a visible subfolder without symlinks.");
    if (!trust.setGrants(session->peerId(), rights)) {
        session->unshare();
        status->setText("Could not save permissions. Sharing stopped.");
    }
}

void RemoteFiles::requestChange(QString action, QString path, QString target) {
    const auto change = action == "mkdir" ? "Create folder" : action == "move" ? "Move" : "Delete";
    auto *ask = new QMessageBox(QMessageBox::Question, "Confirm peer request", "",
                                QMessageBox::Yes | QMessageBox::No, this);
    ask->setTextFormat(Qt::PlainText);
    ask->setText(channel->peerName() + " requests a change in " + sharedPath + "\n\n" +
                 change + "   " + path + (target.isEmpty() ? "" : "\nTo   " + target));
    ask->setDefaultButton(QMessageBox::No);
    ask->setAttribute(Qt::WA_DeleteOnClose);
    connect(ask, &QDialog::finished, channel, [session = channel](int result) {
        if (session) session->confirmChange(result == QMessageBox::Yes);
    });
    connect(channel, &Channel::approvalClosed, ask, &QDialog::reject);
    ask->open();
}

QString RemoteFiles::child(const QString &name) const {
    return current.isEmpty() ? name : current + "/" + name;
}

void RemoteFiles::load(QString path, bool next) {
    if (!channel || loading || queue->busy() || stream->active()) return;
    loading = true;
    controls();
    status->setText("Loading shared files…");
    auto expected = path.isEmpty() && !next ? QString() : root;
    channel->request("FILE_LIST", {{"root", expected}, {"path",path}, {"next",next}},
                     [this, path, next, expected](Result response) {
        if (!channel) return;
        loading = false;
        auto fail = [this](QString reason) {
            root.clear();
            current.clear();
            more = false;
            location->setText("Shared folder");
            location->setToolTip({});
            tree->clear();
            status->setText(description(reason));
            controls();
        };
        if (!response.ok()) return fail(response.error);
        const auto keys = response.fields;
        const auto folder = keys["root"].toString();
        if (!Glp::validPin(folder) || (!expected.isEmpty() && folder != expected) ||
            !keys["entries"].isArray() || !keys["more"].isBool() || keys["entries"].toArray().size() > 64)
            return fail("INVALID");
        // Older files-v1 peers did not advertise access. They still enforce
        // each request at the owner, just like peers that provide the hint.
        auto access = keys["access"].toObject();
        if (keys.contains("access")) {
            for (const auto &key : {"read", "stream", "write", "delete"})
                if (!access[key].isBool()) return fail("INVALID");
        }
        const bool legacy = !keys.contains("access");
        canRead = legacy || access.value("read").toBool();
        canStream = canRead && (legacy || access.value("stream").toBool());
        canWrite = legacy || access.value("write").toBool();
        canDelete = legacy || access.value("delete").toBool();
        root = folder;
        current = path;
        more = keys["more"].toBool();
        location->setText(channel->peerName() + "   /   " + current);
        location->setToolTip(Qt::convertFromPlainText(location->text()));
        if (!next) { tree->clear(); search->clear(); }
        for (const QJsonValue value : keys["entries"].toArray()) {
            auto entry = value.toObject();
            const auto name = entry["name"].toString();
            const auto size = number(entry["size"]);
            const auto modified = entry["modified"].toString().toLongLong();
            if (!component(name) || size < 0 || !entry["directory"].isBool()) return fail("INVALID");
            const auto directory = entry["directory"].toBool();
            auto *item = new Item;
            item->setText(0, name);
            item->setIcon(0, icon(directory ? "Files" : Player::supports(name) ? "Media" : "List"));
            item->setText(1, directory ? "Folder" : QFileInfo(name).suffix().toUpper());
            item->setText(2, directory ? "—" : QLocale().formattedDataSize(size));
            item->setText(3, QDateTime::fromSecsSinceEpoch(modified).toString("dd MMM yyyy HH:mm"));
            item->setData(0, Qt::UserRole, directory);
            item->setData(2, Qt::UserRole, size);
            item->setData(3, Qt::UserRole, modified);
            tree->addTopLevelItem(item);
        }
        filter();
        controls();
    });
}

void RemoteFiles::filter() {
    int shown = 0;
    for (int index = 0; index < tree->topLevelItemCount(); ++index) {
        auto *item = tree->topLevelItem(index);
        const bool match = item->text(0).contains(search->text(), Qt::CaseInsensitive);
        item->setHidden(!match);
        if (!match) item->setSelected(false);
        else ++shown;
    }
    if (!root.isEmpty()) status->setText((shown == 1 ? QString("1 item shown") : QString("%1 items shown").arg(shown)) +
        (more && tree->topLevelItemCount() >= 4096 ? "   ·   Display limit reached" :
         more ? "   ·   More available" : canWrite ? "   ·   Drop local files here to upload" :
         !canRead ? "   ·   Browse only" : !canStream ? "   ·   Read only. Enable media streaming on the other device to play." :
         "   ·   Read only with media streaming"));
}

void RemoteFiles::queueFiles(const QStringList &paths) {
    if (!send->isEnabled() || paths.isEmpty() || !queue) return;
    int accepted = 0;
    for (const auto &path : paths) {
        QFileInfo file(path);
        if (file.isFile() && !file.isSymLink() &&
            queue->enqueue(Job::Upload, path, child(file.fileName()), root)) ++accepted;
    }
    if (accepted != paths.size())
        QMessageBox::warning(this, "Upload", "Some items were skipped. Select visible regular files and check queue capacity.");
    if (accepted) { controls(); emit showTransfers(); }
}

void RemoteFiles::dragEnterEvent(QDragEnterEvent *event) {
    if (send->isEnabled() && event->mimeData()->hasUrls()) event->acceptProposedAction();
}

void RemoteFiles::dropEvent(QDropEvent *event) {
    if (!send->isEnabled()) return;
    QStringList files;
    for (const auto &url : event->mimeData()->urls()) if (url.isLocalFile()) files << url.toLocalFile();
    event->setDropAction(Qt::CopyAction);
    event->accept();
    queueFiles(files);
}

void RemoteFiles::download(bool preview) {
    if (!queue || !save->isEnabled()) return;
    QStringList names;
    for (auto *item : tree->selectedItems()) names << item->text(0);
    QPointer<Channel> session = channel;
    QString directory;
    if (preview) {
        if (!previews.isValid() || names.size() != 1)
            return status->setText("Cannot create a private preview.");
        directory = previews.path();
    } else directory = QFileDialog::getExistingDirectory(this, "Save files in", settings.downloads);
    if (directory.isEmpty() || !session || session != channel) return;
    int accepted = 0;
    for (const auto &name : names) {
        const auto file = preview ? Glp::randomToken() + "." + QFileInfo(name).suffix() : name;
        if (queue->enqueue(preview ? Job::Preview : Job::Download, QDir(directory).filePath(file),
                           child(name), root)) ++accepted;
    }
    if (accepted != names.size()) status->setText("Cannot queue all items. Clear finished transfers and try again.");
    if (accepted) {
        controls();
        if (preview) status->setText("Downloading and verifying preview…");
        else emit showTransfers();
    }
}

void RemoteFiles::previewOrPlay() {
    if (!open->isEnabled() || !channel) return;
    const auto name = tree->selectedItems().first()->text(0);
    if (Player::supports(name)) {
        if (player->active()) return status->setText("Stop current playback before streaming.");
        playing = name;
        status->setText("Opening private stream…");
        stream->start(root, child(name));
        controls();
    } else {
        const QStringList supported{"txt","md","log","csv","json","xml","ini","png","jpg","jpeg","gif","bmp","webp","pdf"};
        if (!supported.contains(QFileInfo(name).suffix().toLower()))
            return status->setText("Preview unavailable for this type. Choose Download to save it.");
        if (tree->selectedItems().first()->data(2,Qt::UserRole).toLongLong() > Transfers::previewLimit)
            return status->setText(description("LIMIT"));
        download(true);
    }
}

void RemoteFiles::onFinished(int index) {
    if (!queue) return;
    const auto job = queue->jobs()[index];
    if (job.direction == Job::Upload && job.state == Job::Complete) dirty = true;
    if (job.direction == Job::Preview) {
        if (job.state == Job::Complete) {
            status->setText("Preview verified");
            Preview::show(job.local, this, true);
            QFile::remove(job.local);
        } else status->setText(description(job.error));
    }
    controls();
}

void RemoteFiles::manage(QString action) {
    if (!edit->isEnabled()) return;
    const auto items = tree->selectedItems();
    if (action != "mkdir" && items.size() != 1) return status->setText("Select one item to change.");
    QPointer<Channel> session = channel;
    QString path, target;
    if (action == "mkdir") {
        auto name = QInputDialog::getText(this, "New folder", "Folder name");
        if (name.isEmpty()) return;
        if (!component(name)) return status->setText(description("PATH"));
        path = child(name);
    } else {
        path = child(items.first()->text(0));
        if (action == "move") {
            target = QInputDialog::getText(this, "Rename or move", "New path relative to the shared folder",
                                            QLineEdit::Normal, path);
            if (target.isEmpty() || path == target) return;
            if (!validPath(target)) return status->setText(description("PATH"));
        } else {
            QMessageBox confirm(QMessageBox::Warning, "Delete from peer", "",
                                QMessageBox::Yes | QMessageBox::No, this);
            confirm.setTextFormat(Qt::PlainText);
            confirm.setText("Permanently delete this file or empty folder on the other device?\n\n" + path);
            confirm.setDefaultButton(QMessageBox::No);
            if (confirm.exec() != QMessageBox::Yes) return;
        }
    }
    if (!session || session != channel) return;
    loading = true;
    controls();
    status->setText("Waiting for approval on the other device…");
    session->request("FILE_MANAGE", {{"root", root}, {"action", action}, {"path", path}, {"target", target}},
                     [this](Result result) {
        if (!channel) return;
        loading = false;
        controls();
        if (!result.ok()) return status->setText(description(result.error));
        load(current);
    });
}
