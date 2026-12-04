#pragma once

#include <QByteArray>
#include <QRect>
#include <QString>

class OcrLayoutFixture final
{
public:
    void addWord(int row, const QRect &pixels, const QString &text, int confidence = 96, bool characters = false)
    {
        if (row != m_row) {
            if (m_row >= 0) {
                m_markup += QStringLiteral("</span>");
            }
            m_markup += QStringLiteral("<span class='ocr_line'>");
            m_row = row;
        }
        m_markup += QStringLiteral("<span class='ocrx_word' title='bbox %1 %2 %3 %4; x_wconf %5'>")
                        .arg(pixels.left()).arg(pixels.top()).arg(pixels.right() + 1).arg(pixels.bottom() + 1)
                        .arg(confidence);
        if (characters) {
            for (qsizetype i = 0; i < text.size(); ++i) {
                const int left = pixels.left() + int(i * pixels.width() / text.size());
                const int right = pixels.left() + int((i + 1) * pixels.width() / text.size());
                m_markup += QStringLiteral("<span class='ocrx_cinfo' title='x_bboxes %1 %2 %3 %4'>%5</span>")
                                .arg(left).arg(pixels.top()).arg(right).arg(pixels.bottom() + 1)
                                .arg(text.mid(i, 1).toHtmlEscaped());
            }
        } else {
            m_markup += text.toHtmlEscaped();
        }
        m_markup += QStringLiteral("</span>");
    }

    QByteArray data() const
    {
        const auto end = m_row >= 0 ? QStringLiteral("</span></div>") : QStringLiteral("</div>");
        return (m_markup + end).toUtf8();
    }

private:
    QString m_markup = QStringLiteral("<div class='ocr_page'>");
    int m_row = -1;
};
