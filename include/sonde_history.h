#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "sonde_capture_core.h"
namespace Sonde::History {
constexpr size_t Capacity=10;
constexpr uint32_t Magic=0x53483101; // SH1, format version 1
constexpr bool validEpoch(uint32_t t){return t>=946684800u&&t<=4102444799u;}
struct Entry {
    char id[9]{};
    uint8_t reserved[3]{};
    uint32_t frequencyKHz=0,utc=0; // 0 = unavailable
};
struct List {
    uint32_t magic=Magic,count=0;
    Entry entries[Capacity]{};
};
static_assert(sizeof(Entry)==20&&sizeof(List)==208,"NVS format must remain stable");
inline bool validId(const char* id){
    if(!id)return false;
    for(size_t i=0;i<8;i++){if(id[i]<0x21||id[i]>0x7e)return false;}
    return id[8]==0;
}
inline bool valid(const List& list){
    if(list.magic!=Magic||list.count>Capacity)return false;
    for(size_t i=0;i<list.count;i++){
        const auto& e=list.entries[i];
        if(!validId(e.id)||!validFrequency(e.frequencyKHz)||(e.utc&&!validEpoch(e.utc)))return false;
        for(size_t j=0;j<i;j++)if(!memcmp(e.id,list.entries[j].id,8))return false;
    }
    return true;
}
enum class Change{None,Time,Priority};
inline Change heard(List& list,const char* id,uint32_t khz,uint32_t utc){
    if(!validId(id)||!validFrequency(khz))return Change::None;
    if(!validEpoch(utc))utc=0;
    size_t i=0;
    while(i<list.count&&memcmp(list.entries[i].id,id,8))++i;
    if(i==0&&list.count&&list.entries[0].frequencyKHz==khz){
        if(list.entries[0].utc==utc)return Change::None;
        list.entries[0].utc=utc;
        return Change::Time;
    }
    if(i==list.count&&list.count<Capacity)++list.count;
    size_t shift=i<Capacity?i:Capacity-1;
    for(size_t j=shift;j>0;j--)list.entries[j]=list.entries[j-1];
    list.entries[0]=Entry{};
    memcpy(list.entries[0].id,id,8);
    list.entries[0].frequencyKHz=khz;
    list.entries[0].utc=utc;
    return Change::Priority;
}
struct View{List list{};uint32_t revision=0;bool storageError=false;};
}
