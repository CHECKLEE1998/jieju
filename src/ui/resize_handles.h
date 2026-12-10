#pragma once

#include <QPainter>
#include "rounded_surface.h"

namespace ResizeHandles {
inline constexpr qreal radius = 7;
inline constexpr qreal hitRadius = 14;
inline constexpr qreal frameWidth = 3;

inline void paint(QPainter &painter, const QPointF &center, const QColor &color)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(QColor("#273344"), 1.5));
    painter.setBrush(color);
    painter.drawPath(UiSurface::outline(QRectF(center - QPointF(radius, radius), QSizeF(2 * radius, 2 * radius)), 3));
    painter.restore();
}
}
