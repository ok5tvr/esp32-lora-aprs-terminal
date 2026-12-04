#pragma once
#include <cstdint>
#include "sonde/third_party/rs41.h"
namespace Sonde {
struct ProbeState {bool ready=false;uint32_t frequency=403500,frames=0,drops=0,valid=0,invalid=0,lastValidAt=0;float rssi=-170,temperature=0;bool temperatureValid=false;Rs41Result last{};};
void beginProbe();void updateProbe();void stopProbe();void tuneProbe(int delta);const ProbeState& probeState();
}
