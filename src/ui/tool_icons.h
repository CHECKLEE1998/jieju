#pragma once

#include <QIcon>

class QColor;
class QAbstractButton;

enum class ToolGlyph {
    Settings, Confirm, Cancel, Pin, Copy, Save, Remove,
    Text, Rectangle, Ellipse, Line, Arrow, ExtractText, Pointer, ScrollCapture, Stitch,
    Keyboard, Appearance, Info, Mosaic, FolderSave, Grip, Add, Help, Folder, ChevronLeft, ChevronRight, ColorPicker
};

inline constexpr int toolIconSize = 24;
inline constexpr qreal toolIconStroke = 1.5;

QIcon toolIcon(ToolGlyph glyph, const QColor &color, int size = toolIconSize);
void setThemedToolIcon(QAbstractButton &button, ToolGlyph glyph, int size = toolIconSize);
void refreshThemedToolIcons();
QIcon applicationIcon();
