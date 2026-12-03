#pragma once

#include "history/capture_history.h"
#include "capture/desktop_capture.h"
#include "pins/pinned_images.h"
#include "settings/global_capture_shortcut.h"
#include "update/app_updater.h"

#include <QWidget>

class ImagePreview;
class HistoryPanel;
class QFrame;
class QKeySequence;
class QLabel;
class QListView;
class QPushButton;
class QShortcut;

class MainWindow final : public QWidget
{
    Q_OBJECT

public:
    MainWindow();
    void start(bool startInTray);
    void showHome();

protected:
    void changeEvent(QEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    enum class CaptureOrigin { Home, Minimized, Tray };

    void setupTray();
    void startCapture();
    void restoreWindow(const QString &status = {});
    void returnFromCapture();
    void showCapture(const QImage &image);
    void stitchHistory(const QModelIndexList &entries);
    void loadHistoryEntry(const QModelIndex &index);
    void setPreview(const QImage &image);
    void updateOutputActions();
    void pinCapture(const QImage &image, const QRect &geometry);
    void pinHistoryImage(const QImage &image);
    void openSettings(bool showAbout = false);
    void showUpdateNotes();
    void loadCaptureShortcut();
    QString saveCaptureShortcut(const QKeySequence &shortcut);
    void setCaptureShortcut(const QKeySequence &shortcut);
    void setStatus(const QString &message, const QString &details = {});
    void copyImage();
    void saveImage();
    void saveSelectedImages(const QModelIndexList &entries);

    DesktopCapture m_capture;
    CaptureHistory m_history;
    GlobalCaptureShortcut m_globalShortcut;
    AppUpdater m_updater;
    PinnedImages m_pins;
    QPersistentModelIndex m_previewEntry;
    HistoryPanel *m_historyPanel;
    QListView *m_historyView;
    ImagePreview *m_preview;
    QFrame *m_previewPanel;
    QWidget *m_outputActions;
    QPushButton *m_stitchButton;
    QPushButton *m_copyButton;
    QLabel *m_dimensions;
    QLabel *m_status;
    QLabel *m_shortcutLabel;
    QShortcut *m_captureShortcut;
    QString m_notesVersion;
    QString m_notesBody;
    bool m_acrylic;
    bool m_capturing = false;
    bool m_quitting = false;
    CaptureOrigin m_captureOrigin = CaptureOrigin::Home;
};
