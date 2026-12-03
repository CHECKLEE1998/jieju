#include "selection_size_editor.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QSpinBox>

SelectionSizeEditor::SelectionSizeEditor(QWidget *parent)
    : QFrame(parent), m_width(new QSpinBox(this)), m_height(new QSpinBox(this))
{
    setObjectName(QStringLiteral("selectionSizeEditor"));
    setAttribute(Qt::WA_NoMousePropagation);
    setCursor(Qt::ArrowCursor);
    setStyleSheet(QStringLiteral(R"(
        QFrame#selectionSizeEditor { background: palette(alternate-base); border: 1px solid palette(mid);
                                     border-radius: 7px; }
        QLabel { color: palette(window-text); }
        QSpinBox { color: palette(text); background: transparent; border: 1px solid transparent;
                   border-radius: 4px; font-size: 13px; font-weight: 600; }
        QSpinBox:hover { background: palette(button); }
        QSpinBox:focus { background: palette(base); border-color: palette(link); }
    )"));

    m_width->setObjectName(QStringLiteral("selectionWidth"));
    m_height->setObjectName(QStringLiteral("selectionHeight"));
    m_width->setAccessibleName(tr("选区宽度（像素）"));
    m_height->setAccessibleName(tr("选区高度（像素）"));
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(5, 3, 7, 3);
    layout->setSpacing(2);
    for (auto *field : {m_width, m_height}) {
        field->setButtonSymbols(QAbstractSpinBox::NoButtons);
        field->setKeyboardTracking(false);
        field->setAlignment(Qt::AlignCenter);
        field->setMinimumWidth(44);
        field->setToolTip(tr("输入像素尺寸，按 Enter 应用"));
        connect(field, &QSpinBox::valueChanged, this, [this] {
            emit resizeRequested(QSize(m_width->value(), m_height->value()));
        });
    }
    layout->addWidget(m_width);
    layout->addWidget(new QLabel(QStringLiteral("×"), this));
    layout->addWidget(m_height);
    layout->addWidget(new QLabel(QStringLiteral("px"), this));
    hide();
}

void SelectionSizeEditor::setDimensions(const QSize &pixels, const QSize &screenPixels)
{
    const QSignalBlocker widthBlock(m_width);
    const QSignalBlocker heightBlock(m_height);
    m_width->setRange(1, screenPixels.width());
    m_height->setRange(1, screenPixels.height());
    m_width->setValue(pixels.width());
    m_height->setValue(pixels.height());
}
