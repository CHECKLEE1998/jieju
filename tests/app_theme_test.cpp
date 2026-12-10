#include "ui/app_theme.h"
#include "ui/tool_icons.h"

#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QPalette>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dwmapi.h>
#endif

namespace {
class BackdropWindow final : public QWidget
{
public:
    explicit BackdropWindow(bool acrylic) : m_acrylic(acrylic)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        resize(160, 120);
    }

protected:
    void paintEvent(QPaintEvent *) override { paintWindowBackdrop(*this, m_acrylic); }

private:
    bool m_acrylic;
};

class StyleChangeCounter final : public QObject
{
public:
    int changes = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::StyleChange) {
            ++changes;
        }
        return QObject::eventFilter(watched, event);
    }
};
}

class AppThemeTest final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void prefersCascadiaMonoWithSansFallback();
    void usesConsistentToolIconSize();
    void refreshPreservesCustomToolIconSize();
    void changesOpenWidgetsAndSavesPreference();
    void showsSettingsButtonBorderOnlyAfterKeyboardFocus();
    void changesAccentWithoutChangingTheBaseTheme();
    void onlyChangesInteractionColorsAndPreservesTheBackdrop();
    void preservesNativeBackdropAttributesOnAccentChange();
    void keepsTheAcrylicBackgroundSlightlyTransparent_data();
    void keepsTheAcrylicBackgroundSlightlyTransparent();
    void paintsStraightEdgesFullyAtFractionalScale();

private:
    QTemporaryDir m_settings;
};

void AppThemeTest::initTestCase()
{
    QVERIFY(m_settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settings.path());
    qApp->setOrganizationName(QStringLiteral("JiejuTests"));
    applyAppTheme(*qApp);
}

void AppThemeTest::prefersCascadiaMonoWithSansFallback()
{
    const auto families = qApp->font().families();
    QCOMPARE(families.value(0), QStringLiteral("Cascadia Mono"));
    QVERIFY(families.contains(QStringLiteral("SF Pro Text")));
    if (QFontDatabase::families().contains(QStringLiteral("Cascadia Mono"), Qt::CaseInsensitive)) {
        QCOMPARE(QFontInfo(qApp->font()).family(), QStringLiteral("Cascadia Mono"));
    } else {
        const QFontMetrics metrics(qApp->font());
        QVERIFY(metrics.horizontalAdvance(QStringLiteral("WWWW")) > metrics.horizontalAdvance(QStringLiteral("iiii")));
    }
}

void AppThemeTest::usesConsistentToolIconSize()
{
    for (const auto glyph : {ToolGlyph::Grip, ToolGlyph::Settings, ToolGlyph::Cancel}) {
        QPushButton button;
        setThemedToolIcon(button, glyph);
        QCOMPARE(button.iconSize(), QSize(24, 24));
        QCOMPARE(button.icon().actualSize(QSize(24, 24)), QSize(24, 24));
    }
}

void AppThemeTest::refreshPreservesCustomToolIconSize()
{
    QPushButton button;
    setThemedToolIcon(button, ToolGlyph::Cancel, 20);
    QCOMPARE(button.iconSize(), QSize(20, 20));
    refreshThemedToolIcons();
    QCOMPARE(button.iconSize(), QSize(20, 20));
}


void AppThemeTest::showsSettingsButtonBorderOnlyAfterKeyboardFocus()
{
    QWidget window;
    QPushButton settings(&window);
    settings.setObjectName(QStringLiteral("settingsButton"));
    settings.setProperty("glassButton", true);
    settings.setFixedSize(38, 40);
    QPushButton other(&window);
    other.move(50, 0);
    window.resize(140, 80);
    window.show();
    window.activateWindow();
    QTRY_VERIFY(window.isActiveWindow());

    const auto hasOutline = [&settings] {
        const QImage surface = settings.grab().toImage();
        const int x = surface.width() / 2;
        const QColor outline = qApp->palette().color(QPalette::Link);
        for (int y = 0; y < qCeil(surface.devicePixelRatio() * 3); ++y) {
            if (surface.pixelColor(x, y) == outline) {
                return true;
            }
        }
        return false;
    };
    other.setFocus();
    settings.setFocus(Qt::OtherFocusReason);
    QVERIFY(settings.hasFocus());
    QVERIFY(!hasOutline());

    other.setFocus();
    settings.setFocus(Qt::TabFocusReason);
    QVERIFY(hasOutline());
}

void AppThemeTest::changesOpenWidgetsAndSavesPreference()
{
    QCOMPARE(appTheme(), AppTheme::Dark);

    QFrame panel;
    panel.setObjectName(QStringLiteral("historyPanel"));
    panel.resize(120, 90);
    panel.show();
    const auto surfacePixel = [&panel] { return panel.grab().toImage().pixelColor(50, 38); };
    QVERIFY(surfacePixel().lightness() < 100);

    setAppTheme(AppTheme::Light);
    QCOMPARE(appTheme(), AppTheme::Light);
    QVERIFY(panel.palette().color(QPalette::WindowText).lightness() < 100);
    QVERIFY(surfacePixel().lightness() > 195);
    QCOMPARE(QSettings().value(QStringLiteral("appearance/theme")).toString(), QStringLiteral("light"));

    applyAppTheme(*qApp);
    QCOMPARE(appTheme(), AppTheme::Light);
    setAppTheme(AppTheme::Dark);
    QCOMPARE(QSettings().value(QStringLiteral("appearance/theme")).toString(), QStringLiteral("dark"));
    QVERIFY(surfacePixel().lightness() < 100);
}

void AppThemeTest::changesAccentWithoutChangingTheBaseTheme()
{
    QCOMPARE(appAccent(), AppAccent::Blue);
    const auto darkWindow = qApp->palette().color(QPalette::Window);
    QCOMPARE(qApp->palette().color(QPalette::Link), QColor("#86b7ff"));
    QWidget openWidget;
    openWidget.show();
    for (const auto accent : {AppAccent::Red, AppAccent::Green, AppAccent::Yellow}) {
        setAppAccent(accent);
        QCOMPARE(appAccent(), accent);
        QCOMPARE(openWidget.palette().color(QPalette::Window), darkWindow);
        QCOMPARE(openWidget.palette().color(QPalette::Link), appAccentColor(accent, AppTheme::Dark));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        QCOMPARE(openWidget.palette().color(QPalette::Accent), appAccentColor(accent, AppTheme::Dark));
#endif
        QVERIFY(openWidget.palette().color(QPalette::Light) != QColor("#293549"));
        QVERIFY(openWidget.palette().color(QPalette::Highlight) != QColor("#395578"));
    }
    QCOMPARE(QSettings().value(QStringLiteral("appearance/accent")).toString(), QStringLiteral("yellow"));
    applyAppTheme(*qApp);
    QCOMPARE(appAccent(), AppAccent::Yellow);
    setAppTheme(AppTheme::Light);
    QCOMPARE(appAccent(), AppAccent::Yellow);
    QCOMPARE(openWidget.palette().color(QPalette::Link), appAccentColor(AppAccent::Yellow, AppTheme::Light));
    QVERIFY(openWidget.palette().color(QPalette::Window) != darkWindow);

    QSettings().setValue(QStringLiteral("appearance/accent"), QStringLiteral("unknown"));
    applyAppTheme(*qApp);
    QCOMPARE(appAccent(), AppAccent::Blue);
    QCOMPARE(openWidget.palette().color(QPalette::Link), QColor("#245fae"));
    setAppTheme(AppTheme::Dark);
}

void AppThemeTest::onlyChangesInteractionColorsAndPreservesTheBackdrop()
{
    setAppTheme(AppTheme::Dark);
    setAppAccent(AppAccent::Blue);
    const auto originalPalette = qApp->palette();
    const auto restore = qScopeGuard([originalPalette] {
        setAppAccent(AppAccent::Blue);
        qApp->setPalette(originalPalette);
    });
    auto palette = originalPalette;
    const QColor customizedSurface("#2c2d30");
    palette.setColor(QPalette::Window, customizedSurface);
    qApp->setPalette(palette);

    BackdropWindow acrylic(true);
    acrylic.show();
    const QImage backdrop = acrylic.grab().toImage();
    QFrame indicator;
    indicator.setObjectName(QStringLiteral("settingsPageIndicator"));
    indicator.resize(20, 20);
    indicator.show();
    const auto indicatorColor = [&indicator] {
        const auto frame = indicator.grab().toImage();
        return frame.pixelColor(frame.rect().center());
    };
    QCOMPARE(indicatorColor(), appAccentColor(AppAccent::Blue, AppTheme::Dark));

    StyleChangeCounter styleChanges;
    acrylic.installEventFilter(&styleChanges);
    setAppAccent(AppAccent::Red);

    QCOMPARE(styleChanges.changes, 0);
    QCOMPARE(qApp->palette().color(QPalette::Window), customizedSurface);
    QCOMPARE(qApp->palette().color(QPalette::AlternateBase), originalPalette.color(QPalette::AlternateBase));
    QCOMPARE(qApp->palette().color(QPalette::ToolTipBase), originalPalette.color(QPalette::ToolTipBase));
    QCOMPARE(indicatorColor(), appAccentColor(AppAccent::Red, AppTheme::Dark));
    QCOMPARE(acrylic.grab().toImage(), backdrop);
    QVERIFY(acrylic.testAttribute(Qt::WA_TranslucentBackground));
}

void AppThemeTest::preservesNativeBackdropAttributesOnAccentChange()
{
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() != QStringLiteral("windows")) {
        QSKIP("This check needs a native Windows window.");
    }
    setAppTheme(AppTheme::Dark);
    setAppAccent(AppAccent::Blue);
    const auto restore = qScopeGuard([] { setAppAccent(AppAccent::Blue); });
    QWidget window(nullptr, Qt::Tool | Qt::FramelessWindowHint);
    if (!enableWindowBackdrop(window)) {
        QSKIP("The Windows compositor does not expose acrylic.");
    }
    const auto native = reinterpret_cast<HWND>(window.winId());
    constexpr DWORD darkMode = 20;
    constexpr DWORD backdropType = 38;
    DWORD backdropBefore = 0;
    if (FAILED(DwmGetWindowAttribute(native, backdropType, &backdropBefore, sizeof(backdropBefore)))) {
        QSKIP("This Windows compositor cannot report the backdrop type.");
    }
    QCOMPARE(backdropBefore, DWORD(3));

    // 仅给测试窗口写入不同的 DWM 模式，以检测强调色是否重新应用了外观配置。
    const BOOL windowMode = FALSE;
    BOOL modeBefore = TRUE;
    if (FAILED(DwmSetWindowAttribute(native, darkMode, &windowMode, sizeof(windowMode)))
        || FAILED(DwmGetWindowAttribute(native, darkMode, &modeBefore, sizeof(modeBefore)))
        || modeBefore != windowMode) {
        QSKIP("This Windows compositor cannot read or override the window color scheme.");
    }
    setAppAccent(AppAccent::Green);
    QCoreApplication::processEvents();

    QCOMPARE(reinterpret_cast<HWND>(window.winId()), native);
    BOOL modeAfter = TRUE;
    DWORD backdropAfter = 0;
    QVERIFY(SUCCEEDED(DwmGetWindowAttribute(native, darkMode, &modeAfter, sizeof(modeAfter))));
    QVERIFY(SUCCEEDED(DwmGetWindowAttribute(native, backdropType, &backdropAfter, sizeof(backdropAfter))));
    QCOMPARE(modeAfter, modeBefore);
    QCOMPARE(backdropAfter, backdropBefore);
#else
    QSKIP("This check needs Windows DWM.");
#endif
}

void AppThemeTest::keepsTheAcrylicBackgroundSlightlyTransparent_data()
{
    QTest::addColumn<bool>("light");
    QTest::addColumn<int>("minimumAlpha");
    QTest::addColumn<int>("maximumAlpha");
    QTest::newRow("dark") << false << 165 << 185;
    QTest::newRow("light") << true << 200 << 222;
}

void AppThemeTest::keepsTheAcrylicBackgroundSlightlyTransparent()
{
    QFETCH(bool, light);
    QFETCH(int, minimumAlpha);
    QFETCH(int, maximumAlpha);
    setAppTheme(light ? AppTheme::Light : AppTheme::Dark);

    BackdropWindow acrylic(true);
    const auto surface = acrylic.grab().toImage();
    const int alpha = surface.pixelColor(surface.rect().center()).alpha();
    QVERIFY(alpha >= minimumAlpha && alpha <= maximumAlpha);
    QCOMPARE(surface.pixelColor(0, 0).alpha(), 0);

    BackdropWindow opaque(false);
    const auto fallback = opaque.grab().toImage();
    QCOMPARE(fallback.pixelColor(fallback.rect().center()).alpha(), 255);
    QCOMPARE(fallback.pixelColor(0, 0).alpha(), 0);
}

void AppThemeTest::paintsStraightEdgesFullyAtFractionalScale()
{
    BackdropWindow window(false);
    window.resize(162, 122);
    QImage surface(QSize(203, 153), QImage::Format_ARGB32_Premultiplied);
    surface.setDevicePixelRatio(1.25);
    surface.fill(Qt::transparent);
    window.render(&surface);

    QCOMPARE(surface.pixelColor(surface.width() - 1, surface.height() / 2).alpha(), 255);
    QCOMPARE(surface.pixelColor(surface.width() / 2, surface.height() - 1).alpha(), 255);
    QCOMPARE(surface.pixelColor(0, 0).alpha(), 0);
}

QTEST_MAIN(AppThemeTest)
#include "app_theme_test.moc"
