#include "sonde_capture_core.h"
#include <cassert>
int main(){
    using namespace Sonde;
    static_assert(validFrequency(400000)&&validFrequency(406000));
    static_assert(!validFrequency(399999)&&!validFrequency(406001));
    static_assert(frf(400000)==0x640000);
    static_assert(frf(403500)==6610944);
    Capture c;
    for(unsigned i=0;i<312;i++)assert(c.append(uint8_t(i)));
    assert(c.complete());assert(!c.append(0));
    for(unsigned i=0;i<312;i++)assert(c.bytes[i]==uint8_t(i));
    c.reset();assert(!c.complete());assert(c.used==0);
    assert(!timedOut(900,0));assert(timedOut(901,0));
    assert(!timedOut(20,0xfffffff0));assert(timedOut(1000,0xfffffff0));
}
