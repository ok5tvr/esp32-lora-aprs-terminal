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
#ifndef SONDE_PROBE
#include <SD.h>
#include "drivers/sd_card_driver.h"
#endif
namespace Sonde {
namespace {
SPIClass spi(HSPI);
SPISettings settings(4000000, MSBFIRST, SPI_MODE0);
Capture capture;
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
uint8_t readReg(uint8_t address){
    spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);
    spi.transfer(address&0x7f);uint8_t value=spi.transfer(0);
    digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();return value;
}
void writeReg(uint8_t address,uint8_t value){
    spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);
    spi.transfer(address|0x80);spi.transfer(value);
    digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();
}
void arm(){
    writeReg(0x01,0x09); // FSK LF standby; never TX
    writeReg(0x3e,0xff);writeReg(0x3f,0xff); // clear IRQ/FIFO
    capture.reset();active=false;
    writeReg(0x01,0x0d); // FSK LF continuous receive
}
void configure(){
    writeReg(0x01,0x08);delay(2);
    writeReg(0x01,0x09);delay(2);
    const uint32_t f=frf(frequency);
    writeReg(0x06,uint8_t(f>>16));writeReg(0x07,uint8_t(f>>8));writeReg(0x08,uint8_t(f));
    writeReg(0x02,0x1a);writeReg(0x03,0x0a);writeReg(0x5d,0x0b); // 4800 bit/s
    writeReg(0x04,0);writeReg(0x05,39); // 2.4 kHz deviation
    writeReg(0x0d,0x1e); // reference RS41 AFC/AGC and preamble trigger
    writeReg(0x12,0x0d);writeReg(0x13,0x0c); // 12.5 kHz RX, 25 kHz AFC
    writeReg(0x1f,0xa8); // reference preamble detector
    writeReg(0x27,0x57); // reference full eight-byte sync and auto restart
    constexpr uint8_t sync[]={0x08,0x6d,0x53,0x88,0x44,0x69,0x48,0x1f};
    for(size_t i=0;i<8;i++)writeReg(0x28+i,inverted?uint8_t(~sync[i]):sync[i]);
    writeReg(0x30,0x08); // fixed length; no hardware CRC or whitening
    writeReg(0x31,0x41);writeReg(0x32,0x38); // 312 bytes (after sync)
    writeReg(0x0e,0x03);writeReg(0x35,15); // FIFO threshold 16 bytes
    arm();
    Serial.printf("RX %lu kHz polarity=%s\n",(unsigned long)frequency,inverted?"inverted":"normal");
}
void handleCommand(){
    command[commandLen]=0;
    if(commandOverflow){Serial.println("ERR command too long");return;}
    if(commandLen==1&&command[0]=='i'){inverted=!inverted;configure();return;}
    if(commandLen<3||command[0]!='f'||command[1]!=' '){Serial.println("Use f 403500 or i");return;}
    char* end=nullptr;unsigned long f=strtoul(command+2,&end,10);
    if(end==command+2||*end||f<400000||f>406000){Serial.println("ERR frequency 400000..406000 kHz");return;}
    frequency=uint32_t(f);configure();
}
void emit(){
    ++frames;state.frames=frames;
    Rs41Result result{};memset(decoded,0,sizeof(decoded));
    rs41_raw_to_frame(capture.bytes,int(capture.used),inverted,decoded);
    if(rs41_decode(decoded,RS41_STD_LEN,&result,false)&&result.eccOk&&result.frameCrcOk){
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
        (unsigned long)frequency,-0.5f*readReg(0x11),unsigned(capture.used));
    for(size_t i=0;i<capture.used;i++)Serial.printf("%02X",inverted?uint8_t(~capture.bytes[i]):capture.bytes[i]);
    Serial.println();
#endif
}
#ifndef SONDE_PROBE
void serviceLog(){
    if(!ready||!state.logging||active||!state.trackCount||loggedRevision==state.trackRevision)return;
    if(!Drivers::SdCard::status().mounted){state.logError=true;return;}
    char path[48];char id[16]{};for(size_t i=0;i<sizeof(id)-1&&trackId[i];i++){char c=trackId[i];id[i]=((c>='A'&&c<='Z')||(c>='0'&&c<='9'))?c:'_';}
    if(!SD.exists("/SONDE"))SD.mkdir("/SONDE");snprintf(path,sizeof(path),"/SONDE/%s.csv",id);
    File file=SD.open(path,FILE_APPEND);if(!file){state.logError=true;return;}
    if(!file.size())file.println("uptime_ms,lat,lon,alt_m,vertical_ms,frequency_khz");
    const auto& t=state.track[state.trackCount-1];size_t n=file.printf("%lu,%.6f,%.6f,%.1f,%.2f,%lu\n",(unsigned long)t.at,t.lat,t.lon,t.alt,t.vertical,(unsigned long)frequency);file.close();state.logError=n==0;if(n)loggedRevision=state.trackRevision;
}
#endif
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
    pinMode(BoardPins::LORA_CS,OUTPUT);digitalWrite(BoardPins::LORA_CS,HIGH);
    pinMode(BoardPins::LORA_RESET,OUTPUT);digitalWrite(BoardPins::LORA_RESET,LOW);
    delay(2);digitalWrite(BoardPins::LORA_RESET,HIGH);delay(10);
    spi.begin(BoardPins::LORA_SCLK,BoardPins::LORA_MISO,BoardPins::LORA_MOSI,BoardPins::LORA_CS);
    ready=readReg(0x42)==0x12;
    state.ready=ready;
    if(!ready){Serial.println("ERR SX1278 version; probe disabled");return;}
    Serial.println("RS41 RX-only experimental probe; f 403500 / i; no APRS");
    configure();
}
void stopProbe(){if(ready)writeReg(0x01,0x09);ready=false;state.ready=false;state.scanning=false;spi.end();}
const ProbeState& probeState(){return state;}
void tuneProbe(int delta){if(!ready)return;state.scanning=false;state.scanLocked=false;int n=int(frequency)+delta;if(n>=400000&&n<=406000){frequency=uint32_t(n);state.peak=-170;state.last=Rs41Result{};state.lastValidAt=0;state.temperatureValid=false;rs41_calib_reset(&calibration);configure();}}
void toggleScan(){if(!ready)return;if(state.scanning){state.scanning=false;return;}state.scanning=true;state.scanLocked=false;scanAt=millis();frequency=400000;configure();}
void togglePolarity(){if(!ready)return;inverted=!inverted;state.inverted=inverted;configure();}
void toggleLogging(){state.logging=!state.logging;}
void updateProbe(){
    if(!ready)return;
    state.frequency=frequency;state.drops=drops;state.rssi=-0.5f*readReg(0x11);
    uint32_t now=millis();
    state.inverted=inverted;
    if(state.rssi>state.peak)state.peak=state.rssi;
    if(uint32_t(now-lastReport)>=2000&&!active){lastReport=now;Serial.printf("SONDE f=%lu pol=%u op=%02X irq=%02X/%02X RSSI=%.1f peak=%.1f sync=%lu FIFO=%lu RX=%lu OK=%lu ERR=%lu OVR=%lu AFC=%ld\n",(unsigned long)frequency,unsigned(inverted),readReg(1),state.irq1,state.irq2,state.rssi,state.peak,(unsigned long)state.syncHits,(unsigned long)state.fifoBytes,(unsigned long)frames,(unsigned long)state.valid,(unsigned long)(state.invalid+drops),(unsigned long)state.overruns,(long)state.afcHz);}
    if(uint32_t(now-lastSignalAt)>=250){lastSignalAt=now;if(state.signalCount==SignalCapacity){memmove(state.signal,state.signal+1,sizeof(float)*(SignalCapacity-1));--state.signalCount;}state.signal[state.signalCount++]=state.rssi;}
    uint8_t flags=readReg(0x3f);
    if(flags&0x10){++drops;++state.overruns;arm();return;}
    state.irq1=readReg(0x3e);state.irq2=flags;
    state.afcHz=int32_t(int16_t((uint16_t(readReg(0x1b))<<8)|readReg(0x1c)))*61035/1000;
    if(!active&&((state.irq1&1)||!(flags&0x40))){active=true;start=now;++state.syncHits;}
    // Drain every available byte, not only a FIFO threshold event.
    bool payloadReady=(flags&0x04)!=0;
    for(unsigned n=0;n<64 && !(flags&0x40) && !capture.complete();++n){
        capture.append(readReg(0x00));++state.fifoBytes;
        flags=readReg(0x3f);payloadReady|=(flags&0x04)!=0;
        if(flags&0x10){++drops;++state.overruns;arm();return;}
    }
    if(capture.complete()){emit();arm();}
    else if(payloadReady&&(flags&0x40)){++drops;arm();}
    else if(active&&timedOut(now,start)){++drops;arm();}
    if(state.scanning&&!active&&uint32_t(now-scanAt)>=1400){frequency=frequency>=406000?400000:frequency+20;scanAt=now;configure();}
    if(!active){
        while(Serial.available()){
            char c=char(Serial.read());
            if(c=='\r'||c=='\n'){if(commandLen||commandOverflow)handleCommand();commandLen=0;commandOverflow=false;}
            else if(commandLen<sizeof(command)-1)command[commandLen++]=c;
            else commandOverflow=true;
        }
    }
}
#ifndef SONDE_PROBE
void serviceLog(){
    if(!ready||!state.logging||active||!state.trackCount||loggedRevision==state.trackRevision)return;
    if(!Drivers::SdCard::status().mounted){state.logError=true;return;}
    char path[48];char id[16]{};for(size_t i=0;i<sizeof(id)-1&&trackId[i];i++){char c=trackId[i];id[i]=((c>='A'&&c<='Z')||(c>='0'&&c<='9'))?c:'_';}
    if(!SD.exists("/SONDE"))SD.mkdir("/SONDE");snprintf(path,sizeof(path),"/SONDE/%s.csv",id);
    File file=SD.open(path,FILE_APPEND);if(!file){state.logError=true;return;}
    if(!file.size())file.println("uptime_ms,lat,lon,alt_m,vertical_ms,frequency_khz");
    const auto& t=state.track[state.trackCount-1];size_t n=file.printf("%lu,%.6f,%.6f,%.1f,%.2f,%lu\n",(unsigned long)t.at,t.lat,t.lon,t.alt,t.vertical,(unsigned long)frequency);file.close();state.logError=n==0;if(n)loggedRevision=state.trackRevision;
}
#endif
}
