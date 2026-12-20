#include "services/sstv_history.h"
#include "services/sstv_patterns.h"
#include "services/robot36_tx.h"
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
    int skip = 0, pending = 0;
    int16_t previous = 0;
    bool verifyPixels = true, checkGreen = false;
    void tone(double hz, double ms) {
        elapsed += Sstv::Robot36::Rate * ms * clock / 1000;
        while (samples < std::lround(elapsed)) {
            phase = std::fmod(phase + 2 * 3.141592653589793 * hz / Sstv::Robot36::Rate,
                              2 * 3.141592653589793);
            const int16_t value = int16_t(210 + 60 * std::sin(phase));
            if (skip) {
                --skip;
                ++pending;
            } else {
                if (pending) decoder.resumeAfterGap(pending,previous,value);
                pending = 0;
                decoder.sample(value);
                previous = value;
            }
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
    void line(int row, bool omitSync = false) {
        auto channel = [](int v) { return 1500 + v * (800.0/255); };
        tone(omitSync ? 1500 : 1200,9); tone(1500,3);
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
    bool seek(size_t offset) {
        if (offset > size()) return false;
        cursor = offset;
        return true;
    }
    size_t read(uint8_t* dst, size_t count) {
        if (cursor + count > size()) return 0;
        memcpy(dst, bytes.data() + cursor, count);
        cursor += count;
        return count;
    }
};

void checkBmp(int height, int width=320) {
    MemoryFile file;
    std::vector<uint16_t> image(width * height), copy(image.size());
    for (size_t i = 0; i < image.size(); ++i) image[i] = uint16_t(i);
    image[width * (height-1)] = 0xf800;
    assert(Sstv::Bmp::write(file, image.data(), height, width));
    assert(file.size() == image.size()*3 + 54);
    assert(file.bytes[54] == 0 && file.bytes[55] == 0 && file.bytes[56] == 255);
    int w = 0;
    assert(Sstv::Bmp::readHeight(file, &w) == height && w == width);
    assert(Sstv::Bmp::readPixels(file, copy.data(), height, width) && image == copy);
    file.cursor = 0;
    namespace H = Sstv::History;
    uint16_t thumb[H::Width*H::Height];
    uint8_t line[2400];
    assert(H::thumbnail(file,thumb,line));
    const int scaled = width*H::Height/height;
    for (int y=0;y<H::Height;++y) {
        int row = height-1-((2*(H::Height-y)-1)*height/(2*H::Height));
        for (int x=0;x<scaled;++x)
            assert(thumb[y*H::Width+(H::Width-scaled)/2+x] == image[row*width+(2*x+1)*width/(2*scaled)]);
    }
    file.cursor = 0;
    file.bytes[30] = 1;
    assert(!Sstv::Bmp::readHeight(file, &w));
    file.cursor = 0;
    file.bytes[30] = 0;
    file.bytes.pop_back();
    assert(!Sstv::Bmp::readHeight(file, &w));
}

void checkPd(Sstv::Mode mode, int code, int w, int h, double pixel, bool manual) {
    struct Result { int width, rows; } result{w,0};
    Receiver r;
    r.decoder = Sstv::Decoder([](int row, const uint16_t* p, void* context) {
        auto& out = *static_cast<Result*>(context);
        assert(row == out.rows);
        // Shared red chroma with two distinct luminance levels.
        for (int x : {out.width/4, out.width*3/4}) {
            assert((p[x] >> 11) >= 29 && (p[x] & 0x7ff) < 128);
            const auto v = p[out.width+x];
            assert((v >> 11) >= 29 && (v & 31) > 10 && ((v>>5)&63) > 20);
        }
        out.rows += 2;
    }, &result, manual ? mode : Sstv::Mode::Auto);
    if (!manual) r.vis(code);
    r.clock = manual ? .9998 : 1.0002;
    const double ms = pixel*w/1000;
    for (int y=0; y<h; y+=2) {
        r.tone(1200,20); r.tone(1500,2.08);
        r.tone(1738,ms); r.tone(2300,ms); r.tone(1767,ms); r.tone(2100,ms);
    }
    r.tone(1500,5);
    assert(result.rows == h && r.decoder.frames() == 1 && r.decoder.mode() == mode);
    assert(Sstv::format(mode).width == w);
}

void checkTx() {
    Receiver r;
    std::vector<uint16_t> image(320*240);
    for (unsigned i=0; i<image.size(); ++i) image[i] = i%320 < 160 ? 0xf800 : 0x001f;
    for (unsigned us=0; us<36910000; us+=80)
        r.tone(Sstv::Tx::tone(image.data(),us), .08);
    r.tone(1500,5);
    assert(!Sstv::Tx::tone(image.data(),36910000));
    assert(r.pairs == 120 && r.decoder.frames() == 1);
}

void checkPatterns() {
    using namespace Sstv::Patterns;
    assert(pixel(Bars,0,0) == 0xffff && pixel(Bars,319,0) == 0);
    assert(pixel(Bars,80,230) == 0xf800 && pixel(Bars,240,230) == 0x001f);
    assert(pixel(Gray,0,0) == 0 && pixel(Gray,319,0) == 0xffff);
    assert(pixel(Grid,160,20) == 0xffe0 && pixel(Grid,260,120) == 0xffe0);
    for (unsigned id=0; id<Count; ++id) {
        std::vector<uint16_t> image(320*240), copy(image.size());
        for (int y=0; y<240; ++y)
            for (int x=0; x<320; ++x) image[y*320+x] = pixel(Id(id),x,y);
        MemoryFile file;
        assert(Sstv::Bmp::write(file,image.data(),240));
        assert(Sstv::Bmp::readHeight(file) == 240);
        assert(Sstv::Bmp::readPixels(file,copy.data(),240) && image == copy);
    }
}

void checkFadedSync(double clock) {
    Receiver r;
    r.clock = clock;
    r.vis(8);
    for (int i=0; i<240; ++i) {
        r.line(i, i >= 60 && i < 68);
        if (i == 68) assert(r.decoder.receiving() && r.decoder.rows() >= 68);
    }
    r.tone(1500,5);
    assert(r.pairs == 120 && r.decoder.frames() == 1);
}

void checkSampleGaps(bool manual) {
    Receiver r;
    if (manual) r.decoder = Sstv::Decoder(Receiver::pair,&r,Sstv::Mode::R36);
    else r.vis(8);
    for (int i=0; i<240; ++i) {
        if (i == 32) r.skip = 250;     // 40 ms, longer than the old reset threshold
        if (i == 85) r.skip = 3125;    // 500 ms, crosses several row pairs
        if (i == 150) r.skip = 6250;   // one second
        r.line(i);
        if (i > 3 && i < 239) assert(r.decoder.receiving());
    }
    r.tone(1500,5);
    assert(r.pairs == 120 && r.decoder.frames() == 1);

    Receiver tail;
    tail.verifyPixels = false;
    tail.vis(8);
    for (int i=0; i<234; ++i) tail.line(i);
    tail.tone(1900,950);
    assert(!tail.decoder.receiving() && !tail.decoder.frames());

    Receiver lost;
    lost.vis(8);
    for (int i=0; i<10; ++i) lost.line(i);
    lost.decoder.resumeAfterGap(6251,0,0);
    assert(!lost.decoder.receiving() && !lost.decoder.frames());

    Receiver fade;
    fade.verifyPixels = false;
    fade.vis(8);
    for (int i=0; i<10; ++i) fade.line(i);
    fade.tone(1900,2000);
    assert(!fade.decoder.receiving() && !fade.decoder.frames());
    fade.vis(8);
    fade.tone(1200,9);
    assert(fade.decoder.receiving());
}

void checkHistory() {
    using namespace Sstv::History;
    auto scan = [](Entry boundary, bool backwards) {
        Page page;
        for (auto name : {"boot_9_a.bmp","20260815_140000_b.bmp","boot_20_a.bmp",
                          "20260815_140000_a.bmp","20260101_120000_a.bmp",
                          "20260815_150000_c.bmp","boot_1_a.bmp"})
            page.consider(name,boundary,backwards);
        return page;
    };
    auto a = scan({},false);
    assert(a.count==3 && !a.newer && a.older && a.rows[0].key==20260815150000ULL);
    auto b = scan(a.rows[2],false);
    assert(b.count==3 && b.newer && b.older && b.rows[1].key==20 && b.rows[2].key==9);
    auto c = scan(b.rows[2],false);
    assert(c.count==1 && c.newer && !c.older && c.rows[0].key==1);
    auto back = scan(c.rows[0],true);
    for (int i=0;i<3;++i) assert(!strcmp(back.rows[i].name,b.rows[i].name));
    back = scan(b.rows[0],true);
    assert(!back.newer && back.older);
    for (int i=0;i<3;++i) assert(!strcmp(back.rows[i].name,a.rows[i].name));
}

int main() {
    checkHistory();
    checkFadedSync(1.0);
    checkFadedSync(.999);
    checkFadedSync(1.001);
    checkSampleGaps(true);
    checkSampleGaps(false);
    puts("Robot36 sync fades, sample gaps and sustained loss passed");
    checkPatterns();
    puts("Built-in test pictures passed");
    checkTx();
    puts("Robot36 TX to RX passed");
    checkBmp(616,800);
    checkBmp(496,640);
    checkBmp(400,512);
    checkBmp(240);
    checkBmp(256);
    puts("BMP round trips and malformed file checks passed");
    using Sstv::Mode;
    for (int manual = 0; manual <= 1; ++manual) {
        checkPd(Mode::PD50,93,320,256,286,manual);
        checkPd(Mode::PD90,99,320,256,532,manual);
        checkPd(Mode::PD120,95,640,496,190,manual);
        checkPd(Mode::PD160,98,512,400,382,manual);
        checkPd(Mode::PD180,96,640,496,286,manual);
        checkPd(Mode::PD240,97,640,496,382,manual);
        checkPd(Mode::PD290,94,800,616,286,manual);
        checkMode(Mode::R72,12,138,manual);
        checkMode(Mode::M1,44,146.432,manual);
        checkMode(Mode::M2,40,73.216,manual);
        checkMode(Mode::S1,60,138.240,manual);
        checkMode(Mode::S2,56,88.064,manual);
    }
    puts("PD, Robot72, Martin and Scottie automatic and manual reception passed");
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
    r.vis(127); r.tone(1200,9); assert(!r.decoder.receiving());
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
