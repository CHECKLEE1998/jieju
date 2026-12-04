#include "ocr_layout.h"

#include <QByteArray>
#include <QRegularExpression>
#include <QXmlStreamReader>

#include <utility>

namespace OcrLayout {
namespace {
QRect boundsFromTitle(QStringView title, const QRect &bounds, int scale)
{
    static const QRegularExpression coordinates(QStringLiteral(
        R"(^(?:bbox|x_bboxes) (\d+) (\d+) (\d+) (\d+)(?:;|$))"));
    const auto match = coordinates.matchView(title);
    const int left = match.capturedView(1).toInt() / scale;
    const int top = match.capturedView(2).toInt() / scale;
    const int right = match.capturedView(3).toInt();
    const int bottom = match.capturedView(4).toInt();
    return QRect(left, top, right / scale + (right % scale != 0) - left,
                 bottom / scale + (bottom % scale != 0) - top).intersected(bounds);
}

Word readWord(QXmlStreamReader &xml, const QRect &bounds, int scale)
{
    static const QRegularExpression confidence(QStringLiteral(R"(;\s*x_wconf (\d+))"));
    const auto title = xml.attributes().value(QLatin1StringView("title"));
    Word word;
    word.pixels = boundsFromTitle(title, bounds, scale);
    word.confidence = confidence.matchView(title).capturedView(1).toDouble();
    QString plain;
    for (int depth = 1; depth > 0 && !xml.atEnd();) {
        xml.readNext();
        if (xml.isStartElement()) {
            if (xml.attributes().value(QLatin1StringView("class")) == QLatin1StringView("ocrx_cinfo")) {
                const QRect pixels = boundsFromTitle(xml.attributes().value(QLatin1StringView("title")), bounds, scale);
                const QString symbol = xml.readElementText(QXmlStreamReader::IncludeChildElements)
                                           .normalized(QString::NormalizationForm_KC);
                if (!symbol.isEmpty()) {
                    const auto start = word.text.size();
                    word.text += symbol;
                    word.symbols.append({start, word.text.size(), pixels});
                }
            } else {
                ++depth;
            }
        } else if (xml.isEndElement()) {
            --depth;
        } else if (xml.isCharacters() && !xml.isWhitespace()) {
            plain += xml.text();
        }
    }
    if (word.symbols.isEmpty()) {
        word.text = plain.normalized(QString::NormalizationForm_KC).trimmed();
    }
    return word;
}

Row readRow(QXmlStreamReader &xml, const QRect &bounds, int scale)
{
    Row row;
    for (int depth = 1; depth > 0 && !xml.atEnd();) {
        xml.readNext();
        if (xml.isStartElement()) {
            if (xml.attributes().value(QLatin1StringView("class")) == QLatin1StringView("ocrx_word")) {
                auto word = readWord(xml, bounds, scale);
                if (!word.text.isEmpty() && !word.pixels.isEmpty()) {
                    row.pixels = row.pixels.united(word.pixels);
                    row.words.append(std::move(word));
                }
            } else {
                ++depth;
            }
        } else if (xml.isEndElement()) {
            --depth;
        }
    }
    return row;
}
}

std::optional<QVector<Row>> readHocr(const QByteArray &data, const QRect &bounds, int scale)
{
    QXmlStreamReader xml(data);
    QVector<Row> rows;
    bool hasPage = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (!xml.isStartElement()) {
            continue;
        }
        const auto type = xml.attributes().value(QLatin1StringView("class"));
        if (type == QLatin1StringView("ocr_page")) {
            hasPage = true;
        } else if (type == QLatin1StringView("ocr_line") || type == QLatin1StringView("ocr_header")
                   || type == QLatin1StringView("ocr_textfloat") || type == QLatin1StringView("ocr_caption")) {
            auto row = readRow(xml, bounds, qMax(1, scale));
            if (!row.words.isEmpty()) {
                rows.append(std::move(row));
            }
        }
    }
    if (xml.hasError() || !hasPage) {
        return std::nullopt;
    }
    return rows;
}

}
