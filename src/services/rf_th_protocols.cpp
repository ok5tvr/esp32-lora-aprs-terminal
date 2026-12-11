// Pulse grouping adapted from Temp 433 by Maciekbac (2026).
// SPDX-License-Identifier: Apache-2.0
#include "rf_th_protocols.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace RfTh {
namespace {

constexpr unsigned TickUs = 50;
constexpr unsigned MaxBits = 120;
constexpr unsigned MaxRows = 16;

enum class Modulation { Ppm, Pwm, PwmShortOne };
enum class Integrity { None, Sum, Digest };
enum class Temperature { OffsetC, Signed, Decimal, OffsetF };
enum Flag : uint8_t {
    ChannelFromZero = 1, BatteryActiveHigh = 2, NoBattery = 4,
    HumidityBcd = 8, RejectHumidity = 16, RequireChannel = 32,
    FixedMustDiffer = 128
};

struct Timing {
    Modulation mode;
    uint8_t threshold, sync, endGap, glitch, nominalPulse, maxPulse;
};

struct Field {
    uint8_t position;
    uint8_t widthAndOrder;
};

struct Check {
    Integrity kind;
    const uint8_t* weights;
    uint8_t length;
    uint8_t initial;
    Field value;
};

struct Profile {
    Protocol protocol;
    unsigned timing;
    unsigned minBits, maxBits, skip, repeats;
    uint8_t flags;
    unsigned fixedValue;
    Temperature temperatureFormat;
    unsigned humidityOffset;
    uint16_t temperatureOffset;
    Field fields[6];  // Fixed pattern, ID, channel, battery, temperature, humidity.
    Check check;
};

#include "rf_th_temp433_profiles.inc"

struct Row {
    std::array<uint8_t, MaxBits / 8> bytes{};
    uint8_t size = 0;

    unsigned bit(unsigned index) const {
        return index < size && index < MaxBits ?
            (bytes[index / 8] >> (7 - index % 8)) & 1U : 0U;
    }

    unsigned field(Field field) const {
        unsigned value = 0;
        const unsigned width = field.widthAndOrder & 15;
        const unsigned order = field.widthAndOrder >> 4;
        for (unsigned i = 0; i < width; ++i) {
            value = (value << 1) | bit(field.position + (i ^ order));
        }
        return value;
    }

    void push(bool value) {
        if (size < MaxBits && value) bytes[size / 8] |= 0x80U >> (size % 8);
        if (size <= MaxBits) ++size;
    }

    bool operator==(const Row& other) const {
        return size == other.size && bytes == other.bytes;
    }
};

struct Rows {
    Row data[MaxRows]{};
    unsigned size = 0;
    Row current{};
    bool packet = false;

    void close() {
        if (current.size >= SensorBurst::MinCandidateBits) {
            packet = true;
            if (size < MaxRows && current.size <= MaxBits) data[size++] = current;
        }
        current = {};
    }

    void pair(const Timing& timing, unsigned pulse, unsigned gap) {
        const bool ppm = timing.mode == Modulation::Ppm;
        const unsigned value = ppm ? gap : pulse;
        if (value > timing.sync) {
            close();
            return;
        }
        current.push((value > timing.threshold) != (timing.mode == Modulation::PwmShortOne));
        if (!ppm && gap > timing.endGap) close();
    }
};

// Adapted from the pulse grouping in temp433. Pulse widths and following
// gaps remain independent, so each family can remove its own short glitches.
void demodulate(Rows& rows, const Timing& timing, const uint8_t* runs,
                unsigned count, unsigned firstHigh, bool complete) {
    unsigned pulse = 0;
    unsigned gap = 0;
    for (unsigned i = firstHigh; i < count; i += 2) {
        if (i + 1 == count && !complete) break;
        unsigned nextPulse = runs[i];
        const unsigned nextGap = i + 1 < count ? runs[i + 1] : 255;
        if (nextPulse > timing.maxPulse) {
            gap += nextPulse - timing.nominalPulse;
            nextPulse = timing.nominalPulse;
        }
        if (pulse && nextPulse < timing.glitch) {
            gap += nextPulse + nextGap;
            continue;
        }
        if (pulse && gap < timing.glitch) {
            pulse += gap + nextPulse;
            gap = nextGap;
            continue;
        }
        if (pulse) rows.pair(timing, pulse, gap);
        pulse = nextPulse;
        gap = nextGap;
    }
    if (pulse) rows.pair(timing, pulse, gap);
    if (complete) rows.close();
}

bool validCheck(const Profile& profile, const Row& row) {
    const auto& check = profile.check;
    if (check.kind == Integrity::None) return true;
    unsigned value = check.initial;
    for (unsigned i = 0; i < check.length; ++i) {
        if (!row.bit(profile.skip + i)) continue;
        if (check.kind == Integrity::Sum) value += check.weights[i];
        else value ^= check.weights[i];
    }
    if (check.kind == Integrity::Sum && value == 0) return false;
    const unsigned mask = (1U << (check.value.widthAndOrder & 15)) - 1;
    return (value & mask) == row.field(check.value);
}

int temperature10(const Profile& profile, unsigned raw) {
    if (profile.temperatureFormat == Temperature::Decimal) {
        const unsigned tens = (raw >> 4) & 15;
        const unsigned ones = raw & 15;
        if ((raw >> 8) > 9 || tens > 9 || ones > 9) return 1001;
        raw = (raw >> 8) * 100 + tens * 10 + ones;
    }
    if (profile.temperatureFormat == Temperature::Signed) raw ^= 0x800;
    // The table uses an unsigned offset measured from -40 C (-40 F).
    const unsigned steps = uint16_t(raw - profile.temperatureOffset);
    const unsigned ticks = steps * (profile.temperatureFormat == Temperature::OffsetF ? 5 : 9);
    return ticks <= 9900 ? int((ticks + 4) / 9) - 400 : 1001;
}

bool decodeRow(const Profile& profile, const Row& row, Reading& out) {
    if (row.size < profile.minBits || row.size > profile.maxBits) return false;
    const bool fixed = row.field(profile.fields[0]) == profile.fixedValue;
    if (fixed == bool(profile.flags & FixedMustDiffer) || !validCheck(profile, row)) return false;

    const unsigned channel = row.field(profile.fields[2]);
    if ((profile.flags & RequireChannel) && channel == 0) return false;
    const int temp = temperature10(profile, row.field(profile.fields[4]));
    if (temp < -400 || temp > 700) return false;
    int humidity = int(row.field(profile.fields[5])) - profile.humidityOffset;
    if ((profile.flags & HumidityBcd) && humidity >= 0) {
        humidity = (humidity & 15) > 9 ? -1 : (humidity >> 4) * 10 + (humidity & 15);
    }
    if ((profile.flags & RejectHumidity) && (humidity < 0 || humidity > 100)) return false;

    out.protocol = profile.protocol;
    out.id = row.field(profile.fields[1]);
    out.channel = channel + bool(profile.flags & ChannelFromZero);
    out.temp10 = temp;
    out.humidity = humidity > 0 && humidity <= 100 ? humidity : -1;
    out.battery = profile.flags & NoBattery ? -1 :
        bool(row.field(profile.fields[3])) == bool(profile.flags & BatteryActiveHigh);
    return true;
}

bool match(const Rows& rows, unsigned timing, Reading& out) {
    for (const auto& profile : Profiles) {
        if (profile.timing != timing) continue;
        for (unsigned i = 0; i < rows.size; ++i) {
            Reading reading;
            const auto& row = rows.data[i];
            if (!decodeRow(profile, row, reading)) continue;
            if (profile.repeats > 1 &&
                unsigned(std::count(rows.data, rows.data + rows.size, row)) < profile.repeats) continue;
            out = reading;
            return true;
        }
    }
    return false;
}

}  // namespace

const char* protocolName(Protocol protocol) {
    constexpr const char* names[] = {
        "NEXUS", "RUBICSON", "PROLOGUE", "AURIOL AHFL", "ESPERANZA",
        "INFACTORY", "VAUNO", "TX960", "BRESSER ST1005H", "GT-WT-02",
        "ALECTO V1", "TFA TWIN", "AURIOL AFW2", "TX141TH", "BRESSER 3CH",
        "AURIOL HG02832", "GT-WT-03", "EMOS", "LA CROSSE TX"
    };
    static_assert(std::size(names) == static_cast<unsigned>(Protocol::Count));
    const auto index = static_cast<unsigned>(protocol);
    return index < std::size(names) ? names[index] : "?";
}

void SensorBurst::add(bool level, unsigned durationUs) {
    if (!durationUs) return;
    const auto ticks = std::clamp((durationUs + TickUs / 2) / TickUs, 1U, 255U);
    if (count_ == 0) startsHigh_ = level;
    const bool sameLevel = count_ && (startsHigh_ != bool((count_ - 1) & 1U)) == level;
    if (sameLevel) runs_[count_ - 1] = std::min(runs_[count_ - 1] + ticks, 255U);
    else runs_[count_++] = ticks;
}

SensorBurst::Result SensorBurst::decode(Reading& out, bool complete) const {
    if (count_ < MinCandidateRuns) return Result::Empty;

    // Prefer the polarity with longer total idle time for PPM. Evaluate both
    // for PWM, where pulse-to-gap duty cycle does not identify polarity.
    unsigned totals[2]{};
    for (unsigned i = 0; i < count_; ++i) totals[i & 1U] += runs_[i];
    const unsigned pulseParity = totals[0] == totals[1] ? unsigned(!startsHigh_) :
        unsigned(totals[1] < totals[0]);
    bool packet = false;
    for (unsigned i = 0; i < std::size(Timings); ++i) {
        const auto& timing = Timings[i];
        const unsigned attempts = timing.mode == Modulation::Ppm ? 1 : 2;
        for (unsigned p = 0; p < attempts; ++p) {
            Rows rows;
            demodulate(rows, timing, runs_, count_, pulseParity ^ p, complete);
            packet |= rows.packet;
            if (match(rows, i, out)) return Result::Decoded;
        }
    }
    return packet ? Result::Unrecognized : Result::Empty;
}

}  // namespace RfTh
