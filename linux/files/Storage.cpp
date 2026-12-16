#include "Storage.h"
#include "network/Protocol.h"
#include <QDir>
#include <QJsonArray>
#include <QRegularExpression>
#include <fcntl.h>
#include <linux/openat2.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace Files {
namespace {
struct Handle {
    int fd;
    ~Handle() { if (fd >= 0) ::close(fd); }
};

Result ioError() {
    switch (errno) {
    case EEXIST: return Result::fail("EXISTS");
    case ENOENT: return Result::fail("MISSING");
    case EDQUOT:
    case ENOSPC: return Result::fail("NO_SPACE");
    case ELOOP:
    case EXDEV:
    case ENOTDIR:
    case EACCES:
    case EPERM: return Result::fail("DENIED");
    default: return Result::fail("IO");
    }
}

QString parent(const QString &path) {
    return path.contains('/') ? path.left(path.lastIndexOf('/')) : QString();
}

QByteArray leaf(const QString &path) { return path.section('/', -1).toUtf8(); }

bool allowed(const struct stat &s) {
    return S_ISDIR(s.st_mode) || (S_ISREG(s.st_mode) && s.st_nlink == 1);
}

int openBelow(int base, const QByteArray &path, int flags, bool preventMounts) {
    open_how options{};
    options.flags = flags | O_CLOEXEC;
    options.resolve = RESOLVE_NO_SYMLINKS | RESOLVE_NO_MAGICLINKS;
    if (preventMounts) options.resolve |= RESOLVE_BENEATH | RESOLVE_NO_XDEV;
    return int(syscall(SYS_openat2, base, path.constData(), &options, sizeof(options)));
}
}

QString description(const QString &code) {
    static const QHash<QString, QString> messages{
        {"NOT_SHARED", "No folder shared. Ask the other device to share a folder."},
        {"DENIED", "Permission denied. Check the shared folder and device permissions."},
        {"PATH", "Invalid or hidden path. Choose a visible name inside the folder."},
        {"EXISTS", "An item with this name already exists. Choose another name or folder."},
        {"MISSING", "Item unavailable. Refresh the folder and try again."},
        {"NO_SPACE", "Insufficient space on the receiving device."},
        {"UNSUPPORTED", "This filesystem cannot safely receive files. Choose another folder."},
        {"CHANGED", "The source changed during the transfer."},
        {"INTEGRITY", "Verification failed. The partial file was discarded."},
        {"LIMIT", "The file exceeds the preview size limit."},
        {"BUSY", "Finish the current operation first."},
        {"INVALID", "Invalid file request or response."},
        {"OFFLINE", "File session closed."},
        {"CANCELLED", "Cancelled"},
        {"REJECTED", "The other device declined the request."},
        {"IO", "File operation failed. Check permissions and available storage."}
    };
    return messages.value(code, "File operation failed.");
}

qint64 number(const QJsonValue &value) {
    const auto text = value.toString();
    bool ok = false;
    const auto result = text.toLongLong(&ok);
    return ok && result >= 0 && QString::number(result) == text ? result : -1;
}

bool validPath(const QString &path, bool root) {
    if (path.isEmpty()) return root;
    static const QRegularExpression unsafe(R"([\\\p{C}])");
    if (path.toUtf8().size() > 2048 || QString::fromUtf8(path.toUtf8()) != path || unsafe.match(path).hasMatch()) return false;
    for (const auto &part : path.split('/'))
        if (part.isEmpty() || part.startsWith('.') || part.toUtf8().size() > 255) return false;
    return true;
}

Folder::Folder(const QString &path, bool shared) {
    if (!QDir::isAbsolutePath(path)) return;
    const auto clean = QDir::cleanPath(path);
    if (shared) {
        const auto home = QDir::homePath();
        if (clean == "/" || home == clean || home.startsWith(clean + "/") ||
            clean.contains("/.") || clean == "/proc" || clean.startsWith("/proc/") ||
            clean == "/sys" || clean.startsWith("/sys/") || clean == "/dev" || clean.startsWith("/dev/"))
            return;
    }
    fd = openBelow(AT_FDCWD, clean.toUtf8(), O_RDONLY | O_DIRECTORY, false);
}

Folder::~Folder() { if (fd >= 0) ::close(fd); }

int Folder::openChild(const QString &path, int flags) const {
    if (!validPath(path, flags & O_DIRECTORY)) {
        errno = EACCES;
        return -1;
    }
    return openBelow(fd, path.isEmpty() ? QByteArray(".") : path.toUtf8(), flags, true);
}

Result Folder::manage(const QString &action, const QString &path, const QString &target) {
    if (!validPath(path)) return Result::fail("PATH");
    Handle dir{openChild(parent(path), O_DIRECTORY | O_RDONLY)};
    if (dir.fd < 0) return ioError();
    const auto name = leaf(path);
    if (action == "mkdir") {
        if (::mkdirat(dir.fd, name, 0700)) return ioError();
        return {};
    }
    struct stat info{};
    if (::fstatat(dir.fd, name, &info, AT_SYMLINK_NOFOLLOW)) return ioError();
    if (!allowed(info)) return Result::fail("DENIED");
    if (action == "remove") {
        if (::unlinkat(dir.fd, name, S_ISDIR(info.st_mode) ? AT_REMOVEDIR : 0)) return ioError();
        return {};
    }
    if (action != "move" || !validPath(target)) return Result::fail("PATH");
    Handle dest{openChild(parent(target), O_DIRECTORY | O_RDONLY)};
    if (dest.fd < 0) return ioError();
    if (::renameat2(dir.fd, name, dest.fd, leaf(target), RENAME_NOREPLACE)) return ioError();
    return {};
}

Result Listing::page(const Folder &folder, const QString &path, bool next) {
    if (!validPath(path, true)) return Result::fail("PATH");
    if (!next) {
        directory.reset();
        const int fd = folder.openChild(path, O_RDONLY | O_DIRECTORY);
        if (fd < 0) return ioError();
        directory.reset(fdopendir(fd));
        if (!directory) { ::close(fd); return Result::fail("IO"); }
        current = path;
    }
    if (!directory || current != path) return Result::fail("INVALID");
    QJsonArray entries;
    // Bound even an entire directory of hidden files per scheduler turn.
    for (int i = 0; i < 512 && entries.size() < 64; ++i) {
        errno = 0;
        auto *entry = readdir(directory.get());
        if (!entry) {
            bool failed = errno != 0;
            directory.reset();
            if (failed) return Result::fail("IO");
            break;
        }
        const auto name = QString::fromUtf8(entry->d_name);
        if (!validPath(name) || name.toUtf8() != entry->d_name) continue;
        struct stat s{};
        if (::fstatat(dirfd(directory.get()), entry->d_name, &s, AT_SYMLINK_NOFOLLOW) || !allowed(s)) continue;
        entries.append(QJsonObject{{"name", name}, {"directory", bool(S_ISDIR(s.st_mode))},
                                   {"size", QString::number(S_ISDIR(s.st_mode) ? 0 : s.st_size)},
                                   {"modified", QString::number(s.st_mtime)}});
    }
    return {{{"entries", entries}, {"more", bool(directory)}}, {}, {}};
}

File::~File() { if (fd >= 0) ::close(fd); }

Result File::openSource(const Folder &folder, const QString &path, bool stream) {
    if (fd >= 0 || !validPath(path)) return Result::fail("PATH");
    // Inspect the inode before opening it for I/O. Never open devices or FIFOs.
    Handle inode{folder.openChild(path, O_PATH)};
    if (inode.fd < 0) return ioError();
    struct stat s{};
    if (fstat(inode.fd, &s) || !S_ISREG(s.st_mode) || s.st_nlink != 1) return Result::fail("DENIED");
    fd = ::open(QByteArray("/proc/self/fd/") + QByteArray::number(inode.fd), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return ioError();
    total = s.st_size;
    sourceModified = s.st_mtim;
    seekable = stream;
    return {{{"size", QString::number(total)}}, {}, {}};
}

Result File::openTarget(std::shared_ptr<Folder> folder, const QString &path, qint64 size) {
    if (fd >= 0 || !validPath(path) || size < 0) return Result::fail("PATH");
    Handle dir{folder->openChild(parent(path), O_RDONLY | O_DIRECTORY)};
    if (dir.fd < 0) return ioError();
    struct stat existing{};
    if (!::fstatat(dir.fd, leaf(path), &existing, AT_SYMLINK_NOFOLLOW)) return Result::fail("EXISTS");
    if (errno != ENOENT) return ioError();
    struct statvfs space{};
    if (!fstatvfs(dir.fd, &space) && space.f_frsize &&
        (quint64(size) + space.f_frsize - 1) / space.f_frsize > space.f_bavail)
        return Result::fail("NO_SPACE");
    fd = ::openat(dir.fd, ".", O_WRONLY | O_TMPFILE | O_CLOEXEC, 0600);
    if (fd < 0) {
        if (errno == EOPNOTSUPP || errno == EISDIR || errno == EINVAL) return Result::fail("UNSUPPORTED");
        return ioError();
    }
    destination = std::move(folder);
    relative = path;
    total = size;
    return {{{"size", QString::number(total)}}, {}, {}};
}

Result File::read(qint64 offset) {
    if (fd < 0 || destination || offset < 0 || offset >= total || (!seekable && position != offset))
        return Result::fail("INVALID");
    QByteArray data(qMin<qint64>(Glp::blockSize, total - offset), Qt::Uninitialized);
    const auto bytes = ::pread(fd, data.data(), data.size(), offset);
    if (bytes < 0) return ioError();
    if (bytes != data.size()) return Result::fail("CHANGED");
    if (!seekable) {
        hash.addData(data);
        position += bytes;
    }
    return {{{"offset", QString::number(offset)}}, data, {}};
}

Result File::write(qint64 offset, const QByteArray &data) {
    if (fd < 0 || !destination || offset != position || data.isEmpty() ||
        data.size() > Glp::blockSize || data.size() > total - position) return Result::fail("INVALID");
    if (::write(fd, data.constData(), data.size()) != data.size()) return ioError();
    hash.addData(data);
    position += data.size();
    return {{{"offset", QString::number(position)}}, {}, {}};
}

QString File::digest() const { return QString::fromLatin1(hash.result().toHex()); }

Result File::finish(const QString &expected, const std::atomic_bool *revoked) {
    if (fd < 0 || seekable || position != total) return Result::fail("INVALID");
    const auto checksum = digest();
    if (destination) {
        if (expected != checksum) return Result::fail("INTEGRITY");
        if (::fsync(fd)) return ioError();
        Handle dir{destination->openChild(parent(relative), O_RDONLY | O_DIRECTORY)};
        if (dir.fd < 0) return ioError();
        const auto temp = QByteArray("/proc/self/fd/") + QByteArray::number(fd);
        if (revoked && revoked->load()) return Result::fail("DENIED");
        if (::linkat(AT_FDCWD, temp, dir.fd, leaf(relative), AT_SYMLINK_FOLLOW)) return ioError();
    } else {
        struct stat s{};
        if (fstat(fd, &s) || s.st_size != total || s.st_mtim.tv_sec != sourceModified.tv_sec ||
            s.st_mtim.tv_nsec != sourceModified.tv_nsec) return Result::fail("CHANGED");
    }
    return {{{"sha256", checksum}}, {}, {}};
}
}
