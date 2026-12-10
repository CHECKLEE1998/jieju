#pragma once

#include "ui/rounded_surface.h"
#include <QImage>
#include <QList>

class QLabel;
class ColorMagnifier final : public QWidget
{
public:
    explicit ColorMagnifier(QWidget *parent, int height = 104);
    void setSample(const QImage &desktop, const QPoint &pixel);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QImage m_sample;
};

enum class ColorFormat { Hex, Rgb, Hsl };

QString colorValue(const QColor &color, ColorFormat format);

class ColorBubble final : public UiSurface::Panel
{
public:
    explicit ColorBubble(QWidget *parent);

    void showSample(const QPoint &pointer, const QPoint &pixel, const QImage &desktop,
                    ColorFormat format, bool copied, bool picking, const QList<QRect> &occupied);

private:
    ColorMagnifier *m_magnifier;
    QLabel *m_swatch;
    QLabel *m_value;
    QLabel *m_coordinates;
    QLabel *m_hint;
};
