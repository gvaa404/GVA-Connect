#pragma once
#include "remote/Desktop.h"
#include "remote/Mirror.h"
#include <QTabWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class RemotePanel final : public QTabWidget {
    Q_OBJECT
public:
    explicit RemotePanel(QWidget *parent = nullptr);
    Remote::Mirror mirror;
    Remote::Desktop desktop;
protected:
    void showEvent(QShowEvent *event) override;
private:
    QWidget *phonePage();
    QWidget *computerPage();
    void wireless();
    void updatePhone();
    void updateComputer();
    void requestConfirmation(const QString &op);
    QComboBox *devices;
    QCheckBox *fullscreen, *input;
    QSpinBox *sizeLimit, *fps, *bitrate;
    QLabel *tool, *phoneState, *computerState;
    QPushButton *start, *finish, *capture, *reload, *connectWifi, *allow, *revoke;
    QList<QPair<QCheckBox *, QStringList>> groups;
};
