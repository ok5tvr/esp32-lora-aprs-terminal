#pragma once
#include "rf_th_core.h"
#include <cstddef>
namespace RfTh {
struct Sensor {Reading value{};uint32_t at=0,count=0;};
struct State {bool ready=false,fifo=true;unsigned rate=8000;uint32_t bytes=0,overruns=0,accepted=0,edges=0,bursts=0,maxGap=0;float floor=-100,threshold=-90;float rssi=-170,peak=-170;uint8_t op=0,irq1=0,irq2=0;size_t count=0;Sensor sensors[24]{};};
bool begin();void stop();void update();const State& state();
}
