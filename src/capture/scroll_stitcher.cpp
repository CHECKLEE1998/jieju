#include "scroll_stitcher.h"

#include <QColorSpace>
#include <QHash>
#include <QPainter>

#include <cstring>
#include <utility>

namespace {
constexpr int minimumHeight = 32;
constexpr int minimumWidth = 32;
constexpr int maximumHeight = 30000;
constexpr qsizetype maximumPixels = 24 * 1024 * 1024;
constexpr quint64 hashBase = 14695981039346656037ull;
constexpr quint64 hashStep = 1099511628211ull;

QList<quint64> sampleRows(const QImage &image)
{
    const int margin = qMin(image.width() / 5, qMax(18, image.width() / 16));
    const int span = image.width() - 2 * margin;
    const int samples = qMin(96, span);
    QList<quint64> rows;
    rows.reserve(image.height());
    for (int y = 0; y < image.height(); ++y) {
        const auto *pixels = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        quint64 hash = hashBase;
        for (int sample = 0; sample < samples; ++sample) {
            hash = (hash ^ (pixels[margin + sample * span / samples] & 0xffffffu)) * hashStep;
        }
        rows.append(hash);
    }
    return rows;
}

QHash<quint64, int> uniquePatterns(const QList<quint64> &rows)
{
    QHash<quint64, int> patterns;
    patterns.reserve(rows.size());
    for (int y = 2; y + 2 < rows.size(); ++y) {
        // 用相邻五行区分重复笔画。大块纯色无法指示滚动距离。
        if (rows[y - 2] == rows[y - 1] && rows[y - 1] == rows[y]
            && rows[y] == rows[y + 1] && rows[y + 1] == rows[y + 2]) {
            continue;
        }
        quint64 pattern = hashBase;
        for (int offset = -2; offset <= 2; ++offset) {
            pattern = (pattern ^ rows[y + offset]) * hashStep;
        }
        auto existing = patterns.find(pattern);
        if (existing == patterns.end()) {
            patterns.insert(pattern, y);
        } else {
            existing.value() = -1;
        }
    }
    return patterns;
}

int likelyShift(const QList<quint64> &before, const QList<quint64> &after)
{
    const auto previous = uniquePatterns(before);
    const auto current = uniquePatterns(after);
    const int height = int(before.size());
    const int maxShift = height - qMax(16, height / 5);
    QList<int> votes(2 * maxShift + 1, 0);
    for (auto it = previous.cbegin(); it != previous.cend(); ++it) {
        const int newY = current.value(it.key(), -1);
        if (it.value() >= 0 && newY >= 0) {
            const int shift = it.value() - newY;
            if (shift != 0 && qAbs(shift) <= maxShift) {
                ++votes[shift + maxShift];
            }
        }
    }

    int best = 0;
    int runnerUp = 0;
    int bestShift = 0;
    for (int index = 0; index < votes.size(); ++index) {
        const int count = votes[index];
        if (count > best) {
            runnerUp = best;
            best = count;
            bestShift = index - maxShift;
        } else {
            runnerUp = qMax(runnerUp, count);
        }
    }
    return best >= 4 && runnerUp * 4 < best * 3 ? bestShift : 0;
}

struct Bands
{
    int header = 0;
    int footer = 0;
};

Bands fixedBands(const QList<quint64> &before, const QList<quint64> &after)
{
    const int height = int(before.size());
    const int bandLimit = height / 3;
    Bands bands;
    while (bands.header < bandLimit && before[bands.header] == after[bands.header]) {
        ++bands.header;
    }
    while (bands.footer < bandLimit) {
        const int y = height - 1 - bands.footer;
        if (before[y] != after[y]) {
            break;
        }
        ++bands.footer;
    }
    return bands;
}

bool overlaps(const QList<quint64> &before, const QList<quint64> &after, int shift, const Bands &bands)
{
    const int bodyEnd = int(before.size()) - bands.footer;
    const int overlap = bodyEnd - bands.header - shift;
    if (overlap < qMax(16, (bodyEnd - bands.header) / 5)) {
        return false;
    }
    int matches = 0;
    for (int row = bands.header; row < bodyEnd - shift; ++row) {
        matches += before[row + shift] == after[row];
    }
    return matches * 4 >= overlap * 3;
}

void copyRows(QImage &target, int targetY, const QImage &source, int sourceY, int height)
{
    if (height > 0) {
        const auto bytes = size_t(height) * size_t(source.bytesPerLine());
        std::memcpy(target.scanLine(targetY), source.constScanLine(sourceY), bytes);
    }
}
}

ScrollStitcher::FrameResult ScrollStitcher::addFrame(const QImage &frame)
{
    if (frame.width() < minimumWidth || frame.height() < minimumHeight
        || (!m_firstFrame.isNull() && frame.size() != m_firstFrame.size())) {
        return FrameResult::Invalid;
    }
    const int heightLimit = int(qMin(qsizetype(maximumHeight), maximumPixels / frame.width()));
    if (frame.height() > heightLimit) {
        return FrameResult::LimitReached;
    }
    QImage pixels = frame.convertToFormat(QImage::Format_RGB32);
    if (pixels.isNull()) {
        return FrameResult::Invalid;
    }
    pixels.setDevicePixelRatio(1);
    auto rows = sampleRows(pixels);
    if (m_firstFrame.isNull()) {
        m_firstFrame = std::move(pixels);
        m_lastRows = std::move(rows);
        m_height = frame.height();
        return FrameResult::Started;
    }
    if (rows == m_lastRows) {
        return FrameResult::Unchanged;
    }
    const int shift = likelyShift(m_lastRows, rows);
    const Bands bands = m_strips.empty() ? fixedBands(m_lastRows, rows) : Bands{m_headerHeight, m_footer.height()};
    if (shift == 0 || !overlaps(shift > 0 ? m_lastRows : rows, shift > 0 ? rows : m_lastRows,
                                qAbs(shift), bands)) {
        int changed = 0;
        for (int y = 0; y < rows.size(); ++y) {
            changed += rows[y] != m_lastRows[y];
        }
        return changed * 100 <= rows.size() * 2 ? FrameResult::Unchanged : FrameResult::NoOverlap;
    }
    if (shift < 0) {
        return FrameResult::Upward;
    }
    if (m_height + shift > heightLimit) {
        return FrameResult::LimitReached;
    }

    const int bodyBottom = pixels.height() - bands.footer;
    QImage strip = pixels.copy(0, bodyBottom - shift, pixels.width(), shift);
    QImage footer = bands.footer > 0 ? pixels.copy(0, bodyBottom, pixels.width(), bands.footer) : QImage();
    if (strip.isNull() || (bands.footer > 0 && footer.isNull())) {
        return FrameResult::Invalid;
    }
    m_strips.append(std::move(strip));
    m_headerHeight = bands.header;
    m_footer = std::move(footer);
    m_lastRows = std::move(rows);
    m_height += shift;
    return FrameResult::Appended;
}

QSize ScrollStitcher::size() const
{
    return m_firstFrame.isNull() ? QSize() : QSize(m_firstFrame.width(), m_height);
}

QImage ScrollStitcher::image() const
{
    if (m_strips.empty()) {
        return m_firstFrame;
    }
    QImage output(size(), QImage::Format_RGB32);
    if (output.isNull()) {
        return {};
    }
    output.setColorSpace(m_firstFrame.colorSpace());
    int y = m_firstFrame.height() - m_footer.height();
    copyRows(output, 0, m_firstFrame, 0, y);
    for (const auto &strip : m_strips) {
        copyRows(output, y, strip, 0, strip.height());
        y += strip.height();
    }
    copyRows(output, y, m_footer, 0, m_footer.height());
    return output;
}

QImage ScrollStitcher::preview(const QSize &bounds) const
{
    if (m_firstFrame.isNull() || bounds.isEmpty()) {
        return {};
    }
    const QSize displaySize = size().scaled(bounds, Qt::KeepAspectRatio);
    QImage thumbnail(QSize(qMax(1, displaySize.width()), qMax(1, displaySize.height())), QImage::Format_RGB32);
    thumbnail.setColorSpace(m_firstFrame.colorSpace());
    thumbnail.fill(QColor(QStringLiteral("#18191c")));
    QPainter painter(&thumbnail);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.scale(qreal(thumbnail.width()) / m_firstFrame.width(), qreal(thumbnail.height()) / m_height);
    int y = m_firstFrame.height() - m_footer.height();
    painter.drawImage(QRect(0, 0, m_firstFrame.width(), y), m_firstFrame,
                      QRect(0, 0, m_firstFrame.width(), y));
    for (const auto &strip : m_strips) {
        painter.drawImage(0, y, strip);
        y += strip.height();
    }
    if (!m_footer.isNull()) {
        painter.drawImage(0, y, m_footer);
    }
    painter.end();
    return thumbnail;
}
