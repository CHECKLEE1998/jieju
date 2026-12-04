#pragma once

#include <QCryptographicHash>
#include <QSaveFile>
#include <QUrl>
#include <QVersionNumber>
#include <optional>

struct UpdateRelease
{
    enum class Result { Invalid, Current, Available };
    Result result = Result::Invalid;
    QVersionNumber version;
    QUrl url;
    QByteArray sha256;
    qint64 size = 0;
    QString notes;
};

UpdateRelease readUpdateRelease(const QByteArray &json, const QVersionNumber &installedVersion);
QVersionNumber readReleasePageVersion(const QUrl &url);
std::optional<QString> readAtomReleaseNotes(const QByteArray &atom, const QVersionNumber &version);
bool verifyUpdateInstaller(const QString &path, const UpdateRelease &release);

class UpdateDownload
{
public:
    UpdateDownload(const QString &path, const UpdateRelease &release);
    bool open();
    bool write(QByteArrayView bytes);
    bool commit();
    qint64 bytesWritten() const;

private:
    QSaveFile m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    QByteArray m_expectedHash;
    qint64 m_expectedSize;
    qint64 m_written = 0;
};
