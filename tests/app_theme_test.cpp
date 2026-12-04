#include "ui/app_theme.h"
#include "ui/tool_icons.h"

#include <QApplication>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetrics>
#include <QFrame>
#include <QPalette>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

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
