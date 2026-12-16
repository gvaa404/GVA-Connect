#pragma once

#include <QIcon>
#include <QPushButton>
#include <QLabel>
#include <QBoxLayout>

namespace Ui {
void applyTheme(const QString &name);
QIcon icon(const QString &name, const QString &color = {});
QLabel *label(const QString &text, const QString &role = {});
QPushButton *button(const QString &text, const QString &symbol = {}, const QString &role = {});
QVBoxLayout *panel(QBoxLayout *layout);
}
