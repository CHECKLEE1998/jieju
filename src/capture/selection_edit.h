#pragma once

#include <QRectF>
#include <Qt>

Qt::CursorShape selectionCursor(const QRectF &selection, const QPointF &pointer);

class SelectionEdit
{
public:
    void begin(const QRectF &selection, const QPointF &pointer);
    void begin(const QRectF &selection, const QPointF &pointer, Qt::Edges edges);
    QRectF rectangleAt(const QPointF &pointer, const QRectF &bounds) const;
    bool createsSelection() const { return !m_move && !m_edges; }

private:
    QRectF m_original;
    QPointF m_origin;
    Qt::Edges m_edges;
    bool m_move = false;
};
