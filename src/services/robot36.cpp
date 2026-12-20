#include "services/robot36.h"

#include <algorithm>
#include <cmath>

namespace Sstv {
namespace {
constexpr int clampByte(int x) { return x < 0 ? 0 : (x > 255 ? 255 : x); }
bool near(float x, float center, float radius) { return std::fabs(x - center) <= radius; }
uint8_t intensity(float hz) { return clampByte(int((hz - 1500.f) * (255.f / 800.f) + 0.5f)); }
}

float Decoder::frequency(int16_t input) {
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

void Decoder::loseSync() {
    state_ = Search;
    pulse_ = 0;
    leader_ = misses_ = ticks_ = votes_ = 0;
    row_ = 0;
}

void Decoder::sample(int16_t input) { tone(frequency(input)); }

void Decoder::resumeAfterGap(unsigned missing, int16_t previous, int16_t current) {
    // A long linear ramp contains no useful FM. Keep the line clock running
    // and leave missing pixels at the previous same-parity row's values.
    if (receiving() && mode_ == Mode::R36 && missing > 8 && missing <= Rate) {
        edgeVotes_ = 0;
        syncVotes_ = 0;
        for (unsigned i = 0; i < missing && receiving(); ++i) {
            ticks_ += 2;
            scan(0.f, false);
        }
    } else if (missing > 125) {
        loseSync();
    } else {
        for (unsigned k = 1; k <= missing; ++k)
            sample(previous + (int(current) - previous) * int(k) / int(missing + 1));
    }
}

void Decoder::tone(float hz) {
    if (state_ == Search) {
        // Forced reception can also lock onto a line without a VIS header.
        if (selected_ != Mode::Auto) {
            if (near(hz, 1200, 90)) pulse_ = std::min(pulse_ + 1, 150);
            else if (hz > 1400) {
                const bool martin = selected_ == Mode::M1 || selected_ == Mode::M2;
                const bool pdMode = selected_ >= Mode::PD50;
                if (pulse_ >= (pdMode ? 100 : martin ? 20 : 40) &&
                    pulse_ <= (pdMode ? 145 : martin ? 40 : 75)) {
                    start(selected_, pdMode ? 20000 : martin ? 4862 : 9000);
                    return;
                }
                pulse_ = 0;
            } else if (hz < 1050) pulse_ = 0;
        }
        if (near(hz, 1900, 110)) {
            leader_ = std::min(leader_ + 1, Rate);
            misses_ = 0;
        } else if (leader_ >= Rate / 6 && near(hz, 1200, 70)) {
            state_ = Vis;
            ticks_ = votes_ = ones_ = vis_ = 0;
        } else if (++misses_ > 9) {
            leader_ = misses_ = 0;
        }
        return;
    }
    // Half-samples give exact 30 ms VIS slots and 150 ms scan lines.
    if (state_ == Image && mode_ != Mode::R36) { scanColor(hz); return; }
    ticks_ += 2;
    if (state_ == Image) { scan(hz); return; }
    constexpr int slotTicks = 375;
    const int slot = ticks_ / slotTicks, part = ticks_ % slotTicks;
    if (slot == 10) {
        Mode found = selected_;
        if (found == Mode::Auto && !__builtin_parity(vis_)) {
            for (unsigned i = 1; i <= unsigned(LastMode); ++i)
                if (format(Mode(i)).vis == int(vis_ & 127)) found = Mode(i);
        }
        if (found == Mode::Auto) { loseSync(); return; }
        start(found, (ticks_ - 10 * slotTicks) * 80);
        return;
    }
    const bool framing = slot == 0 || slot == 9;
    if (part >= 90 && part < 285) {
        if (near(hz, framing ? 1200 : 1300, 65)) ++votes_;
        if (!framing && near(hz, 1100, 65)) ++ones_;
    }
    if (part >= 300 && part < 302) {
        if (std::max(votes_, ones_) < 58 && (framing || selected_ == Mode::Auto)) {
            loseSync(); return;
        }
        if (ones_ > votes_) vis_ |= 1u << (slot - 1);
        votes_ = ones_ = 0;
    }
}

void Decoder::start(Mode mode, int offsetUs) {
    state_ = Image;
    mode_ = mode;
    if (mode == Mode::R36) {
        tracking36_ = false;
        edgeVotes_ = 0;
        for (auto& line : y_) std::fill_n(line, Width, 0);
        for (auto& line : chroma_) std::fill_n(line, Width / 2, 128);
    }
    ticks_ = offsetUs / 80;
    // Scottie has an extra initial sync before the first green channel.
    elapsedUs_ = offsetUs - (mode >= Mode::S1 && mode <= Mode::S2 ? 9000 : 0);
    unconfirmedLines_ = 0;
    syncFound_ = offsetUs >= 4000 && elapsedUs_ > 0;
    row_ = nextY_ = nextC_ = syncVotes_ = correction_ = pulse_ = 0;
    std::fill_n(column_, 4, 0);
}

void Decoder::scanColor(float hz) {
    // Keep fractional sample remainders across lines (160 us/sample).
    elapsedUs_ += 1000000 / Rate;
    const auto& spec = format(mode_);
    const int syncEnd = spec.syncEndUs;
    if (!syncFound_ && elapsedUs_ >= syncEnd - 10500 && elapsedUs_ < syncEnd + 2400) {
        if (near(hz, 1200, 100)) ++syncVotes_;
        else if (hz > 1400 && syncVotes_ >= 16) {
            elapsedUs_ = syncEnd;
            syncFound_ = true;
        }
    }
    // PD sends Y0, Cr, Cb, Y1 after a 20 ms sync and 2.08 ms porch.
    // Other modes send Y/Cr/Cb (Robot72) or green/blue/red.
    const bool paired = spec.pixelUs != 0;
    const int w = spec.width;
    for (int c = 0; c < (paired ? 4 : 3); ++c) {
        int& x = column_[c];
        const int duration = paired ? spec.pixelUs * w : spec.durationUs[c];
        const int start = paired ? 22080 + c * duration : spec.startUs[c];
        if (x < w && (elapsedUs_ - start) * w >= (2*x + 1) * duration / 2)
            channels_[c][x++] = intensity(hz);
    }
    if (elapsedUs_ < spec.lineUs) return;
    if (syncFound_) unconfirmedLines_ = 0;
    else if (++unconfirmedLines_ >= 5) { loseSync(); return; }
    for (int line = 0; line < (paired ? 2 : 1); ++line) {
        for (int x = 0; x < w; ++x) {
            int g = channels_[0][x], b = channels_[1][x], r = channels_[2][x];
            if (paired || mode_ == Mode::R72) {
                const int y = line ? channels_[3][x] : g;
                const int cr = b - 128, cb = r - 128;
                r = clampByte(y + 359 * cr / 256);
                g = clampByte(y - (88 * cb + 183 * cr) / 256);
                b = clampByte(y + 454 * cb / 256);
            }
            rgb_[(row_ & 1) * w + x] = ((r & 248) << 8) | ((g & 252) << 3) | (b >> 3);
        }
        if ((row_ & 1) && sink_) sink_(row_ - 1, rgb_, context_);
        ++row_;
    }
    elapsedUs_ -= spec.lineUs;
    syncFound_ = false;
    syncVotes_ = 0;
    std::fill_n(column_, 4, 0);
    if (row_ == spec.height) {
        ++frames_;
        state_ = Search;
        leader_ = misses_ = 0;
    }
}

void Decoder::scan(float hz, bool valid) {
    // Use the trailing edge of the sync pulse to follow the sender's clock.
    // Only search around the predicted sync, never in the picture data.
    if (ticks_ < 164 && !syncFound_) {
        // Require a stable transition into the porch. An isolated spike
        // inside the sync pulse must not advance the entire line.
        if (near(hz, 1200, 100)) ++syncVotes_;
        if (hz > 1400 && syncVotes_ >= 22 && ticks_ >= 89) {
            if (++edgeVotes_ == 3) {
                correction_ = std::max(-24, std::min(24, ticks_ - 4 - 113));
                syncFound_ = true;
            }
        } else edgeVotes_ = 0;
    }
    const int t = ticks_ - correction_;
    // Y starts at 12 ms and spans 88 ms. After the separator and porch,
    // alternate 44 ms Cr and Cb scans, each at half horizontal resolution.
    if (nextY_ < Width && (t - 150) * Width >= nextY_ * 1100 + 550) {
        if (valid) y_[row_ & 1][nextY_] = intensity(hz);
        ++nextY_;
    }
    if (nextC_ < Width / 2 && (t - 1325) * (Width / 2) >= nextC_ * 550 + 275) {
        if (valid) chroma_[row_ & 1][nextC_] = intensity(hz);
        ++nextC_;
    }
    if (t < 1875) return;
    // Keep acquisition strict. Once locked, bridge up to 11 missing
    // syncs at the nominal 150 ms period without restarting at row zero.
    if (syncFound_) {
        if (row_ > 0 && unconfirmedLines_ == 0) tracking36_ = true;
        unconfirmedLines_ = 0;
    } else if (++unconfirmedLines_ >= (tracking36_ ? 12u : 5u) ||
               (row_ == Height - 1 && unconfirmedLines_ >= 5)) {
        loseSync();
        return;
    }
    syncFound_ = false;
    edgeVotes_ = 0;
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

void Decoder::finishPair() {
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
