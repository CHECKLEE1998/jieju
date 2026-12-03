#include "app_updater.h"

#include <QCoreApplication>
#include <QDir>
#include <QNetworkReply>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

namespace {
constexpr auto releaseEndpoint = "https://api.github.com/repos/CHECKLEE1998/jieju/releases";
constexpr qint64 releaseLimit = 1024 * 1024;
constexpr auto lastVersionKey = "update/lastStartedVersion";
constexpr auto pendingReleaseKey = "update/pendingRelease";

QVersionNumber installedVersion()
{
    return QVersionNumber::fromString(QCoreApplication::applicationVersion());
}

void savePendingRelease(QSettings &settings, const QString &version, const QString &notes)
{
    settings.setValue(QLatin1String(pendingReleaseKey), QVariantMap{
        {QStringLiteral("version"), version},
        {QStringLiteral("notes"), notes}
    });
    settings.sync();
}
}

AppUpdater::AppUpdater(QObject *parent) : QObject(parent) {}

AppUpdater::State AppUpdater::state() const { return m_state; }
QString AppUpdater::status() const { return m_status; }
int AppUpdater::progress() const { return m_progress; }
bool AppUpdater::hasAvailableUpdate() const { return m_release.result == UpdateRelease::Result::Available; }

void AppUpdater::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    check();
    restoreReleaseNotes();
}

QNetworkRequest AppUpdater::request(const QUrl &url) const
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Jieju/%1").arg(QCoreApplication::applicationVersion()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    return request;
}

QNetworkReply *AppUpdater::requestRelease(const QString &suffix)
{
    auto releaseRequest = request(QUrl(QLatin1String(releaseEndpoint) + suffix));
    releaseRequest.setRawHeader("Accept", "application/vnd.github+json");
    auto *reply = m_network.get(releaseRequest);
    reply->setReadBufferSize(releaseLimit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > releaseLimit) {
            reply->abort();
        }
    });
    return reply;
}

void AppUpdater::check()
{
    if (m_state == State::Checking || m_state == State::Downloading || m_state == State::Installing) {
        return;
    }
    m_progress = 0;
    changeState(State::Checking, tr("正在检查更新…"));
    auto *reply = requestRelease(QStringLiteral("/latest"));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > releaseLimit) {
            changeState(State::Failed, tr("检查更新失败，请确认能访问 GitHub 后重试。"));
            return;
        }
        m_release = readUpdateRelease(reply->readAll(), installedVersion());
        switch (m_release.result) {
        case UpdateRelease::Result::Current:
            changeState(State::Current, tr("当前已是最新版本。"));
            break;
        case UpdateRelease::Result::Available:
            startDownload();
            break;
        case UpdateRelease::Result::Invalid:
            changeState(State::Failed, tr("未找到可用的 Windows 安装包，请稍后重试。"));
            break;
        }
    });
}

void AppUpdater::restoreReleaseNotes()
{
    const auto version = installedVersion();
    if (version.isNull()) {
        return;
    }
    QSettings settings;
    auto lastVersion = QVersionNumber::fromString(settings.value(QLatin1String(lastVersionKey)).toString());
    if (lastVersion.isNull()) {
        // 旧版没有保存启动版本，由安装器提供覆盖前的版本。
        const auto args = QCoreApplication::arguments();
        const auto index = args.indexOf(QStringLiteral("--updated-from"));
        if (index >= 0 && index + 1 < args.size()) {
            const auto previous = QVersionNumber::fromString(args.at(index + 1));
            if (!previous.isNull() && previous < version) {
                lastVersion = previous;
                settings.setValue(QLatin1String(lastVersionKey), previous.toString());
            }
        }
    }
    const auto pending = settings.value(QLatin1String(pendingReleaseKey)).toMap();
    const auto pendingVersion = QVersionNumber::fromString(pending.value(QStringLiteral("version")).toString());
    if (!pendingVersion.isNull() && (pendingVersion < version || (pendingVersion == version && version <= lastVersion))) {
        settings.remove(QLatin1String(pendingReleaseKey));
    }
    if (version <= lastVersion) {
        return;
    }
    if (pendingVersion == version) {
        announceReleaseNotes(version, pending.value(QStringLiteral("notes")).toString());
        return;
    }
    if (lastVersion.isNull()) {
        settings.setValue(QLatin1String(lastVersionKey), version.toString());
        return;
    }

    auto *reply = requestRelease(QStringLiteral("/tags/v") + version.toString());
    QTimer::singleShot(8000, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, reply, version] {
        reply->deleteLater();
        QString notes;
        if (reply->error() == QNetworkReply::NoError && reply->bytesAvailable() <= releaseLimit) {
            const auto release = readUpdateRelease(reply->readAll(), version);
            if (release.result == UpdateRelease::Result::Current && release.version == version) {
                notes = release.notes;
            }
        }
        if (!notes.isEmpty()) {
            QSettings settings;
            const auto pending = settings.value(QLatin1String(pendingReleaseKey)).toMap();
            const auto pendingVersion = QVersionNumber::fromString(pending.value(QStringLiteral("version")).toString());
            if (pendingVersion.isNull() || pendingVersion <= version) {
                savePendingRelease(settings, version.toString(), notes);
            }
        }
        announceReleaseNotes(version, notes);
    });
}

void AppUpdater::announceReleaseNotes(const QVersionNumber &version, const QString &notes)
{
    emit releaseNotesReady(version.toString(), notes.isEmpty() ? tr("暂时无法获取更新内容，可在 GitHub 发布页查看。") : notes);
}

void AppUpdater::markReleaseNotesShown(const QString &versionText)
{
    const auto version = installedVersion();
    if (version.isNull() || version.toString() != versionText) {
        return;
    }
    QSettings settings;
    const auto lastVersion = QVersionNumber::fromString(settings.value(QLatin1String(lastVersionKey)).toString());
    if (lastVersion.isNull() || lastVersion < version) {
        settings.setValue(QLatin1String(lastVersionKey), versionText);
    }
    const auto pending = settings.value(QLatin1String(pendingReleaseKey)).toMap();
    if (pending.value(QStringLiteral("version")).toString() == versionText) {
        settings.remove(QLatin1String(pendingReleaseKey));
    }
    settings.sync();
}

void AppUpdater::startDownload()
{
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    const QString directory = QDir(cache).filePath(QStringLiteral("updates"));
    if (cache.isEmpty() || !QDir().mkpath(directory)) {
        changeState(State::Failed, tr("无法创建更新目录，请检查磁盘权限。"));
        return;
    }
    m_installerPath = QDir(directory).filePath(QStringLiteral("Jieju-Windows-x64-Setup.exe"));
    m_download = std::make_unique<UpdateDownload>(m_installerPath, m_release);
    if (!m_download->open()) {
        m_download.reset();
        changeState(State::Failed, tr("无法保存更新，请检查磁盘空间和权限。"));
        return;
    }

    m_progress = 0;
    changeState(State::Downloading, tr("正在下载 %1").arg(m_release.version.toString()));
    auto *reply = m_network.get(request(m_release.url));
    reply->setReadBufferSize(1024 * 1024);
    const auto writeAvailable = [this, reply] {
        const QByteArray bytes = reply->readAll();
        if (!m_download || bytes.isEmpty()) {
            return;
        }
        if (!m_download->write(bytes)) {
            m_download.reset();
            reply->abort();
            return;
        }
        const int progress = int(100 * m_download->bytesWritten() / m_release.size);
        if (m_progress != progress) {
            m_progress = progress;
            emit changed();
        }
    };
    connect(reply, &QNetworkReply::readyRead, this, writeAvailable);
    connect(reply, &QNetworkReply::finished, this, [this, reply, writeAvailable] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError) {
            writeAvailable();
        }
        const bool ready = reply->error() == QNetworkReply::NoError && m_download && m_download->commit();
        m_download.reset();
        if (ready) {
            changeState(State::Ready, tr("%1 已下载。安装完成后截居会重新打开。").arg(m_release.version.toString()));
        } else {
            changeState(State::Failed, tr("下载或校验失败，请重新检查更新。"));
        }
    });
}

void AppUpdater::install()
{
    if (m_state != State::Ready) {
        return;
    }
    if (!verifyUpdateInstaller(m_installerPath, m_release)) {
        changeState(State::Failed, tr("安装包校验失败，请重新下载。"));
        return;
    }

    const QStringList arguments{QStringLiteral("--install-dir"), QDir::toNativeSeparators(QCoreApplication::applicationDirPath()),
                                QStringLiteral("--wait-for-pid"), QString::number(QCoreApplication::applicationPid())};
    if (!QProcess::startDetached(m_installerPath, arguments)) {
        changeState(State::Failed, tr("无法启动安装程序，请重新检查更新。"));
        return;
    }
    QSettings settings;
    savePendingRelease(settings, m_release.version.toString(), m_release.notes);
    changeState(State::Installing, tr("正在启动安装程序…"));
    emit installStarted();
}

void AppUpdater::changeState(State state, const QString &status)
{
    m_state = state;
    m_status = status;
    emit changed();
}
