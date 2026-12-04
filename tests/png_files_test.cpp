#include "output/png_files.h"

#include <QDate>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class PngFilesTest final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        QVERIFY(m_temporary.isValid());
        QCoreApplication::setOrganizationName(QStringLiteral("JiejuPngFilesTest"));
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_temporary.path());
    }

    void usesConfiguredPrefixAndKeepsIncrementing()
    {
        QCOMPARE(PngFiles::filenamePrefix(), QStringLiteral("JieJu"));
        const QString prefix = QStringLiteral("项目[甲]%1");
        QVERIFY(PngFiles::saveFilenamePrefix(prefix).isEmpty());
        QCOMPARE(PngFiles::filenamePrefix(), prefix);
        const QDir directory(m_temporary.filePath(QStringLiteral("captures")));
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::blue);
        const QString dated = prefix + QLatin1Char('-') + QDate::currentDate().toString(QStringLiteral("yyyyMMdd"));

        const QString first = PngFiles::saveNew(directory, image);
        const QString second = PngFiles::saveNew(directory, image);
        QCOMPARE(QFileInfo(first).fileName(), dated + QStringLiteral("-001.png"));
        QCOMPARE(QFileInfo(second).fileName(), dated + QStringLiteral("-002.png"));
        QVERIFY(QFileInfo::exists(first));
        QVERIFY(QFileInfo::exists(second));
    }

    void retainsEarlierNamesWhenExporting()
    {
        const QDir from(m_temporary.filePath(QStringLiteral("original")));
        const QDir to(m_temporary.filePath(QStringLiteral("exported")));
        QVERIFY(PngFiles::saveFilenamePrefix(QStringLiteral("旧项目")).isEmpty());
        QImage image(16, 12, QImage::Format_RGB32);
        image.fill(Qt::green);
        const QFileInfo source(PngFiles::saveNew(from, image));
        QVERIFY(source.exists());
        QVERIFY(PngFiles::isGeneratedName(source.fileName()));
        QVERIFY(PngFiles::saveFilenamePrefix(QStringLiteral("新项目")).isEmpty());

        const QString first = PngFiles::copyNew(to, source);
        const QString second = PngFiles::copyNew(to, source);
        QCOMPARE(QFileInfo(first).fileName(), source.fileName());
        QVERIFY(QFileInfo(second).fileName().startsWith(QStringLiteral("旧项目-")));
        QVERIFY(QFileInfo(second).fileName().endsWith(QStringLiteral("-002.png")));
        QVERIFY(!PngFiles::isGeneratedName(QStringLiteral("other.png")));
    }

    void keepsValidPreferenceOnErrorAndRestoresDefault()
    {
        QVERIFY(PngFiles::saveFilenamePrefix(QStringLiteral("  截图记录  ")).isEmpty());
        QCOMPARE(PngFiles::filenamePrefix(), QStringLiteral("截图记录"));
        QVERIFY(!PngFiles::saveFilenamePrefix(QStringLiteral("../外部目录")).isEmpty());
        QVERIFY(!PngFiles::saveFilenamePrefix(QStringLiteral("文件*")).isEmpty());
        QVERIFY(!PngFiles::saveFilenamePrefix(QStringLiteral("NUL.txt")).isEmpty());
        QVERIFY(!PngFiles::saveFilenamePrefix(QString(255, u'字')).isEmpty());
        QCOMPARE(PngFiles::filenamePrefix(), QStringLiteral("截图记录"));
        QVERIFY(PngFiles::saveFilenamePrefix(QString()).isEmpty());
        QCOMPARE(PngFiles::filenamePrefix(), QStringLiteral("JieJu"));
    }

private:
    QTemporaryDir m_temporary;
};

QTEST_GUILESS_MAIN(PngFilesTest)
#include "png_files_test.moc"
