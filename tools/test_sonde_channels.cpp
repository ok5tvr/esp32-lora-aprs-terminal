#include "sonde_channels.h"
#include <cassert>
#include <cstring>
using namespace Sonde::Channels;
int main(){
    auto c=defaults();assert(valid(c)&&count(c)==14&&c.entries[13].khz==401100&&!c.entries[15].enabled);
    assert(next(c,None)==0&&next(c,10)==12&&next(c,14)==0&&next(c,0,-1)==14);
    assert(!uniqueEnabled(c,11));assert(ordinal(c,14)==14);
    c.entries[8].enabled=0;assert(uniqueEnabled(c,11)&&count(c)==14);
    for(auto& e:c.entries){e.enabled=0;}
    assert(count(c)==0&&next(c,None)==None&&next(c,0,-1)==None);
    c.entries[15].enabled=1;assert(next(c,None)==15&&next(c,15)==15&&count(c)==1);
    assert(!advanceDue(2999,false,false,0));assert(advanceDue(3000,false,false,0));assert(!advanceDue(3000,true,false,0));assert(advanceDue(4200,true,false,0));
    assert(!advanceDue(50000,false,true,14999));assert(advanceDue(50000,false,true,15000));assert(!advanceDue(50000,true,true,15000));assert(advanceDue(50000,true,true,16200));
    Config copy{};std::memcpy(&copy,&c,sizeof(c));assert(valid(copy));
    copy.entries[15].khz=433775;assert(!valid(copy));copy=c;copy.entries[0].enabled=2;assert(!valid(copy));copy=c;std::memset(copy.entries[0].name,'A',16);assert(!valid(copy));copy=c;copy.magic=0;assert(!valid(copy));
}
