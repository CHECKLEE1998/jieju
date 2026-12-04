#include "selection_overlay.h"
#include "annotation_options.h"
#include "capture_region.h"
#include "color_palette_panel.h"
#include "capture_toolbar_settings.h"
#include "selection_size_editor.h"
#include "selection_toolbar.h"
#include "text_recognition_panel.h"
#include "output/image_clipboard.h"
#include "output/png_dialog.h"
#include "output/screenshot_directory.h"
#include "ui/resize_handles.h"
#include "ui/motion.h"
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
#include <QStringList>
#include <QTextLayout>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWindow>
#include <QtMath>

#include <utility>

namespace {
using CaptureToolbarSettings::Tool;

constexpr int toolHintGap = 6;
constexpr int toolHintHorizontalInset = 20;
constexpr int toolHintVerticalInset = 10;
constexpr int minimumFolderHintLines = 3;

QString folderHintDetail()
{
    const auto path = ScreenshotDirectory::configured();
    return path.isEmpty() ? SelectionOverlay::tr("首次使用时选择目录") : QDir::toNativeSeparators(path);
}

Tool annotationCaptureTool(AnnotationTool tool)
{
    switch (tool) {
    case AnnotationTool::Rectangle: return Tool::Rectangle;
    case AnnotationTool::Ellipse: return Tool::Ellipse;
    case AnnotationTool::Line: return Tool::Line;
    case AnnotationTool::Arrow: return Tool::Arrow;
    case AnnotationTool::Text: return Tool::Text;
    case AnnotationTool::None: return Tool::Pointer;
    }
    return Tool::Pointer;
}

QPushButton *selectionButton(SelectionToolbar *toolbar, Tool tool, const QColor &color, bool visible)
{
    const auto &entry = CaptureToolbarSettings::item(tool);
    auto *button = new QPushButton(toolIcon(entry.glyph, color), QString(), toolbar);
    button->setObjectName(QLatin1String(entry.id));
    button->setAccessibleName(entry.label());
    button->setToolTip(entry.toolTip());
    button->setCursor(Qt::PointingHandCursor);
    button->setVisible(visible);
    return button;
}
}

SelectionOverlay::SelectionOverlay(QScreen *screen, QImage desktop, QList<QRectF> windowTargets,
                                   std::shared_ptr<ColorPaletteModel> colorPalette)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      m_desktop(std::move(desktop)),
      m_toolbar(new SelectionToolbar(this)),
      m_toolHint(new QLabel(this)),
      m_sizeEditor(new SelectionSizeEditor(this)),
      m_colorBubble(new ColorBubble(this)),
      m_colorPalette(colorPalette ? std::move(colorPalette) : std::make_shared<ColorPaletteModel>()),
      m_colorPalettePanel(new ColorPalettePanel(*m_colorPalette, this)),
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
        QLabel#selectionToolHint { color: palette(window-text); background: palette(alternate-base);
            border: 1px solid palette(mid); border-radius: 9px; padding: 4px 9px; }
    )"));
    m_toolHint->hide();
    connect(m_toolbar, &SelectionToolbar::hoverHighlightChanged, this, &SelectionOverlay::updateToolHint);
    m_toolbar->setOptions(m_options);
    setupRedactionOptions();
    m_annotationButtons->setExclusive(false);
    const QColor toolColor = palette().color(QPalette::WindowText);
    const bool light = palette().color(QPalette::Window).lightness() > 128;
    const auto visibleTools = CaptureToolbarSettings::visibleTools();
    const auto makeButton = [this, toolColor, &visibleTools](Tool tool, const QColor &color = QColor()) {
        return selectionButton(m_toolbar, tool, color.isValid() ? color : toolColor, visibleTools.contains(tool));
    };
    const auto addAnnotation = [this, &makeButton](AnnotationTool tool) {
        auto *button = makeButton(annotationCaptureTool(tool));
        button->setCheckable(true);
        m_annotationButtons->addButton(button, static_cast<int>(tool));
        m_toolbar->addButton(button);
    };
    addAnnotation(AnnotationTool::None);
    addAnnotation(AnnotationTool::Text);
    addAnnotation(AnnotationTool::Rectangle);
    addAnnotation(AnnotationTool::Ellipse);
    addAnnotation(AnnotationTool::Line);
    m_mosaicButton = makeButton(Tool::Mosaic);
    m_mosaicButton->setCheckable(true);
    m_toolbar->addButton(m_mosaicButton);
    addAnnotation(AnnotationTool::Arrow);
    m_toolbar->addSeparator();
    auto *extract = makeButton(Tool::ExtractText);
    m_colorPickerButton = makeButton(Tool::ColorPicker);
    m_colorPickerButton->setCheckable(true);
    m_scrollButton = makeButton(Tool::Scroll);
    auto *pin = makeButton(Tool::Pin);
    auto *download = makeButton(Tool::DownloadPng);
    m_saveToDirectoryButton = makeButton(Tool::SaveToDirectory);
    auto *cancel = makeButton(Tool::Cancel, QColor(light ? "#b31f36" : "#ff8b90"));
    auto *confirm = makeButton(Tool::Confirm, QColor(light ? "#147344" : "#79e5ad"));
    auto *keepGoing = makeButton(Tool::Continue);
    m_captureActions = {extract, m_colorPickerButton, pin, download, m_saveToDirectoryButton, confirm, keepGoing};
    m_toolbar->addButton(extract);
    m_toolbar->addButton(m_colorPickerButton);
    m_toolbar->addButton(m_scrollButton);
    m_toolbar->addAdjacentButtons({pin, download, m_saveToDirectoryButton});
    m_toolbar->addButton(cancel);
    m_toolbar->addAdjacentButtons({confirm, keepGoing});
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
        m_colorPalette->setPicking(false);
        const auto clicked = static_cast<AnnotationTool>(id);
        setAnnotationTool(clicked == m_annotationTool ? AnnotationTool::None : clicked);
        setFocus(Qt::OtherFocusReason);
    });
    connect(m_mosaicButton, &QPushButton::clicked, this, [this](bool checked) {
        m_colorPalette->setPicking(false);
        if (checked) {
            m_annotations.deselect();
            setAnnotationTool(AnnotationTool::None);
        }
        setRedactionMode(checked);
        setFocus(Qt::OtherFocusReason);
    });
    connect(m_colorPickerButton, &QPushButton::clicked, this, [this](bool checked) {
        m_colorPalette->setPicking(checked);
        setFocus(Qt::OtherFocusReason);
    });
    connect(m_colorPalette.get(), &ColorPaletteModel::pickingChanged, this, &SelectionOverlay::updateColorPicking);
    connect(extract, &QPushButton::clicked, this, [this] {
        m_colorPalette->setPicking(false);
        recognizeSelection();
    });
    connect(m_scrollButton, &QPushButton::clicked, this, [this] {
        m_colorPalette->setPicking(false);
        startScrollCapture();
    });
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
    connect(pin, &QPushButton::clicked, this, [this] { finishSelection(FinishAction::Pin); });
    connect(download, &QPushButton::clicked, this, &SelectionOverlay::downloadSelection);
    connect(m_saveToDirectoryButton, &QPushButton::clicked, this, &SelectionOverlay::saveSelectionToDirectory);
    connect(confirm, &QPushButton::clicked, this, [this] { finishSelection(FinishAction::Confirm); });
    connect(keepGoing, &QPushButton::clicked, this, [this] { finishSelection(FinishAction::Continue); });
    const auto syncConfirmLabel = [this, confirm] {
        const bool saveCard = hasColorCardToSave();
        const auto &action = CaptureToolbarSettings::item(Tool::Confirm);
        confirm->setAccessibleName(saveCard ? tr("保存并复制色卡") : action.label());
        confirm->setToolTip(saveCard ? tr("保存并复制色卡（Enter）") : action.toolTip());
        updateToolHint();
    };
    connect(m_colorPalette.get(), &ColorPaletteModel::pickingChanged, this, syncConfirmLabel);
    connect(m_colorPalette.get(), &QAbstractItemModel::rowsInserted, this, syncConfirmLabel);
    connect(screen, &QScreen::geometryChanged, this, &SelectionOverlay::cancelSelection);

    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this] { cancelSelection(); });
    auto *deleteShortcut = new QShortcut(QKeySequence(Qt::Key_Delete), this, this, &SelectionOverlay::removeAnnotation);
    deleteShortcut->setContext(Qt::WidgetShortcut);
    deleteShortcut->setAutoRepeat(false);
    auto *undoShortcut = new QShortcut(QKeySequence::Undo, this, this, &SelectionOverlay::undoRedaction);
    undoShortcut->setContext(Qt::WidgetShortcut);
    undoShortcut->setAutoRepeat(false);
    for (const auto key : {Qt::Key_Return, Qt::Key_Enter}) {
        auto *confirmShortcut = new QShortcut(QKeySequence(key), this, [this] { finishSelection(FinishAction::Confirm); });
        confirmShortcut->setContext(Qt::WidgetShortcut);
    }
    auto *pinShortcut = new QShortcut(QKeySequence(Qt::Key_P), this, [this] { finishSelection(FinishAction::Pin); });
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

void SelectionOverlay::clearSelection(bool selectionOnAnotherScreen)
{
    m_otherScreenHasSelection = selectionOnAnotherScreen;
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
    updateColorPalette();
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

    if (m_colorPalette->isPicking() && type == QEvent::Enter) {
        auto *widget = qobject_cast<QWidget *>(object);
        if (widget && widget->window() == this && widget != this) {
            const auto *enter = static_cast<QEnterEvent *>(event);
            const QPoint position = widget->mapTo(this, enter->position().toPoint());
            if (isColorPickerControlAt(position)) {
                m_pointer = position;
                m_colorBubble->hide();
            }
        }
    }

    if (object == m_toolbar && (type == QEvent::Hide || type == QEvent::Leave)) {
        m_toolbar->clearHover();
        if (type == QEvent::Hide) {
            m_sizeEditor->hide();
        }
    } else if (auto *button = qobject_cast<QPushButton *>(object); button && button->parentWidget() == m_toolbar) {
        if (type == QEvent::ToolTip) {
            return true;
        }
        const bool inside = type == QEvent::Enter || (type == QEvent::MouseMove
            && button->rect().contains(static_cast<QMouseEvent *>(event)->position().toPoint()));
        if (inside && button->isVisible()) {
            m_colorBubble->hide();
            m_toolbar->hover(button);
        } else if (m_toolbar->hoveredButton() == button && (type == QEvent::Leave || type == QEvent::Hide)) {
            m_toolbar->hover(nullptr);
        }
    }
    return QWidget::eventFilter(object, event);
}

QString SelectionOverlay::wrappedDirectoryHint(const QString &detail) const
{
    const int maxWidth = qMax(1, width() - 2 * toolHintGap - toolHintHorizontalInset);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAnywhere);
    QTextLayout layout(detail, m_toolHint->font());
    layout.setTextOption(option);
    QStringList lines;
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(maxWidth);
        lines.append(detail.mid(line.textStart(), line.textLength()));
    }
    layout.endLayout();
    return lines.join(u'\n');
}

void SelectionOverlay::updateToolHint()
{
    auto *button = m_toolbar->settledHoverButton();
    if (!button || m_finished) {
        m_toolHint->hide();
        return;
    }

    const bool directoryHint = button == m_saveToDirectoryButton;
    const int maxWidth = qMax(1, width() - 2 * toolHintGap);
    QString text = button->toolTip();
    QString detail;
    if (directoryHint) {
        detail = folderHintDetail();
        text += u'\n' + wrappedDirectoryHint(detail);
    }
    m_toolHint->setText(text);
    m_toolHint->setAccessibleDescription(detail);
    m_toolHint->setMaximumWidth(maxWidth);
    m_toolHint->adjustSize();
    const QRect bar = m_toolbar->geometry();
    const int centerX = button->mapTo(this, button->rect().center()).x();
    const int maxX = qMax(toolHintGap, width() - m_toolHint->width() - toolHintGap);
    const int x = qBound(toolHintGap, centerX - m_toolHint->width() / 2, maxX);
    const int above = bar.top() - toolHintGap - m_toolHint->height();
    const int below = bar.bottom() + toolHintGap + 1;
    const int maxY = height() - m_toolHint->height() - toolHintGap;
    const auto canPlace = [this, x, maxY](int y) {
        return y >= toolHintGap && y <= maxY
            && (!m_colorPalettePanel->isVisible()
                || !QRect(QPoint(x, y), m_toolHint->size()).intersects(m_colorPalettePanel->geometry()));
    };
    const bool preferBelow = directoryHint || above < toolHintGap;
    int y = preferBelow ? below : above;
    if (!canPlace(y)) {
        y = preferBelow ? above : below;
    }
    if (!canPlace(y)) {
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
    if (m_colorPalette->isPicking()) {
        setCursor(Qt::CrossCursor);
        return;
    }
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
    const QColor outline = m_dragging || cursor().shape() != Qt::CrossCursor
        ? palette().color(QPalette::Link) : QColor("#e0e1e6");
    painter.setPen(QPen(outline, ResizeHandles::frameWidth));
    painter.drawRect(selection.adjusted(0.5, 0.5, -0.5, -0.5));
    if (m_dragging || m_colorPalette->isPicking() || selection.width() < 24 || selection.height() < 24) {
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
        if (m_colorPalette->isPicking()) {
            setFocus(Qt::MouseFocusReason);
            copyColorAt(event->position());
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
    if (event->button() != Qt::LeftButton || m_colorPalette->isPicking()) {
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
    const int hintLines = m_saveToDirectoryButton->isHidden()
        ? 2 : qMax(minimumFolderHintLines, 2 + int(wrappedDirectoryHint(folderHintDetail()).count(u'\n')));
    const int hintRoom = hintLines * m_toolHint->fontMetrics().lineSpacing()
        + 2 * toolHintGap + toolHintVerticalInset;
    const int maxY = qMax(gap, height() - toolbarHeight - hintRoom);
    int y = qCeil(m_selection.bottom()) + gap;
    if (y > maxY) {
        const int above = qFloor(m_selection.top()) - toolbarHeight - gap;
        y = above >= gap ? qMin(above, maxY) : maxY;
    }
    const QPoint toolbarPosition(x, qMax(gap, y));
    if (m_toolbar->pos() != toolbarPosition) {
        m_toolbar->clearHover();
        m_toolbar->move(toolbarPosition);
    }
    const QImage area = captureRegion(m_desktop, size(), QRectF(m_toolbar->geometry()));
    m_toolbarBackdrop = area.scaled(qMax(1, toolbarWidth / 6), qMax(1, toolbarHeight / 6),
                                    Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const bool revealToolbar = m_toolbar->isHidden();
    m_toolbar->show();
    m_toolbar->raise();
    if (revealToolbar) {
        UiMotion::reveal(*m_toolbar, UiMotion::revealDuration);
    }
    updateSizeEditor();
    m_toolbar->updateHoverGeometry();
    updateColorPalette();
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

bool SelectionOverlay::hasColorCardToSave() const
{
    return m_colorPalette->isPicking() && m_colorPalette->rowCount() > 0;
}

QImage SelectionOverlay::renderSaveImage()
{
    if (!hasColorCardToSave()) {
        return renderSelection();
    }
    return m_finished ? QImage() : m_colorPalette->renderCard();
}

void SelectionOverlay::finishSelection(FinishAction action)
{
    const QImage image = action == FinishAction::Pin ? renderSelection() : renderSaveImage();
    if (image.isNull()) {
        return;
    }
    m_finished = true;
    m_toolbar->clearHover();
    if (action == FinishAction::Pin) {
        emit pinned(image, m_selection.toAlignedRect().translated(geometry().topLeft()));
        return;
    }

    copyImageToClipboard(image);
    if (action == FinishAction::Continue) {
        emit capturedAndContinue(image);
    } else {
        emit captured(image);
    }
}

void SelectionOverlay::downloadSelection()
{
    const QImage image = renderSaveImage();
    if (image.isNull()) {
        return;
    }
    const QPointer<SelectionOverlay> overlay(this);
    const auto saved = savePngWithDialog(this, image);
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
    updateAnnotationButtons();
    updateAnnotationOptions();
    updateSelectionCursor();
    update();
}

void SelectionOverlay::updateAnnotationButtons()
{
    for (auto *button : m_annotationButtons->buttons()) {
        const auto kind = static_cast<AnnotationTool>(m_annotationButtons->id(button));
        const bool active = kind == m_annotationTool && !m_colorPalette->isPicking()
            && !m_redactionMode;
        button->setChecked(active);
        const auto role = active ? QPalette::Link : QPalette::WindowText;
        button->setIcon(toolIcon(CaptureToolbarSettings::item(annotationCaptureTool(kind)).glyph, palette().color(role)));
    }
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
    m_toolbar->clearHover();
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

void SelectionOverlay::updateColorPicking(bool picking)
{
    m_colorPickerButton->setChecked(picking);
    const auto role = picking ? QPalette::Link : QPalette::WindowText;
    m_colorPickerButton->setIcon(toolIcon(ToolGlyph::ColorPicker, palette().color(role)));
    if (picking) {
        m_annotations.deselect();
        m_selectedRedaction = -1;
        setAnnotationTool(AnnotationTool::None);
    } else {
        updateAnnotationButtons();
    }
    updateColorPalette();
    updateSelectionCursor();
    updateColorBubble();
}

void SelectionOverlay::updateColorPalette()
{
    if (!m_colorPalette->isPicking() || m_finished) {
        m_colorPalettePanel->hide();
        return;
    }
    m_colorPalettePanel->place(rect(), m_toolbar->isVisible() ? m_toolbar->geometry() : QRect(),
                              m_sizeEditor->isVisible() ? m_sizeEditor->geometry() : QRect());
}

bool SelectionOverlay::isColorPickerControlAt(const QPoint &position) const
{
    const QWidget *controls[] = {m_toolbar, m_sizeEditor, m_colorPalettePanel};
    for (const auto *widget : controls) {
        if (widget->isVisible() && widget->geometry().contains(position)) {
            return true;
        }
    }
    return false;
}

void SelectionOverlay::updateColorBubble(bool copied)
{
    const bool picking = m_colorPalette->isPicking();
    const QPoint position = m_pointer.toPoint();
    const QRect pixel = m_finished || m_dragging || (!picking && (!m_selection.isEmpty() || m_otherScreenHasSelection))
        || m_annotations.drawing() || m_annotations.editing()
        || m_redactionMode || m_redactionDrag || redactionAt(m_pointer) >= 0
        || m_textEditor->isVisible() || m_recognition->isVisible() || isColorPickerControlAt(position)
        ? QRect() : pixelAt(m_pointer);
    if (pixel.isEmpty()) {
        m_colorBubble->hide();
        return;
    }
    QList<QRect> occupied;
    if (picking) {
        m_colorPalettePanel->showSample(m_desktop, pixel.topLeft(), m_colorFormat);
        if (m_colorPalettePanel->isVisible()) {
            occupied.append(m_colorPalettePanel->geometry());
        }
    }
    if (m_toolbar->isVisible()) {
        occupied.append(m_toolbar->geometry());
    }
    if (m_sizeEditor->isVisible()) {
        occupied.append(m_sizeEditor->geometry());
    }
    m_colorBubble->showSample(position, pixel.topLeft(), m_desktop, m_colorFormat, copied, picking, occupied);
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
    const bool picking = m_colorPalette->isPicking();
    if (m_finished || (picking && isColorPickerControlAt(position.toPoint()))) {
        return;
    }
    const QRect pixel = pixelAt(position);
    if (!pixel.isEmpty() && redactionAt(position) < 0) {
        const QColor color = m_desktop.pixelColor(pixel.topLeft());
        if (picking) {
            m_colorPalette->addSample(color);
        }
        QApplication::clipboard()->setText(colorValue(color, m_colorFormat));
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
    m_toolbar->clearHover();
    stopRedactionScan();
    updateColorPalette();
    m_colorBubble->hide();
    emit cancelled();
}
