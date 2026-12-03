#pragma once

#include <QAbstractListModel>
#include <QCache>
#include <QFileInfo>
#include <QIcon>
#include <QImage>

class CaptureHistory final : public QAbstractListModel
{
public:
    explicit CaptureHistory(const QString &directory, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    bool removeRows(int row, int count, const QModelIndex &parent = {}) override;
    QVariant data(const QModelIndex &index, int role) const override;
    QModelIndex store(const QImage &image);
    QFileInfo file(const QModelIndex &index) const;
    QImage image(const QModelIndex &index) const;

private:
    const QString m_directory;
    QFileInfoList m_files;
    mutable QCache<QString, QIcon> m_thumbnails{48};
};
