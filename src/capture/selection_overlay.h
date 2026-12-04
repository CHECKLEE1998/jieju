#pragma once

#include "annotation_layer.h"
#include "color_bubble.h"
#include "offline_ocr.h"
#include "screenshot_redaction.h"
#include "selection_edit.h"

#include <QImage>
#include <QList>
#include <QTimer>
#include <QVariantAnimation>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>

class QScreen;
class QButtonGroup;
class QFrame;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPainter;
class QPushButton;
class AnnotationOptions;
class ColorPaletteModel;
class ColorPalettePanel;
class SelectionSizeEditor;
class SelectionToolbar;
class TextRecognitionPanel;

class SelectionOverlay final : public QWidget
{
    Q_OBJECT

public:
    SelectionOverlay(QScreen *screen, QImage desktop, QList<QRectF> windowTargets = {},
                     std::shared_ptr<ColorPaletteModel> colorPalette = {});
    void clearSelection(bool selectionOnAnotherScreen = false);
    void setColorFormat(ColorFormat format);

signals:
    void selectionReady();
    void captured(const QImage &image);
    void capturedAndContinue(const QImage &image);
    void pinned(const QImage &image, const QRect &geometry);
    void savedToDirectory(const QString &path);
    void scrollRequested(const QRect &geometry);
    void colorFormatChanged(ColorFormat format);
    void cancelled();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    void updateToolbar();
    void updateToolHint();
    QString wrappedDirectoryHint(const QString &detail) const;
    void updateSizeEditor();
    void resizeSelection(const QSize &pixels);
    enum class FinishAction { Confirm, Continue, Pin };
    void finishSelection(FinishAction action);
    void downloadSelection();
    void saveSelectionToDirectory();
    QImage renderSelection();
    bool hasColorCardToSave() const;
    QImage renderSaveImage();
    void cancelSelection();
    void setAnnotationTool(AnnotationTool tool);
    void updateAnnotationButtons();
    void finishAnnotation(const QMouseEvent *event);
    void updateAnnotationOptions();
    void removeAnnotation();
    void startText(const QPointF &position);
    void commitText();
    void recognizeSelection();
    void startScrollCapture();
    QRectF hoveredWindow() const;
    QRectF draggedSelection() const;
    QPointF annotationEnd(const QMouseEvent *event) const;
    void cycleColorFormat();
    void copyColor();
    void copyColorAt(const QPointF &position);
    void updateColorBubble(bool copied = false);
    void updateColorPicking(bool picking);
    void updateColorPalette();
    bool isColorPickerControlAt(const QPoint &position) const;
    void updateSelectionCursor();
    void drawSelectionFrame(QPainter &painter, const QRectF &selection) const;
    QRect pixelAt(const QPointF &position) const;
    void drawHint(QPainter &painter, const QRectF &selection) const;
    void setupRedactionOptions();
    void fitRedactionOptions(int available);
    void setRedactionMode(bool enabled);
    void updateRedactionControls();
    void requestRedaction(ScreenshotRedaction::Categories categories);
    void finishRedactionScanIfReady();
    void stopRedactionScan();
    void paintRedactionScan(QPainter &painter, const QRectF &selection) const;
    void applyDetectedRedactions();
    void selectionChangedForRedaction();
    void clearRedactions();
    QPointF redactionPixelPosition(const QPointF &position) const;
    QRectF redactionLogicalRect(const QRect &pixels) const;
    QRect visibleRedactionPixels(const QRect &pixels) const;
    Qt::Edges redactionCornerAt(const QPointF &position) const;
    bool beginRedaction(const QPointF &position);
    void updateRedactionDraft(const QPointF &position);
    void finishRedactionDraft(const QPointF &position);
    qsizetype redactionAt(const QPointF &position) const;
    bool hasVisibleRedactions() const;
    bool removeSelectedRedaction();
    void undoRedaction();
    void paintRedactions(QPainter &painter, bool preview) const;
    void paintRedactionSelection(QPainter &painter) const;

    struct RedactionMark {
        QRect pixels;
        QImage mosaic;
    };

    struct RedactionDrag {
        SelectionEdit edit;
        QRect original;
        RedactionMark preview;
    };

    QImage m_desktop;
    QImage m_toolbarBackdrop;
    SelectionToolbar *m_toolbar;
    QLabel *m_toolHint;
    SelectionSizeEditor *m_sizeEditor;
    ColorBubble *m_colorBubble;
    std::shared_ptr<ColorPaletteModel> m_colorPalette;
    ColorPalettePanel *m_colorPalettePanel;
    QButtonGroup *m_annotationButtons;
    AnnotationOptions *m_options;
    QLineEdit *m_textEditor;
    TextRecognitionPanel *m_recognition;
    QFrame *m_redactionOptions = nullptr;
    QWidget *m_redactionButtons = nullptr;
    QGridLayout *m_redactionButtonsLayout = nullptr;
    QList<QPushButton *> m_redactionCategories;
    int m_redactionColumns = 0;
    QLabel *m_redactionStatus = nullptr;
    QPushButton *m_mosaicButton = nullptr;
    QPushButton *m_colorPickerButton = nullptr;
    QPushButton *m_scrollButton = nullptr;
    QPushButton *m_saveToDirectoryButton = nullptr;
    QList<QPushButton *> m_captureActions;
    OfflineOcr m_redactionOcr;
    QVariantAnimation m_redactionScan;
    QTimer m_redactionMinimum;
    QRect m_recognitionRegion;
    std::optional<QVector<ScreenshotRedaction::Match>> m_detectedRedactions;
    ScreenshotRedaction::Categories m_requestedRedactions;
    QList<RedactionMark> m_redactions;
    QList<QList<RedactionMark>> m_redactionUndo;
    QString m_redactionFailure;
    QString m_redactionNotice;
    std::optional<RedactionDrag> m_redactionDrag;
    qsizetype m_selectedRedaction = -1;
    AnnotationLayer m_annotations;
    std::array<AnnotationStyle, std::size_t(AnnotationTool::Arrow) + 1> m_toolStyles;
    SelectionEdit m_edit;
    AnnotationTool m_annotationTool = AnnotationTool::None;
    QPointF m_annotationOrigin;
    QPointF m_textOrigin;
    QPointF m_dragOrigin;
    QPointF m_pointer{-1, -1};
    QRectF m_selection;
    QList<QRectF> m_windowTargets;
    QRectF m_clickTarget;
    ColorFormat m_colorFormat = ColorFormat::Hex;
    bool m_dragging = false;
    bool m_finished = false;
    bool m_otherScreenHasSelection = false;
    bool m_redactionMode = false;
};
