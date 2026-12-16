#pragma once

#include <QProcess>

class Player : public QObject {
    Q_OBJECT
public:
    explicit Player(QObject *parent = nullptr);
    ~Player() override;
    static bool supports(const QString &path);
    bool active() const;
    void play(const QString &path);
    void playStream(const QString &name, const QByteArray &url, const QByteArray &token);
    void stop();
signals:
    void playing(QString name);
    void stopped();
    void failed(QString reason);
private:
    QProcess process;
    QString streamName;
    bool stopping = false;
};
