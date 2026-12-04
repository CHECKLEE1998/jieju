#include "history/capture_history.h"
#include "output/png_files.h"

#include <QAbstractItemModelTester>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
    void persistsGroupsAndOrderWithoutMovingPngs();
    void managesGroupsWithoutChangingImageFiles();
    void groupManagementRollsBackWhenMetadataCannotBeSaved();
    void keepsHistoryWhenMetadataCannotBeSaved();
    void reservesAllGroupNameAndKeepsLegacyGroup();
    void reordersAcrossGroupsWithoutChangingMembership();
    void limitsNewAndRenamedGroupNames();
    void keepsPreviouslySavedLongGroups();
    void batchMovesInSourceOrderAndRollsBackOnFailure();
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

void CaptureHistoryTest::persistsGroupsAndOrderWithoutMovingPngs()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage screenshot(8, 8, QImage::Format_RGB32);
    screenshot.fill(Qt::red);
    const QString oldPath = directory.filePath(QStringLiteral("legacy.png"));
    QVERIFY(screenshot.save(oldPath));

    QString firstName;
    QString secondName;
    {
        CaptureHistory history(directory.path());
        const auto legacy = history.index(0, 0);
        QCOMPARE(history.file(legacy).absoluteFilePath(), oldPath);
        QVERIFY(history.group(legacy).isEmpty());

        QVERIFY(history.createGroup(QStringLiteral("工作")));
        QVERIFY(history.createGroup(QStringLiteral("个人")));
        QVERIFY(!history.createGroup(QStringLiteral(" 工作 ")));
        QVERIFY(!history.createGroup(QStringLiteral("  ")));
        QCOMPARE(history.groups(), QStringList({QStringLiteral("工作"), QStringLiteral("个人")}));

        firstName = history.file(history.store(screenshot)).fileName();
        secondName = history.file(history.store(screenshot)).fileName();
        QVERIFY(!firstName.isEmpty() && !secondName.isEmpty());

        QVERIFY(history.moveEntry(history.index(1, 0), QStringLiteral("工作")));
        QVERIFY(history.moveEntry(history.index(0, 0), QStringLiteral("工作"), history.index(2, 0)));
        QVERIFY(history.moveEntry(history.index(2, 0), QStringLiteral("工作"), history.index(1, 0)));
        QVERIFY(history.moveEntry(history.index(0, 0), QStringLiteral("个人")));
        QVERIFY(!history.moveEntry(history.index(0, 0), QStringLiteral("缺失")));
    }

    CaptureHistory reloaded(directory.path());
    QCOMPARE(reloaded.groups(), QStringList({QStringLiteral("工作"), QStringLiteral("个人")}));
    const auto first = reloaded.index(0, 0);
    const auto second = reloaded.index(1, 0);
    const auto legacy = reloaded.index(2, 0);
    QCOMPARE(reloaded.file(first).fileName(), firstName);
    QCOMPARE(reloaded.file(second).fileName(), secondName);
    QCOMPARE(reloaded.group(first), QStringLiteral("工作"));
    QCOMPARE(reloaded.group(second), QStringLiteral("工作"));
    QCOMPARE(reloaded.group(legacy), QStringLiteral("个人"));
    QVERIFY(QFileInfo::exists(oldPath));

    const auto newest = reloaded.store(screenshot);
    QCOMPARE(newest.row(), 0);
    QVERIFY(reloaded.group(newest).isEmpty());
    QVERIFY(reloaded.moveEntry(newest, QStringLiteral("个人")));
    QVERIFY(reloaded.removeRow(reloaded.rowCount() - 1));

    const auto replacement = reloaded.store(screenshot);
    const auto replacementName = reloaded.file(replacement).fileName();
    CaptureHistory verifyReplacement(directory.path());
    const auto replacementRestored = verifyReplacement.index(0, 0);
    QCOMPARE(verifyReplacement.file(replacementRestored).fileName(), replacementName);
    QVERIFY(verifyReplacement.group(replacementRestored).isEmpty());
}

void CaptureHistoryTest::managesGroupsWithoutChangingImageFiles()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::red);
    const QString team = QStringLiteral("Team");
    const QString archive = QStringLiteral("Archive");
    const QString notes = QStringLiteral("Notes");
    const QString review = QStringLiteral("Review");
    QString reviewFile;
    QString archiveFile;
    {
        CaptureHistory history(directory.path());
        QVERIFY(history.createGroup(team));
        QVERIFY(history.createGroup(archive));
        QVERIFY(history.createGroup(notes));
        const auto first = history.store(image);
        reviewFile = history.file(first).absoluteFilePath();
        QVERIFY(!reviewFile.isEmpty());
        QVERIFY(history.moveEntry(first, team));
        const auto second = history.store(image);
        archiveFile = history.file(second).absoluteFilePath();
        QVERIFY(!archiveFile.isEmpty());
        QVERIFY(history.moveEntry(second, archive));

        QVERIFY(!history.renameGroup(team, QStringLiteral(" archive ")));
        QVERIFY(!history.renameGroup(team, QStringLiteral("   ")));
        QVERIFY(!history.renameGroup(team, QStringLiteral("未分组")));
        QVERIFY(!history.renameGroup({}, review));
        QVERIFY(history.renameGroup(team, QStringLiteral(" team ")));
        QVERIFY(history.renameGroup(QStringLiteral("team"), review));
        QVERIFY(!history.moveGroup({}, 0));
        QVERIFY(!history.moveGroup(notes, -1));
        QVERIFY(!history.moveGroup(notes, 3));
        QVERIFY(history.moveGroup(notes, 0));
        QVERIFY(history.moveGroup(archive, 1));
        QCOMPARE(history.groups(), QStringList({notes, archive, review}));
        QCOMPARE(history.group(history.index(0, 0)), review);
        QCOMPARE(history.group(history.index(1, 0)), archive);
    }
    {
        CaptureHistory reloaded(directory.path());
        QCOMPARE(reloaded.groups(), QStringList({notes, archive, review}));
        QCOMPARE(reloaded.group(reloaded.index(0, 0)), review);
        QCOMPARE(reloaded.group(reloaded.index(1, 0)), archive);
        QVERIFY(!reloaded.removeGroup({}));
        QVERIFY(reloaded.removeGroup(review));
        QCOMPARE(reloaded.rowCount(), 2);
        QVERIFY(reloaded.group(reloaded.index(0, 0)).isEmpty());
        QCOMPARE(reloaded.group(reloaded.index(1, 0)), archive);
    }
    const CaptureHistory reloaded(directory.path());
    QCOMPARE(reloaded.groups(), QStringList({notes, archive}));
    QCOMPARE(reloaded.file(reloaded.index(0, 0)).absoluteFilePath(), reviewFile);
    QCOMPARE(reloaded.file(reloaded.index(1, 0)).absoluteFilePath(), archiveFile);
    QVERIFY(reloaded.group(reloaded.index(0, 0)).isEmpty());
    QCOMPARE(reloaded.group(reloaded.index(1, 0)), archive);
    QCOMPARE(QImage(reviewFile).convertToFormat(image.format()), image);
    QCOMPARE(QImage(archiveFile).convertToFormat(image.format()), image);
}

void CaptureHistoryTest::groupManagementRollsBackWhenMetadataCannotBeSaved()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    const QString team = QStringLiteral("Team");
    const QString notes = QStringLiteral("Notes");
    QVERIFY(history.createGroup(team));
    QVERIFY(history.createGroup(notes));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::green);
    const auto entry = history.store(image);
    const QString path = history.file(entry).absoluteFilePath();
    QVERIFY(!path.isEmpty());
    QVERIFY(history.moveEntry(entry, team));
    const QString metadata = directory.filePath(QStringLiteral(".jieju-history.json"));
    QVERIFY(QFile::remove(metadata));
    QVERIFY(QDir().mkdir(metadata));

    QSignalSpy groupsChanged(&history, &CaptureHistory::groupsChanged);
    QVERIFY(!history.renameGroup(team, QStringLiteral("Review")));
    QVERIFY(!history.removeGroup(team));
    QVERIFY(!history.moveGroup(team, 1));
    QCOMPARE(groupsChanged.count(), 0);
    QCOMPARE(history.groups(), QStringList({team, notes}));
    QCOMPARE(history.group(history.index(0, 0)), team);
    QVERIFY(QFileInfo::exists(path));
}

void CaptureHistoryTest::keepsHistoryWhenMetadataCannotBeSaved()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QImage screenshot(8, 8, QImage::Format_RGB32);
    screenshot.fill(Qt::blue);
    CaptureHistory history(directory.path());
    const QString firstName = history.file(history.store(screenshot)).fileName();
    const QString secondName = history.file(history.store(screenshot)).fileName();
    const auto metadata = directory.filePath(QStringLiteral(".jieju-history.json"));
    QVERIFY(QDir().mkdir(metadata));

    QVERIFY(!history.createGroup(QStringLiteral("工作")));
    QVERIFY(history.groups().isEmpty());
    QSignalSpy placementChanged(&history, &CaptureHistory::entryPlacementChanged);
    QVERIFY(!history.moveEntry(history.index(1, 0), {}, history.index(0, 0)));
    QVERIFY(!history.reorderEntry(history.index(1, 0), history.index(0, 0)));
    QCOMPARE(placementChanged.count(), 0);
    QCOMPARE(history.file(history.index(0, 0)).fileName(), secondName);
    QCOMPARE(history.file(history.index(1, 0)).fileName(), firstName);
}

void CaptureHistoryTest::reservesAllGroupNameAndKeepsLegacyGroup()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString all = CaptureHistory::allGroupsLabel();
    QCOMPARE(all, QStringLiteral("全部"));
    QString fileName;
    {
        CaptureHistory history(directory.path());
        QVERIFY(!history.createGroup(all));
        QVERIFY(history.createGroup(QStringLiteral("工作")));
        QVERIFY(!history.renameGroup(QStringLiteral("工作"), all));

        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::green);
        fileName = history.file(history.store(image)).fileName();
        QVERIFY(!fileName.isEmpty());
    }

    const QJsonObject assignedFile{{QStringLiteral("file"), fileName}, {QStringLiteral("group"), all}};
    const QJsonObject legacyLayout{{QStringLiteral("groups"), QJsonArray{all}},
                                   {QStringLiteral("order"), QJsonArray{assignedFile}}};
    QFile metadata(directory.filePath(QStringLiteral(".jieju-history.json")));
    QVERIFY(metadata.open(QIODevice::WriteOnly));
    const QByteArray bytes = QJsonDocument(legacyLayout).toJson();
    QCOMPARE(metadata.write(bytes), bytes.size());
    metadata.close();

    CaptureHistory reloaded(directory.path());
    QCOMPARE(reloaded.groups(), QStringList{all});
    QCOMPARE(reloaded.group(reloaded.index(0, 0)), all);
    QSignalSpy changes(&reloaded, &CaptureHistory::groupsChanged);
    QVERIFY(reloaded.renameGroup(all, all));
    QCOMPARE(changes.count(), 0);
    QVERIFY(reloaded.renameGroup(all, QStringLiteral("旧分组")));
    QCOMPARE(reloaded.groups(), QStringList{QStringLiteral("旧分组")});
    QCOMPARE(reloaded.group(reloaded.index(0, 0)), QStringLiteral("旧分组"));
}

void CaptureHistoryTest::reordersAcrossGroupsWithoutChangingMembership()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString work = QStringLiteral("工作");
    const QString personal = QStringLiteral("个人");
    QImage screenshot(8, 8, QImage::Format_RGB32);
    screenshot.fill(Qt::blue);

    CaptureHistory history(directory.path());
    QVERIFY(history.createGroup(work));
    QVERIFY(history.createGroup(personal));
    const QPersistentModelIndex ungrouped = history.store(screenshot);
    const QPersistentModelIndex atWork = history.store(screenshot);
    QVERIFY(history.moveEntry(atWork, work));
    const QPersistentModelIndex forPersonal = history.store(screenshot);
    QVERIFY(history.moveEntry(forPersonal, personal));

    const auto ungroupedFile = history.file(ungrouped);
    const auto workFile = history.file(atWork);
    const auto personalFile = history.file(forPersonal);
    QVERIFY(ungroupedFile.isFile() && workFile.isFile() && personalFile.isFile());
    QCOMPARE(ungrouped.row(), 0);
    QCOMPARE(atWork.row(), 1);
    QCOMPARE(forPersonal.row(), 2);

    QSignalSpy placementChanged(&history, &CaptureHistory::entryPlacementChanged);
    QVERIFY(!history.moveEntry(atWork, work, ungrouped));
    QVERIFY(history.reorderEntry(atWork, atWork));
    QVERIFY(history.reorderEntry(atWork, forPersonal));
    QVERIFY(history.reorderEntry(forPersonal));
    QVERIFY(!history.reorderEntry({}, forPersonal));
    const CaptureHistory other(directory.path());
    QVERIFY(!history.reorderEntry(atWork, other.index(0, 0)));
    QCOMPARE(placementChanged.count(), 0);

    QVERIFY(history.reorderEntry(forPersonal, ungrouped));
    QCOMPARE(forPersonal.row(), 0);
    QCOMPARE(history.group(forPersonal), personal);
    QVERIFY(history.reorderEntry(ungrouped));
    QCOMPARE(ungrouped.row(), 2);
    QCOMPARE(history.group(atWork), work);
    QCOMPARE(history.group(ungrouped), QString());
    QCOMPARE(placementChanged.count(), 2);

    const CaptureHistory restored(directory.path());
    QCOMPARE(restored.file(restored.index(0, 0)), personalFile);
    QCOMPARE(restored.file(restored.index(1, 0)), workFile);
    QCOMPARE(restored.file(restored.index(2, 0)), ungroupedFile);
    QCOMPARE(restored.group(restored.index(0, 0)), personal);
    QCOMPARE(restored.group(restored.index(1, 0)), work);
    QVERIFY(restored.group(restored.index(2, 0)).isEmpty());
}

void CaptureHistoryTest::limitsNewAndRenamedGroupNames()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    const QString maximum = QStringLiteral("甲乙丙丁戊己庚辛");
    const QString tooLong = maximum + QStringLiteral("壬");
    QVERIFY(!history.createGroup(tooLong));
    QVERIFY(history.createGroup(maximum));
    QVERIFY(!history.renameGroup(maximum, tooLong));
    QVERIFY(history.renameGroup(maximum, QStringLiteral("1234567\U0001F4F7")));
}

void CaptureHistoryTest::keepsPreviouslySavedLongGroups()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString longGroup = QStringLiteral("之前保存的一个很长的分组");
    QString imageName;
    QString timestamp;
    {
        CaptureHistory history(directory.path());
        QImage image(8, 8, QImage::Format_RGB32);
        image.fill(Qt::darkGreen);
        const auto row = history.store(image);
        QVERIFY(row.isValid());
        imageName = history.file(row).fileName();
        timestamp = row.data().toString();
    }

    QFile file(directory.filePath(QStringLiteral(".jieju-history.json")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    const QJsonObject oldEntry{{QStringLiteral("file"), imageName}, {QStringLiteral("group"), longGroup}};
    const QJsonObject oldLayout{{QStringLiteral("groups"), QJsonArray{longGroup}},
                                {QStringLiteral("order"), QJsonArray{oldEntry}}};
    const auto contents = QJsonDocument(oldLayout).toJson();
    QCOMPARE(file.write(contents), contents.size());
    file.close();

    CaptureHistory restored(directory.path());
    const auto row = restored.index(0, 0);
    QCOMPARE(restored.groups(), QStringList{longGroup});
    QCOMPARE(row.data(CaptureHistory::GroupLabelRole).toString(), longGroup);
    QCOMPARE(row.data().toString(), timestamp);
    QVERIFY(restored.renameGroup(longGroup, longGroup));
    QVERIFY(restored.renameGroup(longGroup, QStringLiteral("旧分组")));
    QCOMPARE(row.data(CaptureHistory::GroupLabelRole).toString(), QStringLiteral("旧分组"));
    QCOMPARE(restored.file(row).fileName(), imageName);
}

void CaptureHistoryTest::batchMovesInSourceOrderAndRollsBackOnFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    CaptureHistory history(directory.path());
    QAbstractItemModelTester tester(&history, QAbstractItemModelTester::FailureReportingMode::QtTest);
    const QString project = QStringLiteral("项目");
    QVERIFY(history.createGroup(project));
    QImage image(8, 8, QImage::Format_RGB32);
    image.fill(Qt::blue);
    for (int n = 0; n < 5; ++n) {
        QVERIFY(history.store(image).isValid());
    }

    const QPersistentModelIndex first = history.index(0, 0);
    const QPersistentModelIndex second = history.index(1, 0);
    const QPersistentModelIndex third = history.index(2, 0);
    const QPersistentModelIndex fourth = history.index(3, 0);
    const QPersistentModelIndex last = history.index(4, 0);
    const auto firstFile = history.file(first);
    const auto thirdFile = history.file(third);
    QCOMPARE(first.data(CaptureHistory::GroupLabelRole).toString(), CaptureHistory::defaultGroupLabel());
    QVERIFY(history.moveEntry(last, project));
    QVERIFY(history.setData(first, QStringLiteral("截图名称"), Qt::EditRole));

    QSignalSpy updates(&history, &CaptureHistory::entryPlacementChanged);
    QVERIFY(!history.moveEntries({third, first, {}}, project));
    QVERIFY(!history.moveEntries({third, first}, CaptureHistory::allGroupsLabel()));
    QCOMPARE(updates.count(), 0);
    QVERIFY(history.moveEntries({third, first}, project));
    QCOMPARE(updates.count(), 1);
    QCOMPARE(second.row(), 0);
    QCOMPARE(fourth.row(), 1);
    QCOMPARE(last.row(), 2);
    QCOMPARE(first.row(), 3);
    QCOMPARE(third.row(), 4);
    QCOMPARE(history.file(first), firstFile);
    QCOMPARE(history.file(third), thirdFile);
    QCOMPARE(first.data(CaptureHistory::GroupLabelRole).toString(), project);
    QCOMPARE(third.data(CaptureHistory::GroupLabelRole).toString(), project);

    const CaptureHistory reloaded(directory.path());
    QCOMPARE(reloaded.file(reloaded.index(3, 0)), firstFile);
    QCOMPARE(reloaded.file(reloaded.index(4, 0)), thirdFile);
    QCOMPARE(reloaded.index(3, 0).data().toString(), QStringLiteral("截图名称"));
    QCOMPARE(reloaded.index(4, 0).data(CaptureHistory::GroupLabelRole).toString(), project);

    const auto metadata = directory.filePath(QStringLiteral(".jieju-history.json"));
    QVERIFY(QFile::remove(metadata));
    QVERIFY(QDir().mkdir(metadata));
    QVERIFY(!history.moveEntries({first, third}, {}));
    QVERIFY(!history.setData(first, QStringLiteral("无法保存"), Qt::EditRole));
    QCOMPARE(updates.count(), 1);
    QCOMPARE(first.row(), 3);
    QCOMPARE(third.row(), 4);
    QCOMPARE(history.group(first), project);
    QCOMPARE(history.group(third), project);
    QCOMPARE(first.data().toString(), QStringLiteral("截图名称"));
    QVERIFY(firstFile.exists());
    QVERIFY(thirdFile.exists());
}

QTEST_MAIN(CaptureHistoryTest)
#include "capture_history_test.moc"
