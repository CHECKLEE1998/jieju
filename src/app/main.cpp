#include "ui/app_theme.h"
#include "main_window.h"
#include "ui/tool_icons.h"

#include <QApplication>

#ifdef Q_OS_WIN
#include <QMessageBox>
#include <QWinEventNotifier>
#include <qt_windows.h>

#include <memory>
#endif

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Jieju"));
    app.setOrganizationName(QStringLiteral("Jieju"));
    app.setApplicationDisplayName(QStringLiteral("截居"));
    app.setApplicationVersion(QStringLiteral(JIEJU_VERSION));
    app.setQuitOnLastWindowClosed(false);
    const bool startInTray = app.arguments().contains(QStringLiteral("--background"));

#ifdef Q_OS_WIN
    // 自动重置事件同时标识已有实例并传递唤起请求，主窗口初始化前收到的请求也会保留。
    const HANDLE event = CreateEventW(nullptr, FALSE, FALSE, L"Local\\Jieju.ShowMainWindow");
    const DWORD status = GetLastError();
    const std::unique_ptr<void, decltype(&CloseHandle)> activationEvent(event, CloseHandle);
    if (!activationEvent) {
        QMessageBox::warning(nullptr, app.applicationDisplayName(), QObject::tr("无法启动截居，请重试。"));
        return 1;
    }
    if (status == ERROR_ALREADY_EXISTS) {
        if (startInTray) {
            return 0;
        }
        return SetEvent(activationEvent.get()) ? 0 : 1;
    }
#endif

    applyAppTheme(app);
    app.setWindowIcon(applicationIcon());

    MainWindow window;
#ifdef Q_OS_WIN
    QWinEventNotifier activation(activationEvent.get());
    QObject::connect(&activation, &QWinEventNotifier::activated, &window, &MainWindow::showHome);
#endif
    window.start(startInTray);
    return app.exec();
}
