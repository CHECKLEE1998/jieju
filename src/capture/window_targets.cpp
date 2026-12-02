#include "window_targets.h"

#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <QScreen>
#include <QString>
#include <qt_windows.h>
#include <dwmapi.h>

#include <string_view>

namespace {
struct MonitorMatch {
    QString name;
    QPoint origin;
    RECT bounds{};
};

BOOL CALLBACK matchMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    auto &match = *reinterpret_cast<MonitorMatch *>(data);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
        return TRUE;
    }
    if (match.name.compare(QString::fromWCharArray(info.szDevice), Qt::CaseInsensitive) == 0) {
        match.bounds = info.rcMonitor;
        return FALSE;
    }

    // Qt 可能返回显示器的友好名称。Windows 下 Qt 缩放屏幕尺寸时保留原点。
    if (match.origin == QPoint(info.rcMonitor.left, info.rcMonitor.top)) {
        match.bounds = info.rcMonitor;
    }
    return TRUE;
}

bool isShellOrTooltip(HWND window)
{
    wchar_t name[256]{};
    const std::wstring_view windowClass(name, GetClassNameW(window, name, ARRAYSIZE(name)));
    return windowClass == L"Progman" || windowClass == L"WorkerW" || windowClass == L"Shell_TrayWnd"
        || windowClass == L"Shell_SecondaryTrayWnd" || windowClass == L"tooltips_class32";
}

bool isTransparent(HWND window)
{
    const LONG_PTR style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!(style & WS_EX_LAYERED)) {
        return false;
    }
    if (style & WS_EX_TRANSPARENT) {
        return true;
    }

    BYTE opacity = 0;
    DWORD flags = 0;
    return GetLayeredWindowAttributes(window, nullptr, &opacity, &flags) && (flags & LWA_ALPHA) && opacity == 0;
}

RECT visibleFrame(HWND window)
{
    if (!IsWindowVisible(window) || IsIconic(window) || (GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD)
        || window == GetShellWindow() || isShellOrTooltip(window) || isTransparent(window)) {
        return {};
    }

    DWORD cloaked = 0;
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
        return {};
    }

    RECT bounds{};
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds)))
        && !IsRectEmpty(&bounds)) {
        return bounds;
    }
    return GetWindowRect(window, &bounds) ? bounds : RECT{};
}

struct WindowTargets {
    RECT monitor;
    QRectF screen;
    qreal scale;
    QList<QRectF> rectangles;
};

BOOL CALLBACK collectWindow(HWND window, LPARAM data)
{
    auto &targets = *reinterpret_cast<WindowTargets *>(data);
    const RECT bounds = visibleFrame(window);
    const qreal minimumSize = 16 * targets.scale;
    if (bounds.right - bounds.left < minimumSize || bounds.bottom - bounds.top < minimumSize) {
        return TRUE;
    }

    RECT clipped{};
    if (IntersectRect(&clipped, &bounds, &targets.monitor)) {
        const QRectF local((clipped.left - targets.monitor.left) / targets.scale,
                           (clipped.top - targets.monitor.top) / targets.scale,
                           (clipped.right - clipped.left) / targets.scale,
                           (clipped.bottom - clipped.top) / targets.scale);
        const QRectF visible = local.intersected(targets.screen);
        if (!visible.isEmpty()) {
            targets.rectangles.append(visible);
        }
    }
    return TRUE;
}
}
#endif

QList<QRectF> screenshotWindowTargets(QScreen *screen)
{
#ifdef Q_OS_WIN
    if (!screen || QGuiApplication::platformName() != QStringLiteral("windows")) {
        return {};
    }

    MonitorMatch match{screen->name(), screen->geometry().topLeft()};
    EnumDisplayMonitors(nullptr, nullptr, matchMonitor, reinterpret_cast<LPARAM>(&match));
    if (IsRectEmpty(&match.bounds)) {
        return {};
    }

    WindowTargets targets{match.bounds, QRectF(QPointF(), screen->size()), screen->devicePixelRatio(), {}};
    EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&targets));
    return targets.rectangles;
#else
    Q_UNUSED(screen);
    return {};
#endif
}
