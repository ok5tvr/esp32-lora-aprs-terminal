#pragma once
#include <cstdint>
#include <cstddef>
#include "sonde/third_party/rs41.h"
#include "rdz_scan.h"
#include "sonde_history.h"
#include "sonde_channels.h"
#include "sonde_navigation.h"
namespace Sonde {
constexpr size_t TrackCapacity=64,SignalCapacity=48;
struct TrackPoint {double lat=0,lon=0,alt=0,vertical=0;uint32_t at=0;};
enum class ScanPhase : uint8_t { Idle, Sweep, Verify, Locked, RfOnly, Empty, Stopped };
struct ProbeState {bool ready=false;uint32_t frequency=403500,frames=0,drops=0,valid=0,invalid=0,lastValidAt=0;float rssi=-170,temperature=0;bool temperatureValid=false;Rs41Result last{};Navigation::Target navTarget{};
int32_t afcHz=0,packetAfcHz=0;float packetRssi=-170;uint32_t preambles=0,payloads=0,timeouts=0,wrongLength=0;uint16_t lastFrameBytes=0;unsigned bwProfile=0;bool extended=false,legacyDecoder=false;uint32_t fifoBytes=0,syncHits=0,overruns=0;uint8_t irq1=0,irq2=0;float peak=-170;
bool scanning=false,scanLocked=false,inverted=false,logging=false,logError=false;
bool channelActive=false,channelLocked=false;unsigned channelIndex=Channels::None;
ScanPhase scanPhase=ScanPhase::Idle;unsigned scanProgress=0,scanPass=0,scanSelected=0;uint32_t scanFrequencyHz=0,scanRevision=0,scanDurationMs=0,scanCursorKHz=403500,scanCycles=0,scanFailedAt=0;
bool scanHasSpectrum=false,scanFailed=false;
uint8_t scanRaw[RdzScan::Channels]{};
RdzScan::Result spectrum{};
TrackPoint track[TrackCapacity]{};size_t trackCount=0;uint32_t trackRevision=0;
float signal[SignalCapacity]{};size_t signalCount=0;
};
const Channels::View& channelState();
bool setChannel(unsigned index,uint32_t khz,bool enabled,const char* name=nullptr);
bool startChannelScan();void stopChannelScan();void stepChannel(int direction);
const History::View& historyState();void setHistoryClock(uint32_t utc);void serviceHistory();
void beginProbe();void updateProbe();void stopProbe();bool setProbeFrequency(uint32_t khz);void tuneProbe(int delta);const ProbeState& probeState();
void toggleScan();void startScan();void cancelScan();void setScanCursor(uint32_t khz);void moveScanCursor(int steps);void verifyScanCursor();void togglePolarity();void cycleReceiverBandwidth();void toggleLogging();
#ifndef SONDE_PROBE
void serviceLog();
#endif
}
