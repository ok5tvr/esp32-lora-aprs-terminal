#include "ui/screens/rf_th_screen.h"
#include "services/rf_th_service.h"
#include "ui/ui_components.h"
#include "app/localization.h"
#include <Arduino.h>
#include <cstdio>
namespace Ui::RfThScreen {
namespace {lv_obj_t* status=nullptr;lv_obj_t* labels[4]{};lv_obj_t* values[4]{};lv_obj_t* footers[4]{};size_t offset=0;uint32_t refreshed=0;
const char* tr(const char* a,const char* b){return App::Localization::text(a,b);}
const char* name(RfTh::Protocol p){switch(p){case RfTh::Protocol::Nexus:return "NEXUS";case RfTh::Protocol::Rubicson:return "RUBICSON/EMOS";default:return "PROLOGUE/TX2";}}
}
void create(){resetScreen();createHeader(tr("RF teplomery 433 MHz","RF TH sensors 433 MHz"));offset=0;refreshed=0;status=lv_label_create(lv_scr_act());lv_obj_set_pos(status,12,57);lv_obj_set_width(status,296);lv_obj_set_style_text_font(status,&lv_font_montserrat_14,0);
for(int i=0;i<4;i++){auto* card=lv_obj_create(lv_scr_act());lv_obj_set_size(card,296,73);lv_obj_set_pos(card,12,103+i*76);lv_obj_set_style_radius(card,12,0);lv_obj_set_style_border_color(card,lv_color_hex(0x263B50),0);lv_obj_set_style_border_width(card,1,0);lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(card,lv_color_hex(0x132235),0);lv_obj_set_style_pad_all(card,5,0);labels[i]=lv_label_create(card);lv_obj_set_width(labels[i],282);lv_obj_set_pos(labels[i],2,0);lv_obj_set_style_text_font(labels[i],&lv_font_montserrat_14,0);lv_obj_set_style_text_color(labels[i],lv_color_hex(0xa6bccb),0);values[i]=lv_label_create(card);lv_obj_set_width(values[i],282);lv_obj_set_pos(values[i],2,17);lv_obj_set_style_text_font(values[i],&lv_font_montserrat_22,0);lv_obj_set_style_text_color(values[i],lv_color_hex(0x64D8DA),0);footers[i]=lv_label_create(card);lv_obj_set_width(footers[i],282);lv_obj_set_pos(footers[i],2,43);lv_obj_set_style_text_font(footers[i],&lv_font_montserrat_14,0);lv_obj_set_style_text_color(footers[i],lv_color_hex(0xa6bccb),0);}update();}
void navigate(App::NavigationAction a,App::CommandHandler h,void* c){if(a==App::NavigationAction::Confirm&&h)h(App::Command::RfThToggle,c);else if(a==App::NavigationAction::Up&&offset>=4)offset-=4;else if(a==App::NavigationAction::Down&&offset+4<RfTh::state().count)offset+=4;refreshed=0;}
void update(){if(!status)return;uint32_t now=millis();if(refreshed&&uint32_t(now-refreshed)<500)return;refreshed=now;const auto& s=RfTh::state();char b[128];snprintf(b,sizeof(b),"%s  %.0f/%.0f dBm  THR %.0f\nEdges %lu | Bursts %lu | %u sensors",s.ready?(s.fifo?"FIFO RX":"RSSI RX"):"APRS",s.rssi,s.peak,s.threshold,(unsigned long)s.edges,(unsigned long)s.bursts,unsigned(s.count));lv_label_set_text(status,b);
for(size_t i=0;i<4;i++){if(offset+i>=s.count){lv_label_set_text(labels[i],i==0?tr("OK = start / stop","OK = start / stop"):"--");lv_label_set_text(values[i],"--");lv_label_set_text(footers[i],i==0?tr("Cekam na data senzoru","Waiting for sensor data"):"");continue;}const auto& x=s.sensors[offset+i];const auto& v=x.value;char humidity[16]="--";if(v.humidity>=0)snprintf(humidity,sizeof(humidity),"%d%%",v.humidity);snprintf(b,sizeof(b),"%s %02X   CH%u",name(v.protocol),v.id,v.channel);lv_label_set_text(labels[i],b);
snprintf(b,sizeof(b),"%.1f C     RH %s",v.temp10/10.0,humidity);lv_label_set_text(values[i],b);
snprintf(b,sizeof(b),"%s  |  %lu s",v.battery<0?"BAT ?":v.battery?"BAT OK":"BAT LOW",(unsigned long)((now-x.at)/1000));lv_label_set_text(footers[i],b);}}
}
