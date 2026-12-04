#include "png_files.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTemporaryFile>

#include <limits>

namespace {
constexpr auto filenamePrefixSetting = "output/filenamePrefix";
constexpr int maxPrefixLength = 255 - (1 + 8 + 1 + 20 + 4);

bool validFilenamePrefix(const QString &prefix)
{
    static const QRegularExpression invalidCharacters(QStringLiteral(R"([<>:"/\\|?*\x00-\x1f])"));
    static const QRegularExpression deviceName(QStringLiteral(R"(\A(?:CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³]) *\.)"),
                                               QRegularExpression::CaseInsensitiveOption);
    return !prefix.isEmpty() && prefix.size() <= maxPrefixLength
        && !invalidCharacters.match(prefix).hasMatch() && !deviceName.match(prefix).hasMatch();
}

QString generatedPrefix(const QString &filename)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\A(.+)-[0-9]{8}-[0-9]+\.png\z)"),
                                            QRegularExpression::CaseInsensitiveOption);
    const QString prefix = pattern.match(filename).captured(1);
    return validFilenamePrefix(prefix) ? prefix : QString();
}
}

QString PngFiles::filenamePrefix()
{
    QSettings settings;
    settings.setFallbacksEnabled(false);
    const QString prefix = settings.value(QLatin1String(filenamePrefixSetting)).toString().trimmed();
    return validFilenamePrefix(prefix) ? prefix : QStringLiteral("JieJu");
}

QString PngFiles::saveFilenamePrefix(const QString &prefix)
{
    const QString name = prefix.trimmed();
    if (!name.isEmpty() && !validFilenamePrefix(name)) {
        return QCoreApplication::translate("PngFiles", "请输入有效的文件名前缀，避免使用 /、\\、: 等符号。");
    }

    const auto failure = QCoreApplication::translate("PngFiles", "无法保存默认截图名称。");
    QSettings settings;
    settings.setFallbacksEnabled(false);
    const auto key = QLatin1String(filenamePrefixSetting);
    const auto previous = settings.value(key);
    if (settings.status() != QSettings::NoError) {
        return failure;
    }
    if (name.isEmpty()) {
        settings.remove(key);
    } else {
        settings.setValue(key, name);
    }
    settings.sync();
    if (settings.status() == QSettings::NoError) {
        return {};
    }
    if (previous.isValid()) {
        settings.setValue(key, previous);
    } else {
        settings.remove(key);
    }
    settings.sync();
    return failure;
}

bool PngFiles::isGeneratedName(const QString &filename)
{
    return !generatedPrefix(filename).isEmpty();
}

QString PngFiles::suggestedName(const QDir &directory, const QFileInfo &source)
{
    const QString original = source.fileName();
    const QString sourcePrefix = generatedPrefix(original);
    if (!sourcePrefix.isEmpty() && !directory.exists(original)) {
        return original;
    }

    const QDate date = source.lastModified().date();
    const QString stem = sourcePrefix.isEmpty() ? filenamePrefix() : sourcePrefix;
    const QString prefix = stem + u'-'
        + (date.isValid() ? date : QDate::currentDate()).toString(QStringLiteral("yyyyMMdd")) + u'-';
    const QDir current(directory.absolutePath());
    const auto names = current.entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Unsorted);
    quint64 highest = 0;
    for (const QString &name : names) {
        if (!name.startsWith(prefix, Qt::CaseInsensitive) || name.size() <= prefix.size() + 4) {
            continue;
        }
        bool numeric = false;
        const auto sequence = QStringView(name).sliced(prefix.size(), name.size() - prefix.size() - 4)
            .toULongLong(&numeric);
        if (numeric) {
            highest = qMax(highest, sequence);
        }
    }
    quint64 sequence = highest < std::numeric_limits<quint64>::max() ? highest + 1 : 1;
    QString filename;
    do {
        filename = prefix + QString::number(sequence++).rightJustified(3, u'0') + QStringLiteral(".png");
    } while (current.exists(filename));
    return filename;
}

QString PngFiles::saveNew(const QDir &directory, const QImage &image)
{
    if (image.isNull() || !QDir().mkpath(directory.absolutePath())) {
        return {};
    }
    // 先完整编码，再用不覆盖目标的重命名提交，避免留下半张图或覆盖重名文件。
    QTemporaryFile file(directory.filePath(QStringLiteral(".jieju-XXXXXX")));
    if (!file.open() || !image.save(&file, "PNG") || !file.flush()) {
        return {};
    }
    file.close();
    const QString path = directory.filePath(suggestedName(directory));
    if (!file.rename(path)) {
        return {};
    }
    file.setAutoRemove(false);
    return path;
}

QString PngFiles::copyNew(const QDir &directory, const QFileInfo &source)
{
    if (!source.isFile() || !QDir().mkpath(directory.absolutePath())) {
        return {};
    }
    const QString destination = directory.filePath(suggestedName(directory, source));
    return QFile::copy(source.absoluteFilePath(), destination) ? destination : QString();
}

bool PngFiles::save(const QString &path, const QImage &image, QString *error)
{
    QSaveFile file(path);
    if (file.open(QIODevice::WriteOnly) && image.save(&file, "PNG") && file.commit()) {
        return true;
    }
    if (error && file.error() != QFileDevice::NoError) {
        *error = file.errorString();
    }
    return false;
}
