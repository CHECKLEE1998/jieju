#include "png_files.h"

#include <QDateTime>
#include <QFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryFile>

QString PngFiles::suggestedName(const QDir &directory, const QFileInfo &source)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\AJieJu-[0-9]{8}-[0-9]+\.png\z)"));
    const QString original = source.fileName();
    if (pattern.match(original).hasMatch() && !directory.exists(original)) {
        return original;
    }

    const QDate date = source.lastModified().date();
    const QString prefix = QStringLiteral("JieJu-%1-")
        .arg((date.isValid() ? date : QDate::currentDate()).toString(QStringLiteral("yyyyMMdd")));
    const QDir current(directory.absolutePath());
    const auto names = current.entryList({prefix + QStringLiteral("*.png")}, QDir::Files);
    quint64 highest = 0;
    for (const QString &name : names) {
        bool numeric = false;
        const auto sequence = QStringView(name).sliced(prefix.size(), name.size() - prefix.size() - 4)
            .toULongLong(&numeric);
        if (numeric) {
            highest = qMax(highest, sequence);
        }
    }
    return QStringLiteral("%1%2.png").arg(prefix).arg(highest + 1, 3, 10, QLatin1Char('0'));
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
