#include "history/capture_history.h"
#include "output/png_files.h"

#include <QDateTime>
#include <QDir>
#include <QTemporaryDir>
#include <QtTest>

class CaptureHistoryTest : public QObject
{
    Q_OBJECT

private slots:
    void reloadsOriginalPixelsNewestFirst();
    void ignoresFailedWrites();
    void namesNewScreenshotsWithoutReusingAnExistingPath();
    void exportsSeveralFilesWithoutOverwritingExistingPngs();
    void removesHistoryFiles();
};

void CaptureHistoryTest::reloadsOriginalPixelsNewestFirst()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString directory = temporary.filePath(QStringLiteral("history"));
    QImage older(30, 12, QImage::Format_RGB32);
    older.fill(Qt::green);
    QImage newer(16, 24, QImage::Format_RGB32);
    newer.fill(Qt::blue);
    newer.setPixelColor(15, 23, Qt::red);
    {
        CaptureHistory history(directory);
        QVERIFY(history.store(older).isValid());
        const auto storedAt = QDateTime::currentMSecsSinceEpoch();
        QTRY_VERIFY(QDateTime::currentMSecsSinceEpoch() > storedAt);
        QCOMPARE(history.store(newer).row(), 0);
        QCOMPARE(history.rowCount(), 2);
    }
    const CaptureHistory reloaded(directory);
    QCOMPARE(reloaded.rowCount(), 2);
    const auto latest = reloaded.index(0, 0);
    const auto restored = reloaded.image(latest);
    QCOMPARE(restored.size(), newer.size());
    QCOMPARE(restored.pixelColor(15, 23), QColor(Qt::red));
    QCOMPARE(reloaded.image(reloaded.index(1, 0)).pixelColor(0, 0), QColor(Qt::green));
    QVERIFY(!reloaded.data(latest, Qt::DecorationRole).value<QIcon>().isNull());
}

void CaptureHistoryTest::ignoresFailedWrites()
{
    CaptureHistory history{QString()};
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);

    QVERIFY(!history.store(image).isValid());
    QCOMPARE(history.rowCount(), 0);
}

void CaptureHistoryTest::namesNewScreenshotsWithoutReusingAnExistingPath()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(history.store(image).isValid());
    QVERIFY(history.store(image).isValid());

    const auto files = QDir(directory.path()).entryList({QStringLiteral("*.png")}, QDir::Files, QDir::Name);
    const auto prefix = QStringLiteral("JieJu-%1-").arg(QDate::currentDate().toString(QStringLiteral("yyyyMMdd")));
    QCOMPARE(files, QStringList({prefix + QStringLiteral("001.png"), prefix + QStringLiteral("002.png")}));
}

void CaptureHistoryTest::exportsSeveralFilesWithoutOverwritingExistingPngs()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    CaptureHistory history(root.filePath(QStringLiteral("history")));
    QImage red(12, 8, QImage::Format_RGB32);
    red.fill(Qt::red);
    QImage blue(red.size(), red.format());
    blue.fill(Qt::blue);
    const QFileInfo first = history.file(history.store(red));
    const QFileInfo second = history.file(history.store(blue));
    QVERIFY(first.isFile() && second.isFile());

    const QDir output(root.filePath(QStringLiteral("output")));
    QVERIFY(QDir().mkpath(output.absolutePath()));
    const QString occupied = output.filePath(first.fileName());
    QVERIFY(blue.save(occupied, "PNG"));
    const QString exportedFirst = PngFiles::copyNew(output, first);
    const QString exportedSecond = PngFiles::copyNew(output, second);
    QVERIFY(!exportedFirst.isEmpty() && !exportedSecond.isEmpty());
    QVERIFY(exportedFirst != occupied && exportedFirst != exportedSecond);
    QCOMPARE(QImage(occupied).pixelColor(0, 0), QColor(Qt::blue));
    QCOMPARE(QImage(exportedFirst).pixelColor(0, 0), QColor(Qt::red));
    QCOMPARE(QImage(exportedSecond).pixelColor(0, 0), QColor(Qt::blue));
}

void CaptureHistoryTest::removesHistoryFiles()
{
    QTemporaryDir temporary;
    QVERIFY(temporary.isValid());
    const QString directory = temporary.filePath(QStringLiteral("history"));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    const QString exportPath = temporary.filePath(QStringLiteral("export.png"));
    QVERIFY(image.save(exportPath));

    CaptureHistory history(directory);
    QVERIFY(history.store(image).isValid());
    QVERIFY(history.store(image).isValid());
    QVERIFY(history.store(image).isValid());
    QVERIFY(history.removeRow(1));
    QCOMPARE(history.rowCount(), 2);
    QCOMPARE(CaptureHistory(directory).rowCount(), 2);

    QVERIFY(history.removeRows(0, history.rowCount()));
    QCOMPARE(history.rowCount(), 0);
    QVERIFY(QDir(directory).entryList({QStringLiteral("*.png")}, QDir::Files).isEmpty());
    QVERIFY(QFileInfo::exists(exportPath));
}

QTEST_MAIN(CaptureHistoryTest)
#include "capture_history_test.moc"
