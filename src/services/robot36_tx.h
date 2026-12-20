#pragma once
#include <cstdint>

namespace Sstv::Tx {
constexpr unsigned HeaderUs = 910000;
constexpr unsigned EndUs = HeaderUs + 240 * 150000;

// RGB565 to full-range BT.601. The transmitter reads a fixed 320x240 snapshot.
inline int component(uint16_t pixel, int channel) {
    const int r = (pixel >> 11) * 255 / 31;
    const int g = ((pixel >> 5) & 63) * 255 / 63;
    const int b = (pixel & 31) * 255 / 31;
    if (!channel) return (77*r + 150*g + 29*b + 128) / 256;
    if (channel == 1) return 128 + (128*r - 107*g - 21*b) / 256;
    return 128 + (128*b - 43*r - 85*g) / 256;
}

inline unsigned tone(const uint16_t* pixels, unsigned us) {
    if (us < 610000) return us >= 300000 && us < 310000 ? 1200 : 1900;
    if (us < HeaderUs) {
        const unsigned slot = (us - 610000) / 30000;
        if (slot == 0 || slot == 9) return 1200;
        return slot == 4 || slot == 8 ? 1100 : 1300; // VIS 8, even parity
    }
    if (us >= EndUs) return 0;
    const unsigned row = (us - HeaderUs) / 150000;
    const unsigned t = (us - HeaderUs) % 150000;
    if (t < 9000) return 1200;
    if (t < 12000) return 1500;
    if (t < 100000) return 1500 + component(pixels[row*320 + (t-12000)/275], 0)*800/255;
    if (t < 104500) return row & 1 ? 2300 : 1500;
    if (t < 106000) return 1900;
    const auto* p = pixels + (row & ~1u)*320 + 2*((t-106000)/275);
    const int c = 1 + (row & 1);
    const int sum = component(p[0],c) + component(p[1],c) + component(p[320],c) + component(p[321],c);
    return 1500 + sum*200/255;
}
}
