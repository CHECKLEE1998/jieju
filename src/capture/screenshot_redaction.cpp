#include "screenshot_redaction.h"

#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QImage>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <array>
#include <optional>
#include <utility>

namespace ScreenshotRedaction {
namespace {
struct Word {
    QString text;
    QRect pixels;
    double confidence;
};

struct Row {
    QVector<Word> words;
    QRect pixels;
};

struct Line {
    struct Span {
        qsizetype start;
        qsizetype end;
        QRect pixels;
        double confidence;
        qsizetype row = 0;
    };

    struct Column {
        qsizetype start;
        qsizetype end;
        QRect pixels;
    };

    QString text;
    QVector<Span> spans;
    QVector<Column> columns;
    QRect pixels;
};

constexpr auto softSeparator = u' ';
constexpr auto columnSeparator = u'\t';
constexpr int maxWrappedRows = 4;

QVector<Row> readRows(const QByteArray &tsv, const QRect &imageBounds)
{
    QVector<Row> rows;
    QHash<QByteArray, qsizetype> lineIndexes;
    for (const auto &record : tsv.split('\n')) {
        const auto columns = record.split('\t');
        if (columns.size() < 12 || columns.at(0) != "5") {
            continue;
        }
        const QString text = QString::fromUtf8(columns.at(11)).normalized(QString::NormalizationForm_KC).trimmed();
        const QRect pixels = QRect(columns.at(6).toInt(), columns.at(7).toInt(),
                                   columns.at(8).toInt(), columns.at(9).toInt()).intersected(imageBounds);
        if (text.isEmpty() || pixels.isEmpty()) {
            continue;
        }
        const QByteArray key = columns.at(1) + ':' + columns.at(2) + ':' + columns.at(3) + ':' + columns.at(4);
        auto index = lineIndexes.constFind(key);
        if (index == lineIndexes.cend()) {
            lineIndexes.insert(key, rows.size());
            rows.append(Row{});
            index = lineIndexes.constFind(key);
        }
        auto &row = rows[*index];
        row.pixels = row.pixels.united(pixels);
        row.words.append({text, pixels, columns.at(10).toDouble()});
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row &first, const Row &second) {
        return first.pixels.center().y() < second.pixels.center().y();
    });
    return rows;
}

QVector<Row> mergeRows(QVector<Row> rows)
{
    QVector<Row> merged;
    for (auto &row : rows) {
        auto previous = std::find_if(merged.rbegin(), merged.rend(), [&row](const Row &candidate) {
            const QRect a = row.pixels;
            const QRect b = candidate.pixels;
            const int overlap = qMin(a.bottom(), b.bottom()) - qMax(a.top(), b.top()) + 1;
            return overlap * 2 >= qMin(a.height(), b.height())
                && qAbs(a.center().y() - b.center().y()) * 2 <= qMax(a.height(), b.height())
                && (a.left() > b.right() || b.left() > a.right());
        });
        if (previous == merged.rend()) {
            merged.append(std::move(row));
        } else {
            // 稀疏 OCR 可能把同一行的标签和值分成独立的文本块。
            previous->pixels = previous->pixels.united(row.pixels);
            previous->words.append(std::move(row.words));
        }
    }
    return merged;
}

Line textLine(QVector<Word> words)
{
    std::stable_sort(words.begin(), words.end(), [](const Word &first, const Word &second) {
        return first.pixels.left() < second.pixels.left();
    });
    Line line;
    QRect previous;
    for (const auto &word : words) {
        bool startsColumn = previous.isEmpty();
        if (!previous.isEmpty()) {
            const int space = word.pixels.left() - previous.right() - 1;
            const int height = qMax(previous.height(), word.pixels.height());
            startsColumn = space > qMax(16, height * 3 / 2);
            line.text += startsColumn ? columnSeparator : softSeparator;
        }
        const auto start = line.text.size();
        line.text += word.text;
        line.spans.append({start, line.text.size(), word.pixels, word.confidence});
        if (startsColumn) {
            line.columns.append({start, line.text.size(), word.pixels});
        } else {
            auto &column = line.columns.last();
            column.end = line.text.size();
            column.pixels = column.pixels.united(word.pixels);
        }
        line.pixels = line.pixels.united(word.pixels);
        previous = word.pixels;
    }
    return line;
}

QRegularExpression regex(const QString &pattern)
{
    return QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption
                                       | QRegularExpression::UseUnicodePropertiesOption);
}

QVector<QRect> matchPixels(const Line &line, qsizetype start, qsizetype length, double minimumConfidence)
{
    QVector<QRect> rows;
    qsizetype row = -1;
    double score = 0;
    qsizetype count = 0;
    for (const auto &span : line.spans) {
        if (span.start >= start + length) {
            break;
        }
        const auto covered = qMin(span.end, start + length) - qMax(span.start, start);
        if (covered > 0) {
            if (row != span.row) {
                rows.append(span.pixels);
                row = span.row;
            } else {
                rows.last() = rows.last().united(span.pixels);
            }
            score += covered * span.confidence;
            count += covered;
        }
    }
    if (count == 0 || score < count * minimumConfidence) {
        return {};
    }
    return rows;
}

void appendMatch(QVector<Match> &matches, const QRect &bounds, Category category,
                 const Line &line, qsizetype start, qsizetype length, double confidence = 0)
{
    for (const auto &row : matchPixels(line, start, length, confidence)) {
        const int padding = qMax(2, row.height() / 5);
        const QRect pixels = row.adjusted(-padding, -padding, padding, padding).intersected(bounds);
        if (!pixels.isEmpty() && std::none_of(matches.cbegin(), matches.cend(), [category, pixels](const Match &match) {
                return match.category == category && match.pixels.contains(pixels);
            })) {
            matches.append({category, pixels});
        }
    }
}

qsizetype appendFragment(Line &text, const Line &source, qsizetype start, qsizetype length)
{
    const auto row = text.spans.isEmpty() ? 0 : text.spans.constLast().row + 1;
    if (!text.text.isEmpty()) {
        text.text += softSeparator;
    }
    const auto offset = text.text.size();
    text.text += QStringView(source.text).mid(start, length);
    // 拼接文本用于匹配，同时保留每一行原有的 OCR 坐标。
    for (const auto &span : source.spans) {
        const auto begin = qMax(span.start, start);
        const auto end = qMin(span.end, start + length);
        if (begin < end) {
            text.spans.append({offset + begin - start, offset + end - start, span.pixels, span.confidence, row});
        }
    }
    return offset;
}

struct WrappedColumn {
    qsizetype row;
    Line::Column column;
};

std::optional<WrappedColumn> nextColumn(const QVector<Line> &lines, qsizetype row, const QRect &previous,
                                        int labelLeft = -1, bool belowPassport = false)
{
    const int gap = qMax(10, (belowPassport ? 4 : 3) * previous.height() / 2);
    for (++row; row < lines.size(); ++row) {
        const auto &line = lines.at(row);
        if (line.pixels.top() > previous.bottom() + gap + 1) {
            break;
        }
        const Line::Column *closest = nullptr;
        int closestDistance = 0;
        for (const auto &column : line.columns) {
            const auto &pixels = column.pixels;
            const int height = qMin(previous.height(), pixels.height());
            if (pixels.center().y() <= previous.center().y() + height / 2
                || pixels.top() > previous.bottom() + gap + 1) {
                continue;
            }
            const int right = belowPassport ? previous.right() : previous.left();
            const int left = pixels.left();
            int distance = qAbs(left - qBound(previous.left(), left, right));
            if (labelLeft >= 0) {
                distance = qMin(distance, qAbs(left - labelLeft) + 1);
            }
            if (distance <= qMax(6, height * 2 / 3) && (!closest || distance < closestDistance)) {
                closest = &column;
                closestDistance = distance;
            }
        }
        if (closest) {
            return WrappedColumn{row, *closest};
        }
    }
    return std::nullopt;
}

QString compactNumber(QString text)
{
    static const auto separators = regex(QStringLiteral(R"([ \-‐‑–—])"));
    return text.remove(separators).toUpper();
}

bool validIdentity(const QString &number)
{
    if (number.size() != 18 || number.front() == u'0') {
        return false;
    }
    const QDate birth(number.mid(6, 4).toInt(), number.mid(10, 2).toInt(), number.mid(12, 2).toInt());
    if (birth.year() < 1800 || !birth.isValid() || birth > QDate::currentDate()) {
        return false;
    }
    constexpr std::array<int, 17> weights{7, 9, 10, 5, 8, 4, 2, 1, 6, 3, 7, 9, 10, 5, 8, 4, 2};
    constexpr QLatin1StringView checkDigits("10X98765432");
    int sum = 0;
    for (qsizetype i = 0; i < 17; ++i) {
        sum += number.at(i).digitValue() * weights[size_t(i)];
    }
    return number.back() == checkDigits.at(sum % 11);
}

struct Field {
    Category category;
    QString label;
    QRegularExpression value;
    int minimumDigits = 0;
};

const std::array<Field, 5> &fields()
{
    static const std::array<Field, 5> definitions{{
        {Category::Identity, QStringLiteral(R"((?:公 *民 *身 *份|身 *份 *证(?: *件)?|证 *件)(?: *号(?: *码)?|(?= *:))|\b(?:national +id|id +card)(?: +(?:no\.?|number))?)"),
         regex(QStringLiteral(R"([0-9OQSILZBGT](?:[ \-‐‑–—]*[0-9XOQSILZBGT]){14,17}(?![ \-‐‑–—]*[0-9A-Z]))")), 11},
        {Category::Passport, QStringLiteral(R"(护 *照(?: *号(?: *码)?|(?= *:))|\bpassport(?: +(?:no\.?|number)|(?= *:)))"),
         regex(QStringLiteral(R"([A-Z0-9](?:[ \-‐‑–—]*[A-Z0-9]){4,11}(?![ \-‐‑–—]*[A-Z0-9]))")), 1},
        {Category::Address, QStringLiteral(R"((?:详 *细 *|收 *货 *|通 *讯 *|邮 *寄 *)?地 *址|住 *址|居 *住 *地|户 *籍 *地|\b(?:(?:home|mailing|shipping|street|residential|delivery) +)?address\b)"),
         regex(QStringLiteral(R"([\p{L}0-9＃#][\p{L}0-9 .,#/()（）\-‐‑–—、·，]{1,95})"))},
        {Category::Phone, QStringLiteral(R"(手 *机(?: *号(?: *码)?)?|联 *系 *(?:电 *话|方 *式)|\b(?:mobile|phone|tel\.?)(?: +(?:no\.?|number))?\b)"),
         regex(QStringLiteral(R"((?:\+? *86[ \-‐‑–—]*)?1[ \-‐‑–—]*[3-9](?:[ \-‐‑–—]*[0-9OQSILZBGT]){9}(?![ \-‐‑–—]*[0-9A-Z]))")), 8},
        {Category::Name, QStringLiteral(R"(姓 *名|持 *证 *人|收 *件 *人|联 *系 *人|\b(?:full +name|name(?= *:)))"),
         regex(QStringLiteral(R"((?:\p{Han}(?: *[\p{Han}·]){1,19}|\p{Latin}[\p{Latin}'’.-]*(?: +\p{Latin}[\p{Latin}'’.-]*){0,4}))"))}
    }};
    return definitions;
}

const QRegularExpression &fieldLabels()
{
    static const QRegularExpression labels = [] {
        QStringList patterns;
        for (const auto &field : fields()) {
            patterns.append(QStringLiteral("(%1)").arg(field.label));
        }
        patterns.append(QStringLiteral(R"((?:性 *别|民 *族|出 *生|年 *龄|邮 *编|备 *注|签 *发 *机 *关|\b(?:nationality|birth|email|zip|gender|sex)\b)(?= *:))"));
        return regex(patterns.join(u'|'));
    }();
    return labels;
}

qsizetype fieldLength(const Field &field, QStringView value)
{
    static const auto placeholder = regex(QStringLiteral(R"(^(?:请 *输 *入|请 *选 *择|please\b|select\b|enter\b))"));
    const auto columnEnd = value.indexOf(columnSeparator);
    if (columnEnd >= 0) {
        value = value.left(columnEnd);
    }
    if (placeholder.matchView(value).hasMatch()) {
        return 0;
    }
    const auto match = field.value.matchView(value, 0, QRegularExpression::NormalMatch,
                                              QRegularExpression::AnchorAtOffsetMatchOption);
    const auto part = match.capturedView().trimmed();
    const auto digits = std::count_if(part.begin(), part.end(), [](QChar character) {
        return character.isDigit();
    });
    return digits >= field.minimumDigits ? part.size() : 0;
}

QStringView continuationValue(const Line &line, const Line::Column &column)
{
    static const auto otherField = regex(QStringLiteral(
        R"(^(?:(?:性 *别|民 *族|出 *生(?: *日 *期)?|年 *龄|邮 *编|签 *发 *机 *关|有 *效 *期|订 *单 *号)(?! *[路街巷弄])(?= *[:0-9男女]| +|$)|备 *注(?! *[路街巷弄])|\b(?:notes?|nationality|birth|email|zip|gender|sex|order +no\.?)\b))"));
    const auto text = QStringView(line.text).mid(column.start, column.end - column.start);
    if (otherField.matchView(text).hasMatch()) {
        return {};
    }
    const auto label = fieldLabels().matchView(text).capturedStart();
    return label < 0 ? text : text.left(label).trimmed();
}

bool canContinueField(const Field &field, QStringView before, QStringView next)
{
    static const auto numericPart = regex(QStringLiteral(R"(^\+? *[0-9XOQSILZBGT][0-9XOQSILZBGT \-‐‑–—]*$)"));
    static const auto passportPrefix = regex(QStringLiteral(R"(^[A-Z]{0,2}[0-9]{1,7}$)"));
    static const auto passportDigits = regex(QStringLiteral(R"(^[0-9]+$)"));
    static const auto addressClue = regex(QStringLiteral(
        R"((?:[省市区县镇乡村]|街 *道?|大 *道|路|巷|弄|公 *寓|大 *厦|花 *园|工 *业 *园)(?= *[0-9#]| *$)|(?:[0-9A-Z]+|[一二三四五六七八九十甲乙丙丁]+) *(?:号|栋|座|幢|楼|层|单 *元|室)|^(?:[号栋座幢楼层室]|单 *元)(?: *[0-9]+| *$)|\b(?:street|st|avenue|ave|road|rd|drive|dr|lane|ln|court|ct|boulevard|blvd)\b|\b(?:unit|apt\.?|apartment|suite|floor|building|room) +[0-9A-Z]+\b|, *[A-Z]{2} +[0-9]{4,6}\b)"));
    static const auto hanName = regex(QStringLiteral(R"(^[\p{Han}· ]+$)"));
    static const auto latinName = regex(QStringLiteral(
        R"(^\p{Latin}[\p{Latin}'’.-]*(?: +\p{Latin}[\p{Latin}'’.-]*){0,4}$)"));
    switch (field.category) {
    case Category::Identity:
        return numericPart.matchView(next).hasMatch()
            && (before.isEmpty() || (numericPart.matchView(before).hasMatch() && compactNumber(before.toString()).size() < 18));
    case Category::Phone:
        return numericPart.matchView(next).hasMatch()
            && (before.isEmpty() || (numericPart.matchView(before).hasMatch() && fieldLength(field, before) == 0));
    case Category::Passport: {
        if (before.isEmpty()) {
            return true;
        }
        const auto prefix = compactNumber(before.toString());
        const auto suffix = compactNumber(next.toString());
        return prefix.size() < 8 && prefix.size() + suffix.size() <= 9
            && passportPrefix.match(prefix).hasMatch() && passportDigits.match(suffix).hasMatch();
    }
    case Category::Address:
        return addressClue.matchView(next).hasMatch();
    case Category::Name: {
        QString name = before.toString();
        if (!name.isEmpty()) {
            name += softSeparator;
        }
        name += next;
        if (hanName.match(name).hasMatch()) {
            const auto letters = name.remove(softSeparator).size();
            return letters <= 4 || (letters <= 20 && name.contains(u'·'));
        }
        return (!before.contains(softSeparator) || before.endsWith(u'-')) && latinName.match(name).hasMatch();
    }
    }
    return false;
}

void findLabeledWrapped(const Field &field, const QVector<Line> &lines, qsizetype row,
                        const Line::Column &value, const QRect &label, const QRect &bounds, QVector<Match> &matches)
{
    Line wrapped;
    QRect previous = value.pixels.isEmpty() ? label : value.pixels;
    if (value.start < value.end) {
        appendFragment(wrapped, lines.at(row), value.start, value.end - value.start);
    }
    qsizetype bestLength = 0;
    for (int i = 1; i < maxWrappedRows; ++i) {
        const bool belowPassport = wrapped.text.isEmpty() && field.category == Category::Passport;
        const int labelLeft = i == 1 && !label.isEmpty() ? label.left() : -1;
        const auto following = nextColumn(lines, row, previous, labelLeft, belowPassport);
        if (!following) {
            break;
        }
        const auto &line = lines.at(following->row);
        const auto part = continuationValue(line, following->column);
        if (part.isEmpty() || !canContinueField(field, QStringView(wrapped.text), part)) {
            break;
        }
        const auto offset = appendFragment(wrapped, line, following->column.start, part.size());
        const auto length = fieldLength(field, QStringView(wrapped.text));
        if (length > offset) {
            bestLength = length;
        }
        if (part.size() < following->column.end - following->column.start
            || (length > 0 && length < wrapped.text.size())) {
            break;
        }
        row = following->row;
        previous = following->column.pixels;
    }
    if (bestLength > 0) {
        appendMatch(matches, bounds, field.category, wrapped, 0, bestLength);
    }
}

void findLabeled(const QVector<Line> &lines, qsizetype row, const QRect &bounds, QVector<Match> &matches)
{
    static const auto separator = regex(QStringLiteral(R"(^[ \t:#/]*)"));
    const auto &line = lines.at(row);
    auto labels = fieldLabels().globalMatch(line.text);
    while (labels.hasNext()) {
        const auto label = labels.next();
        const auto nextStart = labels.hasNext() ? labels.peekNext().capturedStart() : line.text.size();
        const auto fieldStart = label.capturedEnd();
        const QStringView tail = QStringView(line.text).mid(fieldStart, nextStart - fieldStart);
        const auto valueOffset = separator.matchView(tail).capturedLength();
        const auto valueStart = fieldStart + valueOffset;
        auto value = tail.mid(valueOffset);
        const auto columnEnd = value.indexOf(columnSeparator);
        if (columnEnd >= 0) {
            value = value.left(columnEnd);
        }
        value = value.trimmed();
        for (size_t i = 0; i < fields().size(); ++i) {
            if (label.capturedStart(int(i) + 1) < 0) {
                continue;
            }
            const auto &field = fields()[i];
            const auto length = fieldLength(field, value);
            if (length > 0) {
                appendMatch(matches, bounds, field.category, line, valueStart, length);
            }
            if (nextStart == line.text.size() || columnEnd >= 0 || value.isEmpty()) {
                const bool sharesColumn = value.isEmpty() || !tail.left(valueOffset).contains(columnSeparator);
                const QRect labelPixels = sharesColumn
                    ? matchPixels(line, label.capturedStart(), label.capturedLength(), 0).value(0) : QRect{};
                const QRect valuePixels = matchPixels(line, valueStart, value.size(), 0).value(0);
                findLabeledWrapped(field, lines, row, {valueStart, valueStart + value.size(), valuePixels},
                                   labelPixels, bounds, matches);
            }
            break;
        }
    }
}

void findMachineReadablePassport(const Line &line, const QRect &bounds, QVector<Match> &matches)
{
    static const auto passportRow = regex(QStringLiteral(
        R"(^[A-Z0-9<]{9}[0-9][A-Z<]{3}[0-9<]{7}[FM<][0-9<]{7}[A-Z0-9<]{14}[0-9<][0-9]$)"));
    if (line.text.size() < 44) {
        return;
    }
    const QString row = line.text.simplified().remove(u' ').toUpper();
    if (!passportRow.match(row).hasMatch()) {
        return;
    }
    // ICAO 9303 的护照机读区第二行以九位号码和一位校验码开头。
    constexpr std::array<int, 3> weights{7, 3, 1};
    int checksum = 0;
    for (qsizetype i = 0; i < 9; ++i) {
        const QChar character = row.at(i);
        const int digit = character.isDigit() ? character.digitValue()
            : character == u'<' ? 0 : character.unicode() - u'A' + 10;
        checksum += digit * weights[size_t(i) % weights.size()];
    }
    if (checksum % 10 != row.at(9).digitValue()) {
        return;
    }
    int remaining = 10;
    for (qsizetype i = 0; i < line.text.size(); ++i) {
        if (!line.text.at(i).isSpace() && --remaining == 0) {
            appendMatch(matches, bounds, Category::Passport, line, 0, i + 1);
            return;
        }
    }
}

void findUnlabeled(const Line &line, const QRect &bounds, QVector<Match> &matches, qsizetype wrapAt = -1)
{
    constexpr double minimumConfidence = 45;
    const auto crossesWrap = [wrapAt](qsizetype start, qsizetype length) {
        return wrapAt < 0 || (start < wrapAt && start + length > wrapAt);
    };
    static const auto identity = regex(QStringLiteral(
        R"((?<![A-Z0-9])[0-9](?:[ \-‐‑–—]*[0-9]){16}[ \-‐‑–—]*[0-9X](?![A-Z0-9]|[ \-‐‑–—]+[0-9]))"));
    auto identities = identity.globalMatch(line.text);
    while (identities.hasNext()) {
        const auto match = identities.next();
        if (crossesWrap(match.capturedStart(), match.capturedLength()) && validIdentity(compactNumber(match.captured()))) {
            appendMatch(matches, bounds, Category::Identity, line, match.capturedStart(),
                        match.capturedLength(), minimumConfidence);
        }
    }

    static const auto phone = regex(QStringLiteral(
        R"((?<![A-Z0-9+])(?:\+? *86[ \-‐‑–—]*)?1[ \-‐‑–—]*[3-9](?:[ \-‐‑–—]*[0-9]){9}(?![A-Z0-9]|[ \-‐‑–—]+[0-9]))"));
    auto phones = phone.globalMatch(line.text);
    while (phones.hasNext()) {
        const auto match = phones.next();
        if (crossesWrap(match.capturedStart(), match.capturedLength())) {
            appendMatch(matches, bounds, Category::Phone, line, match.capturedStart(),
                        match.capturedLength(), minimumConfidence);
        }
    }

    static const auto address = regex(QStringLiteral(
        R"((?:\p{Han} *){2,8}(?:省|市|自 *治 *区|特 *别 *行 *政 *区) *(?:(?:\p{Han} *){1,8}(?:市|区|县|镇|乡|街 *道) *){0,3}(?:\p{Han} *){1,10}(?:路|街|大 *道|巷|弄) *[0-9][0-9 \-]* *(?:号|弄|栋))"));
    static const auto addressSuffix = regex(QStringLiteral(
        R"(^(?: *(?:[0-9A-Z]+|[一二三四五六七八九十甲乙丙丁]+)[0-9 \-]* *(?:栋|座|幢|楼|层|单 *元|号|室))*)"));
    auto addresses = address.globalMatch(line.text);
    while (addresses.hasNext()) {
        const auto match = addresses.next();
        const auto tail = QStringView(line.text).mid(match.capturedEnd());
        const auto length = match.capturedLength() + addressSuffix.matchView(tail).capturedLength();
        if (crossesWrap(match.capturedStart(), length)) {
            appendMatch(matches, bounds, Category::Address, line, match.capturedStart(), length, minimumConfidence);
        }
    }
}

void findUnlabeledWrapped(const QVector<Line> &lines, qsizetype row, const QRect &bounds, QVector<Match> &matches)
{
    const auto &first = lines.at(row);
    for (const auto &column : first.columns) {
        const auto value = continuationValue(first, column);
        if (value.isEmpty() || value.size() < column.end - column.start) {
            continue;
        }
        Line wrapped;
        auto current = WrappedColumn{row, column};
        for (int i = 1; i < maxWrappedRows; ++i) {
            const auto following = nextColumn(lines, current.row, current.column.pixels);
            if (!following) {
                break;
            }
            const auto &line = lines.at(following->row);
            const auto part = continuationValue(line, following->column);
            if (part.isEmpty()) {
                break;
            }
            if (wrapped.text.isEmpty()) {
                appendFragment(wrapped, first, column.start, value.size());
            }
            const auto offset = appendFragment(wrapped, line, following->column.start, part.size());
            findUnlabeled(wrapped, bounds, matches, offset);
            if (part.size() < following->column.end - following->column.start) {
                break;
            }
            current = *following;
        }
    }
}
}

QVector<Match> detect(const QByteArray &tsv, const QSize &imageSize)
{
    const QRect bounds(QPoint(), imageSize);
    QVector<Match> matches;
    QVector<Line> lines;
    for (auto &row : mergeRows(readRows(tsv, bounds))) {
        lines.append(textLine(std::move(row.words)));
    }
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const auto &line = lines.at(i);
        findLabeled(lines, i, bounds, matches);
        findUnlabeled(line, bounds, matches);
        findMachineReadablePassport(line, bounds, matches);
    }
    for (qsizetype i = 0; i < lines.size(); ++i) {
        findUnlabeledWrapped(lines, i, bounds, matches);
    }
    return matches;
}

QImage mosaic(const QImage &source, const QRect &pixels)
{
    if (pixels.isEmpty()) {
        return {};
    }
    constexpr int blockSize = 14;
    return source.copy(pixels).scaled(qMax(1, pixels.width() / blockSize),
                                     qMax(1, pixels.height() / blockSize),
                                     Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

}
