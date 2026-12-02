#pragma once

#include <QFrame>

class QLabel;
class QImage;
class ColorMagnifier;

enum class ColorFormat { Hex, Rgb, Hsl };

QString colorValue(const QColor &color, ColorFormat format);

class ColorBubble final : public QFrame
{
public:
    explicit ColorBubble(QWidget *parent);

    void showSample(const QPoint &pointer, const QPoint &pixel, const QImage &desktop,
                    ColorFormat format, bool copied, const QRect &toolbar);

private:
    ColorMagnifier *m_magnifier;
    QLabel *m_swatch;
    QLabel *m_value;
    QLabel *m_coordinates;
    QLabel *m_hint;
};
