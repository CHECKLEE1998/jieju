#pragma once

#include <QColor>
#include <QFont>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QVector>

#include <optional>

class QPainter;
class QPainterPath;

enum class AnnotationTool { None, Text, Rectangle, Ellipse, Line, Arrow };

struct AnnotationStyle {
    QColor color{"#8bb9ff"};
    int textSize = 18;
    int stroke = 3;
};

class AnnotationLayer
{
public:
    explicit AnnotationLayer(QFont font);
    void begin(AnnotationTool tool, const QPointF &position, const AnnotationStyle &style);
    void move(const QPointF &position);
    void finish(const QPointF &position);
    void cancelDrawing();
    void addText(const QPointF &position, const QString &text, const AnnotationStyle &style);
    bool beginEdit(const QPointF &position, AnnotationTool tool);
    void edit(const QPointF &position, const QRectF &limits, bool constrained);
    void finishEdit();
    void deselect();
    bool removeSelected();
    AnnotationTool selectedTool() const;
    AnnotationStyle selectedStyle() const;
    void setSelectedStyle(const AnnotationStyle &style);
    Qt::CursorShape editCursor(const QPointF &position, AnnotationTool tool) const;
    void clear();
    bool drawing() const;
    bool editing() const;
    bool isEmpty() const;
    void paint(QPainter &painter) const;
    void paintSelection(QPainter &painter) const;

private:
    enum class Handle { None, Move, Start, End, TopLeft, TopRight, BottomLeft, BottomRight };
    struct Mark {
        AnnotationTool tool;
        QPointF start;
        QPointF end;
        QString text;
        AnnotationStyle style;
    };

    struct Edit {
        Mark original;
        QPointF origin;
        Handle handle;
    };

    using Handles = QList<QPair<Handle, QPointF>>;
    Handles handles(const Mark &mark) const;
    Handle handleAt(const QPointF &position, AnnotationTool tool) const;
    qsizetype markAt(const QPointF &position, AnnotationTool tool) const;
    QRectF markBounds(const Mark &mark) const;
    QFont textFont(const Mark &mark) const;
    QPainterPath markPath(const Mark &mark) const;
    void paintMark(QPainter &painter, const Mark &mark) const;

    QFont m_font;
    QVector<Mark> m_marks;
    std::optional<Mark> m_draft;
    std::optional<Edit> m_edit;
    qsizetype m_selected = -1;
};
