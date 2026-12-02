#include "tool_icons.h"

#include <QPainter>
#include <QPainterPath>

namespace {
void drawGlyph(QPainter &painter, ToolGlyph glyph)
{
    QPainterPath path;
    switch (glyph) {
    case ToolGlyph::Settings:
        path.addEllipse(QPointF(7, 5.5), 1.7, 1.7);
        path.addEllipse(QPointF(11, 12.5), 1.7, 1.7);
        path.moveTo(2.7, 5.5);
        path.lineTo(5.3, 5.5);
        path.moveTo(8.7, 5.5);
        path.lineTo(15.3, 5.5);
        path.moveTo(2.7, 12.5);
        path.lineTo(9.3, 12.5);
        path.moveTo(12.7, 12.5);
        path.lineTo(15.3, 12.5);
        break;
    case ToolGlyph::Confirm:
        path.moveTo(3, 9.1);
        path.lineTo(7.1, 13.2);
        path.lineTo(15.1, 4.7);
        break;
    case ToolGlyph::Cancel:
        path.moveTo(4.1, 4.1);
        path.lineTo(13.9, 13.9);
        path.moveTo(13.9, 4.1);
        path.lineTo(4.1, 13.9);
        break;
    case ToolGlyph::Pin:
        path.moveTo(5.5, 3);
        path.lineTo(12.5, 3);
        path.lineTo(11.5, 4.4);
        path.lineTo(11.5, 8.3);
        path.quadTo(13.4, 9.1, 13.4, 11.3);
        path.lineTo(4.6, 11.3);
        path.quadTo(4.6, 9.1, 6.5, 8.3);
        path.lineTo(6.5, 4.4);
        path.closeSubpath();
        path.moveTo(9, 11.3);
        path.lineTo(9, 15.5);
        break;
    case ToolGlyph::Copy:
        path.addRoundedRect(QRectF(6.4, 6.4, 8.8, 8.8), 2, 2);
        path.moveTo(3.1, 11.6);
        path.lineTo(3.1, 5.1);
        path.quadTo(3.1, 3.1, 5.1, 3.1);
        path.lineTo(11.6, 3.1);
        break;
    case ToolGlyph::Save:
        path.moveTo(9, 2.6);
        path.lineTo(9, 10.4);
        path.moveTo(6, 7.7);
        path.lineTo(9, 10.7);
        path.lineTo(12, 7.7);
        path.moveTo(2.8, 11.7);
        path.lineTo(4.4, 14.8);
        path.lineTo(13.6, 14.8);
        path.lineTo(15.2, 11.7);
        break;
    case ToolGlyph::Pointer:
        path.moveTo(4.4, 2.6);
        path.lineTo(13.8, 9.5);
        path.lineTo(9.8, 10.2);
        path.lineTo(11.6, 14.3);
        path.lineTo(9.1, 15.4);
        path.lineTo(7.3, 11.3);
        path.lineTo(4.4, 13.7);
        path.closeSubpath();
        break;
    case ToolGlyph::Stitch:
        path.addRoundedRect(QRectF(2.6, 3.6, 5.3, 10.8), 1.2, 1.2);
        path.addRoundedRect(QRectF(10.1, 3.6, 5.3, 10.8), 1.2, 1.2);
        break;
    case ToolGlyph::ScrollCapture:
        path.moveTo(6, 3.2);
        path.lineTo(3.5, 3.2);
        path.lineTo(3.5, 14.8);
        path.lineTo(6, 14.8);
        path.moveTo(12, 3.2);
        path.lineTo(14.5, 3.2);
        path.lineTo(14.5, 14.8);
        path.lineTo(12, 14.8);
        path.moveTo(9, 5);
        path.lineTo(9, 13);
        path.moveTo(6.7, 10.7);
        path.lineTo(9, 13);
        path.lineTo(11.3, 10.7);
        break;
    case ToolGlyph::Text:
        path.moveTo(4, 6);
        path.lineTo(4, 3.5);
        path.lineTo(14, 3.5);
        path.lineTo(14, 6);
        path.moveTo(9, 3.5);
        path.lineTo(9, 14.5);
        path.moveTo(6.5, 14.5);
        path.lineTo(11.5, 14.5);
        break;
    case ToolGlyph::Rectangle:
        path.addRoundedRect(QRectF(3, 4, 12, 10), 1, 1);
        break;
    case ToolGlyph::Ellipse:
        path.addEllipse(QPointF(9, 9), 6, 6);
        break;
    case ToolGlyph::Line:
        path.moveTo(3.5, 14.5);
        path.lineTo(14.5, 3.5);
        break;
    case ToolGlyph::Arrow:
        path.moveTo(3.5, 14.5);
        path.lineTo(14.5, 3.5);
        path.moveTo(8, 3.5);
        path.lineTo(14.5, 3.5);
        path.lineTo(14.5, 10);
        break;
    case ToolGlyph::ExtractText:
        path.moveTo(2.7, 6);
        path.lineTo(2.7, 3);
        path.lineTo(5.7, 3);
        path.moveTo(12.3, 3);
        path.lineTo(15.3, 3);
        path.lineTo(15.3, 6);
        path.moveTo(15.3, 12);
        path.lineTo(15.3, 15);
        path.lineTo(12.3, 15);
        path.moveTo(5.7, 15);
        path.lineTo(2.7, 15);
        path.lineTo(2.7, 12);
        path.moveTo(5.8, 7);
        path.lineTo(12.2, 7);
        path.moveTo(5.8, 9);
        path.lineTo(12.2, 9);
        path.moveTo(5.8, 11);
        path.lineTo(10, 11);
        break;
    case ToolGlyph::Remove:
        path.moveTo(3, 5);
        path.lineTo(15, 5);
        path.moveTo(6.6, 5);
        path.lineTo(6.6, 3);
        path.lineTo(11.4, 3);
        path.lineTo(11.4, 5);
        path.moveTo(4.5, 5);
        path.lineTo(5.3, 14);
        path.quadTo(5.4, 15, 6.5, 15);
        path.lineTo(11.5, 15);
        path.quadTo(12.6, 15, 12.7, 14);
        path.lineTo(13.5, 5);
        path.moveTo(7.4, 7.6);
        path.lineTo(7.8, 12.6);
        path.moveTo(10.6, 7.6);
        path.lineTo(10.2, 12.6);
        break;
    }
    painter.drawPath(path);
}
}

QIcon toolIcon(ToolGlyph glyph, const QColor &color, int size)
{
    QIcon icon;
    for (const int ratio : {1, 2}) {
        QPixmap pixmap(size * ratio, size * ratio);
        pixmap.setDevicePixelRatio(ratio);
        pixmap.fill(Qt::transparent);
        {
            QPainter painter(&pixmap);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.scale(size / 18.0, size / 18.0);
            painter.setPen(QPen(color, 1.45, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawGlyph(painter, glyph);
        }
        icon.addPixmap(pixmap);
    }
    return icon;
}

QIcon applicationIcon()
{
    return QIcon(QStringLiteral(":/branding/logo.png"));
}
