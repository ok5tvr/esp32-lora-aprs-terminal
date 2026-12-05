#include "sonde_frequency.h"
#include <cassert>
#include <initializer_list>
int main(){
    uint32_t f=0;
    assert(Sonde::parseFrequencyMHz("401.100",f)&&f==401100);
    assert(Sonde::parseFrequencyMHz("401,1",f)&&f==401100);
    assert(Sonde::parseFrequencyMHz("403.05",f)&&f==403050);
    assert(Sonde::parseFrequencyMHz("400",f)&&f==400000);
    assert(Sonde::parseFrequencyMHz("406.000",f)&&f==406000);
    for(const char* bad:{"","401.","401..1","399.999","406.001","401.1234","401100","-401","40","401a","401.1 ","401,2.3","000","0401"}){assert(!Sonde::parseFrequencyMHz(bad,f));assert(f==406000);}
    assert(!Sonde::parseFrequencyMHz(nullptr,f));
}
