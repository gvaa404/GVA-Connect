#pragma once

#include "core/Settings.h"
#include <QWidget>

class Preferences : public QWidget {
    Q_OBJECT
public:
    explicit Preferences(const Settings &current, QWidget *parent = nullptr);
signals:
    void saved(Settings value);
};
