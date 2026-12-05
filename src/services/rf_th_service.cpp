#include "drivers/shared_radio.h"
#include "services/rf_th_service.h"
#include <Arduino.h>
#include <SPI.h>
#include "board_pins.h"
namespace RfTh {
namespace {
namespace R = Drivers::SharedRadio;State s;Stream stream;bool opened=false;
uint8_t rd(uint8_t a){return R::read(a);}
void wr(uint8_t a,uint8_t v){R::write(a,v);}
void arm(){wr(1,(rd(1)&0xf8)|1);wr(0x3f,0x10);stream.reset();wr(1,(rd(1)&0xf8)|5);}
void accept(const Reading& v){size_t i=0;for(;i<s.count;i++){auto& x=s.sensors[i].value;if(x.protocol==v.protocol&&x.id==v.id&&x.channel==v.channel)break;}if(i==s.count){if(s.count<24)++s.count;else{ i=0;for(size_t j=1;j<24;j++)if(uint32_t(millis()-s.sensors[j].at)>uint32_t(millis()-s.sensors[i].at))i=j;}s.sensors[i]=Sensor{};}auto& x=s.sensors[i];x.value=v;x.at=millis();++x.count;++s.accepted;}
}
bool begin(){if(opened)return s.ready;if(!R::beginFsk(433.920f,true))return false;opened=true;
    wr(0x0d,0x08); // AGC, no trigger, RX BW 250 kHz (OOK)
    wr(0x0e,0x01); // two-sample RSSI averaging
    wr(0x14,0x28);wr(0x15,15); // bit synchronizer enabled, peak threshold
    wr(0x1f,0);wr(0x27,0x00); // sync off, auto restart off, AA polarity
    wr(0x30,0);wr(0x31,0x40);wr(0x32,0); // unlimited fixed packet
    wr(0x35,15);s.peak=-170;s.ready=true;arm();delay(5);R::diagnostics("OOK");s.op=rd(1);s.irq1=rd(0x3e);s.irq2=rd(0x3f);Serial.printf("RFTH INIT op=%02X ook=%02X sync=%02X packet=%02X len=%02X irq=%02X/%02X\n",s.op,rd(0x14),rd(0x27),rd(0x31),rd(0x32),s.irq1,s.irq2);return true;
}
void stop(){if(opened){R::close();opened=false;}s.ready=false;stream.reset();}
const State& state(){return s;}
void update(){if(!s.ready)return;uint32_t now=millis();s.rssi=-0.5f*rd(0x11);if(s.rssi>s.peak)s.peak=s.rssi;static uint32_t report=0;if(uint32_t(now-report)>=2000){report=now;s.op=rd(1);s.irq1=rd(0x3e);s.irq2=rd(0x3f);Serial.printf("RFTH op=%02X irq=%02X/%02X RSSI=%.1f peak=%.1f FIFO=%lu ERR=%lu\n",s.op,s.irq1,s.irq2,s.rssi,s.peak,(unsigned long)s.bytes,(unsigned long)s.overruns);}for(unsigned n=0;n<128;n++){uint8_t flags=rd(0x3f);if(flags&0x10){++s.overruns;arm();break;}if(flags&0x40)break;uint8_t b=rd(0);++s.bytes;stream.byte(b,now,accept);}}
}
