#include "Transfers.h"
#include "Worker.h"
#include <QFileInfo>
#include <QTimer>

namespace Files {
Transfers::Transfers(Channel *session) : QObject(session), channel(session) {
    connect(channel, &Channel::closed, this, &Transfers::disconnected);
}

bool Transfers::enqueue(Job::Direction direction, const QString &local, const QString &remote,
                        const QString &root) {
    if (!channel->online() || !Glp::validPin(root) || !validPath(remote) ||
        history.size() >= maxJobs || !QFileInfo(local).isAbsolute()) return false;
    Job job{};
    job.direction = direction;
    job.local = local;
    job.remote = remote;
    job.root = root;
    history.append(job);
    const int row = history.size() - 1;
    waiting.enqueue(row);
    emit changed(row);
    if (active < 0 && waiting.size() == 1) QTimer::singleShot(0, this, &Transfers::next);
    return true;
}

void Transfers::clear() {
    if (!busy()) history.clear();
}

void Transfers::next() {
    if (active >= 0 || !channel->online()) return;
    if (waiting.isEmpty()) return emit idle();
    active = waiting.dequeue();
    elapsed.start();
    refresh.start();
    auto &job = history[active];
    job.state = Job::Active;
    localFile = std::make_shared<File>();
    cancelling = remoteOpen = false;
    inFlight = true;
    if (job.direction == Job::Upload) {
        runIo(this, [file = localFile, path = job.local] {
            const QFileInfo info(path);
            Folder base(info.absolutePath(), false);
            return file->openSource(base, info.fileName());
        }, [this](Result result) {
            if (active < 0) return;
            if (!result.ok() || cancelling) return closeJob(result.error);
            history[active].size = localFile->size();
            openPeer();
        });
    } else openPeer();
    if (active >= 0) emit changed(active);
}

void Transfers::openPeer() {
    const auto &job = history[active];
    const bool upload = job.direction == Job::Upload;
    channel->request("FILE_OPEN", {{"path", job.remote}, {"root", job.root},
                      {"mode", upload ? "write" : "read"}, {"size", QString::number(job.size)}},
                     [this, upload](Result result) {
        if (active < 0) return;
        if (!result.ok()) return closeJob(result.error);
        remoteOpen = true;
        const auto size = number(result.fields["size"]);
        auto &job = history[active];
        if (size < 0 || (upload && size != job.size)) return closeJob("INVALID");
        if (job.direction == Job::Preview && size > previewLimit) return closeJob("LIMIT");
        job.size = size;
        if (upload || cancelling) return advance({});
        runIo(this, [file = localFile, path = job.local, size] {
            const QFileInfo info(path);
            auto base = std::make_shared<Folder>(info.absolutePath(), false);
            return file->openTarget(base, info.fileName(), size);
        }, [this](Result response) { advance(response); });
    });
}

void Transfers::advance(Result result) {
    if (active < 0) return;
    if (cancelling || !result.ok()) return closeJob(result.error);
    inFlight = false;
    auto &job = history[active];
    if (result.fields.contains("offset")) {
        const auto offset = number(result.fields["offset"]);
        if (offset <= job.done || offset > job.size) return closeJob("INVALID");
        job.done = offset;
    }
    job.rate = qint64(double(job.done) * 1000 / qMax<qint64>(elapsed.elapsed(), 1));
    if (refresh.elapsed() >= 80 || job.done == Glp::blockSize || job.done == job.size || job.done == 0 || job.state == Job::Paused) {
        refresh.restart();
        emit changed(active);
    }
    if (active < 0 || inFlight || cancelling || history[active].state == Job::Paused) return;
    if (history[active].done == history[active].size) return verify();
    chunk();
}

void Transfers::chunk() {
    inFlight = true;
    const auto &job = history[active];
    const qint64 offset = job.done;
    if (job.direction == Job::Upload) {
        runIo(this, [file = localFile, offset] { return file->read(offset); },
              [this, offset](Result block) {
            if (active < 0) return;
            if (!block.ok() || cancelling) return closeJob(block.error);
            channel->request("FILE_PUT", block.fields, [this, end = offset + block.data.size()](Result ack) {
                if (ack.ok() && number(ack.fields["offset"]) != end) ack = Result::fail("INVALID");
                advance(ack);
            }, block.data);
        });
    } else {
        channel->request("FILE_GET", {{"offset", QString::number(offset)}}, [this, offset](Result block) {
            if (active < 0) return;
            if (!block.ok() || cancelling) return closeJob(block.error);
            if (number(block.fields["offset"]) != offset || block.data.isEmpty()) return closeJob("INVALID");
            runIo(this, [file = localFile, offset, data = block.data] { return file->write(offset, data); },
                  [this](Result ack) { advance(ack); });
        });
    }
}

void Transfers::verify() {
    auto &job = history[active];
    inFlight = true;
    job.state = Job::Verifying;
    job.checksum = localFile->digest();
    const bool upload = job.direction == Job::Upload;
    if (upload && !localFile->finish().ok()) return closeJob("CHANGED");
    QJsonObject fields;
    if (upload) fields.insert("sha256", job.checksum);
    emit changed(active);
    channel->request("FILE_FINISH", fields, [this, upload](Result result) {
        if (active < 0) return;
        remoteOpen = false;
        if (!result.ok()) return settle(result.error);
        const auto sum = result.fields["sha256"].toString();
        if (sum != history[active].checksum) return settle("INTEGRITY");
        if (upload) return settle({});
        runIo(this, [file = localFile, sum] { return file->finish(sum); },
              [this](Result response) { settle(response.error); });
    });
}

void Transfers::pause(bool paused) {
    if (active < 0 || cancelling) return;
    auto &job = history[active];
    if (job.state != Job::Active && job.state != Job::Paused) return;
    job.state = paused ? Job::Paused : Job::Active;
    emit changed(active);
    if (!paused && !inFlight) advance({});
}

void Transfers::cancel(int index) {
    if (index < 0 || index >= history.size()) return;
    if (waiting.removeOne(index)) {
        history[index].state = Job::Cancelled;
        emit changed(index);
        return;
    }
    if (active != index || history[index].state == Job::Verifying || cancelling) return;
    cancelling = true;
    if (!inFlight) closeJob("CANCELLED");
}

bool Transfers::retry(int index) {
    if (index < 0 || index >= history.size()) return false;
    auto job = history[index];
    if (job.state != Job::Failed && job.state != Job::Cancelled) return false;
    return enqueue(job.direction, job.local, job.remote, job.root);
}

void Transfers::closeJob(QString error) {
    if (active < 0) return;
    inFlight = true;
    if (cancelling) error = "CANCELLED";
    if (error.isEmpty()) error = "INVALID";
    if (!remoteOpen) return settle(error);
    channel->request("FILE_CANCEL", {}, [this, error](Result) { settle(error); });
}

void Transfers::settle(QString error) {
    if (active < 0) return;
    const auto index = std::exchange(active, -1);
    localFile.reset();
    auto &job = history[index];
    job.state = error.isEmpty() ? Job::Complete : error == "CANCELLED" ? Job::Cancelled : Job::Failed;
    job.error = error;
    emit changed(index);
    emit finished(index);
    QTimer::singleShot(0, this, &Transfers::next);
}

void Transfers::disconnected() {
    while (!waiting.isEmpty()) {
        int index = waiting.dequeue();
        history[index].state = Job::Failed;
        history[index].error = "OFFLINE";
        emit changed(index);
    }
    settle("OFFLINE");
}
}
