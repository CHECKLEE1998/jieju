#include "history_group_tabs.h"
#include "ui/rounded_surface.h"
#include "history_group_name.h"
#include "history_list.h"
#include "ui/motion.h"
#include "ui/tool_icons.h"

#include <QApplication>
#include <QCursor>
#include <QDragMoveEvent>
#include <QEnterEvent>
#include <QGraphicsOpacityEffect>
#include <QKeyEvent>
#include <QLineF>
#include <QLineEdit>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionTab>
#include <QToolButton>
#include <QtMath>

#include <cmath>
#include <functional>
#include <utility>

namespace {
constexpr qreal tabRadius = 7.0;
constexpr int detachDistance = 24;
constexpr int scrollEdge = 21;
constexpr int scrollInterval = 120;
constexpr int swapMargin = 8;
constexpr qreal fullSpeed = 2.3;

qreal length(const QPointF &vector)
{
    return std::hypot(vector.x(), vector.y());
}

QPointF limitedVector(const QPointF &vector, qreal limit)
{
    const auto magnitude = length(vector);
    return magnitude > limit ? vector * (limit / magnitude) : vector;
}

qreal rubberOffset(qreal displacement, qreal resistance)
{
    return displacement / (1 + qAbs(displacement) / resistance);
}

qreal resistedEdge(qreal value, qreal lower, qreal upper, qreal resistance)
{
    const qreal edge = qBound(lower, value, upper);
    return edge + rubberOffset(value - edge, resistance);
}

qreal motionStrength(const QPointF &velocity)
{
    return qMin(1.0, length(velocity) / fullSpeed);
}

QPointF springPosition(const QPointF &start, const QPointF &target, const QPointF &impulse,
                       qreal strength, qreal elapsed)
{
    if (elapsed >= 1.0) {
        return target;
    }
    // 释放动量进入阻尼弹簧，快速动作回弹更明显，最后收敛到同一目标。
    const auto displacement = start - target;
    const qreal damping = 6.4 - 1.4 * strength;
    const qreal frequency = 5.1 + 2.7 * strength;
    const auto oscillation = displacement * std::cos(frequency * elapsed)
        + (impulse + displacement * damping) * (std::sin(frequency * elapsed) / frequency);
    return target + oscillation * std::exp(-damping * elapsed);
}

class FloatingTab final : public QWidget
{
public:
    FloatingTab(QWidget *parent, std::function<void(QPainter &)> paint)
        : QWidget(parent), m_paint(std::move(paint))
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        m_paint(painter);
    }

private:
    std::function<void(QPainter &)> m_paint;
};

void revealButton(QWidget *button, bool visible, bool immediate)
{
    auto *effect = static_cast<QGraphicsOpacityEffect *>(button->graphicsEffect());
    auto *animation = effect->findChild<QPropertyAnimation *>();
    const qreal target = visible ? 1.0 : 0.0;
    if (!immediate && animation->state() == QAbstractAnimation::Running && animation->endValue() == target) {
        return;
    }
    animation->stop();
    if (effect->opacity() == target || immediate) {
        effect->setOpacity(target);
        return;
    }
    animation->setDuration(UiMotion::duration(UiMotion::controlDuration));
    animation->setStartValue(effect->opacity());
    animation->setEndValue(target);
    animation->start();
}
}

HistoryGroupTabs::HistoryGroupTabs(QWidget *parent)
    : QTabBar(parent)
{
    setObjectName(QStringLiteral("historyGroups"));
    setAccessibleName(tr("截图分组"));
    setDrawBase(false);
    setExpanding(false);
    setElideMode(Qt::ElideRight);
    setUsesScrollButtons(true);
    setMouseTracking(true);
    setAcceptDrops(true);
    m_scrollLeft = findChild<QToolButton *>(QStringLiteral("ScrollLeftButton"), Qt::FindDirectChildrenOnly);
    m_scrollRight = findChild<QToolButton *>(QStringLiteral("ScrollRightButton"), Qt::FindDirectChildrenOnly);
    for (auto *button : {m_scrollLeft.data(), m_scrollRight.data()}) {
        if (button) {
            connect(button, &QToolButton::clicked, this, [this] {
                placeEditor();
                emit tabGeometryChanged();
            });
        }
    }

    m_dragTimer.setInterval(16);
    m_dragTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_dragTimer, &QTimer::timeout, this, &HistoryGroupTabs::updateDragFrame);
    m_slideMotion.setEasingCurve(UiMotion::transitionCurve);
    m_slideMotion.setStartValue(0.0);
    m_slideMotion.setEndValue(1.0);
    connect(&m_slideMotion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        m_slideProgress = value.toReal();
        update();
        emit tabGeometryChanged();
    });
    m_tabMotion.setStartValue(0.0);
    m_tabMotion.setEndValue(1.0);
    connect(&m_tabMotion, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        const qreal elapsed = value.toReal();
        const auto point = springPosition(m_spring.start, m_spring.target, m_spring.impulse,
                                          m_spring.strength, elapsed);
        if (m_settling) {
            m_offset = point;
            m_stretch = m_spring.stretch * (1 - elapsed);
        } else {
            m_separation = point;
        }
        repaintDrag();
    });
    connect(&m_tabMotion, &QVariantAnimation::finished, this, [this] {
        if (m_settling) {
            completeDrag(m_commitMove);
        }
    });
}

HistoryGroupTabs::~HistoryGroupTabs()
{
    delete m_overlay.data();
}

int HistoryGroupTabs::addGroupTab(const QString &group, const QString &label)
{
    QString display = label;
    const int index = addTab(display.replace(u'&', QStringLiteral("&&")));
    setTabData(index, group);
    setAccessibleTabName(index, label);

    auto *button = new UiSurface::HistoryAction(this, true);
    button->setObjectName(QStringLiteral("historyGroupRemove"));
    button->setProperty("groupKey", group);
    button->setFixedSize(toolIconSize, toolIconSize);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::TabFocus);
    button->setAccessibleName(tr("删除分组「%1」").arg(group));
    button->setToolTip(button->accessibleName());
    setThemedToolIcon(*button, ToolGlyph::Cancel, 20);

    auto *effect = new QGraphicsOpacityEffect(button);
    effect->setOpacity(0);
    button->setGraphicsEffect(effect);
    auto *animation = new QPropertyAnimation(effect, "opacity", effect);
    animation->setEasingCurve(UiMotion::revealCurve);
    button->installEventFilter(this);
    connect(button, &QToolButton::clicked, this, [this, group] {
        emit groupDeleteRequested(group);
    });
    setTabButton(index, RightSide, button);
    return index;
}

void HistoryGroupTabs::setEntryDragSource(QWidget *source)
{
    m_entrySource = source;
}

QRect HistoryGroupTabs::pageConnectorRect() const
{
    const int active = currentIndex();
    if (active < 0 || (m_dragVisible && tabData(active).toString() == m_dragGroup)) {
        return {};
    }
    return tabRect(active).translated(qRound(slideOffset(active)), 0).intersected(visibleStrip());
}

int HistoryGroupTabs::groupIndex(const QString &group) const
{
    for (int index = firstGroupTab; index < count(); ++index) {
        if (tabData(index).toString() == group) {
            return index;
        }
    }
    return -1;
}

QRect HistoryGroupTabs::visibleStrip() const
{
    QRect area = rect();
    for (const auto *arrow : {m_scrollLeft.data(), m_scrollRight.data()}) {
        if (!arrow || !arrow->isVisible()) {
            continue;
        }
        if (arrow->geometry().center().x() < width() / 2) {
            area.setLeft(qMax(area.left(), arrow->geometry().right() + 1));
        } else {
            area.setRight(qMin(area.right(), arrow->geometry().left() - 1));
        }
    }
    return area;
}

QToolButton *HistoryGroupTabs::arrowAtEdge(bool right) const
{
    const auto type = right ? Qt::RightArrow : Qt::LeftArrow;
    for (auto *arrow : {m_scrollLeft.data(), m_scrollRight.data()}) {
        if (arrow && arrow->isVisible() && arrow->isEnabled() && arrow->arrowType() == type) {
            return arrow;
        }
    }
    return nullptr;
}

void HistoryGroupTabs::updateHover(const QPoint &position)
{
    const int index = visibleStrip().contains(position) ? tabAt(position) : -1;
    if (index != m_hoveredTab) {
        m_hoveredTab = index;
        refreshCloseButtons();
    }
}

void HistoryGroupTabs::refreshCloseButtons()
{
    for (int index = firstGroupTab; index < count(); ++index) {
        if (auto *button = tabButton(index, RightSide)) {
            const bool show = !m_dragVisible && tabData(index).toString() != m_editGroup
                && (index == m_hoveredTab || button->hasFocus());
            revealButton(button, show, m_dragVisible);
        }
    }
}

bool HistoryGroupTabs::event(QEvent *event)
{
    if (event->type() == QEvent::Leave) {
        updateHover(QPoint(-1, -1));
    } else if (event->type() == QEvent::Hide || event->type() == QEvent::WindowDeactivate) {
        if (m_mouseDown) {
            completeDrag(false);
        }
        updateHover(QPoint(-1, -1));
    } else if (event->type() == QEvent::UngrabMouse && m_mouseDown) {
        settleDrag(false);
    }
    return QTabBar::event(event);
}

bool HistoryGroupTabs::eventFilter(QObject *object, QEvent *event)
{
    if (m_editor && object == m_editor.data()) {
        if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) {
            const auto *key = static_cast<QKeyEvent *>(event);
            if (key->key() == Qt::Key_Escape) {
                event->accept();
                if (event->type() == QEvent::KeyPress) {
                    finishEditing(false);
                    setFocus(Qt::OtherFocusReason);
                }
                return true;
            }
        } else if (event->type() == QEvent::FocusOut
                   && static_cast<QFocusEvent *>(event)->reason() != Qt::PopupFocusReason) {
            const auto editor = m_editor;
            QTimer::singleShot(0, this, [this, editor] {
                if (editor && editor == m_editor && !editor->hasFocus()) {
                    finishEditing(true);
                }
            });
        }
    } else if (event->type() == QEvent::Enter) {
        const int index = groupIndex(object->property("groupKey").toString());
        if (index >= firstGroupTab) {
            m_hoveredTab = index;
            refreshCloseButtons();
        }
    } else if (event->type() == QEvent::Leave) {
        updateHover(mapFromGlobal(QCursor::pos()));
    } else if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut) {
        refreshCloseButtons();
    }
    return QTabBar::eventFilter(object, event);
}

void HistoryGroupTabs::startEditing(int index)
{
    const QString group = tabData(index).toString();
    if (index < firstGroupTab || group.isEmpty()) {
        return;
    }
    if (m_editor) {
        finishEditing(false);
    }
    m_editGroup = group;
    auto *editor = new QLineEdit(group, this);
    m_editor = editor;
    editor->setObjectName(QStringLiteral("historyGroupNameEditor"));
    editor->setAccessibleName(tr("分组名称"));
    editor->setAccessibleDescription(tr("最多 %1 个字符").arg(HistoryGroupName::maximumLength));
    editor->setValidator(new HistoryGroupName::Validator(editor, group));
    editor->installEventFilter(this);
    connect(editor, &QLineEdit::returnPressed, this, [this] { finishEditing(true); });
    connect(editor, &QLineEdit::textChanged, this, [this] { placeEditor(); });
    placeEditor();
    editor->show();
    editor->raise();
    editor->setFocus(Qt::OtherFocusReason);
    editor->selectAll();
    refreshCloseButtons();
}

void HistoryGroupTabs::finishEditing(bool save)
{
    auto *editor = m_editor.data();
    if (!editor) {
        return;
    }
    m_editor = nullptr;
    const QString group = std::exchange(m_editGroup, {});
    const QString name = editor->text().trimmed();
    editor->hide();
    editor->deleteLater();
    refreshCloseButtons();
    if (save && name != group) {
        emit groupRenameRequested(group, name);
    }
}

void HistoryGroupTabs::placeEditor()
{
    if (!m_editor) {
        return;
    }
    const QRect strip = visibleStrip();
    const QRect slot = tabRect(groupIndex(m_editGroup));
    if (strip.isEmpty() || slot.isEmpty()) {
        return;
    }
    const int desired = qBound(92, m_editor->fontMetrics().horizontalAdvance(m_editor->text()) + 28, 192);
    const int editorWidth = qMin(strip.width(), qMax(desired, slot.width() - 6));
    const int x = layoutDirection() == Qt::RightToLeft ? slot.right() - editorWidth - 2 : slot.left() + 3;
    m_editor->setGeometry(qBound(strip.left(), x, strip.right() - editorWidth + 1),
                          slot.top() + 1, editorWidth, qMax(1, slot.height() - 2));
}

void HistoryGroupTabs::tabLayoutChange()
{
    QTabBar::tabLayoutChange();
    placeEditor();
    emit tabGeometryChanged();
}

void HistoryGroupTabs::tabRemoved(int index)
{
    QTabBar::tabRemoved(index);
    m_hoveredTab = -1;
    m_entryTarget = -1;
    if (m_editor && groupIndex(m_editGroup) < 0) {
        finishEditing(false);
    }
    if (m_dragVisible && groupIndex(m_dragGroup) < 0) {
        completeDrag(false);
    }
}

void HistoryGroupTabs::mousePressEvent(QMouseEvent *event)
{
    if (m_settling) {
        completeDrag(m_commitMove);
    }
    if (m_editor) {
        finishEditing(true);
    }
    const int index = tabAt(event->position().toPoint());
    if (event->button() != Qt::LeftButton || index < firstGroupTab || !isTabEnabled(index)) {
        m_claimRelease = false;
        QTabBar::mousePressEvent(event);
        return;
    }

    m_claimRelease = true;
    m_mouseDown = true;
    m_animate = UiMotion::duration(UiMotion::transitionDuration) > 0;
    m_dragGroup = tabData(index).toString();
    m_anchorRect = tabRect(index);
    m_pressPosition = m_lastPosition = event->position();
    m_gestureClock.start();
    m_lastSampleTime = 0.0;
    m_lastScrollTime = -scrollInterval;
    m_destination = index;
    setFocus(Qt::MouseFocusReason);
    emit tabBarClicked(index);
    event->accept();
}

void HistoryGroupTabs::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_mouseDown) {
        updateHover(event->position().toPoint());
        QTabBar::mouseMoveEvent(event);
        return;
    }
    if (event->buttons().testFlag(Qt::LeftButton)) {
        followPointer(event->position());
    } else {
        settleDrag(false);
    }
    event->accept();
}

void HistoryGroupTabs::mouseReleaseEvent(QMouseEvent *event)
{
    if (!m_claimRelease || event->button() != Qt::LeftButton) {
        QTabBar::mouseReleaseEvent(event);
        return;
    }
    m_claimRelease = false;
    event->accept();
    if (!m_mouseDown) {
        return;
    }
    if (m_dragVisible) {
        followPointer(event->position());
        const QPoint release = mapTo(window(), event->position().toPoint());
        settleDrag(m_detached && window()->rect().contains(release));
    } else {
        const int pressed = groupIndex(m_dragGroup);
        completeDrag(false);
        if (pressed >= firstGroupTab && pressed == tabAt(event->position().toPoint())) {
            setCurrentIndex(pressed);
        }
    }
}

void HistoryGroupTabs::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int index = tabAt(event->position().toPoint());
    if (event->button() != Qt::LeftButton || index < firstGroupTab) {
        QTabBar::mouseDoubleClickEvent(event);
        return;
    }
    completeDrag(false);
    m_claimRelease = true;
    setCurrentIndex(index);
    startEditing(index);
    emit tabBarDoubleClicked(index);
    event->accept();
}

void HistoryGroupTabs::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F2 && currentIndex() >= firstGroupTab) {
        startEditing(currentIndex());
    } else if (event->key() == Qt::Key_Escape && m_mouseDown) {
        settleDrag(false);
    } else {
        QTabBar::keyPressEvent(event);
        return;
    }
    event->accept();
}

int HistoryGroupTabs::entryDropTarget(const QDropEvent &event) const
{
    if (!m_entrySource || event.source() != m_entrySource || !event.mimeData()->hasFormat(historyEntryMimeType)) {
        return -1;
    }
    const QPoint point = event.position().toPoint();
    const int index = visibleStrip().contains(point) ? tabAt(point) : -1;
    return index >= ungroupedTab && index != currentIndex() ? index : -1;
}

void HistoryGroupTabs::dragEnterEvent(QDragEnterEvent *event)
{
    if (m_entrySource && event->source() == m_entrySource && event->mimeData()->hasFormat(historyEntryMimeType)) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void HistoryGroupTabs::dragMoveEvent(QDragMoveEvent *event)
{
    m_entryTarget = entryDropTarget(*event);
    if (m_entryTarget >= 0) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
    update();
}

void HistoryGroupTabs::dragLeaveEvent(QDragLeaveEvent *event)
{
    m_entryTarget = -1;
    update();
    event->accept();
}

void HistoryGroupTabs::dropEvent(QDropEvent *event)
{
    const int index = entryDropTarget(*event);
    m_entryTarget = -1;
    update();
    if (index < 0) {
        event->ignore();
        return;
    }

    event->acceptProposedAction();
    emit entryDropped(tabData(index).toString());
}

void HistoryGroupTabs::sampleVelocity(const QPointF &position)
{
    if (position == m_lastPosition) {
        return;
    }
    const qreal now = m_gestureClock.nsecsElapsed() / 1'000'000.0;
    const qreal interval = qBound(4.0, now - m_lastSampleTime, 48.0);
    const auto sample = limitedVector((position - m_lastPosition) / interval, 3.5);
    const qreal weight = qBound(0.22, 1 - std::exp(-interval / 36.0), 0.80);
    m_velocity = pointerVelocity() * (1 - weight) + sample * weight;
    m_lastSampleTime = now;
}

QPointF HistoryGroupTabs::pointerVelocity() const
{
    const qreal now = m_gestureClock.nsecsElapsed() / 1'000'000.0;
    const qreal idle = qMax(0.0, now - m_lastSampleTime - 32.0);
    const auto velocity = m_velocity * std::exp(-idle / 56.0);
    return length(velocity) < 0.012 ? QPointF() : velocity;
}

bool HistoryGroupTabs::updateDeformation()
{
    if (!m_animate) {
        return false;
    }
    const auto velocity = pointerVelocity();
    const auto movement = m_lastPosition - m_pressPosition;
    const qreal speed = motionStrength(velocity);
    const qreal tension = qMin(1.0, length(movement) / detachDistance);
    const auto direction = speed > 0.045 ? velocity : movement;
    const qreal angle = direction.isNull() ? 0.0 : std::atan2(direction.y(), direction.x());
    const qreal stretch = (m_detached ? 0.02 : 0.09 * tension) + 0.17 * speed;
    const QPointF lag = m_detached ? limitedVector(velocity * -(6.0 + 7.0 * speed), 15.0) : QPointF();
    const bool changed = qAbs(m_stretch - stretch) > 0.001
        || qAbs(m_stretchAngle - angle) > 0.003 || length(m_followLag - lag) > 0.08;
    m_stretch = stretch;
    m_stretchAngle = angle;
    m_followLag = lag;
    return changed;
}

void HistoryGroupTabs::startSpring(const QPointF &start, const QPointF &target, const QPointF &velocity, int duration)
{
    m_tabMotion.stop();
    m_spring = {start, target, limitedVector(velocity * 55.0, 82.0), motionStrength(velocity), m_stretch};
    m_tabMotion.setDuration(duration);
    m_tabMotion.start();
}

void HistoryGroupTabs::followPointer(const QPointF &position)
{
    if (m_animate) {
        sampleVelocity(position);
    }
    m_lastPosition = position;
    const QPointF movement = position - m_pressPosition;
    const qreal travel = length(movement);
    const int threshold = qMax(detachDistance, QApplication::startDragDistance() + 10);
    const bool detach = !m_detached && travel >= threshold;
    if (!m_dragVisible && (detach || (m_animate && travel >= 2))) {
        m_dragVisible = true;
        setCursor(Qt::ClosedHandCursor);
        refreshCloseButtons();
    }

    const auto attachedOffset = movement / (1 + travel / 26.0);
    if (detach) {
        m_detached = true;
    }
    if (m_detached) {
        const QRect strip = visibleStrip();
        const qreal anchor = m_anchorRect.center().x();
        m_offset = {resistedEdge(anchor + movement.x(), strip.left(), qMax(strip.left(), strip.right()), 34.0) - anchor,
                    resistedEdge(movement.y(), -28.0, 28.0, 22.0)};
    } else {
        m_offset = attachedOffset;
    }
    updateDeformation();

    if (detach && m_animate) {
        const auto velocity = pointerVelocity();
        m_separation = attachedOffset - m_offset - m_followLag;
        startSpring(m_separation, {}, velocity, UiMotion::controlDuration + qRound(56.0 * motionStrength(velocity)));
    }
    if (m_detached) {
        updateDestination();
    }
    if (m_dragVisible && !m_dragTimer.isActive()) {
        m_dragTimer.start();
    }
    repaintDrag();
}

void HistoryGroupTabs::updateDragFrame()
{
    bool changed = updateDeformation();
    const qint64 elapsed = m_gestureClock.elapsed();
    if (m_detached && elapsed - m_lastScrollTime >= scrollInterval) {
        const QRect strip = visibleStrip();
        QToolButton *arrow = nullptr;
        if (m_lastPosition.x() > strip.right() - scrollEdge) {
            arrow = arrowAtEdge(true);
        } else if (m_lastPosition.x() < strip.left() + scrollEdge) {
            arrow = arrowAtEdge(false);
        }
        if (arrow) {
            m_lastScrollTime = elapsed;
            arrow->click();
            updateDestination();
            changed = true;
        }
    }
    if (changed) {
        repaintDrag();
    }
}

void HistoryGroupTabs::updateDestination()
{
    const int source = groupIndex(m_dragGroup);
    if (source < firstGroupTab) {
        return;
    }
    const int direction = layoutDirection() == Qt::RightToLeft ? -1 : 1;
    const qreal center = direction * (m_anchorRect.center().x() + m_offset.x());
    int destination = qBound(firstGroupTab, m_destination, count() - 1);

    // 从目标的两侧留出不同的交换线，轻微来回抖动不会撤销已显示的预排。
    while (destination + 1 < count()) {
        const int next = destination < source ? destination : destination + 1;
        if (center <= direction * tabRect(next).center().x() + swapMargin) {
            break;
        }
        ++destination;
    }
    while (destination > firstGroupTab) {
        const int previous = destination > source ? destination : destination - 1;
        if (center >= direction * tabRect(previous).center().x() - swapMargin) {
            break;
        }
        --destination;
    }
    retargetSlides(destination);
}

void HistoryGroupTabs::retargetSlides(int destination)
{
    if (m_destination == destination && m_slides.size() == count()) {
        return;
    }
    const int source = groupIndex(m_dragGroup);
    if (source < firstGroupTab) {
        return;
    }
    const int direction = layoutDirection() == Qt::RightToLeft ? -1 : 1;
    const int width = tabRect(source).width();
    m_slideMotion.stop();
    m_slides.resize(count());
    for (int index = firstGroupTab; index < count(); ++index) {
        qreal next = 0.0;
        if (source < index && index <= destination) {
            next = -direction * width;
        } else if (destination <= index && index < source) {
            next = direction * width;
        }
        m_slides[index] = {slideOffset(index), next};
    }
    m_destination = destination;
    if (m_animate) {
        m_slideProgress = 0.0;
        m_slideMotion.setDuration(UiMotion::revealDuration);
        m_slideMotion.start();
    } else {
        m_slideProgress = 1.0;
    }
}

qreal HistoryGroupTabs::slideOffset(int index) const
{
    if (index < firstGroupTab || index >= m_slides.size()) {
        return 0.0;
    }
    const auto slide = m_slides.at(index);
    return slide.from + (slide.to - slide.from) * m_slideProgress;
}

QRectF HistoryGroupTabs::landingRect() const
{
    const int source = groupIndex(m_dragGroup);
    if (source < firstGroupTab || m_destination < firstGroupTab) {
        return {};
    }
    const QRectF tab(tabRect(m_destination));
    const bool right = (m_destination > source) != (layoutDirection() == Qt::RightToLeft);
    const qreal left = source == m_destination || !right ? tab.left() : tab.right() - m_anchorRect.width();
    return QRectF(QPointF(left, tab.top()), m_anchorRect.size());
}

QRectF HistoryGroupTabs::ghostRect() const
{
    return m_anchorRect.translated(m_offset + m_separation + m_followLag);
}

void HistoryGroupTabs::repaintDrag()
{
    QWidget *host = window();
    if (m_dragVisible && host) {
        if (!m_overlay) {
            m_overlay = new FloatingTab(host, [this](QPainter &painter) { paintFloatingTab(painter); });
            m_overlay->setObjectName(QStringLiteral("historyGroupDragPreview"));
        }
        const QPoint top = mapTo(host, QPoint());
        const QRect bounds = ghostRect().united(m_detached ? ghostRect() : m_anchorRect)
                                 .toAlignedRect().adjusted(-15, -15, 15, 15).translated(top);
        m_overlay->setGeometry(bounds.intersected(host->rect()));
        m_overlay->setVisible(!m_overlay->geometry().isEmpty());
        m_overlay->raise();
        m_overlay->update();
    }
    update();
    emit tabGeometryChanged();
}

void HistoryGroupTabs::paintFloatingTab(QPainter &painter) const
{
    const int index = groupIndex(m_dragGroup);
    if (index < firstGroupTab || !m_overlay) {
        return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    painter.translate(mapToGlobal(QPoint()) - m_overlay->mapToGlobal(QPoint()));

    const QRectF ghost = ghostRect();
    const QRectF head = ghost.adjusted(1, 1, -2, -1);
    const QPointF center = head.center();
    const qreal stretch = qMin(m_stretch, 17.0 / qMax(1.0, head.width()));
    QTransform shape;
    shape.translate(center.x(), center.y());
    const qreal angle = qRadiansToDegrees(m_stretchAngle);
    shape.rotate(angle);
    shape.scale(1 + stretch, 1 - stretch * 0.58);
    shape.rotate(-angle);
    shape.translate(-center.x(), -center.y());
    QPainterPath skin;
    skin.addPath(UiSurface::outline(head, tabRadius));
    QPainterPath body = shape.map(skin);

    if (!m_detached) {
        // 标签还黏在原槽，拉开的前缘变形，文字仍留在前缘的原始尺度内。
        const QRectF home = m_anchorRect.adjusted(1, 1, -2, -1);
        QPainterPath fixed;
        fixed.addPath(UiSurface::outline(home, tabRadius));
        const QPointF a = home.center();
        const QPointF delta = center - a;
        const qreal distance = length(delta);
        if (distance > 1) {
            const QPointF side = QPointF(-delta.y(), delta.x()) * (6.0 / distance);
            QPainterPath neck(a + side);
            neck.cubicTo(a + delta * 0.35 + side * 0.35, a + delta * 0.65 + side * 0.35, a + delta + side);
            neck.lineTo(a + delta - side);
            neck.cubicTo(a + delta * 0.65 - side * 0.35, a + delta * 0.35 - side * 0.35, a - side);
            neck.closeSubpath();
            fixed = fixed.united(neck);
        }
        body = body.united(fixed);
    }

    auto accent = palette().link().color();
    accent.setAlpha(m_detached ? 190 : 232);
    painter.setPen(QPen(accent, 1.15));
    painter.setBrush(index == currentIndex() ? palette().base() : palette().alternateBase());
    painter.drawPath(body);

    painter.setFont(font());
    painter.setPen(palette().windowText().color());
    const QRect label = ghost.toAlignedRect().adjusted(9, 2, -9, -2);
    const QString name = painter.fontMetrics().elidedText(accessibleTabName(index), Qt::ElideRight, label.width());
    painter.drawText(label, Qt::AlignCenter | Qt::TextSingleLine, name);
}

void HistoryGroupTabs::settleDrag(bool commit)
{
    m_mouseDown = false;
    m_dragTimer.stop();
    if (!m_dragVisible || !m_animate) {
        completeDrag(commit);
        return;
    }
    const int source = groupIndex(m_dragGroup);
    if (!commit) {
        retargetSlides(source);
    }
    const QRectF landing = landingRect();
    const QPointF target = landing.isEmpty() ? QPointF() : landing.topLeft() - m_anchorRect.topLeft();
    const QPointF start = ghostRect().topLeft() - m_anchorRect.topLeft();
    const auto velocity = pointerVelocity();
    m_offset = start;
    m_separation = {};
    m_followLag = {};
    m_settling = true;
    m_commitMove = commit;
    startSpring(start, target, velocity, UiMotion::revealDuration + qRound(90.0 * motionStrength(velocity)));
}

void HistoryGroupTabs::completeDrag(bool commit)
{
    const QString group = m_dragGroup;
    const int source = groupIndex(group);
    const int destination = m_destination;
    m_dragTimer.stop();
    m_slideMotion.stop();
    m_tabMotion.stop();
    m_mouseDown = m_dragVisible = m_detached = m_settling = m_commitMove = false;
    m_dragGroup.clear();
    m_offset = {};
    m_separation = {};
    m_velocity = {};
    m_followLag = {};
    m_stretch = 0.0;
    m_stretchAngle = 0.0;
    m_slides.clear();
    m_slideProgress = 1.0;
    m_destination = -1;
    if (m_overlay) {
        m_overlay->hide();
    }
    unsetCursor();
    updateHover(mapFromGlobal(QCursor::pos()));
    refreshCloseButtons();
    update();
    emit tabGeometryChanged();
    if (commit && source >= firstGroupTab && destination >= firstGroupTab && destination != source) {
        emit groupMoved(group, destination - firstGroupTab);
    }
}

void HistoryGroupTabs::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(visibleStrip());
    if (m_dragVisible && m_detached) {
        QColor tint = palette().link().color();
        tint.setAlpha(84);
        painter.setPen(QPen(tint, 1.0));
        tint.setAlpha(27);
        painter.setBrush(tint);
        painter.drawPath(UiSurface::outline(landingRect().adjusted(2, 1, -3, -2), tabRadius));
    }

    const int dragged = m_dragVisible ? groupIndex(m_dragGroup) : -1;
    const auto drawTab = [this, &painter, dragged](int index) {
        if (index == dragged || !isTabVisible(index)) {
            return;
        }
        QStyleOptionTab option;
        initStyleOption(&option, index);
        if (m_dragVisible) {
            option.rect.translate(qRound(slideOffset(index)), 0);
            option.state &= ~(QStyle::State_MouseOver | QStyle::State_Sunken);
        }

        const bool selected = index == currentIndex();
        const auto bounds = QRectF(option.rect).adjusted(0.5, 0.5, -3.5, 0);
        const auto shape = UiSurface::outline(bounds, tabRadius, true);
        painter.fillPath(shape, selected ? palette().base() : palette().alternateBase());
        painter.save();
        painter.setClipRect(bounds.adjusted(-1, -1, 1, -0.5), Qt::IntersectClip);
        painter.setPen(palette().mid().color());
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(shape);
        painter.restore();
        style()->drawControl(QStyle::CE_TabBarTabLabel, &option, &painter, this);
    };
    for (int index = 0; index < count(); ++index) {
        if (index != currentIndex()) {
            drawTab(index);
        }
    }
    if (currentIndex() >= 0) {
        drawTab(currentIndex());
    }
    if (m_entryTarget >= ungroupedTab && m_entryTarget < count()) {
        painter.setPen(QPen(palette().link().color(), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(UiSurface::outline(tabRect(m_entryTarget).adjusted(1, 1, -2, -2), tabRadius));
    }
}
