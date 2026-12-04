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
