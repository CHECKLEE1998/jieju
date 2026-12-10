#pragma once

#include "rounded_surface.h"

#include <QCursor>
#include <QScrollBar>
#include <QStyleOptionSlider>

class CompactScrollBar final : public QScrollBar
{
public:
    explicit CompactScrollBar(QWidget *parent, int trackWidth = 11, int margin = 4, int minimumHandle = 26)
        : QScrollBar(Qt::Vertical, parent), m_inset(trackWidth > 4 ? 1 : 0)
    {
        setMouseTracking(true);
        setAttribute(Qt::WA_Hover);
        setStyleSheet(QStringLiteral(R"(
            QScrollBar:vertical { background: transparent; border: none; width: %1px; margin: %2px 0; }
            QScrollBar::handle:vertical { background: transparent; min-height: %3px; }
            QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
                height: 0; background: transparent; border: none; }
            QScrollBar::up-arrow:vertical, QScrollBar::down-arrow:vertical { width: 0; height: 0; }
            QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
        )").arg(trackWidth).arg(margin).arg(minimumHandle));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionSlider option;
        initStyleOption(&option);
        const QRect handle = style()->subControlRect(QStyle::CC_ScrollBar, &option, QStyle::SC_ScrollBarSlider, this);
        const auto bounds = handle.adjusted(m_inset, 0, -m_inset, 0);
        const bool highlighted = isSliderDown() || (underMouse() && handle.contains(mapFromGlobal(QCursor::pos())));
        QPainter painter(this);
        UiSurface::draw(painter, bounds, bounds.width() / 2.0, palette().brush(highlighted ? QPalette::Link : QPalette::Mid));
    }

private:
    int m_inset;
};
