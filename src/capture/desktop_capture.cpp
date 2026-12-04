#include "desktop_capture.h"
#include "color_palette_panel.h"
#include "scroll_capture.h"
#include "selection_overlay.h"
#include "window_targets.h"

#include <QCursor>
#include <QGuiApplication>
#include <QPointer>
#include <QScreen>

#include <utility>

namespace {
QImage grabScreen(QScreen *screen)
{
    if (!screen) {
        return {};
    }

    QImage image = screen->grabWindow(0).toImage();
    image.setDevicePixelRatio(1);
    return image;
}
}

DesktopCapture::DesktopCapture(QObject *parent)
    : QObject(parent)
{
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &DesktopCapture::cancelSelection);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &DesktopCapture::cancelSelection);
}

DesktopCapture::~DesktopCapture() = default;

void DesktopCapture::selectRegion()
{
    if (!m_overlays.empty() || m_scrollCapture) {
        return;
    }

    SelectionOverlay *activeOverlay = nullptr;
    const QPoint pointer = QCursor::pos();
    const auto colorPalette = std::make_shared<ColorPaletteModel>();

    // 先抓取所有屏幕，再显示遮罩，避免遮罩出现在另一块屏幕的截图中。
    for (QScreen *screen : QGuiApplication::screens()) {
        QImage image = grabScreen(screen);
        if (image.isNull()) {
            continue;
        }

        auto overlay = std::make_unique<SelectionOverlay>(screen, std::move(image),
                                                          screenshotWindowTargets(screen), colorPalette);
        connect(overlay.get(), &SelectionOverlay::selectionReady, this, [this, selected = overlay.get()] {
            for (const auto &other : m_overlays) {
                if (other.get() != selected) {
                    other->clearSelection(true);
                }
            }
        });
        connect(overlay.get(), &SelectionOverlay::colorFormatChanged, this, [this](ColorFormat format) {
            for (const auto &screenOverlay : m_overlays) {
                screenOverlay->setColorFormat(format);
            }
        });
        connect(overlay.get(), &SelectionOverlay::captured, this, [this](const QImage &crop) {
            if (!m_overlays.empty()) {
                m_overlays.clear();
                emit captured(crop);
            }
        }, Qt::QueuedConnection);
        connect(overlay.get(), &SelectionOverlay::capturedAndContinue, this, [this](const QImage &crop) {
            if (!m_overlays.empty()) {
                m_overlays.clear();
                emit capturedAndContinue(crop);
            }
        }, Qt::QueuedConnection);
        connect(overlay.get(), &SelectionOverlay::savedToDirectory, this, [this](const QString &path) {
            if (!m_overlays.empty()) {
                m_overlays.clear();
                emit savedToDirectory(path);
            }
        }, Qt::QueuedConnection);
        connect(overlay.get(), &SelectionOverlay::pinned, this, [this](const QImage &crop, const QRect &geometry) {
            if (!m_overlays.empty()) {
                m_overlays.clear();
                emit pinned(crop, geometry);
            }
        }, Qt::QueuedConnection);
        connect(overlay.get(), &SelectionOverlay::cancelled, this, &DesktopCapture::cancelSelection,
                Qt::QueuedConnection);
        connect(overlay.get(), &SelectionOverlay::scrollRequested, this,
                [this, display = QPointer<QScreen>(screen)](const QRect &geometry) {
            if (!m_overlays.empty()) {
                startScrollCapture(display, geometry);
            }
        }, Qt::QueuedConnection);

        if (screen->geometry().contains(pointer)) {
            activeOverlay = overlay.get();
        }
        m_overlays.push_back(std::move(overlay));
    }

    if (m_overlays.empty()) {
        emit failed(tr("无法读取屏幕内容，请重试。"));
        return;
    }

    for (const auto &overlay : m_overlays) {
        overlay->show();
    }
    (activeOverlay ? activeOverlay : m_overlays.front().get())->activateWindow();
}

void DesktopCapture::cancelSelection()
{
    if (!m_overlays.empty() || m_scrollCapture) {
        m_overlays.clear();
        m_scrollCapture.reset();
        emit cancelled();
    }
}

void DesktopCapture::startScrollCapture(QScreen *screen, const QRect &geometry)
{
    m_overlays.clear();
    if (!screen) {
        emit failed(tr("找不到长截图所在的屏幕。"));
        return;
    }
    m_scrollCapture = std::make_unique<ScrollCapture>(screen, geometry);
    connect(m_scrollCapture.get(), &ScrollCapture::captured, this, [this](const QImage &image) {
        if (m_scrollCapture) {
            m_scrollCapture.reset();
            emit captured(image);
        }
    }, Qt::QueuedConnection);
    connect(m_scrollCapture.get(), &ScrollCapture::cancelled, this, &DesktopCapture::cancelSelection,
            Qt::QueuedConnection);
    connect(m_scrollCapture.get(), &ScrollCapture::failed, this, [this](const QString &message) {
        if (m_scrollCapture) {
            m_scrollCapture.reset();
            emit failed(message);
        }
    }, Qt::QueuedConnection);
    m_scrollCapture->start();
}
