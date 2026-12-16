#pragma once

#include <QImage>
#include <QString>

struct Preview {
    QImage image;
    QString text;
    QString error;
    static constexpr int textLimit = 256 * 1024;
    static Preview load(const QString &path);
    static void show(const QString &path, QWidget *parent, bool remote = false);
};
