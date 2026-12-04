#include "selection_overlay.h"

#include "capture_region.h"
#include "selection_toolbar.h"
#include "ui/tool_icons.h"

#include <QButtonGroup>
#include <QFrame>
#include <QGridLayout>
#include <QLabel>
#include <QPainter>
#include <QPolygonF>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <utility>

using ScreenshotRedaction::Categories;
using ScreenshotRedaction::Category;

namespace {
constexpr int scanDuration = 620;
constexpr int categorySpacing = 4;

struct RedactionCorner {
    QPointF position;
    Qt::Edges edges;
};

std::array<RedactionCorner, 4> redactionCorners(const QRectF &bounds)
{
    return {{{bounds.topLeft(), Qt::TopEdge | Qt::LeftEdge},
             {bounds.topRight(), Qt::TopEdge | Qt::RightEdge},
             {bounds.bottomLeft(), Qt::BottomEdge | Qt::LeftEdge},
             {bounds.bottomRight(), Qt::BottomEdge | Qt::RightEdge}}};
}
}

void SelectionOverlay::setupRedactionOptions()
{
    m_redactionOptions = new QFrame(m_toolbar);
    m_redactionOptions->setObjectName(QStringLiteral("redactionOptions"));
    m_redactionOptions->setStyleSheet(QStringLiteral(R"(
        QFrame#redactionOptions { border: none; border-top: 1px solid palette(mid); }
        QPushButton { color: palette(window-text); background: palette(button); border: 1px solid palette(mid);
                      border-radius: 6px; padding: 4px 6px; }
        QPushButton:hover, QPushButton:focus { border-color: palette(link); background: palette(midlight); }
        QPushButton:pressed { background: palette(highlight); }
        QLabel { color: palette(window-text); }
    )"));
    auto *layout = new QVBoxLayout(m_redactionOptions);
    layout->setContentsMargins(4, 5, 4, 3);
    layout->setSpacing(4);
    m_redactionButtons = new QWidget(m_redactionOptions);
    m_redactionButtonsLayout = new QGridLayout(m_redactionButtons);
    m_redactionButtonsLayout->setContentsMargins(0, 0, 0, 0);
    m_redactionButtonsLayout->setSpacing(categorySpacing);
    const auto add = [this](const QString &name, const QString &label, const QString &hint,
                            Categories categories) {
        auto *button = new QPushButton(label, m_redactionButtons);
        button->setObjectName(name);
        button->setToolTip(hint);
        button->setCursor(Qt::PointingHandCursor);
        m_redactionButtonsLayout->addWidget(button, 0, int(m_redactionCategories.size()));
        m_redactionCategories.append(button);
        connect(button, &QPushButton::clicked, this, [this, categories] {
            setFocus(Qt::OtherFocusReason);
            requestRedaction(categories);
        });
    };
    add(QStringLiteral("redactAll"), tr("用户信息"), tr("自动遮盖姓名、性别、出生日期、证件号、地址和手机号"),
        ScreenshotRedaction::allCategories);
    add(QStringLiteral("redactName"), tr("姓名"), tr("自动遮盖识别到的姓名"), Category::Name);
    add(QStringLiteral("redactIdentity"), tr("身份证"), tr("自动遮盖身份证号码"), Category::Identity);
    add(QStringLiteral("redactPassport"), tr("护照"), tr("自动遮盖识别到的护照号码"), Category::Passport);
    add(QStringLiteral("redactAddress"), tr("地址"), tr("自动遮盖识别到的地址"), Category::Address);
    add(QStringLiteral("redactPhone"), tr("手机号"), tr("自动遮盖中国大陆手机号"), Category::Phone);
    layout->addWidget(m_redactionButtons, 0, Qt::AlignLeft);

    m_redactionStatus = new QLabel(m_redactionOptions);
    m_redactionStatus->setObjectName(QStringLiteral("redactionStatus"));
    m_redactionStatus->setWordWrap(true);
    m_redactionStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
    layout->addWidget(m_redactionStatus);
    m_toolbar->setOptions(m_redactionOptions);
    m_redactionOptions->hide();

    m_redactionScan.setStartValue(0.0);
    m_redactionScan.setEndValue(1.0);
    m_redactionScan.setDuration(scanDuration);
    m_redactionScan.setLoopCount(-1);
    connect(&m_redactionScan, &QVariantAnimation::valueChanged, this, [this] {
        update(m_selection.toAlignedRect());
    });
    m_redactionMinimum.setSingleShot(true);
    m_redactionMinimum.setTimerType(Qt::PreciseTimer);
    m_redactionMinimum.setInterval(scanDuration);
    connect(&m_redactionMinimum, &QTimer::timeout, this, &SelectionOverlay::finishRedactionScanIfReady);
}

void SelectionOverlay::fitRedactionOptions(int available)
{
    if (!m_redactionMode) {
        return;
    }
    int buttonWidth = 1;
    for (auto *button : m_redactionCategories) {
        buttonWidth = qMax(buttonWidth, button->sizeHint().width());
    }
    constexpr int optionMargins = 18;
    const int columns = qBound(1, (available - optionMargins + categorySpacing) / (buttonWidth + categorySpacing),
                               int(m_redactionCategories.size()));
    if (columns == m_redactionColumns) {
        return;
    }
    m_redactionColumns = columns;
    for (int i = 0; i < m_redactionCategories.size(); ++i) {
        auto *button = m_redactionCategories.at(i);
        m_redactionButtonsLayout->removeWidget(button);
        m_redactionButtonsLayout->addWidget(button, i / columns, i % columns);
    }
    // 工具栏本次定位需要换行后的宽度，立即刷新嵌套容器的尺寸缓存。
    m_redactionButtons->updateGeometry();
    m_redactionOptions->updateGeometry();
}

void SelectionOverlay::setRedactionMode(bool enabled)
{
    if (enabled == m_redactionMode) {
        return;
    }
    m_redactionMode = enabled;
    m_selectedRedaction = -1;
    m_redactionDrag.reset();
    if (!enabled && !m_requestedRedactions) {
        m_redactionNotice.clear();
    }
    m_mosaicButton->setChecked(enabled);
    const auto role = enabled ? QPalette::Link : QPalette::WindowText;
    m_mosaicButton->setIcon(toolIcon(ToolGlyph::Mosaic, palette().color(role), SelectionToolbar::iconSize));
    auto *pointer = m_annotationButtons->button(int(AnnotationTool::None));
    pointer->setChecked(!enabled && m_annotationTool == AnnotationTool::None);
    pointer->setIcon(toolIcon(ToolGlyph::Pointer, palette().color(
        pointer->isChecked() ? QPalette::Link : QPalette::WindowText), SelectionToolbar::iconSize));
    finishRedactionScanIfReady();
    updateRedactionControls();
}

void SelectionOverlay::updateRedactionControls()
{
    const bool pending = bool(m_requestedRedactions);
    for (auto *button : m_captureActions) {
        button->setEnabled(!pending);
    }
    const bool hasMarks = hasVisibleRedactions();
    m_scrollButton->setEnabled(!pending && !hasMarks);
    m_scrollButton->setToolTip(hasMarks ? tr("删除选区内的打码后可使用长截图") : tr("长截图"));
    m_redactionButtons->setVisible(m_redactionMode);
    m_redactionStatus->setText(m_redactionNotice.isEmpty()
        ? tr("拖动框选马赛克。选中后可移动、拖四角缩放或按 Delete 删除。") : m_redactionNotice);
    m_redactionOptions->setVisible(m_redactionMode || pending || !m_redactionNotice.isEmpty());
    if (m_toolbar->isVisible()) {
        updateToolbar();
    }
    updateSelectionCursor();
    updateColorBubble();
    update();
}

void SelectionOverlay::requestRedaction(Categories categories)
{
    if (m_finished || m_dragging || m_redactionDrag || m_selection.isEmpty()) {
        return;
    }
    const QRect pixels = capturePixelRect(m_desktop.size(), size(), m_selection);
    if (pixels.isEmpty()) {
        return;
    }
    selectionChangedForRedaction();
    if (m_requestedRedactions) {
        m_requestedRedactions |= categories;
        return;
    }
    m_requestedRedactions = categories;
    m_recognitionRegion = pixels;
    m_redactionNotice = tr("正在识别，请稍候…");
    m_redactionScan.start();
    m_redactionMinimum.start();
    updateRedactionControls();
    if (m_detectedRedactions) {
        return;
    }
    const QImage image = captureRegion(m_desktop, size(), m_selection);
    const auto input = ScreenshotRedaction::prepare(image);
    const auto complete = [this, image, input](const QByteArray &data, const QByteArray &tableData,
                                              OfflineOcr::Error error) {
        if (error == OfflineOcr::Error::None) {
            m_detectedRedactions = ScreenshotRedaction::detect(data, image, input, tableData);
        }
        if (!m_detectedRedactions) {
            m_redactionFailure = error == OfflineOcr::Error::None
                ? tr("无法取得文字位置，可拖动手动打码。") : OfflineOcr::errorMessage(error);
        }
        finishRedactionScanIfReady();
    };
    m_redactionOcr.recognize(input.pixels, OfflineOcr::Output::CharacterBoxes,
                            [this, input, complete](const QByteArray &data, OfflineOcr::Error error) {
        if (error == OfflineOcr::Error::None && input.grid.isValid()) {
            // 稀疏模式保留分列的文字，连续模式补出孤立在窄列里的单字。
            m_redactionOcr.recognize(input.pixels, OfflineOcr::Output::TableBoxes,
                                    [complete, data](const QByteArray &tableData, OfflineOcr::Error tableError) {
                complete(data, tableError == OfflineOcr::Error::None ? tableData : QByteArray{}, OfflineOcr::Error::None);
            });
        } else {
            complete(data, {}, error);
        }
    });
}

void SelectionOverlay::finishRedactionScanIfReady()
{
    if (!m_requestedRedactions || m_redactionMinimum.isActive() || m_dragging || m_redactionDrag) {
        return;
    }
    if (!m_redactionFailure.isEmpty()) {
        m_redactionNotice = m_redactionFailure;
        stopRedactionScan();
        updateRedactionControls();
    } else if (m_detectedRedactions) {
        applyDetectedRedactions();
    }
}

void SelectionOverlay::stopRedactionScan()
{
    m_redactionOcr.cancel();
    m_redactionMinimum.stop();
    m_redactionScan.stop();
    m_requestedRedactions = {};
    m_redactionFailure.clear();
}

void SelectionOverlay::paintRedactionScan(QPainter &painter, const QRectF &selection) const
{
    if (!m_requestedRedactions || m_dragging) {
        return;
    }
    const qreal y = selection.top() + selection.height() * m_redactionScan.currentValue().toReal();
    const qreal tail = qMin(34.0, selection.height() / 2);
    QColor accent = palette().color(QPalette::Link);
    QLinearGradient fade(0, y - tail, 0, y);
    accent.setAlpha(0);
    fade.setColorAt(0, accent);
    accent.setAlpha(85);
    fade.setColorAt(1, accent);
    painter.fillRect(QRectF(selection.left(), y - tail, selection.width(), tail), fade);
    accent.setAlpha(240);
    painter.setPen(QPen(accent, 2));
    painter.drawLine(QPointF(selection.left(), y), QPointF(selection.right(), y));
}

void SelectionOverlay::applyDetectedRedactions()
{
    int count = 0;
    QList<RedactionMark> additions;
    for (const auto &match : *m_detectedRedactions) {
        if (!m_requestedRedactions.testFlag(match.category)) {
            continue;
        }
        const QRect pixels = match.pixels.translated(m_recognitionRegion.topLeft());
        const auto alreadyCovered = [pixels](const RedactionMark &mark) {
            return mark.pixels.contains(pixels);
        };
        if (std::none_of(m_redactions.cbegin(), m_redactions.cend(), alreadyCovered)
            && std::none_of(additions.cbegin(), additions.cend(), alreadyCovered)) {
            additions.append({pixels, ScreenshotRedaction::mosaic(m_desktop, pixels)});
        }
        ++count;
    }
    if (!additions.isEmpty()) {
        m_redactionUndo.append(m_redactions);
        m_redactions.append(std::move(additions));
    }
    stopRedactionScan();
    m_selectedRedaction = -1;
    m_redactionNotice = count == 0 ? tr("未找到所选信息，可拖动手动打码。")
        : tr("已遮盖 %1 处，请检查预览。").arg(count);
    updateRedactionControls();
}

void SelectionOverlay::selectionChangedForRedaction()
{
    if (!m_recognitionRegion.isEmpty()
        && m_recognitionRegion != capturePixelRect(m_desktop.size(), size(), m_selection)) {
        const bool interrupted = bool(m_requestedRedactions);
        stopRedactionScan();
        m_recognitionRegion = {};
        m_detectedRedactions.reset();
        m_redactionNotice = interrupted ? tr("选区已变更，请重新识别。") : QString();
    } else {
        finishRedactionScanIfReady();
    }
    updateRedactionControls();
}

void SelectionOverlay::clearRedactions()
{
    stopRedactionScan();
    m_recognitionRegion = {};
    m_detectedRedactions.reset();
    m_redactionNotice.clear();
    m_redactionUndo.clear();
    m_redactions.clear();
    m_redactionDrag.reset();
    m_selectedRedaction = -1;
}

QPointF SelectionOverlay::redactionPixelPosition(const QPointF &position) const
{
    return QPointF(position.x() * m_desktop.width() / width(), position.y() * m_desktop.height() / height());
}

QRectF SelectionOverlay::redactionLogicalRect(const QRect &pixels) const
{
    if (pixels.isEmpty()) {
        return {};
    }
    const qreal scaleX = qreal(width()) / m_desktop.width();
    const qreal scaleY = qreal(height()) / m_desktop.height();
    return QRectF(pixels.x() * scaleX, pixels.y() * scaleY, pixels.width() * scaleX, pixels.height() * scaleY);
}

QRect SelectionOverlay::visibleRedactionPixels(const QRect &pixels) const
{
    return pixels.intersected(capturePixelRect(m_desktop.size(), size(), m_selection));
}

Qt::Edges SelectionOverlay::redactionCornerAt(const QPointF &position) const
{
    if (m_selectedRedaction < 0) {
        return {};
    }
    const QRectF bounds = redactionLogicalRect(visibleRedactionPixels(m_redactions.at(m_selectedRedaction).pixels));
    if (bounds.isEmpty()) {
        return {};
    }
    constexpr qreal hitRadius = 9;
    const qreal hitX = qMin(hitRadius, bounds.width() / 3);
    const qreal hitY = qMin(hitRadius, bounds.height() / 3);
    for (const auto &corner : redactionCorners(bounds)) {
        const QPointF delta = position - corner.position;
        if (qAbs(delta.x()) <= hitX && qAbs(delta.y()) <= hitY) {
            return corner.edges;
        }
    }
    return {};
}

bool SelectionOverlay::beginRedaction(const QPointF &position)
{
    if (!m_redactionMode && m_annotationTool != AnnotationTool::None) {
        return false;
    }
    const auto corner = redactionCornerAt(position);
    if (!corner) {
        m_selectedRedaction = m_selection.contains(position) ? redactionAt(position) : -1;
    }
    if (m_selectedRedaction < 0 && (!m_redactionMode || selectionCursor(m_selection, position) != Qt::SizeAllCursor)) {
        return false;
    }
    auto &drag = m_redactionDrag.emplace();
    if (m_selectedRedaction >= 0) {
        drag.original = visibleRedactionPixels(m_redactions.at(m_selectedRedaction).pixels);
    }
    drag.edit.begin(QRectF(drag.original), redactionPixelPosition(position), corner);
    m_annotations.deselect();
    updateAnnotationOptions();
    updateSelectionCursor();
    updateColorBubble();
    update();
    return true;
}

void SelectionOverlay::updateRedactionDraft(const QPointF &position)
{
    auto &drag = *m_redactionDrag;
    const QRect limits = capturePixelRect(m_desktop.size(), size(), m_selection);
    const QRectF rectangle = drag.edit.rectangleAt(redactionPixelPosition(position), QRectF(limits));
    const bool creating = m_selectedRedaction < 0;
    // 新框覆盖触及的像素。已有框以原像素边界为准，来回拖动不会反复放大。
    const QRect pixels = (creating ? rectangle.toAlignedRect() : rectangle.toRect()).intersected(limits);
    if (pixels == drag.original || rectangle.isEmpty()) {
        drag.preview = {};
    } else if (pixels != drag.preview.pixels) {
        drag.preview = {pixels, ScreenshotRedaction::mosaic(m_desktop, pixels)};
    }
    update();
}

void SelectionOverlay::finishRedactionDraft(const QPointF &position)
{
    updateRedactionDraft(position);
    auto mark = std::move(m_redactionDrag->preview);
    m_redactionDrag.reset();
    if (!mark.pixels.isEmpty()) {
        m_redactionUndo.append(m_redactions);
        if (m_selectedRedaction >= 0) {
            m_redactions[m_selectedRedaction] = std::move(mark);
        } else {
            m_redactions.append(std::move(mark));
            m_selectedRedaction = m_redactions.size() - 1;
        }
        if (!m_requestedRedactions) {
            m_redactionNotice.clear();
        }
    }
    finishRedactionScanIfReady();
    updateRedactionControls();
}

qsizetype SelectionOverlay::redactionAt(const QPointF &position) const
{
    if (m_redactions.isEmpty()) {
        return -1;
    }
    const QPointF pixels = redactionPixelPosition(position);
    for (qsizetype i = m_redactions.size(); i > 0;) {
        const auto &mark = m_redactions.at(--i);
        if (QRectF(mark.pixels).contains(pixels)) {
            return i;
        }
    }
    return -1;
}

bool SelectionOverlay::hasVisibleRedactions() const
{
    const QRect selection = capturePixelRect(m_desktop.size(), size(), m_selection);
    return std::any_of(m_redactions.cbegin(), m_redactions.cend(), [selection](const RedactionMark &mark) {
        return mark.pixels.intersects(selection);
    });
}

bool SelectionOverlay::removeSelectedRedaction()
{
    if (m_selectedRedaction < 0) {
        return false;
    }
    m_redactionUndo.append(m_redactions);
    m_redactions.removeAt(m_selectedRedaction);
    m_selectedRedaction = -1;
    if (!m_requestedRedactions) {
        m_redactionNotice.clear();
    }
    updateRedactionControls();
    return true;
}

void SelectionOverlay::undoRedaction()
{
    if (m_finished || m_dragging || m_redactionDrag || m_redactionUndo.isEmpty()) {
        return;
    }
    m_redactions = m_redactionUndo.takeLast();
    m_selectedRedaction = -1;
    if (!m_requestedRedactions) {
        m_redactionNotice.clear();
    }
    updateRedactionControls();
}

void SelectionOverlay::paintRedactions(QPainter &painter, bool preview) const
{
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    const auto *draft = preview && m_redactionDrag && !m_redactionDrag->preview.pixels.isEmpty()
        ? &m_redactionDrag->preview : nullptr;
    for (qsizetype i = 0; i < m_redactions.size(); ++i) {
        if (!draft || i != m_selectedRedaction) {
            const auto &mark = m_redactions.at(i);
            painter.drawImage(QRectF(mark.pixels), mark.mosaic);
        }
    }
    if (draft) {
        painter.drawImage(QRectF(draft->pixels), draft->mosaic);
    }
    painter.restore();
}

void SelectionOverlay::paintRedactionSelection(QPainter &painter) const
{
    if (m_selectedRedaction < 0) {
        return;
    }
    const QRect pixels = m_redactionDrag && !m_redactionDrag->preview.pixels.isEmpty()
        ? m_redactionDrag->preview.pixels
        : visibleRedactionPixels(m_redactions.at(m_selectedRedaction).pixels);
    const QRectF bounds = redactionLogicalRect(pixels);
    if (bounds.isEmpty()) {
        return;
    }
    painter.save();
    const QColor outline = palette().color(QPalette::Link);
    painter.setPen(QPen(outline, 1, Qt::DashLine));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(bounds);

    const qreal radius = qBound(2.5, qMin(bounds.width(), bounds.height()) / 4, 5.0);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(palette().color(QPalette::Base), 1));
    painter.setBrush(outline);
    for (const auto &corner : redactionCorners(bounds)) {
        const QPointF center = corner.position;
        painter.drawPolygon(QPolygonF{center + QPointF(0, -radius), center + QPointF(radius, 0),
                                      center + QPointF(0, radius), center + QPointF(-radius, 0)});
    }
    painter.restore();
}
