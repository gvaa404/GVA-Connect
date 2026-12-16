#pragma once
#include <QProcess>
#include <QTimer>

namespace Remote {
struct Phone {
    QString serial, label;
};
struct Options {
    int size = 1280, fps = 30, bitrate = 6;
    bool fullscreen = false, input = false;
};
class Mirror final : public QObject {
    Q_OBJECT
public:
    explicit Mirror(QObject *parent = nullptr);
    ~Mirror() override;
    static QList<Phone> parseDevices(const QByteArray &lines, QString &problem);
    static QStringList arguments(const QString &serial, const Options &options, const QByteArray &help);
    static bool validEndpoint(const QString &value);
    void refresh();
    void wireless(const QString &operation, const QString &address, const QString &code);
    void start(const QString &serial, const Options &options);
    void stop();
    void capture(const QString &path);
    bool active() const { return player.state() != QProcess::NotRunning; }
    bool busy() const { return probe.state() != QProcess::NotRunning; }
    bool supports(const QByteArray &option) const;
    QString version() const { return installed; }
    QList<Phone> devices() const { return authorized; }
signals:
    void changed();
    void status(QString text);
    void running(bool active);
private:
    enum class Task { Version, Help, Devices, Pair, Connect, Disconnect, Screenshot };
    void run(Task task, const QString &tool, const QStringList &args, QByteArray input = {});
    void collect();
    void complete(bool ok);
    QProcess probe, player;
    QTimer timeout;
    Task task = Task::Version;
    bool stopping = false, waiting = false, overflow = false;
    QString installed, current, outputPath, result;
    QByteArray output, capabilities;
    QList<Phone> authorized;
};
}
