#pragma once

#include <QIcon>

class QColor;

enum class ToolGlyph {
    Settings, Confirm, Cancel, Pin, Copy, Save, Remove,
    Text, Rectangle, Ellipse, Line, Arrow, ExtractText, Pointer, ScrollCapture, Stitch
};

QIcon toolIcon(ToolGlyph glyph, const QColor &color, int size = 18);
QIcon applicationIcon();
