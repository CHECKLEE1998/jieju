#include "ui/app_theme.h"
#include "main_window.h"
#include "ui/tool_icons.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Jieju"));
    app.setOrganizationName(QStringLiteral("Jieju"));
    app.setApplicationDisplayName(QStringLiteral("截居"));
    app.setApplicationVersion(QStringLiteral(JIEJU_VERSION));
    app.setQuitOnLastWindowClosed(false);
    applyAppTheme(app);
    app.setWindowIcon(applicationIcon());

    MainWindow window;
    window.show();
    return app.exec();
}
