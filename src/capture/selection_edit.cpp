#include "selection_edit.h"
#include "ui/resize_handles.h"

namespace {
Qt::Edges resizeEdges(const QRectF &selection, const QPointF &pointer)
{
    constexpr qreal margin = ResizeHandles::hitRadius;
    if (selection.isEmpty() || !selection.adjusted(-margin, -margin, margin, margin).contains(pointer)) {
        return {};
    }

    Qt::Edges edges;
    const qreal left = qAbs(pointer.x() - selection.left());
    const qreal right = qAbs(pointer.x() - selection.right());
    const qreal horizontalMargin = pointer.x() < selection.left() || pointer.x() > selection.right()
        ? margin : qMin(margin, selection.width() / 3);
    if (qMin(left, right) <= horizontalMargin) {
        edges |= left <= right ? Qt::LeftEdge : Qt::RightEdge;
    }
    const qreal top = qAbs(pointer.y() - selection.top());
    const qreal bottom = qAbs(pointer.y() - selection.bottom());
    const qreal verticalMargin = pointer.y() < selection.top() || pointer.y() > selection.bottom()
        ? margin : qMin(margin, selection.height() / 3);
    if (qMin(top, bottom) <= verticalMargin) {
        edges |= top <= bottom ? Qt::TopEdge : Qt::BottomEdge;
    }
    return edges;
}
}

Qt::CursorShape selectionCursor(const QRectF &selection, const QPointF &pointer)
{
    const Qt::Edges edges = resizeEdges(selection, pointer);
    const bool horizontal = edges.testAnyFlags(Qt::LeftEdge | Qt::RightEdge);
    const bool vertical = edges.testAnyFlags(Qt::TopEdge | Qt::BottomEdge);
    if (horizontal && vertical) {
        return (edges.testFlag(Qt::LeftEdge) == edges.testFlag(Qt::TopEdge)) ? Qt::SizeFDiagCursor
                                                                            : Qt::SizeBDiagCursor;
    }
    if (horizontal) {
        return Qt::SizeHorCursor;
    }
    if (vertical) {
        return Qt::SizeVerCursor;
    }
    return selection.contains(pointer) && !selection.isEmpty() ? Qt::SizeAllCursor : Qt::CrossCursor;
}

void SelectionEdit::begin(const QRectF &selection, const QPointF &pointer)
{
    begin(selection, pointer, resizeEdges(selection, pointer));
}

void SelectionEdit::begin(const QRectF &selection, const QPointF &pointer, Qt::Edges edges)
{
    m_original = selection;
    m_origin = pointer;
    m_edges = edges;
    m_move = !m_edges && !selection.isEmpty() && selection.contains(pointer);
}

QRectF SelectionEdit::rectangleAt(const QPointF &pointer, const QRectF &bounds) const
{
    const QPointF delta = pointer - m_origin;
    if (m_move) {
        const QPointF position = m_original.topLeft() + delta;
        return QRectF(QPointF(qBound(bounds.left(), position.x(), bounds.right() - m_original.width()),
                              qBound(bounds.top(), position.y(), bounds.bottom() - m_original.height())),
                      m_original.size());
    }
    if (!m_edges) {
        return QRectF(m_origin, pointer).normalized().intersected(bounds);
    }

    QRectF rectangle = m_original;
    const qreal minimumWidth = qMin(qreal(1), m_original.width());
    const qreal minimumHeight = qMin(qreal(1), m_original.height());
    if (m_edges.testFlag(Qt::LeftEdge)) {
        rectangle.setLeft(qBound(bounds.left(), rectangle.left() + delta.x(), rectangle.right() - minimumWidth));
    } else if (m_edges.testFlag(Qt::RightEdge)) {
        rectangle.setRight(qBound(rectangle.left() + minimumWidth, rectangle.right() + delta.x(), bounds.right()));
    }
    if (m_edges.testFlag(Qt::TopEdge)) {
        rectangle.setTop(qBound(bounds.top(), rectangle.top() + delta.y(), rectangle.bottom() - minimumHeight));
    } else if (m_edges.testFlag(Qt::BottomEdge)) {
        rectangle.setBottom(qBound(rectangle.top() + minimumHeight, rectangle.bottom() + delta.y(), bounds.bottom()));
    }
    return rectangle;
}
