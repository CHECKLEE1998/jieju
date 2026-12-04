#include "window_chrome.h"
#include "tool_icons.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPushButton>
#include <QWindow>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#include <windowsx.h>

namespace {
DWORD customFrameStyle(DWORD style, bool resizable)
{
    constexpr DWORD frameBits = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME;
    return (style & ~frameBits) | (resizable ? WS_THICKFRAME : 0);
}

DWORD customFrameExStyle(DWORD style)
{
    constexpr DWORD edgeBits = WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE;
    return style & ~edgeBits;
}
}
#endif

QPushButton *WindowHeader::makeCloseButton()
{
    auto *close = new QPushButton(this);
    setThemedToolIcon(*close, ToolGlyph::Cancel);
    close->setObjectName(QStringLiteral("windowClose"));
    close->setAccessibleName(tr("关闭窗口"));
    close->setToolTip(close->accessibleName());
    close->setFixedSize(38, 38);
    close->setCursor(Qt::PointingHandCursor);
    connect(close, &QPushButton::clicked, window(), &QWidget::close);
    return close;
}

void WindowHeader::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        if (auto *handle = window()->windowHandle(); handle && handle->startSystemMove()) {
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void applyCustomWindowFrame(QWidget &window, bool resizable)
{
    constexpr Qt::WindowFlags titleButtons = Qt::WindowTitleHint | Qt::WindowSystemMenuHint
        | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint | Qt::WindowContextHelpButtonHint;
    const auto flags = window.windowFlags();
    const auto customFlags = (flags & ~titleButtons) | Qt::FramelessWindowHint | Qt::CustomizeWindowHint;
    if (flags != customFlags) {
        window.setWindowFlags(customFlags);
    }
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        const auto native = reinterpret_cast<HWND>(window.winId());
        const DWORD style = DWORD(GetWindowLongPtr(native, GWL_STYLE));
        const DWORD desired = customFrameStyle(style, resizable);
        if (style != desired) {
            SetWindowLongPtr(native, GWL_STYLE, LONG_PTR(desired));
        }
        const DWORD extendedStyle = DWORD(GetWindowLongPtr(native, GWL_EXSTYLE));
        const DWORD desiredExtendedStyle = customFrameExStyle(extendedStyle);
        if (extendedStyle != desiredExtendedStyle) {
            SetWindowLongPtr(native, GWL_EXSTYLE, LONG_PTR(desiredExtendedStyle));
        }
        // 保留系统阴影和圆角，同时去掉 Windows 11 绘制的主题色窗口外线。
        constexpr DWORD cornerPreferenceAttribute = 33;
        constexpr DWORD borderColorAttribute = 34;
        constexpr DWORD roundCorners = 2;
        constexpr COLORREF noBorder = 0xfffffffe;
        DwmSetWindowAttribute(native, cornerPreferenceAttribute, &roundCorners, sizeof(roundCorners));
        DwmSetWindowAttribute(native, borderColorAttribute, &noBorder, sizeof(noBorder));
        SetWindowPos(native, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
#else
    Q_UNUSED(resizable);
#endif
}

bool handleCustomWindowFrame(const void *message, qintptr *result, bool resizable)
{
#ifdef Q_OS_WIN
    const auto &native = *static_cast<const MSG *>(message);
    if (native.message == WM_STYLECHANGING) {
        auto &style = *reinterpret_cast<STYLESTRUCT *>(native.lParam);
        if (int(native.wParam) == GWL_STYLE) {
            style.styleNew = customFrameStyle(style.styleNew, resizable);
        } else if (int(native.wParam) == GWL_EXSTYLE) {
            style.styleNew = customFrameExStyle(style.styleNew);
        }
        return false;
    }
    if (native.message == WM_NCCALCSIZE) {
        if (IsZoomed(native.hwnd)) {
            auto &client = native.wParam
                ? reinterpret_cast<NCCALCSIZE_PARAMS *>(native.lParam)->rgrc[0]
                : *reinterpret_cast<RECT *>(native.lParam);
            MONITORINFO screen{sizeof(MONITORINFO)};
            if (GetMonitorInfo(MonitorFromRect(&client, MONITOR_DEFAULTTONEAREST), &screen)) {
                client = screen.rcWork;
            }
        }
        *result = 0;
        return true;
    }
    if (native.message == WM_NCHITTEST) {
        RECT window{};
        if (resizable && !IsZoomed(native.hwnd) && GetWindowRect(native.hwnd, &window)) {
            const LONG margin = MulDiv(14, GetDpiForWindow(native.hwnd), 96);
            const LONG x = GET_X_LPARAM(native.lParam);
            const LONG y = GET_Y_LPARAM(native.lParam);
            const int column = x < window.left + margin ? 0 : (x >= window.right - margin ? 2 : 1);
            const int row = y < window.top + margin ? 0 : (y >= window.bottom - margin ? 2 : 1);
            constexpr qintptr hit[3][3] = {
                {HTTOPLEFT, HTTOP, HTTOPRIGHT}, {HTLEFT, HTCLIENT, HTRIGHT}, {HTBOTTOMLEFT, HTBOTTOM, HTBOTTOMRIGHT}
            };
            *result = hit[row][column];
        } else {
            *result = HTCLIENT;
        }
        return true;
    }
#else
    Q_UNUSED(message);
    Q_UNUSED(result);
    Q_UNUSED(resizable);
#endif
    return false;
}
