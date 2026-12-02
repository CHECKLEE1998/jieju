#pragma once

#include <QImage>
#include <QPointer>
#include <QWidget>

class QDialog;
class QMenu;
class QPushButton;

class PinnedImage final : public QWidget
{
    Q_OBJECT

public:
    PinnedImage(QImage image, const QRect &placement);
    void setPrimary(bool primary);

signals:
    void selected();

protected:
    void contextMenuEvent(QContextMenuEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    void showRecognition();

    QImage m_image;
    QMenu *m_contextMenu;
    QPushButton *m_closeButton;
    QPointer<QDialog> m_recognitionDialog;
    QPoint m_dragOffset;
    bool m_manualMove = false;
    bool m_primary = false;
};
