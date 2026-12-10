#include "services/rf_th_service.h"
#include "drivers/shared_radio.h"
#include "board_pins.h"
#include <Arduino.h>
#include <atomic>
#include <driver/rmt_rx.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
namespace RfTh {
namespace {
namespace R=Drivers::SharedRadio;
State v;
// Classic ESP32 lacks RX DMA/ping-pong. Use all 512 RMT hardware symbols
// (up to 12 complete Nexus repeats) and bound a stuck/noisy capture.
constexpr size_t Capacity=512;
rmt_channel_handle_t channel=nullptr;
rmt_symbol_word_t buffers[2][Capacity]{};
rmt_receive_config_t rxConfig{};
QueueHandle_t doneQueue=nullptr,readingQueue=nullptr;
SemaphoreHandle_t workerDone=nullptr;
TaskHandle_t worker=nullptr;
bool enabled=false;
std::atomic<bool> stopRequested{false},captureFailed{false};
std::atomic<uint32_t> bursts{0},pulses{0},timeouts{0},drops{0};
uint32_t lastRssiAt=0,lastPrintAt=0;
bool IRAM_ATTR onRx(rmt_channel_handle_t,const rmt_rx_done_event_data_t* event,void* context){
    BaseType_t wake=pdFALSE;
    size_t n=event->num_symbols;
    xQueueSendFromISR(static_cast<QueueHandle_t>(context),&n,&wake);
    return wake==pdTRUE;
}
bool arm(unsigned slot){
    return rmt_receive(channel,buffers[slot],sizeof(buffers[slot]),&rxConfig)==ESP_OK;
}
void captureTask(void*){
    unsigned slot=0;
    if(!arm(slot))captureFailed.store(true);
    uint32_t started=millis();
    while(!stopRequested.load()&&!captureFailed.load()){
        size_t n=0;
        if(xQueueReceive(doneQueue,&n,pdMS_TO_TICKS(40))!=pdTRUE){
            // Continuous noise may fill classic ESP32's RX memory without an
            // end event. Abort and recover rather than stall indefinitely.
            if(uint32_t(millis()-started)>=1500){
                ++timeouts;
                if(rmt_disable(channel)!=ESP_OK){captureFailed.store(true);break;}
                xQueueReset(doneQueue);
                if(rmt_enable(channel)!=ESP_OK||!arm(slot)){captureFailed.store(true);break;}
                started=millis();
            }
            continue;
        }
        if(stopRequested.load())break;
        unsigned finished=slot;slot^=1;
        if(!arm(slot)){captureFailed.store(true);break;}
        started=millis();
        n=n>Capacity?Capacity:n;
        if(n<2)continue;
        ++bursts;
        PulseStream normal,inverted;
        auto emit=[](Reading x){if(xQueueSend(readingQueue,&x,0)!=pdTRUE)++drops;};
        auto feed=[&](bool level,unsigned duration){
            if(!duration)return;
            ++pulses;
            normal.segment(level,duration,started,emit);
            inverted.segment(!level,duration,started,emit);
        };
        for(size_t i=0;i<n;i++){
            const auto& sym=buffers[finished][i];
            if(!sym.duration0)break;
            feed(sym.level0,sym.duration0);
            if(!sym.duration1)break;
            feed(sym.level1,sym.duration1);
        }
    }
    xSemaphoreGive(workerDone);
    vTaskDelete(nullptr);
}
void releaseRmt(){
    stopRequested.store(true);
    if(worker){xSemaphoreTake(workerDone,portMAX_DELAY);worker=nullptr;}
    if(channel){
        if(enabled)rmt_disable(channel);
        rmt_del_channel(channel);channel=nullptr;
    }
    enabled=false;
    if(doneQueue){vQueueDelete(doneQueue);doneQueue=nullptr;}
    if(readingQueue){vQueueDelete(readingQueue);readingQueue=nullptr;}
    if(workerDone){vSemaphoreDelete(workerDone);workerDone=nullptr;}
}
bool initRmt(){
    doneQueue=xQueueCreate(1,sizeof(size_t));
    readingQueue=xQueueCreate(16,sizeof(Reading));
    workerDone=xSemaphoreCreateBinary();
    if(!doneQueue||!readingQueue||!workerDone)return false;
    rmt_rx_channel_config_t c{};
    c.gpio_num=static_cast<gpio_num_t>(BoardPins::LORA_DIO2);
    c.clk_src=RMT_CLK_SRC_APB;c.resolution_hz=1000000;c.mem_block_symbols=Capacity;
    if(rmt_new_rx_channel(&c,&channel)!=ESP_OK)return false;
    rmt_rx_event_callbacks_t callbacks{};callbacks.on_recv_done=onRx;
    if(rmt_rx_register_event_callbacks(channel,&callbacks,doneQueue)!=ESP_OK)return false;
    rxConfig={};rxConfig.signal_range_min_ns=1500;rxConfig.signal_range_max_ns=12000000;
    if(rmt_enable(channel)!=ESP_OK)return false;
    enabled=true;stopRequested.store(false);captureFailed.store(false);
    // Keep channel operations on the Arduino loop core, above normal UI
    // priority; worker touches RMT only, never SPI or the shared I2C bus.
    return xTaskCreatePinnedToCore(captureTask,"rf-ook",4096,nullptr,3,&worker,xPortGetCoreID())==pdPASS;
}
void remember(Reading x,uint32_t now){
    size_t i=0;
    while(i<v.count){
        auto& y=v.sensors[i].value;
        if(x.protocol==y.protocol&&x.id==y.id&&x.channel==y.channel)break;
        ++i;
    }
    Sensor s{};s.value=x;s.at=now;s.rssi=v.rssi;
    if(i<v.count){
        // Avoid counting the same transmitted burst twice.
        if(uint32_t(now-v.sensors[i].at)<1500&&x.temp10==v.sensors[i].value.temp10&&
           x.humidity==v.sensors[i].value.humidity&&x.battery==v.sensors[i].value.battery)return;
        s.count=v.sensors[i].count+1;
    }else{s.count=1;if(v.count<24)++v.count;else i=23;}
    for(size_t j=i;j>0;j--)v.sensors[j]=v.sensors[j-1];
    v.sensors[0]=s;++v.accepted;
    Serial.printf("TH %u ID=%02X CH=%u T=%.1f RH=%d BAT=%d\n",unsigned(x.protocol),unsigned(x.id),unsigned(x.channel),x.temp10/10.0,x.humidity,x.battery);
}
}
const State& state(){return v;}
void busy(){v.error=Error::RadioBusy;}
bool begin(){
    if(v.ready)return true;
    v.error=Error::None;v.rssi=v.peak=-170;lastRssiAt=lastPrintAt=millis();
    bursts.store(0);pulses.store(0);timeouts.store(0);drops.store(0);
    v.bursts=v.pulses=v.timeouts=v.drops=0;
    if(!R::beginFsk(433.92f,true)){v.error=Error::RadioInit;return false;}
    auto& radio=R::chip();
    // RadioLib maps DIO2 to DATA and selects continuous reception.
    if(radio.receiveDirect()!=RADIOLIB_ERR_NONE||radio.standby()!=RADIOLIB_ERR_NONE){
        R::close();v.error=Error::RadioInit;return false;
    }
    // Continuous mode permits disabling BitSync; pulse-distance protocols
    // have no regular clock. Peak OOK slicer, adjustable raw floor.
    R::write(0x14,uint8_t((R::read(0x14)&0x07)|0x08));
    R::write(0x15,v.floor);
    if(radio.receiveDirect()!=RADIOLIB_ERR_NONE||
       (R::read(0x31)&0x40)||(R::read(0x14)&0x20)||(R::read(0x40)&0x0c)){
        R::close();v.error=Error::RadioInit;return false;
    }
    if(!initRmt()){releaseRmt();R::close();v.error=Error::RmtInit;return false;}
    v.ready=true;R::diagnostics("OOK DIO2 GPIO32");
    Serial.printf("OOK DIRECT CFG14=%02X 15=%02X 31=%02X 40=%02X\n",R::read(0x14),R::read(0x15),R::read(0x31),R::read(0x40));
    return true;
}
void stop(){
    if(!v.ready&&!channel)return;
    releaseRmt();R::close();pinMode(BoardPins::LORA_DIO2,INPUT);v.ready=false;
}
void adjustFloor(int delta){
    int n=int(v.floor)+delta;if(n<0)n=0;if(n>127)n=127;
    v.floor=uint8_t(n);
    if(v.ready)R::write(0x15,v.floor);
}
void update(){
    if(!v.ready)return;
    if(captureFailed.load()){v.error=Error::RmtCapture;stop();return;}
    uint32_t now=millis();
    if(uint32_t(now-lastRssiAt)>=100){lastRssiAt=now;v.rssi=-float(R::read(0x11))/2.0f;if(v.rssi>v.peak)v.peak=v.rssi;}
    v.bursts=bursts.load();v.pulses=pulses.load();v.timeouts=timeouts.load();v.drops=drops.load();
    Reading x;for(unsigned i=0;i<16&&xQueueReceive(readingQueue,&x,0)==pdTRUE;i++)remember(x,now);
    if(uint32_t(now-lastPrintAt)>=3000){
        lastPrintAt=now;
        Serial.printf("OOK RMT bursts=%lu pulses=%lu recover=%lu ok=%lu drop=%lu RSSI=%.1f peak=%.1f floor=%u\n",
            (unsigned long)v.bursts,(unsigned long)v.pulses,(unsigned long)v.timeouts,(unsigned long)v.accepted,(unsigned long)v.drops,v.rssi,v.peak,unsigned(v.floor));
    }
}
}
