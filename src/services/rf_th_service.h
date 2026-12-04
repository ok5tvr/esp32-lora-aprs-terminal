#pragma once
#include "rf_th_core.h"
#include <cstddef>
namespace RfTh {
struct Sensor {Reading value{};uint32_t at=0,count=0;};
struct State {bool ready=false;uint32_t bytes=0,overruns=0,accepted=0;float rssi=-170;size_t count=0;Sensor sensors[24]{};};
bool begin();void stop();void update();const State& state();
}
