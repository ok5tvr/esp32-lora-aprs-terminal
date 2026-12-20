#pragma once

#include <cstdint>

namespace Sstv {

// Accepts uniformly spaced signed audio/discriminator samples. The sink runs
// synchronously and receives two rows of native RGB565 pixels per call.
class Robot36 {
public:
    static constexpr int Rate = 6250, Width = 320, Height = 240;
    using Sink = void (*)(int firstRow, const uint16_t* pixels, void* context);
    Robot36(Sink sink, void* context) : sink_(sink), context_(context) {}
    void sample(int16_t input);
    void loseSync();
    bool receiving() const { return state_ == Image; }
    int rows() const { return row_; }
    unsigned frames() const { return frames_; }

private:
    enum { Search, Vis, Image } state_ = Search;
    Sink sink_;
    void* context_;
    float previousInput_ = 0, highPass_ = 0, history_[16]{}, prevI_ = 0, prevQ_ = 0;
    unsigned cursor_ = 0;
    int leader_ = 0, misses_ = 0, ticks_ = 0, votes_ = 0;
    int row_ = 0, nextY_ = 0, nextC_ = 0, syncVotes_ = 0, correction_ = 0;
    unsigned unconfirmedLines_ = 0;
    bool syncFound_ = false;
    unsigned frames_ = 0;
    uint8_t y_[2][Width]{}, chroma_[2][Width / 2]{};
    uint16_t rgb_[2 * Width]{};

    float frequency(int16_t input);
    void tone(float hz);
    void scan(float hz);
    void finishPair();
};

}
