#include "capture/screenshot_redaction.h"
#include "ocr_layout_fixture.h"

#include <QPainter>
#include <QtTest>

#include <algorithm>

namespace {
using ScreenshotRedaction::Category;
using ScreenshotRedaction::Match;

struct OcrWords {
    OcrLayoutFixture fixture;
    int nextBlock = 1;

    void add(int x, int y, int width, const QString &text, bool characters = false)
    {
        fixture.addWord(nextBlock++, QRect(x, y, width, 18), text, 96, characters);
    }

    QVector<Match> detect() const
    {
        const auto result = ScreenshotRedaction::detect(fixture.data(), QSize(640, 480));
        if (!result) {
            QTest::qFail("无法读取测试用的 OCR 词框", __FILE__, __LINE__);
            return {};
        }
        return *result;
    }
};

struct OcrTable {
    explicit OcrTable(int rows)
        : image(490, 19 + rows * 24, QImage::Format_RGB32)
    {
        image.fill(Qt::white);
        QPainter painter(&image);
        for (int row = 0; row <= rows; ++row) {
            const int y = 9 + row * 24;
            painter.drawLine(axes.front(), y, axes.back(), y);
        }
        for (int x : axes) {
            painter.drawLine(x, 9, x, 9 + rows * 24);
        }
    }

    QRect add(int row, int column, const QString &text, bool recognized = true)
    {
        const int left = axes.at(column);
        const int width = qMin(int(text.size()) * 10, axes.at(column + 1) - left - 12);
        const QRect pixels(left + 6, 14 + row * 24, width, 14);
        if (recognized) {
            fixture.addWord(row, pixels, text, 96, true);
        }
        QPainter painter(&image);
        painter.fillRect(pixels, Qt::black);
        return pixels;
    }

    const QVector<int> axes{11, 125, 179, 210, 262, 357, 474};
    QImage image;
    OcrLayoutFixture fixture;
};

bool covers(const QVector<Match> &matches, Category category, const QRect &rect)
{
    return std::any_of(matches.cbegin(), matches.cend(), [category, rect](const Match &match) {
        return match.category == category && match.pixels.contains(rect);
    });
}

void compareMasks(const QVector<Match> &matches, const QVector<QRect> &expected)
{
    QCOMPARE(matches.size(), expected.size());
    for (const auto &match : matches) {
        QVERIFY(ScreenshotRedaction::allCategories.testFlag(match.category));
    }
    for (const auto &rect : expected) {
        QVERIFY(std::any_of(matches.cbegin(), matches.cend(), [rect](const Match &match) {
            return match.pixels == rect;
        }));
    }
}
}

class ScreenshotRedactionTest : public QObject {
    Q_OBJECT

private slots:
    void labeledAddressUsesOneMaskPerLine();
    void unlabeledAddressWrapsThroughHouseAndUnit();
    void wrappedNumbers_data();
    void wrappedNumbers();
    void separateNumericColumnsStaySeparate();
    void wrappedNamesNeedLabelAndAlignment();
    void keepsJoinedFieldLabelVisible();
    void skipsPartialWordWithoutSymbolBounds();
    void stopsAddressBeforeAdjacentText();
    void skipsNumbersInOrderFields();
    void masksNoticeValuesBetweenLabelsAndPunctuation();
    void masksSpacedNoticeValues();
    void masksNoticeWhenOcrDropsSecondComma();
    void repairsNoticeGlyphBoxesFromImage();
    void masksWrappedResidenceOncePerRow();
    void masksLabeledGenderAndBirthDate();
    void leavesInvalidDatesAndUnrelatedWordsVisible();
    void masksTableValuesUnderHeaders();
    void infersHeaderlessRosterFromRepeatedRows();
    void combinesTableLayoutsWhenGenderWasMissed();
    void leavesUnrelatedProductTableVisible();
};

void ScreenshotRedactionTest::labeledAddressUsesOneMaskPerLine()
{
    OcrWords words;
    words.add(12, 20, 86, QStringLiteral("收货地址："));
    words.add(106, 20, 103, QStringLiteral("模拟省样例市"));
    words.add(284, 20, 102, QStringLiteral("物流状态"));
    words.add(108, 45, 148, QStringLiteral("演示区样本路88号"));
    words.add(284, 45, 90, QStringLiteral("等待发货"));
    words.add(106, 70, 135, QStringLiteral("3栋2单元501室"));
    words.add(106, 95, 132, QStringLiteral("备注 已核实"));

    const auto matches = words.detect();
    QCOMPARE(matches.size(), 3);
    QVERIFY(covers(matches, Category::Address, QRect(106, 20, 103, 18)));
    QVERIFY(covers(matches, Category::Address, QRect(108, 45, 148, 18)));
    QVERIFY(covers(matches, Category::Address, QRect(106, 70, 135, 18)));
    for (const auto &match : matches) {
        QVERIFY(match.pixels.left() > 98);
        QVERIFY(match.pixels.right() < 270);
        QVERIFY(match.pixels.height() < 30);
        QVERIFY(match.pixels.bottom() < 95);
    }
}

void ScreenshotRedactionTest::unlabeledAddressWrapsThroughHouseAndUnit()
{
    OcrWords words;
    words.add(20, 20, 173, QStringLiteral("虚构省样例市演示区"));
    words.add(22, 44, 110, QStringLiteral("测试路88号"));
    words.add(20, 69, 112, QStringLiteral("3栋201室"));
    words.add(21, 94, 132, QStringLiteral("正在等待回复"));

    const auto matches = words.detect();
    QCOMPARE(matches.size(), 3);
    QVERIFY(covers(matches, Category::Address, QRect(20, 20, 173, 18)));
    QVERIFY(covers(matches, Category::Address, QRect(22, 44, 110, 18)));
    QVERIFY(covers(matches, Category::Address, QRect(20, 69, 112, 18)));
}

void ScreenshotRedactionTest::wrappedNumbers_data()
{
    QTest::addColumn<QString>("label");
    QTest::addColumn<QStringList>("fragments");
    QTest::addColumn<int>("category");
    QTest::addColumn<bool>("valid");

    QTest::newRow("phone-country-code") << QString() << QStringList{QStringLiteral("+86 199-0000-"),
        QStringLiteral("0000")} << int(Category::Phone) << true;
    QTest::newRow("phone-labeled-ocr-ambiguity") << QStringLiteral("手机号码：")
        << QStringList{QStringLiteral("19900O"), QStringLiteral("00000")} << int(Category::Phone) << true;
    QTest::newRow("identity-checksum-and-three-lines") << QString()
        << QStringList{QStringLiteral("990000"), QStringLiteral("19990228"), QStringLiteral("0014")}
        << int(Category::Identity) << true;
    QTest::newRow("identity-bad-checksum") << QString()
        << QStringList{QStringLiteral("99000019990228"), QStringLiteral("0013")}
        << int(Category::Identity) << false;
    QTest::newRow("identity-labeled-final-digit") << QStringLiteral("身份证号码：")
        << QStringList{QStringLiteral("99000019990228001"), QStringLiteral("4")}
        << int(Category::Identity) << true;
}

void ScreenshotRedactionTest::wrappedNumbers()
{
    QFETCH(QString, label);
    QFETCH(QStringList, fragments);
    QFETCH(int, category);
    QFETCH(bool, valid);

    OcrWords words;
    if (!label.isEmpty()) {
        words.add(10, 20, 110, label);
    }
    for (qsizetype i = 0; i < fragments.size(); ++i) {
        words.add(132, 20 + int(i) * 25, 120, fragments.at(i));
    }
    const auto matches = words.detect();
    QCOMPARE(matches.size(), valid ? fragments.size() : 0);
    if (valid) {
        for (qsizetype i = 0; i < fragments.size(); ++i) {
            QVERIFY(covers(matches, Category(category), QRect(132, 20 + int(i) * 25, 120, 18)));
        }
    }
}

void ScreenshotRedactionTest::separateNumericColumnsStaySeparate()
{
    OcrWords words;
    words.add(24, 20, 64, QStringLiteral("199000"));
    words.add(210, 45, 58, QStringLiteral("00000"));
    words.add(24, 100, 75, QStringLiteral("9900001999"));
    words.add(24, 125, 70, QStringLiteral("邮编："));
    words.add(100, 125, 80, QStringLiteral("02280014"));

    QVERIFY(words.detect().isEmpty());
}

void ScreenshotRedactionTest::wrappedNamesNeedLabelAndAlignment()
{
    OcrWords words;
    words.add(20, 20, 58, QStringLiteral("姓名："));
    words.add(88, 20, 18, QStringLiteral("甄"));
    words.add(89, 45, 18, QStringLiteral("甲"));
    words.add(220, 45, 54, QStringLiteral("旁列"));
    words.add(88, 70, 74, QStringLiteral("性别 女"));
    words.add(20, 120, 96, QStringLiteral("Full name:"));
    words.add(20, 145, 74, QStringLiteral("Example"));
    words.add(21, 170, 65, QStringLiteral("Person"));
    words.add(21, 240, 38, QStringLiteral("甄乙"));

    const auto matches = words.detect();
    QCOMPARE(matches.size(), 4);
    QVERIFY(covers(matches, Category::Name, QRect(88, 20, 18, 18)));
    QVERIFY(covers(matches, Category::Name, QRect(89, 45, 18, 18)));
    QVERIFY(covers(matches, Category::Name, QRect(20, 145, 74, 18)));
    QVERIFY(covers(matches, Category::Name, QRect(21, 170, 65, 18)));
}

void ScreenshotRedactionTest::keepsJoinedFieldLabelVisible()
{
    OcrWords words;
    words.add(20, 20, 50, QStringLiteral("姓名：甄甲"), true);

    const auto matches = words.detect();
    QCOMPARE(matches.size(), 1);
    QCOMPARE(matches.first().category, Category::Name);
    QCOMPARE(matches.first().pixels, QRect(50, 20, 20, 18));
}

void ScreenshotRedactionTest::skipsPartialWordWithoutSymbolBounds()
{
    OcrWords words;
    words.add(20, 20, 50, QStringLiteral("姓名：甄甲"));

    QVERIFY(words.detect().isEmpty());
}

void ScreenshotRedactionTest::stopsAddressBeforeAdjacentText()
{
    OcrWords words;
    words.add(12, 20, 60, QStringLiteral("地址："));
    words.add(82, 20, 162, QStringLiteral("样例市示范路88号"));
    words.add(249, 20, 64, QStringLiteral("已签收"));
    words.add(82, 45, 140, QStringLiteral("订单编号88号"));

    const auto matches = words.detect();
    QCOMPARE(matches.size(), 1);
    QCOMPARE(matches.first().category, Category::Address);
    QCOMPARE(matches.first().pixels, QRect(82, 20, 162, 18));
}

void ScreenshotRedactionTest::skipsNumbersInOrderFields()
{
    OcrWords words;
    words.add(12, 20, 87, QStringLiteral("订单编号："));
    words.add(105, 20, 125, QStringLiteral("13800138000"));
    words.add(251, 20, 72, QStringLiteral("手机号："));
    words.add(335, 20, 125, QStringLiteral("19900000000"));
    words.add(12, 100, 87, QStringLiteral("订单编号："));
    words.add(140, 100, 70, QStringLiteral("138001"));
    words.add(140, 125, 65, QStringLiteral("38000"));

    const auto matches = words.detect();
    QCOMPARE(matches.size(), 1);
    QCOMPARE(matches.first().category, Category::Phone);
    QCOMPARE(matches.first().pixels, QRect(335, 20, 125, 18));
}

void ScreenshotRedactionTest::masksNoticeValuesBetweenLabelsAndPunctuation()
{
    OcrWords words;
    words.add(20, 20, 230, QStringLiteral("被执行人：甄小甲，男，1991年2月3日出生。"), true);
    words.add(20, 45, 110, QStringLiteral("身份证号码：已遮盖。"), true);
    words.add(20, 70, 190, QStringLiteral("住所地：样例县演示小区，状态：已公告。"), true);

    compareMasks(words.detect(), {QRect(70, 20, 30, 18), QRect(110, 20, 10, 18),
                                  QRect(130, 20, 90, 18), QRect(60, 70, 70, 18)});
}

void ScreenshotRedactionTest::masksSpacedNoticeValues()
{
    OcrWords words;
    words.add(20, 20, 470, QStringLiteral("被 执 行 人 ： 甄 小 甲 , 女 , 2 0 0 0 年 2 月 2 9 日 出 生 。"), true);

    compareMasks(words.detect(), {QRect(120, 20, 50, 18), QRect(200, 20, 10, 18),
                                  QRect(240, 20, 190, 18)});
}

void ScreenshotRedactionTest::masksNoticeWhenOcrDropsSecondComma()
{
    OcrWords words;
    words.add(20, 20, 100, QStringLiteral("被执行人：甄小甲，男"), true);
    words.add(136, 20, 120, QStringLiteral("1991年2月3日出生。"), true);
    words.add(20, 45, 130, QStringLiteral("被执行人：甄乙，女装示例。"), true);

    compareMasks(words.detect(), {QRect(70, 20, 30, 18), QRect(110, 20, 10, 18),
                                  QRect(136, 20, 90, 18), QRect(70, 45, 20, 18)});
}

void ScreenshotRedactionTest::repairsNoticeGlyphBoxesFromImage()
{
    OcrLayoutFixture fixture;
    fixture.addWord(1, QRect(20, 20, 50, 18), QStringLiteral("被执行人："), 96, true);
    fixture.addWord(1, QRect(74, 20, 30, 18), QStringLiteral("甄小甲"), 96, true);
    fixture.addWord(1, QRect(109, 20, 8, 18), QStringLiteral("，"), 96, true);
    fixture.addWord(1, QRect(124, 32, 3, 5), QStringLiteral("男"), 96, true);
    fixture.addWord(1, QRect(135, 20, 80, 18), QStringLiteral("，1991年2月3"), 96, true);
    fixture.addWord(1, QRect(215, 20, 42, 18), QStringLiteral("日"), 96, true);
    fixture.addWord(1, QRect(231, 20, 30, 18), QStringLiteral("出生。"), 96, true);

    QImage image(300, 70, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    const QRect ink[] = {{63, 22, 3, 11}, {71, 21, 7, 14}, {81, 21, 7, 14}, {91, 21, 7, 14},
                         {102, 31, 3, 4}, {109, 21, 10, 14}, {124, 31, 3, 4}, {144, 21, 6, 14},
                         {153, 21, 6, 14}, {162, 21, 6, 14}, {171, 21, 6, 14}, {180, 21, 6, 14},
                         {189, 21, 6, 14}, {198, 21, 6, 14}, {207, 21, 6, 14}, {216, 21, 6, 14},
                         {232, 21, 7, 14}, {242, 21, 7, 14}, {252, 31, 3, 4}};
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.drawRects(ink, int(std::size(ink)));
    painter.end();

    const auto matches = ScreenshotRedaction::detect(fixture.data(), image.size(), &image);
    QVERIFY(matches);
    compareMasks(*matches, {QRect(71, 21, 27, 14), QRect(109, 21, 10, 14), QRect(144, 21, 78, 14)});
}

void ScreenshotRedactionTest::masksWrappedResidenceOncePerRow()
{
    OcrLayoutFixture fixture;
    fixture.addWord(1, QRect(20, 20, 70, 18), QStringLiteral("住所地：样例县"), 96, true);
    fixture.addWord(2, QRect(60, 45, 40, 18), QStringLiteral("演示小区"), 96, true);

    QImage image(200, 90, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    for (int x : {61, 71, 81}) {
        painter.fillRect(QRect(x, 21, 8, 15), Qt::black);
    }
    for (int x : {61, 71, 81, 91}) {
        painter.fillRect(QRect(x, 46, 8, 15), Qt::black);
    }
    painter.end();

    const auto matches = ScreenshotRedaction::detect(fixture.data(), image.size(), &image);
    QVERIFY(matches);
    compareMasks(*matches, {QRect(61, 21, 28, 15), QRect(61, 46, 38, 15)});
}

void ScreenshotRedactionTest::masksLabeledGenderAndBirthDate()
{
    OcrWords words;
    words.add(20, 20, 380, QStringLiteral("性 别：女；出 生 日 期：2 0 0 0 年 2 月 2 9 日 出 生。"), true);
    words.add(20, 45, 150, QStringLiteral("出生日期：2000-02-29"), true);

    compareMasks(words.detect(), {QRect(60, 20, 10, 18), QRect(160, 20, 190, 18), QRect(70, 45, 100, 18)});
}

void ScreenshotRedactionTest::leavesInvalidDatesAndUnrelatedWordsVisible()
{
    OcrWords words;
    words.add(20, 20, 230, QStringLiteral("被执行人：甄甲，女，1991年2月29日出生。"), true);
    words.add(20, 45, 220, QStringLiteral("公告日期：2000年2月29日，男装示例。"), true);
    words.add(20, 70, 160, QStringLiteral("出生日期：2999年2月1日。"), true);
    words.add(20, 95, 130, QStringLiteral("性别：男装，状态：女。"), true);
    words.add(20, 120, 160, QStringLiteral("出生日期：19900000000"), true);

    compareMasks(words.detect(), {QRect(70, 20, 20, 18), QRect(100, 20, 10, 18)});
}

void ScreenshotRedactionTest::masksTableValuesUnderHeaders()
{
    OcrTable table(3);
    table.add(0, 0, QStringLiteral("序号"));
    table.add(0, 1, QStringLiteral("姓名"));
    table.add(0, 2, QStringLiteral("性别"));
    table.add(0, 3, QStringLiteral("民族"));
    table.add(0, 4, QStringLiteral("住所地"));
    table.add(0, 5, QStringLiteral("学校"));
    QVector<QRect> expected;
    for (int row = 1; row < 3; ++row) {
        table.add(row, 0, QString::number(row));
        expected.append(table.add(row, 1, QStringLiteral("杜小禾")));
        expected.append(table.add(row, 2, QStringLiteral("男")));
        table.add(row, 3, QStringLiteral("汉族"));
        expected.append(table.add(row, 4, QStringLiteral("湖滨区")));
        table.add(row, 5, QStringLiteral("示例中学"));
    }
    const auto matches = ScreenshotRedaction::detect(table.fixture.data(), table.image.size(), &table.image);
    QVERIFY(matches);
    compareMasks(*matches, expected);
}

void ScreenshotRedactionTest::infersHeaderlessRosterFromRepeatedRows()
{
    OcrTable table(5);
    QVector<QRect> expected;
    for (int row = 0; row < 4; ++row) {
        table.add(row, 0, QStringLiteral("9001**********%1").arg(row + 1, 4, 10, QLatin1Char('0')));
        expected.append(table.add(row, 1, QStringLiteral("杜小禾")));
        expected.append(table.add(row, 2, row % 2 ? QStringLiteral("男") : QStringLiteral("女")));
        table.add(row, 3, QStringLiteral("汉族"));
        if (row == 3) {
            table.add(row, 4, QStringLiteral("市体育局系统"));
        } else {
            expected.append(table.add(row, 4, QStringLiteral("湖滨区")));
        }
        table.add(row, 5, QStringLiteral("示例学校"));
    }
    table.add(4, 1, QStringLiteral("合计"));
    table.add(4, 4, QStringLiteral("四人"));

    const auto matches = ScreenshotRedaction::detect(table.fixture.data(), table.image.size(), &table.image);
    QVERIFY(matches);
    compareMasks(*matches, expected);
    for (int row = 0; row < 4; ++row) {
        QVERIFY(covers(*matches, Category::Name, expected.at(row * 3)));
        QVERIFY(covers(*matches, Category::Gender, expected.at(row * 3 + 1)));
    }
    QVERIFY(covers(*matches, Category::Address, expected.at(2)));
}

void ScreenshotRedactionTest::leavesUnrelatedProductTableVisible()
{
    OcrTable table(4);
    for (int row = 0; row < 4; ++row) {
        table.add(row, 0, QString::number(820000 + row));
        table.add(row, 1, QStringLiteral("运动衫"));
        table.add(row, 2, row % 2 ? QStringLiteral("男") : QStringLiteral("女"));
        table.add(row, 3, QStringLiteral("已上架"));
        table.add(row, 4, QStringLiteral("湖滨区"));
        table.add(row, 5, QStringLiteral("库存"));
    }
    const auto matches = ScreenshotRedaction::detect(table.fixture.data(), table.image.size(), &table.image);
    QVERIFY(matches);
    QVERIFY(matches->isEmpty());
}

void ScreenshotRedactionTest::combinesTableLayoutsWhenGenderWasMissed()
{
    OcrTable table(4);
    OcrLayoutFixture alternate;
    QVector<QRect> expected;
    for (int row = 0; row < 4; ++row) {
        table.add(row, 0, QStringLiteral("9001冰半半冰冰冰冰站冰冰1234"));
        expected.append(table.add(row, 1, row == 2 ? QStringLiteral("FLOW") : QStringLiteral("杜小禾")));
        const auto gender = table.add(row, 2, QStringLiteral("女"), false);
        expected.append(gender);
        table.add(row, 3, QStringLiteral("汉族"));
        expected.append(table.add(row, 4, QStringLiteral("湖滨区")));
        table.add(row, 5, QStringLiteral("示例学校"));
        if (row != 2) {
            alternate.addWord(row, gender, QStringLiteral("女"), 96, true);
        }
    }
    const ScreenshotRedaction::RecognitionImage input{table.image, TableGrid::find(table.image), 1};
    const auto matches = ScreenshotRedaction::detect(table.fixture.data(), table.image, input, alternate.data());
    QVERIFY(matches);
    compareMasks(*matches, expected);
}

QTEST_GUILESS_MAIN(ScreenshotRedactionTest)
#include "screenshot_redaction_test.moc"
