#pragma once

#include "scroll_stitcher.h"

#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QPointer>
#include <QRect>
#include <QTimer>

#include <memory>

class QLabel;
class QPushButton;
class QScreen;
class QWidget;

class ScrollCapture final : public QObject, private QAbstractNativeEventFilter
{
    Q_OBJECT
public:
    explicit ScrollCapture(QScreen *screen, const QRect &globalRegion, QObject *parent = nullptr);
    ~ScrollCapture() override;
    void start();

signals:
    void captured(const QImage &image);
    void cancelled();
    void failed(const QString &message);

private:
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;
    void showPreview(QScreen *screen, const QRect &geometry);
    void sample();
    void refreshPreview();
    void confirm();
    void cancel();
    void stop();

    QPointer<QScreen> m_screen;
    QRect m_region;
    QTimer m_timer;
    ScrollStitcher m_stitcher;
    std::unique_ptr<QWidget> m_outline;
    std::unique_ptr<QWidget> m_preview;
    QLabel *m_image = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_dimensions = nullptr;
    QPushButton *m_confirm = nullptr;
    int m_unmatchedFrames = 0;
    bool m_escapeRegistered = false;
    bool m_finished = false;
};
