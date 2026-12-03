#include "update/update_release.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

namespace {
const QByteArray installer("verified installer bytes");
const QByteArray checksum = QCryptographicHash::hash(installer, QCryptographicHash::Sha256);

QByteArray releaseJson(const QString &tag, const QString &url, const QString &digest,
                       bool prerelease = false)
{
    return QJsonDocument(QJsonObject{
        {"draft", false}, {"prerelease", prerelease}, {"tag_name", tag},
        {"assets", QJsonArray{QJsonObject{
            {"name", "Jieju-Windows-x64-Setup.exe"}, {"state", "uploaded"},
            {"browser_download_url", url}, {"digest", digest}, {"size", installer.size()}
        }}}
    }).toJson();
}

QString downloadUrl(const QString &tag)
{
    return QStringLiteral("https://github.com/CHECKLEE1998/jieju/releases/download/%1/Jieju-Windows-x64-Setup.exe").arg(tag);
}

const QString sha256 = QStringLiteral("sha256:") + QString::fromLatin1(checksum.toHex());
}

class UpdateReleaseTest final : public QObject
{
    Q_OBJECT

private slots:
    void comparesVersionsNumerically();
    void rejectsUntrustedOrIncompleteReleases();
    void commitsOnlyVerifiedBytes();
};

void UpdateReleaseTest::comparesVersionsNumerically()
{
    const QString tag = QStringLiteral("v0.11.0");
    const auto json = releaseJson(tag, downloadUrl(tag), sha256);
    const auto update = readUpdateRelease(json, QVersionNumber(0, 9, 12));
    QCOMPARE(update.result, UpdateRelease::Result::Available);
    QCOMPARE(update.version, QVersionNumber(0, 11, 0));
    QCOMPARE(update.sha256, checksum);
    QCOMPARE(readUpdateRelease(json, QVersionNumber(0, 11, 0)).result, UpdateRelease::Result::Current);
    QCOMPARE(readUpdateRelease(json, QVersionNumber(0, 11, 1)).result, UpdateRelease::Result::Current);
}

void UpdateReleaseTest::rejectsUntrustedOrIncompleteReleases()
{
    const QString tag = QStringLiteral("v0.11.0");
    const QVersionNumber installed(0, 10, 1);
    QVERIFY(readUpdateRelease(releaseJson(tag, "https://example.org/setup.exe", sha256), installed).result
            == UpdateRelease::Result::Invalid);
    QVERIFY(readUpdateRelease(releaseJson(tag, downloadUrl(tag), {}, false), installed).result
            == UpdateRelease::Result::Invalid);
    QVERIFY(readUpdateRelease(releaseJson(tag, downloadUrl(tag), sha256, true), installed).result
            == UpdateRelease::Result::Invalid);
    QVERIFY(readUpdateRelease(releaseJson("v0.11.0-beta", downloadUrl("v0.11.0-beta"), sha256), installed).result
            == UpdateRelease::Result::Invalid);
}

void UpdateReleaseTest::commitsOnlyVerifiedBytes()
{
    QTemporaryDir temp;
    QVERIFY(temp.isValid());
    const QString path = temp.filePath(QStringLiteral("setup.exe"));
    UpdateRelease release;
    release.sha256 = checksum;
    release.size = installer.size();

    {
        UpdateDownload corrupt(path, release);
        QVERIFY(corrupt.open());
        QVERIFY(corrupt.write(QByteArray(installer.size(), 'x')));
        QVERIFY(!corrupt.commit());
    }
    QVERIFY(!QFile::exists(path));
    {
        UpdateDownload incomplete(path, release);
        QVERIFY(incomplete.open());
        QVERIFY(incomplete.write(installer.first(5)));
        QVERIFY(!incomplete.write(installer));
        QVERIFY(!incomplete.commit());
    }
    QVERIFY(!QFile::exists(path));
    UpdateDownload good(path, release);
    QVERIFY(good.open());
    QVERIFY(good.write(installer.first(5)));
    QVERIFY(good.write(installer.sliced(5)));
    QCOMPARE(good.bytesWritten(), qint64(installer.size()));
    QVERIFY(good.commit());
    QVERIFY(verifyUpdateInstaller(path, release));

    QFile tampered(path);
    QVERIFY(tampered.open(QIODevice::ReadWrite));
    QCOMPARE(tampered.write("X", 1), qint64(1));
    tampered.close();
    QVERIFY(!verifyUpdateInstaller(path, release));
}

QTEST_GUILESS_MAIN(UpdateReleaseTest)
#include "update_release_test.moc"
