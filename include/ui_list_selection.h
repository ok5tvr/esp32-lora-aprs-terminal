#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace Ui::ListSelection {
// Stable identifiers of visible rows, independent of changes in the live store.
struct Key {std::uint8_t kind=0;char name[24]{};};
inline Key makeKey(std::uint8_t kind,const char* name){
    Key k{};k.kind=kind;if(name)std::strncpy(k.name,name,sizeof(k.name)-1);return k;
}
inline bool equal(const Key& a,const Key& b){return a.kind==b.kind&&std::strcmp(a.name,b.name)==0;}
template<std::size_t Capacity> struct Selection {
    Key rendered[Capacity]{};
    std::size_t count=0,index=0;
    bool select(std::size_t i){if(i>=count)return false;index=i;return true;}
    bool move(int direction){
        if(!count||!direction)return false;
        index=direction<0?(index?index-1:count-1):(index+1)%count;return true;
    }
    template<class Row,class KeyOf> void sync(const Row* rows,std::size_t n,KeyOf keyOf){
        const bool had=index<count;
        const Key old=had?rendered[index]:Key{};
        count=n<Capacity?n:Capacity;index=0;
        for(std::size_t i=0;i<count;i++){
            rendered[i]=keyOf(rows[i]);
            if(had&&equal(old,rendered[i]))index=i;
        }
    }
    template<class Row,class KeyOf> const Row* resolve(const Row* live,std::size_t n,KeyOf keyOf) const{
        if(index>=count)return nullptr;
        for(std::size_t i=0;i<n;i++)if(equal(rendered[index],keyOf(live[i])))return &live[i];
        return nullptr;
    }
};
}
