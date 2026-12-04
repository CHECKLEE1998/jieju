#include "color_palette_panel.h"

#include "ui/motion.h"

#include <QBoxLayout>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QListView>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>

#include <algorithm>
#include <limits>

namespace {
constexpr int panelInset = 8;
constexpr int portraitWidth = 96;
constexpr int landscapeWidth = 212;
constexpr int portraitHeight = 178;
constexpr int landscapeHeight = 126;

QList<QRect> freeSpaces(const QRect &area, const QRect &toolbar, const QRect &editor)
{
    QList<QRect> spaces{area};
    for (const QRect &obstacle : {toolbar, editor}) {
        if (obstacle.isEmpty()) {
            continue;
        }
        QList<QRect> remaining;
        for (const QRect &space : spaces) {
            const QRect overlap = space.intersected(obstacle.adjusted(-6, -6, 6, 6));
            if (overlap.isEmpty()) {
                remaining.append(space);
                continue;
            }
            remaining.append({
                QRect(QPoint(overlap.right() + 1, space.top()), space.bottomRight()),
                QRect(space.topLeft(), QPoint(space.right(), overlap.top() - 1)),
                QRect(QPoint(space.left(), overlap.bottom() + 1), space.bottomRight()),
                QRect(space.topLeft(), QPoint(overlap.left() - 1, space.bottom()))
            });
        }
        spaces.swap(remaining);
    }
    return spaces;
}

class ColorSwatchDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override
    {
        return QSize(79, 29);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override
    {
        const QRectF swatch(option.rect.left() + 2, option.rect.center().y() - 10,
                            21, 21);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setBrush(index.data(Qt::DecorationRole).value<QColor>());
        painter->setPen(option.palette.color(QPalette::Mid));
        painter->drawRoundedRect(swatch, 4, 4);

        painter->setPen(option.palette.color(QPalette::WindowText));
        painter->drawText(option.rect.adjusted(28, 0, -1, 0),
                          Qt::AlignVCenter | Qt::AlignLeft, index.data().toString());
        painter->restore();
    }
};
}

ColorPaletteModel::ColorPaletteModel(QObject *parent) : QAbstractListModel(parent)
{
}

int ColorPaletteModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_colors.size());
}

QVariant ColorPaletteModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_colors.size()) {
        return {};
    }
    const auto &color = m_colors.at(index.row());
    if (role == Qt::DecorationRole) {
        return color;
    }
    if (role == Qt::DisplayRole) {
        return colorValue(color, ColorFormat::Hex);
    }
    return {};
}

void ColorPaletteModel::setPicking(bool picking)
{
    if (m_picking != picking) {
        m_picking = picking;
        emit pickingChanged(picking);
    }
}

void ColorPaletteModel::addSample(const QColor &color)
{
    const int row = rowCount();
    beginInsertRows({}, row, row);
    m_colors.append(color);
    endInsertRows();
}

QImage ColorPaletteModel::renderCard() const
{
    if (m_colors.isEmpty()) {
        return {};
    }

    constexpr int width = 720;
    constexpr int margin = 32;
    constexpr int radius = 22;
    constexpr int contentWidth = width - 2 * margin;
    constexpr int labelHeight = 112;
    constexpr int swatchHeight = 264;
    constexpr int rowHeight = labelHeight + swatchHeight;
    constexpr qsizetype columns = 4;
    const qsizetype rows = 1 + (m_colors.size() - 1) / columns;
    if (rows > (std::numeric_limits<int>::max() - 2 * margin) / rowHeight) {
        return {};
    }

    const int contentHeight = int(rows) * rowHeight;
    QImage card(width, contentHeight + 2 * margin, QImage::Format_ARGB32_Premultiplied);
    if (card.isNull()) {
        return {};
    }
    card.fill(QColor(243, 243, 243));
    QPainter painter(&card);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    const QRectF frame(margin, margin, contentWidth, contentHeight);
    const QRectF shadow = frame.translated(0, 8);
    for (int spread = 14; spread >= 0; --spread) {
        painter.setBrush(QColor(20, 20, 20, 4 - spread / 4));
        painter.drawRoundedRect(shadow.adjusted(-spread, -spread, spread, spread),
                                radius + spread, radius + spread);
    }

    QPainterPath outline;
    outline.addRoundedRect(frame, radius, radius);
    painter.fillPath(outline, Qt::white);
    painter.setClipPath(outline);
    painter.setPen(QColor(36, 37, 41));
    QFont font = painter.font();
    font.setPixelSize(18);
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);

    for (qsizetype first = 0; first < m_colors.size(); first += columns) {
        const int top = margin + int(first / columns) * rowHeight;
        const int count = int(qMin(columns, m_colors.size() - first));
        for (int column = 0; column < count; ++column) {
            const int left = margin + contentWidth * column / count;
            const int right = margin + contentWidth * (column + 1) / count;
            const QColor &color = m_colors.at(first + column);
            const QString hex = color.name(QColor::HexRgb).mid(1).toUpper();
            painter.drawText(QRect(left, top, right - left, labelHeight), Qt::AlignCenter, hex);
            painter.fillRect(QRect(left, top + labelHeight, right - left, swatchHeight), color);
        }
    }
    painter.end();
    return card;
}

ColorPalettePanel::ColorPalettePanel(ColorPaletteModel &model, QWidget *parent)
    : QFrame(parent),
      m_magnifier(new ColorMagnifier(this, 50)),
      m_value(new QLabel(this)),
      m_samples(new QListView(this)),
      m_layout(new QBoxLayout(QBoxLayout::TopToBottom, this))
{
    setObjectName(QStringLiteral("colorPalettePanel"));
    setAccessibleName(tr("配色色卡"));
    setCursor(Qt::ArrowCursor);
    setStyleSheet(QStringLiteral(R"(
        QFrame#colorPalettePanel {
            background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 10px;
        }
        QListView#paletteSamples { background: transparent; border: none; font-size: 11px; }
        QLabel#paletteLiveValue { color: palette(window-text); font-size: 11px; font-weight: 600; }
        QScrollBar:vertical { background: transparent; width: 4px; margin: 0; }
        QScrollBar::handle:vertical { background: palette(mid); border-radius: 2px; min-height: 18px; }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
        QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
    )"));

    auto *live = new QWidget(this);
    auto *liveLayout = new QVBoxLayout(live);
    liveLayout->setContentsMargins(0, 0, 0, 0);
    liveLayout->setSpacing(2);
    m_magnifier->setObjectName(QStringLiteral("paletteLiveMagnifier"));
    liveLayout->addWidget(m_magnifier);
    m_value->setObjectName(QStringLiteral("paletteLiveValue"));
    m_value->setAlignment(Qt::AlignCenter);
    m_value->setWordWrap(true);
    m_value->setFixedHeight(30);
    liveLayout->addWidget(m_value);
    liveLayout->addStretch();

    m_samples->setObjectName(QStringLiteral("paletteSamples"));
    m_samples->setAccessibleName(tr("已采集颜色"));
    m_samples->setModel(&model);
    m_samples->setItemDelegate(new ColorSwatchDelegate(m_samples));
    m_samples->setFocusPolicy(Qt::NoFocus);
    m_samples->setSelectionMode(QAbstractItemView::NoSelection);
    m_samples->setUniformItemSizes(true);
    m_samples->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_samples->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_samples->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    connect(&model, &QAbstractItemModel::rowsInserted, m_samples, &QListView::scrollToBottom);

    m_layout->setContentsMargins(6, 6, 6, 6);
    m_layout->setSpacing(5);
    m_layout->addWidget(live, 1);
    m_layout->addWidget(m_samples, 1);
    hide();
}

void ColorPalettePanel::place(const QRect &bounds, const QRect &toolbar, const QRect &editor)
{
    const QRect area = bounds.adjusted(panelInset, panelInset, -panelInset, -panelInset);
    const auto spaces = freeSpaces(area, toolbar, editor);
    const bool preferLandscape = area.width() >= 580;

    for (bool landscape : {preferLandscape, !preferLandscape}) {
        const int width = landscape ? landscapeWidth : portraitWidth;
        const int minimumHeight = landscape ? 96 : 120;
        const auto available = std::find_if(spaces.cbegin(), spaces.cend(), [=](const QRect &space) {
            return space.width() >= width && space.height() >= minimumHeight;
        });
        if (available == spaces.cend()) {
            continue;
        }
        const int height = qMin(available->height(), landscape ? landscapeHeight : portraitHeight);
        m_layout->setDirection(landscape ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        m_layout->setStretch(0, landscape ? 1 : 0);
        setGeometry(available->right() - width + 1, available->top(), width, height);
        const bool reveal = isHidden();
        show();
        raise();
        if (reveal) {
            UiMotion::reveal(*this, UiMotion::revealDuration);
        }
        return;
    }
    hide();
}

void ColorPalettePanel::showSample(const QImage &desktop, const QPoint &pixel, ColorFormat format)
{
    m_magnifier->setSample(desktop, pixel);
    m_value->setText(colorValue(desktop.pixelColor(pixel), format));
}
