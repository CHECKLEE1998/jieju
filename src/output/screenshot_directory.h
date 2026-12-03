#pragma once

#include <QString>

class QWidget;

namespace ScreenshotDirectory {
struct Choice
{
    QString path;
    QString error;
};

QString configured();
Choice chooseAndRemember(QWidget *parent);
}
