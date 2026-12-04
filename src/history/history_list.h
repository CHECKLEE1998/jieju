#pragma once

#include "ui/tool_icons.h"

#include <QListView>
#include <QPersistentModelIndex>

#include <functional>
#include <optional>

class HistoryDropPreview;
class HistoryRowDelegate;
class QToolButton;
class QVariantAnimation;

inline constexpr auto historyEntryMimeType = "application/x-jieju-history-entry";

class HistoryList final : public QListView
{
    Q_OBJECT

public:
    HistoryList(QWidget *parent, const std::function<void(const QModelIndex &)> &remove,
                const std::function<void(const QModelIndex &)> &pin);

    QList<QPersistentModelIndex> draggedEntries() const;
    void resetHover();
    std::function<void(const QModelIndex &)> reorder;

signals:
    void previewRequested(const QModelIndex &index);
    void entryRenameFailed();

protected:
    bool viewportEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    friend class HistoryRowDelegate;

    QModelIndex singleSelectedIndex() const;
    QToolButton *makeAction(QWidget *parent, ToolGlyph glyph, const QString &name, const QString &label);
    void positionActions(qreal fraction);
    void showActionsFor(const QModelIndex &index);
    QRect boundedRow(const QRect &rect) const;
    QRect thumbnailRect(const QRect &row) const;
    QRect labelRect(const QModelIndex &index, const QRect &row) const;
    QRect nameRect(const QModelIndex &index, const QRect &row) const;
    void editName(const QModelIndex &index);
    void startLabelScroll();
    bool gripAt(const QPoint &position) const;
    void updateGripCursor(const QPoint &position);
    void endGripPress();
    void startEntryDrag();
    QPixmap rowDragPixmap(const QModelIndex &index, const QSize &size) const;
    bool acceptsEntryDrag(const QDropEvent &event) const;
    QModelIndex shownIndexFrom(int row, int direction) const;
    QModelIndex insertionBefore(const QPoint &position) const;
    void updateDropPreview(const QPoint &position);
    void clearDropPreview();
    void paintDraggedRows(QPaintEvent *event);
    void updateAutomaticScroll(const QPoint &position, bool dragging);

    QWidget *m_actions;
    QToolButton *m_grip;
    QVariantAnimation *m_hoverAnimation;
    QVariantAnimation *m_labelAnimation;
    HistoryDropPreview *m_dropPreview;
    QPersistentModelIndex m_hovered;
    QPersistentModelIndex m_actionsRow;
    QPersistentModelIndex m_pressed;
    // 已记录的按下位置若没有索引，表示用户点中了空白。
    std::optional<QPersistentModelIndex> m_previewClick;
    QPersistentModelIndex m_dragged;
    QList<QPersistentModelIndex> m_draggedEntries;
    QPoint m_dragOrigin;
    QRect m_hoverRect;
    QPersistentModelIndex m_dropBefore;
    std::optional<QPoint> m_dropPosition;
    bool m_gripPressed = false;
    bool m_claimedRelease = false;
    bool m_atScrollEdge = false;
};
