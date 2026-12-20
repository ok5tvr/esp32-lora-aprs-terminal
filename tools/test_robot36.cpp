#include "services/robot36.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include <cstring>
#include "services/sstv_bmp.h"

namespace {
struct Receiver {
    int pairs = 0, expectedPairs = 120;
    static void pair(int row, const uint16_t* p, void* context) {
        auto& self = *static_cast<Receiver*>(context);
        if (!self.verifyPixels) return;
        assert(row == (self.pairs % self.expectedPairs) * 2);
        // Flat red rows and a blue patch on the right test chroma ordering,
        // timing, both rows, and the ESP32 display's RGB565 channel layout.
        for (int line = 0; line < 2; ++line) {
            if (self.checkGreen) {
                uint16_t green = p[line * 320 + 160];
                assert((green >> 11) < 3 && ((green >> 5) & 63) > 59 && (green & 31) < 3);
            }
            uint16_t red = p[line * 320 + 80], blue = p[line * 320 + 240];
            assert((red >> 11) >= 29 && ((red >> 5) & 63) < 4 && (red & 31) < 3);
            assert((blue >> 11) < 3 && ((blue >> 5) & 63) < 4 && (blue & 31) >= 29);
        }
        ++self.pairs;
    }
    Sstv::Robot36 decoder{pair, this};
    double elapsed = 0, phase = 0, clock = 1.0;
    int samples = 0;
    bool verifyPixels = true, checkGreen = false;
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
void checkMode(Sstv::Mode mode, unsigned code, double scan, bool manual) {
    Receiver r;
    r.expectedPairs = code == 12 ? 120 : 128;
    r.checkGreen = code != 12;
    r.clock = manual ? 0.999 : 1.001;
    if (manual) r.decoder = Sstv::Robot36(Receiver::pair, &r, mode);
    else r.vis(code);
    const bool scottie = code == 60 || code == 56;
    if (scottie) r.tone(1200,9);
    for (int i = 0; i < r.expectedPairs*2; ++i) {
        if (code == 12) {
            r.tone(1200,9); r.tone(1500,3);
            r.tone(1738,69); r.tone(1591,69);
            r.tone(1500,4.5); r.tone(1900,1.5);
            r.tone(2300,34.5); r.tone(1836,34.5);
            r.tone(2300,4.5); r.tone(1900,1.5);
            r.tone(1767,34.5); r.tone(2300,34.5);
        } else {
            if (!scottie) r.tone(1200,4.862);
            r.tone(1500,scottie ? 1.5 : .572);
            r.tone(1500,scan*.45); r.tone(2300,scan*.1); r.tone(1500,scan*.45);
            r.tone(1500,scottie ? 1.5 : .572);
            r.tone(1500,scan*.55); r.tone(2300,scan*.45);
            if (scottie) r.tone(1200,9);
            r.tone(1500,scottie ? 1.5 : .572);
            r.tone(2300,scan*.45); r.tone(1500,scan*.55);
            if (!scottie) r.tone(1500,.572);
        }
    }
    r.tone(1500,5);

    assert(r.decoder.mode() == mode && r.decoder.frames() == 1);
    assert(r.pairs == r.expectedPairs && r.decoder.rows() == 2*r.expectedPairs);
}

struct MemoryFile {
    std::vector<uint8_t> bytes;
    size_t cursor = 0;
    explicit operator bool() const { return true; }
    size_t size() const { return bytes.size(); }
    size_t write(const uint8_t* src, size_t count) {
        bytes.insert(bytes.end(), src, src + count);
        return count;
    }
    size_t read(uint8_t* dst, size_t count) {
        if (cursor + count > size()) return 0;
        memcpy(dst, bytes.data() + cursor, count);
        cursor += count;
        return count;
    }
};

void checkBmp(int height) {
    MemoryFile file;
    std::vector<uint16_t> image(320 * height), copy(image.size());
    for (size_t i = 0; i < image.size(); ++i) image[i] = uint16_t(i);
    image[320 * (height-1)] = 0xf800;
    assert(Sstv::Bmp::write(file, image.data(), height));
    assert(file.size() == image.size()*3 + 54);
    assert(file.bytes[54] == 0 && file.bytes[55] == 0 && file.bytes[56] == 255);
    assert(Sstv::Bmp::readHeight(file) == height);
    assert(Sstv::Bmp::readPixels(file, copy.data(), height) && image == copy);
    file.cursor = 0;
    file.bytes[30] = 1;
    assert(!Sstv::Bmp::readHeight(file));
    file.cursor = 0;
    file.bytes[30] = 0;
    file.bytes.pop_back();
    assert(!Sstv::Bmp::readHeight(file));
}

int main() {
    checkBmp(240);
    checkBmp(256);
    puts("BMP round trips and malformed file checks passed");
    using Sstv::Mode;
    for (int manual = 0; manual <= 1; ++manual) {
        checkMode(Mode::R72,12,138,manual);
        checkMode(Mode::M1,44,146.432,manual);
        checkMode(Mode::M2,40,73.216,manual);
        checkMode(Mode::S1,60,138.240,manual);
        checkMode(Mode::S2,56,88.064,manual);
    }
    puts("Robot72, Martin and Scottie automatic and manual reception passed");
    Receiver overrideVis;
    overrideVis.decoder = Sstv::Decoder(Receiver::pair, &overrideVis, Mode::M2);
    overrideVis.vis(8, true);
    overrideVis.tone(1200,5);
    assert(overrideVis.decoder.receiving() && overrideVis.decoder.mode() == Mode::M2);

    Receiver forced;
    forced.decoder = Sstv::Robot36(Receiver::pair, &forced, Mode::R36);
    for (int i = 0; i < 240; ++i) forced.line(i);
    forced.tone(1500,5);
    assert(forced.pairs == 120 && forced.decoder.frames() == 1);

    Receiver r;
    r.vis(99); r.tone(1200,9); assert(!r.decoder.receiving());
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
