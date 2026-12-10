#pragma once
#include "rf_th_core.h"
#include <cstddef>
namespace RfTh {
enum class Error:uint8_t {None,RadioBusy,RadioInit,RmtInit,RmtCapture};
struct Sensor{Reading value{};uint32_t at=0,count=0;float rssi=-170;};
struct State{
    bool ready=false;
    Error error=Error::None;
    uint32_t bursts=0,pulses=0,timeouts=0,accepted=0,drops=0;
    float rssi=-170,peak=-170;
    uint8_t floor=12;
    size_t count=0;
    Sensor sensors[24]{};
};
const State& state();
bool begin();void stop();void update();void busy();void adjustFloor(int delta);
}
