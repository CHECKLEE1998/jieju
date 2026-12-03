#include "update/app_updater.h"
#include "update/update_release.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QScopeGuard>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

namespace {
const QByteArray installer("verified installer bytes");
const QByteArray checksum = QCryptographicHash::hash(installer, QCryptographicHash::Sha256);
const QString releaseNotes = QStringLiteral("完善设置。\n修复重新启动。");

QByteArray releaseJson(const QString &tag, const QString &url, const QString &digest,
                       bool prerelease = false)
{
    return QJsonDocument(QJsonObject{
        {"draft", false}, {"prerelease", prerelease}, {"tag_name", tag}, {"body", releaseNotes},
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

void rejectProxyRequests(QTcpServer &server)
{
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&server] {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket] {
            socket->readAll();
            socket->write("HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
            socket->disconnectFromHost();
        });
    });
}
}

class UpdateReleaseTest final : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void init();
    void comparesVersionsNumerically();
    void rejectsUntrustedOrIncompleteReleases();
    void commitsOnlyVerifiedBytes();
    void startsOneAutomaticCheck();
    void announcesInstalledReleaseOnce();
    void ignoresUninstalledRelease();
    void announcesManualUpgradeIfReleaseNotesAreUnavailable();

private:
    QTemporaryDir m_settingsDir;
};

void UpdateReleaseTest::initTestCase()
{
    QVERIFY(m_settingsDir.isValid());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, m_settingsDir.path());
    QCoreApplication::setOrganizationName(QStringLiteral("JiejuUpdateTest"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.2.0"));
}

void UpdateReleaseTest::init()
{
    QSettings().clear();
}

void UpdateReleaseTest::comparesVersionsNumerically()
{
    const QString tag = QStringLiteral("v0.11.0");
    const auto json = releaseJson(tag, downloadUrl(tag), sha256);
    const auto update = readUpdateRelease(json, QVersionNumber(0, 9, 12));
    QCOMPARE(update.result, UpdateRelease::Result::Available);
    QCOMPARE(update.version, QVersionNumber(0, 11, 0));
    QCOMPARE(update.sha256, checksum);
    QCOMPARE(update.notes, releaseNotes);
    QCOMPARE(readUpdateRelease(json, QVersionNumber(0, 11, 0)).result, UpdateRelease::Result::Current);
    QCOMPARE(readUpdateRelease(json, QVersionNumber(0, 11, 0)).notes, releaseNotes);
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

void UpdateReleaseTest::startsOneAutomaticCheck()
{
    QTcpServer proxy;
    QVERIFY(proxy.listen(QHostAddress::LocalHost));
    rejectProxyRequests(proxy);
    const auto previousProxy = QNetworkProxy::applicationProxy();
    const auto restoreProxy = qScopeGuard([previousProxy] { QNetworkProxy::setApplicationProxy(previousProxy); });
    QNetworkProxy::setApplicationProxy({QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), proxy.serverPort()});

    AppUpdater updater;
    updater.start();
    QCOMPARE(updater.state(), AppUpdater::State::Checking);
    QTRY_COMPARE(updater.state(), AppUpdater::State::Failed);
    QVERIFY(!updater.hasAvailableUpdate());

    updater.start();
    QCOMPARE(updater.state(), AppUpdater::State::Failed);
    updater.check();
    QCOMPARE(updater.state(), AppUpdater::State::Checking);
}

void UpdateReleaseTest::announcesInstalledReleaseOnce()
{
    QSettings settings;
    settings.setValue(QStringLiteral("update/pendingRelease"), QVariantMap{
        {QStringLiteral("version"), QStringLiteral("1.2.0")},
        {QStringLiteral("notes"), releaseNotes}
    });
    settings.sync();

    {
        AppUpdater updater;
        QSignalSpy announcement(&updater, &AppUpdater::releaseNotesReady);
        updater.start();
        QCOMPARE(announcement.size(), 1);
        QCOMPARE(announcement.first(), (QVariantList{QStringLiteral("1.2.0"), releaseNotes}));
    }
    QVERIFY(settings.contains(QStringLiteral("update/pendingRelease")));

    {
        AppUpdater restarted;
        QSignalSpy announcement(&restarted, &AppUpdater::releaseNotesReady);
        restarted.start();
        QCOMPARE(announcement.size(), 1);
        restarted.markReleaseNotesShown(QStringLiteral("1.2.0"));
    }
    QVERIFY(!settings.contains(QStringLiteral("update/pendingRelease")));

    AppUpdater reopened;
    QSignalSpy announcement(&reopened, &AppUpdater::releaseNotesReady);
    reopened.start();
    QVERIFY(announcement.isEmpty());
}

void UpdateReleaseTest::ignoresUninstalledRelease()
{
    QSettings settings;
    settings.setValue(QStringLiteral("update/pendingRelease"), QVariantMap{
        {QStringLiteral("version"), QStringLiteral("1.3.0")},
        {QStringLiteral("notes"), releaseNotes}
    });
    settings.sync();

    AppUpdater updater;
    QSignalSpy announcement(&updater, &AppUpdater::releaseNotesReady);
    updater.start();
    QVERIFY(announcement.isEmpty());
    QVERIFY(settings.contains(QStringLiteral("update/pendingRelease")));
}

void UpdateReleaseTest::announcesManualUpgradeIfReleaseNotesAreUnavailable()
{
    QTcpServer proxy;
    QVERIFY(proxy.listen(QHostAddress::LocalHost));
    rejectProxyRequests(proxy);
    const auto previousProxy = QNetworkProxy::applicationProxy();
    const auto restoreProxy = qScopeGuard([previousProxy] { QNetworkProxy::setApplicationProxy(previousProxy); });
    QNetworkProxy::setApplicationProxy({QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), proxy.serverPort()});
    QSettings().setValue(QStringLiteral("update/lastStartedVersion"), QStringLiteral("1.1.0"));

    AppUpdater updater;
    QSignalSpy announcement(&updater, &AppUpdater::releaseNotesReady);
    updater.start();
    QTRY_COMPARE(announcement.size(), 1);
    QCOMPARE(announcement.first().at(0).toString(), QStringLiteral("1.2.0"));
    QVERIFY(!announcement.first().at(1).toString().isEmpty());
    QCOMPARE(QSettings().value(QStringLiteral("update/lastStartedVersion")).toString(), QStringLiteral("1.1.0"));
}

QTEST_GUILESS_MAIN(UpdateReleaseTest)
#include "update_release_test.moc"
