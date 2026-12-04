#include "selection_overlay.h"
#include "annotation_options.h"
#include "capture_region.h"
#include "selection_size_editor.h"
#include "selection_toolbar.h"
#include "text_recognition_panel.h"
#include "output/image_clipboard.h"
#include "output/png_dialog.h"
#include "output/screenshot_directory.h"
#include "ui/resize_handles.h"
#include "ui/tool_icons.h"

#include <QApplication>
#include <QButtonGroup>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QPointer>
#include <QScreen>
#include <QShortcut>
#include <QTextLayout>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWindow>
#include <QtMath>

#include <utility>

namespace {
constexpr int toolHintGap = 6;
constexpr int toolHintHorizontalInset = 18;
constexpr int toolHintVerticalInset = 10;
constexpr int folderHintLines = 3;

QString wrapFolderHint(const QString &path, const QFont &font, int width)
{
    const QFontMetrics metrics(font);
    if (metrics.horizontalAdvance(path) <= width) {
        return path;
    }
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAnywhere);
    QTextLayout layout(path, font);
    layout.setTextOption(option);
    layout.beginLayout();
    auto line = layout.createLine();
    line.setLineWidth(width);
    const auto split = line.textLength();
    layout.endLayout();
    return path.left(split) + u'\n' + metrics.elidedText(path.mid(split), Qt::ElideMiddle, width);
}

ToolGlyph annotationGlyph(AnnotationTool tool)
{
    switch (tool) {
    case AnnotationTool::Rectangle: return ToolGlyph::Rectangle;
    case AnnotationTool::Ellipse: return ToolGlyph::Ellipse;
    case AnnotationTool::Line: return ToolGlyph::Line;
    case AnnotationTool::Arrow: return ToolGlyph::Arrow;
    case AnnotationTool::Text: return ToolGlyph::Text;
    case AnnotationTool::None: return ToolGlyph::Pointer;
    }
    return ToolGlyph::Pointer;
}

QPushButton *selectionButton(SelectionToolbar *toolbar, const QString &name, ToolGlyph glyph,
                             const QColor &color, const QString &label, const QString &hint)
{
    auto *button = new QPushButton(toolIcon(glyph, color, SelectionToolbar::iconSize), QString(), toolbar);
    button->setObjectName(name);
    button->setAccessibleName(label);
    button->setToolTip(hint);
    button->setCursor(Qt::PointingHandCursor);
    return button;
}
}

SelectionOverlay::SelectionOverlay(QScreen *screen, QImage desktop, QList<QRectF> windowTargets)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      m_desktop(std::move(desktop)),
      m_toolbar(new SelectionToolbar(this)),
      m_toolHint(new QLabel(this)),
      m_sizeEditor(new SelectionSizeEditor(this)),
      m_colorBubble(new ColorBubble(this)),
      m_annotationButtons(new QButtonGroup(this)),
      m_options(new AnnotationOptions(m_toolbar)),
      m_textEditor(new QLineEdit(this)),
      m_recognition(new TextRecognitionPanel(this)),
      m_annotations(font()),
      m_windowTargets(std::move(windowTargets))
{
    setWindowTitle(tr("框选截图"));
    setCursor(Qt::CrossCursor);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);

    m_toolHint->setObjectName(QStringLiteral("selectionToolHint"));
    m_toolHint->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_toolHint->setAlignment(Qt::AlignCenter);
    m_toolHint->setTextFormat(Qt::PlainText);
    m_toolHint->setStyleSheet(QStringLiteral(R"(
        QLabel { color: palette(window-text); background: palette(alternate-base); border: 1px solid palette(mid);
                 border-radius: 6px; padding: 4px 8px; }
    )"));
    m_toolHint->hide();
    m_toolbar->setOptions(m_options);
    setupRedactionOptions();
    m_annotationButtons->setExclusive(false);
    const QColor toolColor = palette().color(QPalette::WindowText);
    const bool light = palette().color(QPalette::Window).lightness() > 128;
    const auto addAnnotation = [this, toolColor](AnnotationTool tool, const QString &name, const QString &label) {
        auto *button = selectionButton(m_toolbar, name, annotationGlyph(tool), toolColor, label, label);
        button->setCheckable(true);
        m_annotationButtons->addButton(button, static_cast<int>(tool));
        m_toolbar->addButton(button);
        return button;
    };
    addAnnotation(AnnotationTool::None, QStringLiteral("pointerAnnotation"), tr("选择、移动或缩放标注"));
    addAnnotation(AnnotationTool::Text, QStringLiteral("textAnnotation"), tr("添加文字"));
    addAnnotation(AnnotationTool::Rectangle, QStringLiteral("rectangleAnnotation"), tr("绘制矩形"));
    addAnnotation(AnnotationTool::Ellipse, QStringLiteral("ellipseAnnotation"), tr("绘制椭圆（按住 Shift 绘制正圆）"));
    addAnnotation(AnnotationTool::Line, QStringLiteral("lineAnnotation"), tr("绘制线条"));
    m_mosaicButton = selectionButton(m_toolbar, QStringLiteral("mosaicSelection"), ToolGlyph::Mosaic,
                                     toolColor, tr("马赛克"), tr("马赛克与自动打码"));
    m_mosaicButton->setCheckable(true);
    m_toolbar->addButton(m_mosaicButton);
    addAnnotation(AnnotationTool::Arrow, QStringLiteral("arrowAnnotation"), tr("绘制箭头"))
        ->setToolTip(tr("绘制箭头（先点尾部，再点尖端）"));
    m_toolbar->addSeparator();
    auto *extract = selectionButton(m_toolbar, QStringLiteral("extractSelectionText"), ToolGlyph::ExtractText,
                                    toolColor, tr("提取文字"), tr("提取文字"));
    m_scrollButton = selectionButton(m_toolbar, QStringLiteral("scrollSelection"), ToolGlyph::ScrollCapture,
                                     toolColor, tr("长截图"), tr("长截图"));
    auto *cancel = selectionButton(m_toolbar, QStringLiteral("cancelSelection"), ToolGlyph::Cancel,
                                   QColor(light ? "#b31f36" : "#ff8b90"), tr("取消截图"), tr("取消截图（Esc）"));
    auto *confirm = selectionButton(m_toolbar, QStringLiteral("confirmSelection"), ToolGlyph::Confirm,
                                    QColor(light ? "#147344" : "#79e5ad"), tr("确认并复制截图"), tr("确认并复制截图（Enter）"));
    auto *pin = selectionButton(m_toolbar, QStringLiteral("pinSelection"), ToolGlyph::Pin,
                                toolColor, tr("贴到桌面"), tr("贴到桌面（P）"));
    auto *download = selectionButton(m_toolbar, QStringLiteral("downloadSelection"), ToolGlyph::Save,
                                     toolColor, tr("下载 PNG"), tr("下载 PNG（Ctrl+S）"));
    m_saveToDirectoryButton = selectionButton(m_toolbar, QStringLiteral("saveSelectionToDirectory"),
                                             ToolGlyph::FolderSave, toolColor,
                                             tr("存储到指定目录"), tr("存储到指定目录"));
    m_captureActions = {extract, pin, download, m_saveToDirectoryButton, confirm};
    m_toolbar->addButton(extract);
    m_toolbar->addButton(m_scrollButton);
    m_toolbar->addAdjacentButtons({pin, download, m_saveToDirectoryButton});
    m_toolbar->addButton(cancel);
    m_toolbar->addButton(confirm);
    m_toolbar->adjustSize();
    m_toolbar->hide();

    m_textEditor->setObjectName(QStringLiteral("annotationText"));
    m_textEditor->setPlaceholderText(tr("输入文字，按 Enter 添加"));
    m_textEditor->setAccessibleName(tr("截图标注文字"));
    m_textEditor->setStyleSheet(QStringLiteral(R"(
        QLineEdit { color: palette(text); background: palette(base); border: 1px solid palette(link);
                    border-radius: 5px; padding: 3px 6px; }
    )"));
    m_textEditor->hide();
    connect(m_textEditor, &QLineEdit::returnPressed, this, &SelectionOverlay::commitText);
    connect(m_sizeEditor, &SelectionSizeEditor::resizeRequested, this, &SelectionOverlay::resizeSelection);
    connect(m_annotationButtons, &QButtonGroup::idClicked, this, [this](int id) {
        const auto clicked = static_cast<AnnotationTool>(id);
        setAnnotationTool(clicked == m_annotationTool ? AnnotationTool::None : clicked);
        setFocus(Qt::OtherFocusReason);
    });
    connect(m_mosaicButton, &QPushButton::clicked, this, [this](bool checked) {
        if (checked) {
            m_annotations.deselect();
            setAnnotationTool(AnnotationTool::None);
        }
        setRedactionMode(checked);
        setFocus(Qt::OtherFocusReason);
    });
    connect(extract, &QPushButton::clicked, this, &SelectionOverlay::recognizeSelection);
    connect(m_scrollButton, &QPushButton::clicked, this, &SelectionOverlay::startScrollCapture);
    connect(m_options, &AnnotationOptions::styleChanged, this, [this] {
        if (m_annotations.selectedTool() != AnnotationTool::None) {
            m_annotations.setSelectedStyle(m_options->style());
        } else {
            m_toolStyles[size_t(m_annotationTool)] = m_options->style();
        }
        if (qobject_cast<QPushButton *>(focusWidget())) {
            setFocus(Qt::OtherFocusReason);
        }
        update();
    });
    connect(m_recognition, &TextRecognitionPanel::dismissed, this, [this] {
        m_pointer = mapFromGlobal(QCursor::pos());
        setFocus(Qt::OtherFocusReason);
        updateToolbar();
        updateColorBubble();
        update();
    });
    connect(cancel, &QPushButton::clicked, this, &SelectionOverlay::cancelSelection);
    connect(pin, &QPushButton::clicked, this, [this] { finishSelection(true); });
    connect(download, &QPushButton::clicked, this, &SelectionOverlay::downloadSelection);
    connect(m_saveToDirectoryButton, &QPushButton::clicked, this, &SelectionOverlay::saveSelectionToDirectory);
    connect(confirm, &QPushButton::clicked, this, [this] { finishSelection(false); });
    connect(screen, &QScreen::geometryChanged, this, &SelectionOverlay::cancelSelection);

    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this] { cancelSelection(); });
    auto *deleteShortcut = new QShortcut(QKeySequence(Qt::Key_Delete), this, this, &SelectionOverlay::removeAnnotation);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    deleteShortcut->setAutoRepeat(false);
    auto *undoShortcut = new QShortcut(QKeySequence::Undo, this, this, &SelectionOverlay::undoRedaction);
    undoShortcut->setContext(Qt::WidgetShortcut);
    undoShortcut->setAutoRepeat(false);
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto *confirmShortcut = new QShortcut(QKeySequence(key), this, [this] { finishSelection(false); });
        confirmShortcut->setContext(Qt::WidgetShortcut);
    }
    auto *pinShortcut = new QShortcut(QKeySequence(Qt::Key_P), this, [this] { finishSelection(true); });
    pinShortcut->setContext(Qt::WidgetShortcut);
    new QShortcut(QKeySequence::Save, this, this, &SelectionOverlay::downloadSelection);
    auto *colorShortcut = new QShortcut(QKeySequence(Qt::Key_C), this, this, &SelectionOverlay::copyColor);
    colorShortcut->setAutoRepeat(false);
    colorShortcut->setContext(Qt::WidgetShortcut);
    auto *formatShortcut = new QShortcut(QKeySequence(Qt::Key_Tab), this, this, &SelectionOverlay::cycleColorFormat);
    formatShortcut->setAutoRepeat(false);
    formatShortcut->setContext(Qt::WidgetShortcut);

    winId();
    windowHandle()->setScreen(screen);
    setGeometry(screen->geometry());
    setAnnotationTool(AnnotationTool::None);
    qApp->installEventFilter(this);
}

void SelectionOverlay::clearSelection()
{
    m_selection = {};
    m_clickTarget = {};
    m_dragging = false;
    m_textEditor->hide();
    m_textEditor->clear();
    m_annotations.clear();
    clearRedactions();
    setAnnotationTool(AnnotationTool::None);
    updateRedactionControls();
    m_recognition->dismiss();
    m_toolbar->hide();
    updateSelectionCursor();
    updateColorBubble();
    update();
}

bool SelectionOverlay::eventFilter(QObject *object, QEvent *event)
{
    const auto type = event->type();
    if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick
        || type == QEvent::MouseButtonRelease || type == QEvent::ContextMenu) {
        const auto *widget = qobject_cast<QWidget *>(object);
        if (widget && widget->window() == this) {
            if (type == QEvent::ContextMenu) {
                return static_cast<QContextMenuEvent *>(event)->reason() == QContextMenuEvent::Mouse;
            }
            if (static_cast<QMouseEvent *>(event)->button() == Qt::RightButton) {
                event->accept();
                // 等右键释放再撤下遮罩，避免后半段点击落到下方窗口。
                if (type == QEvent::MouseButtonRelease) {
                    cancelSelection();
                }
                return true;
            }
        }
    }

    if (object == m_toolbar && (event->type() == QEvent::Hide || event->type() == QEvent::Leave)) {
        m_hoveredTool = nullptr;
        m_toolbar->clearHover();
        m_toolHint->hide();
        if (event->type() == QEvent::Hide) {
            m_sizeEditor->hide();
        }
    } else if (auto *button = qobject_cast<QPushButton *>(object); button && button->parentWidget() == m_toolbar) {
        if (event->type() == QEvent::ToolTip) {
            return true;
        }
        if (event->type() == QEvent::Enter && button->isVisible()) {
            m_hoveredTool = button;
            m_toolbar->hover(button);
            updateToolHint();
        } else if (m_hoveredTool == button && (event->type() == QEvent::Leave || event->type() == QEvent::Hide)) {
            m_hoveredTool = nullptr;
            m_toolbar->hover(nullptr);
            m_toolHint->hide();
        }
    }
    return QWidget::eventFilter(object, event);
}

void SelectionOverlay::updateToolHint()
{
    if (!m_hoveredTool || !m_toolbar->isVisible()) {
        return;
    }
    const bool directoryHint = m_hoveredTool == m_saveToDirectoryButton;
    const int maxWidth = qMax(1, width() - 2 * toolHintGap);
    QString text = m_hoveredTool->toolTip();
    QString detail;
    if (directoryHint) {
        const auto directory = ScreenshotDirectory::configured();
        detail = directory.isEmpty() ? tr("首次使用时选择目录") : QDir::toNativeSeparators(directory);
        text += u'\n' + wrapFolderHint(detail, m_toolHint->font(), qMax(1, maxWidth - toolHintHorizontalInset));
    }
    m_toolHint->setText(text);
    m_toolHint->setAccessibleDescription(detail);
    m_toolHint->setMaximumWidth(maxWidth);
    m_toolHint->adjustSize();
    const QRect bar = m_toolbar->geometry();
    const int centerX = m_hoveredTool->mapTo(this, m_hoveredTool->rect().center()).x();
    const int maxX = qMax(toolHintGap, width() - m_toolHint->width() - toolHintGap);
    const int x = qBound(toolHintGap, centerX - m_toolHint->width() / 2, maxX);
    const int above = bar.top() - toolHintGap - m_toolHint->height();
    const int below = bar.bottom() + toolHintGap + 1;
    const int maxY = height() - m_toolHint->height() - toolHintGap;
    const int y = (directoryHint && below <= maxY) || above < toolHintGap ? below : above;
    if (y > maxY) {
        m_toolHint->hide();
        return;
    }
    m_colorBubble->hide();
    m_toolHint->move(x, y);
    m_toolHint->show();
    m_toolHint->raise();
}

void SelectionOverlay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.drawImage(QRectF(rect()), m_desktop);

    const QRectF hovered = !m_dragging && m_selection.isEmpty() ? hoveredWindow() : QRectF();
    const QRectF selection = m_dragging ? draggedSelection() : m_selection;
    const QRectF lit = selection.isEmpty() ? hovered : selection;
    QPainterPath shade;
    shade.addRect(QRectF(rect()));
    if (!lit.isEmpty()) {
        shade.addRect(lit);
    }
    painter.fillPath(shade, QColor(13, 13, 15, 166));

    if (!selection.isEmpty()) {
        painter.save();
        painter.setClipRect(selection);
        m_annotations.paint(painter);
        if (!m_redactions.isEmpty() || m_redactionDrag) {
            painter.save();
            painter.scale(qreal(width()) / m_desktop.width(), qreal(height()) / m_desktop.height());
            paintRedactions(painter, true);
            painter.restore();
        }
        painter.save();
        paintRedactionScan(painter, selection);
        painter.restore();
        m_annotations.paintSelection(painter);
        painter.restore();
        drawSelectionFrame(painter, selection);
        paintRedactionSelection(painter);
    } else if (!hovered.isEmpty()) {
        painter.setPen(QPen(palette().color(QPalette::Link), ResizeHandles::frameWidth));
        painter.drawRect(hovered.adjusted(1, 1, -1, -1));
    }
    if (!m_sizeEditor->isVisible()) {
        drawHint(painter, selection);
    }

    if (m_toolbar->isVisible()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QPainterPath frosted;
        frosted.addRoundedRect(QRectF(m_toolbar->geometry()), SelectionToolbar::cornerRadius,
                               SelectionToolbar::cornerRadius);
        painter.setClipPath(frosted);
        painter.drawImage(QRectF(m_toolbar->geometry()), m_toolbarBackdrop);
    }
}

void SelectionOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    m_pointer = mapFromGlobal(QCursor::pos());
    updateSelectionCursor();
    update();
    updateColorBubble();
}

void SelectionOverlay::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    m_pointer = event->position();
    if (!m_dragging) {
        updateSelectionCursor();
        update();
    }
    updateColorBubble();
}

void SelectionOverlay::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (!m_dragging) {
        m_pointer = QPointF(-1, -1);
        updateSelectionCursor();
        update();
    }
    m_colorBubble->hide();
}

void SelectionOverlay::updateSelectionCursor()
{
    auto shape = selectionCursor(m_selection, m_pointer);
    const auto redactionCorner = redactionCornerAt(m_pointer);
    if (redactionCorner) {
        const bool backslash = redactionCorner.testFlag(Qt::TopEdge) == redactionCorner.testFlag(Qt::LeftEdge);
        shape = backslash ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
    } else if (m_selection.contains(m_pointer)) {
        const bool movingRedaction = (m_redactionMode || m_annotationTool == AnnotationTool::None)
            && redactionAt(m_pointer) >= 0;
        if (m_redactionMode) {
            shape = movingRedaction ? Qt::SizeAllCursor : shape == Qt::SizeAllCursor ? Qt::CrossCursor : shape;
        } else {
            const auto annotationCursor = m_annotations.editCursor(m_pointer, m_annotationTool);
            if (movingRedaction) {
                shape = Qt::SizeAllCursor;
            } else if (annotationCursor != Qt::ArrowCursor) {
                shape = annotationCursor;
            } else if (shape == Qt::SizeAllCursor && m_annotationTool != AnnotationTool::None) {
                shape = m_annotationTool == AnnotationTool::Text ? Qt::IBeamCursor : Qt::CrossCursor;
            }
        }
    }
    if (shape != cursor().shape()) {
        setCursor(shape);
        update();
    }
}

void SelectionOverlay::drawSelectionFrame(QPainter &painter, const QRectF &selection) const
{
    const QColor outline(m_dragging || cursor().shape() != Qt::CrossCursor ? "#8bb9ff" : "#e0e1e6");
    painter.setPen(QPen(outline, ResizeHandles::frameWidth));
    painter.drawRect(selection.adjusted(0.5, 0.5, -0.5, -0.5));
    if (m_dragging || selection.width() < 24 || selection.height() < 24) {
        return;
    }

    const qreal middleX = selection.center().x();
    const qreal middleY = selection.center().y();
    for (const QPointF &corner : {selection.topLeft(), selection.topRight(),
                                  selection.bottomLeft(), selection.bottomRight()}) {
        ResizeHandles::paint(painter, corner, outline);
    }
    constexpr qreal middleHandleSpace = 5 * ResizeHandles::radius;
    if (selection.width() >= middleHandleSpace) {
        ResizeHandles::paint(painter, {middleX, selection.top()}, outline);
        ResizeHandles::paint(painter, {middleX, selection.bottom()}, outline);
    }
    if (selection.height() >= middleHandleSpace) {
        ResizeHandles::paint(painter, {selection.left(), middleY}, outline);
        ResizeHandles::paint(painter, {selection.right(), middleY}, outline);
    }
}

void SelectionOverlay::drawHint(QPainter &painter, const QRectF &selection) const
{
    const QRect pixels = capturePixelRect(m_desktop.size(), size(), selection);
    const bool centered = pixels.isEmpty();
    const QString text = centered ? tr("点击选择窗口，或拖动框选区域   ·   Esc 取消")
        : tr("%1 × %2 px").arg(pixels.width()).arg(pixels.height());
    QFont hintFont = font();
    hintFont.setPixelSize(13);
    hintFont.setWeight(QFont::DemiBold);
    painter.setFont(hintFont);

    const int hintWidth = painter.fontMetrics().horizontalAdvance(text) + 24;
    const int x = centered ? qMax(4, (width() - hintWidth) / 2)
        : qBound(6, qFloor(selection.left()), qMax(6, width() - hintWidth - 6));
    const int selectionTop = qFloor(selection.top());
    const int y = centered ? 24 : (selectionTop >= 36 ? selectionTop - 34 : selectionTop + 6);
    const QRectF hint(x, y, hintWidth, 28);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(palette().color(QPalette::Mid));
    painter.setBrush(palette().alternateBase());
    painter.drawRoundedRect(hint, 7, 7);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawText(hint, Qt::AlignCenter, text);
}

void SelectionOverlay::mousePressEvent(QMouseEvent *event)
{
    if (m_finished) {
        return;
    }
    if (event->button() == Qt::LeftButton) {
        if (m_recognition->isVisible()) {
            return;
        }
        commitText();
        setFocus(Qt::MouseFocusReason);
        m_pointer = event->position();
        if (beginRedaction(m_pointer)) {
            return;
        }
        if (m_annotationTool == AnnotationTool::Arrow && m_annotations.drawing()) {
            finishAnnotation(event);
            return;
        }
        const bool hadSelection = m_annotations.selectedTool() != AnnotationTool::None;
        if (!m_redactionMode && m_selection.contains(m_pointer) && m_annotations.beginEdit(m_pointer, m_annotationTool)) {
            updateAnnotationOptions();
            updateSelectionCursor();
            updateColorBubble();
            update();
            return;
        }
        if (m_annotationTool != AnnotationTool::None
            && selectionCursor(m_selection, m_pointer) == Qt::SizeAllCursor) {
            if (hadSelection) {
                updateAnnotationOptions();
            }
            if (m_annotationTool == AnnotationTool::Text) {
                startText(m_pointer);
            } else {
                m_annotationOrigin = m_pointer;
                m_annotations.begin(m_annotationTool, m_pointer, m_toolStyles[size_t(m_annotationTool)]);
            }
            updateColorBubble();
            return;
        }
        m_annotations.deselect();
        updateAnnotationOptions();
        m_clickTarget = m_selection.isEmpty() ? hoveredWindow() : QRectF();
        m_dragOrigin = m_pointer;
        m_edit.begin(m_selection, m_pointer);
        updateSelectionCursor();
        m_dragging = true;
        m_toolbar->hide();
        updateColorBubble();
        update();
    }
}

void SelectionOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QRectF previousWindow = m_selection.isEmpty() && !m_dragging ? hoveredWindow() : QRectF();
    m_pointer = event->position();
    updateColorBubble();
    if (m_redactionDrag) {
        updateRedactionDraft(m_pointer);
    } else if (m_annotations.editing()) {
        m_annotations.edit(m_pointer, m_selection, event->modifiers().testFlag(Qt::ShiftModifier));
        update();
    } else if (m_annotations.drawing()) {
        m_annotations.move(annotationEnd(event));
        update();
    } else if (m_dragging) {
        if ((m_pointer - m_dragOrigin).manhattanLength() >= QApplication::startDragDistance()) {
            m_clickTarget = {};
        }
        update();
    } else {
        updateSelectionCursor();
        if (m_selection.isEmpty() && hoveredWindow() != previousWindow) {
            update();
        }
    }
}

void SelectionOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    m_pointer = event->position();
    if (m_redactionDrag) {
        finishRedactionDraft(m_pointer);
        return;
    }
    if (m_annotations.editing()) {
        m_annotations.edit(m_pointer, m_selection, event->modifiers().testFlag(Qt::ShiftModifier));
        m_annotations.finishEdit();
        updateAnnotationOptions();
        updateSelectionCursor();
        updateColorBubble();
        update();
        return;
    }
    if (m_annotations.drawing()) {
        if (m_annotationTool != AnnotationTool::Arrow
            || (m_pointer - m_annotationOrigin).manhattanLength() >= QApplication::startDragDistance()) {
            finishAnnotation(event);
        }
        return;
    }
    if (!m_dragging) {
        return;
    }
    const QRectF selection = draggedSelection();
    m_dragging = false;
    m_clickTarget = {};
    if (!selection.isEmpty()) {
        m_selection = selection;
        if (m_edit.createsSelection()) {
            m_annotations.clear();
            clearRedactions();
            setAnnotationTool(AnnotationTool::None);
        }
        emit selectionReady();
    }
    selectionChangedForRedaction();
    if (!m_selection.isEmpty()) {
        updateToolbar();
    }
    updateSelectionCursor();
    updateColorBubble();
    update();
}

QRectF SelectionOverlay::hoveredWindow() const
{
    for (const QRectF &target : m_windowTargets) {
        if (target.contains(m_pointer)) {
            return target;
        }
    }
    return {};
}

QRectF SelectionOverlay::draggedSelection() const
{
    if (!m_clickTarget.isEmpty()
        && (m_pointer - m_dragOrigin).manhattanLength() < QApplication::startDragDistance()) {
        return m_clickTarget;
    }
    return m_edit.rectangleAt(m_pointer, QRectF(rect()));
}

void SelectionOverlay::updateToolbar()
{
    if (m_selection.isEmpty()) {
        return;
    }
    constexpr int gap = 8;
    m_toolbar->fitWidth(width() - 2 * gap);
    fitRedactionOptions(width() - 2 * gap);
    m_toolbar->layout()->activate();
    m_toolbar->adjustSize();
    const int toolbarWidth = m_toolbar->width();
    const int toolbarHeight = m_toolbar->height();
    const int x = qBound(gap, qFloor(m_selection.right()) - toolbarWidth,
                         qMax(gap, width() - toolbarWidth - gap));
    const int hintRoom = folderHintLines * m_toolHint->fontMetrics().lineSpacing()
        + 2 * toolHintGap + toolHintVerticalInset;
    const int maxY = qMax(gap, height() - toolbarHeight - hintRoom);
    int y = qCeil(m_selection.bottom()) + gap;
    if (y > maxY) {
        const int above = qFloor(m_selection.top()) - toolbarHeight - gap;
        y = above >= gap ? qMin(above, maxY) : maxY;
    }
    m_toolbar->move(x, qMax(gap, y));
    const QImage area = captureRegion(m_desktop, size(), QRectF(m_toolbar->geometry()));
    m_toolbarBackdrop = area.scaled(qMax(1, toolbarWidth / 6), qMax(1, toolbarHeight / 6),
                                    Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    m_toolbar->show();
    m_toolbar->raise();
    updateSizeEditor();
    updateToolHint();
}

void SelectionOverlay::updateSizeEditor()
{
    const QRect pixels = capturePixelRect(m_desktop.size(), size(), m_selection);
    if (pixels.isEmpty()) {
        m_sizeEditor->hide();
        return;
    }
    m_sizeEditor->setDimensions(pixels.size(), m_desktop.size());
    m_sizeEditor->adjustSize();
    constexpr int gap = 6;
    const int editorHeight = m_sizeEditor->height();
    const int maxX = qMax(gap, width() - m_sizeEditor->width() - gap);
    const int maxY = qMax(gap, height() - editorHeight - gap);
    const int top = qFloor(m_selection.top());
    const int above = top - editorHeight - gap;
    QRect placement(QPoint(qBound(gap, qFloor(m_selection.left()), maxX),
                           qBound(gap, above >= gap ? above : top + gap, maxY)), m_sizeEditor->size());
    const QRect toolbar = m_toolbar->geometry();
    if (placement.intersects(toolbar)) {
        const int beforeToolbar = toolbar.top() - editorHeight - gap;
        placement.moveTop(qBound(gap, beforeToolbar >= gap ? beforeToolbar : toolbar.bottom() + gap + 1, maxY));
    }
    m_sizeEditor->move(placement.topLeft());
    m_sizeEditor->show();
    m_sizeEditor->raise();
}

void SelectionOverlay::resizeSelection(const QSize &pixels)
{
    const QRect current = capturePixelRect(m_desktop.size(), size(), m_selection);
    if (m_finished || !m_toolbar->isVisible() || current.isEmpty() || current.size() == pixels) {
        return;
    }

    const int x = qMin(current.x(), m_desktop.width() - pixels.width());
    const int y = qMin(current.y(), m_desktop.height() - pixels.height());
    const qreal scaleX = qreal(width()) / m_desktop.width();
    const qreal scaleY = qreal(height()) / m_desktop.height();
    // 反算逻辑坐标时让边缘略微向内，避免浮点误差使裁剪时多出一像素。
    constexpr qreal inset = 0.001;
    m_selection = QRectF(QPointF((x + inset) * scaleX, (y + inset) * scaleY),
                         QPointF((x + pixels.width() - inset) * scaleX,
                                 (y + pixels.height() - inset) * scaleY));
    m_annotations.cancelDrawing();
    selectionChangedForRedaction();
    updateSelectionCursor();
    updateColorBubble();
    update();
}

QImage SelectionOverlay::renderSelection()
{
    if (m_finished || m_dragging || m_annotations.editing() || m_selection.isEmpty()
        || m_redactionDrag || m_requestedRedactions
        || (m_annotations.drawing() && m_annotationTool != AnnotationTool::Arrow)) {
        return {};
    }
    m_annotations.cancelDrawing();
    commitText();
    QImage crop = captureRegion(m_desktop, size(), m_selection);
    if (!crop.isNull() && (!m_annotations.isEmpty() || hasVisibleRedactions())) {
        const QRect pixels = capturePixelRect(m_desktop.size(), size(), m_selection);
        crop = crop.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&crop);
        painter.translate(-pixels.x(), -pixels.y());
        painter.save();
        painter.scale(qreal(m_desktop.width()) / width(), qreal(m_desktop.height()) / height());
        painter.setClipRect(m_selection);
        m_annotations.paint(painter);
        painter.restore();
        paintRedactions(painter, false);
    }
    return crop;
}

void SelectionOverlay::finishSelection(bool pin)
{
    const QImage crop = renderSelection();
    if (crop.isNull()) {
        return;
    }
    m_finished = true;
    if (pin) {
        emit pinned(crop, m_selection.toAlignedRect().translated(geometry().topLeft()));
    } else {
        copyImageToClipboard(crop);
        emit captured(crop);
    }
}

void SelectionOverlay::downloadSelection()
{
    const QImage crop = renderSelection();
    if (crop.isNull()) {
        return;
    }
    const QPointer<SelectionOverlay> overlay(this);
    const auto saved = savePngWithDialog(this, crop);
    if (!overlay || m_finished) {
        return;
    }
    setFocus(Qt::OtherFocusReason);
    const QString message = saved.path.isEmpty() ? saved.error : tr("已下载 %1").arg(QFileInfo(saved.path).fileName());
    if (!message.isEmpty()) {
        QToolTip::showText(m_toolbar->mapToGlobal(m_toolbar->rect().bottomRight()), message, this);
    }
}

void SelectionOverlay::setAnnotationTool(AnnotationTool tool)
{
    commitText();
    m_annotations.cancelDrawing();
    setRedactionMode(false);
    m_annotationTool = tool;
    if (tool != AnnotationTool::None) {
        m_annotations.deselect();
        m_selectedRedaction = -1;
    }
    for (auto *button : m_annotationButtons->buttons()) {
        const auto kind = static_cast<AnnotationTool>(m_annotationButtons->id(button));
        button->setChecked(kind == tool);
        const auto role = kind == tool ? QPalette::Link : QPalette::WindowText;
        button->setIcon(toolIcon(annotationGlyph(kind), palette().color(role), SelectionToolbar::iconSize));
    }
    updateAnnotationOptions();
    updateSelectionCursor();
    update();
}

void SelectionOverlay::finishAnnotation(const QMouseEvent *event)
{
    m_annotations.finish(annotationEnd(event));
    updateSelectionCursor();
    updateColorBubble();
    update();
}

void SelectionOverlay::updateAnnotationOptions()
{
    const auto selected = m_annotations.selectedTool();
    if (selected != AnnotationTool::None) {
        m_options->showStyle(selected, m_annotations.selectedStyle());
    } else {
        m_options->showStyle(m_annotationTool, m_toolStyles[size_t(m_annotationTool)]);
    }
    if (m_toolbar->isVisible()) {
        updateToolbar();
        updateColorBubble();
    }
}

void SelectionOverlay::removeAnnotation()
{
    if (m_finished || m_dragging || m_redactionDrag || removeSelectedRedaction() || !m_annotations.removeSelected()) {
        return;
    }
    updateAnnotationOptions();
    updateSelectionCursor();
    update();
}

void SelectionOverlay::startText(const QPointF &position)
{
    m_textOrigin = position;
    const int editorWidth = qMin(252, width());
    const int editorHeight = qMin(m_textEditor->sizeHint().height(), height());
    m_textEditor->setGeometry(qBound(0, qRound(position.x()), width() - editorWidth),
                              qBound(0, qRound(position.y()), height() - editorHeight),
                              editorWidth, editorHeight);
    m_textEditor->show();
    m_textEditor->raise();
    m_textEditor->setFocus(Qt::OtherFocusReason);
}

void SelectionOverlay::commitText()
{
    if (!m_textEditor->isVisible()) {
        return;
    }
    m_annotations.addText(m_textOrigin, m_textEditor->text(), m_toolStyles[size_t(AnnotationTool::Text)]);
    m_textEditor->hide();
    m_textEditor->clear();
    setFocus(Qt::OtherFocusReason);
    updateColorBubble();
    update();
}

void SelectionOverlay::recognizeSelection()
{
    commitText();
    m_annotations.cancelDrawing();
    const QImage image = hasVisibleRedactions() ? renderSelection() : captureRegion(m_desktop, size(), m_selection);
    if (image.isNull() || m_requestedRedactions) {
        return;
    }
    m_recognition->recognize(image);
    if (m_recognition->isVisible()) {
        m_toolbar->hide();
        updateColorBubble();
        update();
    }
}

void SelectionOverlay::startScrollCapture()
{
    if (m_finished || m_selection.isEmpty() || m_dragging || m_annotations.editing()
        || m_redactionDrag || m_requestedRedactions || hasVisibleRedactions()
        || (m_annotations.drawing() && m_annotationTool != AnnotationTool::Arrow)) {
        return;
    }
    m_finished = true;
    emit scrollRequested(m_selection.toAlignedRect().translated(geometry().topLeft()));
}

QPointF SelectionOverlay::annotationEnd(const QMouseEvent *event) const
{
    const QPointF position = event->position();
    const QPointF end(qBound(m_selection.left(), position.x(), m_selection.right()),
                      qBound(m_selection.top(), position.y(), m_selection.bottom()));
    if (m_annotationTool != AnnotationTool::Ellipse || !event->modifiers().testFlag(Qt::ShiftModifier)) {
        return end;
    }
    const QPointF delta = end - m_annotationOrigin;
    const qreal side = qMin(qAbs(delta.x()), qAbs(delta.y()));
    return m_annotationOrigin + QPointF(delta.x() < 0 ? -side : side, delta.y() < 0 ? -side : side);
}

void SelectionOverlay::setColorFormat(ColorFormat format)
{
    if (m_colorFormat != format) {
        m_colorFormat = format;
        updateColorBubble();
    }
}

void SelectionOverlay::cycleColorFormat()
{
    const auto next = m_colorFormat == ColorFormat::Hex ? ColorFormat::Rgb
        : m_colorFormat == ColorFormat::Rgb ? ColorFormat::Hsl : ColorFormat::Hex;
    setColorFormat(next);
    emit colorFormatChanged(next);
}

QRect SelectionOverlay::pixelAt(const QPointF &position) const
{
    if (position.x() < 0 || position.y() < 0 || position.x() >= width() || position.y() >= height()) {
        return {};
    }
    return capturePixelRect(m_desktop.size(), size(), QRectF(position, QSizeF(1, 1)));
}

void SelectionOverlay::updateColorBubble(bool copied)
{
    const QRect pixel = m_dragging || m_annotations.drawing() || m_annotations.editing()
        || m_redactionMode || m_redactionDrag || redactionAt(m_pointer) >= 0
        || m_textEditor->isVisible() || m_recognition->isVisible() || m_toolHint->isVisible()
        || (m_sizeEditor->isVisible() && m_sizeEditor->geometry().contains(m_pointer.toPoint()))
        ? QRect() : pixelAt(m_pointer);
    if (pixel.isEmpty()) {
        m_colorBubble->hide();
        return;
    }
    m_colorBubble->showSample(m_pointer.toPoint(), pixel.topLeft(), m_desktop, m_colorFormat, copied,
                              m_toolbar->isVisible() ? m_toolbar->geometry() : QRect());
}

void SelectionOverlay::copyColor()
{
    const QPoint pointer = QCursor::pos();
    if (auto *overlay = qobject_cast<SelectionOverlay *>(QApplication::topLevelAt(pointer));
        overlay && overlay != this) {
        overlay->copyColorAt(overlay->mapFromGlobal(pointer));
    } else {
        copyColorAt(m_pointer);
    }
}

void SelectionOverlay::copyColorAt(const QPointF &position)
{
    const QRect pixel = pixelAt(position);
    if (!pixel.isEmpty() && redactionAt(position) < 0) {
        QApplication::clipboard()->setText(colorValue(m_desktop.pixelColor(pixel.topLeft()), m_colorFormat));
        m_pointer = position;
        updateColorBubble(true);
    }
}

void SelectionOverlay::cancelSelection()
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    stopRedactionScan();
    emit cancelled();
}
