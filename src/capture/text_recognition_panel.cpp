#include "text_recognition_panel.h"
#include "ui/tool_icons.h"

#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QtMath>

namespace {
class RecognitionDots final : public QWidget
{
public:
    explicit RecognitionDots(QWidget *parent) : QWidget(parent)
    {
        setObjectName(QStringLiteral("ocrLoadingDots"));
        setFixedSize(44, 20);
        m_wave.setStartValue(0.0);
        m_wave.setEndValue(1.0);
        m_wave.setDuration(1020);
        m_wave.setLoopCount(-1);
        connect(&m_wave, &QVariantAnimation::valueChanged, this, [this] { update(); });
    }

protected:
    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        m_wave.start();
    }

    void hideEvent(QHideEvent *event) override
    {
        m_wave.stop();
        QWidget::hideEvent(event);
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        const qreal phase = m_wave.currentValue().toReal();
        for (int dot = 0; dot < 3; ++dot) {
            const qreal lift = qMax(qreal(0), qSin(2 * M_PI * (phase - 0.15 * dot)));
            QColor color = palette().color(QPalette::Link);
            color.setAlpha(150 + qRound(105 * lift));
            painter.setBrush(color);
            painter.drawEllipse(QPointF(width() / 2.0 + 13 * (dot - 1), height() / 2.0 + 3 - 6 * lift), 3, 3);
        }
    }

private:
    QVariantAnimation m_wave;
};
}

TextRecognitionPanel::TextRecognitionPanel(QWidget *parent)
    : QFrame(parent),
      m_notice(new QWidget(this)),
      m_dots(new RecognitionDots(m_notice)),
      m_status(new QLabel(m_notice)),
      m_result(new QPlainTextEdit(this)),
      m_copy(new QPushButton(tr("复制文字"), this)),
      m_close(new QPushButton(this))
{
    setObjectName(QStringLiteral("recognitionPanel"));
    setThemedToolIcon(*m_close, ToolGlyph::Cancel);
    setCursor(Qt::ArrowCursor);
    setStyleSheet(QStringLiteral(R"(
        QFrame#recognitionPanel { background: palette(alternate-base); border: 1px solid palette(mid); border-radius: 12px; }
        QLabel { color: palette(window-text); }
        QPlainTextEdit { background: palette(base); border: 1px solid palette(mid); border-radius: 6px; padding: 6px; }
        QPlainTextEdit:focus { border-color: palette(link); }
        QPushButton { color: palette(window-text); background: transparent; border: none; border-radius: 6px; padding: 6px; }
        QPushButton:hover, QPushButton:focus { background: palette(midlight); }
    )"));
    auto *layout = new QVBoxLayout(this);
    auto *header = new QHBoxLayout;
    auto *title = new QLabel(tr("提取文字"), this);
    title->setObjectName(QStringLiteral("recognitionTitle"));
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    m_close->setObjectName(QStringLiteral("closeRecognition"));
    m_close->setToolTip(tr("关闭识别结果"));
    m_close->setAccessibleName(m_close->toolTip());
    header->addWidget(title, 1);
    header->addWidget(m_close);
    layout->addLayout(header);
    m_notice->setObjectName(QStringLiteral("ocrNotice"));
    auto *noticeLayout = new QVBoxLayout(m_notice);
    noticeLayout->setContentsMargins(10, 0, 10, 0);
    noticeLayout->setSpacing(6);
    m_status->setObjectName(QStringLiteral("ocrStatus"));
    m_status->setAlignment(Qt::AlignCenter);
    m_status->setWordWrap(true);
    noticeLayout->addStretch(1);
    noticeLayout->addWidget(m_dots, 0, Qt::AlignHCenter);
    noticeLayout->addWidget(m_status);
    noticeLayout->addStretch(1);
    m_notice->hide();

    m_result->setObjectName(QStringLiteral("ocrResultText"));
    m_result->setAccessibleName(tr("识别结果"));
    layout->addWidget(m_result, 1);
    m_copy->setObjectName(QStringLiteral("copyRecognition"));
    m_copy->setEnabled(false);
    layout->addWidget(m_copy, 0, Qt::AlignRight);
    layout->addWidget(m_notice, 1);

    connect(m_close, &QPushButton::clicked, this, &TextRecognitionPanel::dismiss);
    connect(m_copy, &QPushButton::clicked, this, [this] {
        QApplication::clipboard()->setText(m_result->toPlainText());
        m_copy->setText(tr("已复制"));
    });
    connect(m_result, &QPlainTextEdit::textChanged, this, [this] {
        m_copy->setText(tr("复制文字"));
        m_copy->setEnabled(!m_result->toPlainText().trimmed().isEmpty());
    });

    hide();
}

void TextRecognitionPanel::recognize(const QImage &image)
{
    m_result->hide();
    m_copy->hide();
    m_result->clear();
    setStatus(tr("正在提取文字"), true);
    const QRect bounds = parentWidget()->rect().adjusted(12, 12, -12, -12);
    const QSize panelSize = QSize(440, 296).boundedTo(bounds.size());
    setGeometry(QRect(bounds.center() - QPoint(panelSize.width() / 2, panelSize.height() / 2), panelSize));
    show();
    raise();
    m_close->setFocus(Qt::OtherFocusReason);

    m_ocr.recognize(image, OfflineOcr::Output::Text, [this](const QByteArray &data, OfflineOcr::Error error) {
        finish(data, error);
    });
}

void TextRecognitionPanel::dismiss()
{
    m_ocr.cancel();
    setStatus({});
    if (isVisible()) {
        hide();
        emit dismissed();
    }
}

void TextRecognitionPanel::setStatus(const QString &message, bool loading)
{
    m_status->setText(message);
    m_dots->setVisible(loading);
    m_notice->setVisible(!message.isEmpty());
}

void TextRecognitionPanel::finish(const QByteArray &data, OfflineOcr::Error error)
{
    if (error != OfflineOcr::Error::None) {
        setStatus(OfflineOcr::errorMessage(error));
        return;
    }
    const QString output = QString::fromUtf8(data).trimmed();
    if (output.isEmpty()) {
        setStatus(tr("没有识别到文字。"));
    } else {
        setStatus({});
        m_result->setPlainText(output);
        m_result->show();
        m_copy->show();
        m_result->setFocus(Qt::OtherFocusReason);
    }
}
