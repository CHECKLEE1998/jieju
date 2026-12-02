#include "annotation_layer.h"
#include "ui/resize_handles.h"

#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPainterPath>

#include <utility>

namespace {
constexpr qreal hitMargin = 6;

bool usesEndpoints(AnnotationTool tool)
{
    return tool == AnnotationTool::Line || tool == AnnotationTool::Arrow;
}

QPointF boundedPoint(const QPointF &point, const QRectF &bounds)
{
    return {qBound(bounds.left(), point.x(), bounds.right()),
            qBound(bounds.top(), point.y(), bounds.bottom())};
}
}

AnnotationLayer::AnnotationLayer(QFont font)
    : m_font(std::move(font))
{
}

void AnnotationLayer::begin(AnnotationTool tool, const QPointF &position, const AnnotationStyle &style)
{
    m_draft = Mark{tool, position, position, {}, style};
}

void AnnotationLayer::move(const QPointF &position)
{
    m_draft->end = position;
}

void AnnotationLayer::finish(const QPointF &position)
{
    move(position);
    const QLineF span(m_draft->start, m_draft->end);
    const bool valid = usesEndpoints(m_draft->tool)
        ? span.length() >= 2
        : qAbs(span.dx()) >= 2 && qAbs(span.dy()) >= 2;
    if (valid) {
        m_marks.append(*m_draft);
    }
    m_draft.reset();
}

void AnnotationLayer::cancelDrawing()
{
    m_draft.reset();
}

void AnnotationLayer::addText(const QPointF &position, const QString &text, const AnnotationStyle &style)
{
    if (!text.trimmed().isEmpty()) {
        m_marks.append({AnnotationTool::Text, position, position, text, style});
    }
}

bool AnnotationLayer::beginEdit(const QPointF &position)
{
    Handle handle = handleAt(position);
    if (handle == Handle::None) {
        m_selected = markAt(position);
        if (m_selected < 0) {
            return false;
        }
        handle = Handle::Move;
    }
    m_edit = Edit{m_marks.at(m_selected), position, handle};
    return true;
}

void AnnotationLayer::edit(const QPointF &position, const QRectF &limits, bool constrained)
{
    const auto &edit = *m_edit;
    const QPointF delta = position - edit.origin;
    auto &mark = m_marks[m_selected];
    mark = edit.original;
    if (delta.isNull()) {
        return;
    }
    const QRectF box = markBounds(edit.original);

    if (edit.handle == Handle::Move) {
        QPointF movement = delta;
        if (box.width() <= limits.width()) {
            movement.setX(qBound(limits.left() - box.left(), delta.x(), limits.right() - box.right()));
        }
        if (box.height() <= limits.height()) {
            movement.setY(qBound(limits.top() - box.top(), delta.y(), limits.bottom() - box.bottom()));
        }
        mark.start += movement;
        mark.end += movement;
    } else if (mark.tool == AnnotationTool::Text) {
        const QPointF diagonal(box.width(), box.height());
        const QPointF span = boundedPoint(box.bottomRight() + delta, limits) - box.topLeft();
        const qreal factor = QPointF::dotProduct(span, diagonal) / QPointF::dotProduct(diagonal, diagonal);
        mark.style.textSize = qBound(10, qRound(mark.style.textSize * factor), 96);
    } else if (usesEndpoints(mark.tool)) {
        const QPointF fixed = edit.handle == Handle::Start ? mark.end : mark.start;
        QPointF &endpoint = edit.handle == Handle::Start ? mark.start : mark.end;
        const QPointF target = boundedPoint(endpoint + delta, limits);
        if (QLineF(target, fixed).length() >= 2) {
            endpoint = target;
        }
    } else {
        const bool left = edit.handle == Handle::TopLeft || edit.handle == Handle::BottomLeft;
        const bool top = edit.handle == Handle::TopLeft || edit.handle == Handle::TopRight;
        const QPointF anchor(left ? box.right() : box.left(), top ? box.bottom() : box.top());
        const QPointF corner(left ? box.left() : box.right(), top ? box.top() : box.bottom());
        QPointF span = boundedPoint(corner + delta, limits) - anchor;
        if (constrained && mark.tool == AnnotationTool::Ellipse) {
            const qreal side = qMin(qAbs(span.x()), qAbs(span.y()));
            span = {span.x() < 0 ? -side : side, span.y() < 0 ? -side : side};
        }
        if (qAbs(span.x()) >= 2 && qAbs(span.y()) >= 2) {
            mark.start = anchor;
            mark.end = anchor + span;
        }
    }
}

void AnnotationLayer::finishEdit()
{
    m_edit.reset();
}

void AnnotationLayer::deselect()
{
    m_selected = -1;
    finishEdit();
}

bool AnnotationLayer::removeSelected()
{
    if (m_selected < 0 || m_edit) {
        return false;
    }
    m_marks.removeAt(m_selected);
    m_selected = -1;
    return true;
}

AnnotationTool AnnotationLayer::selectedTool() const
{
    return m_selected < 0 ? AnnotationTool::None : m_marks.at(m_selected).tool;
}

AnnotationStyle AnnotationLayer::selectedStyle() const
{
    return m_selected < 0 ? AnnotationStyle{} : m_marks.at(m_selected).style;
}

void AnnotationLayer::setSelectedStyle(const AnnotationStyle &style)
{
    if (m_selected >= 0) {
        m_marks[m_selected].style = style;
    }
}

Qt::CursorShape AnnotationLayer::editCursor(const QPointF &position) const
{
    switch (handleAt(position)) {
    case Handle::TopLeft:
    case Handle::BottomRight: return Qt::SizeFDiagCursor;
    case Handle::TopRight:
    case Handle::BottomLeft: return Qt::SizeBDiagCursor;
    case Handle::Start:
    case Handle::End: return Qt::SizeAllCursor;
    case Handle::None:
    case Handle::Move: return markAt(position) >= 0 ? Qt::SizeAllCursor : Qt::ArrowCursor;
    }
    return Qt::ArrowCursor;
}

void AnnotationLayer::clear()
{
    deselect();
    m_marks.clear();
    cancelDrawing();
}

bool AnnotationLayer::drawing() const
{
    return m_draft.has_value();
}

bool AnnotationLayer::editing() const
{
    return m_edit.has_value();
}

bool AnnotationLayer::isEmpty() const
{
    return m_marks.isEmpty();
}

void AnnotationLayer::paint(QPainter &painter) const
{
    painter.setRenderHint(QPainter::Antialiasing);
    for (const Mark &mark : m_marks) {
        paintMark(painter, mark);
    }
    if (m_draft) {
        paintMark(painter, *m_draft);
    }
}

void AnnotationLayer::paintSelection(QPainter &painter) const
{
    if (m_selected < 0) {
        return;
    }
    const Mark &mark = m_marks.at(m_selected);
    const QColor accent("#b6d2ff");
    if (!usesEndpoints(mark.tool)) {
        painter.setPen(QPen(accent, ResizeHandles::frameWidth, Qt::DashLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(markBounds(mark));
    }
    for (const auto &handle : handles(mark)) {
        ResizeHandles::paint(painter, handle.second, accent);
    }
}

AnnotationLayer::Handles AnnotationLayer::handles(const Mark &mark) const
{
    if (usesEndpoints(mark.tool)) {
        return {{Handle::Start, mark.start}, {Handle::End, mark.end}};
    }
    const QRectF box = markBounds(mark);
    if (mark.tool == AnnotationTool::Text) {
        return {{Handle::BottomRight, box.bottomRight()}};
    }
    return {{Handle::TopLeft, box.topLeft()}, {Handle::TopRight, box.topRight()},
            {Handle::BottomLeft, box.bottomLeft()}, {Handle::BottomRight, box.bottomRight()}};
}

AnnotationLayer::Handle AnnotationLayer::handleAt(const QPointF &position) const
{
    Handle closest = Handle::None;
    qreal nearestDistance = ResizeHandles::hitRadius;
    if (m_selected >= 0) {
        for (const auto &[handle, point] : handles(m_marks.at(m_selected))) {
            const qreal distance = QLineF(position, point).length();
            if (distance <= nearestDistance) {
                closest = handle;
                nearestDistance = distance;
            }
        }
    }
    return closest;
}

qsizetype AnnotationLayer::markAt(const QPointF &position) const
{
    for (qsizetype index = m_marks.size(); index > 0; --index) {
        const Mark &mark = m_marks.at(index - 1);
        if (!markBounds(mark).adjusted(-hitMargin, -hitMargin, hitMargin, hitMargin).contains(position)) {
            continue;
        }
        if (mark.tool == AnnotationTool::Text || mark.tool == AnnotationTool::Rectangle) {
            return index - 1;
        }
        const QPainterPath path = markPath(mark);
        QPainterPathStroker hit;
        hit.setWidth(qMax(hitMargin * 2, qreal(mark.style.stroke + 4)));
        hit.setCapStyle(Qt::RoundCap);
        if (path.contains(position) || hit.createStroke(path).contains(position)) {
            return index - 1;
        }
    }
    return -1;
}

QRectF AnnotationLayer::markBounds(const Mark &mark) const
{
    if (mark.tool == AnnotationTool::Text) {
        const QFontMetricsF metrics(textFont(mark));
        return QRectF(mark.start, QSizeF(metrics.horizontalAdvance(mark.text), metrics.height()));
    }
    if (mark.tool == AnnotationTool::Arrow) {
        return markPath(mark).boundingRect();
    }
    return QRectF(mark.start, mark.end).normalized();
}

QFont AnnotationLayer::textFont(const Mark &mark) const
{
    QFont font = m_font;
    font.setPixelSize(mark.style.textSize);
    font.setWeight(static_cast<QFont::Weight>(QFont::Normal + (mark.style.stroke - 1) * 100));
    return font;
}

QPainterPath AnnotationLayer::markPath(const Mark &mark) const
{
    QPainterPath path;
    switch (mark.tool) {
    case AnnotationTool::Text: {
        const QFont font = textFont(mark);
        path.addText(mark.start + QPointF(0, QFontMetricsF(font).ascent()), font, mark.text);
        break;
    }
    case AnnotationTool::Rectangle:
        path.addRect(markBounds(mark));
        break;
    case AnnotationTool::Ellipse:
        path.addEllipse(markBounds(mark));
        break;
    case AnnotationTool::Line:
    case AnnotationTool::Arrow: {
        path.moveTo(mark.start);
        path.lineTo(mark.end);
        const QLineF shaft(mark.start, mark.end);
        const qreal length = shaft.length();
        if (mark.tool == AnnotationTool::Arrow && length >= 2) {
            const QPointF direction = (mark.end - mark.start) / length;
            const qreal headLength = qMin(length * 0.55, qMax(12.0, mark.style.stroke * 3.0));
            const QPointF base = mark.end - direction * headLength;
            const QPointF wing = QPointF(-direction.y(), direction.x()) * (headLength * 0.55);
            path.moveTo(base + wing);
            path.lineTo(mark.end);
            path.lineTo(base - wing);
        }
        break;
    }
    case AnnotationTool::None:
        break;
    }
    return path;
}

void AnnotationLayer::paintMark(QPainter &painter, const Mark &mark) const
{
    const QPainterPath path = markPath(mark);
    const QColor outline(15, 24, 37, 215);
    if (mark.tool == AnnotationTool::Text) {
        painter.strokePath(path, QPen(outline, 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.fillPath(path, mark.style.color);
        return;
    }
    painter.strokePath(path, QPen(outline, mark.style.stroke + 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.strokePath(path, QPen(mark.style.color, mark.style.stroke, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
}
