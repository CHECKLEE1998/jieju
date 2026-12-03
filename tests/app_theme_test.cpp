#include "ui/app_theme.h"

#include <QApplication>
#include <QFrame>
#include <QPalette>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class AppThemeTest final : public QObject
{
    Q_OBJECT

private slots:
    void changesOpenWidgetsAndSavesPreference();
};

void AppThemeTest::changesOpenWidgetsAndSavesPreference()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    qApp->setOrganizationName(QStringLiteral("JiejuTests"));
    applyAppTheme(*qApp);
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

QTEST_MAIN(AppThemeTest)
#include "app_theme_test.moc"
