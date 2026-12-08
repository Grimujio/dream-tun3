#pragma once
#include "interface_plane.hpp"
#include <algorithm>
#include <stdexcept>
#include <string>
#include <vector>

namespace tt {
inline int interfaceTextWidth(const std::string& text) {
    int width = 0;
    for(const unsigned glyph : utf8Glyphs(text)) width += glyph < 0x10080 ? 8 : 16;
    return width;
}

inline void drawEndingPrompt(const Content& content, std::vector<uint32_t>& pixels, unsigned playthrough,
                             bool nextCycleAvailable) {
    if(pixels.size() != 320u * 224u) throw std::runtime_error("Ending prompt requires a 320x224 frame");
    constexpr int panelTop = 168;
    constexpr int panelWidth = 320;
    constexpr uint32_t background = 0x080808, separator = 0x9a7420, titleInk = 0xffdf66, promptInk = 0xffffff;
    std::fill(pixels.begin() + panelTop * panelWidth, pixels.end(), background);
    std::fill(pixels.begin() + panelTop * panelWidth, pixels.begin() + (panelTop + 1) * panelWidth, separator);

    const std::string title = "当前：第" + std::to_string(playthrough) + "周目";
    panelUtf8Line(content, pixels, title, (panelWidth - interfaceTextWidth(title)) / 2, 173, panelWidth, titleInk);
    if(nextCycleAvailable) {
        const std::string confirm = "确认：进入下一周目", cancel = "取消：返回标题";
        panelUtf8Line(content, pixels, confirm, 24, 196, 176, promptInk);
        panelUtf8Line(content, pixels, cancel, 184, 196, panelWidth, promptInk);
    } else {
        const std::string message = "已达第五周目上限，确认或取消返回标题";
        panelUtf8Line(content, pixels, message, (panelWidth - interfaceTextWidth(message)) / 2, 196, panelWidth,
                      promptInk);
    }
}
}
