#include "app_theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QPainter>
#include <QProxyStyle>
#include <QStyleHints>
#include <QWidget>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace {
class AppStyle final : public QProxyStyle
{
public:
    using QProxyStyle::QProxyStyle;

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        if (hint == SH_Button_FocusPolicy) {
            return Qt::TabFocus;
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::MouseButtonPress) {
            if (auto *button = qobject_cast<QAbstractButton *>(object); button && button->hasFocus()) {
                button->clearFocus();
            }
        }
        return QProxyStyle::eventFilter(object, event);
    }
};

constexpr auto appStyle = R"(
    QLabel#appTitle { color: #f1f1f3; font-size: 21px; font-weight: 600; }
    QLabel#shortcutKey { color: #b8b9bf; font-size: 13px; }
    QFrame#previewPanel, QFrame#historyPanel { background: rgba(29, 30, 33, 206); border-radius: 13px;
        border: 1px solid rgba(220, 222, 229, 38); }
    QLabel#previewTitle, QLabel#historyTitle { color: #f1f1f3; font-size: 14px; font-weight: 600; }
    QLabel#dimensions { color: #c4c5cb; font-size: 12px; }
    QLabel#status, QLabel#settingsHint, QLabel#historyEmpty { color: #b8b9bf; font-size: 13px; }
    QLabel#settingsError { color: #ffc2bc; font-size: 13px; }
    QLabel#settingsTitle { color: #f1f1f3; font-size: 15px; font-weight: 600; }
    QProgressBar#updateProgress { color: #f1f1f3; background: #24262b; border: none; border-radius: 5px; }
    QProgressBar#updateProgress::chunk { background: #34527c; border-radius: 5px; }
    QListView#historyList { background: rgba(23, 24, 27, 198); color: #e6e7eb;
        border: none; border-radius: 8px; outline: none; padding: 3px; }
    QListView#historyList::item { min-height: 45px; padding: 3px 65px 3px 6px; border-radius: 6px;
        border: 1px solid transparent; }
    QListView#historyList::item:hover { background: #293549; }
    QListView#historyList::item:selected { color: #f1f1f3; background: #34373f; }
    QListView#historyList::item:focus { border-color: #789bcf; }
    QPushButton#clearHistory { color: #c9cbd2; background: transparent; border: 1px solid transparent;
        border-radius: 6px; padding: 3px 8px; font-size: 13px; }
    QToolButton[historyAction="true"]:hover { background: #334662; }
    QPushButton#clearHistory:focus { border-color: #86b7ff; }
    QToolButton[historyAction="true"] { background: transparent; border: none; border-radius: 6px; }

    QPushButton[glassButton="true"], QDialogButtonBox QPushButton {
        background: rgba(210, 213, 221, 18); color: #e6e7eb;
        border: 1px solid rgba(232, 234, 241, 37); border-radius: 8px;
        padding: 0 12px; font-size: 14px; min-height: 38px; }
    QPushButton[glassButton="true"]:hover, QDialogButtonBox QPushButton:hover {
        background: rgba(148, 185, 249, 45); border-color: #6489bf; }
    QPushButton[glassButton="true"]:pressed, QDialogButtonBox QPushButton:pressed {
        background: rgba(148, 185, 249, 63); }
    QPushButton#saveShortcut { background: #383a42; color: #f2f3f5;
        border-color: #666a76; font-weight: 600; }
    QPushButton#saveShortcut:hover { background: #34486a; }
    QPushButton#saveShortcut:pressed { background: #2e3f5c; }
    QPushButton[glassButton="true"]:focus, QDialogButtonBox QPushButton:focus,
    QPushButton#saveShortcut:focus { border: 2px solid #86b7ff; padding: 0 11px; }
    QPushButton#windowClose:hover, QPushButton#clearHistory:hover,
    QToolButton#deleteHistoryEntry:hover, QPushButton#confirmClearHistory:hover {
        color: #fff5f5; background: #E81123; border-color: #E81123; }
    QPushButton#windowClose:hover:pressed,
    QPushButton#clearHistory:hover:pressed, QToolButton#deleteHistoryEntry:hover:pressed,
    QPushButton#confirmClearHistory:hover:pressed { background: #c50f1f; border-color: #c50f1f; }
    QPushButton#settingsButton { background: transparent; border-color: transparent; padding: 0; }
    QPushButton#settingsButton:hover { background: rgba(148, 185, 249, 36); }
    QPushButton#settingsButton:pressed { background: rgba(148, 185, 249, 56); }
    QPushButton#settingsButton:focus { border-color: #86b7ff; padding: 0; }
    QPushButton#windowClose { background: transparent; border: none; border-radius: 7px; }
    QPushButton#windowClose:focus { border: 1px solid #86a9dd; }
    QKeySequenceEdit QLineEdit { color: #eeeff2; background: #191a1e;
        border: 1px solid #484a51; border-radius: 8px; padding: 8px 11px; }
    QKeySequenceEdit QLineEdit:focus { border-color: #86b7ff; }
    QToolTip { color: #eeeff2; background: #303239; border: 1px solid #565863; }
)";
}

void applyAppTheme(QApplication &app)
{
    auto *style = new AppStyle(QStringLiteral("Fusion"));
    app.setStyle(style);
    app.installEventFilter(style);
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);
#ifdef Q_OS_WIN
    QFontDatabase::addApplicationFallbackFontFamily(QChar::Script_Han, QStringLiteral("Microsoft YaHei UI"));
#endif
#endif
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#252629"));
    palette.setColor(QPalette::WindowText, QColor("#eeeff2"));
    palette.setColor(QPalette::Base, QColor("#191a1e"));
    palette.setColor(QPalette::AlternateBase, QColor("#2b2c31"));
    palette.setColor(QPalette::Text, QColor("#eeeff2"));
    palette.setColor(QPalette::PlaceholderText, QColor("#aaaeb8"));
    palette.setColor(QPalette::Button, QColor("#383a42"));
    palette.setColor(QPalette::ButtonText, QColor("#eeeff2"));
    palette.setColor(QPalette::Highlight, QColor("#395578"));
    palette.setColor(QPalette::HighlightedText, QColor("#f2f3f5"));
    app.setPalette(palette);

    QFont font = app.font();
    font.setFamilies({QStringLiteral("Cascadia Mono"), QStringLiteral("Cascadia Code"),
                      QStringLiteral("Consolas"), QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
    font.setPointSize(10);
    app.setFont(font);
    app.setStyleSheet(QString::fromUtf8(appStyle));
}

bool enableWindowBackdrop(QWidget &window)
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        window.setAttribute(Qt::WA_TranslucentBackground);
        const auto nativeWindow = reinterpret_cast<HWND>(window.winId());
        const BOOL dark = TRUE;
        // 使用 Win32 属性值，让较旧的 Windows SDK 也能编译。
        constexpr DWORD immersiveDarkMode = 20;
        constexpr DWORD systemBackdropType = 38;
        constexpr int transientAcrylic = 3;
        DwmSetWindowAttribute(nativeWindow, immersiveDarkMode, &dark, sizeof(dark));
        if (SUCCEEDED(DwmSetWindowAttribute(nativeWindow, systemBackdropType,
                                            &transientAcrylic, sizeof(transientAcrylic)))) {
            const MARGINS margins{-1, -1, -1, -1};
            return SUCCEEDED(DwmExtendFrameIntoClientArea(nativeWindow, &margins));
        }
    }
#else
    Q_UNUSED(window);
#endif
    return false;
}

void paintWindowBackdrop(QWidget &window, bool acrylic)
{
    QPainter painter(&window);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    QLinearGradient tint(0, 0, window.width(), window.height());
    const bool modal = window.isModal();
    tint.setColorAt(0, acrylic ? QColor(39, 40, 45, modal ? 215 : 184) : QColor("#2c2d32"));
    tint.setColorAt(1, acrylic ? QColor(23, 24, 27, modal ? 228 : 204) : QColor("#1b1c20"));
    painter.fillRect(window.rect(), tint);
}
