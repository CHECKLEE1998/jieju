#pragma once

#include "update_release.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <memory>

class QNetworkRequest;
class QNetworkReply;

class AppUpdater final : public QObject
{
    Q_OBJECT

public:
    enum class State { Idle, Checking, Downloading, Current, Ready, Failed, Installing };

    explicit AppUpdater(QObject *parent = nullptr);
    explicit AppUpdater(QNetworkAccessManager &network, QObject *parent = nullptr);
    State state() const;
    QString status() const;
    int progress() const;
    bool hasAvailableUpdate() const;
    void start();
    void check();
    void install();
    void markReleaseNotesShown(const QString &version);

signals:
    void changed();
    void installStarted();
    void releaseNotesReady(const QString &version, const QString &notes);

private:
    QNetworkRequest request(const QUrl &url) const;
    QNetworkReply *requestMetadata(const QUrl &url, const QByteArray &accept = {}, bool headersOnly = false);
    QNetworkReply *requestRelease(const QString &suffix);
    bool noteRestRateLimit(const QNetworkReply &reply, const QByteArray &body);
    QString releaseRequestError(const QNetworkReply &reply) const;
    void checkReleasePage(const QString &apiError);
    void restoreReleaseNotes();
    void fetchReleaseNotes(const UpdateRelease &latest, bool useRest);
    void fetchAtomNotes(const QVersionNumber &version);
    void finishReleaseNotes(const std::optional<QString> &notes);
    void startDownload();
    void changeState(State state, const QString &status);

    QNetworkAccessManager *m_network;
    std::unique_ptr<UpdateDownload> m_download;
    UpdateRelease m_release;
    QVersionNumber m_notesVersion;
    QString m_installerPath;
    State m_state = State::Idle;
    QString m_status;
    qint64 m_restRetryAt = 0;
    int m_progress = 0;
    bool m_started = false;
    bool m_publicUpdateAvailable = false;
    bool m_notesLoading = false;
    bool m_notesUnavailableAnnounced = false;
};
