#pragma once
#include "files/Transfers.h"
#include <QPointer>
#include <QWidget>

class QTreeWidget;
class QProgressBar;
class QPushButton;
class QLabel;

class TransferPage : public QWidget {
    Q_OBJECT
public:
    explicit TransferPage(QWidget *parent = nullptr);
    void attach(Files::Transfers *jobs, Files::Channel *channel);
signals:
    void summary(QString status, QString latest);
private:
    void updateJob(int index);
    void controls();
    int selected() const;
    void updateSummary();
    QPointer<Files::Transfers> queue;
    QPointer<Files::Channel> session;
    QTreeWidget *rows;
    QPushButton *pause, *cancel, *retry, *clear, *reveal, *stopSharing;
    QProgressBar *bar;
    QLabel *detail, *incoming;
    QString latest;
};
