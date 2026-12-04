#include "tool_icons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QTransform>
#include <QVariant>

namespace {
constexpr auto glyphProperty = "jiejuToolGlyph";
constexpr auto glyphSizeProperty = "jiejuToolGlyphSize";
constexpr qreal glyphGrid = 18.0;

void drawGlyph(QPainter &painter, ToolGlyph glyph)
{
    QPainterPath path;
    switch (glyph) {
    case ToolGlyph::Grip:
        for (const qreal x : {5.5, 12.5}) {
            for (const qreal y : {3.5, 9.0, 14.5}) {
                path.addEllipse(QPointF(x, y), 1.35, 1.35);
            }
        }
        painter.fillPath(path, painter.pen().color());
        return;
    case ToolGlyph::Add:
        path.moveTo(4.0, 9.0);
        path.lineTo(14.0, 9.0);
        path.moveTo(9.0, 4.0);
        path.lineTo(9.0, 14.0);
        break;
    case ToolGlyph::ChevronLeft:
        path.moveTo(11.6, 3.6);
        path.lineTo(6.4, 9);
        path.lineTo(11.6, 14.4);
        break;
    case ToolGlyph::ChevronRight:
        path.moveTo(6.4, 3.6);
        path.lineTo(11.6, 9);
        path.lineTo(6.4, 14.4);
        break;
    case ToolGlyph::Help:
        path.addEllipse(QPointF(9, 9), 6.7, 6.7);
        path.moveTo(7, 7);
        path.cubicTo(7, 4.8, 11.3, 4.7, 11.3, 7.1);
        path.cubicTo(11.3, 8.8, 9, 8.7, 9, 10.5);
        path.moveTo(9, 12.8);
        path.lineTo(9, 12.9);
        break;
    case ToolGlyph::Keyboard:
        path.addRoundedRect(QRectF(2.3, 4.1, 13.4, 9.8), 2.1, 2.1);
        for (const qreal x : {5.6, 9.0, 12.4}) {
            path.moveTo(x, 7.4);
            path.lineTo(x + 0.1, 7.4);
        }
        path.moveTo(6.4, 10.7);
        path.lineTo(11.6, 10.7);
        break;
    case ToolGlyph::Appearance:
        path.addEllipse(QRectF(2.7, 2.7, 12.6, 12.6));
        path.moveTo(9, 3);
        path.lineTo(9, 15);
        break;
    case ToolGlyph::Info:
        path.addEllipse(QRectF(2.7, 2.7, 12.6, 12.6));
        path.moveTo(9, 6);
        path.lineTo(9, 6.1);
        path.moveTo(9, 8.7);
        path.lineTo(9, 12.1);
        break;
    case ToolGlyph::Mosaic:
        for (const QPointF &point : {QPointF(2.5, 2.5), QPointF(11.5, 2.5), QPointF(7.0, 7.0),
                                     QPointF(2.5, 11.5), QPointF(11.5, 11.5)}) {
            path.addRoundedRect(QRectF(point, QSizeF(4, 4)), 0.8, 0.8);
        }
        painter.fillPath(path, painter.pen().color());
        return;
    case ToolGlyph::Settings: {
        const QPointF center(9, 9);
        path.setFillRule(Qt::WindingFill);
        path.addEllipse(center, 5.5, 5.5);
        QPainterPath tooth;
        tooth.addRoundedRect(QRectF(7.55, 1.35, 2.9, 4.5), 0.9, 0.9);
        for (int angle = 0; angle < 360; angle += 45) {
            QTransform turn;
            turn.translate(center.x(), center.y());
            turn.rotate(angle);
            turn.translate(-center.x(), -center.y());
            path.addPath(turn.map(tooth));
        }
        QPainterPath silhouette = path.simplified();
        silhouette.addEllipse(center, 2.45, 2.45);
        painter.drawPath(silhouette);
        return;
    }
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
        path.addRoundedRect(QRectF(6.7, 6.7, 8.3, 8.3), 2.6, 2.6);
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
    case ToolGlyph::Folder:
    case ToolGlyph::FolderSave:
        path.moveTo(2.6, 12.9);
        path.lineTo(2.6, 5.5);
        path.quadTo(2.6, 4.0, 4.1, 4.0);
        path.lineTo(7.1, 4.0);
        path.lineTo(8.7, 5.8);
        path.lineTo(13.8, 5.8);
        path.quadTo(15.4, 5.8, 15.4, 7.4);
        path.lineTo(15.4, 12.9);
        path.quadTo(15.4, 14.5, 13.8, 14.5);
        path.lineTo(4.2, 14.5);
        path.quadTo(2.6, 14.5, 2.6, 12.9);
        if (glyph == ToolGlyph::FolderSave) {
            path.moveTo(9, 8.1);
            path.lineTo(9, 12.0);
            path.moveTo(7.4, 10.6);
            path.lineTo(9, 12.2);
            path.lineTo(10.6, 10.6);
        }
        break;
    case ToolGlyph::ColorPicker:
        path.moveTo(7.1, 6.5);
        path.lineTo(11.5, 10.9);
        path.moveTo(8.2, 7.6);
        path.lineTo(3.1, 12.7);
        path.lineTo(2.6, 15.4);
        path.lineTo(5.3, 14.9);
        path.lineTo(10.4, 9.8);
        path.moveTo(8.8, 7.1);
        path.lineTo(12.5, 3.4);
        path.cubicTo(14.4, 1.5, 16.5, 3.6, 14.6, 5.5);
        path.lineTo(10.9, 9.2);
        break;
    case ToolGlyph::Pointer:
        path.moveTo(4.4, 2.6);
        path.quadTo(4.4, 2.1, 5.1, 2.7);
        path.lineTo(13.5, 8.7);
        path.quadTo(14.7, 9.6, 13.4, 10.1);
        path.lineTo(10.1, 10.6);
        path.lineTo(11.7, 14.1);
        path.quadTo(12.0, 14.8, 11.3, 15.1);
        path.lineTo(9.8, 15.8);
        path.quadTo(9.1, 16.1, 8.7, 15.4);
        path.lineTo(7.1, 11.9);
        path.lineTo(4.9, 13.6);
        path.quadTo(4.1, 14.1, 4.1, 13.2);
        path.closeSubpath();
        painter.fillPath(path, painter.pen().color());
        return;
    case ToolGlyph::Stitch:
        path.addRoundedRect(QRectF(2.7, 3.3, 4.9, 11.4), 1.8, 1.8);
        path.addRoundedRect(QRectF(10.4, 3.3, 4.9, 11.4), 1.8, 1.8);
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
        path.addRoundedRect(QRectF(3, 4, 12, 10), 2.7, 2.7);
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
        path.moveTo(6.4, 5);
        path.lineTo(6.4, 4.1);
        path.quadTo(6.4, 2.9, 7.7, 2.9);
        path.lineTo(10.3, 2.9);
        path.quadTo(11.6, 2.9, 11.6, 4.1);
        path.lineTo(11.6, 5);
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
            const qreal scale = size / glyphGrid;
            painter.scale(scale, scale);
            painter.setPen(QPen(color, toolIconStroke / scale, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            drawGlyph(painter, glyph);
        }
        icon.addPixmap(pixmap);
    }
    return icon;
}

void setThemedToolIcon(QAbstractButton &button, ToolGlyph glyph, int size)
{
    button.setProperty(glyphProperty, static_cast<int>(glyph));
    button.setProperty(glyphSizeProperty, size);
    button.setIconSize(QSize(size, size));
    button.setIcon(toolIcon(glyph, QApplication::palette().color(QPalette::WindowText), size));
}

void refreshThemedToolIcons()
{
    for (auto *widget : QApplication::allWidgets()) {
        auto *button = qobject_cast<QAbstractButton *>(widget);
        if (!button) {
            continue;
        }
        const auto glyph = button->property(glyphProperty);
        if (glyph.isValid()) {
            setThemedToolIcon(*button, static_cast<ToolGlyph>(glyph.toInt()), button->property(glyphSizeProperty).toInt());
        }
    }
}

QIcon applicationIcon()
{
    return QIcon(QStringLiteral(":/branding/logo.png"));
}
