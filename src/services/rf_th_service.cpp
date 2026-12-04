#include "services/rf_th_service.h"
#include <Arduino.h>
#include <SPI.h>
#include "board_pins.h"
namespace RfTh {
namespace {
SPIClass spi(HSPI);SPISettings settings(2000000,MSBFIRST,SPI_MODE0);State s;Stream stream;bool opened=false;
uint8_t rd(uint8_t a){spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);spi.transfer(a&127);uint8_t v=spi.transfer(0);digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();return v;}
void wr(uint8_t a,uint8_t v){spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);spi.transfer(a|128);spi.transfer(v);digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();}
void arm(){wr(1,0x29);wr(0x3f,0x10);stream.reset();wr(1,0x2d);}
void accept(const Reading& v){size_t i=0;for(;i<s.count;i++){auto& x=s.sensors[i].value;if(x.protocol==v.protocol&&x.id==v.id&&x.channel==v.channel)break;}if(i==s.count){if(s.count<24)++s.count;else{ i=0;for(size_t j=1;j<24;j++)if(uint32_t(millis()-s.sensors[j].at)>uint32_t(millis()-s.sensors[i].at))i=j;}s.sensors[i]=Sensor{};}auto& x=s.sensors[i];x.value=v;x.at=millis();++x.count;++s.accepted;}
}
bool begin(){if(opened)return s.ready;pinMode(BoardPins::LORA_CS,OUTPUT);digitalWrite(BoardPins::LORA_CS,HIGH);pinMode(BoardPins::LORA_RESET,OUTPUT);digitalWrite(BoardPins::LORA_RESET,LOW);delay(2);digitalWrite(BoardPins::LORA_RESET,HIGH);delay(10);spi.begin(BoardPins::LORA_SCLK,BoardPins::LORA_MISO,BoardPins::LORA_MOSI,BoardPins::LORA_CS);opened=true;if(rd(0x42)!=0x12){stop();return false;}
    wr(1,0x28);delay(2);wr(1,0x29);delay(2);
    constexpr uint32_t f=(uint64_t(433920)*524288+16000)/32000;
    wr(6,f>>16);wr(7,f>>8);wr(8,f);wr(2,0x0f);wr(3,0xa0); // 8000 bits/s
    wr(0x0d,0x08);wr(0x12,0x02); // AGC, no trigger, RX BW 250 kHz (OOK)
    wr(0x0e,0x01); // two-sample RSSI averaging
    wr(0x14,0x28);wr(0x15,15); // bit synchronizer enabled, peak threshold
    wr(0x1f,0);wr(0x27,0x00); // sync off, auto restart off, AA polarity
    wr(0x30,0);wr(0x31,0x40);wr(0x32,0); // unlimited fixed packet
    wr(0x35,15);s.peak=-170;s.ready=true;arm();delay(5);s.op=rd(1);s.irq1=rd(0x3e);s.irq2=rd(0x3f);Serial.printf("RFTH INIT op=%02X ook=%02X sync=%02X packet=%02X len=%02X irq=%02X/%02X\\n",s.op,rd(0x14),rd(0x27),rd(0x31),rd(0x32),s.irq1,s.irq2);return true;
}
void stop(){if(opened){wr(1,0x29);spi.end();opened=false;}s.ready=false;stream.reset();}
const State& state(){return s;}
void update(){if(!s.ready)return;uint32_t now=millis();s.rssi=-0.5f*rd(0x11);if(s.rssi>s.peak)s.peak=s.rssi;static uint32_t report=0;if(uint32_t(now-report)>=2000){report=now;s.op=rd(1);s.irq1=rd(0x3e);s.irq2=rd(0x3f);Serial.printf("RFTH op=%02X irq=%02X/%02X RSSI=%.1f peak=%.1f FIFO=%lu ERR=%lu\\n",s.op,s.irq1,s.irq2,s.rssi,s.peak,(unsigned long)s.bytes,(unsigned long)s.overruns);}for(unsigned n=0;n<128;n++){uint8_t flags=rd(0x3f);if(flags&0x10){++s.overruns;arm();break;}if(flags&0x40)break;uint8_t b=rd(0);++s.bytes;stream.byte(b,now,accept);}}
}
