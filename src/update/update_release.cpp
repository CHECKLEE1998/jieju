#include "update_release.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

UpdateRelease readUpdateRelease(const QByteArray &json, const QVersionNumber &installedVersion)
{
    static const QRegularExpression tagPattern(QStringLiteral(R"(\Av(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\z)"));
    static const QRegularExpression hashPattern(QStringLiteral(R"(\Asha256:[0-9a-fA-F]{64}\z)"));
    const auto release = QJsonDocument::fromJson(json).object();
    const QString tag = release.value(QStringLiteral("tag_name")).toString();
    if (release.value(QStringLiteral("draft")).toBool(true)
        || release.value(QStringLiteral("prerelease")).toBool(true)
        || !tagPattern.match(tag).hasMatch()) {
        return {};
    }

    const auto version = QVersionNumber::fromString(QStringView(tag).sliced(1));
    if (tag != QStringLiteral("v") + version.toString() || installedVersion.isNull()) {
        return {};
    }
    const QString notes = release.value(QStringLiteral("body")).toString().trimmed().left(16 * 1024);
    if (version <= installedVersion) {
        return {UpdateRelease::Result::Current, version, {}, {}, 0, notes};
    }

    const auto filename = QStringLiteral("Jieju-Windows-x64-Setup.exe");
    const auto address = QStringLiteral("https://github.com/CHECKLEE1998/jieju/releases/download/%1/%2").arg(tag, filename);
    const auto assets = release.value(QStringLiteral("assets")).toArray();
    for (const auto &value : assets) {
        const auto asset = value.toObject();
        if (asset.value(QStringLiteral("name")).toString() != filename) {
            continue;
        }
        const QString digest = asset.value(QStringLiteral("digest")).toString();
        const qint64 size = asset.value(QStringLiteral("size")).toInteger();
        if (asset.value(QStringLiteral("state")).toString() == QStringLiteral("uploaded")
            && asset.value(QStringLiteral("browser_download_url")).toString() == address
            && size > 0 && size < 2LL * 1024 * 1024 * 1024 && hashPattern.match(digest).hasMatch()) {
            return {UpdateRelease::Result::Available, version, QUrl(address),
                    QByteArray::fromHex(digest.sliced(7).toLatin1()), size, notes};
        }
    }
    return {};
}

bool verifyUpdateInstaller(const QString &path, const UpdateRelease &release)
{
    QFile installer(path);
    if (!installer.open(QIODevice::ReadOnly) || installer.size() != release.size) {
        return false;
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    return hash.addData(&installer) && hash.result() == release.sha256;
}

UpdateDownload::UpdateDownload(const QString &path, const UpdateRelease &release)
    : m_file(path), m_expectedHash(release.sha256), m_expectedSize(release.size)
{}

bool UpdateDownload::open()
{
    return m_file.open(QIODevice::WriteOnly);
}

bool UpdateDownload::write(QByteArrayView bytes)
{
    if (bytes.size() > m_expectedSize - m_written || m_file.write(bytes.data(), bytes.size()) != bytes.size()) {
        m_file.cancelWriting();
        return false;
    }
    m_hash.addData(bytes);
    m_written += bytes.size();
    return true;
}

bool UpdateDownload::commit()
{
    return m_written == m_expectedSize && m_hash.result() == m_expectedHash && m_file.commit();
}

qint64 UpdateDownload::bytesWritten() const
{
    return m_written;
}
