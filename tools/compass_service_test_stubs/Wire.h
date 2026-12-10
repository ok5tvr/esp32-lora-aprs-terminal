#pragma once
#include <cstdint>
#include <cassert>
struct FakeWire {
    bool present=false;
    uint8_t chipId=0x80;
    unsigned transmissions=0,reads=0;
    uint8_t reg=0,index=0,written=0;
    void beginTransmission(uint8_t address){assert(address==0x2c);++transmissions;written=0;}
    void write(uint8_t value){if(!written)reg=value;++written;}
    uint8_t endTransmission(bool=true){return present?0:2;}
    uint8_t requestFrom(uint8_t address,uint8_t n){assert(address==0x2c);++reads;index=0;return present?n:0;}
    int available(){return 0;}
    int read(){++index;if(reg==0)return chipId;if(reg==0x09)return 1;return 0;}
};
extern FakeWire Wire;
