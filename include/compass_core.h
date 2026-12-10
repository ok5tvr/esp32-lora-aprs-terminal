#pragma once
#include <cstdint>
#include <cmath>
#include <algorithm>
namespace Compass {
constexpr double Pi=3.14159265358979323846;
constexpr uint8_t Address=0x2c, ChipId=0x80;
constexpr uint8_t AxisConfig=0x06, RangeConfig=0x08, Normal50Hz=0x05;
constexpr double CountsPerMicroTesla=37.5; // +/-8 G
struct Raw {int16_t x=0,y=0,z=0;};
inline int16_t signedLE(const uint8_t* b){
    const int32_t u=int32_t(b[0])+(int32_t(b[1])<<8);
    return int16_t(u<32768?u:u-65536);
}
inline Raw decode(const uint8_t* b){return {signedLE(b),signedLE(b+2),signedLE(b+4)};}
inline bool saturated(Raw r){return std::abs(int(r.x))>=30000||std::abs(int(r.y))>=30000||std::abs(int(r.z))>=30000;}
inline double normalize(double a){a=std::fmod(a,360.0);return a<0?a+360:a;}
inline double difference(double a,double b){return normalize(a-b+180)-180;}
inline double smooth(double old,double fresh,double weight=0.25){return normalize(old+weight*difference(fresh,old));}
inline int headingDegrees(double a){return int(std::lround(normalize(a)))%360;}
constexpr uint32_t Magic=0x514d5001;
struct Config{
    uint32_t magic=Magic;
    int16_t minX=0,maxX=0,minY=0,maxY=0;
    int16_t offsetTenths=0,declinationTenths=0;
    uint8_t calibrated=0,reverse=0;
    uint8_t reserved[2]{};
};
static_assert(sizeof(Config)==20,"NVS format");
inline bool spans(const Config& c){
    int dx=int(c.maxX)-c.minX,dy=int(c.maxY)-c.minY;
    return dx>=300&&dy>=300&&dx<=20000&&dy<=20000&&dx<=4*dy&&dy<=4*dx;
}
inline bool valid(const Config& c){
    return c.magic==Magic&&c.calibrated<=1&&c.reverse<=1&&
        c.offsetTenths>=-1800&&c.offsetTenths<=1800&&
        c.declinationTenths>=-900&&c.declinationTenths<=900&&(!c.calibrated||spans(c));
}
struct Capture{
    int16_t minX=32767,maxX=-32768,minY=32767,maxY=-32768;
    uint32_t samples=0;
    void add(Raw r){
        if(saturated(r))return;
        minX=std::min(minX,r.x);maxX=std::max(maxX,r.x);
        minY=std::min(minY,r.y);maxY=std::max(maxY,r.y);
        if(samples<1000000)++samples;
    }
    bool finish(Config& c)const{
        Config next=c;next.minX=minX;next.maxX=maxX;next.minY=minY;next.maxY=maxY;next.calibrated=1;
        if(samples<30||!valid(next))return false;
        c=next;return true;
    }
};
struct Heading{bool valid=false;double magnetic=0,trueDegrees=0,relativeField=0;};
inline Heading calculate(Raw raw,const Config& c){
    Heading h;
    if(!valid(c)||!c.calibrated||saturated(raw))return h;
    const double x=(2.0*raw.x-c.minX-c.maxX)/(c.maxX-c.minX);
    const double y=(2.0*raw.y-c.minY-c.maxY)/(c.maxY-c.minY);
    h.relativeField=std::hypot(x,y);
    // Horizontal-plane field strength relative to calibration. Reject major
    // deviations (interference, near-vertical orientation or poor calibration).
    if(h.relativeField<0.35||h.relativeField>1.8)return h;
    h.magnetic=normalize(std::atan2(c.reverse?y:-y,x)*180.0/Pi+c.offsetTenths/10.0);
    h.trueDegrees=normalize(h.magnetic+c.declinationTenths/10.0);
    h.valid=true;return h;
}
}
