#pragma once

inline constexpr auto compactScrollBarStyle = R"(
    QScrollBar:vertical { background: transparent; border: none; width: 11px; margin: 4px 0; }
    QScrollBar::handle:vertical { background: palette(mid); border-radius: 4px;
        min-height: 26px; margin: 0 1px; }
    QScrollBar::handle:vertical:hover { background: palette(link); }
    QScrollBar::handle:vertical:pressed { background: palette(link); }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
        height: 0; background: transparent; border: none; }
    QScrollBar::up-arrow:vertical, QScrollBar::down-arrow:vertical { width: 0; height: 0; }
    QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
)";
