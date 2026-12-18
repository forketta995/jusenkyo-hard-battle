#pragma once

#include "snes_frame.h"

#include <algorithm>

inline bool both_health_bars_visible(const SnesFrame &frame) {
    const auto bar_fill = [](uint32_t pixel) {
        const unsigned red = (pixel >> 16) & 0xFF;
        const unsigned green = (pixel >> 8) & 0xFF;
        const unsigned blue = pixel & 0xFF;
        return red >= 192 && green >= 96 && green <= 224 && blue < 128;
    };
    for (int y = 12; y < 44; ++y) {
        const auto row = frame.pixels.begin() + y * SnesFrame::width;
        if (std::count_if(row + 20, row + 106, bar_fill) >= 60 &&
            std::count_if(row + 150, row + 236, bar_fill) >= 60) {
            return true;
        }
    }
    return false;
}
