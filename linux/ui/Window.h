#pragma once

#include "core/Settings.h"
#include "media/Player.h"
#include <QMainWindow>

class QTabWidget;
class Devices;
class Browser;
class QButtonGroup;
class QComboBox;
class QLabel;
class QStackedWidget;
class QSystemTrayIcon;
class QProgressBar;

class Window : public QMainWindow {
    Q_OBJECT
public:
    Window();
    void selectPage(int page);
protected:
    void changeEvent(QEvent *event) override;
private:
    QWidget *overview();
    QWidget *devices();
    QWidget *media();
    void refresh();
    void pickMedia();
    void play(const QString &file);
    Settings settings = Settings::read(Settings::configPath());
    Player player;
    QButtonGroup *nav;
    QStackedWidget *pages;
    QSystemTrayIcon *tray;
    QComboBox *selector;
    QLabel *connection, *title, *heroTitle, *heroDetail, *storage, *network, *playback;
    Devices *devicePanel;
    QProgressBar *capacity;
    Browser *browser;
    QTabWidget *fileTabs;
    QLabel *recentTransfer, *shareIndicator;
};
