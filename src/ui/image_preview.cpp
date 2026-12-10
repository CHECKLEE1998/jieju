#include "image_preview.h"
#include "rounded_surface.h"

#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <cmath>

ImagePreview::ImagePreview(QWidget *parent)
    : QWidget(parent), m_grid(20, 20)
{
    setMinimumHeight(180);
    setAccessibleName(tr("截图预览"));
    setToolTip(tr("滚轮缩放 · 拖动平移 · 双击复位"));
    refreshGrid();
}

void ImagePreview::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange) {
        refreshGrid();
        update();
    }
}

void ImagePreview::refreshGrid()
{
    m_grid.fill(Qt::transparent);
    QPainter painter(&m_grid);
    QColor dot = palette().color(QPalette::WindowText);
    dot.setAlpha(31);
    painter.setPen(dot);
    painter.drawPoint(10, 10);
}

void ImagePreview::setImage(const QImage &image)
{
    m_image = image;
    m_zoom = 1;
    m_offset = {};
    m_panning = false;
    setAccessibleDescription(image.isNull() ? tr("当前没有截图")
        : tr("%1 × %2 像素").arg(image.width()).arg(image.height()));
    refreshPosition();
}

const QImage &ImagePreview::image() const
{
    return m_image;
}

void ImagePreview::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const auto canvas = UiSurface::outline(rect(), 11);
    painter.setClipPath(canvas);

    QLinearGradient background(rect().topLeft(), rect().bottomRight());
    background.setColorAt(0, palette().color(QPalette::Window));
    background.setColorAt(1, palette().color(QPalette::Base));
    painter.fillRect(rect(), background);
    painter.drawTiledPixmap(rect(), m_grid);

    if (m_image.isNull()) {
        return;
    }

    const QRectF imageBounds = displayedImage();
    painter.setClipRect(imageViewport(), Qt::IntersectClip);
    painter.fillRect(imageBounds.adjusted(-1, -1, 1, 1), palette().mid());
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(imageBounds, m_image);
}

QRectF ImagePreview::imageViewport() const
{
    return QRectF(rect()).adjusted(22, 22, -22, -22);
}

QRectF ImagePreview::displayedImage() const
{
    const QRectF available = imageViewport();
    if (available.isEmpty() || m_image.isNull()) {
        return {};
    }
    QSizeF displaySize(m_image.size());
    if (displaySize.width() > available.width() || displaySize.height() > available.height()) {
        displaySize.scale(available.size(), Qt::KeepAspectRatio);
    }
    QRectF imageBounds(QPointF(), displaySize * m_zoom);
    imageBounds.moveCenter(available.center() + m_offset);
    return imageBounds;
}

void ImagePreview::refreshPosition()
{
    const QSizeF image = displayedImage().size();
    const QSizeF available = imageViewport().size();
    const qreal x = qMax(qreal(0), (image.width() - available.width()) / 2);
    const qreal y = qMax(qreal(0), (image.height() - available.height()) / 2);
    m_offset = QPointF(qBound(-x, m_offset.x(), x), qBound(-y, m_offset.y(), y));
    if (x > 0 || y > 0) {
        setCursor(m_panning ? Qt::ClosedHandCursor : Qt::OpenHandCursor);
    } else {
        unsetCursor();
    }
    update();
}

void ImagePreview::wheelEvent(QWheelEvent *event)
{
    const QRectF before = displayedImage();
    const qreal steps = !event->pixelDelta().isNull() ? event->pixelDelta().y() / 80.0
                                                     : event->angleDelta().y() / 120.0;
    if (before.isEmpty() || steps == 0) {
        event->ignore();
        return;
    }

    const qreal next = qBound(qreal(0.25), m_zoom * std::pow(1.2, steps), qreal(8));
    const QPointF pointer = event->position();
    // 以指针下的像素为缩放锚点，再限制平移范围。
    m_offset += (pointer - before.center()) * (1 - next / m_zoom);
    m_zoom = next;
    refreshPosition();
    event->accept();
}

void ImagePreview::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    refreshPosition();
}

void ImagePreview::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && cursor().shape() == Qt::OpenHandCursor) {
        m_panning = true;
        m_lastDrag = event->position();
        refreshPosition();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ImagePreview::mouseMoveEvent(QMouseEvent *event)
{
    if (m_panning) {
        m_offset += event->position() - m_lastDrag;
        m_lastDrag = event->position();
        refreshPosition();
    }
}

void ImagePreview::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_panning && event->button() == Qt::LeftButton) {
        m_panning = false;
        refreshPosition();
    }
}

void ImagePreview::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_zoom = 1;
        m_offset = {};
        m_panning = false;
        refreshPosition();
        event->accept();
    }
}
