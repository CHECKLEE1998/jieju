#pragma once

#include "ui/tool_icons.h"

#include <QSet>
#include <QString>

#include <array>

namespace CaptureToolbarSettings {
enum class Tool {
    Pointer, Text, Rectangle, Ellipse, Line, Mosaic, Arrow, ExtractText,
    ColorPicker, Scroll, Pin, DownloadPng, SaveToDirectory, Cancel, Confirm, Continue, Count
};

struct Item {
    const char *id;
    ToolGlyph glyph;
    const char *title;
    const char *hint = nullptr;
    bool configurable = true;
    bool initiallyVisible = true;

    QString label() const;
    QString toolTip() const;
};

using Items = std::array<Item, static_cast<std::size_t>(Tool::Count)>;
const Items &items();
const Item &item(Tool tool);
QSet<Tool> visibleTools();
bool setVisible(Tool tool, bool visible);
}
