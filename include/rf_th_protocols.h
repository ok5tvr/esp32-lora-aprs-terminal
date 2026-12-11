#pragma once

#include "rf_th_core.h"

namespace RfTh {

const char* protocolName(Protocol protocol);

class SensorBurst {
public:
    static constexpr unsigned MinCandidateBits = 32;

    enum class Result { Empty, Unrecognized, Decoded };

    void reset() { count_ = 0; }

    unsigned idleUs() const {
        // Allow pauses between repeats once a substantial train of edges exists.
        return count_ >= MinCandidateRuns ? 125000 : 40000;
    }

    template<class Report>
    void segment(bool level, unsigned durationUs, Report report) {
        if (durationUs >= idleUs()) {
            finish(report);
            return;
        }
        // A full capture can include complete repeats before the final
        // partial row. Use that prefix without appending a fictitious gap.
        if (count_ == Capacity) finish(report, false);
        add(level, durationUs);
    }

    template<class Report>
    void finish(Report report, bool complete = true) {
        if (!count_) return;
        Reading reading;
        const Result result = decode(reading, complete);
        reset();
        report(result, reading);
    }

private:
    static constexpr unsigned Capacity = 768;
    static constexpr unsigned MinCandidateRuns = 2 * MinCandidateBits - 1;

    void add(bool level, unsigned durationUs);
    Result decode(Reading& out, bool complete) const;

    uint8_t runs_[Capacity];
    unsigned count_ = 0;
    bool startsHigh_ = false;
};

}  // namespace RfTh
