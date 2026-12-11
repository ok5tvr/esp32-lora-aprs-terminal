#include "services/rf_th_service.h"
#include "rf_th_protocols.h"
#include "drivers/shared_radio.h"
#include "board_pins.h"
#include <Arduino.h>
#include <atomic>
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <soc/gpio_reg.h>
#include <soc/soc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
namespace RfTh {
namespace {
namespace R=Drivers::SharedRadio;
State v;
// Classic ESP32 has no RMT RX ping-pong/DMA. Continuous edge capture
// avoids waiting for an idle gap and losing a full hardware RMT buffer.
constexpr uint32_t Capacity=2048,Mask=Capacity-1;
static_assert((Capacity&Mask)==0,"power of two");
static_assert(BoardPins::LORA_DIO2==32,"classic ESP32 GPIO32 input register");
// Allocated only for OOK, from internal DRAM (ISR-accessible, not PSRAM).
uint32_t* ring=nullptr;
portMUX_TYPE ringMux=portMUX_INITIALIZER_UNLOCKED;
uint32_t wr=0,rd=0,edgeCount=0,lostCount=0,lastEdge=0;
bool armed=false,lastLevel=false;
QueueHandle_t readingQueue=nullptr;
SemaphoreHandle_t workerDone=nullptr;
TaskHandle_t worker=nullptr;
std::atomic<bool> stopRequested{false};
std::atomic<uint32_t> pairs{0},syncs{0},frames{0},matches{0},glitches{0},unknownBursts{0},queueDrops{0};
uint32_t lastRssiAt=0,lastPrintAt=0,lastRateAt=0,lastEdges=0;
inline bool IRAM_ATTR pinLevel(){return (REG_READ(GPIO_IN1_REG)&1u)!=0;}
void IRAM_ATTR onEdge(){
    uint32_t now=uint32_t(esp_timer_get_time());
    bool level=pinLevel();
    portENTER_CRITICAL_ISR(&ringMux);
    if(armed&&ring&&level!=lastLevel){
        uint32_t us=now-lastEdge;
        // Only durations up to 2s are needed. Long silence still resets sync.
        if(us>2000000u)us=2000000u;
        ++edgeCount;
        if(wr-rd<Capacity){
            ring[wr&Mask]=(us<<1)|uint32_t(lastLevel);
            ++wr;
        }else ++lostCount;
        lastEdge=now;lastLevel=level;
    }
    portEXIT_CRITICAL_ISR(&ringMux);
}
void captureTask(void*){
    PulseFilter cleaner;
    PulseStream normal,inverted;
    SensorBurst burst;
    Reading pendingPrologue;
    bool hasPrologue = false;
    bool legacyEmitted = false;
    uint32_t observedLoss=0;
    uint32_t batch[32];
    auto emit=[](Reading x){if(xQueueSend(readingQueue,&x,0)!=pdTRUE)++queueDrops;};
    auto legacy = [&](Reading reading) {
        if (reading.protocol == Protocol::Prologue) {
            pendingPrologue = reading;
            hasPrologue = true;
        } else {
            legacyEmitted = true;
            emit(reading);
        }
    };
    auto report = [&](SensorBurst::Result result, Reading reading) {
        // Prologue has no checksum. Alecto and Twin Plus can resemble it,
        // so prefer their validated frame when seen in the same burst.
        if (!legacyEmitted) {
            if (result == SensorBurst::Result::Decoded &&
                (!hasPrologue || reading.protocol != Protocol::Prologue)) {
                emit(reading);
            } else if (hasPrologue) {
                emit(pendingPrologue);
            } else if (result == SensorBurst::Result::Unrecognized) {
                ++unknownBursts;
            }
        }
        hasPrologue = legacyEmitted = false;
    };
    while(!stopRequested.load()){
        // Limit work per iteration to keep idle/watchdog and UI responsive
        // even on a noisy channel. ISR never accesses SPI or I2C.
        unsigned processed=0;
        while(processed<Capacity&&!stopRequested.load()){
            unsigned n=0;bool lost=false;
            portENTER_CRITICAL(&ringMux);
            if(lostCount!=observedLoss){
                observedLoss=lostCount;rd=wr;lost=true;
            }
            while(n<32&&rd!=wr){batch[n++]=ring[rd&Mask];++rd;}
            portEXIT_CRITICAL(&ringMux);
            if (lost) {
                cleaner.reset();
                normal.reset();
                inverted.reset();
                burst.reset();
                hasPrologue = legacyEmitted = false;
            }
            if(!n)break;
            uint32_t now=millis();
            for(unsigned k=0;k<n;k++){
                cleaner.segment(bool(batch[k]&1),batch[k]>>1,[&](bool level,unsigned us){
                    normal.segment(level,us,now,legacy);
                    inverted.segment(!level,us,now,legacy);
                });
                burst.segment(bool(batch[k]&1),batch[k]>>1,report);
            }
            processed+=n;
        }
        portENTER_CRITICAL(&ringMux);
        const bool idle = rd == wr && lostCount == observedLoss &&
            uint32_t(esp_timer_get_time()) - lastEdge >= burst.idleUs();
        portEXIT_CRITICAL(&ringMux);
        if (idle) {
            burst.finish(report);
            if (hasPrologue && !legacyEmitted) emit(pendingPrologue);
            hasPrologue = legacyEmitted = false;
        }
        const auto a=normal.stats(),b=inverted.stats();
        pairs.store(a.pairs+b.pairs);syncs.store(a.syncs+b.syncs);
        frames.store(a.frames+b.frames);matches.store(a.matches+b.matches);
        glitches.store(cleaner.glitches);
        vTaskDelay(pdMS_TO_TICKS(2)>0?pdMS_TO_TICKS(2):1);
    }
    xSemaphoreGive(workerDone);
    vTaskDelete(nullptr);
}
void releaseCapture(){
    // Disarm before detaching, including an ISR already in progress.
    portENTER_CRITICAL(&ringMux);armed=false;portEXIT_CRITICAL(&ringMux);
    detachInterrupt(BoardPins::LORA_DIO2);
    stopRequested.store(true);
    if(worker){xSemaphoreTake(workerDone,portMAX_DELAY);worker=nullptr;}
    if(readingQueue){vQueueDelete(readingQueue);readingQueue=nullptr;}
    if(workerDone){vSemaphoreDelete(workerDone);workerDone=nullptr;}
    if(ring){heap_caps_free(ring);ring=nullptr;}
}
bool initCapture(){
    ring=static_cast<uint32_t*>(heap_caps_malloc(Capacity*sizeof(uint32_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    if(!ring){Serial.println("OOK: internal RAM allocation failed");return false;}
    Serial.printf("OOK ring: %u B, free internal %u B\n",
                  unsigned(Capacity*sizeof(uint32_t)),unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)));
    readingQueue=xQueueCreate(16,sizeof(Reading));
    workerDone=xSemaphoreCreateBinary();
    if(!readingQueue||!workerDone)return false;
    pinMode(BoardPins::LORA_DIO2,INPUT);
    stopRequested.store(false);
    portENTER_CRITICAL(&ringMux);
    wr=rd=edgeCount=lostCount=0;
    lastLevel=pinLevel();lastEdge=uint32_t(esp_timer_get_time());armed=true;
    portEXIT_CRITICAL(&ringMux);
    if(xTaskCreatePinnedToCore(captureTask,"rf-ook-edge",4096,nullptr,3,&worker,xPortGetCoreID())!=pdPASS){
        worker=nullptr;return false;
    }
    attachInterrupt(BoardPins::LORA_DIO2,onEdge,CHANGE);
    return true;
}
void remember(Reading x,uint32_t now){
    size_t i=0;
    while(i<v.count){
        auto& y=v.sensors[i].value;
        if(x.protocol==y.protocol&&x.id==y.id&&x.channel==y.channel)break;
        ++i;
    }
    Sensor s{};s.value=x;s.at=now;
    if(i<v.count){
        // Avoid counting the same transmitted burst twice.
        if(uint32_t(now-v.sensors[i].at)<1500&&x.temp10==v.sensors[i].value.temp10&&
           x.humidity==v.sensors[i].value.humidity&&x.battery==v.sensors[i].value.battery)return;
        s.count=v.sensors[i].count+1;
    }else{s.count=1;if(v.count<24)++v.count;else i=23;}
    for(size_t j=i;j>0;j--)v.sensors[j]=v.sensors[j-1];
    v.sensors[0]=s;++v.accepted;
    Serial.printf("TH %s ID=%02X CH=%u T=%.1f RH=%d BAT=%d\n",protocolName(x.protocol),unsigned(x.id),unsigned(x.channel),x.temp10/10.0,x.humidity,x.battery);
}
}
const State& state(){return v;}
void busy(){v.error=Error::RadioBusy;}
bool begin(){
    if(v.ready)return true;
    v.error=Error::None;v.rssi=v.peak=-170;
    v.edges=v.pulses=v.syncs=v.frames=v.matches=v.glitches=v.drops=v.edgesPerSecond=v.unknown=0;
    lastEdges=0;lastRssiAt=lastPrintAt=lastRateAt=millis();
    pairs.store(0);syncs.store(0);frames.store(0);matches.store(0);glitches.store(0);unknownBursts.store(0);queueDrops.store(0);
    if(!R::beginFsk(433.92f,true)){v.error=Error::RadioInit;return false;}
    auto& radio=R::chip();
    // Empirical SX127x OOK profile from rtl_433_ESP: 1.2 kb/s, 250 kHz
    // RxBW, peak slicer, 0.5 dB step, one-chip decrement, RSSI smoothing 2.
    if(radio.setBitRate(1.2f)!=RADIOLIB_ERR_NONE||
       radio.setRxBandwidth(250.0f)!=RADIOLIB_ERR_NONE||
       radio.setRSSIConfig(RADIOLIB_SX127X_RSSI_SMOOTHING_SAMPLES_2,0)!=RADIOLIB_ERR_NONE||
       radio.receiveDirect()!=RADIOLIB_ERR_NONE||radio.standby()!=RADIOLIB_ERR_NONE){
        R::close();v.error=Error::RadioInit;return false;
    }
    // BitSync off, threshold peak, 0.5 dB. Disable preamble and sync
    // filtering; variable-length OOK pulses are not a packet modem.
    R::write(0x14,0x08);
    R::write(0x15,v.floor);
    R::write(0x16,uint8_t(R::read(0x16)&0x1f));
    R::write(0x1f,uint8_t(R::read(0x1f)&0x7f));
    R::write(0x27,uint8_t(R::read(0x27)&0xef));
    if(radio.receiveDirect()!=RADIOLIB_ERR_NONE||
       (R::read(0x31)&0x40)||(R::read(0x14)&0x20)||(R::read(0x40)&0x0c)){
        R::close();v.error=Error::RadioInit;return false;
    }
    if(!initCapture()){releaseCapture();R::close();v.error=Error::CaptureInit;return false;}
    v.ready=true;R::diagnostics("OOK EDGE GPIO32");
    Serial.println("OOK: 433.920 / 1.2k / BW250");
    Serial.printf("OOK CFG: %02X %02X %02X %02X\n",R::read(0x14),R::read(0x15),R::read(0x31),R::read(0x40));
    Serial.printf("OOK BR=%02X%02X BW=%02X\n",R::read(0x02),R::read(0x03),R::read(0x12));
    return true;
}
void stop(){
    if(!v.ready&&!worker)return;
    releaseCapture();R::close();pinMode(BoardPins::LORA_DIO2,INPUT);v.ready=false;
}
void adjustFloor(int delta){
    int n=int(v.floor)+delta;if(n<0)n=0;if(n>127)n=127;
    v.floor=uint8_t(n);
    if(v.ready)R::write(0x15,v.floor);
}
void update(){
    if(!v.ready)return;
    uint32_t now=millis();
    if(uint32_t(now-lastRssiAt)>=20){
        lastRssiAt=now;v.rssi=-float(R::read(0x11))/2.0f;if(v.rssi>v.peak)v.peak=v.rssi;
    }
    uint32_t lost=0;
    portENTER_CRITICAL(&ringMux);v.edges=edgeCount;lost=lostCount;portEXIT_CRITICAL(&ringMux);
    v.level=pinLevel();v.drops=lost+queueDrops.load();v.pulses=pairs.load();v.syncs=syncs.load();
    v.frames=frames.load();v.matches=matches.load();v.glitches=glitches.load();v.unknown=unknownBursts.load();
    if(uint32_t(now-lastRateAt)>=1000){
        v.edgesPerSecond=uint32_t(uint64_t(v.edges-lastEdges)*1000/uint32_t(now-lastRateAt));
        lastEdges=v.edges;lastRateAt=now;
    }
    Reading x;for(unsigned i=0;i<16&&xQueueReceive(readingQueue,&x,0)==pdTRUE;i++)remember(x,now);
    if(uint32_t(now-lastPrintAt)>=3000){
        lastPrintAt=now;
        // Short lines are easier to read on serial monitors with dropped text.
        Serial.printf("E=%lu P=%lu S=%lu\n",(unsigned long)v.edges,(unsigned long)v.pulses,(unsigned long)v.syncs);
        Serial.printf("F=%lu M=%lu OK=%lu UNK=%lu\n",(unsigned long)v.frames,(unsigned long)v.matches,
                      (unsigned long)v.accepted,(unsigned long)v.unknown);
        Serial.printf("GPIO=%u E/s=%lu LOST=%lu G=%lu\n",unsigned(v.level),(unsigned long)v.edgesPerSecond,(unsigned long)v.drops,(unsigned long)v.glitches);
        Serial.printf("RSSI=%.1f PK=%.1f FLOOR=%u\n",v.rssi,v.peak,unsigned(v.floor));
    }
}
}
