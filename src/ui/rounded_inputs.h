#pragma once

#include "rounded_surface.h"

#include <QLineEdit>
#include <QPlainTextEdit>
#include <QTextDocument>

namespace UiSurface {
class TextField final : public QLineEdit
{
public:
    explicit TextField(QWidget *parent) : QLineEdit(parent)
    {
        setFrame(false);
        setStyleSheet(QStringLiteral("QLineEdit { background: transparent; border: none; padding: 4px 7px; }"));
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        {
            QPainter painter(this);
            draw(painter, rect(), 5, palette().base(), QPen(palette().link(), 1));
        }
        QLineEdit::paintEvent(event);
    }
};

class TextArea final : public QPlainTextEdit
{
public:
    TextArea(QWidget *parent, int padding, qreal radius) : QPlainTextEdit(parent), m_radius(radius)
    {
        setFrameShape(QFrame::NoFrame);
        setStyleSheet(QStringLiteral("QPlainTextEdit { background: transparent; border: none; }"));
        document()->setDocumentMargin(padding);
        viewport()->setAutoFillBackground(false);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        {
            QPainter painter(viewport());
            draw(painter, viewport()->rect(), m_radius, palette().base(), QPen(hasFocus() ? palette().link() : palette().mid(), 1));
        }
        QPlainTextEdit::paintEvent(event);
    }

    void scrollContentsBy(int x, int y) override
    {
        QPlainTextEdit::scrollContentsBy(x, y);
        viewport()->update();
    }

private:
    qreal m_radius;
};
}
