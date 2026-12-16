#include "Browser.h"
#include "Preview.h"
#include "media/Player.h"
#include "ui/Style.h"
#include <QFileSystemModel>
#include <QFileIconProvider>
#include <QHeaderView>
#include <QLineEdit>
#include <QListView>
#include <QRegularExpression>
#include <QShortcut>
#include <QTreeView>

using namespace Ui;

namespace {
class FileIcons : public QFileIconProvider {
public:
    QIcon icon(const QFileInfo &file) const override {
        if (file.isDir()) return folder;
        return Player::supports(file.fileName()) ? media : document;
    }
private:
    QIcon folder = Ui::icon("Files", "#518bee");
    QIcon media = Ui::icon("Media", "#518bee");
    QIcon document = Ui::icon("List", "#7e92ad");
};
}

Browser::Browser(QWidget *parent) : QWidget(parent) {
    auto *box = new QVBoxLayout(this);
    box->setContentsMargins(0, 0, 0, 0);
    box->setSpacing(12);
    auto *tools = new QHBoxLayout;
    box->addLayout(tools);
    auto action = [&](QString title, QString key, auto callback) {
        auto *b = button("", title);
        b->setToolTip(title + " (" + key + ")");
        tools->addWidget(b);
        connect(b, &QPushButton::clicked, this, callback);
        auto *shortcut = new QShortcut(QKeySequence(key), this, callback);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        return b;
    };
    back = action("Back", "Alt+Left", [this] { visit(position - 1); });
    forward = action("Forward", "Alt+Right", [this] { visit(position + 1); });
    action("Up", "Alt+Up", [this] {
        QDir dir(currentPath());
        if (dir.cdUp()) navigate(dir.absolutePath());
    });
    action("Home", "Alt+Home", [this] { navigate(QDir::homePath()); });
    address = new QLineEdit;
    address->setAccessibleName("Local folder");
    address->setToolTip("Enter a folder or file path (Ctrl+L)");
    tools->addWidget(address, 2);
    connect(address, &QLineEdit::returnPressed, this, [this] { open(address->text()); });
    search = new QLineEdit;
    search->setClearButtonEnabled(true);
    search->setAccessibleName("Filter current folder");
    search->setPlaceholderText("Filter files");
    tools->addWidget(search, 1);
    auto *toggle = action("Overview", "Ctrl+G", [this] {
        grid->setVisible(!grid->isVisible());
        list->setVisible(!grid->isVisible());
    });
    toggle->setToolTip("Switch between list and grid (Ctrl+G)");
    toggle->setAccessibleName("Toggle grid view");
    toggle->setCheckable(true);
    new QShortcut(QKeySequence("Ctrl+L"), this, [this] { address->setFocus(); address->selectAll(); });
    new QShortcut(QKeySequence::Find, this, [this] { search->setFocus(); search->selectAll(); });

    model = new QFileSystemModel(this);
    auto *icons = new FileIcons;
    model->setIconProvider(icons);
    connect(model, &QObject::destroyed, [icons] { delete icons; });
    model->setReadOnly(true);
    model->setOption(QFileSystemModel::DontUseCustomDirectoryIcons);
    model->setFilter(QDir::AllEntries | QDir::NoDotAndDotDot);
    model->setNameFilterDisables(false);
    connect(search, &QLineEdit::textChanged, this, [this](QString query) {
        model->setNameFilters({"*" + query + "*"});
    });
    list = new QTreeView;
    list->setAccessibleName("Local files");
    list->setModel(model);
    list->setRootIsDecorated(false);
    list->setItemsExpandable(false);
    list->setSortingEnabled(true);
    list->setUniformRowHeights(true);
    list->sortByColumn(0, Qt::AscendingOrder);
    list->header()->setStretchLastSection(false);
    list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list->setColumnWidth(1, 120);
    list->setColumnWidth(2, 112);
    list->setColumnWidth(3, 166);
    grid = new QListView;
    grid->setAccessibleName("Local file grid");
    grid->setModel(model);
    grid->setViewMode(QListView::IconMode);
    grid->setMovement(QListView::Static);
    grid->setLayoutMode(QListView::Batched);
    grid->setResizeMode(QListView::Adjust);
    grid->setIconSize({42, 42});
    grid->setGridSize({126, 96});
    grid->hide();
    for (QAbstractItemView *view : QList<QAbstractItemView *>{list, grid}) {
        box->addWidget(view, 1);
        view->setSelectionMode(QAbstractItemView::ExtendedSelection);
        view->setDragEnabled(true);
        connect(view, &QAbstractItemView::activated, this, [this](const QModelIndex &index) {
            open(model->filePath(index.siblingAtColumn(0)));
        });
    }
    message = label("", "muted");
    box->addWidget(message);
    navigate(QDir::homePath());
}

QString Browser::currentPath() const { return history.value(position); }

void Browser::open(const QString &path) {
    const QString absolute = QDir(currentPath()).absoluteFilePath(path);
    if (QFileInfo(absolute).isDir()) return navigate(absolute);
    address->setText(currentPath());
    if (Player::supports(absolute)) return emit mediaSelected(absolute);
    Preview::show(absolute, this);
}

void Browser::navigate(const QString &path) {
    QFileInfo info(path);
    if (!info.isDir() || !info.isReadable() || !info.isExecutable()) {
        message->setText("Folder unavailable. Check the location and permissions.");
        return;
    }
    auto target = QDir::cleanPath(info.absoluteFilePath());
    if (currentPath() != target) {
        history = history.mid(0, position + 1);
        history << target;
        if (history.size() > 100) history.removeFirst();
        position = history.size() - 1;
    }
    updateRoot(target);
}

void Browser::visit(int index) {
    if (index < 0 || index >= history.size()) return;
    if (!QFileInfo(history[index]).isReadable()) {
        message->setText("The previous folder is unavailable.");
        return;
    }
    position = index;
    updateRoot(currentPath());
}

void Browser::updateRoot(const QString &path) {
    search->clear();
    address->setText(path);
    const auto root = model->setRootPath(path);
    grid->setRootIndex(root);
    list->setRootIndex(root);
    back->setEnabled(position > 0);
    forward->setEnabled(position + 1 < history.size());
    message->setText("This computer   /   Double-click a file to preview it. Local folders are private.");
}
