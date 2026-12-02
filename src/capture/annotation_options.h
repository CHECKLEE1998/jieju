#pragma once

#include "annotation_layer.h"

#include <QFrame>

class QButtonGroup;
class QLabel;
class QSpinBox;

class AnnotationOptions final : public QFrame
{
    Q_OBJECT

public:
    explicit AnnotationOptions(QWidget *parent);
    void showStyle(AnnotationTool tool, const AnnotationStyle &style);
    AnnotationStyle style() const;

signals:
    void styleChanged();

private:
    QButtonGroup *m_colors;
    QLabel *m_sizeLabel;
    QSpinBox *m_size;
    QSpinBox *m_stroke;
};
