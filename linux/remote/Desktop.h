#pragma once
#include "network/Link.h"
#include <QPointer>
#include <QProcess>
#include <QQueue>

namespace Remote {
struct Group {
    QString label;
    QStringList actions;
};

class Desktop final : public QObject {
    Q_OBJECT
public:
    explicit Desktop(QObject *parent = nullptr);
    ~Desktop() override;
    void attach(Glp::Link *session);
    void grant(const QStringList &actions);
    void stop();
    bool connected() const { return link && link->supportsRemote(); }
    bool active() const { return link && link->remoteActive(); }
    QString peer() const { return connected() ? link->peerName() : QString(); }
    static QList<Group> groups();
    static QStringList arguments(const Glp::RemoteAction &command);
signals:
    void changed();
    void status(QString text);
    void confirm(QString operation);
private slots:
    void lockChanged(bool locked);
public slots:
    void confirmAction(QString operation);
private:
    void enqueue(Glp::RemoteAction command);
    void next();
    void reset();
    QPointer<Glp::Link> link;
    QProcess process;
    QQueue<Glp::RemoteAction> queue;
    QTimer expiry, deadline;
    bool cancelled = false;
    QString requested;
};
}
