#include "output/screenshot_directory.h"
#include "settings/launch_on_startup.h"
#include "settings/shortcut_dialog.h"
#include "update/app_updater.h"

#include <QDir>
#include <QFileDialog>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <algorithm>

class ShortcutDialogTest final : public QObject
{
    Q_OBJECT

private slots:
    void switchesSettingsPagesWithoutResizingOrEditingShortcut();
    void buildsQuotedBackgroundCommandFromAnAbsolutePath();
    void changesScreenshotDirectoryWithoutClosingSettings();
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
    QVERIFY(!editor->isVisible());
#ifdef Q_OS_WIN
    const auto *update = dialog.findChild<QPushButton *>(QStringLiteral("updateAction"));
    QVERIFY(update && update->isVisible());
#endif
    QCOMPARE(dialog.size(), dialogSize);

    dialog.recordShortcut(QKeySequence(Qt::CTRL | Qt::Key_F10));
    auto *appearance = dialog.findChild<QPushButton *>(QStringLiteral("settingsAppearance"));
    QVERIFY(appearance);
    QTest::mouseClick(appearance, Qt::LeftButton);
    QVERIFY(appearance->isChecked());
    const auto *theme = dialog.findChild<QPushButton *>(QStringLiteral("lightTheme"));
    QVERIFY(theme && theme->isVisible());
#ifdef Q_OS_WIN
    const auto *startup = dialog.findChild<QPushButton *>(QStringLiteral("launchOnStartup"));
    QVERIFY(startup && startup->isVisible());
    QVERIFY(!update->isVisible());
#endif
    QCOMPARE(dialog.size(), dialogSize);

    auto *shortcuts = dialog.findChild<QPushButton *>(QStringLiteral("settingsShortcuts"));
    QVERIFY(shortcuts);
    QTest::mouseClick(shortcuts, Qt::LeftButton);
    QVERIFY(shortcuts->isChecked());
    QVERIFY(editor->isVisible());
    QCOMPARE(editor->keySequence(), defaultShortcut);
    QCOMPARE(dialog.size(), dialogSize);

    dialog.setPage(ShortcutDialog::Page::About);
    QVERIFY(about->isChecked());
    QVERIFY(!editor->isVisible());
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
    dialog.setPage(ShortcutDialog::Page::Appearance);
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

QTEST_MAIN(ShortcutDialogTest)
#include "shortcut_dialog_test.moc"
