#include "app_theme.h"
#include "rounded_surface.h"
#include "control_feedback.h"
#include "motion.h"
#include "tool_icons.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialogButtonBox>
#include <QFocusEvent>
#include <QFontDatabase>
#include <QPainter>
#include <QKeySequenceEdit>
#include <QPushButton>
#include <QProxyStyle>
#include <QSettings>
#include <QStyleHints>
#include <QStyleOption>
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


enum class ButtonSurface { Default, Glass, Header, Tab, History, Close };

ButtonSurface buttonSurface(const QWidget *widget)
{
    if (!qobject_cast<const QPushButton *>(widget)) {
        return ButtonSurface::Default;
    }
    const auto name = widget->objectName();
    if (name == QLatin1String("settingsButton") || name == QLatin1String("updateDownload")) {
        return ButtonSurface::Header;
    }
    if (name == QLatin1String("windowClose")) {
        return ButtonSurface::Close;
    }
    if (widget->property("settingsTab").toBool()) {
        return ButtonSurface::Tab;
    }
    if (name == QLatin1String("clearHistory") || widget->property("historyHeaderAction").toBool()) {
        return ButtonSurface::History;
    }
    if (widget->property("glassButton").toBool() || qobject_cast<const QDialogButtonBox *>(widget->parentWidget())) {
        return ButtonSurface::Glass;
    }
    return ButtonSurface::Default;
}

bool destructiveButton(const QString &name)
{
    return name == QLatin1String("windowClose") || name == QLatin1String("clearHistory")
        || name == QLatin1String("confirmClearHistory") || name == QLatin1String("deleteHistoryGroup")
        || name == QLatin1String("batchDeleteHistory") || name == QLatin1String("confirmBatchDeleteHistory");
}

void paintButtonSurface(QPainter &painter, const QStyleOption &option, const QWidget &widget, ButtonSurface surface)
{
    const auto &palette = option.palette;
    const auto state = option.state;
    const bool enabled = state.testFlag(QStyle::State_Enabled);
    const bool hovered = enabled && state.testFlag(QStyle::State_MouseOver);
    const bool pressed = enabled && state.testFlag(QStyle::State_Sunken);
    const bool focused = enabled && state.testFlag(QStyle::State_HasFocus) && widget.property(ControlFeedback::keyboardFocus).toBool();
    const auto name = widget.objectName();
    auto fill = QColor(Qt::transparent);
    auto edge = QColor(Qt::transparent);
    qreal radius = 8;

    switch (surface) {
    case ButtonSurface::Glass: {
        const bool selected = enabled && ((widget.property("appearanceOption").toBool() && state.testFlag(QStyle::State_On))
                                            || name == QLatin1String("stitchSave")
                                            || name == QLatin1String("scrollCaptureConfirm"));
        fill = pressed || (selected && !hovered) ? palette.highlight().color()
             : hovered ? palette.midlight().color() : palette.button().color();
        edge = hovered || selected ? palette.link().color() : palette.mid().color();
        break;
    }
    case ButtonSurface::Header:
        if (hovered || pressed) {
            fill = pressed ? palette.highlight().color() : palette.midlight().color();
        }
        break;
    case ButtonSurface::Tab:
        if (hovered || state.testFlag(QStyle::State_On)) {
            fill = state.testFlag(QStyle::State_On) ? palette.midlight().color() : palette.light().color();
        }
        break;
    case ButtonSurface::History:
        radius = 6;
        if (hovered) {
            fill = palette.light().color();
        }
        break;
    case ButtonSurface::Close:
        radius = 7;
        break;
    case ButtonSurface::Default:
        return;
    }

    if (focused) {
        edge = palette.link().color();
    }
    if (hovered && destructiveButton(name)) {
        fill = QColor(pressed ? "#c50f1f" : "#e81123");
        edge = fill;
    }
    if (fill.alpha() || edge.alpha()) {
        const auto stroke = edge.alpha() ? QPen(edge, focused ? 2 : 1) : QPen(Qt::NoPen);
        UiSurface::draw(painter, option.rect, radius, fill, stroke);
    }
}

int panelRadius(const QWidget &widget)
{
    const auto name = widget.objectName();
    if (name == QLatin1String("previewPanel") || name == QLatin1String("historyPanel")) {
        return 13;
    }
    return name == QLatin1String("historyHelpBubble") ? 11 : 0;
}

#ifdef Q_OS_WIN
bool configureWindowBackdrop(QWidget &window);
#endif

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

    void polish(QWidget *widget) override
    {
        QProxyStyle::polish(widget);
        if (panelRadius(*widget) > 0) {
            widget->setAttribute(Qt::WA_StyledBackground);
        }
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget) const override
    {
        if (widget && element == PE_Widget) {
            if (const int radius = panelRadius(*widget); radius > 0) {
                UiSurface::draw(*painter, option->rect, radius, option->palette.alternateBase(),
                                QPen(option->palette.mid(), 1));
                return;
            }
        }
        if (widget && element == PE_PanelLineEdit) {
            const auto name = widget->objectName();
            const bool inlineEditor = name == QLatin1String("historyGroupNameEditor")
                || name == QLatin1String("historyEntryNameEditor");
            if (inlineEditor || name == QLatin1String("newHistoryGroupName")
                || name == QLatin1String("screenshotFilenamePrefix")
                || qobject_cast<const QKeySequenceEdit *>(widget->parentWidget())) {
                const auto &palette = option->palette;
                const bool focused = inlineEditor || option->state.testFlag(State_HasFocus);
                UiSurface::draw(*painter, option->rect, inlineEditor ? 6 : 8, palette.base(),
                                QPen(focused ? palette.link() : palette.mid(), 1));
                return;
            }
        }
        if (element == PE_FrameFocusRect && buttonSurface(widget) != ButtonSurface::Default) {
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget) const override
    {
        if (element == CE_PushButtonBevel) {
            const auto surface = buttonSurface(widget);
            if (surface != ButtonSurface::Default) {
                paintButtonSurface(*painter, *option, *widget, surface);
                return;
            }
        }
        QProxyStyle::drawControl(element, option, painter, widget);
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        const auto type = event->type();
        if (auto *button = qobject_cast<QAbstractButton *>(object)) {
            if (type == QEvent::FocusIn) {
                const auto reason = static_cast<QFocusEvent *>(event)->reason();
                if (reason != Qt::ActiveWindowFocusReason && reason != Qt::PopupFocusReason) {
                    button->setProperty(ControlFeedback::keyboardFocus, reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason
                                        || reason == Qt::ShortcutFocusReason);
                }
            } else if (type == QEvent::MouseButtonPress) {
                button->setProperty(ControlFeedback::keyboardFocus, false);
                if (button->hasFocus()) {
                    button->clearFocus();
                }
            } else if (type == QEvent::KeyPress && button->hasFocus() && !button->property(ControlFeedback::keyboardFocus).toBool()) {
                button->setProperty(ControlFeedback::keyboardFocus, true);
                button->update();
            }
        }
        if (auto *widget = qobject_cast<QWidget *>(object)) {
#ifdef Q_OS_WIN
            if ((type == QEvent::WinIdChange || type == QEvent::Show) && widget->property("jiejuBackdrop").toBool()) {
                configureWindowBackdrop(*widget);
            }
#endif
            ControlFeedback::updateFor(*widget, *event);
        }
        return QProxyStyle::eventFilter(object, event);
    }
};

constexpr auto appStyle = R"(
    QLabel#appTitle { color: palette(window-text); font-size: 21px; font-weight: 600; }
    QLabel#shortcutKey { color: %1; font-size: 12px; }
    QLabel#previewTitle, QLabel#historyTitle, QLabel#historyHelpTitle, QLabel#newHistoryGroupLabel { color: palette(window-text); font-size: 14px; font-weight: 600; }
    QLabel#dimensions { color: %1; font-size: 12px; }
    QLabel#status, QLabel#settingsHint, QLabel#historyEmpty, QLabel#historyHelpText,
    QLabel[secondaryText="true"] { color: %1; font-size: 12px; }
    QLabel#settingsError, QLabel#stitchError, QLabel#newHistoryGroupError { color: %2; font-size: 13px; }
    QLabel#settingsPageTitle { color: palette(window-text); font-size: 18px; font-weight: 600; }
    QLabel#settingsTitle { color: palette(window-text); font-size: 15px; font-weight: 600; }
    QListView#historyList { background: palette(base); color: palette(text);
        border: none; outline: none; padding: 3px; }
    QListView#historyList::item { min-height: 45px; padding: 3px 0; border: 1px solid transparent; }
    QTabBar#historyGroups::tab {
        color: palette(window-text); border: 1px solid transparent;
        padding: 5px 8px; margin-right: 3px;
    }
    QTabBar#historyGroups::tab:hover { color: palette(link); }
    QPushButton[historyHeaderAction="true"] { color: palette(window-text); padding: 0; }
    QPushButton[historyHeaderAction="true"]:hover { color: palette(link); }
    QPushButton[historyHeaderAction="true"]:disabled { color: palette(mid); }
    QDialog#newHistoryGroupDialog { background: palette(window); }
    QLineEdit#newHistoryGroupName { color: palette(text); padding: 0 11px; font-size: 14px; }
    QLineEdit#historyGroupNameEditor, QLineEdit#historyEntryNameEditor { color: palette(text); padding: 3px 6px; }
    QPushButton#clearHistory { color: %1; padding: 4px 9px; font-size: 13px; }

    QPushButton[glassButton="true"], QDialogButtonBox QPushButton {
        color: palette(button-text); padding: 1px 13px; font-size: 14px; min-height: 38px; }
    QPushButton[appearanceOption="true"] { min-height: 30px; }
    QPushButton[appearanceOption="true"]:checked, QPushButton#stitchSave {
        color: palette(highlighted-text); font-weight: 600; }
    QPushButton[glassButton="true"]:disabled, QDialogButtonBox QPushButton:disabled,
    QPushButton#stitchSave:disabled { color: %1; }
    QPushButton#saveShortcut { font-weight: 600; }
    QPushButton#windowClose:hover, QPushButton#clearHistory:hover,
    QPushButton#confirmClearHistory:hover, QPushButton#deleteHistoryGroup:hover,
    QPushButton#batchDeleteHistory:hover, QPushButton#confirmBatchDeleteHistory:hover {
        color: #fff5f5; }
    QPushButton#settingsButton, QPushButton#updateDownload { padding: 0; }
    QPushButton[settingsTab="true"] { color: palette(window-text); padding: 0; }
    QFrame#settingsPageIndicator { background: palette(link); border: none; }
    QFrame#settingsColumnDivider { background: palette(mid); border: none; }
    QLabel#settingsSidebarHint {
        color: palette(tooltip-text); padding: 7px 12px; font-size: 13px; font-weight: 600; }
    QPlainTextEdit#releaseNotesBody { color: palette(text); font-size: 13px; }
    QKeySequenceEdit QLineEdit { color: palette(text); padding: 9px 12px; }
    QLineEdit#screenshotFilenamePrefix { color: palette(text); padding: 1px 12px; min-height: 38px; }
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

bool configureWindowBackdrop(QWidget &window)
{
    const auto native = reinterpret_cast<HWND>(window.internalWinId());
    if (!native) {
        return false;
    }
    constexpr DWORD systemBackdropType = 38;
    constexpr int transientAcrylic = 3;
    const MARGINS margins{-1, -1, -1, -1};
    updateBackdropScheme(native);
    const bool acrylic = SUCCEEDED(DwmSetWindowAttribute(native, systemBackdropType, &transientAcrylic, sizeof(transientAcrylic)))
        && SUCCEEDED(DwmExtendFrameIntoClientArea(native, &margins));
    window.setProperty("jiejuAcrylic", acrylic);
    return acrylic;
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
    // 仅刷新使用样式表的控件，避免重抛光透明顶层窗口。
    for (auto *widget : QApplication::allWidgets()) {
        if (widget->isWindow() && widget->testAttribute(Qt::WA_TranslucentBackground)) {
            auto widgetPalette = widget->palette();
            const auto resolveMask = widgetPalette.resolveMask();
            applyInteractionColors(widgetPalette, currentTheme, currentAccent);
            widgetPalette.setResolveMask(resolveMask);
            widget->setPalette(widgetPalette);
            continue;
        }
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
        window.winId();
        return configureWindowBackdrop(window);
    }
#else
    Q_UNUSED(window);
#endif
    return false;
}

void paintWindowBackdrop(QWidget &window)
{
    paintWindowBackdrop(window, window.property("jiejuAcrylic").toBool());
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
    const qreal radius = window.isMaximized() ? 0 : cornerRadius;
    // 对齐到物理像素，避免分数缩放时抗锯齿在直边留下一像素的半透明线。
    const QTransform deviceTransform = painter.deviceTransform();
    const QRectF deviceBounds = deviceTransform.mapRect(QRectF(window.rect())).toAlignedRect();
    painter.fillPath(UiSurface::outline(deviceTransform.inverted().mapRect(deviceBounds), radius), tint);
}
