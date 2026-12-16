#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QJsonObject>
#include <QJsonValue>
#include <QString>
#include <atomic>
#include <dirent.h>
#include <memory>
#include <time.h>

namespace Files {
struct Result {
    QJsonObject fields;
    QByteArray data;
    QString error;
    static Result fail(const QString &code) { return {{}, {}, code}; }
    bool ok() const { return error.isEmpty(); }
};

bool validPath(const QString &path, bool root = false);
qint64 number(const QJsonValue &value);
QString description(const QString &code);

// A held descriptor pins the directory chosen by the user. Remote paths are
// resolved relative to it in the kernel, including on final publication.
class Folder {
public:
    explicit Folder(const QString &path, bool shared = true);
    ~Folder();
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;
    bool valid() const { return fd >= 0; }
    int openChild(const QString &path, int flags) const;
    Result manage(const QString &action, const QString &path, const QString &target);
private:
    int fd = -1;
};

class Listing {
public:
    Result page(const Folder &folder, const QString &path, bool next);
private:
    struct Close { void operator()(DIR *dir) const { closedir(dir); } };
    std::unique_ptr<DIR, Close> directory;
    QString current;
};

// One sequential transfer or seekable source. The unnamed destination is
// discarded on destruction unless verification and no-replace linking succeed.
class File {
public:
    File() = default;
    ~File();
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    Result openSource(const Folder &folder, const QString &path, bool stream = false);
    Result openTarget(std::shared_ptr<Folder> folder, const QString &path, qint64 size);
    Result read(qint64 offset);
    Result write(qint64 offset, const QByteArray &data);
    Result finish(const QString &expected = {}, const std::atomic_bool *revoked = nullptr);
    QString digest() const;
    qint64 size() const { return total; }
private:
    int fd = -1;
    std::shared_ptr<Folder> destination;
    QString relative;
    bool seekable = false;
    timespec sourceModified{};
    qint64 total = 0, position = 0;
    QCryptographicHash hash{QCryptographicHash::Sha256};
};
}
