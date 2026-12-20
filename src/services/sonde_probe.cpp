#include "drivers/shared_radio.h"
#include <Arduino.h>
#include <SPI.h>
#include <Preferences.h>
#include <cstdlib>
#include "board_pins.h"
#include "sonde_capture_core.h"
#include "services/sonde_probe.h"
#include "sonde/third_party/rs_ecc.h"
#include "sonde/rdz/rdz_rs41.h"
#include "rdz_capture.h"
#include <cstring>
#include <cmath>
#include <new>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#ifndef SONDE_PROBE
#include <SD.h>
#include "drivers/sd_card_driver.h"
#endif
namespace Sonde {
namespace {
namespace R = Drivers::SharedRadio;
struct RawFrame {uint8_t bytes[510];uint16_t used=0;uint8_t syncErrors=0;bool inverted=false;uint32_t frequency=0;float rssi=-170;int32_t afc=0;};
struct RxStats {uint32_t bytes=0,sync=0,overruns=0,drops=0,preambles=0,payloads=0,timeouts=0,wrongLength=0;float rssi=-170,peak=-170;int32_t afc=0;uint8_t irq1=0,irq2=0,op=0;};
RawFrame capture;
Rdz::SyncTail syncTail;
RxStats rxStats;
QueueHandle_t rxQueue=nullptr;
SemaphoreHandle_t radioLock=nullptr;
TaskHandle_t rxTask=nullptr;
bool workerEnabled=false;
uint32_t lastByteAt=0;
uint16_t wanted=312;
unsigned bwProfile=0;
bool extended=false,legacyBand=false,legacyDecoder=false,rawDump=false;
bool autoPolarity=false;
bool preambleSeen=false,syncSeen=false,payloadSeen=false;
uint32_t lastPolarityAt=0;

ProbeState state;
Channels::View channelList;
bool channelsLoaded=false;
uint32_t channelAt=0,channelReturnFrequency=403500;
unsigned channelReturnBw=0;
bool channelReturnInverted=false,channelReturnAuto=false,channelReturnExtended=false;
History::View heardHistory;
bool historyLoaded=false,historyStorageAvailable=false,historyDirty=false,historyPriority=false,historyWriteFailed=false;
uint32_t historyClockUtc=0,lastHistorySaveAt=0;
constexpr uint32_t HistorySaveInterval=60000;
uint32_t scanAt=0,lastTrackAt=0,lastSignalAt=0;
char trackId[16]{};
RdzScan::Sweep sweep;
bool sweepRunning=false,sweepDone=false; // sweepDone means one pass awaits publication
uint32_t sweepPauseAt=0,sweepStartedAt=0,lastFrf=0,scanReturnFrequency=403500;
uint32_t verifyFrequency=403500;
unsigned scanReturnBw=0;
bool scanReturnPolarity=false,scanReturnAuto=false,scanReturnExtended=false;
#ifndef SONDE_PROBE
uint32_t loggedRevision=0;
#endif
Rs41Calib calibration;
uint8_t decoded[RS41_EXT_LEN];
uint32_t frequency=403500,lastReport=0,frames=0,drops=0;
bool active=false, ready=false, inverted=false;
char command[24]{};
size_t commandLen=0;
bool commandOverflow=false;
uint8_t readReg(uint8_t a){return R::read(a);}
void writeReg(uint8_t a,uint8_t v){R::write(a,v);}
uint8_t standbyMode(){return legacyBand?0x09:0x01;}
uint8_t rxMode(){return legacyBand?0x0d:0x05;}
int32_t readAfc(){return int32_t(int16_t((uint16_t(readReg(0x1b))<<8)|readReg(0x1c)))*61035/1000;}
// History is independent of ProbeState and the SD/GPS track. Main-loop only.
void historyError(bool failed){
    if(heardHistory.storageError!=failed){heardHistory.storageError=failed;++heardHistory.revision;}
}
void loadHistory(){
    if(historyLoaded)return;
    historyLoaded=true;
    Preferences prefs;
    if(!prefs.begin("sondehist",false)){historyError(true);return;}
    historyStorageAvailable=true;
    if(prefs.isKey("last10")){
        History::List stored{};
        if(prefs.getBytesLength("last10")==sizeof(stored)&&
           prefs.getBytes("last10",&stored,sizeof(stored))==sizeof(stored)&&History::valid(stored)){
            heardHistory.list=stored;
        }else historyError(true);
    }
    prefs.end();++heardHistory.revision;
}
void saveHistory(bool force){
    if(!historyDirty||!historyStorageAvailable)return;
    uint32_t now=millis();
    if(!force){
        if(historyWriteFailed&&uint32_t(now-lastHistorySaveAt)<HistorySaveInterval)return;
        if(!historyPriority&&uint32_t(now-lastHistorySaveAt)<HistorySaveInterval)return;
    }
    lastHistorySaveAt=now;
    Preferences prefs;
    bool ok=false;
    if(prefs.begin("sondehist",false)){
        ok=prefs.putBytes("last10",&heardHistory.list,sizeof(heardHistory.list))==sizeof(heardHistory.list);
        prefs.end();
    }
    historyWriteFailed=!ok;historyError(!ok);
    if(ok){historyDirty=false;historyPriority=false;}
    else Serial.println("SONDE HISTORY NVS write failed");
}
void rememberSonde(const Rs41Result& result,uint32_t khz){
    loadHistory();
    uint32_t utc=History::validEpoch(historyClockUtc)?historyClockUtc:
        result.timeCrcOk&&History::validEpoch(result.unixTime)?result.unixTime:0;
    const auto change=History::heard(heardHistory.list,result.id,khz,utc);
    if(change==History::Change::None)return;
    ++heardHistory.revision;historyDirty=true;
    if(change==History::Change::Priority)historyPriority=true;
}
void loadChannels(){
    if(channelsLoaded)return;
    channelsLoaded=true;channelList.config=Channels::defaults();
    Preferences p;
    if(!p.begin("sondech",false)){channelList.storageError=true;++channelList.revision;return;}
    if(p.isKey("channels")){
        Channels::Config c{};
        if(p.getBytesLength("channels")==sizeof(c)&&p.getBytes("channels",&c,sizeof(c))==sizeof(c)&&Channels::valid(c))channelList.config=c;
        else channelList.storageError=true;
    }
    p.end();++channelList.revision;
}
bool saveChannels(const Channels::Config& next){
    Preferences p;bool ok=false;
    if(p.begin("sondech",false)){ok=p.putBytes("channels",&next,sizeof(next))==sizeof(next);p.end();}
    channelList.storageError=!ok;++channelList.revision;
    if(ok)channelList.config=next;
    return ok;
}
void arm(){
    writeReg(0x01,standbyMode());
    writeReg(0x3e,0xff);writeReg(0x3f,0xff);
    capture.used=0;wanted=Rdz::payloadLength(extended);active=false;
    syncTail={};capture.syncErrors=0;
    preambleSeen=syncSeen=payloadSeen=false;
    capture.inverted=inverted;capture.frequency=frequency;capture.rssi=-170;capture.afc=0;
    writeReg(0x01,rxMode());
}
void configure(){
    if(!R::beginFsk(frequency/1000.0f,false)){ready=state.ready=false;return;}
    // Apply the rdzTTGOsonde FSK profile after the shared RadioLib reset.
    // Capture the second half of sync in the FIFO for weak-signal recovery.
    writeReg(0x01,0x00);writeReg(0x01,0x00);writeReg(0x01,standbyMode());
    delay(5);
    writeReg(0x02,0x1a);writeReg(0x03,0x0a);writeReg(0x5d,0x0b); // 4800 bps
    writeReg(0x04,0x00);writeReg(0x05,0x27); // ~2.38 kHz deviation
    const uint8_t rxBw[]={0x0e,0x0d,0x0c};
    const uint8_t afcBw[]={0x0d,0x0c,0x0b};
    writeReg(0x0d,0x1e);
    writeReg(0x12,rxBw[bwProfile]);writeReg(0x13,afcBw[bwProfile]);
    constexpr uint8_t syncConfig = 0x50 | (Rdz::HardwareSyncBytes - 1);
    writeReg(0x1f,0xa8);writeReg(0x27,syncConfig);
    for(size_t i=0;i<Rdz::HardwareSyncBytes;i++)writeReg(0x28+i,inverted?uint8_t(~RS41_SYNC_MSB[i]):RS41_SYNC_MSB[i]);
    writeReg(0x30,0x08);
    const uint16_t fifoLength=Rdz::fifoLength(extended);
    writeReg(0x31,uint8_t(0x40|(fifoLength>>8)));writeReg(0x32,uint8_t(fifoLength));
    writeReg(0x0e,0x03);writeReg(0x35,15);writeReg(0x44,0x00); // no fast hop
    if(readReg(0x42)!=0x12||readReg(0x01)!=standbyMode()||
       readReg(0x27)!=syncConfig||readReg(0x31)!=uint8_t(0x40|(fifoLength>>8))||
       readReg(0x32)!=uint8_t(fifoLength)||readReg(0x12)!=rxBw[bwProfile]){
        Serial.println("RDZ CONFIG readback failed");R::close();ready=state.ready=false;return;
    }
    if(rxQueue)xQueueReset(rxQueue);
    arm();R::diagnostics("RDZ RS41");
    Serial.printf("RDZ f=%lu len=%u pol=%u BW=%u\n",(unsigned long)frequency,unsigned(wanted),unsigned(inverted),bwProfile);
    Serial.printf("RDZ CFG BR=%02X%02X.%02X P=%02X/%02X\n",readReg(2),readReg(3),readReg(0x5d),readReg(0x31),readReg(0x32));
    Serial.printf("RDZ AFCBW=%02X PRE=%02X BAND=%u\n",readReg(0x13),readReg(0x1f),unsigned(legacyBand));
}
// Adapted fast-hop method: rdzTTGOsonde Scanner.cpp and SX1278FSK.cpp
// (DL9RDZ, GPL-2.0-or-later). All radio access under radioLock.
void scanHop(uint32_t hz){
    uint32_t f=RdzScan::frf(hz);
    if((lastFrf>>16)!=(f>>16))writeReg(6,uint8_t(f>>16));
    if((lastFrf>>8)!=(f>>8))writeReg(7,uint8_t(f>>8));
    writeReg(8,uint8_t(f));lastFrf=f;
}
void beginSweepLocked(){
    // Same FastHopOn register as RDZ. Use 12.5 kHz bandwidth, no
    // packet parsing/AFC during measurement, 4-sample RSSI averaging.
    writeReg(1,standbyMode());writeReg(0x44,0x80);
    writeReg(0x0d,0x08);writeReg(0x12,0x0d);writeReg(0x0e,0x01);
    writeReg(0x1f,0);writeReg(0x27,0);writeReg(0x31,0);
    writeReg(0x3e,0xff);writeReg(0x3f,0xff);
    lastFrf=(uint32_t(readReg(6))<<16)|(uint32_t(readReg(7))<<8)|readReg(8);
    sweep.reset();scanHop(RdzScan::StartHz);writeReg(1,rxMode());
    active=false;capture.used=0;xQueueReset(rxQueue);
    sweepRunning=true;sweepDone=false;sweepStartedAt=sweepPauseAt=millis();
}
void sweepSlice(){
    if(uint32_t(millis()-sweepPauseAt)<20)return;
    for(unsigned n=0;n<24&&!sweep.done();n++){
        scanHop(sweep.frequency());
        // Upstream uses a short RSSI/PLL settling delay. 350 us is
        // conservative with our board/SPI and 12.5 kHz scan bandwidth.
        delayMicroseconds(350);
        uint8_t raw=readReg(0x11);rxStats.rssi=-0.5f*raw;
        if(sweep.sample(raw)){
            // Publish every completed pass; retain max-hold for three passes.
            // Do not change radio mode or start decoding automatically.
            sweepPauseAt=millis();sweepDone=true;break;
        }
    }
}
Rdz::Decision drainPacket(uint8_t flags){
    for(unsigned n=0;n<64 && !(flags&0x40) && !(flags&0x10);++n){
        if(capture.used>=wanted)break;
        const uint8_t byte=readReg(0);
        active=true;lastByteAt=millis();
        if(syncTail.used<Rdz::TailBytes){
            if(!syncTail.accept(byte,RS41_SYNC_MSB,capture.inverted))return Rdz::Decision::BadSync;
            if(syncTail.used==Rdz::TailBytes){
                capture.syncErrors=uint8_t(syncTail.errors);
                ++rxStats.sync;
            }
        }else{
            capture.bytes[capture.used++]=byte;
            ++rxStats.bytes;
            if(capture.used==1||capture.used==290){
                capture.rssi=-0.5f*readReg(0x11);capture.afc=readAfc();rxStats.afc=capture.afc;
            }
        }
        flags=readReg(0x3f);
        if((flags&4)&&!payloadSeen){payloadSeen=true;++rxStats.payloads;}
    }
    return Rdz::decide(capture.used,wanted,payloadSeen,(flags&0x40)!=0,(flags&0x10)!=0,
                       active,uint32_t(millis()-lastByteAt));
}
// Dedicated RX worker: single owner of SPI while enabled. Main task takes
// radioLock before reconfiguration or shutdown. No UI/SD/Serial in worker.
void receiveWorker(void*){
    for(;;){
        if(xSemaphoreTake(radioLock,pdMS_TO_TICKS(10))==pdTRUE){
            if(workerEnabled&&sweepRunning){if(!sweepDone)sweepSlice();}
            else if(workerEnabled&&!sweepDone){
                const uint32_t now=millis();
                uint8_t flags=readReg(0x3f);
                rxStats.irq1=readReg(0x3e);rxStats.irq2=flags;rxStats.op=readReg(1);
                rxStats.rssi=-0.5f*readReg(0x11);
                if(rxStats.rssi>rxStats.peak)rxStats.peak=rxStats.rssi;
                if((rxStats.irq1&2)&&!preambleSeen){preambleSeen=true;++rxStats.preambles;active=true;lastByteAt=now;}
                if((rxStats.irq1&1)&&!syncSeen){syncSeen=true;active=true;lastByteAt=now;}
                if((flags&4)&&!payloadSeen){payloadSeen=true;++rxStats.payloads;active=true;lastByteAt=now;}
                switch(drainPacket(flags)){
                case Rdz::Decision::Complete:
                    if(xQueueSend(rxQueue,&capture,0)!=pdTRUE)++rxStats.drops;
                    arm();break;
                case Rdz::Decision::Overrun:
                    ++rxStats.overruns;++rxStats.drops;arm();break;
                case Rdz::Decision::WrongLength:
                    ++rxStats.wrongLength;++rxStats.drops;arm();break;
                case Rdz::Decision::Timeout:
                    ++rxStats.timeouts;++rxStats.drops;arm();break;
                case Rdz::Decision::BadSync:
                    arm();break;
                default:break;
                }
            }
            xSemaphoreGive(radioLock);
        }
        // A 64-byte FIFO fills in about 106 ms at 4800 bit/s.
        vTaskDelay(pdMS_TO_TICKS(2)>0?pdMS_TO_TICKS(2):1);
    }
}
void reconfigure(){
    if(!radioLock)return;
    xSemaphoreTake(radioLock,portMAX_DELAY);
    workerEnabled=false;
    if(sweepRunning||sweepDone){writeReg(1,standbyMode());writeReg(0x44,0);sweepRunning=sweepDone=false;}
    configure();workerEnabled=ready;
    xSemaphoreGive(radioLock);
}
void clearTelemetry(){
    state.last=Rs41Result{};state.lastValidAt=0;state.temperatureValid=false;
    state.trackCount=0;lastTrackAt=0;trackId[0]=0;
    rs41_calib_reset(&calibration);
}
void restoreChannelSettings(){
    frequency=channelReturnFrequency;state.frequency=frequency;
    bwProfile=channelReturnBw;inverted=channelReturnInverted;autoPolarity=channelReturnAuto;extended=channelReturnExtended;
    lastPolarityAt=millis();
}
bool tuneChannel(unsigned index,bool invert){
    if(!ready||index>=Channels::Capacity||!Channels::uniqueEnabled(channelList.config,index))return false;
    state.channelIndex=index;state.channelLocked=false;
    frequency=channelList.config.entries[index].khz;state.frequency=frequency;
    bwProfile=1;extended=false;inverted=invert;autoPolarity=false;state.inverted=inverted;
    clearTelemetry();
    reconfigure();channelAt=millis();
    Serial.printf("CHANNEL %u %lu kHz P=%u\n",index+1,(unsigned long)frequency,unsigned(inverted));
    return ready;
}
void restoreScanSettings(){
    frequency=scanReturnFrequency;bwProfile=scanReturnBw;inverted=scanReturnPolarity;
    autoPolarity=scanReturnAuto;extended=scanReturnExtended;
}
void verifySelected(bool inv){
    frequency=verifyFrequency;state.scanFrequencyHz=frequency*1000u;
    bwProfile=1;extended=false;inverted=inv;autoPolarity=false;
    scanAt=millis();reconfigure();scanAt=millis();
    Serial.printf("SCAN VERIFY %lu kHz P=%u BW=12.5\n",(unsigned long)frequency,unsigned(inv));
}
void resumeSweepAfterFailure(){
    state.scanFailed=true;state.scanFailedAt=millis();
    state.scanPhase=ScanPhase::Sweep;state.scanning=true;state.scanLocked=false;
    restoreScanSettings();clearTelemetry();autoPolarity=false;
    state.scanProgress=0;state.scanPass=1;
    xSemaphoreTake(radioLock,portMAX_DELAY);beginSweepLocked();xSemaphoreGive(radioLock);
    Serial.println("SCAN UNCONFIRMED - continuous sweep resumed");
}
void handleCommand(){
    command[commandLen]=0;
    if(commandOverflow){Serial.println("ERR command too long");return;}
    if(commandLen==1&&command[0]=='s'){toggleScan();return;}
    if(commandLen==1&&command[0]=='v'){verifyScanCursor();return;}
    if(commandLen>=3&&command[0]=='c'&&command[1]==' '){
        char* end=nullptr;unsigned long value=strtoul(command+2,&end,10);
        if(end!=command+2&&!*end&&value>=400000&&value<=406000)setScanCursor(uint32_t(value));
        else Serial.println("ERR cursor 400000..406000 kHz");
        return;
    }
    if(commandLen==1&&command[0]=='j'){if(state.channelActive)stopChannelScan();else startChannelScan();return;}
    if(commandLen==1&&command[0]=='n'){stepChannel(1);return;}
    if(state.channelActive){Serial.println("CHANNEL active: j stop | n next | s spectrum");return;}
    if(state.scanning){Serial.println("SCAN active: s stop | c <kHz> cursor | v verify");return;}
    if(commandLen==1&&command[0]=='i'){autoPolarity=false;inverted=!inverted;reconfigure();return;}
    if(commandLen==1&&command[0]=='a'){autoPolarity=true;lastPolarityAt=millis();return;}
    if(commandLen==1&&command[0]=='w'){cycleReceiverBandwidth();return;}
    if(commandLen==1&&command[0]=='x'){extended=!extended;reconfigure();return;}
    if(commandLen==1&&command[0]=='l'){legacyBand=!legacyBand;reconfigure();return;}
    if(commandLen==1&&command[0]=='e'){legacyDecoder=!legacyDecoder;Serial.printf("Decoder %s\n",legacyDecoder?"T-DECK":"RDZ");return;}
    if(commandLen==1&&command[0]=='d'){rawDump=!rawDump;Serial.printf("RAW %u\n",unsigned(rawDump));return;}
    if(commandLen<3||command[0]!='f'||command[1]!=' '){Serial.println("j channel list | n next | s scan | c <kHz> cursor | v verify | f <kHz> | i invert | a auto | w BW | x length | l band | e decoder | d RAW");return;}
    char* end=nullptr;unsigned long f=strtoul(command+2,&end,10);
    if(end==command+2||*end||f<400000||f>406000){Serial.println("ERR frequency 400000..406000 kHz");return;}
    if(!setProbeFrequency(uint32_t(f)))Serial.println("ERR tuning failed");
}
void emit(const RawFrame& packet){
    ++frames;state.frames=frames;
    Rs41Result result{};
    bool good=false;
    if(legacyDecoder){
        memset(decoded,0,sizeof(decoded));
        rs41_raw_to_frame(packet.bytes,int(packet.used),packet.inverted,decoded);
        good=rs41_decode(decoded,int(packet.used)+8,&result,false)&&result.eccOk&&result.frameCrcOk;
    }else good=Rdz::decode(packet.bytes,int(packet.used),packet.inverted,result);
    state.lastFrameBytes=packet.used;state.packetRssi=packet.rssi;state.packetAfcHz=packet.afc;
    if(good&&packet.frequency==frequency){
        ++state.valid;state.last=result;state.lastValidAt=millis();
        rememberSonde(result,packet.frequency);
        // Keep the last CRC-valid GPS fix through short outages and channel changes.
        // Navigation displays the fix's own identity, frequency and timestamp.
        Navigation::remember(state.navTarget,result.gpsValid,result.id,packet.frequency,result.lat,result.lon,result.alt,state.lastValidAt);
        if(state.channelActive){state.channelLocked=true;}
        Serial.printf("RS41 %s %s #%u ECC %d/%d SV %u SYNCERR=%u\n",result.eccOk ? "OK" : "CRC-FIX",result.id,unsigned(result.frameNb),result.ecc1,result.ecc2,unsigned(result.numSV),unsigned(packet.syncErrors));
        rs41_calib_update(&calibration,&result);
        state.temperatureValid=rs41_temperature(&calibration,&result,&state.temperature);
        if(state.scanPhase==ScanPhase::Verify){state.scanning=false;state.scanLocked=true;state.scanFailed=false;state.scanPhase=ScanPhase::Locked;}
        if(result.gpsValid && std::isfinite(result.lat)&&std::isfinite(result.lon)&&std::abs(result.lat)<=90&&std::abs(result.lon)<=180){
            if(strcmp(trackId,result.id)!=0){state.trackCount=0;lastTrackAt=0;strncpy(trackId,result.id,sizeof(trackId)-1);}
            uint32_t now=millis();
            if(!state.trackCount||uint32_t(now-lastTrackAt)>=2000){
                if(state.trackCount==TrackCapacity){memmove(state.track,state.track+1,sizeof(TrackPoint)*(TrackCapacity-1));--state.trackCount;}
                state.track[state.trackCount++]={result.lat,result.lon,result.alt,result.vV,now};
                lastTrackAt=now;++state.trackRevision;
            }
        }
    }else {++state.invalid;Serial.printf("RS41 ERR bytes=%u ECC=%d/%d CRC=%u\n",unsigned(packet.used),result.ecc1,result.ecc2,unsigned(result.frameCrcOk));}
#ifdef SONDE_PROBE
    const bool dump=true;
#else
    const bool dump=rawDump;
#endif
    if(dump){Serial.printf("RS41 RAW f=%lu pol=%u len=%u\n",(unsigned long)packet.frequency,unsigned(packet.inverted),unsigned(packet.used));
        for(size_t i=0;i<packet.used;i+=24){Serial.printf("%03u ",unsigned(i));for(size_t k=i;k<packet.used&&k<i+24;k++)Serial.printf("%02X",packet.bytes[k]);Serial.println();}
    }
}

}
const History::View& historyState(){loadHistory();return heardHistory;}
void setHistoryClock(uint32_t utc){historyClockUtc=History::validEpoch(utc)?utc:0;}
void serviceHistory(){saveHistory(false);}
const Channels::View& channelState(){loadChannels();return channelList;}
bool setChannel(unsigned index,uint32_t khz,bool enabled,const char* name){
    loadChannels();
    if(state.channelActive||state.scanning||index>=Channels::Capacity||!validFrequency(khz)||(name&&!Channels::validName(name)))return false;
    auto next=channelList.config;auto& e=next.entries[index];
    if(e.khz!=khz&&!name)e.name[0]=0; // old launch site no longer describes this frequency
    e.khz=khz;e.enabled=enabled?1:0;
    if(name){std::memset(e.name,0,sizeof(e.name));std::memcpy(e.name,name,std::strlen(name));}
    if(!Channels::valid(next))return false;
    if(std::memcmp(&next,&channelList.config,sizeof(next))==0)return true;
    return saveChannels(next);
}
bool startChannelScan(){
    if(!ready)return false;
    if(state.channelActive)return true;
    loadChannels();unsigned first=Channels::next(channelList.config,Channels::None);
    if(first==Channels::None)return false;
    if(state.scanning)cancelScan();
    if(!ready)return false;
    channelReturnFrequency=frequency;channelReturnBw=bwProfile;channelReturnInverted=inverted;channelReturnAuto=autoPolarity;channelReturnExtended=extended;
    state.channelActive=true;state.channelLocked=false;state.scanLocked=false;state.scanPhase=ScanPhase::Idle;
    return tuneChannel(first,false);
}
void stopChannelScan(){
    if(!state.channelActive)return;
    state.channelActive=state.channelLocked=false;state.channelIndex=Channels::None;
    restoreChannelSettings();clearTelemetry();if(ready)reconfigure();
}
void stepChannel(int direction){
    if(!ready||!state.channelActive)return;
    unsigned next=Channels::next(channelList.config,state.channelIndex,direction);
    if(next==Channels::None){stopChannelScan();return;}
    bool wrap=direction>=0?next<=state.channelIndex:next>=state.channelIndex;
    tuneChannel(next,wrap?!inverted:inverted);
}
void beginProbe(){
    loadHistory();loadChannels();
    state.~ProbeState();new (&state) ProbeState{};state.frequency=frequency;frames=drops=0;trackId[0]=0;lastTrackAt=lastSignalAt=0;sweepRunning=sweepDone=false;
#ifndef SONDE_PROBE
    loggedRevision=0;
#endif
    rs_init();rs41_calib_reset(&calibration);
#ifdef SONDE_PROBE
    Serial.begin(115200);
#endif
    if(!radioLock)radioLock=xSemaphoreCreateMutex();
    if(!rxQueue)rxQueue=xQueueCreate(3,sizeof(RawFrame));
    if(!radioLock||!rxQueue||!Rdz::init()){ready=state.ready=false;return;}
    rxStats=RxStats{};inverted=false;autoPolarity=false;extended=false;bwProfile=0;legacyBand=false;legacyDecoder=false;rawDump=false;lastReport=0;
    ready=state.ready=true;lastPolarityAt=millis();
    reconfigure();
    if(ready&&!rxTask&&xTaskCreatePinnedToCore(receiveWorker,"rs41-rx",4096,nullptr,3,&rxTask,0)!=pdPASS){stopProbe();}
}
void stopProbe(){if(radioLock)xSemaphoreTake(radioLock,portMAX_DELAY);workerEnabled=false;if(state.channelActive){state.channelActive=state.channelLocked=false;state.channelIndex=Channels::None;restoreChannelSettings();clearTelemetry();}if(sweepRunning||sweepDone){writeReg(1,standbyMode());writeReg(0x44,0);}sweepRunning=sweepDone=false;R::close();ready=false;state.ready=false;state.scanning=false;state.scanPhase=ScanPhase::Idle;if(radioLock)xSemaphoreGive(radioLock);saveHistory(true);}
const ProbeState& probeState(){return state;}
bool setProbeFrequency(uint32_t khz){
    if(!validFrequency(khz)||state.scanning)return false;
    if(state.channelActive){stopChannelScan();if(!ready)return false;}
    if(khz==frequency){state.frequency=frequency;return true;}
    frequency=khz;state.frequency=khz;state.scanLocked=false;state.scanPhase=ScanPhase::Idle;
    state.peak=-170;clearTelemetry();lastPolarityAt=millis();
    // In APRS mode remember the requested sonde frequency without touching the radio.
    if(!ready)return true;
    reconfigure();return ready;
}
void tuneProbe(int delta){
    int64_t n=int64_t(frequency)+delta;
    if(n>=400000&&n<=406000)setProbeFrequency(uint32_t(n));
}
void cancelScan(){
    if(!ready||!state.scanning)return;
    state.scanning=false;state.scanLocked=false;state.scanFailed=false;state.scanPhase=ScanPhase::Stopped;
    restoreScanSettings();clearTelemetry();reconfigure();
}
void startScan(){
    if(!ready||state.scanning)return;
    if(state.channelActive){stopChannelScan();if(!ready)return;}
    scanReturnFrequency=frequency;scanReturnBw=bwProfile;scanReturnPolarity=inverted;
    scanReturnAuto=autoPolarity;scanReturnExtended=extended;
    state.scanning=true;state.scanLocked=false;state.scanPhase=ScanPhase::Sweep;
    state.scanProgress=0;state.scanPass=1;state.scanSelected=0;state.scanDurationMs=0;
    state.scanCursorKHz=RdzScan::clampCursor(frequency);state.scanCycles=0;
    state.scanFailed=false;state.scanHasSpectrum=false;
    state.scanFrequencyHz=RdzScan::StartHz;state.spectrum=RdzScan::Result{};++state.scanRevision;
    clearTelemetry();autoPolarity=false;
    xSemaphoreTake(radioLock,portMAX_DELAY);beginSweepLocked();xSemaphoreGive(radioLock);
    Serial.println("SCAN CONTINUOUS 400-406 MHz / 2.5 kHz / max hold 3 passes");
}
void toggleScan(){if(state.scanning)cancelScan();else startScan();}
void setScanCursor(uint32_t khz){
    if(state.scanPhase!=ScanPhase::Sweep)return;
    state.scanCursorKHz=RdzScan::clampCursor(khz);
    state.scanFailed=false;
}
void moveScanCursor(int steps){
    setScanCursor(RdzScan::moveCursor(state.scanCursorKHz,steps));
}
void verifyScanCursor(){
    if(!ready||state.scanPhase!=ScanPhase::Sweep)return;
    verifyFrequency=state.scanCursorKHz;state.scanPhase=ScanPhase::Verify;
    state.scanFailed=false;state.scanLocked=false;clearTelemetry();
    // Exactly one user-selected frequency. Test normal and inverted polarity.
    verifySelected(false);
}
void togglePolarity(){if(!ready||state.scanning||state.channelActive)return;autoPolarity=false;inverted=!inverted;state.inverted=inverted;reconfigure();}
void cycleReceiverBandwidth(){
    if(!ready || state.scanning || state.channelActive) return;
    bwProfile = (bwProfile + 1) % 3;
    reconfigure();
}
void toggleLogging(){state.logging=!state.logging;}
void updateProbe(){
    if(!ready)return;
    uint32_t now=millis();RxStats snapshot;bool receiving;
    bool published=false,cycleDone=false;
    xSemaphoreTake(radioLock,portMAX_DELAY);
    snapshot=rxStats;receiving=active;
    if(state.scanPhase==ScanPhase::Sweep){
        state.scanProgress=sweep.progress();state.scanPass=sweep.pass<RdzScan::Passes?sweep.pass+1:RdzScan::Passes;
        state.scanFrequencyHz=sweep.frequency();
        if(sweepDone){
            sweep.summarize(state.spectrum);
            memcpy(state.scanRaw,sweep.peak,sizeof(state.scanRaw));
            state.scanHasSpectrum=true;++state.scanRevision;
            state.scanDurationMs=millis()-sweepStartedAt;published=true;
            cycleDone=sweep.done();
            if(cycleDone){++state.scanCycles;sweep.reset();sweepStartedAt=millis();}
            sweepDone=false;sweepPauseAt=millis(); // next pass starts after short settling pause
        }
    }
    xSemaphoreGive(radioLock);
    if(published&&cycleDone){
        Serial.printf("SCAN CYCLE %lu ms floor %.1f dBm peaks %u cursor %lu kHz\n",(unsigned long)state.scanDurationMs,-0.5f*state.spectrum.floorRaw,state.spectrum.count,(unsigned long)state.scanCursorKHz);
    }
    if(state.scanPhase==ScanPhase::Sweep){
        // No decoder, no FIFO processing, no automatic candidate tuning.
        state.rssi=snapshot.rssi;
        if(state.scanFailed&&uint32_t(now-state.scanFailedAt)>5000)state.scanFailed=false;
    }
    state.frequency=frequency;state.inverted=inverted;state.rssi=snapshot.rssi;state.peak=snapshot.peak;
    state.fifoBytes=snapshot.bytes;state.syncHits=snapshot.sync;state.overruns=snapshot.overruns;
    state.irq1=snapshot.irq1;state.irq2=snapshot.irq2;state.afcHz=snapshot.afc;state.drops=snapshot.drops;drops=snapshot.drops;state.preambles=snapshot.preambles;state.payloads=snapshot.payloads;state.timeouts=snapshot.timeouts;state.wrongLength=snapshot.wrongLength;state.bwProfile=bwProfile;state.extended=extended;state.legacyDecoder=legacyDecoder;
    if(state.scanPhase!=ScanPhase::Sweep){
        RawFrame packet;while(xQueueReceive(rxQueue,&packet,0)==pdTRUE){emit(packet);}
    }
    if(state.scanPhase!=ScanPhase::Sweep&&uint32_t(now-lastSignalAt)>=250){lastSignalAt=now;if(state.signalCount==SignalCapacity){memmove(state.signal,state.signal+1,sizeof(float)*(SignalCapacity-1));--state.signalCount;}state.signal[state.signalCount++]=state.rssi;}
    if(state.scanPhase!=ScanPhase::Sweep&&uint32_t(now-lastReport)>=2000){lastReport=now;Serial.printf("RS41 f=%lu P=%u OP=%02X\n",(unsigned long)frequency,unsigned(inverted),snapshot.op);Serial.printf("RSSI %.1f MAX %.1f IRQ %02X/%02X\n",state.rssi,state.peak,state.irq1,state.irq2);Serial.printf("SYNC %lu FIFO %lu AFC %ld\n",(unsigned long)state.syncHits,(unsigned long)state.fifoBytes,(long)state.afcHz);Serial.printf("PRE %lu PAY %lu TO %lu LENERR %lu\n",(unsigned long)snapshot.preambles,(unsigned long)snapshot.payloads,(unsigned long)snapshot.timeouts,(unsigned long)snapshot.wrongLength);Serial.printf("RX %lu OK %lu ERR %lu OVR %lu\n",(unsigned long)frames,(unsigned long)state.valid,(unsigned long)(state.invalid+drops),(unsigned long)state.overruns);}
    if(state.channelActive){
        if(Channels::advanceDue(uint32_t(millis()-channelAt),receiving,state.channelLocked,uint32_t(millis()-state.lastValidAt)))stepChannel(1);
    }
    else if(state.scanPhase==ScanPhase::Verify){
        const auto action=RdzScan::afterVerify(uint32_t(now-scanAt),receiving,inverted);
        if(action==RdzScan::VerifyAction::Invert)verifySelected(true);
        else if(action==RdzScan::VerifyAction::ResumeSweep)resumeSweepAfterFailure();
    }
    else if(!state.scanning&&autoPolarity&&!receiving&&uint32_t(now-lastPolarityAt)>=6000&&(!state.lastValidAt||uint32_t(now-state.lastValidAt)>6000)){lastPolarityAt=now;inverted=!inverted;reconfigure();}
    serviceHistory();
    while(Serial.available()){
        char c=char(Serial.read());
        if(c=='\r'||c=='\n'){if(commandLen||commandOverflow)handleCommand();commandLen=0;commandOverflow=false;}
        else if(commandLen<sizeof(command)-1)command[commandLen++]=c;
        else commandOverflow=true;
    }
}

#ifndef SONDE_PROBE
void serviceLog(){
    if(!ready||state.scanning||!state.logging||!state.trackCount||loggedRevision==state.trackRevision)return;
    if(!Drivers::SdCard::status().mounted){state.logError=true;return;}
    char path[48];char id[16]{};for(size_t i=0;i<sizeof(id)-1&&trackId[i];i++){char c=trackId[i];id[i]=((c>='A'&&c<='Z')||(c>='0'&&c<='9'))?c:'_';}
    if(!SD.exists("/SONDE"))SD.mkdir("/SONDE");snprintf(path,sizeof(path),"/SONDE/%s.csv",id);
    File file=SD.open(path,FILE_APPEND);if(!file){state.logError=true;return;}
    if(!file.size())file.println("uptime_ms,lat,lon,alt_m,vertical_ms,frequency_khz");
    const auto& t=state.track[state.trackCount-1];size_t n=file.printf("%lu,%.6f,%.6f,%.1f,%.2f,%lu\n",(unsigned long)t.at,t.lat,t.lon,t.alt,t.vertical,(unsigned long)frequency);file.close();state.logError=n==0;if(n)loggedRevision=state.trackRevision;
}
#endif
}
