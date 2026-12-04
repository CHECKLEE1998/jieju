#pragma once

#include <QRect>
#include <QString>
#include <QVector>

#include <optional>

class QByteArray;

namespace OcrLayout {

struct Symbol {
    qsizetype start;
    qsizetype end;
    QRect pixels;
};

struct Word {
    QString text;
    QRect pixels;
    double confidence = 0;
    QVector<Symbol> symbols;
};

struct Row {
    QVector<Word> words;
    QRect pixels;
};

std::optional<QVector<Row>> readHocr(const QByteArray &data, const QRect &bounds, int scale = 1);

}
