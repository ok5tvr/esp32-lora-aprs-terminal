#include "drivers/shared_radio.h"
#include "services/rf_th_service.h"
#include <Arduino.h>
#include <cstdlib>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
namespace RfTh {
namespace {
namespace R=Drivers::SharedRadio;
State s;TimedStream stream;Stream fifoStream;bool opened=false;bool fifoMode=true;unsigned rate=8000;bool invert=false;uint8_t raw[32]{};unsigned rawCount=0;uint32_t fifoClock=0;bool fifoLevel=false,fifoStarted=false;uint32_t run=0;
struct Stats {uint32_t samples=0,edges=0,bursts=0,gaps=0,maxGap=0,pulses=0,shortPulses=0,validGaps=0;uint32_t fifoBytes=0,overruns=0,highHist[8]{},lowHist[8]{};float rssi=-170,peak=-170,floor=-100,threshold=-90;uint8_t op=0,irq1=0,irq2=0;};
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
void configureMode(){
    R::write(1,(R::read(1)&0xf8)|1);
    R::write(0x0d,0x08);R::write(0x1f,0);R::write(0x0e,0);
    uint16_t br=uint16_t(32000000UL/rate);
    R::write(2,br>>8);R::write(3,br);R::write(0x5d,0);
    R::write(0x14,fifoMode?0x20:0x00); // fixed OOK threshold, bit sync in packet mode
    R::write(0x15,uint8_t(-manualThreshold*2));
    R::write(0x27,0x08); // no sync word, unconditional FIFO fill
    R::write(0x30,0);R::write(0x31,fifoMode?0x40:0);R::write(0x32,0);
    R::write(0x35,15);R::write(0x3f,0x10);
    stream.reset();fifoStream.setRate(rate);fifoClock=0;fifoStarted=false;run=0;rawCount=0;
    previous=lastEdge=0;capturing=false;level=false;stats=Stats{};
    R::write(1,(R::read(1)&0xf8)|5);
    delay(5);R::diagnostics(fifoMode?"OOK FIFO":"OOK RSSI");
    Serial.printf("TH MODE %s RATE %u THR %.0f\n",fifoMode?"FIFO":"RSSI",rate,manualThreshold);
    Serial.printf("TH CFG %02X/%02X/%02X\n",R::read(0x14),R::read(0x27),R::read(0x31));
}
void drainFifo(){
    stats.rssi=-0.5f*R::read(0x11);if(stats.rssi>stats.peak)stats.peak=stats.rssi;
    stats.threshold=manualThreshold;
    for(unsigned n=0;n<128;n++){
        uint8_t flags=R::read(0x3f);
        if(flags&0x10){++stats.overruns;R::write(1,(R::read(1)&0xf8)|1);R::write(0x3f,0x10);fifoStream.reset();fifoStarted=false;run=0;R::write(1,(R::read(1)&0xf8)|5);break;}
        if(flags&0x40)break;
        uint8_t b=R::read(0);++stats.fifoBytes;if(rawCount<sizeof(raw))raw[rawCount++]=b;
        if(invert)b=~b;
        for(int k=7;k>=0;k--){
            bool bit=(b>>k)&1;
            if(!fifoStarted){fifoStarted=true;fifoLevel=bit;run=1;continue;}
            if(bit==fifoLevel){if(run<1000000)++run;continue;}
            uint32_t us=uint32_t(uint64_t(run)*1000000/rate);
            unsigned bin=us<200?0:us<400?1:us<700?2:us<1000?3:us<1500?4:us<2500?5:us<5500?6:7;
            if(fifoLevel){++stats.highHist[bin];++stats.pulses;}else ++stats.lowHist[bin];
            ++stats.edges;fifoLevel=bit;run=1;
        }
        fifoClock+=8000000/rate;
        fifoStream.byte(b,fifoClock/1000,[](const Reading& v){xQueueSend(queue,&v,0);});
    }
}
void worker(void*){
    for(;;){
        if(xSemaphoreTake(lock,pdMS_TO_TICKS(10))==pdTRUE){
            if(enabled&&fifoMode){drainFifo();stats.op=R::read(1);stats.irq1=R::read(0x3e);stats.irq2=R::read(0x3f);}
            else if(enabled){
                // Batch 8 ms; give scheduler and mode changes a chance between batches.
                uint32_t until=micros()+4000;
                do {uint32_t start=micros();sample();while(uint32_t(micros()-start)<50)delayMicroseconds(5);}while(int32_t(micros()-until)<0);
                stats.op=R::read(1);stats.irq1=R::read(0x3e);stats.irq2=R::read(0x3f);
            }
            xSemaphoreGive(lock);
        }
        // Yield without a millisecond-scale gap between samples when possible.
        // A periodic scheduler tick can still interrupt the sample stream.
        vTaskDelay(1);
    }
}
}
bool begin(){
    if(opened)return s.ready;
    if(!lock)lock=xSemaphoreCreateMutex();if(!queue)queue=xQueueCreate(12,sizeof(Reading));
    if(!lock||!queue)return false;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(!R::beginFsk(433.920f,true)){xSemaphoreGive(lock);return false;}
    opened=true;fifoMode=true;rate=8000;manualThreshold=-95;invert=false;
    xQueueReset(queue);configureMode();
    s.bytes=s.overruns=s.edges=s.bursts=s.maxGap=0;s.peak=-170;s.ready=true;enabled=true;report=0;
    xSemaphoreGive(lock);
    if(!task&&xTaskCreatePinnedToCore(worker,"ook-rssi",4096,nullptr,3,&task,0)!=pdPASS){stop();return false;}
    return true;
}
void stop(){if(lock)xSemaphoreTake(lock,portMAX_DELAY);enabled=false;capturing=false;if(opened){R::close();opened=false;}s.ready=false;stream.reset();if(lock)xSemaphoreGive(lock);}
const State& state(){return s;}
void update(){
    if(!s.ready)return;
    while(Serial.available()){
        char c=char(Serial.read());
        if(c=='\r'||c=='\n'){
            cmd[cmdLen]=0;
            if(!cmdOverflow&&cmdLen){
                xSemaphoreTake(lock,portMAX_DELAY);
                bool change=false;
                if(!strcmp(cmd,"fifo")){fifoMode=true;change=true;}
                else if(!strcmp(cmd,"rssi")){fifoMode=false;change=true;}
                else if(!strcmp(cmd,"i")){invert=!invert;change=true;}
                else if(cmd[0]=='b'&&cmd[1]==' '){unsigned v=atoi(cmd+2);if(v==4000||v==8000||v==16000){rate=v;change=true;}}
                else if(cmd[0]=='t'&&cmd[1]==' '){float v=atof(cmd+2);if(v>=-115&&v<=-40){manualThreshold=v;change=true;}}
                if(change){xQueueReset(queue);configureMode();}
                xSemaphoreGive(lock);
            }
            cmdLen=0;cmdOverflow=false;
        }else if(cmdLen<sizeof(cmd)-1)cmd[cmdLen++]=c;else cmdOverflow=true;
    }
    Stats a;uint8_t preview[32];unsigned count;bool mode;unsigned bitrate;
    xSemaphoreTake(lock,portMAX_DELAY);a=stats;mode=fifoMode;bitrate=rate;count=rawCount;memcpy(preview,raw,count);rawCount=0;xSemaphoreGive(lock);
    s.fifo=mode;s.rate=bitrate;s.bytes=mode?a.fifoBytes:a.samples;s.overruns=mode?a.overruns:a.gaps;s.edges=a.edges;s.bursts=a.bursts;s.maxGap=a.maxGap;s.rssi=a.rssi;s.peak=a.peak;s.floor=a.floor;s.threshold=a.threshold;s.op=a.op;s.irq1=a.irq1;s.irq2=a.irq2;
    Reading v;while(xQueueReceive(queue,&v,0)==pdTRUE)accept(v);
    uint32_t now=millis();if(uint32_t(now-report)>=2000){report=now;
        Serial.printf("TH %s %u OP %02X IRQ %02X/%02X\n",mode?"FIFO":"RSSI",bitrate,a.op,a.irq1,a.irq2);
        if(mode){Serial.printf("TH FIFO %lu OVR %lu\n",(unsigned long)a.fifoBytes,(unsigned long)a.overruns);Serial.print("RAW ");for(unsigned k=0;k<count;k++)Serial.printf("%02X",preview[k]);Serial.println();for(unsigned k=0;k<8;k++)Serial.printf("HIST %u H%lu L%lu\n",k,(unsigned long)a.highHist[k],(unsigned long)a.lowHist[k]);}
        Serial.printf("TH RSSI %.1f MAX %.1f\n",s.rssi,s.peak);Serial.printf("TH NOISE %.1f THR %.1f\n",s.floor,s.threshold);
        Serial.printf("TH SAMPLES %lu EDGES %lu\n",(unsigned long)s.bytes,(unsigned long)s.edges);Serial.printf("TH BURSTS %lu OK %lu\n",(unsigned long)s.bursts,(unsigned long)s.accepted);Serial.printf("TH GAPS %lu MAXUS %lu\n",(unsigned long)s.overruns,(unsigned long)s.maxGap);Serial.printf("TH PULSE %lu SHORT %lu LOW %lu\n",(unsigned long)a.pulses,(unsigned long)a.shortPulses,(unsigned long)a.validGaps);}
}
}
