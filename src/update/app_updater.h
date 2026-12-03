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
    QNetworkReply *requestRelease(const QString &suffix);
    void restoreReleaseNotes();
    void announceReleaseNotes(const QVersionNumber &version, const QString &notes);
    void startDownload();
    void changeState(State state, const QString &status);

    QNetworkAccessManager m_network;
    std::unique_ptr<UpdateDownload> m_download;
    UpdateRelease m_release;
    QString m_installerPath;
    State m_state = State::Idle;
    QString m_status;
    int m_progress = 0;
    bool m_started = false;
};
