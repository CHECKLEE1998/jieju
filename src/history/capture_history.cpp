#include "capture_history.h"
#include "history_group_name.h"
#include "output/png_files.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSaveFile>

#include <algorithm>
#include <utility>

namespace {
constexpr auto layoutFileName = ".jieju-history.json";

QString timestampLabel(const QFileInfo &file)
{
    return file.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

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
    if (m_directory.isEmpty()) {
        return;
    }

    auto files = QDir(m_directory).entryInfoList({QStringLiteral("*.png")}, QDir::Files | QDir::NoSymLinks);
    std::sort(files.begin(), files.end(), newestFirst);
    m_entries.reserve(files.size());
    for (const QFileInfo &file : files) {
        m_entries.append(Entry{file, {}, {}});
    }
    loadLayout();
}

int CaptureHistory::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

bool CaptureHistory::removeRows(int row, int count, const QModelIndex &parent)
{
    if (parent.isValid() || row < 0 || row >= m_entries.size() || count <= 0 || count > m_entries.size() - row) {
        return false;
    }

    bool removedAll = true;
    for (int i = row + count - 1; i >= row; --i) {
        const QString path = m_entries.at(i).file.absoluteFilePath();
        if (!QFile::remove(path) && QFileInfo::exists(path)) {
            removedAll = false;
            continue;
        }
        beginRemoveRows({}, i, i);
        m_entries.removeAt(i);
        m_thumbnails.remove(path);
        endRemoveRows();
    }
    return removedAll;
}

QVariant CaptureHistory::data(const QModelIndex &index, int role) const
{
    if (!containsIndex(index)) {
        return {};
    }

    const auto &entry = m_entries.at(index.row());
    const auto &file = entry.file;
    if (role == GroupLabelRole) {
        return entry.group.isEmpty() ? defaultGroupLabel() : entry.group;
    }
    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        return entry.name.isEmpty() ? timestampLabel(file) : entry.name;
    }
    if (role == Qt::ToolTipRole || role == Qt::AccessibleTextRole) {
        return tr("%1 · %2").arg(data(index, GroupLabelRole).toString(), data(index, Qt::DisplayRole).toString());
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

Qt::ItemFlags CaptureHistory::flags(const QModelIndex &index) const
{
    const auto flags = QAbstractListModel::flags(index);
    return containsIndex(index) ? flags | Qt::ItemIsEditable : flags;
}

bool CaptureHistory::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (role != Qt::EditRole || !containsIndex(index)) {
        return false;
    }
    QString name = value.toString().trimmed();
    if (name.contains(u'\n') || name.contains(u'\r')) {
        return false;
    }

    const auto &current = m_entries.at(index.row());
    if (name == timestampLabel(current.file)) {
        name.clear();
    }
    if (name == current.name) {
        return true;
    }

    auto entries = m_entries;
    entries[index.row()].name = std::move(name);
    if (!saveLayout(m_groups, entries)) {
        return false;
    }
    m_entries = std::move(entries);
    emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
    return true;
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

    const Entry entry{QFileInfo(path), {}, {}};
    if (m_savedNames.contains(entry.file.fileName())) {
        // 文件名可能被复用。先写入新记录，避免重启时继承旧截图的分组和显示名称。
        auto entries = m_entries;
        entries.prepend(entry);
        if (!saveLayout(m_groups, entries)) {
            QFile::remove(path);
            return {};
        }
    }

    beginInsertRows({}, 0, 0);
    m_entries.prepend(entry);
    endInsertRows();
    return index(0, 0);
}

QFileInfo CaptureHistory::file(const QModelIndex &index) const
{
    if (!containsIndex(index)) {
        return {};
    }
    return m_entries.at(index.row()).file;
}

QImage CaptureHistory::image(const QModelIndex &index) const
{
    const QFileInfo source = file(index);
    return source.filePath().isEmpty() ? QImage() : QImageReader(source.absoluteFilePath(), "png").read();
}

QString CaptureHistory::allGroupsLabel()
{
    return tr("全部");
}

QString CaptureHistory::defaultGroupLabel()
{
    return tr("未分组");
}

QStringList CaptureHistory::groups() const
{
    return m_groups;
}

QString CaptureHistory::group(const QModelIndex &index) const
{
    return containsIndex(index) ? m_entries.at(index.row()).group : QString();
}

bool CaptureHistory::createGroup(const QString &name)
{
    const auto trimmed = name.trimmed();
    if (!groupNameAvailable(trimmed)) {
        return false;
    }

    auto groups = m_groups;
    groups.append(trimmed);
    return applyGroups(std::move(groups), m_entries);
}

bool CaptureHistory::renameGroup(const QString &name, const QString &replacement)
{
    const qsizetype index = m_groups.indexOf(name);
    const auto trimmed = replacement.trimmed();
    if (index < 0) {
        return false;
    }
    if (trimmed == name) {
        return true;
    }
    if (!groupNameAvailable(trimmed, index)) {
        return false;
    }

    auto groups = m_groups;
    auto entries = m_entries;
    groups[index] = trimmed;
    for (auto &entry : entries) {
        if (entry.group == name) {
            entry.group = trimmed;
        }
    }
    return applyGroups(std::move(groups), std::move(entries), name, trimmed);
}

bool CaptureHistory::removeGroup(const QString &name)
{
    const qsizetype index = m_groups.indexOf(name);
    if (index < 0) {
        return false;
    }

    auto groups = m_groups;
    auto entries = m_entries;
    groups.removeAt(index);
    for (auto &entry : entries) {
        if (entry.group == name) {
            entry.group.clear();
        }
    }
    return applyGroups(std::move(groups), std::move(entries), name);
}

bool CaptureHistory::moveGroup(const QString &name, qsizetype destination)
{
    const qsizetype index = m_groups.indexOf(name);
    if (index < 0 || destination < 0 || destination >= m_groups.size()) {
        return false;
    }
    if (index == destination) {
        return true;
    }

    auto groups = m_groups;
    groups.move(index, destination);
    return applyGroups(std::move(groups), m_entries);
}

bool CaptureHistory::groupNameAvailable(const QString &name, qsizetype ignored) const
{
    if (name.isEmpty() || !HistoryGroupName::withinLimit(name)
        || name.compare(defaultGroupLabel(), Qt::CaseInsensitive) == 0
        || name.compare(allGroupsLabel(), Qt::CaseInsensitive) == 0) {
        return false;
    }
    for (qsizetype i = 0; i < m_groups.size(); ++i) {
        if (i != ignored && name.compare(m_groups.at(i), Qt::CaseInsensitive) == 0) {
            return false;
        }
    }
    return true;
}

bool CaptureHistory::applyGroups(QStringList groups, QList<Entry> entries,
                                 const QString &previousGroup, const QString &replacement)
{
    if (!saveLayout(groups, entries)) {
        return false;
    }

    m_groups = std::move(groups);
    m_entries = std::move(entries);
    emit groupsChanged(previousGroup, replacement);
    if (!previousGroup.isEmpty() && !m_entries.isEmpty()) {
        emit dataChanged(index(0, 0), index(rowCount() - 1, 0),
                         {GroupLabelRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
    }
    return true;
}

bool CaptureHistory::moveEntry(const QModelIndex &index, const QString &targetGroup, const QModelIndex &before)
{
    if (!containsIndex(index) || (!targetGroup.isEmpty() && !m_groups.contains(targetGroup))
        || (before.isValid() && (!containsIndex(before) || group(before) != targetGroup))) {
        return false;
    }
    return applyEntryPlacement(index, targetGroup, before);
}

bool CaptureHistory::moveEntries(const QModelIndexList &indexes, const QString &targetGroup)
{
    if (indexes.isEmpty() || (!targetGroup.isEmpty() && !m_groups.contains(targetGroup))) {
        return false;
    }

    QSet<int> selectedRows;
    bool changesGroup = false;
    for (const auto &entry : indexes) {
        if (!containsIndex(entry)) {
            return false;
        }
        selectedRows.insert(entry.row());
        changesGroup = changesGroup || group(entry) != targetGroup;
    }
    if (!changesGroup) {
        return true;
    }
    if (selectedRows.size() == 1) {
        return moveEntry(indexes.first(), targetGroup);
    }

    QList<Entry> entries;
    entries.reserve(m_entries.size());
    QList<int> movedRows;
    movedRows.reserve(selectedRows.size());
    QList<int> destinations(m_entries.size());
    for (int row = 0; row < rowCount(); ++row) {
        if (selectedRows.contains(row)) {
            movedRows.append(row);
        } else {
            destinations[row] = int(entries.size());
            entries.append(m_entries.at(row));
        }
    }
    for (const int row : movedRows) {
        destinations[row] = int(entries.size());
        entries.append(m_entries.at(row));
        entries.last().group = targetGroup;
    }
    if (!saveLayout(m_groups, entries)) {
        return false;
    }

    emit layoutAboutToBeChanged();
    const auto previous = persistentIndexList();
    m_entries = std::move(entries);
    QModelIndexList updated;
    updated.reserve(previous.size());
    for (const auto &entry : previous) {
        updated.append(index(destinations.at(entry.row()), 0));
    }
    changePersistentIndexList(previous, updated);
    emit layoutChanged();
    emit entryPlacementChanged();
    return true;
}

bool CaptureHistory::reorderEntry(const QModelIndex &index, const QModelIndex &before)
{
    if (!containsIndex(index) || (before.isValid() && !containsIndex(before))) {
        return false;
    }
    return applyEntryPlacement(index, group(index), before);
}

bool CaptureHistory::applyEntryPlacement(const QModelIndex &index, const QString &targetGroup,
                                         const QModelIndex &before)
{
    if (index == before) {
        return true;
    }

    const int sourceRow = index.row();
    auto entries = m_entries;
    auto entry = entries.takeAt(sourceRow);
    entry.group = targetGroup;
    const int destination = before.isValid() ? before.row() - (sourceRow < before.row()) : int(entries.size());
    const bool groupChanged = group(index) != targetGroup;
    if (destination == sourceRow && !groupChanged) {
        return true;
    }

    entries.insert(destination, std::move(entry));
    if (!saveLayout(m_groups, entries)) {
        return false;
    }

    if (destination != sourceRow) {
        // Qt 的目标位置按移动前的行号计算，保留原有选中项与预览索引。
        const int insertion = destination + (destination > sourceRow);
        beginMoveRows({}, sourceRow, sourceRow, {}, insertion);
        m_entries = std::move(entries);
        endMoveRows();
    } else {
        m_entries = std::move(entries);
    }
    if (groupChanged) {
        const auto moved = this->index(destination, 0);
        emit dataChanged(moved, moved, {GroupLabelRole, Qt::ToolTipRole, Qt::AccessibleTextRole});
    }
    emit entryPlacementChanged();
    return true;
}

bool CaptureHistory::containsIndex(const QModelIndex &index) const
{
    return index.isValid() && index.model() == this && index.row() < m_entries.size();
}

void CaptureHistory::loadLayout()
{
    QFile file(QDir(m_directory).filePath(QLatin1String(layoutFileName)));
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const auto layout = QJsonDocument::fromJson(file.readAll()).object();
    const auto groups = layout.value(QStringLiteral("groups")).toArray();
    for (const auto &item : groups) {
        const auto name = item.toString().trimmed();
        if (!name.isEmpty() && !m_groups.contains(name, Qt::CaseInsensitive)) {
            m_groups.append(name);
        }
    }

    struct Placement
    {
        qsizetype rank = -1;
        QString group;
        QString name;
    };
    const auto order = layout.value(QStringLiteral("order")).toArray();
    QHash<QString, Placement> placements;
    for (qsizetype row = 0; row < order.size(); ++row) {
        const auto record = order.at(row).toObject();
        const auto name = record.value(QStringLiteral("file")).toString();
        if (!name.isEmpty() && !placements.contains(name)) {
            const auto group = record.value(QStringLiteral("group")).toString();
            placements.insert(name, Placement{row, m_groups.contains(group) ? group : QString(),
                                              record.value(QStringLiteral("name")).toString()});
        }
    }

    for (auto &entry : m_entries) {
        const auto placement = placements.value(entry.file.fileName());
        entry.group = placement.group;
        entry.name = placement.name;
    }
    // 目录里后来出现的 PNG 按时间放在最前面，已有记录沿用手动顺序。
    std::stable_sort(m_entries.begin(), m_entries.end(), [&placements](const Entry &left, const Entry &right) {
        return placements.value(left.file.fileName()).rank < placements.value(right.file.fileName()).rank;
    });
    m_savedNames = QSet<QString>(placements.keyBegin(), placements.keyEnd());
}

bool CaptureHistory::saveLayout(const QStringList &groups, const QList<Entry> &entries)
{
    if (m_directory.isEmpty() || !QDir().mkpath(m_directory)) {
        return false;
    }

    QJsonArray order;
    QSet<QString> names;
    for (const auto &entry : entries) {
        const auto name = entry.file.fileName();
        QJsonObject record{{QStringLiteral("file"), name}, {QStringLiteral("group"), entry.group}};
        if (!entry.name.isEmpty()) {
            record.insert(QStringLiteral("name"), entry.name);
        }
        order.append(record);
        names.insert(name);
    }
    const QJsonObject layout{{QStringLiteral("groups"), QJsonArray::fromStringList(groups)},
                             {QStringLiteral("order"), order}};
    const auto contents = QJsonDocument(layout).toJson(QJsonDocument::Compact);
    QSaveFile file(QDir(m_directory).filePath(QLatin1String(layoutFileName)));
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        return false;
    }

    m_savedNames = std::move(names);
    return true;
}
