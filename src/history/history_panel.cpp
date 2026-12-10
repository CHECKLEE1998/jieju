#include "history_panel.h"
#include "ui/rounded_surface.h"
#include "history_group_tabs.h"
#include "history_group_name.h"
#include "history_list.h"
#include "capture_history.h"
#include "ui/motion.h"
#include "ui/tool_icons.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QEnterEvent>
#include <QFocusEvent>
#include <QHideEvent>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPersistentModelIndex>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QScreen>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace {
void setupHistoryIcon(QPushButton &button, ToolGlyph glyph, const QString &name)
{
    button.setProperty("historyHeaderAction", true);
    button.setFixedSize(34, 34);
    button.setAccessibleName(name);
    button.setCursor(Qt::PointingHandCursor);
    setThemedToolIcon(button, glyph);
}

class HistoryHelpButton final : public QPushButton
{
public:
    explicit HistoryHelpButton(QWidget *parent)
        : QPushButton(parent), m_popup(new QFrame(this, Qt::ToolTip | Qt::FramelessWindowHint
                                                       | Qt::WindowTransparentForInput))
    {
        setObjectName(QStringLiteral("historyHelp"));
        setupHistoryIcon(*this, ToolGlyph::Help, HistoryPanel::tr("截图历史操作说明"));
        setFocusPolicy(Qt::TabFocus);
        m_hoverDelay.setSingleShot(true);
        m_hoverDelay.setTimerType(Qt::PreciseTimer);
        m_hoverDelay.setInterval(1000);
        connect(&m_hoverDelay, &QTimer::timeout, this, [this] {
            if (isVisible()) {
                showHelp();
            }
        });

        m_popup->setObjectName(QStringLiteral("historyHelpPopup"));
        m_popup->setAttribute(Qt::WA_TranslucentBackground);
        m_popup->setAttribute(Qt::WA_ShowWithoutActivating);
        auto *popupLayout = new QVBoxLayout(m_popup);
        popupLayout->setContentsMargins(0, 0, 0, 0);
        auto *surface = new QFrame(m_popup);
        surface->setObjectName(QStringLiteral("historyHelpBubble"));
        auto *layout = new QVBoxLayout(surface);
        layout->setContentsMargins(14, 12, 14, 12);
        layout->setSpacing(7);
        auto *heading = new QLabel(HistoryPanel::tr("截图历史操作"), surface);
        heading->setObjectName(QStringLiteral("historyHelpTitle"));
        layout->addWidget(heading);
        const QString selection = HistoryPanel::tr("按住 Alt 点击，或拖动框选多张。");
        const QString names = HistoryPanel::tr("双击截图名称、右键选择「重命名」，或按 F2 改名。");
        const QString entries = HistoryPanel::tr("拖动左侧手柄可以排序。拖到分组标签可移动截图，拖到桌面或文件夹可保存 PNG 副本。");
        const QString groups = HistoryPanel::tr("拖动分组标签可以排序，双击名称可重命名，点击标签右侧的叉可删除分组。");
        for (const auto &text : {selection, names, entries, groups}) {
            auto *label = new QLabel(text, surface);
            label->setObjectName(QStringLiteral("historyHelpText"));
            label->setTextFormat(Qt::PlainText);
            label->setWordWrap(true);
            layout->addWidget(label);
        }
        setAccessibleDescription(QStringList{selection, names, entries, groups}.join(u'\n'));
        popupLayout->addWidget(surface);
    }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QPushButton::enterEvent(event);
        if (!m_popup->isVisible()) {
            m_hoverDelay.start();
        }
    }

    void leaveEvent(QEvent *event) override
    {
        QPushButton::leaveEvent(event);
        m_hoverDelay.stop();
        m_popup->hide();
    }

    void focusInEvent(QFocusEvent *event) override
    {
        QPushButton::focusInEvent(event);
        if (event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason) {
            m_hoverDelay.stop();
            showHelp();
        }
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        QPushButton::focusOutEvent(event);
        m_popup->hide();
    }

    void hideEvent(QHideEvent *event) override
    {
        m_hoverDelay.stop();
        m_popup->hide();
        QPushButton::hideEvent(event);
    }

private:
    void showHelp()
    {
        if (!screen()) {
            return;
        }
        constexpr int gap = 6;
        const QRect area = screen()->availableGeometry();
        m_popup->setFixedWidth(qMax(1, qMin(340, area.width() - 2 * gap)));
        m_popup->adjustSize();
        const QPoint below = mapToGlobal(QPoint(0, height() + gap));
        const int maxX = qMax(area.left(), area.right() - m_popup->width() + 1);
        const int maxY = qMax(area.top(), area.bottom() - m_popup->height() + 1);
        const int above = mapToGlobal(QPoint(0, -m_popup->height() - gap)).y();
        const int preferred = below.y() > maxY && above >= area.top() ? above : below.y();
        m_popup->move(qBound(area.left(), below.x(), maxX), qBound(area.top(), preferred, maxY));
        m_popup->show();
    }

    QFrame *m_popup;
    QTimer m_hoverDelay;
};

class HistoryCard final : public QFrame
{
public:
    HistoryCard(HistoryGroupTabs &tabs, QWidget *parent) : QFrame(parent), m_tabs(tabs)
    {
        connect(&m_tabs, &QTabBar::currentChanged, this, [this] { update(); });
        connect(&m_tabs, &HistoryGroupTabs::tabGeometryChanged, this, [this] { update(); });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const auto outline = UiSurface::outline(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 9);
        painter.fillPath(outline, palette().base());
        const QRect tab = m_tabs.pageConnectorRect();
        if (!tab.isEmpty()) {
            const int left = mapFromGlobal(m_tabs.mapToGlobal(tab.topLeft())).x();
            painter.setClipRegion(QRegion(rect()).subtracted(QRect(left + 1, 0, qMax(0, tab.width() - 4), 2)));
        }
        painter.setPen(palette().mid().color());
        painter.drawPath(outline);
    }

private:
    HistoryGroupTabs &m_tabs;
};

}

HistoryPanel::HistoryPanel(CaptureHistory &history, QWidget *parent)
    : QFrame(parent), m_history(history),
      m_view(new HistoryList(this, [this](const QModelIndex &index) { removeEntry(index); },
                             [this](const QModelIndex &index) { pinEntry(index); })),
      m_clear(new QPushButton(tr("清空"), this)),
      m_entries(new QStackedLayout),
      m_tabs(new HistoryGroupTabs(this))
{
    setObjectName(QStringLiteral("historyPanel"));
    setMinimumWidth(290);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 10);
    layout->setSpacing(8);

    auto *header = new QHBoxLayout;
    header->setContentsMargins(4, 0, 0, 0);
    header->setSpacing(4);
    auto *title = new QLabel(tr("截图历史"), this);
    title->setObjectName(QStringLiteral("historyTitle"));
    header->addWidget(title, 0, Qt::AlignVCenter);
    auto *help = new HistoryHelpButton(this);
    header->addWidget(help, 0, Qt::AlignVCenter);
    header->addStretch(1);
    m_clear->setObjectName(QStringLiteral("clearHistory"));
    m_clear->setCursor(Qt::PointingHandCursor);
    header->addWidget(m_clear);
    layout->addLayout(header);

    auto *groups = new QHBoxLayout;
    groups->setContentsMargins(8, 0, 6, 0);
    groups->setSpacing(4);
    m_tabs->setObjectName(QStringLiteral("historyGroups"));
    m_tabs->setAccessibleName(tr("截图分组"));
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setElideMode(Qt::ElideRight);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setAcceptDrops(true);
    auto *add = new QPushButton(this);
    add->setObjectName(QStringLiteral("addHistoryGroup"));
    setupHistoryIcon(*add, ToolGlyph::Add, tr("新建分组"));
    add->setToolTip(add->accessibleName());
    groups->addWidget(m_tabs, 1);
    groups->addWidget(add);

    auto *card = new HistoryCard(*m_tabs, this);
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(3, 3, 3, 3);
    cardLayout->setSpacing(0);
    m_view->setModel(&m_history);
    m_entries->addWidget(m_view);
    auto *empty = new QLabel(tr("暂无截图记录"), card);
    empty->setObjectName(QStringLiteral("historyEmpty"));
    empty->setAlignment(Qt::AlignCenter);
    empty->setWordWrap(true);
    m_entries->addWidget(empty);
    cardLayout->addLayout(m_entries, 1);

    auto *cards = new QVBoxLayout;
    cards->setSpacing(0);
    cards->addLayout(groups);
    cards->addWidget(card, 1);
    layout->addLayout(cards, 1);

    auto *historyList = static_cast<HistoryList *>(m_view);
    connect(historyList, &HistoryList::previewRequested, this, &HistoryPanel::previewRequested);
    connect(historyList, &HistoryList::entryRenameFailed, this, [this] {
        emit actionFailed(tr("无法保存截图名称。"));
    });
    m_tabs->setEntryDragSource(m_view);
    connect(m_tabs, &HistoryGroupTabs::groupMoved, this, &HistoryPanel::moveGroup);
    connect(m_tabs, &HistoryGroupTabs::groupRenameRequested, this, &HistoryPanel::renameGroup);
    connect(m_tabs, &HistoryGroupTabs::groupDeleteRequested, this, &HistoryPanel::removeGroup);
    connect(m_tabs, &HistoryGroupTabs::entryDropped, this, &HistoryPanel::placeDraggedEntries);
    historyList->reorder = [this, historyList](const QModelIndex &before) {
        const QModelIndex entry = historyList->draggedEntries().value(0);
        if (showingAll()) {
            if (entry.isValid() && !m_history.reorderEntry(entry, before)) {
                emit actionFailed(tr("无法调整这张截图的顺序。"));
            }
        } else {
            moveEntry(entry, activeGroup(), before);
        }
    };
    connect(add, &QPushButton::clicked, this, &HistoryPanel::addGroup);
    connect(m_tabs, &QTabBar::currentChanged, this, &HistoryPanel::changeFilter);
    connect(m_clear, &QPushButton::clicked, this, &HistoryPanel::clearHistory);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, &HistoryPanel::refreshSelection);
    connect(&m_history, &CaptureHistory::groupsChanged, this, &HistoryPanel::refreshGroups);
    connect(&m_history, &QAbstractItemModel::rowsInserted, this, &HistoryPanel::refreshEntries);
    connect(&m_history, &QAbstractItemModel::rowsRemoved, this, &HistoryPanel::refreshEntries);
    connect(&m_history, &CaptureHistory::entryPlacementChanged, this, &HistoryPanel::refreshEntries);
    refreshGroups();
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

QString HistoryPanel::activeGroup() const
{
    return m_tabs->tabData(m_tabs->currentIndex()).toString();
}

bool HistoryPanel::showingAll() const
{
    return m_tabs->currentIndex() == HistoryGroupTabs::allTab;
}

void HistoryPanel::refreshGroups(const QString &previousGroup, const QString &replacement)
{
    const int previousTab = m_tabs->currentIndex();
    const QString active = activeGroup();
    const QString wanted = active == previousGroup ? replacement : active;
    int current = previousTab == HistoryGroupTabs::ungroupedTab ? HistoryGroupTabs::ungroupedTab : HistoryGroupTabs::allTab;
    {
        const QSignalBlocker blocking(m_tabs);
        while (m_tabs->count() > 0) {
            m_tabs->removeTab(m_tabs->count() - 1);
        }
        const auto allLabel = CaptureHistory::allGroupsLabel();
        m_tabs->addTab(allLabel);
        m_tabs->addTab(CaptureHistory::defaultGroupLabel());
        m_tabs->setTabData(HistoryGroupTabs::ungroupedTab, QString());
        for (const auto &name : m_history.groups()) {
            const QString label = name == allLabel ? tr("%1（分组）").arg(name) : name;
            const int tab = m_tabs->addGroupTab(name, label);
            if (name == wanted) {
                current = tab;
            }
        }
        m_tabs->setCurrentIndex(current);
    }
    m_entries->parentWidget()->update();
    if (previousTab >= HistoryGroupTabs::firstGroupTab && current == HistoryGroupTabs::allTab) {
        changeFilter();
    } else {
        refreshEntries();
    }
}

void HistoryPanel::refreshEntries()
{
    if (m_deleting) {
        return;
    }

    m_visibleRows.clear();
    const bool all = showingAll();
    const QString group = activeGroup();
    for (int row = 0; row < m_history.rowCount(); ++row) {
        const bool show = all || m_history.group(m_history.index(row, 0)) == group;
        if (show) {
            m_visibleRows.append(row);
        }
        if (m_view->isRowHidden(row) == show) {
            m_view->setRowHidden(row, !show);
        }
    }

    auto *selection = m_view->selectionModel();
    bool changed = false;
    {
        const QSignalBlocker blocking(selection);
        for (const auto &entry : selection->selectedRows()) {
            if (m_view->isRowHidden(entry.row())) {
                selection->select(entry, QItemSelectionModel::Deselect);
                changed = true;
            }
        }
    }
    m_entries->setCurrentIndex(m_visibleRows.isEmpty() ? 1 : 0);
    m_clear->setVisible(!m_visibleRows.isEmpty());
    m_clear->setToolTip(all ? tr("清空全部截图") : tr("清空当前分组"));
    static_cast<HistoryList *>(m_view)->resetHover();
    if (changed) {
        refreshSelection();
    }
}

void HistoryPanel::changeFilter()
{
    auto *selection = m_view->selectionModel();
    {
        const QSignalBlocker blocking(selection);
        selection->clear();
    }
    refreshEntries();
    m_view->scrollToTop();
    UiMotion::reveal(*m_entries->currentWidget());
    refreshSelection();
    emit previewRequested({});
}

void HistoryPanel::addGroup()
{
    QDialog dialog(this);
    dialog.setObjectName(QStringLiteral("newHistoryGroupDialog"));
    dialog.setWindowTitle(tr("新建分组"));
    dialog.setMinimumWidth(330);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(10);
    auto *name = new QLineEdit(&dialog);
    name->setObjectName(QStringLiteral("newHistoryGroupName"));
    name->setMinimumHeight(40);
    name->setAccessibleName(tr("分组名称"));
    const auto lengthHint = tr("最多 %1 个字符").arg(HistoryGroupName::maximumLength);
    name->setPlaceholderText(lengthHint);
    name->setAccessibleDescription(lengthHint);
    name->setValidator(new HistoryGroupName::Validator(name));
    auto *label = new QLabel(tr("分组名称"), &dialog);
    label->setObjectName(QStringLiteral("newHistoryGroupLabel"));
    label->setBuddy(name);
    layout->addWidget(label);
    layout->addWidget(name);

    auto *error = new QLabel(&dialog);
    error->setObjectName(QStringLiteral("newHistoryGroupError"));
    error->setWordWrap(true);
    error->hide();
    layout->addWidget(error);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto *create = buttons->addButton(tr("创建"), QDialogButtonBox::AcceptRole);
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    create->setDefault(true);
    create->setEnabled(false);
    layout->addWidget(buttons);
    connect(name, &QLineEdit::textChanged, &dialog, [create, error, name] {
        create->setEnabled(name->hasAcceptableInput());
        error->hide();
    });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [this, &dialog, name, error] {
        if (m_history.createGroup(name->text())) {
            dialog.accept();
            return;
        }
        error->setText(tr("无法创建分组。请检查名称是否重复或重试。"));
        error->show();
        name->setFocus();
        name->selectAll();
    });
    name->setFocus();
    dialog.exec();
}

void HistoryPanel::renameGroup(const QString &name, const QString &replacement)
{
    if (!m_history.renameGroup(name, replacement)) {
        emit actionFailed(tr("无法重命名分组。请输入不重复且不超过 %1 个字符的名称。")
                              .arg(HistoryGroupName::maximumLength));
    }
}

void HistoryPanel::removeGroup(const QString &name)
{
    QMessageBox dialog(QMessageBox::Question, tr("删除分组"),
                       tr("删除「%1」分组？其中的截图会移回「%2」。")
                           .arg(name, CaptureHistory::defaultGroupLabel()),
                       QMessageBox::NoButton, this);
    auto *remove = dialog.addButton(tr("删除分组"), QMessageBox::DestructiveRole);
    remove->setObjectName(QStringLiteral("deleteHistoryGroup"));
    auto *cancel = dialog.addButton(tr("取消"), QMessageBox::RejectRole);
    dialog.setDefaultButton(cancel);
    dialog.exec();
    if (dialog.clickedButton() == remove && !m_history.removeGroup(name)) {
        emit actionFailed(tr("无法删除分组。"));
    }
}

void HistoryPanel::moveGroup(const QString &name, qsizetype destination)
{
    if (!m_history.moveGroup(name, destination)) {
        emit actionFailed(tr("无法调整分组顺序。"));
    }
}

void HistoryPanel::moveEntry(const QModelIndex &entry, const QString &group, const QModelIndex &before)
{
    if (entry.isValid() && entry != before && !m_history.moveEntry(entry, group, before)) {
        emit actionFailed(tr("无法移动这张截图。"));
    }
}

void HistoryPanel::placeDraggedEntries(const QString &group)
{
    const auto moving = static_cast<HistoryList *>(m_view)->draggedEntries();
    if (moving.isEmpty()) {
        return;
    }

    QModelIndexList entries;
    entries.reserve(moving.size());
    for (const auto &entry : moving) {
        entries.append(entry);
    }
    auto *selection = m_view->selectionModel();
    const bool restoreSelection = selection->isSelected(entries.first());
    if (!m_history.moveEntries(entries, group)) {
        emit actionFailed(tr("无法移动所选截图。"));
        return;
    }

    for (int tab = HistoryGroupTabs::ungroupedTab; tab < m_tabs->count(); ++tab) {
        if (m_tabs->tabData(tab).toString() == group) {
            m_tabs->setCurrentIndex(tab);
            break;
        }
    }

    if (restoreSelection) {
        QItemSelection movedSelection;
        for (const auto &entry : moving) {
            movedSelection.select(entry, entry);
        }
        selection->setCurrentIndex(moving.first(), QItemSelectionModel::NoUpdate);
        selection->select(movedSelection, QItemSelectionModel::ClearAndSelect);
    }
    m_view->scrollTo(moving.first());
}

void HistoryPanel::refreshSelection()
{
    emit multiSelectionChanged(m_view->selectionModel()->selectedRows().size() >= 2);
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
            if (!m_visibleRows.isEmpty()) {
                const auto next = std::lower_bound(m_visibleRows.cbegin(), m_visibleRows.cend(), row);
                const int nextRow = next == m_visibleRows.cend() ? m_visibleRows.last() : *next;
                m_view->setCurrentIndex(m_history.index(nextRow, 0));
            }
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
    QModelIndexList entries;
    entries.reserve(m_visibleRows.size());
    for (const int row : m_visibleRows) {
        entries.append(m_history.index(row, 0));
    }
    deleteEntries(entries, true);
}

void HistoryPanel::deleteSelectedEntries()
{
    const auto entries = selectedEntries();
    if (entries.size() >= 2) {
        deleteEntries(entries, false);
    }
}

void HistoryPanel::deleteEntries(const QModelIndexList &entries, bool clearVisible)
{
    if (entries.isEmpty()) {
        return;
    }

    QList<QPersistentModelIndex> pending;
    pending.reserve(entries.size());
    for (const auto &entry : entries) {
        pending.append(entry);
    }

    const bool clearAll = clearVisible && showingAll();
    const QString title = clearVisible ? (clearAll ? tr("清空截图历史") : tr("清空当前分组"))
                                       : tr("批量删除截图");
    const QString message = clearVisible ? (clearAll ? tr("删除历史中的全部 %1 张截图？此操作无法撤销。")
                                                    : tr("删除当前分组的 %1 张截图？此操作无法撤销。"))
                                         : tr("删除选中的 %1 张截图？此操作无法撤销。");
    QMessageBox dialog(QMessageBox::Warning, title, message.arg(pending.size()), QMessageBox::NoButton, this);
    auto *confirm = dialog.addButton(clearVisible ? tr("清空") : tr("删除"), QMessageBox::DestructiveRole);
    confirm->setObjectName(clearVisible ? QStringLiteral("confirmClearHistory") : QStringLiteral("confirmBatchDeleteHistory"));
    auto *cancel = dialog.addButton(tr("取消"), QMessageBox::RejectRole);
    dialog.setDefaultButton(cancel);
    dialog.exec();
    if (dialog.clickedButton() != confirm) {
        return;
    }

    int failures = 0;
    {
        const QScopedValueRollback deleting(m_deleting, true);
        const QSignalBlocker block(m_view->selectionModel());
        for (auto entry = pending.crbegin(); entry != pending.crend(); ++entry) {
            if (entry->isValid() && !m_history.removeRow(entry->row())) {
                ++failures;
            }
        }
    }
    refreshEntries();
    refreshSelection();
    if (failures > 0) {
        emit actionFailed(tr("有 %1 张截图未能删除。").arg(failures));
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
