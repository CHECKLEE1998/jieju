#include "update_release.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QXmlStreamReader>

namespace {
constexpr qsizetype notesLimit = 16 * 1024;
constexpr auto atomNamespace = "http://www.w3.org/2005/Atom";

QVersionNumber releaseTagVersion(QStringView tag)
{
    static const QRegularExpression pattern(QStringLiteral(R"(\Av(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\.(?:0|[1-9]\d*)\z)"));
    if (!pattern.matchView(tag).hasMatch()) {
        return {};
    }
    const auto version = QVersionNumber::fromString(tag.sliced(1));
    return tag == QStringLiteral("v") + version.toString() ? version : QVersionNumber{};
}

std::optional<QString> readAtomEntry(QXmlStreamReader &xml, const QVersionNumber &version)
{
    bool matches = false;
    bool html = false;
    std::optional<QString> content;
    while (xml.readNextStartElement()) {
        if (xml.namespaceUri() != QLatin1String(atomNamespace)) {
            xml.skipCurrentElement();
            continue;
        }
        const auto attributes = xml.attributes();
        if (xml.name() == QLatin1String("link")) {
            const auto relation = attributes.value(QLatin1String("rel"));
            if (relation.isEmpty() || relation == QLatin1String("alternate")) {
                const QUrl link(attributes.value(QLatin1String("href")).toString());
                matches = matches || readReleasePageVersion(link) == version;
            }
        } else if (xml.name() == QLatin1String("content")) {
            const auto type = attributes.value(QLatin1String("type"));
            html = type == QLatin1String("html");
            if (html || type.isEmpty() || type == QLatin1String("text")) {
                content = xml.readElementText();
                continue;
            }
        }
        xml.skipCurrentElement();
    }
    if (!matches || !content) {
        return std::nullopt;
    }
    const QString notes = html ? QTextDocumentFragment::fromHtml(*content).toPlainText() : *content;
    return notes.trimmed().left(notesLimit);
}
}

UpdateRelease readUpdateRelease(const QByteArray &json, const QVersionNumber &installedVersion)
{
    static const QRegularExpression hashPattern(QStringLiteral(R"(\Asha256:[0-9a-fA-F]{64}\z)"));
    const auto release = QJsonDocument::fromJson(json).object();
    const QString tag = release.value(QStringLiteral("tag_name")).toString();
    const auto version = releaseTagVersion(tag);
    if (release.value(QStringLiteral("draft")).toBool(true)
        || release.value(QStringLiteral("prerelease")).toBool(true)
        || version.isNull() || installedVersion.isNull()) {
        return {};
    }

    const QString notes = release.value(QStringLiteral("body")).toString().trimmed().left(notesLimit);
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

QVersionNumber readReleasePageVersion(const QUrl &url)
{
    const auto prefix = QLatin1String("https://github.com/CHECKLEE1998/jieju/releases/tag/");
    const QString address = url.toString(QUrl::FullyEncoded);
    if (!address.startsWith(prefix)) {
        return {};
    }
    return releaseTagVersion(QStringView(address).sliced(prefix.size()));
}

std::optional<QString> readAtomReleaseNotes(const QByteArray &atom, const QVersionNumber &version)
{
    QXmlStreamReader xml(atom);
    if (version.isNull() || !xml.readNextStartElement() || xml.name() != QLatin1String("feed")
        || xml.namespaceUri() != QLatin1String(atomNamespace)) {
        return std::nullopt;
    }

    std::optional<QString> notes;
    while (xml.readNextStartElement()) {
        if (!notes && xml.name() == QLatin1String("entry") && xml.namespaceUri() == QLatin1String(atomNamespace)) {
            notes = readAtomEntry(xml, version);
        } else {
            xml.skipCurrentElement();
        }
    }
    while (!xml.atEnd()) {
        xml.readNext();
    }
    return xml.hasError() ? std::nullopt : notes;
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
