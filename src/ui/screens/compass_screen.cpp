#include "ui/screens/compass_screen.h"
#include <Arduino.h>
#include <lvgl.h>
#include "services/compass_service.h"
#include "services/geo_utils.h"
#include "ui/compass_dial.h"
#include "ui/ui_components.h"
#include "app/localization.h"
namespace Ui::CompassScreen {
namespace {
namespace M=Services::MagCompass;
const char* tr(const char* cz,const char* en){return App::Localization::text(cz,en);}
CompassDial dial;
lv_obj_t* heading=nullptr;lv_obj_t* raw=nullptr;lv_obj_t* status=nullptr;
lv_obj_t* calText=nullptr;lv_obj_t* offset=nullptr;lv_obj_t* decl=nullptr;lv_obj_t* reverse=nullptr;
enum Action{None,Cal,Cancel,OffsetDown,OffsetUp,DeclDown,DeclUp,Reverse,Save};
Action pending=None;
uint32_t lastDraw=0;bool firstDraw=true;
enum Notice{NoNotice,Rotate,Insufficient,Unavailable,Saved,StorageFailed};
Notice notice=NoNotice;
void click(lv_event_t* e){if(pending==None)pending=Action(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));}
lv_obj_t* text(int x,int y,int w,const char* value,const lv_font_t* font,uint32_t color){
    auto* l=lv_label_create(lv_scr_act());lv_obj_set_pos(l,x,y);lv_obj_set_width(l,w);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_font(l,font,0);
    lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
    lv_label_set_text(l,value);return l;
}
lv_obj_t* button(int x,int y,int w,int h,const char* title,Action action,uint32_t color=0x1B3043){
    auto* b=lv_btn_create(lv_scr_act());lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);
    lv_obj_set_style_radius(b,8,0);lv_obj_set_style_pad_all(b,2,0);lv_obj_set_style_bg_color(b,lv_color_hex(color),0);
    lv_obj_add_event_cb(b,click,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(intptr_t(action)));
    auto* l=lv_label_create(b);lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);lv_label_set_text(l,title);lv_obj_center(l);return l;
}
void apply(Action action){
    const auto& v=M::view();
    switch(action){
    case Cal:
        if(v.calibrating){
            bool ok=M::finishCalibration();
            notice=ok?Saved:M::view().calibrating?Insufficient:StorageFailed;
        }else notice=M::startCalibration()?Rotate:Unavailable;
        break;
    case Cancel: M::cancelCalibration();notice=NoNotice;break;
    case OffsetDown:if(!v.calibrating)M::adjustOffset(-50);notice=NoNotice;break;
    case OffsetUp:if(!v.calibrating)M::adjustOffset(50);notice=NoNotice;break;
    case DeclDown:if(!v.calibrating)M::adjustDeclination(-5);notice=NoNotice;break;
    case DeclUp:if(!v.calibrating)M::adjustDeclination(5);notice=NoNotice;break;
    case Reverse:if(!v.calibrating)M::reverseDirection();notice=NoNotice;break;
    case Save:if(!v.calibrating)notice=M::saveSettings()?Saved:StorageFailed;break;
    default:break;
    }
    firstDraw=true;
}
}
void create(){
    resetScreen();createHeader(tr("Kompas QMC5883P","QMC5883P compass"));
    pending=None;notice=NoNotice;firstDraw=true;lastDraw=0;
    dial.create(lv_scr_act(),80,54,160);
    heading=text(10,215,300,"--",&lv_font_montserrat_18,0x64D8DA);
    raw=text(8,238,304,"X --  Y --  Z --",&lv_font_montserrat_14,0xA6BCCB);
    status=text(8,256,304,"--",&lv_font_montserrat_14,0xA6BCCB);
    calText=button(12,276,184,30,tr("KALIBROVAT","CALIBRATE"),Cal,0x156B79);
    button(202,276,106,30,tr("ZRUSIT","CANCEL"),Cancel);
    button(12,310,52,30,"-5",OffsetDown);
    offset=text(68,317,184,"--",&lv_font_montserrat_14,0xF4F7FF);
    button(256,310,52,30,"+5",OffsetUp);
    button(12,344,52,30,"-0.5",DeclDown);
    decl=text(68,351,184,"--",&lv_font_montserrat_14,0xF4F7FF);
    button(256,344,52,30,"+0.5",DeclUp);
    reverse=button(12,378,144,30,tr("SMER: NORMAL","DIR: NORMAL"),Reverse);
    button(162,378,146,30,tr("ULOZIT","SAVE"),Save,0x156B79);
}
void leave(){pending=None;if(M::view().calibrating)M::cancelCalibration();}
void navigate(App::NavigationAction action){
    if(action==App::NavigationAction::Confirm)apply(Cal);
    else if(action==App::NavigationAction::Up)apply(OffsetUp);
    else if(action==App::NavigationAction::Down)apply(OffsetDown);
}
void update(){
    if(pending!=None){auto a=pending;pending=None;apply(a);}
    uint32_t now=millis();if(!firstDraw&&uint32_t(now-lastDraw)<100)return;
    firstDraw=false;lastDraw=now;
    const auto& v=M::view();const bool good=M::usable(now);
    dial.set(0,good?Compass::headingDegrees(v.heading):0,good);
    if(good)lv_label_set_text_fmt(heading,"%03d° %s | MAG",Compass::headingDegrees(v.heading),Services::cardinalDirection(v.heading));
    else lv_label_set_text(heading,v.present?tr("Kurz --","Heading --"):tr("Senzor nenalezen","Sensor not found"));
    if(v.sampleValid)lv_label_set_text_fmt(raw,"X %d  Y %d  Z %d",int(v.raw.x),int(v.raw.y),int(v.raw.z));
    else lv_label_set_text(raw,"X --  Y --  Z --");
    lv_label_set_text_fmt(offset,tr("Montaz %+.1f°","Mount %+.1f°"),v.config.offsetTenths/10.0);
    lv_label_set_text_fmt(decl,tr("Deklinace %+.1f°","Declination %+.1f°"),v.config.declinationTenths/10.0);
    lv_label_set_text(reverse,v.config.reverse?tr("SMER: OBRACENY","DIR: REVERSED"):tr("SMER: NORMAL","DIR: NORMAL"));
    lv_label_set_text(calText,v.calibrating?tr("DOKONCIT","FINISH"):tr("KALIBROVAT","CALIBRATE"));
    uint32_t color=0xA6BCCB;
    if(v.txPaused)lv_label_set_text(status,tr("Pauza pri vysilani","Paused during TX"));
    else if(v.calibrating){
        if(notice==Insufficient)lv_label_set_text(status,tr("Malo dat - otocte o 360°","More data - rotate 360°"));
        else lv_label_set_text_fmt(status,tr("Otacejte vodorovne | %lu","Rotate flat | %lu"),(unsigned long)v.samples);
        color=0xFFD18A;
    }else if(v.storageError||notice==StorageFailed){lv_label_set_text(status,tr("Chyba ulozeni","Storage error"));color=0xFF877D;}
    else if(!v.present||notice==Unavailable){lv_label_set_text(status,tr("Zkontrolujte I2C 0x2C","Check I2C 0x2C"));color=0xFFD18A;}
    else if(!v.config.calibrated){lv_label_set_text(status,tr("Nutna kalibrace","Calibration required"));color=0xFFD18A;}
    else if(!good){lv_label_set_text(status,tr("Vodorovne, mimo ruseni","Keep flat, avoid interference"));color=0xFFD18A;}
    else {lv_label_set_text(status,notice==Saved?tr("Ulozeno | drzte vodorovne","Saved | keep level"):tr("Kalibrovan | drzte vodorovne","Calibrated | keep level"));color=0x6CE3A4;}
    lv_obj_set_style_text_color(status,lv_color_hex(color),0);
}
}
