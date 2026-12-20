#pragma once
#include <RadioLib.h>
#include <SPI.h>
namespace Drivers::SharedRadio {
SPIClass& bus();
SX1278& chip();
void open();
void close();
// Reset through TCA9554 E3; do not drive GPIO32.
bool reset();
uint8_t read(uint8_t reg);
int16_t readFei();
void write(uint8_t reg,uint8_t value);
bool beginFsk(float mhz,bool ook);
void diagnostics(const char* label);
}
