#include "sonde_navigation.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <limits>
using namespace Sonde::Navigation;
int main(){
    assert(wholeBearing(359.7)==0&&wholeBearing(-1)==359);
    assert(turnAngle(10,350)==20&&turnAngle(350,10)==-20);
    assert(turnAngle(90,90)==0&&turnAngle(270,90)==-180);
    auto n=polar(0,100);auto e=polar(90,100);auto s=polar(180,100);auto w=polar(270,100);
    assert(n.x==0&&n.y==-100&&e.x==100&&e.y==0&&s.x==0&&s.y==100&&w.x==-100&&w.y==0);
    auto side=polar(90,40,15);assert(side.x==40&&side.y==15);
    Heading h;h.update(false,true,true,true,3.0,90);assert(!h.courseUp&&h.orientation==0);
    h.update(false,true,true,true,5.0,90);assert(h.courseUp&&h.orientation==90);
    h.update(false,true,true,true,3.0,90);assert(h.courseUp);
    h.update(false,true,true,true,2.0,90);assert(!h.courseUp);
    h.update(false,true,true,true,5.0,350);assert(h.courseUp&&h.orientation==350);
    h.update(true,true,true,true,10.0,350);assert(!h.courseUp);
    h.update(false,false,true,true,20.0,90);assert(!h.courseUp);
    h.update(false,true,true,false,20.0,90);assert(!h.courseUp);
    h.update(false,true,false,true,20.0,90);assert(!h.courseUp);
    h.update(false,true,true,true,20.0,std::numeric_limits<double>::quiet_NaN());assert(!h.courseUp);
    // GPS / north-up fallback with optional magnetometer absent, lost or invalid.
    h.update(false,true,true,true,6.0,125);
    h.useMagnetic(false,false,0);
    assert(!h.magneticUp&&h.courseUp&&h.orientation==125);
    h.useMagnetic(false,true,210);
    assert(h.magneticUp&&h.orientation==210);
    h.update(false,true,true,true,5.0,125);
    h.useMagnetic(false,false,210);
    assert(!h.magneticUp&&h.courseUp&&h.orientation==125);
    h.update(false,true,true,true,0.0,125);
    h.useMagnetic(false,false,210);
    assert(!h.magneticUp&&!h.courseUp&&h.orientation==0);
    h.update(true,true,true,true,10.0,125);
    h.useMagnetic(true,true,210);
    assert(!h.magneticUp&&!h.courseUp&&h.orientation==0);
    Target t{};Services::PositionReference own{};own.valid=true;own.fromGps=true;own.latitude=0;own.longitude=0;
    assert(!solve(own,t,h,1000).valid);
    assert(remember(t,true,"T1234567",401100,0,0.04,12480,1000));
    assert(!remember(t,false,"U7654321",403500,1,1,1,2000));
    assert(!std::strcmp(t.id,"T1234567")&&t.at==1000);
    assert(!remember(t,true,"U7654321",403500,91,1,1,2000));
    auto v=solve(own,t,h,2000);assert(v.valid&&v.showArrow&&!v.stale&&v.ageMs==1000);
    assert(std::fabs(v.distanceKm-4.4478)<0.001&&std::fabs(v.bearing-90)<0.01);
    h.update(false,true,true,true,10,90);v=solve(own,t,h,16000);assert(v.stale&&std::fabs(v.relative)<0.01);
    own.valid=false;assert(!solve(own,t,h,16000).valid);
    own.valid=true;own.longitude=0.04;v=solve(own,t,h,17000);assert(v.valid&&!v.showArrow);
    t.at=0xfffffff0u;v=solve(own,t,h,0x10);assert(v.ageMs==32);
}
