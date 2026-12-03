#include "scroll_capture.h"

#include <QDialog>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QRegion>
#include <QScreen>
#include <QVBoxLayout>

#include <array>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

namespace {
constexpr int previewGap = 8;
constexpr int sampleInterval = 90;
constexpr int firstFrameDelay = 120;
constexpr auto floatingWindow = Qt::Tool | Qt::FramelessWindowHint
    | Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint;
#ifdef Q_OS_WIN
constexpr int escapeHotKey = 0x4a53;
#endif

struct PreviewPlacement
{
    QScreen *screen = nullptr;
    QRect geometry;
};

class ScrollPreview final : public QDialog
{
public:
    ScrollPreview() : QDialog(nullptr, floatingWindow)
    {
        setAttribute(Qt::WA_TranslucentBackground);
    }

private:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(palette().color(QPalette::Mid));
        painter.setBrush(palette().alternateBase());
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 12, 12);
    }
};

QRect placeOutside(const QRect &space, const QRect &anchor, const QSize &size)
{
    if (space.width() < size.width() || space.height() < size.height()) {
        return {};
    }
    const int x = qBound(space.left(), anchor.center().x() - size.width() / 2, space.right() + 1 - size.width());
    const int y = qBound(space.top(), anchor.top(), space.bottom() + 1 - size.height());
    return QRect(QPoint(x, y), size);
}

PreviewPlacement findPreviewPlacement(QScreen *captureScreen, const QRect &region)
{
    auto screens = QGuiApplication::screens();
    screens.removeAll(captureScreen);
    screens.prepend(captureScreen);
    const QRect reserved = region.adjusted(-previewGap, -previewGap, previewGap, previewGap);
    const std::array<QSize, 3> sizes{QSize(228, 316), QSize(186, 218), QSize(240, 154)};
    for (const QSize &size : sizes) {
        for (QScreen *screen : screens) {
            const QRect bounds = screen->availableGeometry().adjusted(4, 4, -4, -4);
            if (!bounds.intersects(reserved)) {
                const QRect placement = placeOutside(bounds, region, size);
                if (placement.isValid()) {
                    return {screen, placement};
                }
                continue;
            }
            const std::array<QRect, 4> spaces{
                bounds.intersected(QRect(QPoint(reserved.right() + 1, bounds.top()), bounds.bottomRight())),
                bounds.intersected(QRect(bounds.topLeft(), QPoint(reserved.left() - 1, bounds.bottom()))),
                bounds.intersected(QRect(QPoint(bounds.left(), reserved.bottom() + 1), bounds.bottomRight())),
                bounds.intersected(QRect(bounds.topLeft(), QPoint(bounds.right(), reserved.top() - 1))),
            };
            for (const QRect &space : spaces) {
                const QRect placement = placeOutside(space, region, size);
                if (placement.isValid()) {
                    return {screen, placement};
                }
            }
        }
    }
    return {};
}

void showOnScreen(QWidget &window, QScreen *screen, const QRect &geometry)
{
    window.setAttribute(Qt::WA_ShowWithoutActivating);
    window.setScreen(screen);
    window.setGeometry(geometry);
    window.show();
}

std::unique_ptr<QWidget> showOutline(QScreen *screen, const QRect &region)
{
    const QRect inner = region.adjusted(-2, -2, 2, 2);
    const QRect outer = inner.adjusted(-2, -2, 2, 2).intersected(screen->geometry());
    const QRegion border = QRegion(outer).subtracted(inner).translated(-outer.topLeft());
    if (border.isEmpty()) {
        return {};
    }
    // 挖空选区并让边框忽略输入，鼠标与滚轮仍直接作用于原窗口。
    auto outline = std::make_unique<QWidget>(nullptr, floatingWindow | Qt::WindowTransparentForInput
                                                        | Qt::WindowDoesNotAcceptFocus);
    outline->setMask(border);
    QPalette palette = outline->palette();
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#66a7ff")));
    outline->setPalette(palette);
    outline->setAutoFillBackground(true);
    showOnScreen(*outline, screen, outer);
    return outline;
}
}

ScrollCapture::ScrollCapture(QScreen *screen, const QRect &globalRegion, QObject *parent)
    : QObject(parent), m_screen(screen), m_region(globalRegion)
{
    m_timer.setInterval(sampleInterval);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &ScrollCapture::sample);
}

ScrollCapture::~ScrollCapture()
{
    stop();
}

void ScrollCapture::start()
{
    if (m_preview || m_finished) {
        return;
    }
    if (!m_screen || !m_screen->geometry().contains(m_region) || m_region.isEmpty()) {
        stop();
        emit failed(tr("无法读取选区，请重新框选。"));
        return;
    }
    const auto placement = findPreviewPlacement(m_screen, m_region);
    if (!placement.screen) {
        stop();
        emit failed(tr("选区外没有空间显示预览。请缩小选区，或在另一块屏幕留出空间。"));
        return;
    }

    m_outline = showOutline(m_screen, m_region);
    showPreview(placement.screen, placement.geometry);
#ifdef Q_OS_WIN
    const auto previewWindow = reinterpret_cast<HWND>(m_preview->winId());
    m_escapeRegistered = RegisterHotKey(previewWindow, escapeHotKey, MOD_NOREPEAT, VK_ESCAPE);
    if (m_escapeRegistered) {
        qGuiApp->installNativeEventFilter(this);
    }
#endif
    connect(m_screen, &QScreen::geometryChanged, this, [this] {
        if (!m_finished) {
            stop();
            emit failed(tr("屏幕大小已改变，请重新开始长截图。"));
        }
    });
    QTimer::singleShot(firstFrameDelay, this, [this] {
        if (!m_finished) {
            m_timer.start();
            sample();
        }
    });
}

bool ScrollCapture::nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        const auto *event = static_cast<const MSG *>(message);
        if (event->message == WM_HOTKEY && event->wParam == escapeHotKey
            && event->hwnd == reinterpret_cast<HWND>(m_preview->winId())) {
            if (result) {
                *result = 0;
            }
            QTimer::singleShot(0, this, &ScrollCapture::cancel);
            return true;
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
    Q_UNUSED(result);
#endif
    return false;
}

void ScrollCapture::showPreview(QScreen *screen, const QRect &geometry)
{
    auto panel = std::make_unique<ScrollPreview>();
    panel->setObjectName(QStringLiteral("scrollCapturePreview"));
    panel->setWindowTitle(tr("长截图"));
    panel->setStyleSheet(QStringLiteral(R"(
        QLabel#scrollCaptureImage { background: palette(base); border: 1px solid palette(mid); border-radius: 6px; }
        QPushButton#scrollCaptureCancel { color: palette(button-text); background: palette(button); border-color: palette(mid); }
        QPushButton#scrollCaptureCancel:hover { background: palette(midlight); }
        QPushButton#scrollCaptureCancel:pressed { background: palette(highlight); }
        QPushButton#scrollCaptureCancel:focus { border-color: palette(link); }
        QPushButton#scrollCaptureConfirm:enabled { background: palette(highlight); border-color: palette(link); }
        QPushButton#scrollCaptureConfirm:hover { background: palette(midlight); }
        QPushButton#scrollCaptureConfirm:focus { border-color: palette(link); }
    )"));

    auto *layout = new QVBoxLayout(panel.get());
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(5);
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("长截图"), panel.get());
    title->setObjectName(QStringLiteral("previewTitle"));
    m_dimensions = new QLabel(panel.get());
    m_dimensions->setObjectName(QStringLiteral("dimensions"));
    header->addWidget(title);
    header->addStretch();
    header->addWidget(m_dimensions);
    layout->addLayout(header);

    m_image = new QLabel(panel.get());
    m_image->setObjectName(QStringLiteral("scrollCaptureImage"));
    m_image->setAccessibleName(tr("长截图预览"));
    m_image->setAlignment(Qt::AlignCenter);
    m_image->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    m_image->setMinimumHeight(20);
    layout->addWidget(m_image, 1);

    m_status = new QLabel(tr("正在读取选区…"), panel.get());
    m_status->setObjectName(QStringLiteral("status"));
    m_status->setWordWrap(true);
    m_status->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_status->setFixedHeight(m_status->fontMetrics().lineSpacing() * 2 + 2);
    layout->addWidget(m_status);

    auto *actions = new QHBoxLayout;
    auto *cancelButton = new QPushButton(tr("取消"), panel.get());
    cancelButton->setObjectName(QStringLiteral("scrollCaptureCancel"));
    cancelButton->setProperty("glassButton", true);
    actions->addWidget(cancelButton);
    m_confirm = new QPushButton(tr("完成"), panel.get());
    m_confirm->setObjectName(QStringLiteral("scrollCaptureConfirm"));
    m_confirm->setProperty("glassButton", true);
    m_confirm->setEnabled(false);
    actions->addWidget(m_confirm);
    layout->addLayout(actions);
    connect(cancelButton, &QPushButton::clicked, this, &ScrollCapture::cancel);
    connect(m_confirm, &QPushButton::clicked, this, &ScrollCapture::confirm);
    connect(panel.get(), &QDialog::rejected, this, &ScrollCapture::cancel);

    m_preview = std::move(panel);
    m_preview->setFixedSize(geometry.size());
    showOnScreen(*m_preview, screen, geometry);
}

void ScrollCapture::sample()
{
    if (!m_screen) {
        stop();
        emit failed(tr("显示器已断开，请重新开始长截图。"));
        return;
    }
    const QRect local = m_region.translated(-m_screen->geometry().topLeft());
    const QImage frame = m_screen->grabWindow(0, local.x(), local.y(), local.width(), local.height()).toImage();
    using Result = ScrollStitcher::FrameResult;
    switch (m_stitcher.addFrame(frame)) {
    case Result::Started:
    case Result::Appended:
        m_unmatchedFrames = 0;
        refreshPreview();
        break;
    case Result::Unchanged:
        if (m_unmatchedFrames > 0) {
            m_unmatchedFrames = 0;
            m_status->setText(tr("在选区内缓慢向下滚动。"));
        }
        break;
    case Result::Upward:
        m_unmatchedFrames = 1;
        m_status->setText(tr("已向上滚动。请回到上次位置，再向下滚动。"));
        break;
    case Result::NoOverlap:
        if (++m_unmatchedFrames >= 4) {
            m_unmatchedFrames = 4;
            m_status->setText(tr("未找到重叠内容。请滚回上次位置，再慢慢向下。"));
        }
        break;
    case Result::LimitReached:
        m_timer.stop();
        if (m_stitcher.size().isEmpty()) {
            stop();
            emit failed(tr("选区太大，请缩小后重试。"));
        } else {
            m_status->setText(tr("已达到长度上限，可以完成截图。"));
        }
        break;
    case Result::Invalid:
        if (m_stitcher.size().isEmpty()) {
            stop();
            emit failed(tr("无法读取选区，请重新框选较大的区域。"));
        } else {
            m_unmatchedFrames = 4;
            m_status->setText(tr("暂时无法读取选区。"));
        }
        break;
    }
}

void ScrollCapture::refreshPreview()
{
    const QSize pixels = m_stitcher.size();
    m_dimensions->setText(tr("%1 × %2").arg(pixels.width()).arg(pixels.height()));
    const qreal scale = m_image->devicePixelRatioF();
    auto thumbnail = m_stitcher.preview((m_image->size() - QSize(4, 4)) * scale);
    thumbnail.setDevicePixelRatio(scale);
    m_image->setPixmap(QPixmap::fromImage(thumbnail));
    m_status->setText(tr("在选区内缓慢向下滚动。"));
    m_confirm->setEnabled(true);
}

void ScrollCapture::confirm()
{
    if (m_finished) {
        return;
    }
    if (m_timer.isActive()) {
        sample();
        if (m_finished) {
            return;
        }
    }
    const QImage image = m_stitcher.image();
    stop();
    if (image.isNull()) {
        emit failed(tr("无法生成长截图，请缩小选区后重试。"));
    } else {
        emit captured(image);
    }
}

void ScrollCapture::cancel()
{
    if (!m_finished) {
        stop();
        emit cancelled();
    }
}

void ScrollCapture::stop()
{
    m_finished = true;
    m_timer.stop();
#ifdef Q_OS_WIN
    if (m_escapeRegistered) {
        qGuiApp->removeNativeEventFilter(this);
        UnregisterHotKey(reinterpret_cast<HWND>(m_preview->winId()), escapeHotKey);
        m_escapeRegistered = false;
    }
#endif
    if (m_preview) {
        m_preview->hide();
    }
    if (m_outline) {
        m_outline->hide();
    }
}
