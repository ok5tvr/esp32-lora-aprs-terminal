#pragma once
#include "rf_th_core.h"
#include <cstddef>
namespace RfTh {
enum class Error:uint8_t {None,RadioBusy,RadioInit,CaptureInit};
struct Sensor{Reading value{};uint32_t at=0,count=0;};
struct State{
    bool ready=false;
    Error error=Error::None;
    uint32_t edges=0,pulses=0,syncs=0,frames=0,matches=0,glitches=0,accepted=0,drops=0;
    uint32_t edgesPerSecond=0,unknown=0;
    bool level=false;
    float rssi=-170,peak=-170;
    uint8_t floor=12;
    size_t count=0;
    Sensor sensors[24]{};
};
const State& state();
bool begin();void stop();void update();void busy();void adjustFloor(int delta);
}
