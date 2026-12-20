#include "rdz_capture.h"
#include <cassert>

using namespace Sonde::Rdz;

static bool acceptsSyncTail(uint32_t flips, bool inverted) {
    constexpr uint8_t sync[] = {0x08,0x6d,0x53,0x88,0x44,0x69,0x48,0x1f};
    uint32_t tail = 0x4469481fu ^ flips;
    if (inverted) tail = ~tail;
    SyncTail state;
    for (int shift = 24; shift >= 0; shift -= 8) {
        if (!state.accept(uint8_t(tail >> shift), sync, inverted)) return false;
    }
    assert(state.used == TailBytes);
    assert(state.errors == unsigned(__builtin_popcount(flips)));
    assert(!state.accept(0, sync, inverted)); // payload starts here
    return true;
}

static void testSyncTail(bool inverted) {
    assert(acceptsSyncTail(0, inverted));
    for (unsigned i = 0; i < 32; ++i) {
        const uint32_t one = uint32_t(1) << i;
        assert(acceptsSyncTail(one, inverted));
        for (unsigned j = i + 1; j < 32; ++j) {
            const uint32_t two = one | (uint32_t(1) << j);
            assert(acceptsSyncTail(two, inverted));
            for (unsigned k = j + 1; k < 32; ++k)
                assert(!acceptsSyncTail(two | (uint32_t(1) << k), inverted));
        }
    }
    assert(!acceptsSyncTail(0xffffffffu, inverted));
}

int main(){
    testSyncTail(false);
    testSyncTail(true);
    static_assert(fifoLength(false)==316 && fifoLength(true)==514);
    assert(payloadLength(false)==312&&payloadLength(true)==510);
    assert(decide(312,312,false,true,false,true,0)==Decision::Wait);
    assert(decide(312,312,true,true,false,true,0)==Decision::Complete);
    assert(decide(310,312,true,true,false,true,0)==Decision::WrongLength);
    assert(decide(312,312,true,false,false,true,0)==Decision::WrongLength);
    assert(decide(0,312,false,true,true,true,0)==Decision::Overrun);
    assert(decide(100,312,false,true,false,true,1000)==Decision::Timeout);
    assert(decide(0,312,false,true,false,false,2000)==Decision::Wait);
    assert(decide(510,510,true,true,false,true,0)==Decision::Complete);
}
