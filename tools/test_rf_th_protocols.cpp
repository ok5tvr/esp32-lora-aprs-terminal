#include "rf_th_protocols.h"

#include <array>
#include <cassert>
#include <cstdio>

namespace {

using RfTh::Protocol;
struct Fixture {
    Protocol protocol;
    unsigned family, bits;
    const char* hex;
    unsigned repeats, id, channel;
    int temp, humidity, battery;
};

#include "rf_th_temp433_fixtures.inc"

unsigned hex(char digit) { return digit <= '9' ? digit - '0' : digit - 'A' + 10; }

bool bit(const char* hexData, unsigned index) {
    return (hex(hexData[index / 4]) >> (3 - index % 4)) & 1;
}

void replay(const Fixture& f, bool inverted, bool corrupt = false) {
    using namespace RfTh;
    SensorBurst decoder;
    unsigned decoded = 0, unrecognized = 0;
    const auto report = [&](SensorBurst::Result result, const Reading& value) {
        if (result == SensorBurst::Result::Unrecognized) ++unrecognized;
        if (result != SensorBurst::Result::Decoded) return;
        if (value.protocol != f.protocol) {
            std::fprintf(stderr, "%s decoded as %s (inversion %d)\n",
                         protocolName(f.protocol), protocolName(value.protocol), inverted);
        }
        assert(value.protocol == f.protocol);
        assert(value.id == f.id && value.channel == f.channel);
        assert(value.temp10 == f.temp && value.humidity == f.humidity && value.battery == f.battery);
        ++decoded;
    };
    auto segment = [&](bool high, unsigned length) { decoder.segment(high != inverted, length, report); };
    auto pair = [&](unsigned pulse, unsigned gap) { segment(true, pulse); segment(false, gap); };

    constexpr unsigned Short[] = {1000, 2000, 576, 208, 250, 252, 280, 550};
    constexpr unsigned Long[] = {2000, 4000, 1536, 417, 500, 612, 796, 1400};
    constexpr unsigned Sync[] = {4000, 9000, 3900, 833, 750, 860, 1836, 0};

    for (unsigned frame = 0; frame < f.repeats; ++frame) {
        for (unsigned i = 0; i < f.bits; ++i) {
            const bool one = bit(f.hex, i) != (corrupt && i == 19);
            const unsigned jitter = (i % 3) * 10;
            if (f.family < 3) {
                pair(500 + jitter, (one ? Long[f.family] : Short[f.family]) - jitter);
            } else if (f.family == 7) {
                pair((one ? Short[7] : Long[7]) + jitter, i + 1 == f.bits ? 3000 : 1000);
            } else {
                const unsigned width = one ? Long[f.family] : Short[f.family];
                pair(width + jitter, Short[f.family] + Long[f.family] - width - jitter);
            }
        }
        if (f.family < 3) pair(500, Sync[f.family]);
        else if (Sync[f.family]) pair(Sync[f.family], Short[f.family]);
    }
    decoder.finish(report);
    if (!corrupt && decoded != 1) std::fprintf(stderr, "Missing %s (inversion %d)\n", protocolName(f.protocol), inverted);
    assert(decoded == (corrupt ? 0U : 1U));
    if (corrupt) assert(unrecognized == 1);
}

}  // namespace

int main() {
    std::array<bool, static_cast<unsigned>(Protocol::Count)> covered{};
    for (const auto& fixture : Fixtures) {
        replay(fixture, false);
        replay(fixture, true);
        covered[static_cast<unsigned>(fixture.protocol)] = true;
    }
    for (bool supported : covered) assert(supported);

    for (const auto& fixture : Fixtures) {
        if (fixture.protocol == Protocol::Emos || fixture.protocol == Protocol::Tx141Th) {
            replay(fixture, false, true);
        }
    }

    RfTh::SensorBurst noise;
    unsigned reports = 0;
    auto report = [&](RfTh::SensorBurst::Result result, const RfTh::Reading&) {
        if (result != RfTh::SensorBurst::Result::Empty) ++reports;
    };
    for (unsigned i = 0; i < 10; ++i) noise.segment(i % 2, 200, report);
    noise.finish(report);
    assert(reports == 0);

    // Loss discards all previously buffered pulse runs.
    for (unsigned i = 0; i < 40; ++i) noise.segment(i % 2, 500, report);
    noise.reset();
    for (unsigned i = 0; i < 40; ++i) noise.segment(i % 2, 500, report);
    noise.finish(report);
    assert(reports == 0);
}
