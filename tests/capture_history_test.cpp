#include "history/capture_history.h"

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
