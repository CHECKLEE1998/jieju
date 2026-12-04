#pragma once

#include <QAbstractListModel>
#include <QCache>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QSet>
#include <QStringList>

class CaptureHistory final : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Role { GroupLabelRole = Qt::UserRole + 1 };

    explicit CaptureHistory(const QString &directory, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    bool removeRows(int row, int count, const QModelIndex &parent = {}) override;
    QVariant data(const QModelIndex &index, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role) override;
    QModelIndex store(const QImage &image);
    QFileInfo file(const QModelIndex &index) const;
    QImage image(const QModelIndex &index) const;

    static QString allGroupsLabel();
    static QString defaultGroupLabel();
    QStringList groups() const;
    QString group(const QModelIndex &index) const;
    bool createGroup(const QString &name);
    bool renameGroup(const QString &name, const QString &replacement);
    bool removeGroup(const QString &name);
    bool moveGroup(const QString &name, qsizetype destination);
    bool moveEntry(const QModelIndex &index, const QString &targetGroup, const QModelIndex &before = {});
    bool reorderEntry(const QModelIndex &index, const QModelIndex &before = {});
    bool moveEntries(const QModelIndexList &indexes, const QString &targetGroup);

signals:
    void entryPlacementChanged();
    void groupsChanged(const QString &previousGroup, const QString &replacement);

private:
    struct Entry
    {
        QFileInfo file;
        QString group;
        QString name;
    };

    bool containsIndex(const QModelIndex &index) const;
    bool groupNameAvailable(const QString &name, qsizetype ignored = -1) const;
    bool applyGroups(QStringList groups, QList<Entry> entries,
                     const QString &previousGroup = {}, const QString &replacement = {});
    bool applyEntryPlacement(const QModelIndex &index, const QString &targetGroup, const QModelIndex &before);
    void loadLayout();
    bool saveLayout(const QStringList &groups, const QList<Entry> &entries);

    const QString m_directory;
    QStringList m_groups;
    QList<Entry> m_entries;
    QSet<QString> m_savedNames;
    mutable QCache<QString, QIcon> m_thumbnails{48};
};
