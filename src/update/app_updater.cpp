#include "app_updater.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QNetworkReply>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <utility>

namespace {
constexpr auto releaseEndpoint = "https://api.github.com/repos/CHECKLEE1998/jieju/releases";
constexpr auto latestReleasePage = "https://github.com/CHECKLEE1998/jieju/releases/latest";
constexpr auto releaseFeed = "https://github.com/CHECKLEE1998/jieju/releases.atom";
constexpr qint64 releaseLimit = 1024 * 1024;
constexpr int metadataTimeoutMs = 10000;
constexpr qint64 minRateLimitWaitSecs = 60;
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

int httpStatus(const QNetworkReply &reply)
{
    return reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

bool receivedMetadata(const QNetworkReply &reply)
{
    return reply.error() == QNetworkReply::NoError && httpStatus(reply) == 200
           && reply.bytesAvailable() <= releaseLimit;
}

QByteArray metadataBody(QNetworkReply &reply)
{
    return reply.isOpen() && reply.bytesAvailable() <= releaseLimit ? reply.readAll() : QByteArray{};
}
}

AppUpdater::AppUpdater(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this))
{}

AppUpdater::AppUpdater(QNetworkAccessManager &network, QObject *parent)
    : QObject(parent), m_network(&network)
{}

AppUpdater::State AppUpdater::state() const { return m_state; }
QString AppUpdater::status() const { return m_status; }
int AppUpdater::progress() const { return m_progress; }
bool AppUpdater::hasAvailableUpdate() const
{
    return m_release.result == UpdateRelease::Result::Available || m_publicUpdateAvailable;
}

void AppUpdater::start()
{
    if (m_started) {
        return;
    }
    m_started = true;
    restoreReleaseNotes();
    check();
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

QNetworkReply *AppUpdater::requestMetadata(const QUrl &url, const QByteArray &accept, bool headersOnly)
{
    auto metadataRequest = request(url);
    metadataRequest.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    metadataRequest.setMaximumRedirectsAllowed(3);
    if (!accept.isEmpty()) {
        metadataRequest.setRawHeader("Accept", accept);
    }
    auto *reply = headersOnly ? m_network->head(metadataRequest) : m_network->get(metadataRequest);
    reply->setReadBufferSize(releaseLimit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > releaseLimit) {
            reply->abort();
        }
    });
    QTimer::singleShot(metadataTimeoutMs, reply, [reply] {
        if (!reply->isFinished()) {
            reply->abort();
        }
    });
    return reply;
}

QNetworkReply *AppUpdater::requestRelease(const QString &suffix)
{
    return requestMetadata(QUrl(QLatin1String(releaseEndpoint) + suffix), "application/vnd.github+json");
}

bool AppUpdater::noteRestRateLimit(const QNetworkReply &reply, const QByteArray &body)
{
    const auto status = httpStatus(reply);
    const bool exhausted = reply.rawHeader("X-RateLimit-Remaining") == "0";
    const auto retryAfter = reply.rawHeader("Retry-After");
    const bool limited = status == 429
                         || (status == 403 && (exhausted || !retryAfter.isEmpty() || body.toLower().contains("rate limit")));
    if (limited || exhausted) {
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        const qint64 retrySeconds = retryAfter.toInt();
        const qint64 resetAt = exhausted ? reply.rawHeader("X-RateLimit-Reset").toLongLong() : 0;
        const qint64 retryAt = qMax(now + retrySeconds, resetAt);
        m_restRetryAt = qMax(m_restRetryAt, retryAt > now ? retryAt : now + minRateLimitWaitSecs);
    }
    return limited;
}

QString AppUpdater::releaseRequestError(const QNetworkReply &reply) const
{
    if (reply.bytesAvailable() > releaseLimit) {
        return tr("GitHub 返回的发布信息超出大小限制。");
    }
    switch (reply.error()) {
    case QNetworkReply::TimeoutError:
    case QNetworkReply::ProxyTimeoutError:
    case QNetworkReply::OperationCanceledError:
        return tr("读取 GitHub 发布信息超时，请稍后重试。");
    case QNetworkReply::SslHandshakeFailedError:
        return tr("无法与 GitHub 建立安全连接，请检查系统时间和网络代理。");
    default:
        break;
    }
    const int status = httpStatus(reply);
    if (status >= 400) {
        return tr("GitHub 发布请求失败（HTTP %1），请稍后重试。").arg(status);
    }
    return tr("无法读取 GitHub 发布信息，请检查网络或代理设置。");
}

void AppUpdater::check()
{
    if (m_state == State::Checking || m_state == State::Downloading || m_state == State::Installing) {
        return;
    }
    m_release = {};
    m_publicUpdateAvailable = false;
    m_progress = 0;
    changeState(State::Checking, tr("正在检查更新…"));

    const auto rateLimitMessage = tr("GitHub 暂时限制了更新请求，请稍后重试。");
    if (QDateTime::currentSecsSinceEpoch() < m_restRetryAt) {
        checkReleasePage(rateLimitMessage);
        fetchReleaseNotes({}, false);
        return;
    }

    auto *reply = requestRelease(QStringLiteral("/latest"));
    connect(reply, &QNetworkReply::finished, this, [this, reply, rateLimitMessage] {
        reply->deleteLater();
        const bool received = receivedMetadata(*reply);
        const auto requestError = received ? QString{} : releaseRequestError(*reply);
        const auto body = metadataBody(*reply);
        const bool limited = noteRestRateLimit(*reply, body);
        if (!received) {
            checkReleasePage(limited ? rateLimitMessage : requestError);
            fetchReleaseNotes({}, false);
            return;
        }
        m_release = readUpdateRelease(body, installedVersion());
        fetchReleaseNotes(m_release, true);
        switch (m_release.result) {
        case UpdateRelease::Result::Current:
            changeState(State::Current, tr("当前已是最新版本。"));
            break;
        case UpdateRelease::Result::Available:
            startDownload();
            break;
        case UpdateRelease::Result::Invalid:
            checkReleasePage(tr("GitHub 返回的发布信息不完整，请稍后重试。"));
            break;
        }
    });
}

void AppUpdater::checkReleasePage(const QString &apiError)
{
    auto *reply = requestMetadata(QUrl(QLatin1String(latestReleasePage)), {}, true);
    connect(reply, &QNetworkReply::finished, this, [this, reply, apiError] {
        reply->deleteLater();
        const auto newest = receivedMetadata(*reply) ? readReleasePageVersion(reply->url()) : QVersionNumber{};
        const auto current = installedVersion();
        if (newest.isNull() || current.isNull()) {
            changeState(State::Failed, apiError);
        } else if (newest <= current) {
            changeState(State::Current, tr("当前已是最新版本。"));
        } else {
            m_publicUpdateAvailable = true;
            changeState(State::Failed, tr("发现 %1。暂时无法验证安装包，可在 GitHub 发布页下载。").arg(newest.toString()));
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
        const auto notes = pending.value(QStringLiteral("notes")).toString();
        if (!notes.isEmpty()) {
            emit releaseNotesReady(version.toString(), notes);
            return;
        }
    } else if (lastVersion.isNull()) {
        settings.setValue(QLatin1String(lastVersionKey), version.toString());
        return;
    }
    m_notesVersion = version;
}

void AppUpdater::fetchReleaseNotes(const UpdateRelease &latest, bool useRest)
{
    const auto version = m_notesVersion;
    if (version.isNull()) {
        return;
    }
    if (version == latest.version) {
        finishReleaseNotes(latest.notes);
        return;
    }
    if (m_notesLoading) {
        return;
    }
    m_notesLoading = true;
    if (!useRest || QDateTime::currentSecsSinceEpoch() < m_restRetryAt) {
        fetchAtomNotes(version);
        return;
    }
    auto *reply = requestRelease(QStringLiteral("/tags/v") + version.toString());
    connect(reply, &QNetworkReply::finished, this, [this, reply, version] {
        reply->deleteLater();
        if (m_notesVersion != version) {
            return;
        }
        const bool received = receivedMetadata(*reply);
        const auto body = metadataBody(*reply);
        noteRestRateLimit(*reply, body);
        if (received) {
            const auto release = readUpdateRelease(body, version);
            if (release.result == UpdateRelease::Result::Current && release.version == version) {
                finishReleaseNotes(release.notes);
                return;
            }
        }
        fetchAtomNotes(version);
    });
}

void AppUpdater::fetchAtomNotes(const QVersionNumber &version)
{
    auto *reply = requestMetadata(QUrl(QLatin1String(releaseFeed)), "application/atom+xml");
    connect(reply, &QNetworkReply::finished, this, [this, reply, version] {
        reply->deleteLater();
        if (m_notesVersion == version) {
            finishReleaseNotes(receivedMetadata(*reply) ? readAtomReleaseNotes(metadataBody(*reply), version) : std::nullopt);
        }
    });
}

void AppUpdater::finishReleaseNotes(const std::optional<QString> &notes)
{
    m_notesLoading = false;
    if (!notes) {
        if (!m_notesUnavailableAnnounced) {
            m_notesUnavailableAnnounced = true;
            emit releaseNotesReady(m_notesVersion.toString(), tr("暂时无法获取更新内容，可稍后检查更新或访问 GitHub 发布页。"));
        }
        return;
    }

    const auto version = std::exchange(m_notesVersion, {});
    if (!notes->isEmpty()) {
        QSettings settings;
        const auto pending = settings.value(QLatin1String(pendingReleaseKey)).toMap();
        const auto pendingVersion = QVersionNumber::fromString(pending.value(QStringLiteral("version")).toString());
        if (pendingVersion.isNull() || pendingVersion <= version) {
            savePendingRelease(settings, version.toString(), *notes);
        }
    }
    emit releaseNotesReady(version.toString(), notes->isEmpty() ? tr("此版本暂无更新说明。") : *notes);
}

void AppUpdater::markReleaseNotesShown(const QString &versionText)
{
    const auto version = installedVersion();
    if (version.isNull() || version.toString() != versionText || m_notesVersion == version) {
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
    auto *reply = m_network->get(request(m_release.url));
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
