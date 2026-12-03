#pragma once

#include <QDialog>
#include <QKeySequence>
#include <functional>

class QKeySequenceEdit;
class QLabel;
class QStackedLayout;
class AppUpdater;

QKeySequence defaultCaptureShortcut();
bool isCaptureShortcutAvailable(const QKeySequence &shortcut);

class ShortcutDialog final : public QDialog
{
    Q_OBJECT

public:
    ShortcutDialog(const QKeySequence &shortcut, AppUpdater &updater,
                   std::function<QString(const QKeySequence &)> saveShortcut,
                   QWidget *parent = nullptr);
    void recordShortcut(const QKeySequence &shortcut);

protected:
    void accept() override;
    void paintEvent(QPaintEvent *event) override;
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    QKeySequenceEdit *m_editor;
    QLabel *m_error;
    QStackedLayout *m_messages;
    std::function<QString(const QKeySequence &)> m_saveShortcut;
    bool m_acrylic;
};
