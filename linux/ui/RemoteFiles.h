#pragma once
#include "files/Transfers.h"
#include "core/Settings.h"
#include "media/Stream.h"
#include <QTemporaryDir>
#include <QPointer>
#include <QWidget>

class QTreeWidget;
class QTreeWidgetItem;
class QLabel;
class QLineEdit;
class QPushButton;
class TransferPage;
class Player;

class RemoteFiles : public QWidget {
    Q_OBJECT
public:
    RemoteFiles(const Settings &settings, Player *player, TransferPage *transfers);
    void attach(Files::Channel *session);
signals:
    void showTransfers();
    void showMedia();
    void sharingChanged(QString description);
protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;
private:
    void controls();
    void share();
    void requestChange(QString action, QString path, QString target);
    void load(QString path, bool next = false);
    void filter();
    void queueFiles(const QStringList &paths);
    void download(bool preview);
    void previewOrPlay();
    void manage(QString action);
    void onFinished(int index);
    QString child(const QString &name) const;
    QPointer<Files::Channel> channel;
    QPointer<Files::Transfers> queue;
    QPointer<Stream> stream;
    const Settings &settings;
    Player *player;
    TransferPage *transfers;
    QTemporaryDir previews;
    QString root, current, playing, sharedPath;
    bool loading = false, more = false, dirty = false, remotePlayback = false;
    bool canRead = false, canWrite = false, canDelete = false, canStream = false;
    QAction *createFolder, *moveEntry, *deleteEntry;
    QLabel *location, *status, *sharing;
    QTreeWidget *tree;
    QLineEdit *search;
    QPushButton *up, *reload, *send, *save, *open, *edit, *shareButton, *loadMore;
};
