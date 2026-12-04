#pragma once

#include <QDialog>
#include <QKeySequence>
#include <functional>

class AppUpdater;
class QButtonGroup;
class QKeySequenceEdit;
class QLabel;
class QStackedLayout;
class QStackedWidget;

QKeySequence defaultCaptureShortcut();
bool isCaptureShortcutAvailable(const QKeySequence &shortcut);

class ShortcutDialog final : public QDialog
{
    Q_OBJECT

public:
    enum class Page { Shortcuts, Appearance, Directories, CaptureToolbar, About };

    ShortcutDialog(const QKeySequence &shortcut, AppUpdater &updater,
                   std::function<QString(const QKeySequence &)> saveShortcut,
                   QWidget *parent = nullptr);
    void setPage(Page page);
    void recordShortcut(const QKeySequence &shortcut);

protected:
    void accept() override;
    void paintEvent(QPaintEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    QWidget *createShortcutsPage(const QKeySequence &shortcut);
    QWidget *createAppearancePage();
    QWidget *createDirectoriesPage();
    QWidget *createCaptureToolbarPage();
    QWidget *createAboutPage(AppUpdater &updater);

    QButtonGroup *m_navigation;
    QStackedWidget *m_pages;
    QKeySequenceEdit *m_editor;
    QLabel *m_error;
    QStackedLayout *m_messages;
    std::function<QString(const QKeySequence &)> m_saveShortcut;
    bool m_acrylic = false;
};
