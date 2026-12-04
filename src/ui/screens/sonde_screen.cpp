#include "ui/screens/sonde_screen.h"
#include <Arduino.h>
#include <lvgl.h>
#include <cstdio>
#include "ui/ui_components.h"
#include "app/localization.h"
#include "services/sonde_probe.h"
namespace Ui { namespace SondeScreen {
namespace {lv_obj_t* label=nullptr;lv_obj_t* signal=nullptr;}
void create(){
    resetScreen();createHeader(App::Localization::text("Radiosondy RS41","Radiosondes RS41"));
    label=lv_label_create(lv_scr_act());lv_obj_set_width(label,450);
    lv_obj_set_style_text_font(label,&lv_font_montserrat_14,0);
    lv_obj_align(label,LV_ALIGN_TOP_LEFT,15,52);
    signal=lv_bar_create(lv_scr_act());lv_obj_set_size(signal,440,12);
    lv_obj_align(signal,LV_ALIGN_TOP_MID,0,234);lv_bar_set_range(signal,-130,-30);
    update();
}
void update(){
    if(!label)return;const auto& s=Sonde::probeState();char buf[420];
    if(!s.ready)snprintf(buf,sizeof(buf),"%s",App::Localization::text("APRS aktivni\nOK = spustit SONDE (jen RX)\nTX fronta musi byt prazdna","APRS active\nOK = start SONDE (RX only)\nTX queue must be empty"));
    else {
        const auto& d=s.last;char temp[24]="--";
        if(s.temperatureValid)snprintf(temp,sizeof(temp),"%.1f C",s.temperature);
        char pos[130]="GPS --";
        if(d.gpsValid)snprintf(pos,sizeof(pos),"GPS %.5f %.5f\nAlt %.0f m | V %.1f m/s | H %.1f km/h",d.lat,d.lon,d.alt,d.vV,d.vH*3.6);
        snprintf(buf,sizeof(buf),"SONDE RX | %.3f MHz | %.1f dBm\nRS41 %s | Frame %u | ECC %d/%d\n%s\nTemp %s | RX %lu OK %lu ERR %lu\nAge %lu s | OK: APRS | +/- 10 kHz",s.frequency/1000.0,s.rssi,d.id[0]?d.id:"--",unsigned(d.frameNb),d.ecc1,d.ecc2,pos,temp,(unsigned long)s.frames,(unsigned long)s.valid,(unsigned long)(s.invalid+s.drops),(unsigned long)(s.lastValidAt?(millis()-s.lastValidAt)/1000:0));
    }
    lv_label_set_text(label,buf);lv_bar_set_value(signal,s.ready?int(s.rssi):-130,LV_ANIM_OFF);
}
} }
