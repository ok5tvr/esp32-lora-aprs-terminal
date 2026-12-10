#include "compass_core.h"
#include <cassert>
#include <cmath>
using namespace Compass;
int main(){
    static_assert(Address==0x2c&&ChipId==0x80&&RangeConfig==0x08&&Normal50Hz==0x05);
    uint8_t raw[]={0x00,0x80,0xff,0x7f,0xfe,0xff};
    auto r=decode(raw);assert(r.x==-32768&&r.y==32767&&r.z==-2&&saturated(r));
    Config c{};assert(valid(c)&&!calculate({900,0,500},c).valid);
    Capture cap;assert(!cap.finish(c));
    for(int i=0;i<80;i++){double a=i*Pi/40;cap.add({int16_t(200+1000*std::cos(a)),int16_t(-300+800*std::sin(a)),500});}
    assert(cap.finish(c)&&valid(c)&&c.calibrated);
    assert(headingDegrees(calculate({1200,-300,500},c).magnetic)==0);
    assert(headingDegrees(calculate({200,-1100,500},c).magnetic)==90);
    assert(headingDegrees(calculate({-800,-300,500},c).magnetic)==180);
    assert(headingDegrees(calculate({200,500,500},c).magnetic)==270);
    c.offsetTenths=100;c.declinationTenths=50;
    assert(headingDegrees(calculate({1200,-300,500},c).trueDegrees)==15);
    c.reverse=1;assert(headingDegrees(calculate({200,-1100,500},c).trueDegrees)==285);
    assert(!calculate({200,-300,500},c).valid&&!calculate({8000,8000,500},c).valid);
    assert(std::fabs(smooth(359,1,0.5))<1e-8&&headingDegrees(359.9)==0);
    c.magic=0;assert(!valid(c));
}
