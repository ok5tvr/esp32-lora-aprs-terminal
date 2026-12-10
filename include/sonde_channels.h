#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include "sonde_capture_core.h"
namespace Sonde::Channels {
constexpr unsigned Capacity=16;
constexpr unsigned None=Capacity;
constexpr uint32_t Magic=0x53434801;
constexpr uint32_t DwellMs=3000, FrameGraceMs=4200, LostMs=15000;
struct Entry {
    uint32_t khz=400000;
    uint8_t enabled=0;
    char name[16]{};
    uint8_t reserved[3]{};
};
struct Config {
    uint32_t magic=Magic;
    Entry entries[Capacity]{};
};
static_assert(sizeof(Entry)==24&&sizeof(Config)==388,"Versioned NVS format");
inline Config defaults(){
    Config c{};
    const uint32_t frequencies[Capacity]={402300,402500,402700,403000,404100,404300,404500,404700,405100,405700,405900,405100,405300,401100,404200,400000};
    const char* names[Capacity]={"Greifswald","Schleswig","HH-Sasel","DeBilt","Norderney","Schleswig_2","Meppen","Greifswald_2","Lindenberg","Bergen","Bergen_2","Meppen_2","Essen","Praha","Praha 2",""};
    for(unsigned i=0;i<Capacity;i++){auto& e=c.entries[i];e.khz=frequencies[i];e.enabled=i<15?1:0;std::memcpy(e.name,names[i],std::strlen(names[i])+1);}
    return c;
}
inline bool validName(const char* name){
    if(!name)return false;
    for(unsigned i=0;i<16;i++){
        unsigned char c=name[i];if(c==0)return true;
        if(c<32||c>126)return false;
    }
    return false;
}
inline bool valid(const Config& c){
    if(c.magic!=Magic)return false;
    for(auto& e:c.entries)if(!validFrequency(e.khz)||e.enabled>1||!validName(e.name))return false;
    return true;
}
inline bool uniqueEnabled(const Config& c,unsigned i){
    if(i>=Capacity||!c.entries[i].enabled)return false;
    for(unsigned j=0;j<i;j++)if(c.entries[j].enabled&&c.entries[j].khz==c.entries[i].khz)return false;
    return true;
}
inline unsigned count(const Config& c){
    unsigned n=0;for(unsigned i=0;i<Capacity;i++)if(uniqueEnabled(c,i))++n;return n;
}
inline unsigned next(const Config& c,unsigned current,int direction=1){
    if(direction<0){
        for(unsigned n=1;n<=Capacity;n++){
            unsigned i=(current>=Capacity?Capacity:current);
            i=(i+Capacity-n)%Capacity;
            if(uniqueEnabled(c,i))return i;
        }
    }else{
        for(unsigned n=1;n<=Capacity;n++){
            unsigned i=((current>=Capacity?Capacity-1:current)+n)%Capacity;
            if(uniqueEnabled(c,i))return i;
        }
    }
    return None;
}
inline unsigned ordinal(const Config& c,unsigned index){
    unsigned n=0;
    for(unsigned i=0;i<=index&&i<Capacity;i++)if(uniqueEnabled(c,i))++n;
    return n;
}
constexpr bool advanceDue(uint32_t elapsed,bool receiving,bool locked,uint32_t sinceValid){
    return locked ? (sinceValid>=LostMs&&(!receiving||sinceValid>=LostMs+FrameGraceMs-DwellMs)):
        (elapsed>=DwellMs&&(!receiving||elapsed>=FrameGraceMs));
}
struct View{Config config{};uint32_t revision=0;bool storageError=false;};
}
