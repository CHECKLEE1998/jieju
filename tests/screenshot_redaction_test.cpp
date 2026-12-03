#include "capture/screenshot_redaction.h"

#include <QtTest>

#include <algorithm>

namespace {
using ScreenshotRedaction::Category;
using ScreenshotRedaction::Match;

struct OcrWords {
    QByteArray tsv = "level\tpage_num\tblock_num\tpar_num\tline_num\tword_num\tleft\ttop\twidth\theight\tconf\ttext\n";
    int nextBlock = 1;

    void add(int x, int y, int width, const QString &text)
    {
        tsv += QStringLiteral("5\t1\t%1\t1\t1\t1\t%2\t%3\t%4\t18\t96\t%5\n")
                   .arg(nextBlock++).arg(x).arg(y).arg(width).arg(text).toUtf8();
    }

    QVector<Match> detect() const
    {
        return ScreenshotRedaction::detect(tsv, QSize(640, 480));
    }
};

bool covers(const QVector<Match> &matches, Category category, const QRect &rect)
{
    return std::any_of(matches.cbegin(), matches.cend(), [category, rect](const Match &match) {
        return match.category == category && match.pixels.contains(rect);
    });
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

QTEST_GUILESS_MAIN(ScreenshotRedactionTest)
#include "screenshot_redaction_test.moc"
