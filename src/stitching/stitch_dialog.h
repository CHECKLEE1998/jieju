#pragma once

#include <QDialog>
#include <QImage>
#include <QList>

class QLabel;
class QPushButton;

class StitchDialog final : public QDialog
{
public:
    explicit StitchDialog(const QList<QImage> &images, QWidget *parent = nullptr);

    const QImage &resultImage() const;
    void done(int result) override;

protected:
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;
    void paintEvent(QPaintEvent *) override;

private:
    class Preview;

    void refreshSummary();

    Preview *m_preview;
    QLabel *m_dimensions;
    QLabel *m_error;
    QPushButton *m_save;
    QImage m_result;
    bool m_acrylic = false;
};
