#pragma once
#include <cstddef>
#include <cstdint>
namespace Sonde {
constexpr std::size_t PayloadBytes = 312;
constexpr std::size_t FifoChunk = 32;
constexpr bool validFrequency(uint32_t khz) { return khz >= 400000 && khz <= 406000; }
constexpr uint32_t frf(uint32_t khz) {
    return static_cast<uint32_t>((static_cast<uint64_t>(khz)*1000*524288+16000000)/32000000);
}
struct Capture {
    uint8_t bytes[PayloadBytes]{};
    std::size_t used=0;
    void reset(){used=0;}
    bool append(uint8_t b){if(used>=PayloadBytes)return false;bytes[used++]=b;return true;}
    bool complete() const{return used==PayloadBytes;}
};
constexpr bool timedOut(uint32_t now,uint32_t started){return uint32_t(now-started)>900;}
}
