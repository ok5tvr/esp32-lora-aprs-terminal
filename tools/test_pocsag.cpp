#include "dapnet_call.h"
// Match Arduino include order: the macro must not rewrite the decoder API.
#define bit(b) (1UL << (b))
#include "pocsag_decoder.h"
#undef bit

#include <array>
#include <cassert>
#include <cstring>
#include <string>
#include <vector>

using Pocsag::IdleWord;
using Pocsag::SyncWord;
using Batch = std::array<uint32_t, 16>;

namespace {

std::vector<Pocsag::Page> pages;
void receive(const Pocsag::Page& page) { pages.push_back(page); }

uint32_t encode(uint32_t data) {
    const uint32_t systematic = data << 10;
    uint32_t remainder = systematic;
    for (int bit = 30; bit >= 10; --bit) {
        if (remainder & (uint32_t{1} << bit)) remainder ^= 0x769U << (bit - 10);
    }
    const uint32_t word = (systematic | remainder) << 1;
    return word | __builtin_parity(word);
}

uint32_t address(uint32_t ric, unsigned function) {
    return encode(((ric >> 3) << 2) | function);
}

std::vector<uint32_t> payload(const char* text) {
    std::vector<uint32_t> words;
    unsigned count = 0;
    uint32_t word = 0;
    for (std::size_t n = 0; n <= std::strlen(text); ++n) {
        for (unsigned bit = 0; bit < 7; ++bit) {
            word = (word << 1) | ((text[n] >> bit) & 1);
            if (++count == 20) {
                words.push_back(encode(0x100000U | word));
                word = count = 0;
            }
        }
    }
    if (count) words.push_back(encode(0x100000U | (word << (20 - count))));
    return words;
}

void word(std::vector<bool>& stream, uint32_t value) {
    for (int bit = 31; bit >= 0; --bit) stream.push_back((value >> bit) & 1);
}

void batch(std::vector<bool>& stream, const Batch& words, uint32_t sync = SyncWord) {
    word(stream, sync);
    for (auto value : words) word(stream, value);
}

std::vector<bool> preamble() {
    std::vector<bool> stream;
    for (unsigned i = 0; i < 576; ++i) stream.push_back(i & 1);
    return stream;
}

void crossBatch(bool invert) {
    pages.clear();
    auto stream = preamble();
    const auto text = payload("TEST OK5TVR / DAPNET");
    Batch first, second;
    first.fill(IdleWord);
    second.fill(IdleWord);
    constexpr uint32_t ric = 123455;  // Frame 7, second slot.
    first.back() = address(ric, 3) ^ (1U << 29) ^ 1U;
    for (std::size_t i = 0; i < text.size(); ++i) second[i] = text[i];
    second[1] ^= 1U << 16;
    batch(stream, first);
    batch(stream, second, SyncWord ^ 3U);
    Pocsag::EdgeDecoder decoder(receive);
    bool previous = !stream.front();
    const uint32_t start = UINT32_MAX - 9000;
    for (std::size_t i = 0; i < stream.size(); ++i) {
        if (stream[i] == previous) continue;
        previous = stream[i];
        // Real transition timestamps include modest timing jitter and wrap.
        decoder.edge(start + static_cast<uint32_t>(i * 1000000ULL / 1200 + i % 23), previous != invert);
    }
    assert(pages.size() == 1);
    assert(pages.front().ric == ric && pages.front().function == 3);
    assert(std::strcmp(pages.front().text, "TEST OK5TVR / DAPNET") == 0);
    assert(decoder.stats().batches == 2 && decoder.stats().corrected == 2);
}

void damagedPageAndNumeric() {
    pages.clear();
    auto stream = preamble();
    Batch words;
    words.fill(IdleWord);
    words[0] = address(123456, 3);
    words[1] = payload("DROP")[0] ^ 7U;
    words[2] = address(123457, 0);
    // Numeric digits 1, 2, 3, 4 followed by a space, each nibble LSB-first.
    words[3] = encode(0x100000U | 0x84C23U);
    batch(stream, words);
    Pocsag::Decoder decoder(receive);
    for (auto bit : stream) decoder.pushBit(bit);
    assert(decoder.stats().invalid == 1);
    assert(pages.size() == 1 && pages.front().ric == 123457);
    assert(std::strcmp(pages.front().text, "1234") == 0);
}

}  // namespace

int main() {
    assert(encode(SyncWord >> 11) == SyncWord);
    assert(encode(IdleWord >> 11) == IdleWord);
    crossBatch(false);
    crossBatch(true);
    damagedPageAndNumeric();

    char json[Dapnet::PayloadCapacity];
    assert(Dapnet::makePayload("ok5tvr", "test-group", "A \"B\" \\ C", json));
    assert(std::strcmp(json, R"({"text":"A \"B\" \\ C","callSignNames":["ok5tvr"],"transmitterGroupNames":["test-group"],"emergency":false})") == 0);
    assert(Dapnet::makePayload("ok5tvr", "test", std::string(80, 'x').c_str(), json));
    assert(!Dapnet::makePayload("ok5tvr", "test", std::string(81, 'x').c_str(), json));
    assert(!Dapnet::makePayload("ok5tvr", "", "Hello", json));
    assert(!Dapnet::makePayload("ok5tvr", "test", "Příjem", json));
    assert(!Dapnet::makePayload("ok5tvr", "test", "  ", json));
}
