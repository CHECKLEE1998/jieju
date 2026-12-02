#pragma once

#include <QImage>
#include <QList>

class ScrollStitcher
{
public:
    enum class FrameResult { Started, Appended, Unchanged, Upward, NoOverlap, LimitReached, Invalid };

    FrameResult addFrame(const QImage &frame);
    QSize size() const;
    QImage image() const;
    QImage preview(const QSize &bounds) const;

private:
    QImage m_firstFrame;
    QImage m_footer;
    QList<quint64> m_lastRows;
    QList<QImage> m_strips;
    int m_height = 0;
    int m_headerHeight = 0;
};
