#pragma once
#include "network/Link.h"
#include "core/Settings.h"
#include <QWidget>
#include <QPointer>

namespace Files { class Channel; }
class QComboBox;
class QCheckBox;
class QLabel;
class QPushButton;
class Devices : public QWidget {
    Q_OBJECT
public:
    Devices(const Settings &settings, QWidget *parent = nullptr);
    void refresh();
signals:
    void filesReady(Files::Channel *channel);
    void controlsReady(Glp::Link *link);
    void connectionChanged(QString name, QString description);
private:
    Glp::Link *createLink();
    void invite(bool reconnect);
    void scan();
    void join(bool reconnect);
    void permissions();
    void forget();
    void updateControls();
    const Settings &settings;
    Trust trust;
    QPointer<Glp::Link> link;
    QComboBox *addresses, *trusted;
    QCheckBox *advertise;
    QPushButton *scanButton;
    QString lastAddress;
    quint16 lastPort = 0;
    QLabel *status, *fingerprint;
    QPushButton *hostButton, *joinButton, *stopButton, *listenAgain, *connectAgain, *remove, *grants;
};
