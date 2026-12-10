#include "ui/screens/rf_th_screen.h"
#include "services/rf_th_service.h"
#include "ui/ui_components.h"
#include "app/localization.h"
#include <Arduino.h>
#include <lvgl.h>
#include <cstdio>
namespace Ui::RfThScreen {
namespace {
constexpr unsigned PerPage=3;
lv_obj_t* status=nullptr;lv_obj_t* stats=nullptr;lv_obj_t* floorLabel=nullptr;lv_obj_t* startLabel=nullptr;lv_obj_t* footer=nullptr;
lv_obj_t* headings[PerPage]{},*values[PerPage]{},*details[PerPage]{};
unsigned offset=0;uint32_t drawnAt=0;bool dirty=true;
int floorDelta=0;
const char* tr(const char* a,const char* b){return App::Localization::text(a,b);}
const char* protocol(RfTh::Protocol p){switch(p){case RfTh::Protocol::Nexus:return "NEXUS";case RfTh::Protocol::Rubicson:return "RUBICSON";default:return "PROLOGUE";}}
const char* errorText(RfTh::Error e){switch(e){
case RfTh::Error::RadioBusy:return tr("Radio zaneprazdneno","Radio busy");
case RfTh::Error::RadioInit:return tr("Chyba inicializace RF","RF initialization failed");
case RfTh::Error::RmtInit:return tr("Chyba inicializace RMT","RMT initialization failed");
case RfTh::Error::RmtCapture:return tr("Chyba prijmu RMT","RMT capture failed");
default:return tr("Pripraveno","Ready");
}}
lv_obj_t* text(lv_obj_t* parent,int x,int y,int w,const char* value,const lv_font_t* font,uint32_t color){
    auto* l=lv_label_create(parent);lv_obj_set_pos(l,x,y);lv_obj_set_width(l,w);
    lv_obj_set_style_text_font(l,font,0);lv_obj_set_style_text_color(l,lv_color_hex(color),0);
    lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);lv_label_set_text(l,value);return l;
}
void toggle(lv_event_t*){requestNavigation(App::NavigationAction::Confirm);}
void floorClick(lv_event_t* e){floorDelta+=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));dirty=true;}
lv_obj_t* button(int x,int y,int w,int h,const char* title,lv_event_cb_t event,int arg,uint32_t color){
    auto* b=lv_btn_create(lv_scr_act());lv_obj_set_pos(b,x,y);lv_obj_set_size(b,w,h);lv_obj_set_style_radius(b,7,0);
    lv_obj_set_style_pad_all(b,0,0);lv_obj_set_style_bg_color(b,lv_color_hex(color),0);
    lv_obj_add_event_cb(b,event,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(intptr_t(arg)));
    auto* l=lv_label_create(b);lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);lv_label_set_text(l,title);lv_obj_center(l);return l;
}
}
void create(){
    resetScreen();createHeader(tr("RF teplomery","RF thermometers"));
    offset=0;drawnAt=0;dirty=true;floorDelta=0;
    status=text(lv_scr_act(),12,56,184,"433.920 MHz",&lv_font_montserrat_16,0x64D8DA);
    startLabel=button(208,53,100,31,tr("SPUSTIT","START"),toggle,0,0x156B79);
    stats=text(lv_scr_act(),12,86,296,"--",&lv_font_montserrat_14,0xA6BCCB);
    button(12,107,48,29,"- ",floorClick,-2,0x1B3043);
    button(260,107,48,29,"+",floorClick,2,0x1B3043);
    floorLabel=text(lv_scr_act(),65,114,190,"--",&lv_font_montserrat_14,0xA6BCCB);
    lv_obj_set_style_text_align(floorLabel,LV_TEXT_ALIGN_CENTER,0);
    for(unsigned i=0;i<PerPage;i++){
        auto* card=lv_obj_create(lv_scr_act());lv_obj_set_pos(card,12,143+i*80);lv_obj_set_size(card,296,75);
        lv_obj_set_style_pad_all(card,0,0);lv_obj_set_style_radius(card,9,0);
        lv_obj_set_style_bg_color(card,lv_color_hex(0x132235),0);lv_obj_set_style_border_color(card,lv_color_hex(0x345368),0);
        lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
        headings[i]=text(card,8,4,280,"--",&lv_font_montserrat_14,0xA6BCCB);
        values[i]=text(card,8,22,280,"--",&lv_font_montserrat_22,0x64D8DA);
        details[i]=text(card,8,51,280,"--",&lv_font_montserrat_14,0xA6BCCB);
    }
    footer=text(lv_scr_act(),12,389,296,"--",&lv_font_montserrat_14,0xA6BCCB);
    update();
}
void navigate(App::NavigationAction action,App::CommandHandler handler,void* context){
    if(action==App::NavigationAction::Confirm&&handler)handler(App::Command::RfThToggle,context);
    else if(action==App::NavigationAction::Up&&offset>=PerPage)offset-=PerPage;
    else if(action==App::NavigationAction::Down&&offset+PerPage<RfTh::state().count)offset+=PerPage;
    dirty=true;
}
void update(){
    if(!status)return;
    if(floorDelta){RfTh::adjustFloor(floorDelta);floorDelta=0;}
    const uint32_t now=millis();if(!dirty&&uint32_t(now-drawnAt)<300)return;dirty=false;drawnAt=now;
    const auto& s=RfTh::state();
    lv_label_set_text_fmt(status,"433.920 | %s",s.ready?"OOK RX":"APRS");
    lv_label_set_text(startLabel,s.ready?tr("ZASTAVIT","STOP"):tr("SPUSTIT","START"));
    if(s.ready)lv_label_set_text_fmt(stats,"RSSI %.0f | RMT %lu | OK %lu",s.rssi,(unsigned long)s.bursts,(unsigned long)s.accepted);
    else lv_label_set_text(stats,errorText(s.error));
    lv_label_set_text_fmt(floorLabel,tr("Prahovy reg. %u","Slicer floor %u"),unsigned(s.floor));
    for(unsigned i=0;i<PerPage;i++){
        if(offset+i>=s.count){
            lv_label_set_text(headings[i],i==0?tr("Cekam na platne pakety","Waiting for valid packets"):"--");
            lv_label_set_text(values[i],"--");lv_label_set_text(details[i],"--");continue;
        }
        const auto& item=s.sensors[offset+i];const auto& v=item.value;
        lv_label_set_text_fmt(headings[i],"%s ID %02X | CH%u",protocol(v.protocol),unsigned(v.id),unsigned(v.channel));
        char rh[12]="--";if(v.humidity>=0)snprintf(rh,sizeof(rh),"%d%%",v.humidity);
        lv_label_set_text_fmt(values[i],"%.1f C     RH %s",v.temp10/10.0,rh);
        const char* bat=v.battery<0?"BAT ?":v.battery?"BAT OK":"BAT LOW";
        lv_label_set_text_fmt(details[i],tr("%s | stari %lu s","%s | age %lu s"),bat,(unsigned long)((now-item.at)/1000));
    }
    lv_label_set_text_fmt(footer,tr("%u senz. | impulzy %lu | R %lu","%u sensors | pulses %lu | R %lu"),unsigned(s.count),(unsigned long)s.pulses,(unsigned long)s.timeouts);
}
}
