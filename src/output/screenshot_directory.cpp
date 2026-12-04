#include "screenshot_directory.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QPointer>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace {
constexpr auto directorySetting = "output/screenshotDirectory";

QString absoluteDirectory(const QString &value)
{
    const QString path = QDir::fromNativeSeparators(value);
    if (path.isEmpty() || QDir::isRelativePath(path) || !QFileInfo(path).isNativePath()) {
        return {};
    }
    return QDir::cleanPath(path);
}

QString initialDirectory(const QString &current)
{
    if (QFileInfo(current).isDir()) {
        return current;
    }
    const auto pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    return QFileInfo(pictures).isDir() ? pictures : QDir::homePath();
}
}

QString ScreenshotDirectory::configured()
{
    QSettings settings;
    settings.setFallbacksEnabled(false);
    return absoluteDirectory(settings.value(QLatin1String(directorySetting)).toString());
}

QString ScreenshotDirectory::historyDirectory()
{
    const auto localData = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    return localData.isEmpty() ? QString() : QDir(localData).filePath(QStringLiteral("history"));
}

ScreenshotDirectory::Choice ScreenshotDirectory::chooseAndRemember(QWidget *parent)
{
    const auto title = QCoreApplication::translate("ScreenshotDirectory", "选择截图存储目录");
    const QPointer picker(new QFileDialog(parent, title, initialDirectory(configured())));
    picker->setFileMode(QFileDialog::Directory);
    picker->setOption(QFileDialog::ShowDirsOnly);
    const int result = picker->exec();
    if (!picker) {
        return {};
    }
    const QString selected = result == QDialog::Accepted ? picker->selectedFiles().value(0) : QString();
    delete picker.data();
    if (selected.isEmpty()) {
        return {};
    }

    const QString path = absoluteDirectory(selected);
    QTemporaryFile probe(QDir(path).filePath(QStringLiteral(".jieju-XXXXXX")));
    if (path.isEmpty() || !QFileInfo(path).isDir() || !probe.open()) {
        return {{}, QCoreApplication::translate("ScreenshotDirectory", "无法写入所选目录，请换个位置。")};
    }

    const auto error = QCoreApplication::translate("ScreenshotDirectory", "无法保存截图存储目录设置。");
    QSettings settings;
    settings.setFallbacksEnabled(false);
    const auto key = QLatin1String(directorySetting);
    const auto previous = settings.value(key);
    if (settings.status() != QSettings::NoError) {
        return {{}, error};
    }
    settings.setValue(key, path);
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        // 同步失败时恢复先前的值，也清掉 QSettings 中待写入的新值。
        if (previous.isValid()) {
            settings.setValue(key, previous);
        } else {
            settings.remove(key);
        }
        settings.sync();
        return {{}, error};
    }
    return {path, {}};
}
