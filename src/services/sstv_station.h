#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace Sstv {
// Updated on the same loop task as the editor and SD writer.
struct Station {
    char call[16]{}, locator[7]{}, utc[10]{};
    uint32_t epoch = 0;

    void update(const char* callsign, const char* grid, uint32_t utcEpoch) {
        snprintf(call,sizeof(call),"%.15s",callsign);
        if (auto* suffix = strchr(call,'-')) *suffix = 0;
        snprintf(locator,sizeof(locator),"%.6s",grid);
        if (utcEpoch == epoch) return;
        epoch = utcEpoch;
        utc[0] = 0;
        if (epoch) snprintf(utc,sizeof(utc),"%02u:%02u UTC",
                            unsigned(epoch/3600%24),unsigned(epoch/60%60));
    }

    void caption(char (&out)[65], unsigned index) const {
        const char* prefix = index == 0 ? "CQ SSTV DE" : index == 1 ? "QSL DE" : "73 DE";
        snprintf(out,sizeof(out),"%s %s%s%s%s%s",prefix,call,
                 *locator ? " " : "",locator,*utc ? " " : "",utc);
    }
};
inline Station station;
}
