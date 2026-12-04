#include "capture/capture_toolbar_settings.h"
#include "output/png_files.h"
#include "output/screenshot_directory.h"
#include "settings/launch_on_startup.h"
#include "settings/shortcut_dialog.h"
#include "ui/app_theme.h"
#include "update/app_updater.h"

#include <QAccessible>
#include <QCheckBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QHelpEvent>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScreen>
#include <QScopeGuard>
#include <QScrollArea>
#include <QSettings>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QVariantAnimation>
#include <QtTest>
#include <algorithm>

class ProjectUrlProbe final : public QObject
{
    Q_OBJECT

public:
    QUrl opened;

public slots:
    void receive(const QUrl &url) { opened = url; }
};

class ShortcutDialogTest final : public QObject
{
    Q_OBJECT

private slots:
    void switchesSettingsPagesWithoutResizingOrEditingShortcut();
    void showsIconNavigationAndSeparateDirectoryPage();
    void configuresCaptureToolbar();
    void scrollsAcrossIntermediatePagesAndRetargetsFromTheCurrentPosition();
    void opensOneSidebarHintOnTheLeft();
    void buildsQuotedBackgroundCommandFromAnAbsolutePath();
    void changesScreenshotDirectoryWithoutClosingSettings();
    void showsSidebarFocusOnlyForKeyboardNavigation();
    void appliesAccentFromAppearanceSettings();
    void editsDefaultScreenshotFilename();
    void opensTheGitHubProjectFromAbout();
};

void ShortcutDialogTest::switchesSettingsPagesWithoutResizingOrEditingShortcut()
{
    AppUpdater updater;
    const auto defaultShortcut = defaultCaptureShortcut();
    ShortcutDialog dialog(defaultShortcut, updater, [](const QKeySequence &) { return QString(); });
    dialog.show();
    const QSize dialogSize = dialog.size();
    auto *editor = dialog.findChild<QKeySequenceEdit *>(QStringLiteral("shortcutEditor"));
    QVERIFY(editor && editor->isVisible());
    auto *about = dialog.findChild<QPushButton *>(QStringLiteral("settingsAbout"));
    QVERIFY(about);
    about->setFocus();
    QTest::keyClick(about, Qt::Key_Space);
    QVERIFY(about->isChecked());
    QTRY_VERIFY(!editor->isVisible());
#ifdef Q_OS_WIN
    const auto *update = dialog.findChild<QPushButton *>(QStringLiteral("updateAction"));
    QVERIFY(update);
    QTRY_VERIFY(update->isVisible());
#endif
    QCOMPARE(dialog.size(), dialogSize);

    dialog.recordShortcut(QKeySequence(Qt::CTRL | Qt::Key_F10));
    auto *appearance = dialog.findChild<QPushButton *>(QStringLiteral("settingsAppearance"));
    QVERIFY(appearance);
    QTest::mouseClick(appearance, Qt::LeftButton);
    QVERIFY(appearance->isChecked());
    const auto *theme = dialog.findChild<QPushButton *>(QStringLiteral("lightTheme"));
    QVERIFY(theme);
    QTRY_VERIFY(theme->isVisible());
#ifdef Q_OS_WIN
    auto *startup = dialog.findChild<QCheckBox *>(QStringLiteral("launchOnStartup"));
    QVERIFY(startup && startup->isVisible());
    QCOMPARE(startup->isChecked(), LaunchOnStartup::isEnabled());
    const auto *accessibleSwitch = QAccessible::queryAccessibleInterface(startup);
    QVERIFY(accessibleSwitch);
    QCOMPARE(accessibleSwitch->role(), QAccessible::CheckBox);
    QVERIFY(accessibleSwitch->state().focusable && accessibleSwitch->state().checkable);
    QCOMPARE(accessibleSwitch->text(QAccessible::Name), QStringLiteral("开机自动启动"));
    // 断开持久化回调，只验证键盘和鼠标操作，避免写入真实注册表。
    QVERIFY(QObject::disconnect(startup, SIGNAL(clicked(bool)), &dialog, nullptr));
    const bool initialState = startup->isChecked();
    startup->setFocus();
    QTest::keyClick(startup, Qt::Key_Space);
    QCOMPARE(startup->isChecked(), !initialState);
    QTest::mouseClick(startup, Qt::LeftButton, Qt::NoModifier,
                      QPoint(startup->width() - 5, startup->height() / 2));
    QCOMPARE(startup->isChecked(), initialState);
    QVERIFY(!update->isVisible());
#endif
    QCOMPARE(dialog.size(), dialogSize);

    auto *shortcuts = dialog.findChild<QPushButton *>(QStringLiteral("settingsShortcuts"));
    QVERIFY(shortcuts);
    QTest::mouseClick(shortcuts, Qt::LeftButton);
    QVERIFY(shortcuts->isChecked());
    QTRY_VERIFY(editor->isVisible());
    QCOMPARE(editor->keySequence(), defaultShortcut);
    QCOMPARE(dialog.size(), dialogSize);

    dialog.setPage(ShortcutDialog::Page::About);
    QVERIFY(about->isChecked());
    QVERIFY(!editor->isVisible());
}

void ShortcutDialogTest::showsIconNavigationAndSeparateDirectoryPage()
{
    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.show();
    const auto dialogSize = dialog.size();
    auto *shortcuts = dialog.findChild<QPushButton *>(QStringLiteral("settingsShortcuts"));
    auto *appearance = dialog.findChild<QPushButton *>(QStringLiteral("settingsAppearance"));
    auto *directories = dialog.findChild<QPushButton *>(QStringLiteral("settingsDirectories"));
    auto *toolbar = dialog.findChild<QPushButton *>(QStringLiteral("settingsCaptureToolbar"));
    auto *about = dialog.findChild<QPushButton *>(QStringLiteral("settingsAbout"));
    QVERIFY(shortcuts);
    QVERIFY(shortcuts->text().isEmpty());
    QVERIFY(appearance && directories && toolbar && about);
    for (const auto *button : {shortcuts, appearance, directories, toolbar, about}) {
        QVERIFY(button->text().isEmpty());
        QVERIFY(!button->icon().isNull());
        QVERIFY(!button->accessibleName().isEmpty());
        QCOMPARE(button->toolTip(), button->accessibleName());
        QVERIFY(button->focusPolicy() & Qt::TabFocus);
    }

    const auto *pages = dialog.findChild<QStackedWidget *>(QStringLiteral("settingsPages"));
    const auto *chooseDirectory = dialog.findChild<QPushButton *>(QStringLiteral("chooseScreenshotDirectory"));
    const auto *openHistory = dialog.findChild<QPushButton *>(QStringLiteral("openHistoryDirectory"));
    const auto *theme = dialog.findChild<QPushButton *>(QStringLiteral("lightTheme"));
    const auto *heading = dialog.findChild<QWidget *>(QStringLiteral("settingsHeadingViewport"));
    const auto *divider = dialog.findChild<QFrame *>(QStringLiteral("settingsColumnDivider"));
    QVERIFY(pages && chooseDirectory && openHistory && theme && heading && divider);
    QVERIFY(divider->isVisible());
    QCOMPARE(divider->width(), 1);
    QVERIFY(divider->mapTo(&dialog, QPoint()).x() > toolbar->mapTo(&dialog, toolbar->rect().topRight()).x());
    QVERIFY(divider->mapTo(&dialog, QPoint()).x() < heading->mapTo(&dialog, QPoint()).x());
    const auto pageTitle = [heading] {
        for (const auto *label : heading->findChildren<QLabel *>(QStringLiteral("settingsPageTitle"))) {
            if (label->mapTo(heading, QPoint()).y() == 0) {
                return label->text();
            }
        }
        return QString();
    };
    QCOMPARE(pageTitle(), QStringLiteral("按键设置"));

    QTest::mouseClick(appearance, Qt::LeftButton);
    QTRY_COMPARE(pageTitle(), QStringLiteral("个性化"));
    QTRY_VERIFY(theme->isVisible());
    QVERIFY(!chooseDirectory->isVisible() && !openHistory->isVisible());

    directories->setFocus();
    QTest::keyClick(directories, Qt::Key_Space);
    QVERIFY(directories->isChecked());
    QTRY_COMPARE(pageTitle(), QStringLiteral("目录"));
    QTRY_VERIFY(chooseDirectory->isVisible() && openHistory->isVisible());
    QVERIFY(!theme->isVisible());
    QCOMPARE(dialog.size(), dialogSize);
}

void ShortcutDialogTest::configuresCaptureToolbar()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto format = QSettings::defaultFormat();
    const auto organization = QCoreApplication::organizationName();
    const auto restoreSettings = qScopeGuard([format, organization] {
        QSettings::setDefaultFormat(format);
        QCoreApplication::setOrganizationName(organization);
    });
    QCoreApplication::setOrganizationName(QStringLiteral("JiejuShortcutDialogTest"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    QCOMPARE(QSettings().status(), QSettings::NoError);

    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.show();
    auto *toolbar = dialog.findChild<QPushButton *>(QStringLiteral("settingsCaptureToolbar"));
    QVERIFY(toolbar);
    QTest::mouseClick(toolbar, Qt::LeftButton);
    auto *page = dialog.findChild<QWidget *>(QStringLiteral("settingsToolbarPage"));
    QVERIFY(page);
    QTRY_VERIFY(page->isVisible());
    const auto switches = page->findChildren<QCheckBox *>();
    QCOMPARE(switches.size(), qsizetype(CaptureToolbarSettings::items().size()));
    auto *continueSwitch = page->findChild<QCheckBox *>(QStringLiteral("continueSelectionSwitch"));
    auto *arrowSwitch = page->findChild<QCheckBox *>(QStringLiteral("arrowAnnotationSwitch"));
    auto *cancelSwitch = page->findChild<QCheckBox *>(QStringLiteral("cancelSelectionSwitch"));
    auto *confirmSwitch = page->findChild<QCheckBox *>(QStringLiteral("confirmSelectionSwitch"));
    QVERIFY(continueSwitch && arrowSwitch && cancelSwitch && confirmSwitch);
    QVERIFY(arrowSwitch->isChecked());
    QVERIFY(!continueSwitch->isChecked());
    for (const auto *fixed : {cancelSwitch, confirmSwitch}) {
        QVERIFY(fixed->isChecked());
        QVERIFY(!fixed->isEnabled());
    }

    auto *scroll = page->findChild<QScrollArea *>(QStringLiteral("settingsToolbarOptions"));
    QVERIFY(scroll);
    scroll->ensureWidgetVisible(continueSwitch);
    QTest::mouseClick(continueSwitch, Qt::LeftButton);
    QVERIFY(continueSwitch->isChecked());
    scroll->ensureWidgetVisible(arrowSwitch);
    arrowSwitch->setFocus();
    QTest::keyClick(arrowSwitch, Qt::Key_Space);
    QVERIFY(!arrowSwitch->isChecked());
    ShortcutDialog reopened(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    auto *savedContinue = reopened.findChild<QCheckBox *>(continueSwitch->objectName());
    auto *savedArrow = reopened.findChild<QCheckBox *>(arrowSwitch->objectName());
    QVERIFY(savedContinue && savedContinue->isChecked());
    QVERIFY(savedArrow && !savedArrow->isChecked());
}

void ShortcutDialogTest::scrollsAcrossIntermediatePagesAndRetargetsFromTheCurrentPosition()
{
    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.show();
    auto *pages = dialog.findChild<QStackedWidget *>(QStringLiteral("settingsPages"));
    auto *indicator = dialog.findChild<QFrame *>(QStringLiteral("settingsPageIndicator"));
    auto *motion = dialog.findChild<QVariantAnimation *>(QStringLiteral("settingsPageMotion"));
    auto *appearance = dialog.findChild<QPushButton *>(QStringLiteral("settingsAppearance"));
    auto *directories = dialog.findChild<QPushButton *>(QStringLiteral("settingsDirectories"));
    auto *about = dialog.findChild<QPushButton *>(QStringLiteral("settingsAbout"));
    auto *heading = dialog.findChild<QWidget *>(QStringLiteral("settingsHeadingViewport"));
    QVERIFY(pages && indicator && motion && appearance && directories && about && heading);

    QCOMPARE(indicator->width(), 3);
    auto *start = dialog.findChild<QPushButton *>(QStringLiteral("settingsShortcuts"));
    QVERIFY(start);
    const int firstY = indicator->geometry().center().y();
    QCOMPARE(firstY, start->geometry().center().y());
    const QRect bodyBounds = pages->geometry();
    auto *body = pages->currentWidget();
    auto *marker = new QFrame(body);
    marker->setStyleSheet(QStringLiteral("background: #f00000;"));
    marker->setGeometry(body->width() - 18, 18, 12, 12);
    marker->show();
    auto *panel = pages->parentWidget();
    const QPoint markerPoint = marker->mapTo(panel, marker->rect().center());
    const auto markerColor = [panel, markerPoint] {
        const auto frame = panel->grab();
        return frame.toImage().pixelColor(markerPoint * frame.devicePixelRatio());
    };
    QCOMPARE(markerColor(), QColor("#f00000"));
    dialog.setPage(ShortcutDialog::Page::About);
    QCOMPARE(pages->currentIndex(), static_cast<int>(ShortcutDialog::Page::About));
    QCOMPARE(motion->startValue().toReal(), 0.0);
    QCOMPARE(motion->endValue().toReal(), 4.0);
    const int longDuration = motion->duration();
    QVERIFY(!pages->isVisible());
    motion->setCurrentTime(longDuration / 4);
    QCOMPARE(pages->geometry(), bodyBounds);
    const auto faded = markerColor();
    QVERIFY(faded.red() > faded.green() + 80);
    QVERIFY(faded != QColor("#f00000"));

    motion->setCurrentTime(longDuration / 2);
    QCOMPARE(motion->currentValue().toReal(), 2.0);
    const int middleY = indicator->geometry().center().y();
    QCOMPARE(middleY, directories->geometry().center().y());
    auto *titleStrip = heading->findChild<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
    QVERIFY(titleStrip);
    QCOMPARE(titleStrip->y(), -2 * heading->height());
    QVERIFY(markerColor().red() - markerColor().green() < 80);
    if (auto *focused = dialog.focusWidget()) {
        QVERIFY(!pages->isAncestorOf(focused));
    }

    dialog.setPage(ShortcutDialog::Page::Appearance);
    QCOMPARE(pages->currentIndex(), static_cast<int>(ShortcutDialog::Page::Appearance));
    QCOMPARE(indicator->geometry().center().y(), middleY);
    QCOMPARE(motion->startValue().toReal(), 2.0);
    QVERIFY(motion->duration() < longDuration);
    QTRY_VERIFY(pages->isVisible());
    QCOMPARE(indicator->geometry().center().y(), appearance->geometry().center().y());
}

void ShortcutDialogTest::opensOneSidebarHintOnTheLeft()
{
    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.move(160, 80);
    dialog.show();
    auto *appearance = dialog.findChild<QPushButton *>(QStringLiteral("settingsAppearance"));
    auto *directories = dialog.findChild<QPushButton *>(QStringLiteral("settingsDirectories"));
    auto *hint = dialog.findChild<QLabel *>(QStringLiteral("settingsSidebarHint"));
    QVERIFY(appearance && directories && hint);
    const auto hover = [](QPushButton *tab) {
        const auto local = tab->rect().center();
        QHelpEvent event(QEvent::ToolTip, local, tab->mapToGlobal(local));
        QCoreApplication::sendEvent(tab, &event);
    };
    hover(appearance);
    QVERIFY(hint->isVisible());
    QCOMPARE(hint->text(), appearance->accessibleName());
    QVERIFY(hint->frameGeometry().right() < appearance->mapToGlobal(QPoint()).x());
    hover(directories);
    QVERIFY(hint->isVisible());
    QCOMPARE(hint->text(), directories->accessibleName());
    QEvent leave(QEvent::Leave);
    QCoreApplication::sendEvent(directories, &leave);
    QVERIFY(!hint->isVisible());

    dialog.move(0, 0);
    hover(appearance);
    QVERIFY(hint->isVisible());
    QVERIFY(appearance->screen()->availableGeometry().contains(hint->frameGeometry()));
    const QRect anchor(appearance->mapToGlobal(QPoint()), appearance->size());
    QVERIFY(!hint->frameGeometry().intersects(anchor));
}

void ShortcutDialogTest::buildsQuotedBackgroundCommandFromAnAbsolutePath()
{
#ifdef Q_OS_WIN
    const auto executable = QStringLiteral("C:/Program Files/截居/Jieju.exe");
    const auto command = QStringLiteral("\"C:\\Program Files\\截居\\Jieju.exe\" --background");
#else
    const auto executable = QStringLiteral("/opt/截居 release/Jieju");
    const auto command = QStringLiteral("\"/opt/截居 release/Jieju\" --background");
#endif
    QCOMPARE(LaunchOnStartup::command(executable), command);
    QVERIFY(LaunchOnStartup::command(QStringLiteral("Jieju.exe")).isEmpty());
    QVERIFY(LaunchOnStartup::command(executable + QString(260, u'a')).isEmpty());
}

void ShortcutDialogTest::changesScreenshotDirectoryWithoutClosingSettings()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
    QCoreApplication::setOrganizationName(QStringLiteral("JiejuShortcutDialogTest"));
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    const auto key = QStringLiteral("output/screenshotDirectory");
    const auto previous = directory.filePath(QStringLiteral("first"));
    const auto selected = directory.filePath(QString(100, u'长'));
    QVERIFY(QDir().mkdir(previous));
    QVERIFY(QDir().mkdir(selected));
    QSettings().setValue(key, previous);

    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.setPage(ShortcutDialog::Page::Directories);
    dialog.show();
    const auto originalSize = dialog.size();
    auto *choose = dialog.findChild<QPushButton *>(QStringLiteral("chooseScreenshotDirectory"));
    QVERIFY(choose && choose->isVisible());
    QSignalSpy finished(&dialog, &QDialog::finished);

    QString initial;
    QTimer::singleShot(0, &dialog, [&] {
        if (auto *picker = dialog.findChild<QFileDialog *>()) {
            initial = picker->directory().absolutePath();
            picker->reject();
        }
    });
    choose->click();
    QCOMPARE(initial, previous);
    QCOMPARE(QSettings().value(key).toString(), previous);
    QVERIFY(dialog.isVisible() && choose->isVisible());

    QTimer::singleShot(0, &dialog, [&] {
        if (auto *picker = dialog.findChild<QFileDialog *>()) {
            picker->selectFile(selected);
            QMetaObject::invokeMethod(picker, "accept");
        }
    });
    choose->click();
    QCOMPARE(QSettings().value(key).toString(), selected);
    QCOMPARE(ScreenshotDirectory::configured(), selected);
    QCOMPARE(finished.size(), 0);
    QVERIFY(dialog.isVisible() && choose->isVisible());
    QCOMPARE(dialog.size(), originalSize);
    const auto labels = dialog.findChildren<QLabel *>();
    QVERIFY(std::any_of(labels.begin(), labels.end(), [&selected](const QLabel *label) {
        return label->isVisible() && label->toolTip() == QDir::toNativeSeparators(selected)
            && label->text().contains(u'…');
    }));
}

void ShortcutDialogTest::showsSidebarFocusOnlyForKeyboardNavigation()
{
    applyAppTheme(*qApp);
    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.show();
    dialog.activateWindow();
    QTRY_VERIFY(dialog.isActiveWindow());
    QCOMPARE(dialog.height(), qMin(400, dialog.screen()->availableGeometry().height() - 24));
    auto *editor = dialog.findChild<QKeySequenceEdit *>(QStringLiteral("shortcutEditor"));
    auto *appearance = dialog.findChild<QPushButton *>(QStringLiteral("settingsAppearance"));
    QVERIFY(editor && appearance);
    editor->setFocus(Qt::TabFocusReason);
    QTest::mouseClick(appearance, Qt::LeftButton);
    QVERIFY(appearance->isChecked());
    const auto border = [appearance] {
        const auto image = appearance->grab().toImage();
        return image.pixelColor(image.width() / 2, 0);
    };
    const QColor accent = appearance->palette().color(QPalette::Link);
    QVERIFY(border() != accent);
    appearance->clearFocus();
    appearance->setFocus(Qt::TabFocusReason);
    QTRY_COMPARE(border(), accent);
    QTest::mouseClick(appearance, Qt::LeftButton);
    QVERIFY(border() != accent);
}

void ShortcutDialogTest::appliesAccentFromAppearanceSettings()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("JiejuShortcutDialogTest"));
    applyAppTheme(*qApp);

    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.setPage(ShortcutDialog::Page::Appearance);
    dialog.show();
    auto *blue = dialog.findChild<QPushButton *>(QStringLiteral("blueAccent"));
    auto *red = dialog.findChild<QPushButton *>(QStringLiteral("redAccent"));
    auto *green = dialog.findChild<QPushButton *>(QStringLiteral("greenAccent"));
    auto *yellow = dialog.findChild<QPushButton *>(QStringLiteral("yellowAccent"));
    QVERIFY(blue && red && green && yellow && blue->isChecked());
    for (auto *swatch : {blue, red, green, yellow}) {
        QVERIFY(swatch->text().isEmpty());
        QVERIFY(!swatch->toolTip().isEmpty());
        QCOMPARE(swatch->toolTip(), swatch->accessibleName());
    }
    QVERIFY(red->isVisible() && !red->icon().isNull());
    const auto redBefore = red->icon().pixmap(red->iconSize()).toImage();
    QTest::mouseClick(red, Qt::LeftButton);
    QCOMPARE(appAccent(), AppAccent::Red);
    QCOMPARE(dialog.palette().color(QPalette::Link), appAccentColor(AppAccent::Red, AppTheme::Dark));
    QVERIFY(red->isChecked() && !blue->isChecked());
    QVERIFY(red->icon().pixmap(red->iconSize()).toImage() != redBefore);

    ShortcutDialog reopened(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    QVERIFY(reopened.findChild<QPushButton *>(QStringLiteral("redAccent"))->isChecked());
}

void ShortcutDialogTest::editsDefaultScreenshotFilename()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("JiejuShortcutDialogTest"));

    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.setPage(ShortcutDialog::Page::Directories);
    dialog.show();
    auto *prefix = dialog.findChild<QLineEdit *>(QStringLiteral("screenshotFilenamePrefix"));
    auto *example = dialog.findChild<QLabel *>(QStringLiteral("screenshotFilenameExample"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("saveScreenshotFilenamePrefix"));
    QVERIFY(prefix && example && save && prefix->isVisible());
    QCOMPARE(prefix->text(), QStringLiteral("JieJu"));
    prefix->setText(QStringLiteral("  工作截图  "));
    QVERIFY(example->text().contains(QStringLiteral("工作截图-")));
    QTest::mouseClick(save, Qt::LeftButton);
    QCOMPARE(prefix->text(), QStringLiteral("工作截图"));
    QCOMPARE(PngFiles::filenamePrefix(), prefix->text());
    QVERIFY(PngFiles::suggestedName(QDir(settings.path())).startsWith(QStringLiteral("工作截图-")));

    prefix->setText(QStringLiteral("无效/名称"));
    QTest::mouseClick(save, Qt::LeftButton);
    QVERIFY(!example->isVisible());
    QCOMPARE(PngFiles::filenamePrefix(), QStringLiteral("工作截图"));
    prefix->clear();
    QTest::keyClick(prefix, Qt::Key_Return);
    QCOMPARE(PngFiles::filenamePrefix(), QStringLiteral("JieJu"));
    QVERIFY(example->isVisible());
    QVERIFY(dialog.isVisible());
}

void ShortcutDialogTest::opensTheGitHubProjectFromAbout()
{
    QTemporaryDir settings;
    QVERIFY(settings.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings.path());
    QCoreApplication::setOrganizationName(QStringLiteral("JiejuShortcutDialogTest"));
    applyAppTheme(*qApp);
    AppUpdater updater;
    ShortcutDialog dialog(defaultCaptureShortcut(), updater, [](const QKeySequence &) { return QString(); });
    dialog.setPage(ShortcutDialog::Page::About);
    dialog.show();
    auto *link = dialog.findChild<QPushButton *>(QStringLiteral("openGitHubProject"));
    QVERIFY(link && link->isVisible());
    QVERIFY(link->text().isEmpty());
    QVERIFY(link->toolTip().contains(QStringLiteral("GitHub")));
    QCOMPARE(link->accessibleName(), link->toolTip());
    const auto darkIcon = link->icon().pixmap(link->iconSize()).toImage();
    QVERIFY(!darkIcon.isNull());

    setAppTheme(AppTheme::Light);
    const auto lightIcon = link->icon().pixmap(link->iconSize()).toImage();
    QVERIFY(!lightIcon.isNull() && darkIcon != lightIcon);

    ProjectUrlProbe probe;
    const auto scheme = QStringLiteral("https");
    QDesktopServices::setUrlHandler(scheme, &probe, "receive");
    const auto unsetHandler = qScopeGuard([scheme] { QDesktopServices::unsetUrlHandler(scheme); });
    const auto project = QUrl(QStringLiteral("https://github.com/CHECKLEE1998/jieju"));
    QTest::mouseClick(link, Qt::LeftButton);
    QCOMPARE(probe.opened, project);
    probe.opened.clear();
    link->setFocus(Qt::TabFocusReason);
    QTest::keyClick(link, Qt::Key_Space);
    QCOMPARE(probe.opened, project);
}

QTEST_MAIN(ShortcutDialogTest)
#include "shortcut_dialog_test.moc"
