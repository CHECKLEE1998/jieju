#pragma once

#include <QByteArray>
#include <QFrame>
#include <QProcess>
#include <QTimer>

class QImage;
class QLabel;
class QPlainTextEdit;
class QPushButton;

class TextRecognitionPanel final : public QFrame
{
    Q_OBJECT

public:
    explicit TextRecognitionPanel(QWidget *parent);
    ~TextRecognitionPanel() override;
    void recognize(const QImage &image);
    void dismiss();

signals:
    void dismissed();

private:
    void setStatus(const QString &message, bool loading = false);
    void finish(int exitCode, QProcess::ExitStatus exitStatus);

    QProcess m_process;
    QTimer m_timeout;
    QByteArray m_input;
    QWidget *m_notice;
    QWidget *m_dots;
    QLabel *m_status;
    QPlainTextEdit *m_result;
    QPushButton *m_copy;
    QPushButton *m_close;
    bool m_reading = false;
};
