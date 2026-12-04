#include "table_redaction.h"

#include <QRegularExpression>

#include <algorithm>
#include <utility>

namespace TableRedaction {
namespace {

using ScreenshotRedaction::Category;
using ScreenshotRedaction::Match;

enum class Field { None, Name, Gender, Address, District };

struct Fragment {
    QStringView text;
    QRect pixels;
};

struct Cell {
    QVector<Fragment> fragments;
    QString text;
    QString alternate;
    QRect pixels;
};

struct Table {
    explicit Table(const TableGrid::Layout &layout)
        : grid(layout), columns(layout.columns.size()), cells(layout.rows.size() * columns)
    {}

    Cell &at(qsizetype row, qsizetype column) { return cells[row * columns + column]; }
    const Cell &at(qsizetype row, qsizetype column) const { return cells.at(row * columns + column); }

    const TableGrid::Layout &grid;
    qsizetype columns;
    QVector<Cell> cells;
};

QRegularExpression pattern(const QString &text)
{
    return QRegularExpression(text, QRegularExpression::CaseInsensitiveOption
                                      | QRegularExpression::UseUnicodePropertiesOption);
}

qsizetype rangeAt(const QVector<TableGrid::Range> &ranges, int position)
{
    const auto found = std::lower_bound(ranges.cbegin(), ranges.cend(), position,
                                       [](TableGrid::Range range, int point) { return range.last < point; });
    return found == ranges.cend() || found->first > position ? -1 : found - ranges.cbegin();
}

bool addFragment(Table &table, QStringView text, const QRect &pixels, int coverage)
{
    const auto row = rangeAt(table.grid.rows, pixels.center().y());
    const auto column = rangeAt(table.grid.columns, pixels.center().x());
    if (row < 0 || column < 0 || pixels.isEmpty()) {
        return false;
    }
    const QRect clipped = table.grid.cell(row, column).intersected(pixels);
    if (clipped.isEmpty() || clipped.width() * 4 < coverage * pixels.width()
        || clipped.height() * 4 < coverage * pixels.height()) {
        return false;
    }
    table.at(row, column).fragments.append({text, clipped});
    return true;
}

void collectText(Table &table, const QVector<OcrLayout::Row> &rows)
{
    for (const auto &row : rows) {
        for (const auto &word : row.words) {
            if (addFragment(table, word.text, word.pixels, 4)) {
                continue;
            }
            for (const auto &symbol : word.symbols) {
                addFragment(table, QStringView(word.text).mid(symbol.start, symbol.end - symbol.start),
                            symbol.pixels, 2);
            }
        }
    }
    static const auto spaces = pattern(QStringLiteral(R"(\s+)"));
    for (auto &cell : table.cells) {
        std::stable_sort(cell.fragments.begin(), cell.fragments.end(), [](const Fragment &first, const Fragment &second) {
            return first.pixels.left() < second.pixels.left();
        });
        for (const auto &fragment : cell.fragments) {
            cell.text += fragment.text;
            cell.pixels = cell.pixels.united(fragment.pixels);
        }
        cell.text.remove(spaces);
    }
}

Field fieldHeader(QStringView label)
{
    static const auto name = pattern(QStringLiteral(R"(^(?:姓名|(?:学生|运动员|选手|人员)姓名|联系人)(?:[:：])?$)"));
    static const auto gender = pattern(QStringLiteral(R"(^性别(?:[:：])?$)"));
    static const auto address = pattern(QStringLiteral(R"(^(?:.+地址|地址|住址|住所地|居住地|户籍地)(?:[:：])?$)"));
    static const auto district = pattern(QStringLiteral(R"(^(?:所属区县|所在区县|区县|地区|行政区划)(?:[:：])?$)"));
    if (name.matchView(label).hasMatch()) return Field::Name;
    if (gender.matchView(label).hasMatch()) return Field::Gender;
    if (address.matchView(label).hasMatch()) return Field::Address;
    if (district.matchView(label).hasMatch()) return Field::District;
    return Field::None;
}

bool isGender(QStringView text)
{
    static const auto gender = pattern(QStringLiteral(R"(^["'“”‘’|]*[男女]性?["'“”‘’|]*$)"));
    return gender.matchView(text).hasMatch();
}

bool isName(QStringView text)
{
    static const auto name = pattern(QStringLiteral(R"(^(?:\p{Han}{2,4}|\p{Han}{1,5}(?:[·•]\p{Han}{1,6}){1,3})$)"));
    static const auto labels = pattern(QStringLiteral(R"(^(?:合计|小计|备注|待定|未填|未知|空白|编号|出生日期|民族|已审核)$)"));
    return name.matchView(text).hasMatch() && fieldHeader(text) == Field::None && !labels.matchView(text).hasMatch();
}

bool isDistrict(QStringView text)
{
    static const auto address = pattern(QStringLiteral(
        R"(^(?:\p{Han}{2,16}(?:省|市|县|自治州|区|旗|镇|乡|村|街道)|[\p{Han}0-9#\-]{2,56}(?:[0-9]{1,6}号|[0-9]{1,6}室))$)"));
    return !text.endsWith(u"校区") && address.matchView(text).hasMatch();
}

bool isIdentity(QStringView text)
{
    // 掩码的星号在密集表格中会被 OCR 读成其他字符，保留前后数字作为线索。
    static const auto identity = pattern(QStringLiteral(
        R"(^(?:[1-9][0-9]{16}[0-9X]|[0-9]{2,6}[*＊•×Xx]{4,15}[0-9X]{2,6}|[0-9]{3,6}[^0-9]{6,14}[0-9]{2,5}[0-9X])$)"));
    return identity.matchView(text).hasMatch();
}

bool isEthnicity(QStringView text)
{
    static const auto ethnicity = pattern(QStringLiteral(R"(^(?:汉|满|回|藏|壮|苗|彝|土家|蒙古|侗|瑶|白|傣|布依|维吾尔|朝鲜|哈尼|水|仡佬)族$)"));
    return ethnicity.matchView(text).hasMatch();
}

bool hasContent(QStringView text)
{
    return !text.isEmpty() && text != u"无" && text != u"-" && text != u"未填写" && text != u"合计";
}

bool matchesField(Field field, QStringView text)
{
    switch (field) {
    case Field::Name: return isName(text);
    case Field::Gender: return isGender(text);
    case Field::Address: return hasContent(text) && fieldHeader(text) == Field::None;
    case Field::District: return isDistrict(text);
    case Field::None: return false;
    }
    return false;
}

template <typename Predicate>
bool either(const Cell &cell, Predicate predicate)
{
    return predicate(cell.text) || (!cell.alternate.isEmpty() && predicate(cell.alternate));
}

Field fieldHeader(const Cell &cell)
{
    const auto field = fieldHeader(QStringView(cell.text));
    return field == Field::None ? fieldHeader(QStringView(cell.alternate)) : field;
}

bool matchesField(Field field, const Cell &cell)
{
    if (field == Field::District && cell.text.size() > 6 && !isDistrict(cell.text)) {
        return false;
    }
    return either(cell, [field](QStringView text) { return matchesField(field, text); });
}

struct Schema {
    QVector<Field> fields;
    qsizetype firstRow = 0;
    qsizetype identity = -1;
    qsizetype name = -1;
    qsizetype gender = -1;
};

Schema fromHeaders(const Table &table)
{
    for (qsizetype row = 0; row + 1 < qMin<qsizetype>(table.grid.rows.size(), 5); ++row) {
        QVector<Field> fields(table.columns, Field::None);
        int count = 0;
        for (qsizetype column = 0; column < table.columns; ++column) {
            const Field field = fieldHeader(table.at(row, column));
            if (field == Field::None) {
                continue;
            }
            for (qsizetype dataRow = row + 1; dataRow < table.grid.rows.size(); ++dataRow) {
                if (matchesField(field, table.at(dataRow, column))) {
                    fields[column] = field;
                    ++count;
                    break;
                }
            }
        }
        if (count >= 2) {
            return {fields, row + 1};
        }
    }
    return {};
}

bool ethnicityNextTo(const Table &table, qsizetype row, qsizetype gender)
{
    return gender + 1 < table.columns && either(table.at(row, gender + 1), isEthnicity);
}

Schema inferRoster(const Table &table)
{
    Schema schema;
    int best = 0;
    for (qsizetype gender = 2; gender < table.columns; ++gender) {
        int identities = 0;
        int genders = 0;
        for (qsizetype row = 0; row < table.grid.rows.size(); ++row) {
            const bool knownGender = either(table.at(row, gender), isGender);
            const bool knownName = either(table.at(row, gender - 1), isName);
            const bool ethnicity = ethnicityNextTo(table, row, gender);
            const bool identity = either(table.at(row, gender - 2), isIdentity);
            identities += identity && (knownName || knownGender || ethnicity);
            genders += knownGender && (identity || (knownName && ethnicity));
        }
        if (identities < 2 || identities <= best || genders < 2) {
            continue;
        }
        best = identities;
        schema.identity = gender - 2;
        schema.name = gender - 1;
        schema.gender = gender;
    }
    if (schema.gender < 0) {
        return schema;
    }
    schema.fields.fill(Field::None, table.columns);
    schema.fields[schema.name] = Field::Name;
    schema.fields[schema.gender] = Field::Gender;
    const auto afterGender = qMin(table.columns, schema.gender + 4);
    qsizetype bestColumn = -1;
    int districtVotes = 1;
    for (qsizetype column = schema.gender + 1; column < afterGender; ++column) {
        int votes = 0;
        for (qsizetype row = 0; row < table.grid.rows.size(); ++row) {
            if (either(table.at(row, schema.identity), isIdentity)
                || either(table.at(row, schema.gender), isGender) || ethnicityNextTo(table, row, schema.gender)) {
                votes += matchesField(Field::District, table.at(row, column));
            }
        }
        if (votes > districtVotes && 3 * votes >= best) {
            bestColumn = column;
            districtVotes = votes;
        }
    }
    if (bestColumn >= 0) {
        schema.fields[bestColumn] = Field::District;
    }
    return schema;
}

QRect inkBounds(const QImage &gray, const QRect &cell)
{
    QRect pixels;
    for (int y = cell.top(); y <= cell.bottom(); ++y) {
        const auto *line = gray.constScanLine(y);
        int left = cell.left();
        int right = cell.right();
        while (left <= right && line[left] >= 176) ++left;
        while (left <= right && line[right] >= 176) --right;
        if (left <= right) {
            pixels = pixels.united(QRect(left, y, right - left + 1, 1));
        }
    }
    return pixels;
}

Category categoryFor(Field field)
{
    if (field == Field::Name) return Category::Name;
    if (field == Field::Gender) return Category::Gender;
    return Category::Address;
}

}

QVector<Match> detect(const TableGrid::Layout &grid, const QVector<OcrLayout::Row> &rows,
                      const QImage &source, const QVector<OcrLayout::Row> &alternate)
{
    if (!grid.isValid() || rows.isEmpty()) {
        return {};
    }
    Table table(grid);
    collectText(table, rows);
    if (!alternate.isEmpty()) {
        Table fallback(grid);
        collectText(fallback, alternate);
        for (qsizetype i = 0; i < table.cells.size(); ++i) {
            table.cells[i].alternate = std::move(fallback.cells[i].text);
            table.cells[i].pixels = table.cells[i].pixels.united(fallback.cells.at(i).pixels);
        }
    }
    auto schema = fromHeaders(table);
    if (schema.fields.isEmpty()) {
        schema = inferRoster(table);
    }
    if (schema.fields.isEmpty()) {
        return {};
    }

    const QImage gray = source.convertToFormat(QImage::Format_Grayscale8);
    QVector<Match> matches;
    for (qsizetype row = schema.firstRow; row < grid.rows.size(); ++row) {
        const bool inferred = schema.identity >= 0;
        const bool identity = inferred && either(table.at(row, schema.identity), isIdentity);
        const bool name = inferred && either(table.at(row, schema.name), isName);
        const bool gender = inferred && either(table.at(row, schema.gender), isGender);
        const bool ethnicity = inferred && ethnicityNextTo(table, row, schema.gender);
        const bool personRow = identity || (ethnicity && (name || gender
            || !table.at(row, schema.name).pixels.isEmpty()));
        if (inferred && !personRow && !(name && gender)) {
            continue;
        }
        for (qsizetype column = 0; column < table.columns; ++column) {
            const auto field = schema.fields.at(column);
            const auto &cell = table.at(row, column);
            // 证件号和相邻字段能确认这一行时，可以用单元格内的笔画补上漏读的姓名或性别。
            const bool confirmedByNeighbors = personRow && (field == Field::Name || field == Field::Gender)
                && (ethnicity || (identity && (name || gender)));
            if (!matchesField(field, cell) && !confirmedByNeighbors) {
                continue;
            }
            const QRect rect = grid.cell(row, column);
            QRect pixels = inkBounds(gray, rect);
            if (pixels.isEmpty()) {
                continue;
            }
            if (pixels == rect && !cell.pixels.isEmpty()) {
                pixels = cell.pixels;
            }
            matches.append({categoryFor(field), pixels});
        }
    }
    return matches;
}

}
