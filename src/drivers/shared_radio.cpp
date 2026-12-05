#include "drivers/shared_radio.h"
#include "board_pins.h"
#include "lora_profile.h"
#include <Arduino.h>
namespace Drivers::SharedRadio {
namespace {
SPIClass spi(HSPI);
SPISettings settings(LoRaProfile::SPI_FREQUENCY_HZ,MSBFIRST,SPI_MODE0);
Module module(BoardPins::LORA_CS,BoardPins::LORA_DIO0,BoardPins::LORA_RESET,RADIOLIB_NC,spi,settings);
SX1278 radio(&module);
bool opened=false;
}
SPIClass& bus(){return spi;}
SX1278& chip(){return radio;}
void open(){if(opened)return;pinMode(BoardPins::LORA_CS,OUTPUT);digitalWrite(BoardPins::LORA_CS,HIGH);spi.begin(BoardPins::LORA_SCLK,BoardPins::LORA_MISO,BoardPins::LORA_MOSI,BoardPins::LORA_CS);opened=true;}
void close(){if(!opened)return;radio.clearPacketReceivedAction();radio.standby();spi.end();opened=false;}
uint8_t read(uint8_t r){spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);spi.transfer(r&127);uint8_t v=spi.transfer(0);digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();return v;}
void write(uint8_t r,uint8_t v){spi.beginTransaction(settings);digitalWrite(BoardPins::LORA_CS,LOW);spi.transfer(r|128);spi.transfer(v);digitalWrite(BoardPins::LORA_CS,HIGH);spi.endTransaction();}
bool beginFsk(float mhz,bool ook){
    open();radio.clearPacketReceivedAction();radio.reset();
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
