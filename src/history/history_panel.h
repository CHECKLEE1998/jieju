#pragma once

#include <QFrame>
#include <QModelIndex>

class CaptureHistory;
class QImage;
class QLabel;
class QListView;
class QPushButton;
class QStackedLayout;

class HistoryPanel final : public QFrame
{
    Q_OBJECT

public:
    explicit HistoryPanel(CaptureHistory &history, QWidget *parent = nullptr);
    QListView *view() const;
    QModelIndexList selectedEntries() const;

signals:
    void currentEntryChanged(const QModelIndex &index);
    void stitchAvailabilityChanged(bool available);
    void pinRequested(const QImage &image);
    void actionFailed(const QString &message);

private:
    void refreshEmptyState();
    void refreshSelection();
    void removeEntry(const QModelIndex &index);
    void pinEntry(const QModelIndex &index);
    void clearHistory();

    CaptureHistory &m_history;
    QListView *m_view;
    QPushButton *m_clear;
    QLabel *m_selectionHint;
    QStackedLayout *m_entries;
};
