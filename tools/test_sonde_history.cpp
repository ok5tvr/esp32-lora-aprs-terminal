#include "sonde_history.h"
#include <cassert>
#include <cstdio>
using namespace Sonde::History;
int main(){
    List h;assert(valid(h));
    assert(heard(h,"A1234567",401100,1796486400)==Change::Priority);
    assert(h.count==1&&h.entries[0].utc==1796486400);
    assert(heard(h,"A1234567",401100,1796486400)==Change::None);
    assert(heard(h,"A1234567",401100,1796486460)==Change::Time&&h.count==1);
    assert(heard(h,"B1234567",403500,1796486500)==Change::Priority);
    assert(heard(h,"A1234567",401120,1796486510)==Change::Priority);
    assert(h.count==2&&!strcmp(h.entries[0].id,"A1234567")&&h.entries[0].frequencyKHz==401120);
    assert(!strcmp(h.entries[1].id,"B1234567"));
    for(unsigned i=0;i<12;i++){char id[9];snprintf(id,sizeof(id),"T%07u",i);assert(heard(h,id,402000,1796486600+i)==Change::Priority);}
    assert(h.count==10&&!strcmp(h.entries[0].id,"T0000011")&&!strcmp(h.entries[9].id,"T0000002"));
    assert(heard(h,"T0000002",402000,1796487000)==Change::Priority);
    assert(h.count==10&&!strcmp(h.entries[0].id,"T0000002")&&!strcmp(h.entries[1].id,"T0000011"));
    assert(heard(h,"T0000002",402000,0)==Change::Time&&h.entries[0].utc==0);
    assert(heard(h,"bad",402000,0)==Change::None);
    assert(heard(h,"X1234567",433775,0)==Change::None);
    assert(valid(h));
    List loaded{};memcpy(&loaded,&h,sizeof(h));assert(valid(loaded)&&!memcmp(&loaded,&h,sizeof(h)));
    loaded.count=11;assert(!valid(loaded));loaded=h;loaded.entries[1]=loaded.entries[0];assert(!valid(loaded));
    loaded=h;loaded.entries[0].utc=1;assert(!valid(loaded));
    loaded=h;loaded.magic=0;assert(!valid(loaded));
}
