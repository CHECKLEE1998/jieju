#include "app_theme.h"
#include "control_feedback.h"
#include "motion.h"
#include "tool_icons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QEvent>
#include <QFontDatabase>
#include <QPainter>
#include <QPainterPath>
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
constexpr auto accentSetting = "appearance/accent";
AppTheme currentTheme = AppTheme::Dark;
AppAccent currentAccent = AppAccent::Blue;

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
        if (hint == SH_Widget_Animation_Duration) {
            return UiMotion::duration(UiMotion::controlDuration);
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
        if (auto *widget = qobject_cast<QWidget *>(object)) {
            ControlFeedback::updateFor(*widget, *event);
        }
        return QProxyStyle::eventFilter(object, event);
    }
};

constexpr auto appStyle = R"(
    QLabel#appTitle { color: palette(window-text); font-size: 21px; font-weight: 600; }
    QLabel#shortcutKey { color: %1; font-size: 12px; }
    QFrame#previewPanel, QFrame#historyPanel { background: palette(alternate-base); border-radius: 13px;
        border: 1px solid palette(mid); }
    QLabel#previewTitle, QLabel#historyTitle, QLabel#historyHelpTitle, QLabel#newHistoryGroupLabel { color: palette(window-text); font-size: 14px; font-weight: 600; }
    QLabel#dimensions { color: %1; font-size: 12px; }
    QLabel#status, QLabel#settingsHint, QLabel#historyEmpty, QLabel#historyHelpText,
    QLabel[secondaryText="true"] { color: %1; font-size: 12px; }
    QLabel#settingsError, QLabel#stitchError, QLabel#newHistoryGroupError { color: %2; font-size: 13px; }
    QLabel#settingsPageTitle { color: palette(window-text); font-size: 18px; font-weight: 600; }
    QLabel#settingsTitle { color: palette(window-text); font-size: 15px; font-weight: 600; }
    QProgressBar#updateProgress { color: palette(window-text); background: palette(base); border: none; border-radius: 5px; }
    QProgressBar#updateProgress::chunk { background: palette(highlight); border-radius: 5px; }
    QListView#historyList { background: palette(base); color: palette(text);
        border: none; outline: none; padding: 3px; }
    QListView#historyList::item { min-height: 45px; padding: 3px 0; border-radius: 6px;
        border: 1px solid transparent; }
    QListView#historyList::item:hover { background: palette(light); }
    QListView#historyList::item:selected { color: palette(highlighted-text); background: palette(button); }
    QListView#historyList::item:focus { border-color: palette(link); }
    QTabBar#historyGroups::tab {
        background: palette(alternate-base); color: palette(window-text);
        border: 1px solid palette(mid); border-bottom-color: transparent;
        border-top-left-radius: 7px; border-top-right-radius: 7px;
        padding: 5px 8px; margin-right: 3px;
    }
    QTabBar#historyGroups::tab:selected { background: palette(base); border-bottom-color: palette(base); }
    QTabBar#historyGroups::tab:hover { color: palette(link); }
    QPushButton[historyHeaderAction="true"] {
        color: palette(window-text); background: transparent; border: 1px solid transparent;
        border-radius: 6px; padding: 0;
    }
    QPushButton[historyHeaderAction="true"]:hover { background: palette(light); color: palette(link); }
    QPushButton[historyHeaderAction="true"]:focus { border-color: palette(link); }
    QPushButton[historyHeaderAction="true"]:disabled { color: palette(mid); }
    QFrame#historyHelpBubble {
        background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 11px;
    }
    QDialog#newHistoryGroupDialog { background: palette(window); }
    QLineEdit#newHistoryGroupName {
        color: palette(text); background: palette(base); border: 1px solid palette(mid);
        border-radius: 8px; padding: 0 10px; font-size: 14px;
    }
    QLineEdit#newHistoryGroupName:focus { border-color: palette(link); }
    QLineEdit#historyGroupNameEditor, QLineEdit#historyEntryNameEditor {
        color: palette(text); background: palette(base); border: 1px solid palette(link);
        border-radius: 6px; padding: 2px 5px;
    }
    QToolButton#historyGroupRemove {
        background: transparent; border: none; border-radius: 5px; padding: 0;
    }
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
    QPushButton#saveShortcut { font-weight: 600; }
    QPushButton[glassButton="true"]:focus, QDialogButtonBox QPushButton:focus {
        border: 2px solid palette(link); padding: 0 11px; }
    QPushButton#windowClose:hover, QPushButton#clearHistory:hover,
    QToolButton#deleteHistoryEntry:hover, QToolButton#historyGroupRemove:hover,
    QPushButton#confirmClearHistory:hover, QPushButton#deleteHistoryGroup:hover,
    QPushButton#batchDeleteHistory:hover, QPushButton#confirmBatchDeleteHistory:hover {
        color: #fff5f5; background: #E81123; border-color: #E81123; }
    QPushButton#windowClose:hover:pressed,
    QPushButton#clearHistory:hover:pressed, QToolButton#deleteHistoryEntry:hover:pressed,
    QToolButton#historyGroupRemove:hover:pressed,
    QPushButton#confirmClearHistory:hover:pressed, QPushButton#deleteHistoryGroup:hover:pressed,
    QPushButton#batchDeleteHistory:hover:pressed, QPushButton#confirmBatchDeleteHistory:hover:pressed { background: #c50f1f; border-color: #c50f1f; }
    QPushButton#settingsButton, QPushButton#updateDownload {
        background: transparent; border-color: transparent; padding: 0; }
    QPushButton#settingsButton:hover, QPushButton#updateDownload:hover { background: palette(midlight); }
    QPushButton#settingsButton:pressed, QPushButton#updateDownload:pressed { background: palette(highlight); }
    QPushButton#settingsButton:focus, QPushButton#updateDownload:focus { border-color: palette(link); padding: 0; }
    QPushButton[settingsTab="true"] {
        color: palette(window-text); background: transparent; border: 1px solid transparent;
        border-radius: 8px; padding: 0; }
    QPushButton[settingsTab="true"]:hover { background: palette(light); }
    QPushButton[settingsTab="true"]:checked { background: palette(midlight); }
    QPushButton[settingsTab="true"]:focus { border-color: palette(link); }
    QFrame#settingsPageIndicator { background: palette(link); border: none; }
    QFrame#settingsColumnDivider { background: palette(mid); border: none; }
    QLabel#settingsSidebarHint {
        color: palette(tooltip-text); padding: 7px 12px; font-size: 13px; font-weight: 600; }
    QPlainTextEdit#releaseNotesBody {
        color: palette(text); background: palette(alternate-base); border: 1px solid palette(mid);
        border-radius: 8px; padding: 8px; font-size: 13px; }
    QPlainTextEdit#releaseNotesBody:focus { border-color: palette(link); }
    QPlainTextEdit#releaseNotesBody QScrollBar:vertical {
        background: transparent; border: none; width: 10px; margin: 3px 0; }
    QPlainTextEdit#releaseNotesBody QScrollBar::handle:vertical {
        background: palette(mid); border-radius: 4px; min-height: 22px; margin: 0 1px; }
    QPlainTextEdit#releaseNotesBody QScrollBar::handle:vertical:hover { background: palette(link); }
    QPlainTextEdit#releaseNotesBody QScrollBar::add-line:vertical, QPlainTextEdit#releaseNotesBody QScrollBar::sub-line:vertical {
        background: transparent; border: none; height: 0; }
    QPlainTextEdit#releaseNotesBody QScrollBar::add-page:vertical, QPlainTextEdit#releaseNotesBody QScrollBar::sub-page:vertical {
        background: transparent; }
    QPushButton#windowClose { background: transparent; border: none; border-radius: 7px; }
    QPushButton#windowClose:focus { border: 1px solid palette(link); }
    QKeySequenceEdit QLineEdit { color: palette(text); background: palette(base);
        border: 1px solid palette(mid); border-radius: 8px; padding: 8px 11px; }
    QLineEdit#screenshotFilenamePrefix { color: palette(text); background: palette(base);
        border: 1px solid palette(mid); border-radius: 8px; padding: 0 11px; min-height: 38px; }
    QKeySequenceEdit QLineEdit:focus, QLineEdit#screenshotFilenamePrefix:focus { border-color: palette(link); }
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
    {QPalette::Mid, "#50525c", "#aebdce"},
    {QPalette::Dark, "#2c2e35", "#cbd7e6"},
    {QPalette::ToolTipBase, "#303239", "#f8fafd"},
    {QPalette::ToolTipText, "#eeeff2", "#182536"}
};

struct ThemeColors
{
    const char *dark;
    const char *light;

    QColor color(AppTheme theme) const { return QColor(theme == AppTheme::Dark ? dark : light); }
};

struct AccentColors
{
    AppAccent accent;
    const char *id;
    ThemeColors outline;
    ThemeColors hover;
    ThemeColors selected;
    ThemeColors highlight;
    const char *lightHighlightedText;
};

constexpr AccentColors accents[] = {
    {AppAccent::Blue, "blue", {"#86b7ff", "#245fae"}, {"#293549", "#eaf2fd"},
     {"#334662", "#d8e7fb"}, {"#395578", "#c3dbf9"}, "#172f4d"},
    {AppAccent::Red, "red", {"#e5a0a5", "#92454e"}, {"#3b2e34", "#f8edf0"},
     {"#503740", "#f3dce0"}, {"#704650", "#edc8cf"}, "#552630"},
    {AppAccent::Green, "green", {"#97c9ae", "#32684f"}, {"#2c3a35", "#e9f3ed"},
     {"#334b40", "#d6eadc"}, {"#405e4e", "#bcdccb"}, "#204332"},
    {AppAccent::Yellow, "yellow", {"#e0bd78", "#7d5a24"}, {"#3c3529", "#f8f1e3"},
     {"#4f432e", "#f0e4cb"}, {"#655335", "#e9d5a6"}, "#49351a"}
};

const AccentColors &accentColors(AppAccent accent)
{
    for (const auto &entry : accents) {
        if (entry.accent == accent) {
            return entry;
        }
    }
    return accents[0];
}

AppAccent storedAccent(const QString &id)
{
    for (const auto &entry : accents) {
        if (id == QLatin1String(entry.id)) {
            return entry.accent;
        }
    }
    return AppAccent::Blue;
}

void applyInteractionColors(QPalette &palette, AppTheme theme, AppAccent choice)
{
    const auto &accent = accentColors(choice);
    const QColor outline = accent.outline.color(theme);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    palette.setColor(QPalette::Accent, outline);
#endif
    palette.setColor(QPalette::Link, outline);
    palette.setColor(QPalette::Light, accent.hover.color(theme));
    palette.setColor(QPalette::Midlight, accent.selected.color(theme));
    palette.setColor(QPalette::Highlight, accent.highlight.color(theme));
    palette.setColor(QPalette::HighlightedText, QColor(theme == AppTheme::Dark ? "#f2f3f5" : accent.lightHighlightedText));
}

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
    applyInteractionColors(palette, theme, currentAccent);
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
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setFamilies({QStringLiteral("Cascadia Mono"), QStringLiteral("SF Pro Text"),
                      QStringLiteral("Helvetica Neue"), QStringLiteral("Segoe UI Variable Text"),
                      QStringLiteral("Segoe UI"), QStringLiteral("Microsoft YaHei UI"), font.family()});
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    QFontDatabase::setApplicationFallbackFontFamilies(QChar::Script_Han,
        {QStringLiteral("PingFang SC"), QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Microsoft YaHei"),
         QStringLiteral("Hiragino Sans GB"), QStringLiteral("Noto Sans CJK SC")});
#endif
    font.setPointSize(10);
    app.setFont(font);
    const QSettings settings;
    const auto stored = settings.value(QLatin1String(themeSetting)).toString();
    currentAccent = storedAccent(settings.value(QLatin1String(accentSetting)).toString());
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

AppAccent appAccent()
{
    return currentAccent;
}

void setAppAccent(AppAccent accent)
{
    const auto &colors = accentColors(accent);
    if (colors.accent == currentAccent) {
        return;
    }
    currentAccent = colors.accent;
    QSettings().setValue(QLatin1String(accentSetting), QString::fromLatin1(colors.id));
    auto palette = qApp->palette();
    applyInteractionColors(palette, currentTheme, currentAccent);
    qApp->setPalette(palette);
    // Qt 会缓存样式表解析出的颜色，刷新已应用样式的控件。
    for (auto *widget : QApplication::allWidgets()) {
        if (widget->testAttribute(Qt::WA_StyleSheet) && widget->testAttribute(Qt::WA_WState_Polished)) {
            widget->style()->polish(widget);
        }
        widget->update();
    }
}

QColor appAccentColor(AppAccent accent, AppTheme theme)
{
    return accentColors(accent).outline.color(theme);
}

bool enableWindowBackdrop(QWidget &window)
{
    window.setAttribute(Qt::WA_TranslucentBackground);
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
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
    painter.fillRect(window.rect(), Qt::transparent);
    painter.setRenderHint(QPainter::Antialiasing);
    QLinearGradient tint(0, 0, 1, 1);
    tint.setCoordinateMode(QGradient::ObjectMode);
    if (appTheme() == AppTheme::Light) {
        tint.setColorAt(0, acrylic ? QColor(247, 249, 253, 212) : QColor("#f7f9fd"));
        tint.setColorAt(1, acrylic ? QColor(225, 233, 244, 221) : QColor("#e1e9f4"));
    } else {
        tint.setColorAt(0, acrylic ? QColor(39, 40, 45, 172) : QColor("#2c2d32"));
        tint.setColorAt(1, acrylic ? QColor(23, 24, 27, 192) : QColor("#1b1c20"));
    }
    constexpr qreal cornerRadius = 12;
    QPainterPath surface;
    const qreal radius = window.isMaximized() ? 0 : cornerRadius;
    // 对齐到物理像素，避免分数缩放时抗锯齿在直边留下一像素的半透明线。
    const QTransform deviceTransform = painter.deviceTransform();
    const QRectF deviceBounds = deviceTransform.mapRect(QRectF(window.rect())).toAlignedRect();
    surface.addRoundedRect(deviceTransform.inverted().mapRect(deviceBounds), radius, radius);
    painter.fillPath(surface, tint);
}
