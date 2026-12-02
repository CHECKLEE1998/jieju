#include "capture_region.h"

#include <QtMath>

QRect capturePixelRect(const QSize &pixelSize, const QSize &logicalSize, const QRectF &selection)
{
    if (pixelSize.isEmpty() || logicalSize.isEmpty()) {
        return {};
    }

    const QRectF clipped = selection.normalized().intersected(QRectF(QPointF(), logicalSize));
    if (clipped.isEmpty()) {
        return {};
    }

    // 鼠标坐标使用逻辑像素，裁剪时向外取整以保留选区覆盖的实际像素。
    const qreal scaleX = qreal(pixelSize.width()) / logicalSize.width();
    const qreal scaleY = qreal(pixelSize.height()) / logicalSize.height();
    const int left = qFloor(clipped.left() * scaleX);
    const int top = qFloor(clipped.top() * scaleY);
    const int right = qCeil(clipped.right() * scaleX);
    const int bottom = qCeil(clipped.bottom() * scaleY);
    return QRect(left, top, right - left, bottom - top)
        .intersected(QRect(QPoint(), pixelSize));
}

QImage captureRegion(const QImage &desktop, const QSize &logicalSize, const QRectF &selection)
{
    const QRect pixelRect = capturePixelRect(desktop.size(), logicalSize, selection);
    if (pixelRect.isEmpty()) {
        return {};
    }

    QImage image = desktop.copy(pixelRect);
    image.setDevicePixelRatio(1);
    return image;
}
