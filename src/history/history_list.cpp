#include "history_list.h"
#include "ui/rounded_surface.h"
#include "capture_history.h"
#include "history_panel.h"
#include "ui/motion.h"
#include "ui/scroll_bar_style.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDrag>
#include <QDropEvent>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLinearGradient>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPaintEvent>
#include <QPointer>
#include <QScrollBar>
#include <QShortcut>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QToolTip>
#include <QUrl>
#include <QVariantAnimation>

#include <algorithm>
#include <utility>

namespace {
constexpr int actionSide = 32;
constexpr int rowInset = 8;
constexpr int actionSlide = 6;
constexpr int contentGap = 8;
constexpr int tagGap = 6;
constexpr int tagPadding = 7;

struct EntryLabelRects
{
    QRect group;
    QRect name;
};

QFont tagFont(QFont font)
{
    if (font.pixelSize() > 0) {
        font.setPixelSize(qMax(9, font.pixelSize() - 2));
    } else {
        font.setPointSizeF(qMax(7.0, font.pointSizeF() - 1.0));
    }
    return font;
}

EntryLabelRects labelRects(QRect area, const QString &group, const QFont &font)
{
    if (group.isEmpty()) {
        return {{}, area};
    }
    const QFontMetrics metrics(tagFont(font));
    const int width = std::min({110, area.width() - 22 - tagGap, metrics.horizontalAdvance(group) + 2 * tagPadding});
    if (width < metrics.horizontalAdvance(QStringLiteral("…")) + 2 * tagPadding) {
        return {{}, area};
    }

    const int height = qMin(area.height(), metrics.height() + 6);
    const QRect tag(area.left(), area.center().y() - height / 2, width, height);
    area.setLeft(tag.right() + 1 + tagGap);
    return {tag, area};
}

void paintScrollingName(QPainter &painter, const QRect &area, const QString &name,
                        const QFontMetrics &metrics, qreal scrollOffset)
{
    if (area.isEmpty()) {
        return;
    }

    const qreal overflow = qMax(0, metrics.horizontalAdvance(name) - area.width());
    const qreal offset = qBound(0.0, scrollOffset, overflow);
    if (overflow > 0.0) {
        const qreal fadeWidth = qMin(14.0, area.width() / 2.0);
        const qreal fraction = fadeWidth / area.width();
        const QColor ink = painter.pen().color();
        const auto edgeColor = [ink, fadeWidth](qreal clipped) {
            QColor edge = ink;
            edge.setAlphaF(ink.alphaF() * (1.0 - qMin(clipped / fadeWidth, 1.0)));
            return edge;
        };

        QLinearGradient fade(area.left(), area.top(), area.left() + area.width(), area.top());
        fade.setColorAt(0.0, edgeColor(offset));
        fade.setColorAt(fraction, ink);
        fade.setColorAt(1.0 - fraction, ink);
        fade.setColorAt(1.0, edgeColor(overflow - offset));
        painter.setPen(QPen(QBrush(fade), 0));
    }
    const qreal baseline = area.center().y() + (metrics.ascent() - metrics.descent()) / 2.0;
    painter.drawText(QPointF(area.left() - offset, baseline), name);
}

void paintGroupTag(QPainter &painter, const QRect &rect, const QString &text, const QFont &font,
                   const QPalette &palette, QPalette::ColorGroup group)
{
    if (rect.isEmpty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(palette.color(group, QPalette::Mid));
    painter.setBrush(palette.brush(group, QPalette::AlternateBase));
    painter.drawPath(UiSurface::outline(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), 6));
    painter.setPen(palette.color(group, QPalette::WindowText));
    painter.setFont(tagFont(font));
    const auto label = rect.adjusted(tagPadding, 0, -tagPadding, 0);
    painter.drawText(label, Qt::AlignCenter | Qt::TextSingleLine,
                     painter.fontMetrics().elidedText(text, Qt::ElideRight, label.width()));
    painter.restore();
}
}

class HistoryDropPreview final : public QObject
{
public:
    struct Shift
    {
        int first = 0;
        int end = 0;
        int distance = 0;

        int at(int row) const
        {
            return row >= first && row < end ? distance : 0;
        }
    };

    explicit HistoryDropPreview(HistoryList &view) : QObject(&view), m_view(view)
    {
        m_motion.setStartValue(0.0);
        m_motion.setEndValue(1.0);
        m_motion.setEasingCurve(UiMotion::transitionCurve);
        connect(&m_motion, &QVariantAnimation::valueChanged, this, [this] { m_view.viewport()->update(); });
    }

    int offset(int row) const
    {
        const int target = m_target.at(row);
        if (m_motion.state() != QAbstractAnimation::Running) {
            return target;
        }
        int previous = 0;
        for (const auto &shift : m_from) {
            if (row >= shift.first && row < shift.end) {
                previous = shift.distance;
                break;
            }
        }
        return qRound(previous + (target - previous) * m_motion.currentValue().toReal());
    }

    void slideTo(Shift target)
    {
        if (target.first >= target.end) {
            target = {};
        }
        if (m_target.first == target.first && m_target.end == target.end && m_target.distance == target.distance) {
            return;
        }

        // 每次改放置点时从当前画面继续移动，避免快速换行时跳回原位。
        QList<int> boundaries;
        for (const auto &shift : std::as_const(m_from)) {
            boundaries.append(shift.first);
            boundaries.append(shift.end);
        }
        if (m_target.distance != 0) {
            boundaries.append(m_target.first);
            boundaries.append(m_target.end);
        }
        std::sort(boundaries.begin(), boundaries.end());
        boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());
        QList<Shift> current;
        for (qsizetype i = 1; i < boundaries.size(); ++i) {
            const int first = boundaries.at(i - 1);
            const int end = boundaries.at(i);
            const int distance = offset(first);
            if (distance == 0) {
                continue;
            }
            if (!current.isEmpty() && current.last().end == first && current.last().distance == distance) {
                current.last().end = end;
            } else {
                current.append({first, end, distance});
            }
        }

        m_motion.stop();
        m_from = std::move(current);
        m_target = target;
        const int duration = UiMotion::duration(UiMotion::revealDuration);
        if (duration != 0) {
            m_motion.setDuration(duration);
            m_motion.start();
        }
        m_view.viewport()->update();
    }

    void reset()
    {
        m_motion.stop();
        m_from.clear();
        m_target = {};
        m_view.viewport()->update();
    }

private:
    HistoryList &m_view;
    QVariantAnimation m_motion;
    QList<Shift> m_from;
    Shift m_target;
};

class HistoryRowDelegate final : public QStyledItemDelegate
{
public:
    explicit HistoryRowDelegate(HistoryList &view) : QStyledItemDelegate(&view), m_view(view) {}

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem item(option);
        initStyleOption(&item, index);
        item.rect = m_view.boundedRow(item.rect);
        if (item.rect.isEmpty()) {
            return;
        }

        const auto thumbnail = item.icon;
        const auto label = item.text;
        const auto group = !item.state.testFlag(QStyle::State_Enabled) ? QPalette::Disabled
                         : item.state.testFlag(QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
        const bool selected = item.state.testFlag(QStyle::State_Selected);
        const bool hovered = index == m_view.m_hovered || item.state.testFlag(QStyle::State_MouseOver);
        const bool keyboardFocus = item.state.testFlag(QStyle::State_HasFocus)
            && m_view.testAttribute(Qt::WA_KeyboardFocusChange);
        painter->save();
        if (selected || hovered || keyboardFocus) {
            const auto fill = selected ? item.palette.brush(group, QPalette::Midlight)
                : hovered ? item.palette.brush(group, QPalette::Light) : QBrush(Qt::NoBrush);
            const auto stroke = selected || keyboardFocus
                ? QPen(item.palette.brush(group, QPalette::Link), keyboardFocus ? 2 : 1)
                : QPen(Qt::NoPen);
            UiSurface::draw(*painter, item.rect, 6, fill, stroke);
        }
        painter->setClipRect(item.rect, Qt::IntersectClip);
        const auto mode = item.state.testFlag(QStyle::State_Enabled) ? QIcon::Normal : QIcon::Disabled;
        thumbnail.paint(painter, m_view.thumbnailRect(item.rect), Qt::AlignCenter, mode);

        const auto category = index.data(CaptureHistory::GroupLabelRole).toString();
        const auto areas = labelRects(m_view.labelRect(index, item.rect), category, item.font);
        paintGroupTag(*painter, areas.group, category, item.font, item.palette, group);

        const auto &labelArea = areas.name;
        painter->setClipRect(labelArea, Qt::IntersectClip);
        painter->setFont(item.font);
        const auto textRole = selected ? QPalette::HighlightedText : QPalette::Text;
        painter->setPen(item.palette.color(group, textRole));
        if (index == m_view.m_hovered && m_view.m_labelAnimation->state() == QAbstractAnimation::Running) {
            paintScrollingName(*painter, labelArea, label, item.fontMetrics,
                               m_view.m_labelAnimation->currentValue().toReal());
        } else {
            painter->drawText(labelArea, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                              item.fontMetrics.elidedText(label, Qt::ElideRight, labelArea.width()));
        }
        painter->restore();
    }

    QWidget *createEditor(QWidget *parent, const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        auto *editor = new QLineEdit(parent);
        editor->setObjectName(QStringLiteral("historyEntryNameEditor"));
        editor->setAccessibleName(HistoryPanel::tr("截图名称"));
        return editor;
    }

    void setEditorData(QWidget *editor, const QModelIndex &index) const override
    {
        auto *lineEdit = static_cast<QLineEdit *>(editor);
        lineEdit->setText(index.data(Qt::EditRole).toString());
        lineEdit->selectAll();
    }

    void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
    {
        if (!model->setData(index, static_cast<QLineEdit *>(editor)->text(), Qt::EditRole)) {
            emit m_view.entryRenameFailed();
        }
    }

    void updateEditorGeometry(QWidget *editor, const QStyleOptionViewItem &option,
                              const QModelIndex &index) const override
    {
        const QRect area = m_view.nameRect(index, m_view.boundedRow(option.rect));
        const int height = qMin(area.height(), qMax(26, editor->sizeHint().height()));
        editor->setGeometry(area.left() - 4, area.center().y() - height / 2, area.width() + 4, height);
    }

private:
    HistoryList &m_view;
};

HistoryList::HistoryList(QWidget *parent, const std::function<void(const QModelIndex &)> &remove,
                         const std::function<void(const QModelIndex &)> &pin)
    : QListView(parent), m_actions(new QWidget(viewport())),
      m_grip(makeAction(viewport(), ToolGlyph::Grip, QStringLiteral("moveHistoryEntry"),
                        HistoryPanel::tr("拖动排序或移到其他分组"))),
      m_hoverAnimation(new QVariantAnimation(this)), m_labelAnimation(new QVariantAnimation(this)),
      m_dropPreview(new HistoryDropPreview(*this))
{
    setObjectName(QStringLiteral("historyList"));
    setAccessibleName(HistoryPanel::tr("截图历史"));
    setAccessibleDescription(HistoryPanel::tr("按住 Alt 点击切换选中状态，拖动可以框选。按 F2 重命名。单选时按 P 贴图，按 Delete 删除。"));
    setIconSize(QSize(48, 36));
    setUniformItemSizes(true);
    setResizeMode(QListView::Adjust);
    setItemDelegate(new HistoryRowDelegate(*this));
    setMouseTracking(true);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBar(new CompactScrollBar(this));
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setSelectionRectVisible(true);
    setAcceptDrops(true);
    viewport()->setAcceptDrops(true);
    // 视觉手柄不接收鼠标，按下到松开均由视口处理。
    m_grip->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_grip->hide();
    m_hoverAnimation->setEasingCurve(UiMotion::revealCurve);
    m_labelAnimation->setObjectName(QStringLiteral("historyLabelScroll"));
    m_labelAnimation->setLoopCount(-1);
    for (auto *side : {m_actions, static_cast<QWidget *>(m_grip)}) {
        auto *effect = new QGraphicsOpacityEffect(side);
        effect->setOpacity(0);
        side->setGraphicsEffect(effect);
    }
    connect(m_hoverAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) { positionActions(value.toReal()); });
    connect(m_hoverAnimation, &QVariantAnimation::finished, this, &HistoryList::startLabelScroll);
    connect(m_labelAnimation, &QVariantAnimation::valueChanged, this, [this] {
        if (m_hovered.isValid()) {
            viewport()->update(nameRect(m_hovered, boundedRow(visualRect(m_hovered))));
        }
    });

    auto *actions = new QHBoxLayout(m_actions);
    actions->setContentsMargins(0, 0, 0, 0);
    actions->setSpacing(2);
    auto *pinButton = makeAction(m_actions, ToolGlyph::Pin, QStringLiteral("pinHistoryEntry"), HistoryPanel::tr("贴到桌面"));
    auto *deleteButton = makeAction(m_actions, ToolGlyph::Remove, QStringLiteral("deleteHistoryEntry"), HistoryPanel::tr("删除截图"));
    actions->addWidget(pinButton);
    actions->addWidget(deleteButton);
    m_actions->adjustSize();
    m_actions->hide();
    connect(pinButton, &QToolButton::clicked, this, [this, pin] { pin(m_hovered); });
    connect(deleteButton, &QToolButton::clicked, this, [this, remove] {
        const QModelIndex target = m_hovered;
        showActionsFor({});
        remove(target);
    });
    connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        if (m_dropPosition) {
            updateDropPreview(*m_dropPosition);
        } else {
            showActionsFor({});
        }
    });

    auto *shortcut = new QShortcut(QKeySequence(Qt::Key_Delete), this,
                                   [this, remove] { remove(singleSelectedIndex()); });
    shortcut->setContext(Qt::WidgetShortcut);
    shortcut->setAutoRepeat(false);
    auto *pinShortcut = new QShortcut(QKeySequence(Qt::Key_P), this,
                                      [this, pin] { pin(singleSelectedIndex()); });
    pinShortcut->setContext(Qt::WidgetShortcut);
    pinShortcut->setAutoRepeat(false);
}

QList<QPersistentModelIndex> HistoryList::draggedEntries() const
{
    return m_draggedEntries;
}

bool HistoryList::viewportEvent(QEvent *event)
{
    const auto type = event->type();
    if (type == QEvent::Resize) {
        const bool handled = QListView::viewportEvent(event);
        showActionsFor(m_hovered);
        return handled;
    }
    if (type == QEvent::Leave && !viewport()->rect().contains(viewport()->mapFromGlobal(QCursor::pos()))) {
        resetHover();
    } else if (type == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (gripAt(help->pos())) {
            QToolTip::showText(help->globalPos(), m_grip->toolTip(), viewport(), m_grip->geometry());
            return true;
        }
    } else if (type == QEvent::UngrabMouse || type == QEvent::Hide) {
        m_previewClick.reset();
        endGripPress();
        if (state() == DragSelectingState) {
            const QPoint outside(-1, -1);
            QMouseEvent release(QEvent::MouseButtonRelease, outside, viewport()->mapToGlobal(outside),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            mouseReleaseEvent(&release);
        }
    } else if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonRelease
               || type == QEvent::MouseButtonDblClick || type == QEvent::MouseMove) {
        auto *mouse = static_cast<QMouseEvent *>(event);
        if ((mouse->button() == Qt::LeftButton || mouse->buttons().testFlag(Qt::LeftButton))
            && mouse->modifiers().testFlag(Qt::AltModifier)) {
            // Alt 复用 Qt 的 Ctrl 多选。双击中的第二次按下也需要切换选中状态。
            const auto translatedType = type == QEvent::MouseButtonDblClick ? QEvent::MouseButtonPress : type;
            const auto modifiers = (mouse->modifiers() & ~Qt::AltModifier) | Qt::ControlModifier;
            QMouseEvent translated(translatedType, mouse->position(), mouse->scenePosition(),
                                   mouse->globalPosition(), mouse->button(), mouse->buttons(), modifiers,
                                   mouse->source(), mouse->pointingDevice());
            translated.setTimestamp(mouse->timestamp());
            const bool handled = QListView::viewportEvent(&translated);
            event->setAccepted(translated.isAccepted());
            return handled;
        }
    }
    return QListView::viewportEvent(event);
}

void HistoryList::contextMenuEvent(QContextMenuEvent *event)
{
    const bool keyboard = event->reason() == QContextMenuEvent::Keyboard;
    const QPersistentModelIndex entry = keyboard ? currentIndex() : indexAt(event->pos());
    if (!entry.isValid() || isRowHidden(entry.row())) {
        QListView::contextMenuEvent(event);
        return;
    }

    const auto position = keyboard ? viewport()->mapToGlobal(visualRect(entry).center()) : event->globalPos();
    const QPointer<HistoryList> alive(this);
    QMenu menu;
    menu.setObjectName(QStringLiteral("historyEntryMenu"));
    menu.setPalette(palette());
    menu.setFont(font());
    const auto *rename = menu.addAction(HistoryPanel::tr("重命名"));
    event->accept();
    if (menu.exec(position) == rename && alive && entry.isValid() && !isRowHidden(entry.row())) {
        setFocus(Qt::OtherFocusReason);
        setCurrentIndex(entry);
        editName(entry);
    }
}

void HistoryList::resetHover()
{
    showActionsFor({});
}

bool HistoryList::gripAt(const QPoint &position) const
{
    return m_hovered.isValid() && m_grip->isVisible() && m_grip->geometry().contains(position);
}

void HistoryList::updateGripCursor(const QPoint &position)
{
    if (m_gripPressed || gripAt(position)) {
        viewport()->setCursor(m_gripPressed ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else if (viewport()->testAttribute(Qt::WA_SetCursor)) {
        viewport()->unsetCursor();
    }
}

void HistoryList::endGripPress()
{
    m_pressed = QPersistentModelIndex();
    m_gripPressed = false;
    updateGripCursor(viewport()->mapFromGlobal(QCursor::pos()));
}

QPixmap HistoryList::rowDragPixmap(const QModelIndex &index, const QSize &size) const
{
    const qreal scale = viewport()->devicePixelRatioF();
    QPixmap pixmap((QSizeF(size) * scale).toSize());
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRect row(QPoint(), size);
    painter.setPen(palette().link().color());
    painter.setBrush(palette().button());
    painter.drawPath(UiSurface::outline(QRectF(row).adjusted(0.5, 0.5, -0.5, -0.5), 6));

    const QRect grip(rowInset, row.center().y() - actionSide / 2, actionSide, actionSide);
    toolIcon(ToolGlyph::Grip, palette().text().color()).paint(&painter, grip);
    const QRect thumbnail = thumbnailRect(row);
    index.data(Qt::DecorationRole).value<QIcon>().paint(&painter, thumbnail);
    const int labelLeft = thumbnail.right() + 1 + contentGap;
    const QRect area(labelLeft, 0, qMax(0, row.width() - labelLeft - rowInset), row.height());
    const bool batch = m_draggedEntries.size() > 1;
    const auto category = batch ? QString() : index.data(CaptureHistory::GroupLabelRole).toString();
    const auto labels = labelRects(area, category, font());
    paintGroupTag(painter, labels.group, category, font(), palette(), QPalette::Active);

    QFont labelFont = font();
    if (batch) {
        labelFont.setWeight(QFont::DemiBold);
    }
    const auto name = batch ? HistoryPanel::tr("%1 张截图").arg(m_draggedEntries.size()) : index.data().toString();
    painter.setFont(labelFont);
    painter.setPen(palette().text().color());
    painter.drawText(labels.name, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                     painter.fontMetrics().elidedText(name, Qt::ElideRight, labels.name.width()));
    return pixmap;
}

void HistoryList::startEntryDrag()
{
    const QRect row = boundedRow(visualRect(m_pressed));
    if (row.isEmpty()) {
        endGripPress();
        return;
    }

    m_dragged = m_pressed;
    m_pressed = QPersistentModelIndex();
    auto *selection = selectionModel();
    if (selection->isSelected(m_dragged)) {
        auto entries = selection->selectedRows();
        std::sort(entries.begin(), entries.end(), [](const QModelIndex &left, const QModelIndex &right) {
            return left.row() < right.row();
        });
        for (const auto &entry : entries) {
            m_draggedEntries.append(QPersistentModelIndex(entry));
        }
    } else {
        m_draggedEntries.append(m_dragged);
    }

    auto *drag = new QDrag(this);
    auto *payload = new QMimeData;
    payload->setData(historyEntryMimeType, QByteArray::number(m_draggedEntries.size()));
    if (const auto *history = qobject_cast<const CaptureHistory *>(model())) {
        QList<QUrl> files;
        files.reserve(m_draggedEntries.size());
        for (const auto &entry : m_draggedEntries) {
            const QFileInfo file = history->file(entry);
            if (file.isFile()) {
                files.append(QUrl::fromLocalFile(file.absoluteFilePath()));
            }
        }
        if (!files.isEmpty()) {
            payload->setUrls(files);
        }
    }
    drag->setMimeData(payload);
    drag->setPixmap(rowDragPixmap(m_dragged, row.size()));
    drag->setHotSpot(m_dragOrigin - row.topLeft());
    resetHover();
    m_hoverAnimation->stop();
    positionActions(0);
    viewport()->update();

    const QPointer<HistoryList> alive(this);
    // 外部文件管理器只能复制 PNG。应用内排序和分组仍使用自己的拖放数据。
    drag->exec(Qt::CopyAction);
    if (alive) {
        m_draggedEntries.clear();
        m_dragged = QPersistentModelIndex();
        endGripPress();
        updateAutomaticScroll({}, false);
        clearDropPreview();
    }
}

bool HistoryList::acceptsEntryDrag(const QDropEvent &event) const
{
    return m_draggedEntries.size() == 1 && m_dragged.isValid()
        && event.source() == this && event.mimeData()->hasFormat(historyEntryMimeType);
}

QModelIndex HistoryList::shownIndexFrom(int row, int direction) const
{
    const int count = model()->rowCount(rootIndex());
    while (row >= 0 && row < count && isRowHidden(row)) {
        row += direction;
    }
    return model()->index(row, modelColumn(), rootIndex());
}

QModelIndex HistoryList::insertionBefore(const QPoint &position) const
{
    const QPoint cursor(viewport()->width() / 2, position.y());
    const QModelIndex row = indexAt(cursor);
    if (row.isValid()) {
        return cursor.y() < visualRect(row).center().y() ? row : shownIndexFrom(row.row() + 1, 1);
    }

    for (int gap = 1; gap <= 2 * spacing() + 1; ++gap) {
        const auto next = indexAt(cursor + QPoint(0, gap));
        if (next.isValid()) {
            return next;
        }
    }
    return {};
}

void HistoryList::updateDropPreview(const QPoint &position)
{
    if (!m_dragged.isValid()) {
        clearDropPreview();
        return;
    }

    m_dropPosition = position;
    m_dropBefore = insertionBefore(position);
    const int from = m_dragged.row();
    const int to = m_dropBefore.isValid() ? m_dropBefore.row() : model()->rowCount(rootIndex());
    const int step = visualRect(m_dragged).height() + 2 * spacing();
    if (from < to) {
        m_dropPreview->slideTo({from + 1, to, -step});
    } else {
        m_dropPreview->slideTo({to, from, step});
    }
    viewport()->update();
}

void HistoryList::clearDropPreview()
{
    m_dropPosition.reset();
    m_dropBefore = QPersistentModelIndex();
    m_dropPreview->reset();
}

void HistoryList::dragEnterEvent(QDragEnterEvent *event)
{
    if (!acceptsEntryDrag(*event)) {
        event->ignore();
        return;
    }
    updateDropPreview(event->position().toPoint());
    event->acceptProposedAction();
}

void HistoryList::dragMoveEvent(QDragMoveEvent *event)
{
    if (!acceptsEntryDrag(*event)) {
        event->ignore();
        return;
    }
    const auto point = event->position().toPoint();
    updateAutomaticScroll(point, true);
    updateDropPreview(point);
    event->acceptProposedAction();
}

void HistoryList::dragLeaveEvent(QDragLeaveEvent *event)
{
    updateAutomaticScroll({}, false);
    m_dropPosition.reset();
    m_dropBefore = QPersistentModelIndex();
    m_dropPreview->slideTo({});
    viewport()->update();
    event->accept();
}

void HistoryList::dropEvent(QDropEvent *event)
{
    updateAutomaticScroll({}, false);
    clearDropPreview();
    if (!acceptsEntryDrag(*event)) {
        event->ignore();
        return;
    }
    const QModelIndex before = insertionBefore(event->position().toPoint());
    reorder(before);
    event->acceptProposedAction();
}

void HistoryList::paintEvent(QPaintEvent *event)
{
    if (m_draggedEntries.size() == 1 && m_dragged.isValid() && !visualRect(m_dragged).isEmpty()) {
        paintDraggedRows(event);
    } else {
        QListView::paintEvent(event);
    }
}

void HistoryList::paintDraggedRows(QPaintEvent *event)
{
    const QRect source = boundedRow(visualRect(m_dragged));
    const int step = source.height() + 2 * spacing();
    if (step <= 0) {
        QListView::paintEvent(event);
        return;
    }

    QPainter painter(viewport());
    painter.fillRect(event->rect(), palette().base());
    if (m_dropPosition) {
        int top;
        if (m_dropBefore.isValid()) {
            top = visualRect(m_dropBefore).top();
        } else {
            const auto last = shownIndexFrom(model()->rowCount(rootIndex()) - 1, -1);
            top = visualRect(last).top() + step;
        }
        if (!m_dropBefore.isValid() || m_dropBefore.row() > m_dragged.row()) {
            top -= step;
        }

        QColor tint = palette().link().color();
        tint.setAlpha(32);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(palette().link().color(), 1, Qt::DashLine));
        painter.setBrush(tint);
        auto ghost = QRectF(source).translated(0, top - source.top()).adjusted(3, 3, -3, -3);
        painter.drawPath(UiSurface::outline(ghost, 6));
        painter.restore();
    }

    QStyleOptionViewItem item;
    initViewItemOption(&item);
    item.widget = this;
    const QRect area = event->rect().adjusted(0, -step, 0, step);
    // 等高的可见行按拖起行对齐，额外绘制边缘一行供移动进出视口。
    const int remainder = ((area.top() - source.top()) % step + step) % step;
    for (int y = area.top() - remainder; y <= area.bottom(); y += step) {
        const QModelIndex row = indexAt(QPoint(source.center().x(), y + source.height() / 2));
        if (!row.isValid() || row == m_dragged) {
            continue;
        }
        item.rect = boundedRow(visualRect(row)).translated(0, m_dropPreview->offset(row.row()));
        if (!item.rect.intersects(event->rect())) {
            continue;
        }
        item.state.setFlag(QStyle::State_Selected, selectionModel()->isSelected(row));
        item.state.setFlag(QStyle::State_HasFocus, currentIndex() == row && hasFocus());
        itemDelegateForIndex(row)->paint(&painter, item, row);
    }
}

void HistoryList::mousePressEvent(QMouseEvent *event)
{
    const auto position = event->position().toPoint();
    if (event->button() == Qt::LeftButton) {
        m_dragOrigin = position;
        m_previewClick.reset();
        m_claimedRelease = gripAt(position);
        if (m_claimedRelease) {
            m_gripPressed = true;
            m_pressed = m_hovered;
            updateGripCursor(position);
            event->accept();
            return;
        }
        if (event->modifiers() == Qt::NoModifier) {
            m_previewClick.emplace(indexAt(position));
        }
    }
    QListView::mousePressEvent(event);
}

void HistoryList::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const auto position = event->position().toPoint();
        if (gripAt(position)) {
            mousePressEvent(event);
            return;
        }
        const auto entry = indexAt(position);
        if (event->modifiers() == Qt::NoModifier && entry.isValid()
            && nameRect(entry, boundedRow(visualRect(entry))).contains(position)) {
            m_previewClick.reset();
            setCurrentIndex(entry);
            editName(entry);
            event->accept();
            return;
        }
    }
    QListView::mouseDoubleClickEvent(event);
}

void HistoryList::mouseMoveEvent(QMouseEvent *event)
{
    const auto position = event->position().toPoint();
    const bool dragging = event->buttons().testFlag(Qt::LeftButton);
    if (m_previewClick
        && (!dragging || (position - m_dragOrigin).manhattanLength() >= QApplication::startDragDistance()
            || indexAt(position) != *m_previewClick)) {
        m_previewClick.reset();
    }
    if (m_gripPressed) {
        event->accept();
        if (!dragging) {
            endGripPress();
        } else if (m_pressed.isValid() && (position - m_dragOrigin).manhattanLength() >= QApplication::startDragDistance()) {
            startEntryDrag();
        }
        return;
    }

    updateAutomaticScroll(position, dragging);
    QListView::mouseMoveEvent(event);
    showActionsFor(dragging ? QModelIndex{} : indexAt(position));
    updateGripCursor(position);
}

void HistoryList::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_claimedRelease && event->button() == Qt::LeftButton) {
        // Qt 的拖放循环可能在返回后补发松开事件，仍归本次手柄操作所有。
        m_claimedRelease = false;
        endGripPress();
        event->accept();
        return;
    }

    std::optional<QPersistentModelIndex> clicked;
    if (event->button() == Qt::LeftButton) {
        const auto position = event->position().toPoint();
        if (m_previewClick && event->modifiers() == Qt::NoModifier && viewport()->rect().contains(position)
            && *m_previewClick == indexAt(position)
            && (position - m_dragOrigin).manhattanLength() < QApplication::startDragDistance()) {
            clicked = m_previewClick;
        }
        m_previewClick.reset();
    }
    QListView::mouseReleaseEvent(event);
    updateAutomaticScroll({}, false);
    if (clicked) {
        if (!clicked->isValid()) {
            selectionModel()->clear();
            resetHover();
        }
        emit previewRequested(*clicked);
    }
}

void HistoryList::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_F2 && event->modifiers() == Qt::NoModifier && currentIndex().isValid()) {
        editName(currentIndex());
        event->accept();
        return;
    }
    QListView::keyPressEvent(event);
}

void HistoryList::updateAutomaticScroll(const QPoint &position, bool dragging)
{
    const int margin = autoScrollMargin();
    const bool atScrollEdge = dragging && hasAutoScroll()
        && (position.y() < margin || position.y() >= viewport()->height() - margin);
    if (atScrollEdge && !m_atScrollEdge) {
        // 提前启动 Qt 的滚动，避免当前行跳动后停在边缘的鼠标无法继续触发滚动。
        startAutoScroll();
    } else if (!atScrollEdge && m_atScrollEdge) {
        stopAutoScroll();
    }
    m_atScrollEdge = atScrollEdge;
}

QModelIndex HistoryList::singleSelectedIndex() const
{
    const auto selected = selectionModel()->selectedRows();
    return selected.size() == 1 ? selected.first() : QModelIndex{};
}

QToolButton *HistoryList::makeAction(QWidget *parent, ToolGlyph glyph, const QString &name, const QString &label)
{
    auto *button = new UiSurface::HistoryAction(parent, glyph == ToolGlyph::Remove);
    button->setObjectName(name);
    setThemedToolIcon(*button, glyph);
    button->setAccessibleName(label);
    button->setToolTip(label);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setFixedSize(actionSide, actionSide);
    return button;
}

QRect HistoryList::boundedRow(const QRect &rect) const
{
    return rect.intersected(QRect(0, rect.y(), viewport()->width(), rect.height()));
}

QRect HistoryList::thumbnailRect(const QRect &row) const
{
    const auto size = iconSize();
    return QRect(QPoint(row.left() + rowInset + actionSide + contentGap, row.center().y() - size.height() / 2), size);
}

QRect HistoryList::labelRect(const QModelIndex &index, const QRect &row) const
{
    const int left = thumbnailRect(row).right() + 1 + contentGap;
    int right = row.right() + 1 - rowInset;
    if (index == m_actionsRow && m_actions->isVisible()) {
        right = qMin(right, m_actions->x() - contentGap);
    }
    return QRect(left, row.top(), qMax(0, right - left), row.height());
}

QRect HistoryList::nameRect(const QModelIndex &index, const QRect &row) const
{
    return labelRects(labelRect(index, row), index.data(CaptureHistory::GroupLabelRole).toString(), font()).name;
}

void HistoryList::editName(const QModelIndex &index)
{
    resetHover();
    m_hoverAnimation->stop();
    positionActions(0);
    edit(index);
}

void HistoryList::positionActions(qreal fraction)
{
    const QPoint center = m_hoverRect.center();
    const int distance = qRound((1 - fraction) * actionSlide);
    m_grip->move(m_hoverRect.left() + rowInset - distance, center.y() - m_grip->height() / 2);
    m_actions->move(m_hoverRect.right() + 1 - rowInset - m_actions->width() + distance,
                    center.y() - m_actions->height() / 2);
    for (auto *side : {m_actions, static_cast<QWidget *>(m_grip)}) {
        static_cast<QGraphicsOpacityEffect *>(side->graphicsEffect())->setOpacity(fraction);
        side->setVisible(fraction > 0);
        side->raise();
    }
    updateGripCursor(viewport()->mapFromGlobal(QCursor::pos()));
    viewport()->update(m_hoverRect);
}

void HistoryList::showActionsFor(const QModelIndex &index)
{
    const QRect row = boundedRow(visualRect(index));
    const bool visible = state() != EditingState && index.isValid() && row.intersects(viewport()->rect());
    const bool same = index == m_hovered;
    if ((visible && same && m_hoverRect == row)
        || (!visible && !m_hovered.isValid() && m_hoverAnimation->endValue().toReal() == 0)) {
        return;
    }

    const QRect previousRow = m_hoverRect;
    const qreal fraction = m_hoverAnimation->currentValue().toReal();
    m_labelAnimation->stop();
    m_hovered = visible ? QPersistentModelIndex(index) : QPersistentModelIndex();
    if (visible) {
        m_actionsRow = index;
        m_hoverRect = row;
    }
    if (visible && same) {
        positionActions(fraction);
        if (m_hoverAnimation->state() != QAbstractAnimation::Running) {
            startLabelScroll();
        }
    } else {
        m_hoverAnimation->stop();
        m_hoverAnimation->setDuration(UiMotion::duration(UiMotion::revealDuration));
        m_hoverAnimation->setStartValue(visible ? 0.0 : fraction);
        m_hoverAnimation->setEndValue(visible ? 1.0 : 0.0);
        m_hoverAnimation->start();
    }
    viewport()->update(previousRow);
    viewport()->update(m_hoverRect);
}

void HistoryList::startLabelScroll()
{
    if (!m_hovered.isValid() || UiMotion::duration(UiMotion::revealDuration) == 0) {
        return;
    }

    const auto labelArea = nameRect(m_hovered, m_hoverRect);
    const int overflow = fontMetrics().horizontalAdvance(m_hovered.data(Qt::DisplayRole).toString()) - labelArea.width();
    if (labelArea.width() <= 0 || overflow <= 0) {
        return;
    }

    const int pause = 2 * UiMotion::transitionDuration;
    const int travel = qMax(pause, 22 * overflow);
    const int total = 2 * (pause + travel);
    m_labelAnimation->setDuration(total);
    m_labelAnimation->setKeyValues({
        {0.0, 0.0},
        {qreal(pause) / total, 0.0},
        {0.5, qreal(overflow)},
        {qreal(2 * pause + travel) / total, qreal(overflow)},
        {1.0, 0.0}
    });
    m_labelAnimation->start();
    viewport()->update(labelArea);
}
