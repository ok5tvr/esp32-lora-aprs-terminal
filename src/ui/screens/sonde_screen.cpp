#include "ui/screens/sonde_screen.h"
#include <Arduino.h>
#include <lvgl.h>
#include <cstdio>
#include <cmath>
#include "ui/ui_components.h"
#include "ui/menu_card.h"
#include "app/localization.h"
#include "services/sonde_probe.h"
namespace Ui { namespace SondeScreen {
namespace {
enum Page {Home,Rx,Scan,Hunt,Map,Signal,History,Settings};
Page page=Home;int selected=0;bool dirty=false;
lv_obj_t* rxHero=nullptr;lv_obj_t* rxId=nullptr;lv_obj_t* rxAltitude=nullptr;lv_obj_t* panel=nullptr;lv_obj_t* title=nullptr;lv_obj_t* body=nullptr;lv_obj_t* status=nullptr;lv_obj_t* tiles[7]{};lv_obj_t* chart=nullptr;lv_chart_series_t* series=nullptr;lv_obj_t* canvas=nullptr;lv_obj_t* marker=nullptr;lv_obj_t* own=nullptr;lv_obj_t* line=nullptr;
lv_obj_t* scanAxis=nullptr;lv_obj_t* scanList=nullptr;lv_obj_t* scanHint=nullptr;uint32_t drawnSpectrum=0xffffffff;
lv_point_t points[Sonde::TrackCapacity];uint32_t mapRev=0xffffffff;
const char* tr(const char* a,const char* b){return App::Localization::text(a,b);}
const char* name(int i){switch(i){case 0:return tr("Prijem RS41","RS41 receiver");case 1:return tr("Vyhledavani","Scan");case 2:return tr("Navigace","Hunt");case 3:return tr("Offline mapa","Offline map");case 4:return tr("Sila signalu","Signal");case 5:return tr("Historie / SD","History / SD");default:return tr("Nastaveni","Settings");}}
const char* desc(int i){switch(i){case 0:return "FSK / ECC / GPS";case 1:return "400-406 MHz";case 2:return tr("Vzdalenost a azimut","Distance and bearing");case 3:return tr("Poloha a trasa","Position and track");case 4:return "RSSI / dBm";case 5:return "CSV / SD";default:return tr("Polarita, ladeni","Polarity, tuning");}}
void click(lv_event_t* e){selected=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));page=Page(selected+1);dirty=true;}
lv_obj_t* label(lv_obj_t* parent,int x,int y,int w,const char* text){auto* l=lv_label_create(parent);lv_obj_set_width(l,w);lv_obj_set_pos(l,x,y);lv_label_set_text(l,text);lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);return l;}
void build(){
    if(panel)lv_obj_del(panel);
    panel=lv_obj_create(lv_scr_act());lv_obj_remove_style_all(panel);lv_obj_set_size(panel,320,362);lv_obj_set_pos(panel,0,50);lv_obj_clear_flag(panel,LV_OBJ_FLAG_SCROLLABLE);
    title=body=status=chart=canvas=marker=own=line=rxHero=rxId=rxAltitude=nullptr;series=nullptr;mapRev=0xffffffff;scanAxis=scanList=scanHint=nullptr;drawnSpectrum=0xffffffff;
    if(page==Home){
        using I=MenuIcons::Icon;
        const I symbols[]={I::Balloon,I::Scan,I::Gps,I::Map,I::Diagnostics,I::History,I::Settings};
        for(int i=0;i<7;i++){auto* b=MenuCard::create(panel,46,name(i),desc(i),symbols[i],0x8AB9FF);tiles[i]=b;lv_obj_set_pos(b,12,2+i*48);lv_obj_add_event_cb(b,click,LV_EVENT_CLICKED,reinterpret_cast<void*>(intptr_t(i)));}
        status=label(panel,12,340,296,"--");lv_obj_set_height(status,18);lv_label_set_long_mode(status,LV_LABEL_LONG_DOT);
    }else{
        title=label(panel,12,2,296,name(int(page)-1));lv_obj_set_style_text_font(title,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(title,lv_color_hex(0x56c7ff),0);
        if(page==Map){canvas=lv_canvas_create(panel);lv_obj_set_pos(canvas,0,22);lv_obj_set_size(canvas,Services::MapService::VIEW_WIDTH,Services::MapService::VIEW_HEIGHT);line=lv_line_create(panel);lv_obj_set_pos(line,0,22);lv_obj_set_style_line_color(line,lv_color_hex(0xffa040),0);lv_obj_set_style_line_width(line,2,0);marker=label(panel,0,0,70,"RS41");own=label(panel,0,0,65,"GPS");lv_obj_set_style_text_color(marker,lv_color_hex(0xff4040),0);lv_obj_set_style_text_color(own,lv_color_hex(0x40aaff),0);lv_obj_add_flag(canvas,LV_OBJ_FLAG_HIDDEN);}
        else if(page==Scan){
            body=label(panel,12,26,296,"--");lv_obj_set_height(body,42);
            lv_label_set_long_mode(body,LV_LABEL_LONG_DOT);
            chart=lv_chart_create(panel);lv_obj_set_size(chart,296,151);lv_obj_set_pos(chart,12,72);
            lv_obj_set_style_bg_color(chart,lv_color_hex(0x132235),0);
            lv_obj_set_style_border_color(chart,lv_color_hex(0x345368),0);
            lv_obj_set_style_pad_all(chart,6,0);
            lv_chart_set_type(chart,LV_CHART_TYPE_LINE);
            lv_chart_set_range(chart,LV_CHART_AXIS_PRIMARY_Y,-130,-40);
            lv_chart_set_div_line_count(chart,4,7);
            lv_chart_set_point_count(chart,Sonde::RdzScan::Bins);
            lv_obj_set_style_size(chart,0,LV_PART_INDICATOR);
            series=lv_chart_add_series(chart,lv_color_hex(0x64D8DA),LV_CHART_AXIS_PRIMARY_Y);
            for(unsigned i=0;i<Sonde::RdzScan::Bins;i++)lv_chart_set_value_by_id(chart,series,i,LV_CHART_POINT_NONE);
            scanAxis=label(panel,12,227,296,"400           402           404           406");
            lv_obj_set_style_text_color(scanAxis,lv_color_hex(0xA6BCCB),0);
            scanList=label(panel,12,249,296,"--");lv_obj_set_height(scanList,68);
            lv_obj_set_style_text_line_space(scanList,3,0);
            scanHint=label(panel,12,322,296,"OK = start");lv_obj_set_height(scanHint,38);
            lv_obj_set_style_text_color(scanHint,lv_color_hex(0xA6BCCB),0);
        }
        else if(page==Rx){rxHero=lv_obj_create(panel);lv_obj_set_size(rxHero,296,105);lv_obj_set_pos(rxHero,12,27);lv_obj_clear_flag(rxHero,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(rxHero,lv_color_hex(0x132235),0);lv_obj_set_style_bg_opa(rxHero,LV_OPA_COVER,0);lv_obj_set_style_border_color(rxHero,lv_color_hex(0x263B50),0);lv_obj_set_style_border_width(rxHero,1,0);lv_obj_set_style_radius(rxHero,12,0);lv_obj_set_style_pad_all(rxHero,8,0);rxId=label(rxHero,0,0,274,"RS41 --");lv_obj_set_style_text_color(rxId,lv_color_hex(0xA6BCCB),0);rxAltitude=label(rxHero,0,28,274,"-- m");lv_obj_set_style_text_font(rxAltitude,&lv_font_montserrat_28,0);lv_obj_set_style_text_color(rxAltitude,lv_color_hex(0x64D8DA),0);body=label(panel,12,142,296,"--");lv_obj_set_style_text_line_space(body,3,0);}
        else {body=label(panel,12,36,296,"--");lv_obj_set_style_text_font(body,&lv_font_montserrat_16,0);lv_obj_set_style_text_line_space(body,5,0);if(page==Signal){chart=lv_chart_create(panel);lv_obj_set_size(chart,290,215);lv_obj_set_pos(chart,15,110);lv_chart_set_type(chart,LV_CHART_TYPE_LINE);lv_chart_set_range(chart,LV_CHART_AXIS_PRIMARY_Y,-130,-30);lv_chart_set_point_count(chart,Sonde::SignalCapacity);series=lv_chart_add_series(chart,lv_color_hex(0x56c7ff),LV_CHART_AXIS_PRIMARY_Y);}}
    }dirty=false;
}
void mark(lv_obj_t* obj,const Services::MapService::ViewState& m,double lat,double lon){auto p=Services::MapService::project(m,lat,lon);if(!p.valid||p.x<0||p.x>=m.width||p.y<0||p.y>=m.height){lv_obj_add_flag(obj,LV_OBJ_FLAG_HIDDEN);return;}lv_obj_set_pos(obj,int(p.x),int(p.y)+22);lv_obj_clear_flag(obj,LV_OBJ_FLAG_HIDDEN);}
}
void create(){resetScreen();createHeader(tr("Radiosondy","Radiosondes"));panel=nullptr;page=Home;selected=0;build();}
bool back(){if(page==Home)return false;page=Home;dirty=true;return true;}
bool mapActive(){return page==Map;}
void navigate(App::NavigationAction action,void (*handler)(App::Command,void*),void* ctx){
    using A=App::NavigationAction;using C=App::Command;
    if(page==Home){if(action==A::Up)selected=(selected+6)%7;else if(action==A::Down)selected=(selected+1)%7;else if(action==A::Confirm){page=Page(selected+1);dirty=true;}return;}
    if(page==Rx){if(handler){if(action==A::Confirm)handler(C::SondeToggle,ctx);else if(action==A::Up)handler(C::SondeUp,ctx);else if(action==A::Down)handler(C::SondeDown,ctx);}return;}
    if(page==Scan){
        if(action==A::Confirm){if(Sonde::probeState().ready)Sonde::toggleScan();else if(handler){handler(C::SondeToggle,ctx);if(Sonde::probeState().ready)Sonde::toggleScan();}}
        else if(action==A::Up)Sonde::selectScanCandidate(-1);
        else if(action==A::Down)Sonde::selectScanCandidate(1);
        return;
    }
    if(page==Settings){if(action==A::Confirm)Sonde::togglePolarity();else if(handler&&action==A::Up)handler(C::SondeUp,ctx);else if(handler&&action==A::Down)handler(C::SondeDown,ctx);}
    if(page==History&&action==A::Confirm)Sonde::toggleLogging();
    if(page==Map&&handler){if(action==A::Up)handler(C::MapZoomIn,ctx);else if(action==A::Down)handler(C::MapZoomOut,ctx);else if(action==A::Confirm)handler(C::MapRecenter,ctx);}
}
void update(const Services::PositionReference& ref,const Services::MapService::ViewState& m){
    if(dirty)build();if(!panel)return;const auto& s=Sonde::probeState();const auto& d=s.last;char b[480];char t[24]="--";if(s.temperatureValid)snprintf(t,sizeof(t),"%.1f C",s.temperature);
    if(page==Home){for(int i=0;i<7;i++)MenuCard::select(tiles[i],i==selected);snprintf(b,sizeof(b),"%s | %.3f MHz",s.ready?"SONDE RX":"APRS",s.frequency/1000.0);lv_label_set_text(status,b);return;}
    if(page==Map){if(m.pixels&&m.centerValid){if(mapRev!=m.bufferRevision){lv_canvas_set_buffer(canvas,m.pixels,m.width,m.height,LV_IMG_CF_TRUE_COLOR);lv_obj_invalidate(canvas);mapRev=m.bufferRevision;}lv_obj_clear_flag(canvas,LV_OBJ_FLAG_HIDDEN);if(d.gpsValid)mark(marker,m,d.lat,d.lon);else lv_obj_add_flag(marker,LV_OBJ_FLAG_HIDDEN);if(ref.valid)mark(own,m,ref.latitude,ref.longitude);else lv_obj_add_flag(own,LV_OBJ_FLAG_HIDDEN);size_t n=0;for(size_t i=0;i<s.trackCount;i++){auto p=Services::MapService::project(m,s.track[i].lat,s.track[i].lon);if(p.valid&&p.x>=0&&p.x<m.width&&p.y>=0&&p.y<m.height)points[n++]={lv_coord_t(p.x),lv_coord_t(p.y)};}if(n>=2){lv_line_set_points(line,points,n);lv_obj_clear_flag(line,LV_OBJ_FLAG_HIDDEN);}else lv_obj_add_flag(line,LV_OBJ_FLAG_HIDDEN);}else{lv_obj_add_flag(canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(marker,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(own,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(line,LV_OBJ_FLAG_HIDDEN);}lv_label_set_text(title,m.sdMounted?tr("Mapa | UP/DOWN zoom | OK stred","Map | UP/DOWN zoom | OK center"):tr("SD nedostupna","SD unavailable"));return;}
    if(page==Rx){lv_label_set_text_fmt(rxId,"RS41 %s",d.id[0]?d.id:"--");if(d.gpsValid)lv_label_set_text_fmt(rxAltitude,"%.0f m",d.alt);else lv_label_set_text(rxAltitude,"-- m");char pos[110]="GPS --";if(d.gpsValid)snprintf(pos,sizeof(pos),"GPS %.5f %.5f\nV %.1f m/s | H %.1f km/h",d.lat,d.lon,d.vV,d.vH*3.6);snprintf(b,sizeof(b),"%s | %.3f MHz\nRSSI %.1f dBm | Frame %u\nECC %d/%d | Temp %s\n%s\nOK %lu | ERR %lu\nPRE %lu | SYNC %lu\nFIFO %lu | PAY %lu\nOVR %lu | AFC %ld Hz\n%s",s.ready?"SONDE RX":"APRS",s.frequency/1000.0,s.rssi,unsigned(d.frameNb),d.ecc1,d.ecc2,t,pos,(unsigned long)s.valid,(unsigned long)(s.invalid+s.drops),(unsigned long)s.preambles,(unsigned long)s.syncHits,(unsigned long)s.fifoBytes,(unsigned long)s.payloads,(unsigned long)s.overruns,(long)s.afcHz,tr("OK = prepnout | UP/DOWN 10 kHz","OK = switch | UP/DOWN 10 kHz"));}
    else if(page==Scan){
        using P=Sonde::ScanPhase;
        if(s.scanPhase==P::Sweep)snprintf(b,sizeof(b),"%s %u%%  %u/3\n%.3f MHz",tr("Skenuji","Scanning"),s.scanProgress,s.scanPass,s.scanFrequencyHz/1000000.0);
        else if(s.scanPhase==P::Verify)snprintf(b,sizeof(b),"%s %u/%u\n%.3f MHz | %s",tr("Overuji RS41","Checking RS41"),s.scanSelected+1,s.spectrum.count,s.frequency/1000.0,s.inverted?"INV":"NORMAL");
        else if(s.scanPhase==P::Locked)snprintf(b,sizeof(b),"RS41 %s\n%.3f MHz | OK",d.id,s.frequency/1000.0);
        else if(s.scanPhase==P::RfOnly)snprintf(b,sizeof(b),"%s\n%.3f MHz",tr("RF signal - nepotvrzeno","RF signal - unconfirmed"),s.frequency/1000.0);
        else if(s.scanPhase==P::Empty)snprintf(b,sizeof(b),"%s",tr("Bez vyrazneho signalu","No distinct signal"));
        else snprintf(b,sizeof(b),"%s",tr("400-406 MHz | pripraveno","400-406 MHz | ready"));
        lv_label_set_text(body,b);
        lv_obj_set_style_text_color(body,lv_color_hex(s.scanPhase==P::Locked?0x6CE3A4:s.scanPhase==P::RfOnly?0xFFD18A:0xF4F7FF),0);
        if(series&&drawnSpectrum!=s.scanRevision){
            drawnSpectrum=s.scanRevision;
            for(unsigned i=0;i<Sonde::RdzScan::Bins;i++){
                int value=s.spectrum.bins[i]?-int(s.spectrum.bins[i])/2:LV_CHART_POINT_NONE;
                lv_chart_set_value_by_id(chart,series,i,value);
            }
            lv_chart_refresh(chart);
        }
        b[0]=0;size_t used=0;
        if(s.spectrum.count){
            unsigned first=s.scanSelected>1?s.scanSelected-1:0;
            if(first+3>s.spectrum.count)first=s.spectrum.count>3?s.spectrum.count-3:0;
            for(unsigned i=first;i<s.spectrum.count&&i<first+3;i++){
                auto& c=s.spectrum.candidates[i];
                int n=snprintf(b+used,sizeof(b)-used,"%s%u  %.3f MHz   %.1f dBm%s",i==s.scanSelected?"> ":"  ",i+1,c.khz/1000.0,-0.5f*c.raw,i+1<s.spectrum.count&&i<first+2?"\n":"");
                if(n<0||size_t(n)>=sizeof(b)-used)break;used+=size_t(n);
            }
        }else snprintf(b,sizeof(b),"%s",tr("Nalezene frekvence: --","Detected frequencies: --"));
        lv_label_set_text(scanList,b);
        lv_label_set_text(scanHint,s.scanning?tr("OK = zastavit","OK = stop"):tr("OK = sken | UP/DOWN frekvence","OK = scan | UP/DOWN frequency"));
        return;
    }
    else if(page==Hunt){auto v=Services::DistanceBearing{};if(ref.valid&&d.gpsValid)v=Services::calculateDistanceBearing(ref.latitude,ref.longitude,d.lat,d.lon);if(v.valid)snprintf(b,sizeof(b),"%s\n%.2f km | %.0f deg %s\nAlt %.0f m | V %.1f m/s\n%s | %lu s",d.id,v.distanceKm,v.bearingDegrees,Services::cardinalDirection(v.bearingDegrees),d.alt,d.vV,ref.fromGps?"GPS":"DEFAULT",(unsigned long)((millis()-s.lastValidAt)/1000));else snprintf(b,sizeof(b),"%s",tr("Cekam na GPS polohu sondy a vlastni pozici","Waiting for sonde and own position"));}
    else if(page==Signal){float peak=-170;for(size_t i=0;i<s.signalCount;i++)if(s.signal[i]>peak)peak=s.signal[i];snprintf(b,sizeof(b),"RSSI %.1f dBm | MAX %.1f dBm\n%.3f MHz",s.rssi,peak,s.frequency/1000.0);if(series){for(size_t i=0;i<Sonde::SignalCapacity;i++)lv_chart_set_value_by_id(chart,series,i,i<s.signalCount?int(s.signal[i]):LV_CHART_POINT_NONE);lv_chart_refresh(chart);}}
    else if(page==History)snprintf(b,sizeof(b),"%s: %u / %u\nSD CSV: %s\n/SONDE/%s.csv\n%s",tr("Body trasy","Track points"),unsigned(s.trackCount),unsigned(Sonde::TrackCapacity),s.logError?"ERROR":s.logging?"ON":"OFF",d.id[0]?d.id:"--",tr("OK = zaznam zap/vyp","OK = toggle logging"));
    else snprintf(b,sizeof(b),"%.3f MHz | %s\n%s: %s\nBW %s kHz | %u B\n%s",s.frequency/1000.0,s.legacyDecoder?"T-DECK":"RDZ",tr("Polarita","Polarity"),s.inverted?"INV":"NORMAL",s.bwProfile==0?"6.25":s.bwProfile==1?"12.5":"25",s.extended?510u:312u,tr("OK = polarita | UP/DOWN 10 kHz","OK = polarity | UP/DOWN 10 kHz"));
    lv_label_set_text(body,b);
}
} }
