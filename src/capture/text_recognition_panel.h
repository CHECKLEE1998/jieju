#pragma once

#include "offline_ocr.h"

#include "ui/rounded_surface.h"

class QImage;
class QLabel;
class QPlainTextEdit;
class QPushButton;

class TextRecognitionPanel final : public UiSurface::Panel
{
    Q_OBJECT

public:
    explicit TextRecognitionPanel(QWidget *parent);
    void recognize(const QImage &image);
    void dismiss();

signals:
    void dismissed();

private:
    void setStatus(const QString &message, bool loading = false);
    void finish(const QByteArray &data, OfflineOcr::Error error);

    OfflineOcr m_ocr;
    QWidget *m_notice;
    QWidget *m_dots;
    QLabel *m_status;
    QPlainTextEdit *m_result;
    QPushButton *m_copy;
    QPushButton *m_close;
};
