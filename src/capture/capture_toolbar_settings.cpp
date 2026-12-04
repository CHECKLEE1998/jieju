#include "capture_toolbar_settings.h"

#include <QCoreApplication>
#include <QSettings>
#include <QVariant>

namespace CaptureToolbarSettings {
namespace {
constexpr Items toolbarItems{{
    {"pointerAnnotation", ToolGlyph::Pointer, QT_TRANSLATE_NOOP("SelectionOverlay", "指针"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "选择、移动或缩放标注")},
    {"textAnnotation", ToolGlyph::Text, QT_TRANSLATE_NOOP("SelectionOverlay", "文字"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "添加文字")},
    {"rectangleAnnotation", ToolGlyph::Rectangle, QT_TRANSLATE_NOOP("SelectionOverlay", "矩形"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "绘制矩形")},
    {"ellipseAnnotation", ToolGlyph::Ellipse, QT_TRANSLATE_NOOP("SelectionOverlay", "椭圆"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "绘制椭圆（按住 Shift 绘制正圆）")},
    {"lineAnnotation", ToolGlyph::Line, QT_TRANSLATE_NOOP("SelectionOverlay", "线条"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "绘制线条")},
    {"mosaicSelection", ToolGlyph::Mosaic, QT_TRANSLATE_NOOP("SelectionOverlay", "马赛克"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "马赛克与自动打码")},
    {"arrowAnnotation", ToolGlyph::Arrow, QT_TRANSLATE_NOOP("SelectionOverlay", "箭头"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "绘制箭头（先点尾部，再点尖端）")},
    {"extractSelectionText", ToolGlyph::ExtractText, QT_TRANSLATE_NOOP("SelectionOverlay", "提取文字")},
    {"colorPickerSelection", ToolGlyph::ColorPicker, QT_TRANSLATE_NOOP("SelectionOverlay", "配色拾取"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "配色拾取（单击或 C）")},
    {"scrollSelection", ToolGlyph::ScrollCapture, QT_TRANSLATE_NOOP("SelectionOverlay", "长截图")},
    {"pinSelection", ToolGlyph::Pin, QT_TRANSLATE_NOOP("SelectionOverlay", "贴到桌面"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "贴到桌面（P）")},
    {"downloadSelection", ToolGlyph::Save, QT_TRANSLATE_NOOP("SelectionOverlay", "下载 PNG"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "下载 PNG（Ctrl+S）")},
    {"saveSelectionToDirectory", ToolGlyph::FolderSave, QT_TRANSLATE_NOOP("SelectionOverlay", "存储到指定目录")},
    {"cancelSelection", ToolGlyph::Cancel, QT_TRANSLATE_NOOP("SelectionOverlay", "取消截图"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "取消截图（Esc）"), false},
    {"confirmSelection", ToolGlyph::Confirm, QT_TRANSLATE_NOOP("SelectionOverlay", "确认并复制截图"),
     QT_TRANSLATE_NOOP("SelectionOverlay", "确认并复制截图（Enter）"), false},
    {"continueSelection", ToolGlyph::ChevronRight, QT_TRANSLATE_NOOP("SelectionOverlay", "保留并继续"),
     nullptr, true, false},
}};

QString key(const Item &item)
{
    return QStringLiteral("capture/toolbar/") + QLatin1String(item.id);
}
}

QString Item::label() const
{
    return QCoreApplication::translate("SelectionOverlay", title);
}

QString Item::toolTip() const
{
    return QCoreApplication::translate("SelectionOverlay", hint ? hint : title);
}

const Items &items()
{
    return toolbarItems;
}

const Item &item(Tool tool)
{
    return toolbarItems[static_cast<std::size_t>(tool)];
}

QSet<Tool> visibleTools()
{
    QSettings settings;
    settings.setFallbacksEnabled(false);
    QSet<Tool> visible;
    for (std::size_t i = 0; i < toolbarItems.size(); ++i) {
        const auto &entry = toolbarItems[i];
        if (!entry.configurable || settings.value(key(entry), entry.initiallyVisible).toBool()) {
            visible.insert(static_cast<Tool>(i));
        }
    }
    return visible;
}

bool setVisible(Tool tool, bool visible)
{
    const auto &entry = item(tool);
    if (!entry.configurable) {
        return false;
    }
    QSettings settings;
    settings.setFallbacksEnabled(false);
    const auto setting = key(entry);
    const auto previous = settings.value(setting);
    if (settings.status() != QSettings::NoError) {
        return false;
    }
    settings.setValue(setting, visible);
    settings.sync();
    if (settings.status() == QSettings::NoError) {
        return true;
    }
    if (previous.isValid()) {
        settings.setValue(setting, previous);
    } else {
        settings.remove(setting);
    }
    settings.sync();
    return false;
}
}
