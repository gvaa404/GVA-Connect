#pragma once
#include "Channel.h"
#include <QQueue>

namespace Files {
struct Job {
    enum Direction { Upload, Download, Preview };
    enum State { Queued, Active, Paused, Verifying, Complete, Failed, Cancelled };
    Direction direction;
    QString local, remote, root;
    State state = Queued;
    qint64 size = 0, done = 0, rate = 0;
    QString error, checksum;
};

class Transfers : public QObject {
    Q_OBJECT
public:
    explicit Transfers(Channel *channel);
    bool enqueue(Job::Direction direction, const QString &local, const QString &remote, const QString &root);
    void pause(bool paused);
    void cancel(int index);
    bool retry(int index);
    bool busy() const { return active >= 0 || !waiting.isEmpty(); }
    int current() const { return active; }
    const QList<Job> &jobs() const { return history; }
    static constexpr qint64 previewLimit = 32 * 1024 * 1024;
    static constexpr int maxJobs = 256;
    void clear();
signals:
    void changed(int index);
    void finished(int index);
    void idle();
private:
    void next();
    void openPeer();
    void advance(Result result);
    void chunk();
    void verify();
    void closeJob(QString error);
    void settle(QString error);
    void disconnected();
    Channel *channel;
    QList<Job> history;
    QQueue<int> waiting;
    std::shared_ptr<File> localFile;
    int active = -1;
    QElapsedTimer elapsed, refresh;
    bool cancelling = false, inFlight = false, remoteOpen = false;
};
}
