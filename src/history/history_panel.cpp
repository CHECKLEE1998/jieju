#include "history_panel.h"
#include "capture_history.h"
#include "ui/tool_icons.h"

#include <QCursor>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QListView>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace {
constexpr auto historyScrollStyle = R"(
    QScrollBar:vertical { background: transparent; border: none; width: 11px; margin: 4px 0; }
    QScrollBar::handle:vertical { background: palette(mid); border-radius: 4px;
        min-height: 26px; margin: 0 1px; }
    QScrollBar::handle:vertical:hover { background: palette(link); }
    QScrollBar::handle:vertical:pressed { background: palette(link); }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
        height: 0; background: transparent; border: none; }
    QScrollBar::up-arrow:vertical, QScrollBar::down-arrow:vertical { width: 0; height: 0; }
    QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
)";

class HistoryList final : public QListView
{
public:
    HistoryList(QWidget *parent, const std::function<void(const QModelIndex &)> &remove,
                const std::function<void(const QModelIndex &)> &pin)
        : QListView(parent), m_actions(new QWidget(viewport()))
    {
        setObjectName(QStringLiteral("historyList"));
        setAccessibleName(HistoryPanel::tr("截图历史"));
        setAccessibleDescription(HistoryPanel::tr("按住 Alt 点击切换选中状态，拖动可以框选。单选时按 P 贴图，按 Delete 删除。"));
        setIconSize(QSize(48, 36));
        setUniformItemSizes(true);
        setMouseTracking(true);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        verticalScrollBar()->setStyleSheet(QString::fromUtf8(historyScrollStyle));
        setSelectionMode(QAbstractItemView::ExtendedSelection);
        setSelectionRectVisible(true);

        auto *actions = new QHBoxLayout(m_actions);
        actions->setContentsMargins(0, 0, 0, 0);
        actions->setSpacing(2);
        auto *pinButton = makeAction(ToolGlyph::Pin, QStringLiteral("pinHistoryEntry"), HistoryPanel::tr("贴到桌面"));
        auto *deleteButton = makeAction(ToolGlyph::Remove, QStringLiteral("deleteHistoryEntry"), HistoryPanel::tr("删除截图"));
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
        connect(verticalScrollBar(), &QScrollBar::valueChanged, this, [this] { showActionsFor({}); });

        auto *shortcut = new QShortcut(QKeySequence(Qt::Key_Delete), this,
                                       [this, remove] { remove(singleSelectedIndex()); });
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        shortcut->setAutoRepeat(false);
        auto *pinShortcut = new QShortcut(QKeySequence(Qt::Key_P), this,
                                          [this, pin] { pin(singleSelectedIndex()); });
        pinShortcut->setContext(Qt::WidgetWithChildrenShortcut);
        pinShortcut->setAutoRepeat(false);
    }

    bool viewportEvent(QEvent *event) override
    {
        const auto type = event->type();
        if (type == QEvent::Leave && !viewport()->rect().contains(viewport()->mapFromGlobal(QCursor::pos()))) {
            showActionsFor({});
        } else if (type == QEvent::Resize) {
            showActionsFor(m_hovered);
        } else if ((type == QEvent::UngrabMouse || type == QEvent::Hide) && state() == DragSelectingState) {
            const QPoint outside(-1, -1);
            QMouseEvent release(QEvent::MouseButtonRelease, outside, viewport()->mapToGlobal(outside),
                                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            mouseReleaseEvent(&release);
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

    void resetHover()
    {
        showActionsFor({});
    }

protected:
    void mouseMoveEvent(QMouseEvent *event) override
    {
        const auto position = event->position().toPoint();
        const bool dragging = event->buttons().testFlag(Qt::LeftButton);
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
        QListView::mouseMoveEvent(event);
        showActionsFor(dragging ? QModelIndex{} : indexAt(position));
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        QListView::mouseReleaseEvent(event);
        stopAutoScroll();
        m_atScrollEdge = false;
    }

private:
    QModelIndex singleSelectedIndex() const
    {
        const auto selected = selectionModel()->selectedRows();
        return selected.size() == 1 ? selected.first() : QModelIndex{};
    }

    QToolButton *makeAction(ToolGlyph glyph, const QString &name, const QString &label)
    {
        auto *button = new QToolButton(m_actions);
        button->setObjectName(name);
        button->setProperty("historyAction", true);
        setThemedToolIcon(*button, glyph, 17);
        button->setAccessibleName(label);
        button->setToolTip(label);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setFixedSize(29, 29);
        return button;
    }

    void showActionsFor(const QModelIndex &index)
    {
        m_hovered = index;
        if (!index.isValid()) {
            m_actions->hide();
            return;
        }
        const QRect row = visualRect(index);
        if (row.isEmpty()) {
            m_actions->hide();
            return;
        }
        m_actions->move(row.right() - m_actions->width() - 3, row.center().y() - m_actions->height() / 2);
        m_actions->show();
        m_actions->raise();
    }

    QWidget *m_actions;
    QPersistentModelIndex m_hovered;
    bool m_atScrollEdge = false;
};
}

HistoryPanel::HistoryPanel(CaptureHistory &history, QWidget *parent)
    : QFrame(parent), m_history(history),
      m_view(new HistoryList(this, [this](const QModelIndex &index) { removeEntry(index); },
                             [this](const QModelIndex &index) { pinEntry(index); })),
      m_clear(new QPushButton(tr("清空"), this)),
      m_selectionHint(new QLabel(tr("按住 Alt 点击，或拖动框选多张。"), this)),
      m_entries(new QStackedLayout)
{
    setObjectName(QStringLiteral("historyPanel"));
    setMinimumWidth(290);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 10);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    auto *headings = new QVBoxLayout;
    headings->setContentsMargins(4, 0, 0, 0);
    headings->setSpacing(1);
    auto *title = new QLabel(tr("截图历史"), this);
    title->setObjectName(QStringLiteral("historyTitle"));
    title->setMinimumHeight(26);
    headings->addWidget(title);
    m_selectionHint->setObjectName(QStringLiteral("historySelectionHint"));
    m_selectionHint->setWordWrap(true);
    headings->addWidget(m_selectionHint);
    header->addLayout(headings, 1);
    m_clear->setObjectName(QStringLiteral("clearHistory"));
    m_clear->setCursor(Qt::PointingHandCursor);
    header->addWidget(m_clear, 0, Qt::AlignTop);
    layout->addLayout(header);

    m_view->setModel(&m_history);
    m_entries->addWidget(m_view);
    auto *empty = new QLabel(tr("暂无截图记录"), this);
    empty->setObjectName(QStringLiteral("historyEmpty"));
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    m_entries->addWidget(empty);
    layout->addLayout(m_entries, 1);

    connect(m_clear, &QPushButton::clicked, this, &HistoryPanel::clearHistory);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged,
            this, &HistoryPanel::refreshSelection);
    connect(&m_history, &QAbstractItemModel::rowsInserted, this, &HistoryPanel::refreshEmptyState);
    connect(&m_history, &QAbstractItemModel::rowsRemoved, this, &HistoryPanel::refreshEmptyState);
    refreshEmptyState();
}

QListView *HistoryPanel::view() const
{
    return m_view;
}

QModelIndexList HistoryPanel::selectedEntries() const
{
    auto entries = m_view->selectionModel()->selectedRows();
    std::sort(entries.begin(), entries.end(), [](const QModelIndex &left, const QModelIndex &right) {
        return left.row() < right.row();
    });
    return entries;
}

void HistoryPanel::refreshEmptyState()
{
    const bool hasEntries = m_history.rowCount() > 0;
    m_entries->setCurrentIndex(hasEntries ? 0 : 1);
    m_clear->setVisible(hasEntries);
    m_selectionHint->setVisible(m_history.rowCount() >= 2);
    static_cast<HistoryList *>(m_view)->resetHover();
    emit stitchAvailabilityChanged(m_view->selectionModel()->selectedRows().size() >= 2);
}

void HistoryPanel::refreshSelection()
{
    const auto entries = selectedEntries();
    emit stitchAvailabilityChanged(entries.size() >= 2);
    const auto current = m_view->currentIndex();
    const auto preview = entries.contains(current) ? current : entries.value(0);
    emit currentEntryChanged(preview);
}

void HistoryPanel::removeEntry(const QModelIndex &index)
{
    if (!index.isValid()) {
        return;
    }

    const int row = index.row();
    const auto selected = selectedEntries();
    const bool replaceSelection = selected.size() == 1 && selected.first() == index;
    bool removed;
    {
        const QSignalBlocker block(m_view->selectionModel());
        removed = m_history.removeRow(row);
        if (removed && replaceSelection) {
            m_view->setCurrentIndex(m_history.index(qMin(row, m_history.rowCount() - 1), 0));
        }
    }
    if (!removed) {
        emit actionFailed(tr("无法删除这张截图。"));
    } else {
        refreshSelection();
    }
}

void HistoryPanel::clearHistory()
{
    const int count = m_history.rowCount();
    if (count == 0) {
        return;
    }

    QMessageBox dialog(QMessageBox::Warning, tr("清空截图历史"),
                       tr("删除历史中的 %1 张截图？此操作无法撤销。").arg(count),
                       QMessageBox::NoButton, this);
    auto *clear = new QPushButton(tr("清空"));
    clear->setObjectName(QStringLiteral("confirmClearHistory"));
    dialog.addButton(clear, QMessageBox::DestructiveRole);
    auto *cancel = dialog.addButton(tr("取消"), QMessageBox::RejectRole);
    dialog.setDefaultButton(cancel);
    dialog.exec();
    if (dialog.clickedButton() != clear) {
        return;
    }

    {
        const QSignalBlocker block(m_view->selectionModel());
        m_history.removeRows(0, m_history.rowCount());
        m_view->setCurrentIndex(m_history.index(0, 0));
    }
    refreshSelection();
    if (m_history.rowCount() > 0) {
        emit actionFailed(tr("有 %1 张截图未能删除。").arg(m_history.rowCount()));
    }
}

void HistoryPanel::pinEntry(const QModelIndex &index)
{
    if (!index.isValid()) {
        return;
    }
    const QImage image = m_history.image(index);
    if (image.isNull()) {
        emit actionFailed(tr("无法打开这张截图。"));
        return;
    }
    emit pinRequested(image);
}
