#include "pocsag_decoder.h"

namespace Pocsag {
namespace {

// ITU-R M.584-2, Annex 1. The BCH remainder and overall even parity
// form an 11-bit syndrome for the extended (32,21) codeword.
uint16_t syndrome(uint32_t value) {
    constexpr uint32_t polynomial = 0x769;
    uint32_t remainder = value >> 1;
    for (int bit = 30; bit >= 10; --bit) {
        if (remainder & (uint32_t{1} << bit)) remainder ^= polynomial << (bit - 10);
    }
    return static_cast<uint16_t>((remainder << 1) | __builtin_parity(value));
}

bool correct(uint32_t& word, uint16_t error) {
    static const auto single = [] {
        struct Table { uint16_t values[32]; };
        Table table{};
        for (unsigned i = 0; i < 32; ++i) table.values[i] = syndrome(uint32_t{1} << i);
        return table;
    }();

    for (unsigned i = 0; i < 32; ++i) {
        if (error == single.values[i]) {
            word ^= uint32_t{1} << i;
            return true;
        }
        for (unsigned j = i + 1; j < 32; ++j) {
            if (error == (single.values[i] ^ single.values[j])) {
                word ^= (uint32_t{1} << i) | (uint32_t{1} << j);
                return true;
            }
        }
    }
    return false;
}

constexpr unsigned MaxRun = 40;
constexpr uint32_t GapUs = (MaxRun * 1000000U + Baud - 1) / Baud;

}  // namespace

void Decoder::gap() {
    shift_ = bits_ = slot_ = alternating_ = syncWindow_ = 0;
    locked_ = addressed_ = false;
}

void Decoder::reset() {
    gap();
    stats_ = {};
}

void Decoder::pushBit(bool level) {
    shift_ = (shift_ << 1) | unsigned(level);
    if (!locked_) {
        alternating_ = level != previous_ ? alternating_ + 1 : 0;
        previous_ = level;
        if (alternating_ >= 24) syncWindow_ = 40;
        if (!syncWindow_) return;
        --syncWindow_;
        if (shift_ != SyncWord && shift_ != ~SyncWord) return;
        inverted_ = shift_ == ~SyncWord;
        locked_ = true;
        bits_ = slot_ = 0;
        ++stats_.batches;
        return;
    }
    if (++bits_ != 32) return;
    bits_ = 0;
    uint32_t value = inverted_ ? ~shift_ : shift_;
    if (slot_ == 16) {
        if (__builtin_popcount(value ^ SyncWord) > 2) {
            ++stats_.invalid;
            gap();
            return;
        }
        slot_ = 0;
        ++stats_.batches;
        return;
    }
    word(value);
    if (locked_) ++slot_;
}

void Decoder::word(uint32_t value) {
    if (const auto error = syndrome(value)) {
        if (!correct(value, error)) {
            ++stats_.invalid;
            // Word boundaries remain known. Discard only the damaged page.
            addressed_ = false;
            return;
        }
        ++stats_.corrected;
    }
    if (value & 0x80000000U) {
        if (addressed_) append(value);
        return;
    }
    finish();
    if (value == IdleWord) return;

    page_ = {};
    page_.ric = ((value >> 13) << 3) | (slot_ / 2);
    page_.function = (value >> 11) & 3;
    length_ = symbol_ = symbolBits_ = 0;
    ended_ = false;
    addressed_ = true;
}

void Decoder::append(uint32_t value) {
    constexpr char digits[] = "0123456789*U -)(";
    const unsigned width = page_.function == 0 ? 4 : 7;
    for (int bit = 30; bit >= 11 && !ended_; --bit) {
        symbol_ |= ((value >> bit) & 1U) << symbolBits_;
        if (++symbolBits_ != width) continue;
        if (width == 7 && (symbol_ == 0 || symbol_ == 3 || symbol_ == 4)) {
            ended_ = true;
            break;
        }
        char ch = width == 4 ? digits[symbol_] : static_cast<char>(symbol_);
        if (ch == '\r' || ch == '\n' || ch == '\t') ch = ' ';
        if (ch >= ' ' && ch <= '~') {
            if (length_ == sizeof(page_.text) - 1) page_.truncated = true;
            else page_.text[length_++] = ch;
        }
        symbol_ = symbolBits_ = 0;
    }
}

void Decoder::finish() {
    if (!addressed_) return;
    addressed_ = false;
    if (page_.function == 0) {
        while (length_ && page_.text[length_ - 1] == ' ') --length_;
    }
    page_.text[length_] = '\0';
    if (receiver_) receiver_(page_);
}

void EdgeDecoder::edge(uint32_t microseconds, bool level) {
    if (haveEdge_) {
        const uint32_t duration = microseconds - lastEdge_;
        if (duration <= GapUs && level != level_) {
            const uint32_t scaled = duration * Baud;
            const unsigned run = (scaled + 500000U) / 1000000U;
            const int error = static_cast<int>(scaled) - static_cast<int>(run * 1000000U);
            if (run && error >= -400000 && error <= 400000) {
                for (unsigned i = 0; i < run; ++i) decoder_.pushBit(level_);
            } else {
                decoder_.gap();
            }
        } else {
            decoder_.gap();
        }
    }
    lastEdge_ = microseconds;
    level_ = level;
    haveEdge_ = true;
}

void EdgeDecoder::idle(uint32_t microseconds) {
    if (haveEdge_ && microseconds - lastEdge_ > GapUs) {
        decoder_.gap();
        haveEdge_ = false;
    }
}

void EdgeDecoder::reset() {
    haveEdge_ = false;
    decoder_.reset();
}

}  // namespace Pocsag
