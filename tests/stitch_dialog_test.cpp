#include "stitching/stitch_dialog.h"

#include <QAbstractButton>
#include <QBuffer>
#include <QImageReader>
#include <QLabel>
#include <QPushButton>
#include <QtTest>

namespace {
QImage solidImage(const QSize &size, Qt::GlobalColor color)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    return image;
}

QRect colorBounds(const QImage &image, QRgb color)
{
    QRect bounds;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixel(x, y) == color) {
                bounds |= QRect(x, y, 1, 1);
            }
        }
    }
    return bounds;
}
}

class StitchDialogTest : public QObject
{
    Q_OBJECT

private slots:
    void usesSharedWindowChromeAndCanBeClosed();
    void composesInSelectionOrderWithTransparentPadding_data();
    void composesInSelectionOrderWithTransparentPadding();
    void swapsDraggedImagesInTheOutput_data();
    void swapsDraggedImagesInTheOutput();
    void matchesOriginalRatiosInCurrentOrder_data();
    void matchesOriginalRatiosInCurrentOrder();
    void matchesWithinSideLimit_data();
    void matchesWithinSideLimit();
    void matchesWithinPixelLimit();
    void proportionallyResizesOnlyTheFocusedImage();
    void oversizedLayoutCanBeCorrected();
    void keepsSavedImageWithinHistoryReaderLimit();
    void missingInputCannotBeSaved();
};

void StitchDialogTest::usesSharedWindowChromeAndCanBeClosed()
{
    StitchDialog dialog({solidImage(QSize(80, 40), Qt::red), solidImage(QSize(80, 40), Qt::green)});
    QVERIFY(dialog.windowFlags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(dialog.testAttribute(Qt::WA_TranslucentBackground));
    QCOMPARE(dialog.windowModality(), Qt::WindowModal);

    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *close = dialog.findChild<QPushButton *>(QStringLiteral("windowClose"));
    QVERIFY(close && close->isVisible());
    close->click();
    QVERIFY(!dialog.isVisible());
    QCOMPARE(dialog.result(), int(QDialog::Rejected));
}

void StitchDialogTest::composesInSelectionOrderWithTransparentPadding_data()
{
    QTest::addColumn<QString>("direction");
    QTest::addColumn<QSize>("size");
    QTest::addColumn<QRect>("red");
    QTest::addColumn<QRect>("green");

    QTest::newRow("vertical") << QStringLiteral("stitchVertical") << QSize(4, 6)
                              << QRect(0, 0, 4, 2) << QRect(1, 2, 2, 4);
    QTest::newRow("horizontal") << QStringLiteral("stitchHorizontal") << QSize(6, 4)
                                << QRect(0, 1, 4, 2) << QRect(4, 0, 2, 4);
}

void StitchDialogTest::composesInSelectionOrderWithTransparentPadding()
{
    QFETCH(QString, direction);
    QFETCH(QSize, size);
    QFETCH(QRect, red);
    QFETCH(QRect, green);

    QImage first = solidImage(QSize(4, 2), Qt::red);
    first.setDevicePixelRatio(2);
    StitchDialog dialog({first, solidImage(QSize(2, 4), Qt::green)});
    auto *option = dialog.findChild<QAbstractButton *>(direction);
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    QVERIFY(option && save);
    option->click();
    save->click();

    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const QImage &result = dialog.resultImage();
    QCOMPARE(result.size(), size);
    for (int y = 0; y < size.height(); ++y) {
        for (int x = 0; x < size.width(); ++x) {
            const QColor expected = red.contains(x, y) ? Qt::red
                : green.contains(x, y) ? Qt::green : Qt::transparent;
            QCOMPARE(result.pixelColor(x, y), expected);
        }
    }
}

void StitchDialogTest::swapsDraggedImagesInTheOutput_data()
{
    QTest::addColumn<QString>("direction");
    QTest::addColumn<QRect>("blueBounds");
    QTest::addColumn<QRect>("redBounds");

    QTest::newRow("vertical") << QStringLiteral("stitchVertical")
                              << QRect(10, 0, 60, 40) << QRect(0, 80, 80, 40);
    QTest::newRow("horizontal") << QStringLiteral("stitchHorizontal")
                                << QRect(0, 0, 60, 40) << QRect(140, 0, 80, 40);
}

void StitchDialogTest::swapsDraggedImagesInTheOutput()
{
    QFETCH(QString, direction);
    QFETCH(QRect, blueBounds);
    QFETCH(QRect, redBounds);

    StitchDialog dialog({solidImage(QSize(80, 40), Qt::red), solidImage(QSize(80, 40), Qt::green),
                         solidImage(QSize(60, 40), Qt::blue)});
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *option = dialog.findChild<QAbstractButton *>(direction);
    auto *preview = dialog.findChild<QWidget *>(QStringLiteral("stitchPreview"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    QVERIFY(option && preview && save);
    option->click();

    const QImage image = preview->grab().toImage();
    const QRect red = colorBounds(image, qRgb(255, 0, 0));
    const QRect blue = colorBounds(image, qRgb(0, 0, 255));
    QVERIFY(!red.isEmpty() && !blue.isEmpty());
    const QPoint from = (QPointF(red.center()) / image.devicePixelRatio()).toPoint();
    const QPoint to = (QPointF(blue.center()) / image.devicePixelRatio()).toPoint();

    QTest::mousePress(preview, Qt::LeftButton, {}, from);
    QTest::mouseMove(preview, to);
    QTest::mouseRelease(preview, Qt::LeftButton, {}, to);
    save->click();

    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(0, 0, 255)), blueBounds);
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(255, 0, 0)), redBounds);
}

void StitchDialogTest::matchesOriginalRatiosInCurrentOrder_data()
{
    QTest::addColumn<QString>("firstDirection");
    QTest::addColumn<QString>("matchedDirection");
    QTest::addColumn<QRect>("blue");
    QTest::addColumn<QRect>("green");
    QTest::addColumn<QRect>("red");

    QTest::newRow("horizontal") << QStringLiteral("stitchVertical") << QStringLiteral("stitchHorizontal")
                                << QRect(0, 0, 60, 30) << QRect(60, 0, 10, 30) << QRect(70, 0, 60, 30);
    QTest::newRow("vertical") << QStringLiteral("stitchHorizontal") << QStringLiteral("stitchVertical")
                              << QRect(0, 0, 30, 15) << QRect(0, 15, 30, 90) << QRect(0, 105, 30, 15);
}

void StitchDialogTest::matchesOriginalRatiosInCurrentOrder()
{
    QFETCH(QString, firstDirection);
    QFETCH(QString, matchedDirection);
    QFETCH(QRect, blue);
    QFETCH(QRect, green);
    QFETCH(QRect, red);

    StitchDialog dialog({solidImage(QSize(120, 60), Qt::red), solidImage(QSize(30, 90), Qt::green),
                         solidImage(QSize(60, 30), Qt::blue)});
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *match = dialog.findChild<QPushButton *>(QStringLiteral("stitchMatchSize"));
    auto *first = dialog.findChild<QAbstractButton *>(firstDirection);
    auto *second = dialog.findChild<QAbstractButton *>(matchedDirection);
    auto *preview = dialog.findChild<QWidget *>(QStringLiteral("stitchPreview"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    QVERIFY(match && match->isVisible() && match->isEnabled() && first && second && preview && save);
    QCOMPARE(match->text(), QStringLiteral("自动匹配大小"));

    first->click();
    const QImage original = preview->grab().toImage();
    const QRect previewRed = colorBounds(original, qRgb(255, 0, 0));
    const QRect previewBlue = colorBounds(original, qRgb(0, 0, 255));
    QVERIFY(!previewRed.isEmpty() && !previewBlue.isEmpty());
    const QPoint from = (QPointF(previewRed.center()) / original.devicePixelRatio()).toPoint();
    const QPoint to = (QPointF(previewBlue.center()) / original.devicePixelRatio()).toPoint();
    QTest::mousePress(preview, Qt::LeftButton, {}, from);
    QTest::mouseMove(preview, to);
    QTest::mouseRelease(preview, Qt::LeftButton, {}, to);

    match->click();
    second->click();
    match->click();
    save->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(dialog.resultImage().rect(), blue.united(green).united(red));
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(0, 0, 255)), blue);
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(0, 255, 0)), green);
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(255, 0, 0)), red);
}

void StitchDialogTest::matchesWithinSideLimit_data()
{
    QTest::addColumn<int>("originalHeight");
    QTest::addColumn<QSize>("matched");
    QTest::newRow("integer height") << 2 << QSize(17000, 1);
    QTest::newRow("one-pixel height") << 1 << QSize(32000, 1);
}

void StitchDialogTest::matchesWithinSideLimit()
{
    QFETCH(int, originalHeight);
    QFETCH(QSize, matched);
    const QSize originalSize(17000, originalHeight);
    StitchDialog dialog({solidImage(originalSize, Qt::red), solidImage(originalSize, Qt::blue)});
    auto *horizontal = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchHorizontal"));
    auto *match = dialog.findChild<QPushButton *>(QStringLiteral("stitchMatchSize"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    auto *error = dialog.findChild<QLabel *>(QStringLiteral("stitchError"));
    QVERIFY(horizontal && match && save && error);
    horizontal->click();
    QVERIFY(!save->isEnabled());
    match->click();
    QVERIFY(save->isEnabled() && error->text().isEmpty());
    save->click();
    QCOMPARE(dialog.resultImage().size(), matched);
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(255, 0, 0)), QRect(0, 0, matched.width() / 2, 1));
    QCOMPARE(colorBounds(dialog.resultImage(), qRgb(0, 0, 255)),
             QRect(matched.width() / 2, 0, matched.width() / 2, 1));
}

void StitchDialogTest::matchesWithinPixelLimit()
{
    struct AllocationLimitGuard {
        int original = QImageReader::allocationLimit();
        ~AllocationLimitGuard() { QImageReader::setAllocationLimit(original); }
    } restore;
    QImageReader::setAllocationLimit(1);

    StitchDialog dialog({solidImage(QSize(650, 420), Qt::red), solidImage(QSize(600, 480), Qt::green)});
    auto *horizontal = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchHorizontal"));
    auto *match = dialog.findChild<QPushButton *>(QStringLiteral("stitchMatchSize"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    QVERIFY(horizontal && match && save);
    horizontal->click();
    QVERIFY(!save->isEnabled());
    match->click();
    QVERIFY(save->isEnabled());
    save->click();

    const QImage &result = dialog.resultImage();
    QCOMPARE(result.size(), QSize(853, 305));
    QCOMPARE(colorBounds(result, qRgb(255, 0, 0)), QRect(0, 0, 472, 305));
    QCOMPARE(colorBounds(result, qRgb(0, 255, 0)), QRect(472, 0, 381, 305));
}

void StitchDialogTest::proportionallyResizesOnlyTheFocusedImage()
{
    StitchDialog dialog({solidImage(QSize(200, 100), Qt::red), solidImage(QSize(200, 100), Qt::green)});
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog));
    auto *preview = dialog.findChild<QWidget *>(QStringLiteral("stitchPreview"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    auto *vertical = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchVertical"));
    auto *dimensions = dialog.findChild<QLabel *>(QStringLiteral("stitchDimensions"));
    QVERIFY(preview && save && vertical && vertical->isChecked() && dimensions);

    const QImage baseline = preview->grab().toImage();
    const QRect red = colorBounds(baseline, qRgb(255, 0, 0));
    QVERIFY(red.width() > 100 && red.height() > 50);
    const qreal dpr = baseline.devicePixelRatio();
    const QPoint imageCenter = (QPointF(red.center()) / dpr).toPoint();
    QTest::mouseClick(preview, Qt::LeftButton, {}, imageCenter);
    QVERIFY(preview->grab().toImage() != baseline);
    QTest::mouseClick(preview, Qt::LeftButton, {}, QPoint(6, 6));
    QCOMPARE(preview->grab().toImage(), baseline);
    QTest::mouseClick(preview, Qt::LeftButton, {}, imageCenter);
    QTest::mouseClick(dimensions, Qt::LeftButton);
    QCOMPARE(preview->grab().toImage(), baseline);
    QTest::mouseClick(preview, Qt::LeftButton, {}, imageCenter);

    const QPoint corner = (QPointF(red.bottomRight()) / dpr).toPoint() + QPoint(13, 5);
    const QPoint movement = (QPointF(red.width(), red.height()) / (2 * dpr)).toPoint();
    QTest::mousePress(preview, Qt::LeftButton, {}, corner);
    QTest::mouseMove(preview, corner + movement / 2);
    QTest::mouseMove(preview, corner + movement);
    QTest::mouseRelease(preview, Qt::LeftButton, {}, corner + movement);
    save->click();

    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    const QImage &result = dialog.resultImage();
    const QRect enlarged = colorBounds(result, qRgb(255, 0, 0));
    QVERIFY(qAbs(enlarged.width() - 300) <= 2);
    QVERIFY(qAbs(enlarged.width() - 2 * enlarged.height()) <= 1);
    QCOMPARE(colorBounds(result, qRgb(0, 255, 0)),
             QRect((enlarged.width() - 200) / 2, enlarged.height(), 200, 100));
}

void StitchDialogTest::oversizedLayoutCanBeCorrected()
{
    const QImage image = solidImage(QSize(17000, 2), Qt::red);
    StitchDialog dialog({image, image});
    auto *horizontal = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchHorizontal"));
    auto *vertical = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchVertical"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    auto *error = dialog.findChild<QLabel *>(QStringLiteral("stitchError"));
    QVERIFY(horizontal && vertical && save && error);

    horizontal->click();
    QVERIFY(!save->isEnabled());
    QVERIFY(!error->text().isEmpty());
    dialog.accept();
    QCOMPARE(dialog.result(), int(QDialog::Rejected));
    QVERIFY(dialog.resultImage().isNull());

    vertical->click();
    QVERIFY(save->isEnabled());
    QVERIFY(error->text().isEmpty());
    save->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));
    QCOMPARE(dialog.resultImage().size(), QSize(17000, 4));
}

void StitchDialogTest::missingInputCannotBeSaved()
{
    StitchDialog dialog({QImage(), solidImage(QSize(4, 2), Qt::red)});
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    QVERIFY(save && !save->isEnabled());
    dialog.accept();
    QCOMPARE(dialog.result(), int(QDialog::Rejected));
    QVERIFY(dialog.resultImage().isNull());
}

void StitchDialogTest::keepsSavedImageWithinHistoryReaderLimit()
{
    struct AllocationLimitGuard {
        int original = QImageReader::allocationLimit();
        ~AllocationLimitGuard() { QImageReader::setAllocationLimit(original); }
    } restore;
    QImageReader::setAllocationLimit(1);

    StitchDialog dialog({solidImage(QSize(700, 100), Qt::red), solidImage(QSize(300, 270), Qt::green)});
    auto *horizontal = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchHorizontal"));
    auto *vertical = dialog.findChild<QAbstractButton *>(QStringLiteral("stitchVertical"));
    auto *save = dialog.findChild<QPushButton *>(QStringLiteral("stitchSave"));
    QVERIFY(horizontal && vertical && save);
    horizontal->click();
    QVERIFY(!save->isEnabled());
    vertical->click();
    QVERIFY(save->isEnabled());
    save->click();
    QCOMPARE(dialog.result(), int(QDialog::Accepted));

    QBuffer png;
    QVERIFY(png.open(QIODevice::ReadWrite));
    QVERIFY(dialog.resultImage().save(&png, "PNG"));
    QVERIFY(png.seek(0));
    QCOMPARE(QImageReader(&png, "png").read().size(), QSize(700, 370));
}

QTEST_MAIN(StitchDialogTest)
#include "stitch_dialog_test.moc"
