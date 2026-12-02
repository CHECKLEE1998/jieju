#include "capture/scroll_stitcher.h"

#include <QPainter>
#include <QtTest>

namespace {
QImage stripedPage(int height, quint32 seed = 127)
{
    QImage image(180, height, QImage::Format_RGB32);
    for (int y = 0; y < image.height(); ++y) {
        seed = seed * 1664525u + 1013904223u;
        auto *pixels = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            pixels[x] = 0xff000000u | ((seed ^ (0x10101u * x)) & 0xffffffu);
        }
    }
    return image;
}
}

class ScrollStitcherTest : public QObject
{
    Q_OBJECT

private slots:
    void preservesContiguousPhysicalPixels();
    void rejectsRepeatedReversedAndUnrelatedFrames();
    void keepsFixedHeaderAndFooterOnce();
    void ignoresChangingScrollbarAtEdge();
    void matchesSparseContent();
    void declinesToGrowPastImageLimit();
};

void ScrollStitcherTest::preservesContiguousPhysicalPixels()
{
    const QImage page = stripedPage(240);
    QImage initial = page.copy(0, 0, 180, 140);
    initial.setDevicePixelRatio(1.25);
    ScrollStitcher stitcher;
    QCOMPARE(stitcher.addFrame(initial), ScrollStitcher::FrameResult::Started);
    QCOMPARE(stitcher.image().size(), QSize(180, 140));
    QCOMPARE(stitcher.image().devicePixelRatio(), qreal(1));
    QCOMPARE(stitcher.addFrame(page.copy(0, 58, 180, 140)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.addFrame(page.copy(0, 100, 180, 140)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.image(), page);
    QCOMPARE(stitcher.preview({90, 100}).size(), QSize(75, 100));
}

void ScrollStitcherTest::rejectsRepeatedReversedAndUnrelatedFrames()
{
    const QImage page = stripedPage(280);
    const QImage initial = page.copy(0, 0, 180, 140);
    const QImage second = page.copy(0, 45, 180, 140);
    ScrollStitcher stitcher;
    QCOMPARE(stitcher.addFrame(initial), ScrollStitcher::FrameResult::Started);
    QCOMPARE(stitcher.addFrame(second), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.addFrame(second), ScrollStitcher::FrameResult::Unchanged);
    QCOMPARE(stitcher.addFrame(initial), ScrollStitcher::FrameResult::Upward);
    QCOMPARE(stitcher.addFrame(stripedPage(140, 333)), ScrollStitcher::FrameResult::NoOverlap);
    QCOMPARE(stitcher.addFrame(page.copy(0, 170, 180, 110)), ScrollStitcher::FrameResult::Invalid);
    QCOMPARE(stitcher.addFrame(page.copy(0, 140, 180, 140)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.image(), page);
}

void ScrollStitcherTest::keepsFixedHeaderAndFooterOnce()
{
    constexpr int headerHeight = 12;
    constexpr int footerHeight = 14;
    constexpr int bodyHeight = 110;
    const QImage header = stripedPage(headerHeight, 191);
    const QImage footer = stripedPage(footerHeight, 192);
    const QImage page = stripedPage(207);
    auto frameWithBars = [&](int offset, int height) {
        QImage frame(180, headerHeight + height + footerHeight, QImage::Format_RGB32);
        QPainter painter(&frame);
        painter.drawImage(0, 0, header);
        painter.drawImage(0, headerHeight, page.copy(0, offset, 180, height));
        painter.drawImage(0, headerHeight + height, footer);
        return frame;
    };

    ScrollStitcher stitcher;
    QCOMPARE(stitcher.addFrame(frameWithBars(0, bodyHeight)), ScrollStitcher::FrameResult::Started);
    QCOMPARE(stitcher.addFrame(frameWithBars(55, bodyHeight)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.addFrame(frameWithBars(97, bodyHeight)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.image(), frameWithBars(0, 207));
}

void ScrollStitcherTest::ignoresChangingScrollbarAtEdge()
{
    const QImage page = stripedPage(200);
    QImage first = page.copy(0, 0, 180, 140);
    QImage second = page.copy(0, 60, 180, 140);
    {
        QPainter firstPainter(&first);
        QPainter secondPainter(&second);
        firstPainter.fillRect(174, 0, 6, 140, Qt::black);
        secondPainter.fillRect(174, 0, 6, 140, Qt::gray);
    }

    ScrollStitcher stitcher;
    QCOMPARE(stitcher.addFrame(first), ScrollStitcher::FrameResult::Started);
    QCOMPARE(stitcher.addFrame(second), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.image().copy(0, 0, 174, 200), page.copy(0, 0, 174, 200));
}

void ScrollStitcherTest::matchesSparseContent()
{
    QImage page(280, 500, QImage::Format_RGB32);
    page.fill(Qt::white);
    {
        QPainter painter(&page);
        for (int line = 1; line <= 14; ++line) {
            const int top = line * 32;
            painter.fillRect(28, top, line * 11, 3, Qt::darkGray);
            painter.fillRect(30, top + 5, 42 + line * 7, 6, Qt::black);
            painter.fillRect(142, top + 6, line * 5, 5, Qt::darkGray);
        }
    }
    ScrollStitcher stitcher;
    QCOMPARE(stitcher.addFrame(page.copy(0, 0, 280, 240)), ScrollStitcher::FrameResult::Started);
    QCOMPARE(stitcher.addFrame(page.copy(0, 105, 280, 240)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.addFrame(page.copy(0, 260, 280, 240)), ScrollStitcher::FrameResult::Appended);
    QCOMPARE(stitcher.image(), page);
}

void ScrollStitcherTest::declinesToGrowPastImageLimit()
{
    const QImage page = stripedPage(30600);
    ScrollStitcher stitcher;
    QCOMPARE(stitcher.addFrame(page.copy(0, 0, 180, 600)), ScrollStitcher::FrameResult::Started);
    for (int offset = 450; offset + 600 <= 30000; offset += 450) {
        QCOMPARE(stitcher.addFrame(page.copy(0, offset, 180, 600)), ScrollStitcher::FrameResult::Appended);
    }
    const QSize priorSize = stitcher.size();
    QCOMPARE(stitcher.addFrame(page.copy(0, 29700, 180, 600)), ScrollStitcher::FrameResult::LimitReached);
    QCOMPARE(stitcher.size(), priorSize);
}

QTEST_GUILESS_MAIN(ScrollStitcherTest)
#include "scroll_stitcher_test.moc"
