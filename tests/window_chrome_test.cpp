#include "ui/window_chrome.h"

#include <QtTest>
#include <qt_windows.h>

class WindowChromeTest final : public QObject
{
    Q_OBJECT

private slots:
    void keepsTheFrameHiddenWhenQtChangesWindowFlags();
    void removesNativeEdgesWhileKeepingResizeSupport();
};

void WindowChromeTest::keepsTheFrameHiddenWhenQtChangesWindowFlags()
{
    QWidget window;
    window.setAttribute(Qt::WA_ShowWithoutActivating);
    window.resize(200, 120);
    applyCustomWindowFrame(window);
    constexpr LONG_PTR systemButtons = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    const auto style = [&window] {
        return GetWindowLongPtrW(reinterpret_cast<HWND>(window.winId()), GWL_STYLE);
    };
    QCOMPARE(style() & systemButtons, LONG_PTR(0));

    window.setWindowFlag(Qt::WindowStaysOnTopHint, true);
    QCOMPARE(style() & systemButtons, LONG_PTR(0));
    QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
}

void WindowChromeTest::removesNativeEdgesWhileKeepingResizeSupport()
{
    QWidget window;
    applyCustomWindowFrame(window);
    const auto native = reinterpret_cast<HWND>(window.winId());
    constexpr LONG_PTR edges = WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE;
    const LONG_PTR style = GetWindowLongPtrW(native, GWL_EXSTYLE);
    SetWindowLongPtrW(native, GWL_EXSTYLE, style | edges);

    applyCustomWindowFrame(window);
    QCOMPARE(GetWindowLongPtrW(native, GWL_EXSTYLE) & edges, LONG_PTR(0));
    QVERIFY(GetWindowLongPtrW(native, GWL_STYLE) & WS_THICKFRAME);
}

QTEST_MAIN(WindowChromeTest)
#include "window_chrome_test.moc"
