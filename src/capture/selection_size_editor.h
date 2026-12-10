#pragma once

#include "ui/rounded_surface.h"

class QSpinBox;

class SelectionSizeEditor final : public UiSurface::Panel
{
    Q_OBJECT

public:
    explicit SelectionSizeEditor(QWidget *parent);
    void setDimensions(const QSize &pixels, const QSize &screenPixels);

signals:
    void resizeRequested(const QSize &pixels);

private:
    QSpinBox *m_width;
    QSpinBox *m_height;
};
