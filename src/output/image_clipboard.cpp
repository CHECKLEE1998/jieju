#include "image_clipboard.h"
#include "png_files.h"

#include <QClipboard>
#include <QDateTime>
#include <QGuiApplication>
#include <QMimeData>
#include <QStandardPaths>
#include <QUrl>

bool copyImageToClipboard(const QImage &image, const QFileInfo &source)
{
    if (image.isNull()) {
        return false;
    }

    auto *data = new QMimeData;
    data->setImageData(image);
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QDir directory(QDir(cache).filePath(QStringLiteral("clipboard")));
    QString path;
    if (!cache.isEmpty()) {
        path = source.isFile() ? PngFiles::copyNew(directory, source) : PngFiles::saveNew(directory, image);
        if (!path.isEmpty()) {
            data->setUrls({QUrl::fromLocalFile(path)});
#ifdef Q_OS_WIN
            // 资源管理器复制暂存文件，位图格式仍可用于粘贴到文档或聊天软件。
            QByteArray copyEffect(4, '\0');
            copyEffect[0] = '\1';
            data->setData(QStringLiteral("application/x-qt-windows-mime;value=\"Preferred DropEffect\""), copyEffect);
#endif
        }
    }
    QGuiApplication::clipboard()->setMimeData(data);

    if (!path.isEmpty()) {
        const auto cutoff = QDateTime::currentDateTime().addSecs(-600);
        const auto files = directory.entryInfoList({QStringLiteral("*.png")}, QDir::Files | QDir::NoSymLinks);
        for (const auto &file : files) {
            if (file.absoluteFilePath() != path && PngFiles::isGeneratedName(file.fileName())
                && qMax(file.birthTime(), file.lastModified()) < cutoff) {
                QFile::remove(file.absoluteFilePath());
            }
        }
    }
    return !path.isEmpty();
}
