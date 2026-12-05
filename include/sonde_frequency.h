#pragma once
#include <stdint.h>
#include "sonde_capture_core.h"
namespace Sonde {
// Decimal MHz input, exactly three whole digits and optionally 1-3 decimals.
// Integer arithmetic avoids floating-point rounding when tuning to kHz.
constexpr bool parseFrequencyMHz(const char* text,uint32_t& out){
    if(!text)return false;
    uint32_t whole=0,frac=0;unsigned n=0;
    while(*text>='0'&&*text<='9'){if(++n>3)return false;whole=whole*10+uint32_t(*text++-'0');}
    if(n!=3)return false;
    if(*text=='.'||*text==','){
        ++text;n=0;
        while(*text>='0'&&*text<='9'){if(++n>3)return false;frac=frac*10+uint32_t(*text++-'0');}
        if(!n)return false;
        while(n++<3)frac*=10;
    }
    if(*text)return false;
    uint32_t khz=whole*1000+frac;
    if(!validFrequency(khz))return false;
    out=khz;return true;
}
}
