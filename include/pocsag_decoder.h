#pragma once

#include <cstddef>
#include <cstdint>

namespace Pocsag {

constexpr uint32_t SyncWord = 0x7CD215D8;
constexpr uint32_t IdleWord = 0x7A89C197;
constexpr uint32_t MaxRic = 0x1FFFFF;
constexpr uint32_t Baud = 1200;

struct Page {
    uint32_t ric = 0;
    uint8_t function = 0;
    char text[161] = {};
    bool truncated = false;
};

struct DecoderStats {
    uint32_t batches = 0;
    uint32_t corrected = 0;
    uint32_t invalid = 0;
};

class Decoder {
public:
    using Receiver = void (*)(const Page&);

    explicit Decoder(Receiver receiver) : receiver_(receiver) {}
    void pushBit(bool level);
    void gap();
    void reset();
    const DecoderStats& stats() const { return stats_; }

private:
    void word(uint32_t value);
    void append(uint32_t value);
    void finish();

    Receiver receiver_;
    DecoderStats stats_;
    Page page_;
    uint32_t shift_ = 0;
    unsigned bits_ = 0;
    unsigned slot_ = 0;
    unsigned alternating_ = 0;
    unsigned syncWindow_ = 0;
    unsigned symbol_ = 0;
    unsigned symbolBits_ = 0;
    std::size_t length_ = 0;
    bool previous_ = false;
    bool inverted_ = false;
    bool locked_ = false;
    bool addressed_ = false;
    bool ended_ = false;
};

// Converts intervals between DATA transitions to bits. A long idle interval
// clears framing without inventing an unknown number of payload bits.
class EdgeDecoder {
public:
    explicit EdgeDecoder(Decoder::Receiver receiver) : decoder_(receiver) {}
    void edge(uint32_t microseconds, bool level);
    void idle(uint32_t microseconds);
    void reset();
    const DecoderStats& stats() const { return decoder_.stats(); }

private:
    Decoder decoder_;
    uint32_t lastEdge_ = 0;
    bool level_ = false;
    bool haveEdge_ = false;
};

}  // namespace Pocsag
