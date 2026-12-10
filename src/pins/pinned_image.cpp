#include "pinned_image.h"
#include "ui/rounded_surface.h"
#include "capture/text_recognition_panel.h"
#include "ui/motion.h"
#include "ui/tool_icons.h"

#include <QContextMenuEvent>
#include <QDialog>
#include <QGuiApplication>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScreen>
#include <QShortcut>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>

#include <cmath>
#include <utility>

namespace {
constexpr int glowMargin = 12;
const QSize glowPadding(2 * glowMargin, 2 * glowMargin);

class PinMenu final : public QMenu
{
public:
    explicit PinMenu(QWidget *parent) : QMenu(parent)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setStyleSheet(QStringLiteral(R"(
            QMenu { color: palette(window-text); background: transparent; border: none; padding: 6px; font-size: 14px; }
            QMenu::item { min-width: 144px; min-height: 24px; margin: 1px 0; padding: 7px 14px; }
            QMenu::item:selected { color: palette(highlighted-text); background: transparent; }
        )"));
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        {
            QPainter painter(this);
            UiSurface::draw(painter, rect(), 12, palette().alternateBase(), QPen(palette().mid(), 1));
            if (auto *action = activeAction()) {
                UiSurface::draw(painter, actionGeometry(action).adjusted(1, 0, -1, 0), 7,
                                palette().highlight());
            }
        }
        QMenu::paintEvent(event);
    }
};

QRect fitOnScreen(const QRect &placement, const QScreen *screen)
{
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    if (!screen) {
        return placement.adjusted(-glowMargin, -glowMargin, glowMargin, glowMargin);
    }

    const QRect area = screen->availableGeometry();
    const QSize available = (area.size() - glowPadding).expandedTo(QSize(1, 1));
    QSize size = placement.size();
    if (size.width() > available.width() || size.height() > available.height()) {
        size = size.scaled(available, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
    }
    const QSize frame = size + glowPadding;
    const QPoint position(qBound(area.left(), placement.x() - glowMargin,
                                 qMax(area.left(), area.right() - frame.width() + 1)),
                          qBound(area.top(), placement.y() - glowMargin,
                                 qMax(area.top(), area.bottom() - frame.height() + 1)));
    return QRect(position, frame);
}

QRect recognitionGeometry(const QRect &pin, const QScreen *screen)
{
    const QSize preferredSize(440, 296);
    const int gap = 8;
    QPoint position(pin.right() + gap + 1, pin.top());
    if (!screen) {
        return QRect(position, preferredSize);
    }

    const QRect area = screen->availableGeometry();
    const QSize size = preferredSize.boundedTo(area.size());
    if (position.x() > area.right() - size.width() + 1) {
        position.setX(pin.left() - size.width() - gap);
        if (position.x() < area.left()) {
            position.setX(pin.center().x() - size.width() / 2);
        }
    }
    position.setX(qBound(area.left(), position.x(), area.right() - size.width() + 1));
    position.setY(qBound(area.top(), position.y(), area.bottom() - size.height() + 1));
    return QRect(position, size);
}
}

PinnedImage::PinnedImage(QImage image, const QRect &placement)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      m_image(std::move(image)),
      m_contextMenu(new PinMenu(this)),
      m_closeButton(new UiSurface::Button(this, UiSurface::Button::Surface::PinClose, 8))
{
    setWindowTitle(tr("桌面贴图"));
    setAccessibleName(windowTitle());
    setToolTip(tr("滚轮缩放 · 拖动移动 · 右键菜单"));
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setAttribute(Qt::WA_QuitOnClose, false);
    setAttribute(Qt::WA_TranslucentBackground);
    setCursor(Qt::OpenHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    m_closeButton->setObjectName(QStringLiteral("pinClose"));
    m_closeButton->setIcon(toolIcon(ToolGlyph::Cancel, QColor("#f7f7fa")));
    m_closeButton->setAccessibleName(tr("关闭贴图"));
    m_closeButton->setToolTip(m_closeButton->accessibleName());
    m_closeButton->setFixedSize(28, 28);
    m_closeButton->setIconSize(QSize(18, 18));
    m_closeButton->setCursor(Qt::PointingHandCursor);
    m_closeButton->setFocusPolicy(Qt::NoFocus);
    m_closeButton->hide();
    connect(m_closeButton, &QPushButton::clicked, this, &QWidget::close);
    setGeometry(fitOnScreen(placement, QGuiApplication::screenAt(placement.topLeft())));
    m_contextMenu->setWindowFlags(Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    m_contextMenu->addAction(tr("提取文字"), this, &PinnedImage::showRecognition);
    m_contextMenu->addAction(tr("关闭贴图"), this, &QWidget::close);
    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this] { close(); });
}

void PinnedImage::enterEvent(QEnterEvent *event)
{
    QWidget::enterEvent(event);
    m_closeButton->show();
    UiMotion::reveal(*m_closeButton, UiMotion::revealDuration);
}

void PinnedImage::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    m_closeButton->hide();
}

void PinnedImage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    constexpr int inset = glowMargin + 4;
    m_closeButton->move(qMax(0, width() - m_closeButton->width() - inset),
                        qBound(0, inset, qMax(0, height() - m_closeButton->height())));
}

void PinnedImage::contextMenuEvent(QContextMenuEvent *event)
{
    m_contextMenu->popup(event->globalPos());
    event->accept();
}

void PinnedImage::showRecognition()
{
    if (m_recognitionDialog && m_recognitionDialog->isVisible()) {
        m_recognitionDialog->raise();
        m_recognitionDialog->activateWindow();
        return;
    }

    auto *dialog = new QDialog(this, Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    m_recognitionDialog = dialog;
    dialog->setWindowTitle(tr("提取文字"));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setAttribute(Qt::WA_QuitOnClose, false);
    dialog->setAttribute(Qt::WA_TranslucentBackground);
    dialog->setGeometry(recognitionGeometry(frameGeometry(), screen()));

    auto *panel = new TextRecognitionPanel(dialog);
    auto *layout = new QVBoxLayout(dialog);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->addWidget(panel);
    connect(panel, &TextRecognitionPanel::dismissed, dialog, &QDialog::reject);

    panel->recognize(m_image);
    dialog->show();
    dialog->activateWindow();
}

void PinnedImage::setPrimary(bool primary)
{
    if (m_primary != primary) {
        m_primary = primary;
        setAccessibleDescription(primary ? tr("主贴图") : QString());
        update();
    }
}

void PinnedImage::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect(), Qt::transparent);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRectF image = QRectF(rect()).adjusted(glowMargin, glowMargin, -glowMargin, -glowMargin);
    QColor glow(m_primary ? "#74a8ff" : "#35373d");
    const int opacity = m_primary ? 42 : 16;
    for (int radius = glowMargin - 1; radius >= 1; --radius) {
        const qreal intensity = 1.0 - qreal(radius) / glowMargin;
        glow.setAlpha(qRound(1 + opacity * intensity * intensity));
        painter.setPen(QPen(glow, 2));
        painter.drawPath(UiSurface::outline(image.adjusted(-radius, -radius, radius, radius), radius));
    }

    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(image, m_image);

    QLinearGradient rim(image.topLeft(), image.bottomRight());
    rim.setColorAt(0, QColor(m_primary ? "#b6d4ff" : "#848590"));
    rim.setColorAt(1, QColor(m_primary ? "#769dfe" : "#5c5e66"));
    painter.setPen(QPen(rim, 1));
    painter.drawRect(image.adjusted(-0.5, -0.5, 0.5, 0.5));
}

void PinnedImage::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton || event->button() == Qt::RightButton) {
        emit selected();
    }
    if (event->button() == Qt::LeftButton) {
        m_dragOffset = event->globalPosition().toPoint() - frameGeometry().topLeft();
        m_manualMove = !windowHandle()->startSystemMove();
    }
}

void PinnedImage::mouseMoveEvent(QMouseEvent *event)
{
    if (m_manualMove && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragOffset);
    }
}

void PinnedImage::wheelEvent(QWheelEvent *event)
{
    const qreal steps = !event->pixelDelta().isNull() ? event->pixelDelta().y() / 80.0
                                                     : event->angleDelta().y() / 120.0;
    const QRect content = geometry().adjusted(glowMargin, glowMargin, -glowMargin, -glowMargin);
    const QPointF pointer = event->globalPosition();
    const QScreen *display = QGuiApplication::screenAt(pointer.toPoint());
    if (!display) {
        display = screen();
    }
    if (steps == 0 || m_image.isNull() || content.isEmpty() || !display) {
        event->ignore();
        return;
    }

    const QSizeF original(m_image.size());
    const QSize available = (display->availableGeometry().size() - glowPadding).expandedTo(QSize(1, 1));
    const qreal longSide = qMax(original.width(), original.height());
    const qreal current = qMax(content.width(), content.height()) / longSide;
    const qreal maximum = qMin(available.width() / original.width(), available.height() / original.height());
    const qreal minimum = qMin(maximum, qMin(qreal(0.25), 32.0 / longSide));
    const qreal next = qBound(minimum, current * std::pow(1.2, steps), maximum);
    const QSize target = (original * next).toSize().expandedTo(QSize(1, 1));
    if (target != content.size()) {
        const QPointF offset = pointer - content.topLeft();
        const QPointF scaledOffset(offset.x() * target.width() / content.width(),
                                   offset.y() * target.height() / content.height());
        setGeometry(fitOnScreen(QRect((pointer - scaledOffset).toPoint(), target), display));
    }
    event->accept();
}
