#include "capture/capture_region.h"

#include <QtTest>

class CaptureRegionTest : public QObject
{
    Q_OBJECT

private slots:
    void preservesActualPixels();
    void clipsReverseDragAtFractionalScale();
    void rejectsEmptyRegions();
};

void CaptureRegionTest::preservesActualPixels()
{
    QImage desktop(8, 6, QImage::Format_RGB32);
    desktop.fill(Qt::blue);
    desktop.setPixelColor(2, 2, Qt::red);
    desktop.setPixelColor(5, 3, Qt::green);
    desktop.setDevicePixelRatio(2);

    const QImage crop = captureRegion(desktop, QSize(4, 3), QRectF(1, 1, 2, 1));

    QCOMPARE(crop.size(), QSize(4, 2));
    QCOMPARE(crop.devicePixelRatio(), qreal(1));
    QCOMPARE(crop.pixelColor(0, 0), QColor(Qt::red));
    QCOMPARE(crop.pixelColor(3, 1), QColor(Qt::green));
}

void CaptureRegionTest::clipsReverseDragAtFractionalScale()
{
    QImage desktop(125, 75, QImage::Format_RGB32);
    desktop.fill(Qt::black);
    desktop.setPixelColor(5, 0, Qt::red);
    desktop.setPixelColor(124, 51, Qt::green);

    const QImage crop = captureRegion(desktop, QSize(100, 60), QRectF(105, 41, -101, -46));

    QCOMPARE(crop.size(), QSize(120, 52));
    QCOMPARE(crop.pixelColor(0, 0), QColor(Qt::red));
    QCOMPARE(crop.pixelColor(119, 51), QColor(Qt::green));
}

void CaptureRegionTest::rejectsEmptyRegions()
{
    const QImage desktop(200, 200, QImage::Format_RGB32);

    QVERIFY(captureRegion(desktop, QSize(100, 100), QRectF(10, 10, 0, 20)).isNull());
    QVERIFY(captureRegion(desktop, QSize(100, 100), QRectF(100, 100, 10, 10)).isNull());
}

QTEST_GUILESS_MAIN(CaptureRegionTest)
#include "capture_region_test.moc"
