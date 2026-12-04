#include "table_grid.h"

#include <algorithm>

namespace TableGrid {
namespace {

struct Rule {
    Range band;
    Range length;
};

QVector<Rule> findRules(const QImage &gray, Qt::Orientation orientation)
{
    const bool horizontal = orientation == Qt::Horizontal;
    const int across = horizontal ? gray.height() : gray.width();
    const int along = horizontal ? gray.width() : gray.height();
    const int minimumLength = qMax(horizontal ? 70 : 40, along / 4);
    QVector<Rule> rules;
    for (int position = 0; position < across; ++position) {
        int first = 0;
        int last = -4;
        Range longest{0, -1};
        for (int point = 0; point < along; ++point) {
            const uchar intensity = horizontal ? gray.constScanLine(position)[point]
                                               : gray.constScanLine(point)[position];
            if (intensity >= 144) {
                continue;
            }
            if (point - last > 3) {
                first = point;
            }
            last = point;
            if (last - first > longest.last - longest.first) {
                longest = {first, last};
            }
        }
        if (longest.last - longest.first + 1 < minimumLength) {
            continue;
        }
        if (!rules.isEmpty() && rules.last().band.last == position - 1) {
            auto &previous = rules.last();
            previous.band.last = position;
            previous.length.first = qMax(previous.length.first, longest.first);
            previous.length.last = qMin(previous.length.last, longest.last);
        } else {
            rules.append({{position, position}, longest});
        }
    }
    rules.erase(std::remove_if(rules.begin(), rules.end(), [minimumLength](const Rule &rule) {
        return rule.band.last - rule.band.first >= 6 || rule.length.last - rule.length.first + 1 < minimumLength;
    }), rules.end());
    return rules;
}

bool intersects(Range first, Range second)
{
    return first.first <= second.last && second.first <= first.last;
}

void keepIntersectingRules(QVector<Rule> &rules, const QVector<Rule> &crossings)
{
    const auto required = qMax<qsizetype>(3, (crossings.size() + 1) / 2);
    rules.erase(std::remove_if(rules.begin(), rules.end(), [&crossings, required](const Rule &rule) {
        return std::count_if(crossings.cbegin(), crossings.cend(), [&rule](const Rule &other) {
            return intersects(rule.band, other.length) && intersects(rule.length, other.band);
        }) < required;
    }), rules.end());
}

Range commonExtent(const QVector<Rule> &rules)
{
    QVector<int> starts;
    QVector<int> ends;
    for (const auto &rule : rules) {
        starts.append(rule.length.first);
        ends.append(rule.length.last);
    }
    const auto middle = rules.size() / 2;
    std::nth_element(starts.begin(), starts.begin() + middle, starts.end());
    std::nth_element(ends.begin(), ends.begin() + middle, ends.end());
    return {starts.at(middle), ends.at(middle)};
}

void collectCells(const QVector<Rule> &rules, Range extent, int minimumSize,
                  QVector<Range> &bands, QVector<Range> &cells)
{
    int start = extent.first;
    for (const auto &rule : rules) {
        if (!intersects(extent, rule.band)) {
            continue;
        }
        const Range band{qMax(extent.first, rule.band.first), qMin(extent.last, rule.band.last)};
        bands.append(band);
        if (band.first - start >= minimumSize) {
            cells.append({start, band.first - 1});
        }
        start = band.last + 1;
    }
    if (extent.last - start + 1 >= minimumSize) {
        cells.append({start, extent.last});
    }
}

}

QRect Layout::cell(qsizetype row, qsizetype column) const
{
    const auto &vertical = rows.at(row);
    const auto &horizontal = columns.at(column);
    return QRect(QPoint(horizontal.first, vertical.first), QPoint(horizontal.last, vertical.last));
}

Layout find(const QImage &image)
{
    if (image.width() < 70 || image.height() < 40) {
        return {};
    }
    const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
    auto horizontal = findRules(gray, Qt::Horizontal);
    auto vertical = findRules(gray, Qt::Vertical);
    keepIntersectingRules(horizontal, vertical);
    keepIntersectingRules(vertical, horizontal);
    if (horizontal.size() < 3 || vertical.size() < 3) {
        return {};
    }
    const auto x = commonExtent(horizontal);
    const auto y = commonExtent(vertical);
    Layout layout;
    layout.pixels = QRect(QPoint(x.first, y.first), QPoint(x.last, y.last)).intersected(gray.rect());
    if (layout.pixels.isEmpty()) {
        return {};
    }
    collectCells(horizontal, {layout.pixels.top(), layout.pixels.bottom()}, 6, layout.horizontalRules, layout.rows);
    collectCells(vertical, {layout.pixels.left(), layout.pixels.right()}, 8, layout.verticalRules, layout.columns);
    return layout.isValid() ? layout : Layout{};
}

QImage clearRules(const QImage &image, const Layout &layout)
{
    if (!layout.isValid()) {
        return image;
    }
    QImage text = image.convertToFormat(QImage::Format_Grayscale8);
    const auto &rect = layout.pixels;
    for (const auto &band : layout.horizontalRules) {
        for (int y = band.first; y <= band.last; ++y) {
            auto *line = text.scanLine(y);
            std::fill(line + rect.left(), line + rect.right() + 1, uchar(255));
        }
    }
    for (int y = rect.top(); y <= rect.bottom(); ++y) {
        auto *line = text.scanLine(y);
        for (const auto &band : layout.verticalRules) {
            std::fill(line + band.first, line + band.last + 1, uchar(255));
        }
    }
    return text;
}

int recognitionScale(const QImage &image, const Layout &layout)
{
    if (!layout.isValid() || qint64(image.width()) * image.height() > 2500000) {
        return 1;
    }
    const auto smallRows = std::count_if(layout.rows.cbegin(), layout.rows.cend(), [](const Range &row) {
        return row.last - row.first < 25;
    });
    return smallRows * 2 >= layout.rows.size() ? 2 : 1;
}

}
