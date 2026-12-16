#include "Channel.h"
#include "Worker.h"
#include <QFileInfo>
#include <atomic>

namespace Files {
namespace {
bool mediaFile(const QString &path) {
    static const QStringList media{"mp4","mkv","webm","mp3","wav","flac","m4a","ogg","mov","avi"};
    return media.contains(QFileInfo(path).suffix().toLower());
}
}

class Share {
public:
    explicit Share(const QString &path, QStringList permissions)
        : root(std::make_shared<Folder>(path)), grants(std::move(permissions)) {}
    const QString id = Glp::randomToken();
    const std::shared_ptr<Folder> root;
    const QStringList grants;
    std::atomic_bool revoked{false};
    Listing listing;
    std::unique_ptr<File> file;
    QString mode, path;
    qint64 position = 0;
    QElapsedTimer display;
    bool permits(const QString &action) const {
        if (action == "move") return grants.contains("Write files") && grants.contains("Delete files");
        if (action == "remove") return grants.contains("Delete files");
        if (action == "mkdir") return grants.contains("Write files");
        return false;
    }

    Result handle(const QString &type, const QJsonObject &p, const QByteArray &data) {
        if (revoked) return Result::fail("DENIED");
        if (type == "FILE_CANCEL" && p.isEmpty()) {
            file.reset();
            return {};
        }
        const auto relative = p["path"].toString();
        if (type == "FILE_LIST") {
            if (!grants.contains("Browse files")) return Result::fail("DENIED");
            if (p.size() != 3 || !p["path"].isString() || !p["next"].isBool() || !p["root"].isString())
                return Result::fail("INVALID");
            if ((!relative.isEmpty() || p["next"].toBool() || !p["root"].toString().isEmpty()) &&
                p["root"] != id) return Result::fail("NOT_SHARED");
            auto result = listing.page(*root, relative, p["next"].toBool());
            result.fields.insert("root", id);
            const bool read = grants.contains("Read files");
            result.fields.insert("access", QJsonObject{
                {"read", read}, {"stream", read && grants.contains("Stream media")},
                {"write", grants.contains("Write files")}, {"delete", grants.contains("Delete files")}});
            return result;
        }
        if (type == "FILE_MANAGE") {
            if (file) return Result::fail("BUSY");
            if (p["root"] != id || !permits(p["action"].toString())) return Result::fail("DENIED");
            return root->manage(p["action"].toString(), relative, p["target"].toString());
        }
        if (type == "FILE_OPEN") {
            if (file) return Result::fail("BUSY");
            if (p["root"] != id) return Result::fail("NOT_SHARED");
            if (!validPath(relative) || p.size() != 4 || number(p["size"]) < 0) return Result::fail("INVALID");
            const auto action = p["mode"].toString();
            const bool upload = action == "write";
            const bool stream = action == "stream";
            if (!upload && p["size"] != "0") return Result::fail("INVALID");
            if (upload ? !grants.contains("Write files") :
                (!grants.contains("Read files") || (action != "read" && !stream) ||
                 (stream && (!grants.contains("Stream media") || !mediaFile(relative)))))
                return Result::fail("DENIED");
            auto handle = std::make_unique<File>();
            auto result = upload ? handle->openTarget(root, relative, number(p["size"]))
                                 : handle->openSource(*root, relative, stream);
            if (result.ok()) {
                file = std::move(handle);
                mode = action;
                path = relative;
                position = 0;
            }
            return result;
        }
        if (!file) return Result::fail("INVALID");
        if (type == "FILE_FINISH") {
            auto last = std::move(file);
            if (mode == "write") {
                if (p.size() != 1 || !Glp::validPin(p["sha256"].toString())) return Result::fail("INVALID");
                return last->finish(p["sha256"].toString(), &revoked);
            }
            if (!p.isEmpty()) return Result::fail("INVALID");
            return last->finish();
        }
        if (p.size() != 1 || (type != "FILE_GET" && type != "FILE_PUT")) return Result::fail("INVALID");
        const auto offset = number(p["offset"]);
        auto result = type == "FILE_GET" ? file->read(offset) : file->write(offset, data);
        if (result.ok()) position = offset + data.size() + result.data.size();
        return result;
    }
};

Channel::Channel(Glp::Link *session) : QObject(session), link(session) {
    link->enableFiles();
    connect(link, &Glp::Link::fileMessage, this, &Channel::receive);
    connect(link, &Glp::Link::ended, this, &Channel::disconnectFiles);
    timeout.setSingleShot(true);
    approvalTimeout.setSingleShot(true);
    connect(&timeout, &QTimer::timeout, link, &Glp::Link::fileTimeout);
    connect(&approvalTimeout, &QTimer::timeout, this, [this] { confirmChange(false); });
}

Channel::~Channel() {
    if (shared) shared->revoked = true;
}

bool Channel::online() const { return link->supportsFiles(); }
QString Channel::peerName() const { return link->peerName(); }
QString Channel::peerId() const { return link->peerId(); }

bool Channel::share(const QString &directory, const QStringList &permissions) {
    if (!online() || !permissions.contains("Browse files")) return false;
    auto folder = std::make_shared<Share>(directory, permissions);
    if (folder->id.isEmpty() || !folder->root->valid()) return false;
    unshare();
    shared = std::move(folder);
    emit shareChanged();
    return true;
}

void Channel::unshare() {
    if (!shared) return;
    shared->revoked = true;
    shared.reset();
    if (!change.isEmpty()) confirmChange(false);
    emit shareChanged();
}

void Channel::disconnectFiles() {
    timeout.stop();
    unshare();
    emit closed();
    auto done = std::exchange(pending, {});
    if (done) done(Result::fail("OFFLINE"));
}

void Channel::request(const QString &operation, QJsonObject fields, Callback done, QByteArray data) {
    if (!online()) return done(Result::fail("OFFLINE"));
    if (pending) return done(Result::fail("BUSY"));
    pending = std::move(done);
    timeout.start(operation == "FILE_MANAGE" ? 65000 : 30000);
    if (!link->sendFile(operation, ++outgoingId, fields, data)) link->stop();
}

void Channel::receive(QString type, quint64 id, QJsonObject fields, QByteArray data) {
    if (type == "FILE_OK" || type == "FILE_ERROR" || type == "FILE_BLOCK") {
        if (!pending || id != outgoingId) return link->stop();
        timeout.stop();
        auto done = std::exchange(pending, {});
        if (type == "FILE_ERROR") {
            auto code = fields["code"].toString();
            if (code.isEmpty() || code.size() > 32) code = "INVALID";
            return done(Result::fail(code));
        }
        return done({fields, data, {}});
    }

    if (serving || id != incomingId + 1) return link->stop();
    incomingId = id;
    serving = true;
    if (!shared) return respond(Result::fail("NOT_SHARED"));
    if (type == "FILE_MANAGE") {
        const auto action = fields["action"].toString();
        const auto path = fields["path"].toString();
        const auto target = fields["target"].toString();
        if (fields.size() != 4 || !fields["target"].isString() || fields["root"] != shared->id ||
            !shared->permits(action) || !validPath(path) ||
            (action == "move" ? !validPath(target) : !target.isEmpty()))
            return respond(Result::fail("DENIED"));
        change = fields;
        approvalTimeout.start(55000);
        emit approvalRequested(action, path, target);
        return;
    }
    serve(type, fields, data);
}

void Channel::confirmChange(bool accept) {
    if (change.isEmpty()) return;
    approvalTimeout.stop();
    const auto approved = std::exchange(change, {});
    emit approvalClosed();
    if (!accept || !shared) return respond(Result::fail("REJECTED"));
    serve("FILE_MANAGE", approved, {});
}

void Channel::serve(QString type, QJsonObject fields, QByteArray data) {
    const auto scope = shared;
    runIo(this, [scope, type, fields, data] { return scope->handle(type, fields, data); },
          [this, scope, type](Result result) {
        if (!online()) return;
        if (scope != shared) return respond(Result::fail("DENIED"));
        // A second open may arrive while an earlier stream is still being
        // released. Reject it without destroying the first file handle.
        const bool fileOperation = type != "FILE_LIST" && type != "FILE_MANAGE" &&
                                   (type != "FILE_OPEN" || result.ok());
        if (!scope->path.isEmpty() && fileOperation) {
            const QString state = !result.ok() ? "Failed" : type == "FILE_FINISH" ? "Complete" :
                                  type == "FILE_CANCEL" ? "Stopped" : "Active";
            if (state != "Active" || !scope->display.isValid() || scope->display.elapsed() >= 80) {
                scope->display.start();
                emit incoming(scope->path, scope->mode, scope->position,
                              scope->file ? scope->file->size() : scope->position, state);
            }
            if (state != "Active") scope->path.clear();
        }
        if (!result.ok() && fileOperation) scope->file.reset();
        respond(result);
    });
}

void Channel::respond(Result result) {
    serving = false;
    if (!online()) return;
    auto type = result.data.isEmpty() ? "FILE_OK" : "FILE_BLOCK";
    if (!result.ok()) {
        type = "FILE_ERROR";
        result.fields = {{"code", result.error}};
        result.data.clear();
    }
    if (!link->sendFile(type, incomingId, result.fields, result.data)) link->stop();
}
}
