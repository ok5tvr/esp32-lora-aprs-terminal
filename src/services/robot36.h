#pragma once

#include <cstdint>

namespace Sstv {

enum class Mode : uint8_t { Auto, R36, R72, M1, M2, S1, S2, PD50, PD90, PD120, PD160, PD180, PD240, PD290 };
constexpr Mode LastMode = Mode::PD290;
struct Format {
    const char* name;
    int vis, height;
    // Timings in microseconds, relative to line start. Robot36 uses its
    // original half-sample clock and alternating chroma scans instead.
    int lineUs, syncEndUs, startUs[3], durationUs[3];
    int width = 320;
    int pixelUs = 0;
};
constexpr Format pd(const char* name, int vis, int w, int h, int pixelUs) {
    return {name, vis, h, 22080 + 4*w*pixelUs, 20000, {}, {}, w, pixelUs};
};
inline const Format& format(Mode mode) {
    static constexpr Format formats[] = {
        {"Auto", -1, 0, 0, 0, {}, {}},
        {"Robot36", 8, 240, 150000, 9000, {}, {}},
        {"Robot72", 12, 240, 300000, 9000, {12000,156000,231000}, {138000,69000,69000}},
        {"Martin M1", 44, 256, 446446, 4862, {5434,152438,299442}, {146432,146432,146432}},
        {"Martin M2", 40, 256, 226798, 4862, {5434,79222,153010}, {73216,73216,73216}},
        {"Scottie S1", 60, 256, 428220, 288480, {1500,141240,289980}, {138240,138240,138240}},
        {"Scottie S2", 56, 256, 277692, 188128, {1500,91064,189628}, {88064,88064,88064}},
        pd("PD50", 93, 320, 256, 286),
        pd("PD90", 99, 320, 256, 532),
        pd("PD120", 95, 640, 496, 190),
        pd("PD160", 98, 512, 400, 382),
        pd("PD180", 96, 640, 496, 286),
        pd("PD240", 97, 640, 496, 382),
        pd("PD290", 94, 800, 616, 286)
    };
    return formats[unsigned(mode)];
}

// Accepts uniformly spaced signed audio/discriminator samples. The sink runs
// synchronously and receives two rows of native RGB565 pixels per call.
class Decoder {
public:
    static constexpr int Rate = 6250, Width = 320, Height = 240;
    using Sink = void (*)(int firstRow, const uint16_t* pixels, void* context);
    Decoder(Sink sink, void* context, Mode selected = Mode::Auto)
        : sink_(sink), context_(context), selected_(selected) {}
    Mode mode() const { return mode_; }
    void sample(int16_t input);
    void loseSync();
    void resumeAfterGap(unsigned missing, int16_t previous, int16_t current);
    bool receiving() const { return state_ == Image; }
    int rows() const { return row_; }
    unsigned frames() const { return frames_; }

private:
    enum { Search, Vis, Image } state_ = Search;
    Sink sink_;
    void* context_;
    Mode selected_, mode_ = Mode::Auto;
    unsigned vis_ = 0;
    int ones_ = 0, pulse_ = 0, elapsedUs_ = 0;
    int column_[4]{};
    uint8_t channels_[4][800]{};
    void start(Mode mode, int offsetUs);
    void scanColor(float hz);
    float previousInput_ = 0, highPass_ = 0, history_[16]{}, prevI_ = 0, prevQ_ = 0;
    unsigned cursor_ = 0;
    int leader_ = 0, misses_ = 0, ticks_ = 0, votes_ = 0;
    int row_ = 0, nextY_ = 0, nextC_ = 0, syncVotes_ = 0, correction_ = 0;
    unsigned unconfirmedLines_ = 0;
    bool syncFound_ = false;
    bool tracking36_ = false;
    int edgeVotes_ = 0;
    unsigned frames_ = 0;
    uint8_t y_[2][Width]{}, chroma_[2][Width / 2]{};
    uint16_t rgb_[2 * 800]{};

    float frequency(int16_t input);
    void tone(float hz);
    void scan(float hz, bool valid = true);
    void finishPair();
};

// Source compatibility with the original Robot36 receiver.
using Robot36 = Decoder;
}
