#pragma once

#include <QElapsedTimer>
#include <QPointer>
#include <QTabBar>
#include <QTimer>
#include <QVariantAnimation>

class QLineEdit;
class QPainter;
class QToolButton;

class HistoryGroupTabs final : public QTabBar
{
    Q_OBJECT

public:
    static constexpr int allTab = 0;
    static constexpr int ungroupedTab = 1;
    static constexpr int firstGroupTab = 2;

    explicit HistoryGroupTabs(QWidget *parent = nullptr);
    ~HistoryGroupTabs() override;

    int addGroupTab(const QString &group, const QString &label);
    void setEntryDragSource(QWidget *source);
    QRect pageConnectorRect() const;

signals:
    void entryDropped(const QString &group);
    void groupMoved(const QString &group, qsizetype destination);
    void groupDeleteRequested(const QString &group);
    void groupRenameRequested(const QString &group, const QString &replacement);
    void tabGeometryChanged();

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;
    void tabLayoutChange() override;
    void tabRemoved(int index) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    struct Slide
    {
        qreal from = 0.0;
        qreal to = 0.0;
    };

    struct Spring
    {
        QPointF start;
        QPointF target;
        QPointF impulse;
        qreal strength = 0.0;
        qreal stretch = 0.0;
    };

    int groupIndex(const QString &group) const;
    QRect visibleStrip() const;
    QToolButton *arrowAtEdge(bool right) const;
    void updateHover(const QPoint &position);
    void refreshCloseButtons();
    void startEditing(int index);
    void finishEditing(bool save);
    void placeEditor();
    int entryDropTarget(const QDropEvent &event) const;

    void followPointer(const QPointF &position);
    void updateDragFrame();
    void sampleVelocity(const QPointF &position);
    QPointF pointerVelocity() const;
    bool updateDeformation();
    void startSpring(const QPointF &start, const QPointF &target, const QPointF &velocity, int duration);
    void updateDestination();
    void retargetSlides(int destination);
    qreal slideOffset(int index) const;
    QRectF landingRect() const;
    QRectF ghostRect() const;
    void repaintDrag();
    void paintFloatingTab(QPainter &painter) const;
    void settleDrag(bool commit);
    void completeDrag(bool commit);

    QPointer<QWidget> m_entrySource;
    QPointer<QWidget> m_overlay;
    QPointer<QToolButton> m_scrollLeft;
    QPointer<QToolButton> m_scrollRight;
    QPointer<QLineEdit> m_editor;
    QString m_editGroup;
    int m_hoveredTab = -1;
    int m_entryTarget = -1;

    QString m_dragGroup;
    QRectF m_anchorRect;
    QPointF m_pressPosition;
    QPointF m_lastPosition;
    QPointF m_offset;
    QPointF m_separation;
    QPointF m_velocity;
    QPointF m_followLag;
    QElapsedTimer m_gestureClock;
    Spring m_spring;
    QList<Slide> m_slides;
    QVariantAnimation m_slideMotion;
    QVariantAnimation m_tabMotion;
    QTimer m_dragTimer;
    qreal m_slideProgress = 1.0;
    qreal m_lastSampleTime = 0.0;
    qint64 m_lastScrollTime = 0;
    qreal m_stretch = 0.0;
    qreal m_stretchAngle = 0.0;
    int m_destination = -1;
    bool m_claimRelease = false;
    bool m_mouseDown = false;
    bool m_dragVisible = false;
    bool m_animate = false;
    bool m_detached = false;
    bool m_settling = false;
    bool m_commitMove = false;
};
