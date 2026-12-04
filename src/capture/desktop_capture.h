#pragma once

#include <QImage>
#include <QObject>

#include <memory>
#include <vector>

class SelectionOverlay;
class ScrollCapture;
class QScreen;
class QRect;

class DesktopCapture final : public QObject
{
    Q_OBJECT

public:
    explicit DesktopCapture(QObject *parent = nullptr);
    ~DesktopCapture() override;

    void selectRegion();

signals:
    void captured(const QImage &image);
    void capturedAndContinue(const QImage &image);
    void savedToDirectory(const QString &path);
    void pinned(const QImage &image, const QRect &geometry);
    void cancelled();
    void failed(const QString &message);

private:
    void cancelSelection();
    void startScrollCapture(QScreen *screen, const QRect &geometry);

    std::vector<std::unique_ptr<SelectionOverlay>> m_overlays;
    std::unique_ptr<ScrollCapture> m_scrollCapture;
};
