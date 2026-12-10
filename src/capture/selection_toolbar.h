#pragma once

#include "ui/rounded_surface.h"
#include <QList>
#include <QPointer>
#include <QRectF>
#include <QTimer>
#include <QVariantAnimation>

#include <initializer_list>

class QGridLayout;
class QPainter;
class QPushButton;

class SelectionToolbar final : public UiSurface::Panel
{
    Q_OBJECT

public:
    static constexpr int cornerRadius = 13;

    explicit SelectionToolbar(QWidget *parent);
    void addButton(QPushButton *button);
    void addAdjacentButtons(std::initializer_list<QPushButton *> buttons);
    void addSeparator();
    void setOptions(QWidget *options);
    void fitWidth(int available);
    void hover(QPushButton *button);
    void clearHover();
    void updateHoverGeometry();
    QPushButton *hoveredButton() const;
    QPushButton *settledHoverButton() const;

signals:
    void hoverHighlightChanged();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void paintSeparator(QPainter &painter) const;
    void moveHighlight();
    QRectF highlightBounds() const;

    QGridLayout *m_grid;
    QList<QPushButton *> m_buttons;
    QList<int> m_buttonGroups;
    QPointer<QPushButton> m_pending;
    QTimer m_delay;
    QVariantAnimation m_motion;
    QRectF m_from;
    QRectF m_to;
    qreal m_progress = 1;
    int m_columns = 0;
    int m_separatorIndex = 0;
};
