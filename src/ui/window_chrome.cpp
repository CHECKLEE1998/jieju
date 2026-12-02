#include "window_chrome.h"
#include "tool_icons.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPushButton>
#include <QWindow>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <windowsx.h>
#endif

QPushButton *WindowHeader::makeCloseButton()
{
    auto *close = new QPushButton(toolIcon(ToolGlyph::Cancel, QColor("#e0e1e6")), QString(), this);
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

void applyCustomWindowFrame(QWidget &window)
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        const auto native = reinterpret_cast<HWND>(window.winId());
        constexpr LONG_PTR nativeControls = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
        const LONG_PTR style = GetWindowLongPtr(native, GWL_STYLE);
        // DWM 仍会依据窗口样式显示系统标题栏按钮，移除相应样式并保留缩放边缘。
        SetWindowLongPtr(native, GWL_STYLE, style & ~nativeControls);
        SetWindowPos(native, nullptr, 0, 0, 0, 0,
                     SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        return;
    }
#endif
    window.setWindowFlag(Qt::FramelessWindowHint);
}

bool handleCustomWindowFrame(const void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    const auto &native = *static_cast<const MSG *>(message);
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
        if (!IsZoomed(native.hwnd) && GetWindowRect(native.hwnd, &window)) {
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
#endif
    return false;
}
