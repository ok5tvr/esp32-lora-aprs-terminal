#include "services/robot36.h"

#include <algorithm>
#include <cmath>

namespace Sstv {
namespace {
constexpr int clampByte(int x) { return x < 0 ? 0 : (x > 255 ? 255 : x); }
bool near(float x, float center, float radius) { return std::fabs(x - center) <= radius; }
uint8_t intensity(float hz) { return clampByte(int((hz - 1500.f) * (255.f / 800.f) + 0.5f)); }
}

float Robot36::frequency(int16_t input) {
    // DC-block the carrier offset. Mix at Fs/4 and low-pass both quadratures
    // with a 15-tap Hamming-windowed sinc (1 kHz cutoff). The quadrature LO
    // has only four phases, so only one real multiply per tap is needed.
    highPass_ = 0.8f * highPass_ + (input - previousInput_);
    previousInput_ = input;
    history_[cursor_ & 15] = highPass_;
    constexpr float taps[] = {0.0024764f,-0.0016473f,-0.0152448f,-0.0266851f,
        0.0084948f,0.1184049f,0.2550898f,0.3182223f,0.2550898f,0.1184049f,
        0.0084948f,-0.0266851f,-0.0152448f,-0.0016473f,0.0024764f};
    float phase[4]{};
    for (unsigned k = 0; k < 15; ++k) {
        const unsigned j = cursor_ - k;
        phase[j & 3] += taps[k] * history_[j & 15];
    }
    ++cursor_;
    const float i = phase[0] - phase[2], q = phase[3] - phase[1];
    const float angle = std::atan2(q * prevI_ - i * prevQ_, i * prevI_ + q * prevQ_);
    prevI_ = i;
    prevQ_ = q;
    return Rate / 4.f + angle * 994.718394f; // Fs / (2*pi)
}

void Robot36::loseSync() {
    state_ = Search;
    leader_ = misses_ = ticks_ = votes_ = 0;
    row_ = 0;
}

void Robot36::sample(int16_t input) { tone(frequency(input)); }

void Robot36::tone(float hz) {
    if (state_ == Search) {
        if (near(hz, 1900, 110)) {
            leader_ = std::min(leader_ + 1, Rate);
            misses_ = 0;
        } else if (leader_ >= Rate / 6 && near(hz, 1200, 70)) {
            state_ = Vis;
            ticks_ = votes_ = 0;
        } else if (++misses_ > 9) {
            leader_ = misses_ = 0;
        }
        return;
    }
    // Half-samples give exact 30 ms VIS slots and 150 ms scan lines.
    ticks_ += 2;
    if (state_ == Image) { scan(hz); return; }
    constexpr int slotTicks = 375;
    const int slot = ticks_ / slotTicks, part = ticks_ % slotTicks;
    if (slot == 10) {
        state_ = Image;
        unconfirmedLines_ = 0;
        syncFound_ = false;
        row_ = nextY_ = nextC_ = syncVotes_ = correction_ = 0;
        ticks_ -= 10 * slotTicks;
        return;
    }
    // Start, seven LSB-first data bits (VIS 8), even parity, stop.
    const int expected = (slot == 0 || slot == 9) ? 1200 :
                         (slot == 4 || slot == 8) ? 1100 : 1300;
    if (part >= 90 && part < 285 && near(hz, expected, 65)) ++votes_;
    if (part >= 300 && part < 302) {
        if (votes_ < 58) { loseSync(); return; }
        votes_ = 0;
    }
}

void Robot36::scan(float hz) {
    // Use the trailing edge of the sync pulse to follow the sender's clock.
    // Only search around the predicted sync, never in the picture data.
    if (ticks_ < 156 && !syncFound_) {
        if (near(hz, 1200, 100)) ++syncVotes_;
        else if (hz > 1400 && syncVotes_ >= 22) {
            correction_ = std::max(-24, std::min(24, ticks_ - 113));
            syncFound_ = true;
        }
    }
    const int t = ticks_ - correction_;
    // Y starts at 12 ms and spans 88 ms. After the separator and porch,
    // alternate 44 ms Cr and Cb scans, each at half horizontal resolution.
    if (nextY_ < Width && (t - 150) * Width >= nextY_ * 1100 + 550)
        y_[row_ & 1][nextY_++] = intensity(hz);
    if (nextC_ < Width / 2 && (t - 1325) * (Width / 2) >= nextC_ * 550 + 275)
        chroma_[row_ & 1][nextC_++] = intensity(hz);
    if (t < 1875) return;
    // A brief fade can cost a few line pulses. On sustained loss, listen
    // for a new VIS header instead of counting noise as a finished image.
    if (syncFound_) unconfirmedLines_ = 0;
    else if (++unconfirmedLines_ >= 5) { loseSync(); return; }
    syncFound_ = false;
    if (row_ & 1) finishPair();
    ++row_;
    ticks_ = t - 1875;
    nextY_ = nextC_ = syncVotes_ = correction_ = 0;
    if (row_ == Height) {
        ++frames_;
        state_ = Search;
        leader_ = misses_ = 0;
    }
}

void Robot36::finishPair() {
    for (int x = 0; x < Width; ++x) {
        const int cr = chroma_[0][x / 2] - 128, cb = chroma_[1][x / 2] - 128;
        for (int r = 0; r < 2; ++r) {
            const int y = y_[r][x];
            const int red = clampByte(y + (359 * cr) / 256);
            const int green = clampByte(y - (88 * cb + 183 * cr) / 256);
            const int blue = clampByte(y + (454 * cb) / 256);
            rgb_[r * Width + x] = ((red & 248) << 8) | ((green & 252) << 3) | (blue >> 3);
        }
    }
    if (sink_) sink_(row_ - 1, rgb_, context_);
}
}
