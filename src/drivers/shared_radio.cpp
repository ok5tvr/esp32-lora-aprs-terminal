#include "drivers/shared_radio.h"
#include "board_pins.h"
#include "lora_profile.h"
#include <Arduino.h>
#include <Wire.h>
namespace Drivers::SharedRadio {
namespace {
SPIClass spi(HSPI);
SPISettings settings(LoRaProfile::SPI_FREQUENCY_HZ,MSBFIRST,SPI_MODE0);
Module module(BoardPins::LORA_CS,BoardPins::LORA_DIO0,RADIOLIB_NC,RADIOLIB_NC,spi,settings);
SX1278 radio(&module);
bool opened=false;
bool expRead(uint8_t reg,uint8_t& value){
    Wire.beginTransmission(BoardPins::TCA9554_ADDRESS);Wire.write(reg);
    if(Wire.endTransmission(false)!=0||Wire.requestFrom(BoardPins::TCA9554_ADDRESS,uint8_t(1))!=1)return false;
    value=uint8_t(Wire.read());return true;
}
bool expWrite(uint8_t reg,uint8_t value){
    Wire.beginTransmission(BoardPins::TCA9554_ADDRESS);Wire.write(reg);Wire.write(value);
    return Wire.endTransmission()==0;
}
}
SPIClass& bus(){return spi;}
SX1278& chip(){return radio;}
void open(){if(opened)return;pinMode(BoardPins::LORA_DIO2,INPUT);pinMode(BoardPins::LORA_CS,OUTPUT);digitalWrite(BoardPins::LORA_CS,HIGH);spi.begin(BoardPins::LORA_SCLK,BoardPins::LORA_MISO,BoardPins::LORA_MOSI,BoardPins::LORA_CS);opened=true;}
void close(){if(!opened)return;radio.clearPacketReceivedAction();radio.standby();spi.end();opened=false;}
uint8_t read(uint8_t r){spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);spi.transfer(r&127);uint8_t v=spi.transfer(0);digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();return v;}
int16_t readFei() {
    // RegFeiMsb/Lsb auto-increment in a single CS assertion, MSB first.
    spi.beginTransaction(settings);
    digitalWrite(BoardPins::LORA_CS, LOW);
    spi.transfer(0x1D);
    const uint16_t msb = spi.transfer(0);
    const uint16_t lsb = spi.transfer(0);
    digitalWrite(BoardPins::LORA_CS, HIGH);
    spi.endTransaction();
    return static_cast<int16_t>((msb << 8) | lsb);
}
void write(uint8_t r,uint8_t v){spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);spi.transfer(r|128);spi.transfer(v);digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();}
bool reset(){
    // Semtech requires a low pulse >=100 us, then a high-impedance release.
    // TCA9554 register 1 = output latch, 3 = direction (1=input).
    constexpr uint8_t mask=uint8_t(1u<<BoardPins::LORA_RESET_EXIO);
    uint8_t config=0,latch=0;
    pinMode(BoardPins::LORA_DIO2,INPUT);
    if(!expRead(3,config)||!expRead(1,latch)){
        Serial.println("RADIO RESET: TCA9554 read failed");return false;
    }
    const uint8_t released=uint8_t(config|mask);
    // Keep every other pin unchanged, including LCD/touch reset outputs.
    if(!expWrite(3,released)||!expWrite(1,uint8_t(latch&~mask))||
       !expWrite(3,uint8_t(released&~mask))){
        expWrite(3,released);Serial.println("RADIO RESET: E3 assert failed");return false;
    }
    delay(2);
    if(!expWrite(3,released)){
        expWrite(3,released);Serial.println("RADIO RESET: E3 release failed");return false;
    }
    delay(6);
    uint8_t verify=0;
    if(!expRead(3,verify)||verify!=released){Serial.println("RADIO RESET: E3 direction check failed");return false;}
    Serial.println("RADIO RESET E3 OK; DIO2 GPIO32 input");
    return true;
}
bool beginFsk(float mhz,bool ook){
    open();radio.clearPacketReceivedAction();
    if(!reset()){close();return false;}
    int16_t rc=radio.beginFSK(mhz,ook?8.0f:4.8f,ook?5.0f:2.4f,ook?125.0f:12.5f,10,16,ook);
    Serial.printf("FSK INIT %d\n",int(rc));
    if(rc!=RADIOLIB_ERR_NONE){close();return false;}
    rc=radio.setCRC(false);if(rc!=RADIOLIB_ERR_NONE){Serial.printf("CRC ERR %d\n",int(rc));close();return false;}
    rc=radio.setOOK(ook);if(rc!=RADIOLIB_ERR_NONE){Serial.printf("OOK ERR %d\n",int(rc));close();return false;}
    rc=radio.standby();if(rc!=RADIOLIB_ERR_NONE){close();return false;}return true;
}
void diagnostics(const char* label){
    Serial.printf("%s OP=%02X VER=%02X\n",label,read(1),read(0x42));
    Serial.printf("FRF=%02X%02X%02X BW=%02X\n",read(6),read(7),read(8),read(0x12));
    Serial.printf("RX=%02X SYNC=%02X IRQ=%02X/%02X\n",read(0x0d),read(0x27),read(0x3e),read(0x3f));
}
}
