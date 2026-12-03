#pragma once

#include "annotation_layer.h"
#include "color_bubble.h"
#include "selection_edit.h"

#include <QImage>
#include <QList>
#include <QWidget>

#include <array>

class QScreen;
class QButtonGroup;
class QLabel;
class QLineEdit;
class QPainter;
class QPushButton;
class AnnotationOptions;
class SelectionSizeEditor;
class SelectionToolbar;
class TextRecognitionPanel;

class SelectionOverlay final : public QWidget
{
    Q_OBJECT

public:
    SelectionOverlay(QScreen *screen, QImage desktop, QList<QRectF> windowTargets = {});
    void clearSelection();
    void setColorFormat(ColorFormat format);

signals:
    void selectionReady();
    void captured(const QImage &image);
    void pinned(const QImage &image, const QRect &geometry);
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
    void updateSizeEditor();
    void resizeSelection(const QSize &pixels);
    void finishSelection(bool pin);
    void downloadSelection();
    QImage renderSelection();
    void cancelSelection();
    void setAnnotationTool(AnnotationTool tool);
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
    void updateSelectionCursor();
    void drawSelectionFrame(QPainter &painter, const QRectF &selection) const;
    QRect pixelAt(const QPointF &position) const;
    void drawHint(QPainter &painter, const QRectF &selection) const;

    QImage m_desktop;
    QImage m_toolbarBackdrop;
    SelectionToolbar *m_toolbar;
    QLabel *m_toolHint;
    SelectionSizeEditor *m_sizeEditor;
    QPushButton *m_hoveredTool = nullptr;
    ColorBubble *m_colorBubble;
    QButtonGroup *m_annotationButtons;
    AnnotationOptions *m_options;
    QLineEdit *m_textEditor;
    TextRecognitionPanel *m_recognition;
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
};
