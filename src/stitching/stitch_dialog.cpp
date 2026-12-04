#include "stitch_dialog.h"
#include "ui/app_theme.h"
#include "ui/resize_handles.h"
#include "ui/window_chrome.h"

#include <QApplication>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include <array>
#include <optional>

namespace {
// 画布需留在 Qt 光栅引擎的坐标范围内，且最多占用 256 MiB。
constexpr int maxSide = 32000;
constexpr qint64 maxPixels = 64LL * 1024 * 1024;
constexpr int previewMargin = 24;

qint64 outputPixelLimit()
{
    const int readerLimit = QImageReader::allocationLimit();
    return readerLimit > 0 ? qMin(maxPixels, qint64(readerLimit) * 1024 * 1024 / 4) : maxPixels;
}

std::array<QPointF, 4> corners(const QRectF &rect)
{
    return {rect.topLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
}

Qt::CursorShape handleCursor(int corner)
{
    return corner % 2 == 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
}

QPixmap transparencyTile(const QPalette &palette)
{
    QPixmap tile(16, 16);
    tile.fill(palette.color(QPalette::AlternateBase));
    QPainter painter(&tile);
    const QColor alternate = palette.color(QPalette::Button);
    painter.fillRect(0, 0, 8, 8, alternate);
    painter.fillRect(8, 8, 8, 8, alternate);
    painter.end();
    return tile;
}
}

class StitchDialog::Preview final : public QWidget
{
public:
    Preview(const QList<QImage> &images, StitchDialog *dialog)
        : QWidget(dialog), m_dialog(dialog), m_tile(transparencyTile(palette())), m_inputValid(images.size() >= 2)
    {
        setObjectName(QStringLiteral("stitchPreview"));
        setAccessibleName(StitchDialog::tr("拼接预览"));
        setToolTip(StitchDialog::tr("拖到另一张图上交换位置 · 拖动四角调整大小"));
        setAccessibleDescription(toolTip());
        setMouseTracking(true);
        setMinimumSize(320, 220);

        m_items.reserve(images.size());
        for (const QImage &image : images) {
            if (image.isNull()) {
                m_inputValid = false;
            } else {
                m_items.append(Item{image, image.size(), {}});
            }
        }
        updateLayout();
    }

    void setVertical(bool vertical)
    {
        clearSelection();
        m_vertical = vertical;
        updateLayout();
        m_dialog->refreshSummary();
    }

    void matchSizes()
    {
        if (!m_inputValid) {
            return;
        }

        const qint64 pixelLimit = outputPixelLimit();
        const qreal across = matchedCrossAxis(pixelLimit);
        if (across <= 0) {
            return;
        }

        clearSelection();
        const int crossPixels = qMax(1, qRound(across));
        for (auto &item : m_items) {
            item.scale = across / crossAxis(item.image.size());
            const int along = int(matchedAlongAxis(item.image.size(), across));
            item.size = m_vertical ? QSize(crossPixels, along) : QSize(along, crossPixels);
        }
        updateLayout();
        m_dialog->refreshSummary();
    }

    bool inputValid() const { return m_inputValid; }
    qint64 outputWidth() const { return m_width; }
    qint64 outputHeight() const { return m_height; }

    bool fitsOutputLimits() const
    {
        return m_width <= maxSide && m_height <= maxSide && m_width * m_height <= outputPixelLimit();
    }

    QImage compose() const
    {
        QImage result(int(m_width), int(m_height), QImage::Format_ARGB32_Premultiplied);
        if (result.isNull()) {
            return {};
        }
        result.fill(Qt::transparent);
        QPainter painter;
        if (!painter.begin(&result)) {
            return {};
        }
        drawImages(painter, QTransform());
        painter.end();
        return result;
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::NonClientAreaMouseButtonPress) {
            clearSelection();
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        QPainterPath panel;
        panel.addRoundedRect(QRectF(rect()), 11, 11);
        painter.fillPath(panel, palette().base());
        if (m_items.isEmpty()) {
            return;
        }

        const QTransform transform = previewTransform();
        const QRectF bounds = transform.mapRect(QRectF(0, 0, m_width, m_height));
        painter.fillRect(bounds.adjusted(-1, -1, 1, 1), palette().mid());
        painter.drawTiledPixmap(bounds, m_tile);
        drawImages(painter, transform);

        if (m_selected < 0) {
            return;
        }
        const QRectF selected = transform.mapRect(m_items.at(m_selected).placement);
        const QColor accent = palette().color(QPalette::Link);
        if (m_swapTarget >= 0) {
            const QRectF target = transform.mapRect(m_items.at(m_swapTarget).placement);
            QColor fill = accent;
            fill.setAlpha(50);
            painter.fillRect(target, fill);
            painter.setPen(QPen(accent, 2, Qt::DashLine));
            painter.drawRect(target);
        }
        painter.setPen(QPen(accent, ResizeHandles::frameWidth + 1));
        painter.drawRect(selected);
        for (const QPointF &corner : corners(selected)) {
            ResizeHandles::paint(painter, corner, accent);
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() != Qt::LeftButton) {
            QWidget::mousePressEvent(event);
            return;
        }

        m_reorderStart.reset();
        m_swapTarget = -1;
        const QTransform transform = previewTransform();
        const QPointF point = event->position();
        const int handle = handleAt(point, transform);
        if (handle >= 0) {
            const Item &item = m_items.at(m_selected);
            const auto points = corners(transform.mapRect(item.placement));
            m_drag = Drag{point, points[handle] - points[(handle + 2) % points.size()],
                          item.scale, handleCursor(handle)};
            setCursor(m_drag->cursor);
        } else {
            m_selected = imageAt(point, transform);
            if (m_selected >= 0) {
                m_reorderStart = point;
            }
            updateCursor(point);
            update();
        }
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (m_drag) {
            resizeSelected(event->position());
        } else {
            const QPointF point = event->position();
            const qsizetype target = swapTargetAt(point);
            if (target != m_swapTarget) {
                m_swapTarget = target;
                update();
            }
            updateCursor(point);
        }
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            const QPointF point = event->position();
            if (m_drag) {
                resizeSelected(point);
                m_drag.reset();
            } else if (m_reorderStart) {
                const qsizetype target = swapTargetAt(point);
                m_reorderStart.reset();
                m_swapTarget = -1;
                if (target >= 0) {
                    m_items.swapItemsAt(m_selected, target);
                    m_selected = target;
                    updateLayout();
                } else {
                    update();
                }
            }
            updateCursor(point);
        }
        QWidget::mouseReleaseEvent(event);
    }

private:
    struct Item {
        QImage image;
        QSize size;
        QRectF placement;
        qreal scale = 1;
    };

    struct Drag {
        QPointF start;
        QPointF diagonal;
        qreal scale;
        Qt::CursorShape cursor;
    };

    void clearSelection()
    {
        if (m_selected >= 0) {
            m_selected = -1;
            m_drag.reset();
            m_reorderStart.reset();
            m_swapTarget = -1;
            unsetCursor();
            update();
        }
    }

    int crossAxis(const QSize &size) const
    {
        return m_vertical ? size.width() : size.height();
    }

    qint64 matchedAlongAxis(const QSize &size, qreal across) const
    {
        const int along = m_vertical ? size.height() : size.width();
        return qMax<qint64>(1, qRound64(along * (across / crossAxis(size))));
    }

    bool matchesOutputLimits(qreal across, qint64 pixelLimit) const
    {
        const int crossPixels = qMax(1, qRound(across));
        const qint64 alongLimit = qMin<qint64>(maxSide, pixelLimit / crossPixels);
        qint64 along = 0;
        for (const Item &item : m_items) {
            along += matchedAlongAxis(item.image.size(), across);
            if (along > alongLimit) {
                return false;
            }
        }
        return true;
    }

    qreal matchedCrossAxis(qint64 pixelLimit) const
    {
        int high = maxSide;
        for (const Item &item : m_items) {
            high = qMin(high, crossAxis(item.image.size()));
        }
        if (matchesOutputLimits(high, pixelLimit)) {
            return high;
        }

        int low = 0;
        while (low < high) {
            const int mid = low + (high - low + 1) / 2;
            if (matchesOutputLimits(mid, pixelLimit)) {
                low = mid;
            } else {
                high = mid - 1;
            }
        }
        if (low > 0 || !matchesOutputLimits(0, pixelLimit)) {
            return low;
        }

        // 一像素的等宽或等高仍然超限时，继续按比例缩小，再将公共边取整为一像素。
        qreal lower = 0;
        qreal upper = 1;
        for (int step = 0; step < 36; ++step) {
            const qreal mid = (lower + upper) / 2;
            if (matchesOutputLimits(mid, pixelLimit)) {
                lower = mid;
            } else {
                upper = mid;
            }
        }
        return lower;
    }

    void updateLayout()
    {
        int across = 0;
        for (const Item &item : m_items) {
            across = qMax(across, m_vertical ? item.size.width() : item.size.height());
        }

        qint64 along = 0;
        for (Item &item : m_items) {
            const int width = item.size.width();
            const int height = item.size.height();
            if (m_vertical) {
                item.placement = QRectF((across - width) / 2, along, width, height);
                along += height;
            } else {
                item.placement = QRectF(along, (across - height) / 2, width, height);
                along += width;
            }
        }
        m_width = m_vertical ? across : along;
        m_height = m_vertical ? along : across;
        update();
    }

    void drawImages(QPainter &painter, const QTransform &transform) const
    {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        for (const Item &item : m_items) {
            painter.drawImage(transform.mapRect(item.placement), item.image, QRectF(item.image.rect()));
        }
    }

    QTransform previewTransform() const
    {
        if (!m_width || !m_height) {
            return {};
        }
        const QRectF available = QRectF(rect()).adjusted(previewMargin, previewMargin,
                                                        -previewMargin, -previewMargin);
        const qreal fit = qMin(available.width() / m_width, available.height() / m_height);
        QTransform transform;
        transform.translate((width() - m_width * fit) / 2, (height() - m_height * fit) / 2);
        transform.scale(fit, fit);
        return transform;
    }

    qsizetype imageAt(const QPointF &point, const QTransform &transform) const
    {
        for (qsizetype i = 0; i < m_items.size(); ++i) {
            if (transform.mapRect(m_items.at(i).placement).contains(point)) {
                return i;
            }
        }
        return -1;
    }

    bool isReordering(const QPointF &point) const
    {
        return m_reorderStart && (point - *m_reorderStart).manhattanLength() >= QApplication::startDragDistance();
    }

    qsizetype swapTargetAt(const QPointF &point) const
    {
        if (!isReordering(point)) {
            return -1;
        }
        const qsizetype target = imageAt(point, previewTransform());
        return target != m_selected ? target : -1;
    }

    int handleAt(const QPointF &point, const QTransform &transform) const
    {
        if (m_selected < 0) {
            return -1;
        }
        const auto points = corners(transform.mapRect(m_items.at(m_selected).placement));
        int closest = -1;
        qreal distance = ResizeHandles::hitRadius * ResizeHandles::hitRadius;
        for (int i = 0; i < int(points.size()); ++i) {
            const QPointF delta = point - points[i];
            const qreal squared = QPointF::dotProduct(delta, delta);
            if (squared <= distance) {
                closest = i;
                distance = squared;
            }
        }
        return closest;
    }

    void updateCursor(const QPointF &point)
    {
        if (isReordering(point)) {
            setCursor(Qt::ClosedHandCursor);
            return;
        }
        const QTransform transform = previewTransform();
        const int handle = handleAt(point, transform);
        if (handle >= 0) {
            setCursor(handleCursor(handle));
        } else if (imageAt(point, transform) >= 0) {
            setCursor(Qt::OpenHandCursor);
        } else {
            unsetCursor();
        }
    }

    void resizeSelected(const QPointF &point)
    {
        Item &item = m_items[m_selected];
        const int edge = qMax(item.image.width(), item.image.height());
        const QPointF delta = point - m_drag->start;
        const QPointF diagonal = m_drag->diagonal;
        // 用按下时的对角线计算位移比例，预览重新适配时不会改变拖动灵敏度。
        const qreal resize = 1 + QPointF::dotProduct(delta, diagonal) / QPointF::dotProduct(diagonal, diagonal);
        item.scale = qBound(1.0 / edge, m_drag->scale * resize, qMax(1.0, qreal(maxSide) / edge));
        const QSize size = (item.image.size() * item.scale).expandedTo(QSize(1, 1));
        if (size != item.size) {
            item.size = size;
            updateLayout();
            m_dialog->refreshSummary();
        }
    }

    StitchDialog *m_dialog;
    QList<Item> m_items;
    QPixmap m_tile;
    bool m_inputValid;
    bool m_vertical = true;
    qint64 m_width = 0;
    qint64 m_height = 0;
    qsizetype m_selected = -1;
    std::optional<Drag> m_drag;
    std::optional<QPointF> m_reorderStart;
    qsizetype m_swapTarget = -1;
};

StitchDialog::StitchDialog(const QList<QImage> &images, QWidget *parent)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint | Qt::CustomizeWindowHint),
      m_preview(new Preview(images, this)), m_dimensions(new QLabel(this)),
      m_error(new QLabel(this)), m_save(nullptr)
{
    setObjectName(QStringLiteral("stitchDialog"));
    setWindowTitle(tr("拼接截图"));
    setWindowModality(Qt::WindowModal);
    resize(720, 540);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);

    auto *header = new WindowHeader(this);
    auto *heading = new QHBoxLayout(header);
    heading->setContentsMargins(0, 0, 0, 0);
    auto *title = new QLabel(windowTitle(), header);
    title->setObjectName(QStringLiteral("appTitle"));
    heading->addWidget(title, 1);
    auto *close = header->makeCloseButton();
    close->setAutoDefault(false);
    heading->addWidget(close);
    layout->addWidget(header);

    auto *directions = new QHBoxLayout;
    auto *horizontal = new QRadioButton(tr("横向"), this);
    auto *vertical = new QRadioButton(tr("纵向"), this);
    horizontal->setObjectName(QStringLiteral("stitchHorizontal"));
    vertical->setObjectName(QStringLiteral("stitchVertical"));
    vertical->setChecked(true);
    directions->addWidget(horizontal);
    directions->addWidget(vertical);
    auto *matchSize = new QPushButton(tr("自动匹配大小"), this);
    matchSize->setObjectName(QStringLiteral("stitchMatchSize"));
    matchSize->setProperty("glassButton", true);
    matchSize->setToolTip(tr("横向统一高度，纵向统一宽度，保留每张图片的比例。"));
    matchSize->setAutoDefault(false);
    matchSize->setEnabled(m_preview->inputValid());
    directions->addWidget(matchSize);
    directions->addStretch();
    m_dimensions->setObjectName(QStringLiteral("stitchDimensions"));
    m_dimensions->setForegroundRole(QPalette::PlaceholderText);
    directions->addWidget(m_dimensions);
    layout->addLayout(directions);
    layout->addWidget(m_preview, 1);

    m_error->setObjectName(QStringLiteral("stitchError"));
    m_error->setWordWrap(true);
    layout->addWidget(m_error);

    auto *actions = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Save, this);
    auto *cancel = actions->button(QDialogButtonBox::Cancel);
    cancel->setText(tr("取消"));
    cancel->setObjectName(QStringLiteral("stitchCancel"));
    m_save = actions->button(QDialogButtonBox::Save);
    m_save->setText(tr("保存到历史"));
    m_save->setObjectName(QStringLiteral("stitchSave"));
    m_save->setDefault(true);
    layout->addWidget(actions);

    connect(vertical, &QRadioButton::toggled, this, [this](bool checked) { m_preview->setVertical(checked); });
    connect(matchSize, &QPushButton::clicked, m_preview, &Preview::matchSizes);
    connect(actions, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(actions, &QDialogButtonBox::rejected, this, &QDialog::reject);
    for (auto *widget : findChildren<QWidget *>()) {
        if (widget != m_preview) {
            widget->installEventFilter(m_preview);
        }
    }
    installEventFilter(m_preview);
    refreshSummary();
    m_acrylic = enableWindowBackdrop(*this);
    applyCustomWindowFrame(*this);
}

const QImage &StitchDialog::resultImage() const
{
    return m_result;
}

bool StitchDialog::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    return (eventType == "windows_generic_MSG" && handleCustomWindowFrame(message, result))
        || QDialog::nativeEvent(eventType, message, result);
}

void StitchDialog::paintEvent(QPaintEvent *)
{
    paintWindowBackdrop(*this, m_acrylic);
}

void StitchDialog::done(int result)
{
    if (result == Accepted) {
        if (!m_preview->inputValid() || !m_preview->fitsOutputLimits()) {
            return;
        }
        m_result = m_preview->compose();
        if (m_result.isNull()) {
            m_error->setText(tr("无法生成拼接图片，请缩小截图后重试。"));
            m_error->show();
            return;
        }
    }
    QDialog::done(result);
}

void StitchDialog::refreshSummary()
{
    QString error;
    if (!m_preview->inputValid()) {
        error = tr("请重新选择至少两张截图，并确认每张截图都能打开。");
    } else if (!m_preview->fitsOutputLimits()) {
        error = tr("拼接图片过大，请缩小截图或切换拼接方向。");
    }

    m_dimensions->setText(m_preview->inputValid()
        ? tr("%1 × %2 像素").arg(m_preview->outputWidth()).arg(m_preview->outputHeight()) : QString());
    m_error->setText(error);
    m_error->setVisible(!error.isEmpty());
    m_save->setEnabled(error.isEmpty());
}
