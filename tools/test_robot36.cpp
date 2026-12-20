#include "services/robot36.h"
#include <cassert>
#include <cmath>
#include <cstdio>

namespace {
struct Receiver {
    int pairs = 0;
    static void pair(int row, const uint16_t* p, void* context) {
        auto& self = *static_cast<Receiver*>(context);
        if (!self.verifyPixels) return;
        assert(row == (self.pairs % 120) * 2);
        // Flat red rows and a blue patch on the right test chroma ordering,
        // timing, both rows, and the ESP32 display's RGB565 channel layout.
        for (int line = 0; line < 2; ++line) {
            uint16_t red = p[line * 320 + 80], blue = p[line * 320 + 240];
            assert((red >> 11) >= 29 && ((red >> 5) & 63) < 4 && (red & 31) < 3);
            assert((blue >> 11) < 3 && ((blue >> 5) & 63) < 4 && (blue & 31) >= 29);
        }
        ++self.pairs;
    }
    Sstv::Robot36 decoder{pair, this};
    double elapsed = 0, phase = 0, clock = 1.0;
    int samples = 0;
    bool verifyPixels = true;
    void tone(double hz, double ms) {
        elapsed += Sstv::Robot36::Rate * ms * clock / 1000;
        while (samples < std::lround(elapsed)) {
            phase = std::fmod(phase + 2 * 3.141592653589793 * hz / Sstv::Robot36::Rate,
                              2 * 3.141592653589793);
            decoder.sample(int16_t(210 + 60 * std::sin(phase)));
            ++samples;
        }
    }
    void vis(unsigned mode, bool badParity = false) {
        tone(1900,300); tone(1200,10); tone(1900,300); tone(1200,30);
        unsigned parity = badParity;
        for (int bit = 0; bit < 7; ++bit) {
            const unsigned v = (mode >> bit) & 1;
            parity ^= v;
            tone(v ? 1100 : 1300,30);
        }
        tone(parity ? 1100 : 1300,30); tone(1200,30);
    }
    void line(int row) {
        auto channel = [](int v) { return 1500 + v * (800.0/255); };
        tone(1200,9); tone(1500,3);
        tone(channel(76),44); tone(channel(29),44);
        tone(row & 1 ? 2300 : 1500,4.5); tone(1900,1.5);
        tone(channel(row & 1 ? 85 : 255),22); tone(channel(row & 1 ? 255 : 107),22);
    }
};
}
int main() {
    Receiver r;
    r.vis(12); r.tone(1200,9); assert(!r.decoder.receiving());
    r.vis(8,true); r.tone(1200,9); assert(!r.decoder.receiving());
    r.vis(8); r.tone(1200,9); assert(r.decoder.receiving());
    r.verifyPixels = false;
    r.tone(1900,1100);
    assert(!r.decoder.receiving() && !r.decoder.frames());
    r.verifyPixels = true;
    r.clock = 1.001;
    r.vis(8);
    for (int i = 0; i < 240; ++i) r.line(i);
    r.tone(1500,3);
    assert(r.pairs == 120 && r.decoder.frames() == 1 && !r.decoder.receiving());
    puts("Robot36 VIS, parity, reacquisition, timing and RGB565 passed");
}
