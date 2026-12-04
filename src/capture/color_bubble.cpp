#include "color_bubble.h"

#include <QColor>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

#include <algorithm>
#include <optional>

namespace {
std::optional<QPoint> bubblePosition(const QRect &bounds, const QSize &size,
                                    const QPoint &pointer, const QList<QRect> &occupied)
{
    if (size.width() > bounds.width() || size.height() > bounds.height()) {
        return std::nullopt;
    }
    const int gap = size.width() <= 120 ? 8 : 18;
    const QRect pointerArea(pointer - QPoint(6, 6), QSize(13, 13));
    QList<QPoint> candidates{
        pointer + QPoint(gap, gap),
        pointer + QPoint(-size.width() - gap, gap),
        pointer + QPoint(gap, -size.height() - gap),
        pointer + QPoint(-size.width() - gap, -size.height() - gap)
    };
    QList<QRect> reserved;
    for (const QRect &widget : occupied) {
        const QRect obstacle = widget.adjusted(-7, -7, 7, 7);
        reserved.append(obstacle);
        candidates.append({
            QPoint(pointer.x() + gap, obstacle.bottom() + 1),
            QPoint(pointer.x() + gap, obstacle.top() - size.height()),
            QPoint(obstacle.right() + 1, pointer.y() + gap),
            QPoint(obstacle.left() - size.width(), pointer.y() + gap),
            QPoint(obstacle.right() + 1, pointer.y() - size.height() - gap),
            QPoint(obstacle.left() - size.width(), pointer.y() - size.height() - gap)
        });
    }
    for (const QPoint &candidate : candidates) {
        const QPoint position(qBound(bounds.left(), candidate.x(), bounds.right() - size.width() + 1),
                              qBound(bounds.top(), candidate.y(), bounds.bottom() - size.height() + 1));
        const QRect bubble(position, size);
        if (!bubble.intersects(pointerArea)
            && std::none_of(reserved.cbegin(), reserved.cend(), [&bubble](const QRect &obstacle) {
                return bubble.intersects(obstacle);
            })) {
            return position;
        }
    }
    return std::nullopt;
}
}

ColorMagnifier::ColorMagnifier(QWidget *parent, int height) : QWidget(parent)
{
    setFixedHeight(height);
}

void ColorMagnifier::setSample(const QImage &desktop, const QPoint &pixel)
{
    // 保留指针像素在取样区域中心，靠近屏幕边缘时补齐区域。
    m_sample = desktop.copy(QRect(pixel - QPoint(8, 4), QSize(17, 9)));
    update();
}

void ColorMagnifier::paintEvent(QPaintEvent *)
{
    if (m_sample.isNull()) {
        return;
    }

    QPainter painter(this);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), 6, 6);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipPath(clip);
    painter.fillRect(rect(), QColor("#16171a"));

    QSizeF size(m_sample.size());
    size.scale(QSizeF(this->size()), Qt::KeepAspectRatio);
    QRectF image(QPointF(), size);
    image.moveCenter(QRectF(rect()).center());
    painter.drawImage(image, m_sample);

    const QSizeF pixel(image.width() / m_sample.width(), image.height() / m_sample.height());
    QRectF target(QPointF(), pixel);
    target.moveCenter(image.center());
    painter.setPen(QPen(QColor("#16171a"), 3));
    painter.drawRect(target);
    painter.setPen(QPen(QColor("#f2f2f4"), 1));
    painter.drawRect(target);
}

QString colorValue(const QColor &color, ColorFormat format)
{
    switch (format) {
    case ColorFormat::Rgb:
        return QStringLiteral("rgb(%1, %2, %3)").arg(color.red()).arg(color.green()).arg(color.blue());
    case ColorFormat::Hsl:
        return QStringLiteral("hsl(%1, %2%, %3%)").arg(qMax(0, color.hslHue()))
            .arg(qRound(color.hslSaturationF() * 100)).arg(qRound(color.lightnessF() * 100));
    case ColorFormat::Hex:
        return color.name(QColor::HexRgb).toUpper();
    }
    return {};
}

ColorBubble::ColorBubble(QWidget *parent)
    : QFrame(parent),
      m_magnifier(new ColorMagnifier(this)),
      m_swatch(new QLabel(this)),
      m_value(new QLabel(this)),
      m_coordinates(new QLabel(this)),
      m_hint(new QLabel(this))
{
    setObjectName(QStringLiteral("colorBubble"));
    setAccessibleName(tr("指针下的颜色"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setStyleSheet(QStringLiteral(R"(
        QFrame#colorBubble { background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 10px; }
        QLabel#colorValue { color: palette(window-text); font-size: 14px; font-weight: 600; }
        QLabel#colorCoordinates { font-size: 12px; }
        QLabel#colorHint { font-size: 12px; }
    )"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 9, 10, 9);
    layout->setSpacing(3);
    m_magnifier->setObjectName(QStringLiteral("colorMagnifier"));
    layout->addWidget(m_magnifier);
    layout->addSpacing(3);
    m_coordinates->setObjectName(QStringLiteral("colorCoordinates"));
    m_coordinates->setProperty("secondaryText", true);
    m_coordinates->setForegroundRole(QPalette::PlaceholderText);
    layout->addWidget(m_coordinates);

    m_hint->setObjectName(QStringLiteral("colorHint"));
    m_hint->setProperty("secondaryText", true);
    m_hint->setForegroundRole(QPalette::PlaceholderText);
    m_hint->setWordWrap(true);
    m_hint->setText(tr("C 拾取颜色  ·  Tab 切换格式"));
    layout->addWidget(m_hint);
    layout->addSpacing(2);

    auto *sample = new QHBoxLayout;
    sample->setSpacing(8);
    m_swatch->setFixedSize(15, 15);
    m_swatch->setAutoFillBackground(true);
    sample->addWidget(m_swatch);
    m_value->setObjectName(QStringLiteral("colorValue"));
    m_value->setWordWrap(true);
    sample->addWidget(m_value, 1);
    layout->addLayout(sample);

    hide();
}

void ColorBubble::showSample(const QPoint &pointer, const QPoint &pixel, const QImage &desktop,
                             ColorFormat format, bool copied, bool picking, const QList<QRect> &occupied)
{
    const QColor color = desktop.pixelColor(pixel);
    auto palette = m_swatch->palette();
    if (palette.color(QPalette::Window) != color) {
        palette.setColor(QPalette::Window, color);
        m_swatch->setPalette(palette);
    }
    m_value->setText(colorValue(color, format));
    m_coordinates->setText(tr("X %1   Y %2").arg(pixel.x()).arg(pixel.y()));
    if (copied) {
        m_hint->setText(tr("已复制  ·  Tab 切换格式"));
    } else {
        m_hint->setText(picking ? tr("单击或 C 取色  ·  Tab 切换") : tr("C 拾取颜色  ·  Tab 切换格式"));
    }

    constexpr int inset = 5;
    const QRect bounds = parentWidget()->rect().adjusted(inset, inset, -inset, -inset);
    for (const QSize &variant : {QSize(228, 104), QSize(184, 76), QSize(120, 36)}) {
        const int width = qMin(variant.width(), bounds.width());
        if (width <= 0) {
            break;
        }
        if (variant.width() <= 120) {
            m_hint->setText(copied ? tr("已复制 · Tab")
                : picking ? tr("单击 / C · Tab") : tr("C 取色 · Tab"));
        }
        m_magnifier->setFixedHeight(variant.height());
        const QSize desired(width, qMax(sizeHint().height(), layout()->heightForWidth(width)));
        const auto position = bubblePosition(bounds, desired, pointer, occupied);
        if (position) {
            resize(desired);
            m_magnifier->setSample(desktop, pixel);
            move(*position);
            show();
            raise();
            return;
        }
    }
    hide();
}
