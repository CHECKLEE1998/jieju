#include "annotation_options.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyleOptionSpinBox>
#include <QStylePainter>

#include <array>

namespace {
const std::array<QColor, 3> annotationColors = {QColor("#ff7d85"), QColor("#79e5ad"), QColor("#8bb9ff")};

class AnnotationSpinBox final : public QSpinBox
{
public:
    using QSpinBox::QSpinBox;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QStyleOptionSpinBox option;
        initStyleOption(&option);
        QStylePainter painter(this);
        const auto buttons = QStyle::SC_SpinBoxUp | QStyle::SC_SpinBoxDown;
        QStyleOptionSpinBox field = option;
        field.subControls &= ~buttons;
        painter.drawComplexControl(QStyle::CC_SpinBox, field);

        painter.setRenderHint(QPainter::Antialiasing);
        for (const auto button : {QStyle::SC_SpinBoxUp, QStyle::SC_SpinBoxDown}) {
            const bool up = button == QStyle::SC_SpinBoxUp;
            const bool enabled = isEnabled() && option.stepEnabled.testFlag(up ? StepUpEnabled : StepDownEnabled);
            const bool active = enabled && option.activeSubControls.testFlag(button);
            const QRect rect = style()->subControlRect(QStyle::CC_SpinBox, &option, button, this);
            const QRectF background = QRectF(rect).adjusted(1, 1, -1, -1);
            painter.setPen(Qt::NoPen);
            painter.setBrush(option.palette.brush(active ? QPalette::Midlight : QPalette::Button));
            painter.drawRoundedRect(background, 3, 3);

            const QPointF center = background.center();
            const qreal direction = up ? -1.0 : 1.0;
            const QPointF arrow[] = {center + QPointF(-3.5, -1.5 * direction),
                                     center + QPointF(0, 2 * direction),
                                     center + QPointF(3.5, -1.5 * direction)};
            painter.setPen(QPen(option.palette.color(enabled ? QPalette::Active : QPalette::Disabled,
                                                     QPalette::ButtonText), 1.6,
                                Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.drawPolyline(arrow, 3);
        }
    }
};
}

AnnotationOptions::AnnotationOptions(QWidget *parent)
    : QFrame(parent),
      m_colors(new QButtonGroup(this)),
      m_sizeLabel(new QLabel(tr("字号"), this)),
      m_size(new AnnotationSpinBox(this)),
      m_stroke(new AnnotationSpinBox(this))
{
    setObjectName(QStringLiteral("annotationOptions"));
    setStyleSheet(QStringLiteral(R"(
        QFrame#annotationOptions { border: none; border-top: 1px solid palette(mid); }
        QLabel { color: palette(window-text); }
        QPushButton { border: 2px solid transparent; border-radius: 5px; }
        QPushButton:hover, QPushButton:focus { border-color: palette(link); }
        QPushButton:checked { border-color: palette(window-text); }
        QSpinBox { color: palette(text); background: palette(base); border: 1px solid palette(mid);
                   border-radius: 5px; padding-left: 5px; }
        QSpinBox:focus { border-color: palette(link); }
        QSpinBox::up-button, QSpinBox::down-button { width: 22px; }
    )"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(5, 6, 5, 3);
    layout->setSpacing(7);

    const QString names[] = {QStringLiteral("annotationRed"), QStringLiteral("annotationGreen"),
                             QStringLiteral("annotationBlue")};
    const QString labels[] = {tr("红色"), tr("绿色"), tr("蓝色")};
    for (int i = 0; i < int(annotationColors.size()); ++i) {
        auto *button = new QPushButton(this);
        button->setObjectName(names[i]);
        button->setAccessibleName(labels[i]);
        button->setToolTip(labels[i]);
        button->setCheckable(true);
        button->setFixedSize(33, 33);
        button->setCursor(Qt::PointingHandCursor);
        button->setStyleSheet(QStringLiteral("QPushButton { background-color: %1; }"
                                             "QPushButton:hover { background-color: %1; }").arg(annotationColors[i].name()));
        m_colors->addButton(button, i);
        layout->addWidget(button);
    }
    layout->addStretch();
    m_size->setObjectName(QStringLiteral("annotationTextSize"));
    m_size->setAccessibleName(m_sizeLabel->text());
    m_size->setRange(10, 96);
    m_size->setFixedSize(68, 35);
    m_size->setKeyboardTracking(false);
    m_stroke->setObjectName(QStringLiteral("annotationStroke"));
    auto *strokeLabel = new QLabel(tr("粗细"), this);
    m_stroke->setAccessibleName(strokeLabel->text());
    m_stroke->setRange(1, 18);
    m_stroke->setFixedSize(68, 35);
    m_stroke->setKeyboardTracking(false);
    layout->addWidget(m_sizeLabel);
    layout->addWidget(m_size);
    layout->addWidget(strokeLabel);
    layout->addWidget(m_stroke);

    m_colors->button(2)->setChecked(true);
    connect(m_colors, &QButtonGroup::idClicked, this, &AnnotationOptions::styleChanged);
    connect(m_size, &QSpinBox::valueChanged, this, &AnnotationOptions::styleChanged);
    connect(m_stroke, &QSpinBox::valueChanged, this, &AnnotationOptions::styleChanged);
    hide();
}

void AnnotationOptions::showStyle(AnnotationTool tool, const AnnotationStyle &style)
{
    if (tool == AnnotationTool::None) {
        hide();
        return;
    }
    const QSignalBlocker sizeBlock(m_size);
    const QSignalBlocker strokeBlock(m_stroke);
    for (int i = 0; i < int(annotationColors.size()); ++i) {
        if (annotationColors[i] == style.color) {
            m_colors->button(i)->setChecked(true);
        }
    }
    m_size->setValue(style.textSize);
    const bool text = tool == AnnotationTool::Text;
    m_stroke->setRange(1, text ? 6 : 18);
    m_stroke->setValue(style.stroke);
    m_sizeLabel->setVisible(text);
    m_size->setVisible(text);
    show();
}

AnnotationStyle AnnotationOptions::style() const
{
    return {annotationColors[size_t(m_colors->checkedId())], m_size->value(), m_stroke->value()};
}
