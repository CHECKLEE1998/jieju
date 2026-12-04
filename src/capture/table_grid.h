#pragma once

#include <QImage>
#include <QRect>
#include <QVector>

namespace TableGrid {

struct Range {
    int first;
    int last;
};

struct Layout {
    QRect pixels;
    QVector<Range> rows;
    QVector<Range> columns;
    QVector<Range> horizontalRules;
    QVector<Range> verticalRules;

    bool isValid() const { return rows.size() >= 2 && columns.size() >= 2; }
    QRect cell(qsizetype row, qsizetype column) const;
};

Layout find(const QImage &image);
QImage clearRules(const QImage &image, const Layout &layout);
int recognitionScale(const QImage &image, const Layout &layout);

}
