#pragma once

#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>
#include <QToolButton>

#include <algorithm>

namespace UiSurface {
inline QPainterPath outline(const QRectF &rect, qreal radius, bool flatBottom = false)
{
    QPainterPath path;
    if (rect.isEmpty()) {
        return path;
    }

    const qreal extent = std::clamp(radius * 1.3, 0.0, std::min(rect.width(), rect.height()) / 2.0);
    if (extent == 0) {
        path.addRect(rect);
        return path;
    }

    const auto corner = [&path, extent](const QPointF &end, const QPointF &along, const QPointF &inward) {
        const QPointF start = end - extent * (along + inward);
        const auto point = [&](qreal x, qreal y) { return start + extent * (along * x + inward * y); };
        path.lineTo(start);
        // 两段曲线在 45° 处对称相接，接入直边时曲率为零。
        path.cubicTo(point(0.34, 0), point(0.62, 0), point(0.81, 0.19));
        path.cubicTo(point(1, 0.38), point(1, 0.66), end);
    };

    path.moveTo(rect.left() + extent, rect.top());
    corner(rect.topRight() + QPointF(0, extent), {1, 0}, {0, 1});
    if (flatBottom) {
        path.lineTo(rect.bottomRight());
        path.lineTo(rect.bottomLeft());
    } else {
        corner(rect.bottomRight() - QPointF(extent, 0), {0, 1}, {-1, 0});
        corner(rect.bottomLeft() - QPointF(0, extent), {-1, 0}, {0, -1});
    }
    corner(rect.topLeft() + QPointF(extent, 0), {0, -1}, {1, 0});
    path.closeSubpath();
    return path;
}

inline void draw(QPainter &painter, QRectF bounds, qreal radius, const QBrush &fill, const QPen &stroke = Qt::NoPen)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(stroke);
    painter.setBrush(fill);
    const qreal inset = stroke.style() == Qt::NoPen ? 0 : stroke.widthF() / 2.0;
    painter.drawPath(outline(bounds.adjusted(inset, inset, -inset, -inset), radius));
    painter.restore();
}

template <typename Widget>
class BackgroundWidget : public Widget
{
public:
    BackgroundWidget(QWidget *parent, qreal radius, QPalette::ColorRole fill = QPalette::AlternateBase,
                     QPalette::ColorRole stroke = QPalette::Mid)
        : Widget(parent), m_radius(radius), m_fill(fill), m_stroke(stroke)
    {
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        {
            QPainter painter(this);
            const auto &colors = this->palette();
            const auto stroke = m_stroke == QPalette::NoRole ? QPen(Qt::NoPen) : QPen(colors.brush(m_stroke), 1);
            draw(painter, this->rect(), m_radius, colors.brush(m_fill), stroke);
        }
        Widget::paintEvent(event);
    }

private:
    qreal m_radius;
    QPalette::ColorRole m_fill;
    QPalette::ColorRole m_stroke;
};

using Panel = BackgroundWidget<QFrame>;
using Label = BackgroundWidget<QLabel>;

class Button final : public QPushButton
{
public:
    enum class Surface { Tool, Bordered, Hover, Swatch, PinClose };

    Button(QWidget *parent, Surface surface, qreal radius, QColor swatch = {})
        : QPushButton(parent), m_surface(surface), m_radius(radius), m_swatch(swatch)
    {
        setAttribute(Qt::WA_Hover);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto &colors = option.palette;
        const bool hovered = isEnabled() && underMouse();
        const bool pressed = isEnabled() && isDown();
        const bool focused = isEnabled() && hasFocus();
        auto fill = QBrush(Qt::NoBrush);
        auto stroke = QPen(Qt::NoPen);
        switch (m_surface) {
        case Surface::Tool:
            if (pressed) {
                fill = colors.midlight();
            }
            if (focused) {
                stroke = QPen(colors.link(), 1);
            }
            break;
        case Surface::Bordered:
            fill = pressed ? colors.highlight() : (hovered || focused) ? colors.midlight() : colors.button();
            stroke = QPen((hovered || focused) ? colors.link() : colors.mid(), 1);
            break;
        case Surface::Hover:
            if (hovered || focused || pressed) {
                fill = colors.midlight();
            }
            break;
        case Surface::Swatch:
            fill = m_swatch;
            if (isChecked() || hovered || focused) {
                stroke = QPen(isChecked() ? colors.windowText() : colors.link(), 2);
            }
            break;
        case Surface::PinClose:
            fill = hovered || pressed ? QColor(pressed ? "#c50f1f" : "#e81123") : QColor(24, 25, 30, 218);
            stroke = QPen(hovered || pressed ? fill : QBrush(QColor(239, 243, 250, 110)), 1);
            break;
        }

        QPainter painter(this);
        if (fill.style() != Qt::NoBrush || stroke.style() != Qt::NoPen) {
            draw(painter, rect(), m_radius, fill, stroke);
        }
        option.rect = style()->subElementRect(QStyle::SE_PushButtonContents, &option, this);
        style()->drawControl(QStyle::CE_PushButtonLabel, &option, &painter, this);
    }

private:
    Surface m_surface;
    qreal m_radius;
    QColor m_swatch;
};

class HistoryAction final : public QToolButton
{
public:
    HistoryAction(QWidget *parent, bool destructive) : QToolButton(parent), m_destructive(destructive)
    {
        setAttribute(Qt::WA_Hover);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionToolButton option;
        initStyleOption(&option);
        QPainter painter(this);
        if (isEnabled() && (underMouse() || isDown())) {
            const auto fill = m_destructive ? QBrush(QColor(isDown() ? "#c50f1f" : "#e81123")) : palette().midlight();
            draw(painter, rect(), 6, fill);
        }
        style()->drawControl(QStyle::CE_ToolButtonLabel, &option, &painter, this);
    }

private:
    bool m_destructive;
};
}
