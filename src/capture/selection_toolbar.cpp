#include "selection_toolbar.h"

#include "ui/motion.h"
#include "ui/tool_icons.h"

#include <QGridLayout>
#include <QLineF>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

#include <cmath>

namespace {
constexpr int buttonWidth = 35;
constexpr int buttonHeight = 40;
constexpr int padding = 5;
constexpr int separatorGap = 1;
constexpr int separatorWidth = 1;
constexpr int spacing = separatorWidth + 2 * separatorGap;
constexpr int singleRowClearance = 96;
constexpr qreal pi = 3.141592653589793;
}

SelectionToolbar::SelectionToolbar(QWidget *parent)
    : QFrame(parent), m_grid(new QGridLayout)
{
    setObjectName(QStringLiteral("selectionTools"));
    setCursor(Qt::ArrowCursor);
    setStyleSheet(QStringLiteral(R"(
        QFrame#selectionTools { background: palette(alternate-base); border: none; border-radius: 13px; }
        QPushButton { background: transparent; border: none; border-radius: 10px; }
        QPushButton:pressed { background: palette(midlight); }
        QPushButton:focus { border: 1px solid palette(link); }
    )"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(padding, padding, padding, padding);
    layout->setSpacing(5);
    m_grid->setSpacing(spacing);
    layout->addLayout(m_grid);

    m_delay.setSingleShot(true);
    m_delay.setTimerType(Qt::PreciseTimer);
    connect(&m_delay, &QTimer::timeout, this, &SelectionToolbar::moveHighlight);
    m_motion.setStartValue(0.0);
    m_motion.setEndValue(1.0);
    m_motion.setEasingCurve(UiMotion::transitionCurve);
    connect(&m_motion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_progress = value.toReal();
        update();
    });
    connect(&m_motion, &QVariantAnimation::finished, this, &SelectionToolbar::hoverHighlightChanged);
}

void SelectionToolbar::addButton(QPushButton *button)
{
    addAdjacentButtons({button});
}

void SelectionToolbar::addAdjacentButtons(std::initializer_list<QPushButton *> buttons)
{
    const int previousCount = int(m_buttons.size());
    for (auto *button : buttons) {
        if (button->isHidden()) {
            continue;
        }
        button->setFixedSize(buttonWidth, buttonHeight);
        button->setMouseTracking(true);
        button->setIconSize(QSize(toolIconSize, toolIconSize));
        m_buttons.append(button);
        m_grid->addWidget(button, 0, int(m_buttons.size()) - 1);
    }
    if (m_buttons.size() > previousCount) {
        m_buttonGroups.append(int(m_buttons.size()) - previousCount);
    }
}

void SelectionToolbar::addSeparator()
{
    m_separatorIndex = int(m_buttons.size());
}

void SelectionToolbar::setOptions(QWidget *options)
{
    layout()->addWidget(options);
}

void SelectionToolbar::fitWidth(int available)
{
    if (m_buttons.isEmpty()) {
        return;
    }
    const int count = int(m_buttons.size());
    int maxColumns = qBound(1, (available - 2 * padding + spacing) / (buttonWidth + spacing), count);
    const int fullRowWidth = count * (buttonWidth + spacing) + 2 * padding - spacing;
    // 工具栏接近占满窄屏时保持两行，避免挡住取色气泡的位置。
    if (maxColumns == count && count > 1 && available < fullRowWidth + singleRowClearance) {
        --maxColumns;
    }
    const int rows = (count + maxColumns - 1) / maxColumns;
    const int columns = (count + rows - 1) / rows;
    if (columns == m_columns) {
        return;
    }
    m_columns = columns;
    clearHover();
    int index = 0;
    int row = 0;
    int column = 0;
    const bool splitAtSeparator = rows == 2 && m_separatorIndex > 0 && m_separatorIndex < columns
        && count - m_separatorIndex <= columns;
    for (int group : m_buttonGroups) {
        const bool startsCaptureRow = splitAtSeparator && index == m_separatorIndex && column != 0;
        if (startsCaptureRow || (group <= columns && column + group > columns)) {
            ++row;
            column = 0;
        }
        for (int i = 0; i < group; ++i) {
            auto *button = m_buttons.at(index++);
            m_grid->removeWidget(button);
            m_grid->addWidget(button, row, column);
            if (++column == columns) {
                ++row;
                column = 0;
            }
        }
    }
}

void SelectionToolbar::hover(QPushButton *button)
{
    if (m_pending == button) {
        return;
    }
    m_pending = button;
    m_delay.stop();
    if (button && m_to.isEmpty()) {
        m_from = m_to = QRectF(button->geometry());
        update();
    } else if (!m_to.isEmpty() && (!button || m_to != QRectF(button->geometry()))) {
        const int delay = UiMotion::duration(UiMotion::hoverDelay);
        if (delay == 0) {
            moveHighlight();
            return;
        }
        m_delay.start(delay);
    }
    emit hoverHighlightChanged();
}

void SelectionToolbar::clearHover()
{
    m_pending.clear();
    m_delay.stop();
    m_motion.stop();
    m_from = {};
    m_to = {};
    m_progress = 1;
    update();
    emit hoverHighlightChanged();
}

void SelectionToolbar::updateHoverGeometry()
{
    if (m_pending && !m_delay.isActive() && m_to != QRectF(m_pending->geometry())) {
        moveHighlight();
    }
}

QPushButton *SelectionToolbar::hoveredButton() const
{
    return m_pending.data();
}

QPushButton *SelectionToolbar::settledHoverButton() const
{
    if (!m_pending || !m_pending->isVisible() || m_delay.isActive()
        || m_motion.state() != QAbstractAnimation::Stopped || m_to.isEmpty()
        || m_to != QRectF(m_pending->geometry())) {
        return nullptr;
    }
    return m_pending.data();
}

void SelectionToolbar::moveHighlight()
{
    if (!m_pending || !m_pending->isVisible()) {
        clearHover();
        return;
    }

    const QRectF target(m_pending->geometry());
    const int time = UiMotion::duration(UiMotion::transitionDuration);
    if (target != m_to || time == 0) {
        m_motion.stop();
        m_from = highlightBounds();
        m_to = target;
        m_progress = time == 0 ? 1 : 0;
        if (time == 0) {
            update();
        } else {
            m_motion.setDuration(time);
            m_motion.start();
        }
    }
    emit hoverHighlightChanged();
}

QRectF SelectionToolbar::highlightBounds() const
{
    return QRectF(m_from.topLeft() + (m_to.topLeft() - m_from.topLeft()) * m_progress,
                  m_from.size() + (m_to.size() - m_from.size()) * m_progress);
}

void SelectionToolbar::paintEvent(QPaintEvent *event)
{
    QFrame::paintEvent(event);
    QPainter painter(this);
    paintSeparator(painter);
    if (m_to.isEmpty()) {
        return;
    }
    QRectF bounds = highlightBounds().adjusted(1, 1, -1, -1);
    const QPointF direction = m_to.center() - m_from.center();
    const qreal wave = std::sin(pi * m_progress);
    const qreal stretch = qMin(18.0, QLineF(QPointF(), direction).length() * 0.37) * wave;
    // 前缘先拉长，后缘再收回，移动中略微压扁垂直于方向的一边。
    if (qAbs(direction.x()) >= qAbs(direction.y())) {
        bounds.adjust(direction.x() >= 0 ? -stretch * 0.3 : -stretch * 0.7, wave * 3,
                      direction.x() >= 0 ? stretch * 0.7 : stretch * 0.3, -wave * 3);
    } else {
        bounds.adjust(wave * 3, direction.y() >= 0 ? -stretch * 0.3 : -stretch * 0.7,
                      -wave * 3, direction.y() >= 0 ? stretch * 0.7 : stretch * 0.3);
    }
    painter.setRenderHint(QPainter::Antialiasing);
    QColor highlight = palette().color(QPalette::Link);
    highlight.setAlpha(48);
    painter.setBrush(highlight);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(bounds, 10 + 6 * wave, 10 + 6 * wave);
}

void SelectionToolbar::paintSeparator(QPainter &painter) const
{
    if (m_separatorIndex <= 0 || m_separatorIndex >= m_buttons.size()) {
        return;
    }
    const QRect before = m_buttons.at(m_separatorIndex - 1)->geometry();
    const QRect after = m_buttons.at(m_separatorIndex)->geometry();
    constexpr int inset = 9;
    const QColor color = palette().color(QPalette::Mid);
    if (before.top() == after.top()) {
        painter.fillRect(after.left() - separatorGap - separatorWidth, before.top() + inset,
                         separatorWidth, before.height() - 2 * inset, color);
    } else {
        painter.fillRect(after.left() + inset, after.top() - separatorGap - separatorWidth,
                         before.right() - after.left() + 1 - 2 * inset, separatorWidth, color);
    }
}
