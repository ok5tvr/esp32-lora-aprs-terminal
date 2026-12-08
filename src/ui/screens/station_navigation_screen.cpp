#include "ui/screens/station_navigation_screen.h"
#include <Arduino.h>
#include <lvgl.h>
#include "app/localization.h"
#include "services/compass_service.h"
#include "services/geo_utils.h"
#include "ui/compass_dial.h"
#include "ui/ui_components.h"
namespace Ui::StationNavigationScreen {
namespace {
CompassDial dial;
Sonde::Navigation::Heading heading;
lv_obj_t* targetLabel=nullptr;lv_obj_t* bearingLabel=nullptr;lv_obj_t* distanceLabel=nullptr;lv_obj_t* statusLabel=nullptr;lv_obj_t* ageLabel=nullptr;
const char* tr(const char* a,const char* b){return App::Localization::text(a,b);}
lv_obj_t* label(int y,const lv_font_t* font,uint32_t color){
    auto* l=lv_label_create(lv_scr_act());lv_obj_set_pos(l,8,y);lv_obj_set_width(l,304);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_font(l,font,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
    return l;
}
}
void create(){
    resetScreen();createHeader(tr("Navigace k APRS stanici","Navigate to APRS station"));
    heading=Sonde::Navigation::Heading{};
    targetLabel=label(54,&lv_font_montserrat_18,0xF4F7FF);
    dial.create(lv_scr_act(),50,80,220);
    bearingLabel=label(305,&lv_font_montserrat_18,0x64D8DA);
    distanceLabel=label(330,&lv_font_montserrat_28,0xF4F7FF);
    statusLabel=label(368,&lv_font_montserrat_14,0x64D8DA);
    ageLabel=label(389,&lv_font_montserrat_14,0xA6BCCB);
}
void update(const Services::StationStore::Station& station,const Services::PositionReference& reference,uint32_t now,const Services::GpsService::ViewState& gps){
    if(!targetLabel)return;
    lv_label_set_text(targetLabel,station.type==Aprs::EntityType::Station?station.callsign:station.entityName);
    heading.update(false,reference.valid&&reference.fromGps&&gps.hasFix,gps.speedValid,gps.courseValid,gps.speedKmh,gps.courseDegrees);
    const auto& m=Services::MagCompass::view();
    heading.useMagnetic(false,Services::MagCompass::usable(millis()),m.heading);
    Services::DistanceBearing target{};
    if(reference.valid&&station.hasPosition)target=Services::calculateDistanceBearing(reference.latitude,reference.longitude,station.latitude,station.longitude);
    bool arrow=target.valid&&target.distanceKm>=0.005;
    double angle=arrow?Sonde::Navigation::turnAngle(target.bearingDegrees,heading.orientation):0;
    dial.set(heading.orientation,Sonde::Navigation::wholeBearing(angle),arrow);
    if(target.valid){
        if(arrow)lv_label_set_text_fmt(bearingLabel,"%03d° %s",Sonde::Navigation::wholeBearing(target.bearingDegrees),Services::cardinalDirection(target.bearingDegrees));
        else lv_label_set_text(bearingLabel,tr("Blizko cile","Near target"));
        if(target.distanceKm<1)lv_label_set_text_fmt(distanceLabel,"%.0f m",target.distanceKm*1000);
        else lv_label_set_text_fmt(distanceLabel,"%.2f km",target.distanceKm);
    }else{
        lv_label_set_text(bearingLabel,tr("Azimut --","Bearing --"));lv_label_set_text(distanceLabel,"-- km");
    }
    if(!target.valid)lv_label_set_text(statusLabel,!station.hasPosition?tr("Cil nema polohu","Target has no position"):tr("Chybi vlastni poloha","Own position unavailable"));
    else if(heading.magneticUp||heading.courseUp){
        const char* src=heading.magneticUp?"MAG":"GPS";
        const int turn=int(std::lround(angle));
        if(!arrow||std::abs(turn)<=5)lv_label_set_text_fmt(statusLabel,tr("%s %03d° | rovne","%s %03d° | straight"),src,heading.orientation);
        else lv_label_set_text_fmt(statusLabel,tr("%s %03d° | %s %d°","%s %03d° | %s %d°"),src,heading.orientation,turn<0?tr("vlevo","left"):tr("vpravo","right"),std::abs(turn));
    }else lv_label_set_text(statusLabel,tr("Sever nahore","North up"));
    lv_label_set_text_fmt(ageLabel,tr("Poloha: %s | cil %lu s","Position: %s | target %lu s"),reference.fromGps?"GPS":tr("vychozi","default"),(unsigned long)((now-station.lastHeardMs)/1000));
}
}
