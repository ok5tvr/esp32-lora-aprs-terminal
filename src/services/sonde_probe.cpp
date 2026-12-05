#include "drivers/shared_radio.h"
#include <Arduino.h>
#include <SPI.h>
#include <cstdlib>
#include "board_pins.h"
#include "sonde_capture_core.h"
#include "services/sonde_probe.h"
#include "sonde/third_party/rs_ecc.h"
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
struct RawFrame {uint8_t bytes[510];uint16_t used=0;bool inverted=false;};
struct RxStats {uint32_t bytes=0,sync=0,overruns=0,drops=0;float rssi=-170,peak=-170;int32_t afc=0;uint8_t irq1=0,irq2=0,op=0;};
RawFrame capture;
RxStats rxStats;
QueueHandle_t rxQueue=nullptr;
SemaphoreHandle_t radioLock=nullptr;
TaskHandle_t rxTask=nullptr;
bool workerEnabled=false;
uint32_t lastByteAt=0;
uint16_t wanted=312;
bool wide=false;
bool autoPolarity=true;
uint32_t lastPolarityAt=0;

ProbeState state;
uint32_t scanAt=0,lastTrackAt=0,lastSignalAt=0;
char trackId[16]{};
bool scanRequested=false;
#ifndef SONDE_PROBE
uint32_t loggedRevision=0;
#endif
Rs41Calib calibration;
uint8_t decoded[RS41_EXT_LEN];
uint32_t frequency=403500, start=0, lastReport=0, frames=0, drops=0;
bool active=false, ready=false, inverted=false;
char command[24]{};
size_t commandLen=0;
bool commandOverflow=false;
uint8_t readReg(uint8_t a){return R::read(a);}
void writeReg(uint8_t a,uint8_t v){R::write(a,v);}
void arm(){
    writeReg(0x01,(readReg(1)&0xf8)|1); // standby, preserve RadioLib band
    writeReg(0x3e,0xff);writeReg(0x3f,0xff); // clear IRQ/FIFO
    capture.used=0;wanted=312;active=false;
    writeReg(0x01,(readReg(1)&0xf8)|5); // RX
}
void configure(){
    if(!R::beginFsk(frequency/1000.0f,false)){ready=state.ready=false;return;}
    writeReg(0x0d,0x1e); // reference RS41 AFC/AGC and preamble trigger
    writeReg(0x12,wide?0x0c:0x0d);writeReg(0x13,0x0c); // 12.5 kHz RX, 25 kHz AFC
    writeReg(0x1f,0xa8); // reference preamble detector
    writeReg(0x27,0x57); // reference full eight-byte sync and auto restart
    constexpr uint8_t sync[]={0x08,0x6d,0x53,0x88,0x44,0x69,0x48,0x1f};
    for(size_t i=0;i<8;i++)writeReg(0x28+i,inverted?uint8_t(~sync[i]):sync[i]);
    writeReg(0x30,0x08); // fixed length; no hardware CRC or whitening
    writeReg(0x31,0x41);writeReg(0x32,0xfe); // maximum 510 bytes after sync
    writeReg(0x0e,0x03);writeReg(0x35,15); // FIFO threshold 16 bytes
    rxStats=RxStats{};if(rxQueue)xQueueReset(rxQueue);arm();R::diagnostics("RS41");
    Serial.printf("RX %lu kHz polarity=%s\n",(unsigned long)frequency,inverted?"inverted":"normal");
}
// Dedicated RX worker: single owner of SPI while enabled. Main task takes
// radioLock before reconfiguration or shutdown. No UI/SD/Serial in worker.
void receiveWorker(void*){
    for(;;){
        if(xSemaphoreTake(radioLock,pdMS_TO_TICKS(10))==pdTRUE){
            if(workerEnabled){
                uint32_t now=millis();
                uint8_t flags=readReg(0x3f);
                rxStats.irq1=readReg(0x3e);rxStats.irq2=flags;
                rxStats.op=readReg(1);
                rxStats.rssi=-0.5f*readReg(0x11);
                if(rxStats.rssi>rxStats.peak)rxStats.peak=rxStats.rssi;
                if(flags&0x10){++rxStats.overruns;++rxStats.drops;arm();}
                else {
                    if(!active&&((rxStats.irq1&1)||!(flags&0x40))){
                        active=true;lastByteAt=now;++rxStats.sync;capture.inverted=inverted;
                    }
                    // rdzTTGOsonde-style drain whenever FIFO is not empty.
                    for(unsigned n=0;n<64&&!(flags&0x40)&&capture.used<wanted;++n){
                        capture.bytes[capture.used++]=readReg(0);++rxStats.bytes;lastByteAt=now;
                        if(capture.used==49)wanted=uint16_t(rs41_frame_len_from_raw(capture.bytes[48],inverted)-8);
                        flags=readReg(0x3f);
                        if(flags&0x10)break;
                    }
                    if(flags&0x10){++rxStats.overruns;++rxStats.drops;arm();}
                    else if(capture.used==wanted){
                        rxStats.afc=int32_t(int16_t((uint16_t(readReg(0x1b))<<8)|readReg(0x1c)))*61035/1000;
                        if(xQueueSend(rxQueue,&capture,0)!=pdTRUE)++rxStats.drops;
                        arm();
                    }else if(active&&uint32_t(now-lastByteAt)>160){
                        // Recover standard frame even if the frame type was corrupted.
                        if(capture.used>=312){capture.used=312;if(xQueueSend(rxQueue,&capture,0)!=pdTRUE)++rxStats.drops;}
                        else ++rxStats.drops;
                        arm();
                    }
                }
            }
            xSemaphoreGive(radioLock);
        }
        vTaskDelay(pdMS_TO_TICKS(2)>0?pdMS_TO_TICKS(2):1);
    }
}
void reconfigure(){
    if(!radioLock)return;
    xSemaphoreTake(radioLock,portMAX_DELAY);
    workerEnabled=false;configure();workerEnabled=ready;
    xSemaphoreGive(radioLock);
}
void handleCommand(){
    command[commandLen]=0;
    if(commandOverflow){Serial.println("ERR command too long");return;}
    if(commandLen==1&&command[0]=='i'){autoPolarity=false;inverted=!inverted;reconfigure();return;}
    if(commandLen==1&&command[0]=='a'){autoPolarity=true;lastPolarityAt=millis();return;}
    if(commandLen==1&&command[0]=='w'){wide=!wide;reconfigure();return;}
    if(commandLen<3||command[0]!='f'||command[1]!=' '){Serial.println("Use f 403500 or i");return;}
    char* end=nullptr;unsigned long f=strtoul(command+2,&end,10);
    if(end==command+2||*end||f<400000||f>406000){Serial.println("ERR frequency 400000..406000 kHz");return;}
    frequency=uint32_t(f);state.scanning=false;lastPolarityAt=millis();reconfigure();
}
void emit(const RawFrame& packet){
    ++frames;state.frames=frames;
    Rs41Result result{};memset(decoded,0,sizeof(decoded));
    rs41_raw_to_frame(packet.bytes,int(packet.used),packet.inverted,decoded);
    if(rs41_decode(decoded,int(packet.used)+8,&result,false)&&result.eccOk&&result.frameCrcOk){
        ++state.valid;state.last=result;state.lastValidAt=millis();
        rs41_calib_update(&calibration,&result);
        state.temperatureValid=rs41_temperature(&calibration,&result,&state.temperature);
        if(state.scanning){state.scanning=false;state.scanLocked=true;}
        if(result.gpsValid && std::isfinite(result.lat)&&std::isfinite(result.lon)&&std::abs(result.lat)<=90&&std::abs(result.lon)<=180){
            if(strcmp(trackId,result.id)!=0){state.trackCount=0;lastTrackAt=0;strncpy(trackId,result.id,sizeof(trackId)-1);}
            uint32_t now=millis();
            if(!state.trackCount||uint32_t(now-lastTrackAt)>=2000){
                if(state.trackCount==TrackCapacity){memmove(state.track,state.track+1,sizeof(TrackPoint)*(TrackCapacity-1));--state.trackCount;}
                state.track[state.trackCount++]={result.lat,result.lon,result.alt,result.vV,now};
                lastTrackAt=now;++state.trackRevision;
            }
        }
    }else ++state.invalid;
#ifdef SONDE_PROBE
    Serial.printf("RS41_CANDIDATE %lu kHz RSSI %.1f bytes=%u RAW=",
        (unsigned long)frequency,state.rssi,unsigned(packet.used));
    for(size_t i=0;i<packet.used;i++)Serial.printf("%02X",packet.inverted?uint8_t(~packet.bytes[i]):packet.bytes[i]);
    Serial.println();
#endif
}

}
void beginProbe(){
    state.~ProbeState();new (&state) ProbeState{};frames=drops=0;trackId[0]=0;lastTrackAt=lastSignalAt=0;scanRequested=false;
#ifndef SONDE_PROBE
    loggedRevision=0;
#endif
    rs_init();rs41_calib_reset(&calibration);
#ifdef SONDE_PROBE
    Serial.begin(115200);
#endif
    if(!radioLock)radioLock=xSemaphoreCreateMutex();
    if(!rxQueue)rxQueue=xQueueCreate(3,sizeof(RawFrame));
    if(!radioLock||!rxQueue){ready=state.ready=false;return;}
    ready=state.ready=true;autoPolarity=true;lastPolarityAt=millis();
    reconfigure();
    if(ready&&!rxTask&&xTaskCreatePinnedToCore(receiveWorker,"rs41-rx",4096,nullptr,3,&rxTask,0)!=pdPASS){stopProbe();}
}
void stopProbe(){if(radioLock)xSemaphoreTake(radioLock,portMAX_DELAY);workerEnabled=false;R::close();ready=false;state.ready=false;state.scanning=false;if(radioLock)xSemaphoreGive(radioLock);}
const ProbeState& probeState(){return state;}
void tuneProbe(int delta){if(!ready)return;state.scanning=false;state.scanLocked=false;int n=int(frequency)+delta;if(n>=400000&&n<=406000){frequency=uint32_t(n);state.peak=-170;state.last=Rs41Result{};state.lastValidAt=0;state.temperatureValid=false;rs41_calib_reset(&calibration);lastPolarityAt=millis();reconfigure();}}
void toggleScan(){if(!ready)return;if(state.scanning){state.scanning=false;return;}state.scanning=true;state.scanLocked=false;scanAt=millis();frequency=400000;reconfigure();}
void togglePolarity(){if(!ready)return;autoPolarity=false;inverted=!inverted;state.inverted=inverted;reconfigure();}
void toggleLogging(){state.logging=!state.logging;}
void updateProbe(){
    if(!ready)return;
    uint32_t now=millis();RxStats snapshot;bool receiving;
    xSemaphoreTake(radioLock,portMAX_DELAY);snapshot=rxStats;receiving=active;xSemaphoreGive(radioLock);
    state.frequency=frequency;state.inverted=inverted;state.rssi=snapshot.rssi;state.peak=snapshot.peak;
    state.fifoBytes=snapshot.bytes;state.syncHits=snapshot.sync;state.overruns=snapshot.overruns;
    state.irq1=snapshot.irq1;state.irq2=snapshot.irq2;state.afcHz=snapshot.afc;state.drops=snapshot.drops;drops=snapshot.drops;
    RawFrame packet;while(xQueueReceive(rxQueue,&packet,0)==pdTRUE){emit(packet);}
    if(uint32_t(now-lastSignalAt)>=250){lastSignalAt=now;if(state.signalCount==SignalCapacity){memmove(state.signal,state.signal+1,sizeof(float)*(SignalCapacity-1));--state.signalCount;}state.signal[state.signalCount++]=state.rssi;}
    if(uint32_t(now-lastReport)>=2000){lastReport=now;Serial.printf("RS41 f=%lu P=%u OP=%02X\n",(unsigned long)frequency,unsigned(inverted),snapshot.op);Serial.printf("RSSI %.1f MAX %.1f IRQ %02X/%02X\n",state.rssi,state.peak,state.irq1,state.irq2);Serial.printf("SYNC %lu FIFO %lu AFC %ld\n",(unsigned long)state.syncHits,(unsigned long)state.fifoBytes,(long)state.afcHz);Serial.printf("RX %lu OK %lu ERR %lu OVR %lu\n",(unsigned long)frames,(unsigned long)state.valid,(unsigned long)(state.invalid+drops),(unsigned long)state.overruns);}
    if(state.scanning&&!receiving&&uint32_t(now-scanAt)>=3000){if(autoPolarity&&!inverted)inverted=true;else{inverted=false;frequency=frequency>=406000?400000:frequency+20;}scanAt=now;reconfigure();}
    else if(!state.scanning&&autoPolarity&&!receiving&&uint32_t(now-lastPolarityAt)>=6000&&(!state.lastValidAt||uint32_t(now-state.lastValidAt)>6000)){lastPolarityAt=now;inverted=!inverted;reconfigure();}
    while(Serial.available()){
        char c=char(Serial.read());
        if(c=='\r'||c=='\n'){if(commandLen||commandOverflow)handleCommand();commandLen=0;commandOverflow=false;}
        else if(commandLen<sizeof(command)-1)command[commandLen++]=c;
        else commandOverflow=true;
    }
}

#ifndef SONDE_PROBE
void serviceLog(){
    if(!ready||!state.logging||!state.trackCount||loggedRevision==state.trackRevision)return;
    if(!Drivers::SdCard::status().mounted){state.logError=true;return;}
    char path[48];char id[16]{};for(size_t i=0;i<sizeof(id)-1&&trackId[i];i++){char c=trackId[i];id[i]=((c>='A'&&c<='Z')||(c>='0'&&c<='9'))?c:'_';}
    if(!SD.exists("/SONDE"))SD.mkdir("/SONDE");snprintf(path,sizeof(path),"/SONDE/%s.csv",id);
    File file=SD.open(path,FILE_APPEND);if(!file){state.logError=true;return;}
    if(!file.size())file.println("uptime_ms,lat,lon,alt_m,vertical_ms,frequency_khz");
    const auto& t=state.track[state.trackCount-1];size_t n=file.printf("%lu,%.6f,%.6f,%.1f,%.2f,%lu\n",(unsigned long)t.at,t.lat,t.lon,t.alt,t.vertical,(unsigned long)frequency);file.close();state.logError=n==0;if(n)loggedRevision=state.trackRevision;
}
#endif
}
