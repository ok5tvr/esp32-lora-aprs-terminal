#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "services/geo_utils.h"

namespace Sonde::Navigation {
constexpr double Pi=3.14159265358979323846;
constexpr uint32_t StaleMs=15000;
constexpr double NearKm=0.005;
// GPS course is direction of travel, not the physical device orientation.
// Hysteresis reduces course/north-up oscillations at walking speeds.
constexpr double EnterCourseKmh=4.0, ExitCourseKmh=2.5;
inline double normalize(double degrees){
    if(!std::isfinite(degrees))return 0;
    degrees=std::fmod(degrees,360.0);
    return degrees<0?degrees+360.0:degrees;
}
inline int wholeBearing(double degrees){
    return int(std::lround(normalize(degrees)))%360;
}
inline double turnAngle(double bearing,double heading){
    return normalize(bearing-heading+180.0)-180.0;
}
struct Point{int x,y;};
inline Point polar(double angle,double radius,double side=0){
    const double a=normalize(angle)*Pi/180.0;
    return {int(std::lround(radius*std::sin(a)+side*std::cos(a))),
        int(std::lround(-radius*std::cos(a)+side*std::sin(a)))};
}
struct Heading {
    bool courseUp=false,magneticUp=false;
    int orientation=0;
    void useMagnetic(bool forceNorth,bool valid,double trueHeading){
        magneticUp=!forceNorth&&valid&&std::isfinite(trueHeading);
        if(magneticUp)orientation=wholeBearing(trueHeading);
    }
    void update(bool forceNorth,bool ownGps,bool speedValid,bool courseValid,double speed,double course){
        magneticUp=false;
        const bool usable=!forceNorth&&ownGps&&speedValid&&courseValid&&std::isfinite(speed)&&
            std::isfinite(course)&&course>=0&&course<=360;
        courseUp=usable&&speed>=(courseUp?ExitCourseKmh:EnterCourseKmh);
        orientation=courseUp?wholeBearing(course):0;
    }
};
struct Target {
    bool valid=false;
    char id[9]{};
    uint32_t frequencyKHz=0,at=0;
    double latitude=0,longitude=0,altitude=0;
};
inline bool remember(Target& t,bool gpsValid,const char* id,uint32_t frequencyKHz,
                     double latitude,double longitude,double altitude,uint32_t now){
    if(!gpsValid||!id||!id[0]||!std::isfinite(latitude)||!std::isfinite(longitude)||
        std::fabs(latitude)>90||std::fabs(longitude)>180)return false;
    t.valid=true;
    std::memset(t.id,0,sizeof(t.id));
    std::strncpy(t.id,id,sizeof(t.id)-1);
    t.frequencyKHz=frequencyKHz;t.latitude=latitude;t.longitude=longitude;t.altitude=altitude;t.at=now;
    return true;
}
struct Solution {
    bool valid=false,showArrow=false,stale=false;
    double distanceKm=0,bearing=0,relative=0;
    uint32_t ageMs=0;
};
inline Solution solve(const Services::PositionReference& own,const Target& target,const Heading& heading,uint32_t now){
    Solution s{};
    if(target.valid){s.ageMs=now-target.at;s.stale=s.ageMs>=StaleMs;}
    if(!own.valid||!target.valid)return s;
    auto d=Services::calculateDistanceBearing(own.latitude,own.longitude,target.latitude,target.longitude);
    if(!d.valid)return s;
    s.valid=true;s.distanceKm=d.distanceKm;s.bearing=normalize(d.bearingDegrees);
    s.relative=turnAngle(s.bearing,heading.orientation);
    s.showArrow=d.distanceKm>=NearKm;
    return s;
}
}
