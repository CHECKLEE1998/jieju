#pragma once

#include <QList>
#include <QRectF>

class QScreen;

QList<QRectF> screenshotWindowTargets(QScreen *screen);
