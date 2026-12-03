#include "app_theme.h"
#include "tool_icons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QPainter>
#include <QProxyStyle>
#include <QSettings>
#include <QStyleHints>
#include <QWidget>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace {
constexpr auto themeSetting = "appearance/theme";
AppTheme currentTheme = AppTheme::Dark;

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
    QLabel#appTitle { color: palette(window-text); font-size: 21px; font-weight: 600; }
    QLabel#shortcutKey { color: %1; font-size: 13px; }
    QFrame#previewPanel, QFrame#historyPanel { background: palette(alternate-base); border-radius: 13px;
        border: 1px solid palette(mid); }
    QLabel#previewTitle, QLabel#historyTitle { color: palette(window-text); font-size: 14px; font-weight: 600; }
    QLabel#dimensions { color: %1; font-size: 12px; }
    QLabel#status, QLabel#settingsHint, QLabel#historyEmpty { color: %1; font-size: 13px; }
    QLabel#settingsError, QLabel#stitchError { color: %2; font-size: 13px; }
    QLabel#settingsTitle { color: palette(window-text); font-size: 15px; font-weight: 600; }
    QProgressBar#updateProgress { color: palette(window-text); background: palette(base); border: none; border-radius: 5px; }
    QProgressBar#updateProgress::chunk { background: palette(highlight); border-radius: 5px; }
    QListView#historyList { background: palette(base); color: palette(text);
        border: none; border-radius: 8px; outline: none; padding: 3px; }
    QListView#historyList::item { min-height: 45px; padding: 3px 65px 3px 6px; border-radius: 6px;
        border: 1px solid transparent; }
    QListView#historyList::item:hover { background: palette(light); }
    QListView#historyList::item:selected { color: palette(highlighted-text); background: palette(button); }
    QListView#historyList::item:focus { border-color: palette(link); }
    QPushButton#clearHistory { color: %1; background: transparent; border: 1px solid transparent;
        border-radius: 6px; padding: 3px 8px; font-size: 13px; }
    QToolButton[historyAction="true"]:hover { background: palette(midlight); }
    QPushButton#clearHistory:focus { border-color: palette(link); }
    QToolButton[historyAction="true"] { background: transparent; border: none; border-radius: 6px; }

    QPushButton[glassButton="true"], QDialogButtonBox QPushButton {
        background: palette(button); color: palette(button-text);
        border: 1px solid palette(mid); border-radius: 8px;
        padding: 0 12px; font-size: 14px; min-height: 38px; }
    QPushButton[glassButton="true"]:hover, QDialogButtonBox QPushButton:hover {
        background: palette(midlight); border-color: palette(link); }
    QPushButton[glassButton="true"]:pressed, QDialogButtonBox QPushButton:pressed {
        background: palette(highlight); }
    QPushButton[appearanceOption="true"] { min-height: 30px; }
    QPushButton[appearanceOption="true"]:checked, QPushButton#stitchSave {
        color: palette(highlighted-text); background: palette(highlight); border-color: palette(link); font-weight: 600; }
    QPushButton#stitchSave:hover { background: palette(midlight); }
    QPushButton#stitchSave:pressed { background: palette(highlight); }
    QPushButton[glassButton="true"]:disabled, QDialogButtonBox QPushButton:disabled { color: %1; }
    QPushButton#stitchSave:disabled { color: %1; background: palette(button); border-color: palette(mid); }
    QPushButton#saveShortcut { background: palette(button); color: palette(button-text);
        border-color: palette(mid); font-weight: 600; }
    QPushButton#saveShortcut:hover { background: palette(midlight); }
    QPushButton#saveShortcut:pressed { background: palette(highlight); }
    QPushButton[glassButton="true"]:focus, QDialogButtonBox QPushButton:focus,
    QPushButton#saveShortcut:focus { border: 2px solid palette(link); padding: 0 11px; }
    QPushButton#windowClose:hover, QPushButton#clearHistory:hover,
    QToolButton#deleteHistoryEntry:hover, QPushButton#confirmClearHistory:hover {
        color: #fff5f5; background: #E81123; border-color: #E81123; }
    QPushButton#windowClose:hover:pressed,
    QPushButton#clearHistory:hover:pressed, QToolButton#deleteHistoryEntry:hover:pressed,
    QPushButton#confirmClearHistory:hover:pressed { background: #c50f1f; border-color: #c50f1f; }
    QPushButton#settingsButton { background: transparent; border-color: transparent; padding: 0; }
    QPushButton#settingsButton:hover { background: palette(midlight); }
    QPushButton#settingsButton:pressed { background: palette(highlight); }
    QPushButton#settingsButton:focus { border-color: palette(link); padding: 0; }
    QPushButton#windowClose { background: transparent; border: none; border-radius: 7px; }
    QPushButton#windowClose:focus { border: 1px solid palette(link); }
    QKeySequenceEdit QLineEdit { color: palette(text); background: palette(base);
        border: 1px solid palette(mid); border-radius: 8px; padding: 8px 11px; }
    QKeySequenceEdit QLineEdit:focus { border-color: palette(link); }
    QToolTip { color: palette(window-text); background: palette(alternate-base); border: 1px solid palette(mid); }
)";

struct RoleColors
{
    QPalette::ColorRole role;
    const char *dark;
    const char *light;
};

constexpr RoleColors colors[] = {
    {QPalette::Window, "#25262b", "#f3f6fa"},
    {QPalette::WindowText, "#eeeff2", "#182536"},
    {QPalette::Base, "#191a1e", "#ffffff"},
    {QPalette::AlternateBase, "#202125", "#e9eef6"},
    {QPalette::Text, "#eeeff2", "#182536"},
    {QPalette::PlaceholderText, "#aaaeb8", "#566478"},
    {QPalette::Button, "#34363e", "#e1e8f1"},
    {QPalette::ButtonText, "#eeeff2", "#182536"},
    {QPalette::Light, "#293549", "#eaf2fd"},
    {QPalette::Midlight, "#334662", "#d8e7fb"},
    {QPalette::Mid, "#50525c", "#aebdce"},
    {QPalette::Dark, "#2c2e35", "#cbd7e6"},
    {QPalette::Highlight, "#395578", "#c3dbf9"},
    {QPalette::HighlightedText, "#f2f3f5", "#172f4d"},
    {QPalette::Link, "#86b7ff", "#245fae"},
    {QPalette::ToolTipBase, "#303239", "#f8fafd"},
    {QPalette::ToolTipText, "#eeeff2", "#182536"}
};

#ifdef Q_OS_WIN
void updateBackdropScheme(HWND window)
{
    // 使用 Win32 属性值，让较旧的 Windows SDK 也能编译。
    constexpr DWORD immersiveDarkMode = 20;
    const BOOL dark = currentTheme == AppTheme::Dark ? TRUE : FALSE;
    DwmSetWindowAttribute(window, immersiveDarkMode, &dark, sizeof(dark));
}
#endif

void applyAppearance(QApplication &app, AppTheme theme)
{
    currentTheme = theme;
    const bool dark = theme == AppTheme::Dark;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    app.styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark : Qt::ColorScheme::Light);
#endif
    QPalette palette = app.style()->standardPalette();
    for (const auto &color : colors) {
        palette.setColor(color.role, QColor(dark ? color.dark : color.light));
    }
    const QColor disabled(dark ? "#828793" : "#68768a");
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText}) {
        palette.setColor(QPalette::Disabled, role, disabled);
    }
    app.setPalette(palette);
    app.setStyleSheet(QString::fromUtf8(appStyle).arg(dark ? QStringLiteral("#b8b9bf") : QStringLiteral("#526176"),
                                                     dark ? QStringLiteral("#ffc2bc") : QStringLiteral("#a52030")));
    refreshThemedToolIcons();
    for (auto *window : app.topLevelWidgets()) {
#ifdef Q_OS_WIN
        if (window->property("jiejuBackdrop").toBool() && window->testAttribute(Qt::WA_WState_Created)) {
            updateBackdropScheme(reinterpret_cast<HWND>(window->winId()));
        }
#endif
        window->update();
    }
}
}

void applyAppTheme(QApplication &app)
{
    auto *style = new AppStyle(QStringLiteral("Fusion"));
    app.setStyle(style);
    app.installEventFilter(style);
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QFontDatabase::addApplicationFallbackFontFamily(QChar::Script_Han, QStringLiteral("Microsoft YaHei UI"));
#endif
    QFont font = app.font();
    font.setFamilies({QStringLiteral("Cascadia Mono"), QStringLiteral("Cascadia Code"),
                      QStringLiteral("Consolas"), QFontDatabase::systemFont(QFontDatabase::FixedFont).family()});
    font.setPointSize(10);
    app.setFont(font);
    const auto stored = QSettings().value(QLatin1String(themeSetting)).toString();
    applyAppearance(app, stored == QStringLiteral("light") ? AppTheme::Light : AppTheme::Dark);
}

AppTheme appTheme()
{
    return currentTheme;
}

void setAppTheme(AppTheme theme)
{
    if (theme == currentTheme) {
        return;
    }
    QSettings().setValue(QLatin1String(themeSetting),
                         theme == AppTheme::Light ? QStringLiteral("light") : QStringLiteral("dark"));
    applyAppearance(*qApp, theme);
}

bool enableWindowBackdrop(QWidget &window)
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        window.setAttribute(Qt::WA_TranslucentBackground);
        window.setProperty("jiejuBackdrop", true);
        const auto nativeWindow = reinterpret_cast<HWND>(window.winId());
        constexpr DWORD systemBackdropType = 38;
        constexpr int transientAcrylic = 3;
        updateBackdropScheme(nativeWindow);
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
    if (appTheme() == AppTheme::Light) {
        tint.setColorAt(0, acrylic ? QColor(247, 249, 253, modal ? 245 : 224) : QColor("#f7f9fd"));
        tint.setColorAt(1, acrylic ? QColor(225, 233, 244, modal ? 247 : 230) : QColor("#e1e9f4"));
    } else {
        tint.setColorAt(0, acrylic ? QColor(39, 40, 45, modal ? 215 : 184) : QColor("#2c2d32"));
        tint.setColorAt(1, acrylic ? QColor(23, 24, 27, modal ? 228 : 204) : QColor("#1b1c20"));
    }
    painter.fillRect(window.rect(), tint);
}
