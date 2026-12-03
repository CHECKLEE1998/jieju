#include "capture_history.h"
#include "output/png_files.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QPainter>

#include <algorithm>

namespace {
bool newestFirst(const QFileInfo &left, const QFileInfo &right)
{
    const auto leftTime = left.lastModified();
    const auto rightTime = right.lastModified();
    return leftTime != rightTime ? leftTime > rightTime : left.fileName() > right.fileName();
}
}

CaptureHistory::CaptureHistory(const QString &directory, QObject *parent)
    : QAbstractListModel(parent), m_directory(directory)
{
    if (!m_directory.isEmpty()) {
        m_files = QDir(m_directory).entryInfoList({QStringLiteral("*.png")},
                                                 QDir::Files | QDir::NoSymLinks);
        std::sort(m_files.begin(), m_files.end(), newestFirst);
    }
}

int CaptureHistory::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_files.size());
}

bool CaptureHistory::removeRows(int row, int count, const QModelIndex &parent)
{
    if (parent.isValid() || row < 0 || row >= m_files.size() || count <= 0 || count > m_files.size() - row) {
        return false;
    }

    bool removedAll = true;
    for (int i = row + count - 1; i >= row; --i) {
        const QString path = m_files.at(i).absoluteFilePath();
        if (!QFile::remove(path) && QFileInfo::exists(path)) {
            removedAll = false;
            continue;
        }
        beginRemoveRows({}, i, i);
        m_files.removeAt(i);
        m_thumbnails.remove(path);
        endRemoveRows();
    }
    return removedAll;
}

QVariant CaptureHistory::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.model() != this || index.row() >= m_files.size()) {
        return {};
    }

    const auto &file = m_files.at(index.row());
    if (role == Qt::DisplayRole || role == Qt::ToolTipRole || role == Qt::AccessibleTextRole) {
        return file.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    }
    if (role != Qt::DecorationRole) {
        return {};
    }

    const QString path = file.absoluteFilePath();
    if (const auto *cached = m_thumbnails.object(path)) {
        return *cached;
    }

    const QSize canvas(48, 36);
    QImageReader reader(path, "png");
    const QSize original = reader.size();
    if (original.isEmpty()) {
        return {};
    }
    reader.setScaledSize(original.scaled(canvas, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
    const QImage image = reader.read();
    if (image.isNull()) {
        return {};
    }
    QPixmap thumbnail(canvas);
    thumbnail.fill(Qt::transparent);
    {
        QPainter painter(&thumbnail);
        painter.drawImage(QPoint((canvas.width() - image.width()) / 2,
                                 (canvas.height() - image.height()) / 2), image);
    }
    const QIcon icon(thumbnail);
    m_thumbnails.insert(path, new QIcon(icon));
    return icon;
}

QModelIndex CaptureHistory::store(const QImage &image)
{
    if (image.isNull() || m_directory.isEmpty()) {
        return {};
    }

    const QString path = PngFiles::saveNew(QDir(m_directory), image);
    if (path.isEmpty()) {
        return {};
    }

    const QFileInfo file(path);
    const auto position = std::lower_bound(m_files.cbegin(), m_files.cend(), file, newestFirst);
    const int row = int(position - m_files.cbegin());
    beginInsertRows({}, row, row);
    m_files.insert(row, file);
    endInsertRows();
    return index(row, 0);
}

QFileInfo CaptureHistory::file(const QModelIndex &index) const
{
    if (!index.isValid() || index.model() != this || index.row() >= m_files.size()) {
        return {};
    }
    return m_files.at(index.row());
}

QImage CaptureHistory::image(const QModelIndex &index) const
{
    const QFileInfo source = file(index);
    return source.filePath().isEmpty() ? QImage() : QImageReader(source.absoluteFilePath(), "png").read();
}
