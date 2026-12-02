#pragma once

#include <QImage>
#include <QRectF>

QRect capturePixelRect(const QSize &pixelSize, const QSize &logicalSize, const QRectF &selection);
QImage captureRegion(const QImage &desktop, const QSize &logicalSize, const QRectF &selection);
