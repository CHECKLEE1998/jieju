#include "app_updater.h"

#include <QCoreApplication>
#include <QDir>
#include <QNetworkReply>
#include <QProcess>
#include <QStandardPaths>

namespace {
constexpr auto releaseEndpoint = "https://api.github.com/repos/CHECKLEE1998/jieju/releases/latest";
constexpr qint64 releaseLimit = 1024 * 1024;
}

AppUpdater::AppUpdater(QObject *parent) : QObject(parent) {}

AppUpdater::State AppUpdater::state() const { return m_state; }
QString AppUpdater::status() const { return m_status; }
int AppUpdater::progress() const { return m_progress; }

QNetworkRequest AppUpdater::request(const QUrl &url) const
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      QStringLiteral("Jieju/%1").arg(QCoreApplication::applicationVersion()));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(30000);
    return request;
}

void AppUpdater::check()
{
    if (m_state == State::Checking || m_state == State::Downloading || m_state == State::Installing) {
        return;
    }
    changeState(State::Checking, tr("正在检查更新…"));
    auto releaseRequest = request(QUrl(QString::fromLatin1(releaseEndpoint)));
    releaseRequest.setRawHeader("Accept", "application/vnd.github+json");
    auto *reply = m_network.get(releaseRequest);
    reply->setReadBufferSize(releaseLimit + 1);
    connect(reply, &QNetworkReply::readyRead, this, [reply] {
        if (reply->bytesAvailable() > releaseLimit) {
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || reply->bytesAvailable() > releaseLimit) {
            changeState(State::Failed, tr("检查更新失败，请确认能访问 GitHub 后重试。"));
            return;
        }
        const auto version = QVersionNumber::fromString(QCoreApplication::applicationVersion());
        m_release = readUpdateRelease(reply->readAll(), version);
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
            changeState(State::Ready, tr("%1 已下载。安装时截居会自动退出。").arg(m_release.version.toString()));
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
    changeState(State::Installing, tr("正在启动安装程序…"));
    emit installStarted();
}

void AppUpdater::changeState(State state, const QString &status)
{
    m_state = state;
    m_status = status;
    emit changed();
}
