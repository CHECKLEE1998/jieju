#pragma once

#include "update_release.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <memory>

class QNetworkRequest;

class AppUpdater final : public QObject
{
    Q_OBJECT

public:
    enum class State { Idle, Checking, Downloading, Current, Ready, Failed, Installing };

    explicit AppUpdater(QObject *parent = nullptr);
    State state() const;
    QString status() const;
    int progress() const;
    void check();
    void install();

signals:
    void changed();
    void installStarted();

private:
    QNetworkRequest request(const QUrl &url) const;
    void startDownload();
    void changeState(State state, const QString &status);

    QNetworkAccessManager m_network;
    std::unique_ptr<UpdateDownload> m_download;
    UpdateRelease m_release;
    QString m_installerPath;
    State m_state = State::Idle;
    QString m_status;
    int m_progress = 0;
};
