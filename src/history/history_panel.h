#pragma once

#include <QFrame>
#include <QModelIndex>

class CaptureHistory;
class QImage;
class QListView;
class QPushButton;
class QStackedLayout;
class HistoryGroupTabs;

class HistoryPanel final : public QFrame
{
    Q_OBJECT

public:
    explicit HistoryPanel(CaptureHistory &history, QWidget *parent = nullptr);
    QListView *view() const;
    QModelIndexList selectedEntries() const;
    void deleteSelectedEntries();

signals:
    void previewRequested(const QModelIndex &index);
    void multiSelectionChanged(bool available);
    void pinRequested(const QImage &image);
    void actionFailed(const QString &message);

private:
    void refreshGroups(const QString &previousGroup = {}, const QString &replacement = {});
    void refreshEntries();
    void changeFilter();
    void addGroup();
    void renameGroup(const QString &name, const QString &replacement);
    void removeGroup(const QString &name);
    void moveGroup(const QString &name, qsizetype destination);
    void moveEntry(const QModelIndex &entry, const QString &group, const QModelIndex &before);
    void placeDraggedEntries(const QString &group);
    QString activeGroup() const;
    bool showingAll() const;
    void refreshSelection();
    void removeEntry(const QModelIndex &index);
    void pinEntry(const QModelIndex &index);
    void clearHistory();
    void deleteEntries(const QModelIndexList &entries, bool clearVisible);

    CaptureHistory &m_history;
    QListView *m_view;
    QPushButton *m_clear;
    QStackedLayout *m_entries;
    HistoryGroupTabs *m_tabs;
    QList<int> m_visibleRows;
    bool m_deleting = false;
};
