#include "drivers/shared_radio.h"
#include "services/rf_th_service.h"
#include <Arduino.h>
#include <cstdlib>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
namespace RfTh {
namespace {
namespace R=Drivers::SharedRadio;
State s;TimedStream stream;bool opened=false;
struct Stats {uint32_t samples=0,edges=0,bursts=0,gaps=0,maxGap=0,pulses=0,shortPulses=0,validGaps=0;float rssi=-170,peak=-170,floor=-100,threshold=-90;uint8_t op=0,irq1=0,irq2=0;};
Stats stats;SemaphoreHandle_t lock=nullptr;QueueHandle_t queue=nullptr;TaskHandle_t task=nullptr;bool enabled=false;
bool level=false;uint32_t previous=0,lastEdge=0,lastBurst=0,report=0;float floorRssi=-100,manualThreshold=-85;
uint32_t captureStart=0,lastActivity=0,idleUntil=0;bool capturing=false;
char cmd[24]{};size_t cmdLen=0;bool cmdOverflow=false;
void accept(const Reading& v){size_t i=0;for(;i<s.count;i++){auto& x=s.sensors[i].value;if(x.protocol==v.protocol&&x.id==v.id&&x.channel==v.channel)break;}if(i==s.count){if(s.count<24)++s.count;else{ i=0;for(size_t j=1;j<24;j++)if(uint32_t(millis()-s.sensors[j].at)>uint32_t(millis()-s.sensors[i].at))i=j;}s.sensors[i]=Sensor{};}auto& x=s.sensors[i];x.value=v;x.at=millis();++x.count;++s.accepted;Serial.printf("TH ID=%02X T=%.1f RH=%d\n",v.id,v.temp10/10.0,v.humidity);}
void sample(){
    uint32_t us=micros();float rssi=-0.5f*R::read(0x11);stats.rssi=rssi;if(rssi>stats.peak)stats.peak=rssi;
    uint32_t gap=previous?us-previous:0;previous=us;
    // Slow average of quiet samples, not the lowest noise excursion.
    if(!capturing&&rssi<manualThreshold)floorRssi+=0.002f*(rssi-floorRssi);
    stats.floor=floorRssi;stats.threshold=manualThreshold;
    bool next=level?rssi>manualThreshold-3:rssi>=manualThreshold;
    if(capturing&&gap>250){++stats.gaps;if(gap>stats.maxGap)stats.maxGap=gap;stream.reset();level=next;lastEdge=us;}
    if(!capturing){
        if(next&&int32_t(us-idleUntil)>=0){
            capturing=true;captureStart=lastActivity=lastEdge=us;++stats.bursts;
            stream.reset();level=true;
            stream.sample(true,us,millis(),[](const Reading&){});
        }
    }else{
        if(next!=level){
            uint32_t duration=us-lastEdge;
            if(level){++stats.pulses;if(duration>=200&&duration<=850)++stats.shortPulses;}
            else if((duration>=650&&duration<=1350)||(duration>=1550&&duration<=2450)||(duration>=3000&&duration<=5500))++stats.validGaps;
            ++stats.edges;lastEdge=lastActivity=us;level=next;
        }
        stream.sample(level,us,millis(),[](const Reading& v){xQueueSend(queue,&v,0);});
        // Bound each busy interval so the idle task can feed the watchdog.
        if(uint32_t(us-captureStart)>1500000||(!level&&uint32_t(us-lastActivity)>25000)){
            capturing=false;level=false;stream.reset();idleUntil=us+5000;
        }
    }
    ++stats.samples;
}
void worker(void*){
    for(;;){
        if(xSemaphoreTake(lock,pdMS_TO_TICKS(10))==pdTRUE){
            if(enabled){
                // Batch 8 ms; give scheduler and mode changes a chance between batches.
                uint32_t until=micros()+4000;
                do {uint32_t start=micros();sample();while(uint32_t(micros()-start)<50)delayMicroseconds(5);}while(int32_t(micros()-until)<0);
                stats.op=R::read(1);stats.irq1=R::read(0x3e);stats.irq2=R::read(0x3f);
            }
            xSemaphoreGive(lock);
        }
        // Yield without a millisecond-scale gap between samples when possible.
        // A periodic scheduler tick can still interrupt the sample stream.
        if(!capturing) vTaskDelay(1); else taskYIELD();
    }
}
}
bool begin(){
    if(opened)return s.ready;
    if(!lock)lock=xSemaphoreCreateMutex();if(!queue)queue=xQueueCreate(12,sizeof(Reading));
    if(!lock||!queue)return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(!R::beginFsk(433.920f,true)){xSemaphoreGive(lock);return false;}
    opened=true;R::write(0x0d,0x08);R::write(0x0e,0x00); // fastest RSSI smoothing
    R::write(0x31,0x00); // continuous data mode; FIFO not used
    R::write(1,(R::read(1)&0xf8)|5);delay(10);
    stats=Stats{};floorRssi=-0.5f*R::read(0x11);manualThreshold=-85;previous=lastEdge=lastBurst=0;capturing=false;idleUntil=micros();level=false;stream.reset();xQueueReset(queue);
    s.bytes=s.overruns=s.edges=s.bursts=s.maxGap=0;s.peak=-170;s.ready=true;enabled=true;report=0;
    R::diagnostics("OOK RSSI");
    xSemaphoreGive(lock);
    if(!task&&xTaskCreatePinnedToCore(worker,"ook-rssi",4096,nullptr,3,&task,0)!=pdPASS){stop();return false;}
    return true;
}
void stop(){if(lock)xSemaphoreTake(lock,portMAX_DELAY);enabled=false;capturing=false;if(opened){R::close();opened=false;}s.ready=false;stream.reset();if(lock)xSemaphoreGive(lock);}
const State& state(){return s;}
void update(){
    if(!s.ready)return;
    while(Serial.available()){char c=char(Serial.read());if(c=='\r'||c=='\n'){cmd[cmdLen]=0;if(!cmdOverflow&&cmd[0]=='t'&&cmd[1]==' '){char* end=nullptr;float v=strtof(cmd+2,&end);if(end!=cmd+2&&!*end&&v>=-115&&v<=-40){xSemaphoreTake(lock,portMAX_DELAY);manualThreshold=v;capturing=false;level=false;stream.reset();xSemaphoreGive(lock);Serial.printf("TH threshold %.1f\\n",v);}}cmdLen=0;cmdOverflow=false;}else if(cmdLen<sizeof(cmd)-1)cmd[cmdLen++]=c;else cmdOverflow=true;}
    Stats a;xSemaphoreTake(lock,portMAX_DELAY);a=stats;xSemaphoreGive(lock);
    s.bytes=a.samples;s.overruns=a.gaps;s.edges=a.edges;s.bursts=a.bursts;s.maxGap=a.maxGap;s.rssi=a.rssi;s.peak=a.peak;s.floor=a.floor;s.threshold=a.threshold;s.op=a.op;s.irq1=a.irq1;s.irq2=a.irq2;
    Reading v;while(xQueueReceive(queue,&v,0)==pdTRUE)accept(v);
    uint32_t now=millis();if(uint32_t(now-report)>=2000){report=now;
        Serial.printf("TH RSSI %.1f MAX %.1f\n",s.rssi,s.peak);Serial.printf("TH NOISE %.1f THR %.1f\n",s.floor,s.threshold);
        Serial.printf("TH SAMPLES %lu EDGES %lu\n",(unsigned long)s.bytes,(unsigned long)s.edges);Serial.printf("TH BURSTS %lu OK %lu\n",(unsigned long)s.bursts,(unsigned long)s.accepted);Serial.printf("TH GAPS %lu MAXUS %lu\n",(unsigned long)s.overruns,(unsigned long)s.maxGap);Serial.printf("TH PULSE %lu SHORT %lu LOW %lu\n",(unsigned long)a.pulses,(unsigned long)a.shortPulses,(unsigned long)a.validGaps);}
}
}
