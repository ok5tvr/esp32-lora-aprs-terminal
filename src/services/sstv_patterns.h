#pragma once
#include <cstdint>

namespace Sstv::Patterns {
enum Id { Bars, Gray, Grid, Count };

// Native RGB565 test charts. No SD card or image assets are needed.
inline uint16_t pixel(Id id, int x, int y) {
    constexpr uint16_t colors[] = {0xffff,0xffe0,0x07ff,0x07e0,0xf81f,0xf800,0x001f,0};
    if (id == Bars) {
        if (y < 180) return colors[x/40];
        if (y < 200) return colors[7-x/40];
        return x < 160 ? 0xf800 : 0x001f;
    }
    if (id == Gray) {
        const int v = y < 120 ? x*255/319 : (15-x/20)*17;
        return ((v>>3)<<11) | ((v>>2)<<5) | (v>>3);
    }
    const int dx = x-160, dy = y-120;
    const int radius2 = dx*dx + dy*dy;
    if (x < 3 || y < 3 || x >= 317 || y >= 237) return 0xffff;
    if (radius2 >= 96*96 && radius2 <= 100*100) return 0xffe0;
    if (dx >= -1 && dx <= 1) return 0x07ff;
    if (dy >= -1 && dy <= 1) return 0xf81f;
    return x%20 < 2 || y%20 < 2 ? 0xffff : 0x1082;
}
}
