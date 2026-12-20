#pragma once
#include <stdint.h>
namespace Sonde::Rdz {
constexpr uint16_t payloadLength(bool extended){return extended?510:312;}
// The SX1278 matches the first half of the 8-byte RS41 sync word. The
// remaining bytes arrive in the FIFO immediately before the RS payload.
constexpr unsigned HardwareSyncBytes = 4;
constexpr unsigned TailBytes = 8 - HardwareSyncBytes;
constexpr uint16_t fifoLength(bool extended){return TailBytes + payloadLength(extended);}
struct SyncTail {
    unsigned used = 0;
    unsigned errors = 0;

    bool accept(uint8_t received, const uint8_t (&sync)[8], bool inverted) {
        if (used >= TailBytes) return false;
        const uint8_t expected = sync[HardwareSyncBytes + used++];
        const uint8_t diff = received ^ expected ^ (inverted ? 0xff : 0);
        errors += __builtin_popcount(static_cast<unsigned>(diff));
        return errors <= 2;
    }
};
enum class Decision { Wait, Complete, Overrun, WrongLength, Timeout, BadSync };
constexpr Decision decide(uint16_t used,uint16_t wanted,bool ready,bool empty,bool overrun,bool active,uint32_t idleMs){
    if(overrun)return Decision::Overrun;
    if(used>wanted||(used==wanted&&!empty))return Decision::WrongLength;
    if(ready&&empty)return used==wanted?Decision::Complete:Decision::WrongLength;
    if(active&&idleMs>=1000)return Decision::Timeout;
    return Decision::Wait;
}
}
