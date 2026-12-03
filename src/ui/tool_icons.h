#pragma once

#include <QIcon>

class QColor;
class QAbstractButton;

enum class ToolGlyph {
    Settings, Confirm, Cancel, Pin, Copy, Save, Remove,
    Text, Rectangle, Ellipse, Line, Arrow, ExtractText, Pointer, ScrollCapture, Stitch,
    Keyboard, Appearance, Info, Mosaic, FolderSave
};

QIcon toolIcon(ToolGlyph glyph, const QColor &color, int size = 18);
void setThemedToolIcon(QAbstractButton &button, ToolGlyph glyph, int size = 18);
void refreshThemedToolIcons();
QIcon applicationIcon();
