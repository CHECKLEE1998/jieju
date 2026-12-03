#pragma once

#include <QImage>
#include <QPixmap>
#include <QWidget>

class ImagePreview final : public QWidget
{
    Q_OBJECT

public:
    explicit ImagePreview(QWidget *parent = nullptr);

    void setImage(const QImage &image);
    const QImage &image() const;

protected:
    void changeEvent(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    QRectF imageViewport() const;
    QRectF displayedImage() const;
    void refreshPosition();
    void refreshGrid();

    QImage m_image;
    QPixmap m_grid;
    QPointF m_offset;
    QPointF m_lastDrag;
    qreal m_zoom = 1;
    bool m_panning = false;
};
