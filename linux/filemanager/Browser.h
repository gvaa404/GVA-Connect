#pragma once

#include <QWidget>

class QFileSystemModel;
class QLineEdit;
class QPushButton;
class QLabel;
class QTreeView;
class QListView;

class Browser : public QWidget {
    Q_OBJECT
public:
    explicit Browser(QWidget *parent = nullptr);
    void navigate(const QString &path);
    QString currentPath() const;
signals:
    void mediaSelected(QString path);
private:
    void open(const QString &path);
    void visit(int index);
    void updateRoot(const QString &path);
    QFileSystemModel *model;
    QTreeView *list;
    QListView *grid;
    QPushButton *back;
    QPushButton *forward;
    QLineEdit *address;
    QLineEdit *search;
    QLabel *message;
    QStringList history;
    int position = -1;
};
