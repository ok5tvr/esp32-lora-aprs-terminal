#include "ui/screens/rf_th_screen.h"
#include "services/rf_th_service.h"
#include "ui/ui_components.h"
#include "app/localization.h"
#include <Arduino.h>
#include <cstdio>
namespace Ui::RfThScreen {
namespace {lv_obj_t* status=nullptr;lv_obj_t* labels[4]{};size_t offset=0;uint32_t refreshed=0;
const char* tr(const char* a,const char* b){return App::Localization::text(a,b);}
const char* name(RfTh::Protocol p){switch(p){case RfTh::Protocol::Nexus:return "NEXUS";case RfTh::Protocol::Rubicson:return "RUBICSON/EMOS";default:return "PROLOGUE/TX2";}}
}
void create(){resetScreen();createHeader(tr("RF teplomery 433 MHz","RF TH sensors 433 MHz"));offset=0;refreshed=0;status=lv_label_create(lv_scr_act());lv_obj_set_pos(status,10,48);lv_obj_set_width(status,460);
for(int i=0;i<4;i++){auto* card=lv_obj_create(lv_scr_act());lv_obj_set_size(card,224,77);lv_obj_set_pos(card,10+(i%2)*236,83+(i/2)*83);lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(card,lv_color_hex(0x243650),0);lv_obj_set_style_pad_all(card,5,0);labels[i]=lv_label_create(card);lv_obj_set_width(labels[i],212);lv_obj_set_style_text_font(labels[i],&lv_font_montserrat_14,0);lv_obj_set_style_text_color(labels[i],lv_color_hex(0xe4efff),0);}update();}
void navigate(App::NavigationAction a,App::CommandHandler h,void* c){if(a==App::NavigationAction::Confirm&&h)h(App::Command::RfThToggle,c);else if(a==App::NavigationAction::Up&&offset>=4)offset-=4;else if(a==App::NavigationAction::Down&&offset+4<RfTh::state().count)offset+=4;refreshed=0;}
void update(){if(!status)return;uint32_t now=millis();if(refreshed&&uint32_t(now-refreshed)<500)return;refreshed=now;const auto& s=RfTh::state();char b[128];snprintf(b,sizeof(b),"%s | RSSI %.0f/%.0f | THR %.0f\nEdges %lu | Bursts %lu | %u sensors",s.ready?(s.fifo?"FIFO RX":"RSSI RX"):"APRS",s.rssi,s.peak,s.threshold,(unsigned long)s.edges,(unsigned long)s.bursts,unsigned(s.count));lv_label_set_text(status,b);
for(size_t i=0;i<4;i++){if(offset+i>=s.count){lv_label_set_text(labels[i],i==0?tr("OK = start / stop","OK = start / stop"):"--");continue;}const auto& x=s.sensors[offset+i];const auto& v=x.value;char humidity[16]="--";if(v.humidity>=0)snprintf(humidity,sizeof(humidity),"%d%%",v.humidity);snprintf(b,sizeof(b),"%s %02X CH%u\n%.1f C   RH %s\n%s | %lu s",name(v.protocol),v.id,v.channel,v.temp10/10.0,humidity,v.battery<0?"BAT ?":v.battery?"BAT OK":"BAT LOW",(unsigned long)((now-x.at)/1000));lv_label_set_text(labels[i],b);}}
}
