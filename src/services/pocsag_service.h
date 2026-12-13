#pragma once

#include "pocsag_decoder.h"

namespace Pocsag {

enum class Error { None, RadioBusy, RadioInit, CaptureInit };
constexpr float FrequencyMHz = 439.9875f;
constexpr unsigned HistorySize = 10;

struct State {
    Page pages[HistorySize];
    DecoderStats stats;
    Error error = Error::None;
    uint32_t revision = 0;
    uint32_t drops = 0;
    unsigned count = 0;
    uint32_t filterRic = 0;
    bool filterEnabled = false;
    bool active = false;
};

const State& state();
void busy();
bool begin();
void stop();
void update();
void setFilter(bool enabled, uint32_t ric);

}  // namespace Pocsag
