#include "ui/screens/sonde_screen.h"
#include <Arduino.h>
#include <lvgl.h>
#include <cstdio>
#include <cmath>
#include <cstring>
#include "sonde_frequency.h"
#include "sonde_menu_labels.h"
#include "sonde_navigation.h"
#include "ui/ui_components.h"
#include "ui/menu_card.h"
#include "app/localization.h"
#include "services/sonde_probe.h"
#include "services/compass_service.h"
#include "services/time_service.h"
namespace Ui { namespace SondeScreen {
namespace {
enum Page {Home,Rx,ChannelRx,ChannelsPage,Scan,Hunt,Map,Signal,HeardHistory,History,Settings};
constexpr int MenuCount=Sonde::Menu::Count;
constexpr int DialSize=260,DialCenter=130;
lv_obj_t* huntDial=nullptr;lv_obj_t* huntTarget=nullptr;lv_obj_t* huntBearing=nullptr;lv_obj_t* huntDistance=nullptr;lv_obj_t* huntMode=nullptr;lv_obj_t* huntMeta=nullptr;lv_obj_t* huntHint=nullptr;
lv_obj_t* huntMarks[12]{};
Sonde::Navigation::Heading huntHeading;
bool huntForceNorth=false,huntArrow=false,huntStale=false;
int huntRotation=-1,huntRelative=0;
static_assert(MenuCount==Settings,"Page order must match menu labels");
lv_obj_t* channelScroll=nullptr;lv_obj_t* channelFooter=nullptr;
lv_obj_t* channelRows[Sonde::Channels::Capacity]{};
lv_obj_t* channelOn[Sonde::Channels::Capacity]{};
lv_obj_t* channelOnText[Sonde::Channels::Capacity]{};
lv_obj_t* channelFreq[Sonde::Channels::Capacity]{};
lv_obj_t* channelNames[Sonde::Channels::Capacity]{};
unsigned channelSelection=0;int channelTogglePending=-1;uint32_t drawnChannels=0xffffffff;
bool modeEnterPending=false,channelActionPending=false,channelError=false;
lv_obj_t* homeList=nullptr;
lv_obj_t* bandwidthButton=nullptr;
lv_obj_t* heardRows[Sonde::History::Capacity]{};
lv_obj_t* heardIds[Sonde::History::Capacity]{};
lv_obj_t* heardFrequencies[Sonde::History::Capacity]{};
lv_obj_t* heardTimes[Sonde::History::Capacity]{};
lv_obj_t* heardEmpty=nullptr;lv_obj_t* heardFooter=nullptr;
uint32_t drawnHistory=0xffffffff;
Page page=Home;int selected=0;bool dirty=false,scanEnterPending=false,scanActionPending=false;
bool freqOpenPending=false,freqApplyPending=false,freqCancelPending=false,freqReplace=true;
lv_obj_t* freqEditor=nullptr;lv_obj_t* freqDraftLabel=nullptr;lv_obj_t* freqError=nullptr;lv_obj_t* rxFrequencyValue=nullptr;
char freqDraft[8]{};
void (*scanHandler)(App::Command,void*)=nullptr;void* scanContext=nullptr;
lv_obj_t* rxHero=nullptr;lv_obj_t* rxId=nullptr;lv_obj_t* rxAltitude=nullptr;lv_obj_t* panel=nullptr;lv_obj_t* title=nullptr;lv_obj_t* body=nullptr;lv_obj_t* status=nullptr;lv_obj_t* tiles[MenuCount]{};lv_obj_t* chart=nullptr;lv_chart_series_t* series=nullptr;lv_obj_t* canvas=nullptr;lv_obj_t* marker=nullptr;lv_obj_t* own=nullptr;lv_obj_t* line=nullptr;
lv_obj_t* scanAxis=nullptr;lv_obj_t* scanList=nullptr;lv_obj_t* scanHint=nullptr;lv_obj_t* cursorLine=nullptr;lv_obj_t* scanButton=nullptr;lv_obj_t* scanButtonText=nullptr;
lv_point_t cursorPoints[2]{};uint32_t drawnSpectrum=0xffffffff,drawnCursor=0xffffffff;
lv_point_t points[Sonde::TrackCapacity];uint32_t mapRev=0xffffffff;
const char* tr(const char* a,const char* b){return App::Localization::text(a,b);}
const char* name(int i){const auto& a=Sonde::Menu::Items[i];return tr(a.cz,a.en);}
const char* desc(int i){const auto& a=Sonde::Menu::Items[i];return tr(a.detailCz,a.detailEn);}
void enter(Page p){page=p;dirty=true;scanEnterPending=p==Scan;modeEnterPending=p==Rx||p==ChannelsPage;channelError=false;}
void click(lv_event_t* e){
    const int index=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    if(page!=Home||dirty||index<0||index>=MenuCount)return;
    selected=index;
    requestNavigation(App::NavigationAction::Confirm);
}
void openChannelsPage(lv_event_t*){enter(ChannelsPage);}
void channelStartClick(lv_event_t*){channelActionPending=true;}
void runChannelAction(){
    if(Sonde::probeState().channelActive){
        if(scanHandler)scanHandler(App::Command::SondeToggle,scanContext);
        else Sonde::stopChannelScan();
        return;
    }
    if(!Sonde::Channels::count(Sonde::channelState().config)){channelError=true;return;}
    if(!Sonde::probeState().ready&&scanHandler)scanHandler(App::Command::SondeToggle,scanContext);
    channelError=!Sonde::startChannelScan();
}
void channelEditClick(lv_event_t* e){
    channelSelection=unsigned(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    freqOpenPending=true;channelError=false;
}
void channelToggleClick(lv_event_t* e){
    channelSelection=unsigned(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    channelTogglePending=int(channelSelection);channelError=false;
}
void scanClick(lv_event_t*){scanActionPending=true;}
void spectrumTouch(lv_event_t*){
    if(Sonde::probeState().scanPhase!=Sonde::ScanPhase::Sweep)return;
    auto* indev=lv_indev_get_act();if(!indev||!chart)return;
    lv_point_t pt;lv_indev_get_point(indev,&pt);lv_area_t a;lv_obj_get_content_coords(chart,&a);
    uint32_t khz=Sonde::RdzScan::cursorAtPixel(pt.x-a.x1,a.x2-a.x1+1);
    // Snap only on deliberate tap near a peak. Arrows always fine tune freely.
    const auto& spec=Sonde::probeState().spectrum;uint32_t best=khz;int distance=26;
    for(unsigned i=0;i<spec.count;i++){int d=abs(int(spec.candidates[i].khz)-int(khz));if(d<distance){distance=d;best=spec.candidates[i].khz;}}
    Sonde::setScanCursor(best);
}
void runScanAction(){
    using P=Sonde::ScanPhase;const auto& s=Sonde::probeState();
    if(s.scanPhase==P::Sweep){Sonde::verifyScanCursor();return;}
    if(s.scanPhase==P::Verify){Sonde::cancelScan();Sonde::startScan();return;}
    if(s.scanPhase==P::Locked){enter(Rx);return;}
    if(!s.ready&&scanHandler)scanHandler(App::Command::SondeToggle,scanContext);
    if(Sonde::probeState().ready)Sonde::startScan();
}
lv_obj_t* label(lv_obj_t* parent,int x,int y,int w,const char* text){auto* l=lv_label_create(parent);lv_obj_set_width(l,w);lv_obj_set_pos(l,x,y);lv_label_set_text(l,text);lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);return l;}
void refreshFrequencyDraft(){
    lv_label_set_text(freqDraftLabel,freqDraft[0]?freqDraft:"--");
    lv_label_set_text(freqError,tr("Rozsah 400.000 - 406.000 MHz","Range 400.000 - 406.000 MHz"));
    lv_obj_set_style_text_color(freqError,lv_color_hex(0xA6BCCB),0);
}
void frequencyKey(lv_event_t* e){
    int key=int(reinterpret_cast<intptr_t>(lv_event_get_user_data(e)));
    size_t n=strlen(freqDraft);
    if(key==12){freqDraft[0]=0;freqReplace=false;}
    else if(key==11){if(n)freqDraft[n-1]=0;freqReplace=false;}
    else {
        if(freqReplace&&key<10){freqDraft[0]=0;n=0;}
        freqReplace=false;
        if(key==10){
            if(n!=3||strchr(freqDraft,'.')||strchr(freqDraft,','))return;
        }else if(key<0||key>9)return;
        if(n>=sizeof(freqDraft)-1)return;
        freqDraft[n]=key==10?'.':char('0'+key);freqDraft[n+1]=0;
    }
    refreshFrequencyDraft();
}
void frequencyOpen(lv_event_t*){freqOpenPending=true;}
void frequencyApply(lv_event_t*){freqApplyPending=true;}
void frequencyCancel(lv_event_t*){freqCancelPending=true;}
lv_obj_t* freqButton(lv_obj_t* parent,int x,int y,int w,int h,const char* text,uint32_t color,lv_event_cb_t cb,void* data){
    auto* btn=lv_btn_create(parent);lv_obj_set_pos(btn,x,y);lv_obj_set_size(btn,w,h);
    lv_obj_set_style_bg_color(btn,lv_color_hex(color),0);lv_obj_set_style_radius(btn,9,0);
    lv_obj_set_style_pad_all(btn,2,0);
    auto* l=lv_label_create(btn);lv_label_set_text(l,text);lv_obj_set_style_text_font(l,&lv_font_montserrat_18,0);lv_obj_center(l);
    lv_obj_add_event_cb(btn,cb,LV_EVENT_CLICKED,data);return btn;
}
void closeFrequencyEditor(){
    if(freqEditor)lv_obj_del(freqEditor);
    freqEditor=freqDraftLabel=freqError=nullptr;
    freqOpenPending=freqApplyPending=freqCancelPending=false;
}
void openFrequencyEditor(){
    if(freqEditor||(page!=Rx&&page!=ChannelsPage))return;
    uint32_t khz=page==ChannelsPage?Sonde::channelState().config.entries[channelSelection].khz:Sonde::probeState().frequency;
    snprintf(freqDraft,sizeof(freqDraft),"%lu.%03lu",(unsigned long)(khz/1000),(unsigned long)(khz%1000));
    freqReplace=true;
    freqEditor=lv_obj_create(panel);lv_obj_remove_style_all(freqEditor);
    lv_obj_set_pos(freqEditor,0,0);lv_obj_set_size(freqEditor,320,362);
    lv_obj_set_style_bg_color(freqEditor,lv_color_hex(0x0A111C),0);
    lv_obj_set_style_bg_opa(freqEditor,LV_OPA_COVER,0);
    lv_obj_add_flag(freqEditor,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_clear_flag(freqEditor,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_move_foreground(freqEditor);
    auto* heading=label(freqEditor,12,10,208,tr("Frekvence (MHz)","Frequency (MHz)"));
    lv_obj_set_style_text_font(heading,&lv_font_montserrat_18,0);
    lv_obj_set_style_text_color(heading,lv_color_hex(0x64D8DA),0);
    freqButton(freqEditor,236,4,72,32,"CLR",0x345368,frequencyKey,reinterpret_cast<void*>(intptr_t(12)));
    auto* field=lv_obj_create(freqEditor);lv_obj_remove_style_all(field);lv_obj_set_pos(field,12,42);lv_obj_set_size(field,296,49);
    lv_obj_set_style_bg_color(field,lv_color_hex(0x132235),0);lv_obj_set_style_bg_opa(field,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(field,2,0);lv_obj_set_style_border_color(field,lv_color_hex(0x64D8DA),0);lv_obj_set_style_radius(field,10,0);
    lv_obj_clear_flag(field,LV_OBJ_FLAG_SCROLLABLE);
    freqDraftLabel=lv_label_create(field);lv_obj_set_style_text_font(freqDraftLabel,&lv_font_montserrat_28,0);
    lv_obj_set_style_text_color(freqDraftLabel,lv_color_hex(0xF4F7FF),0);lv_obj_center(freqDraftLabel);
    const char* keys[]={"1","2","3","4","5","6","7","8","9",".","0",LV_SYMBOL_BACKSPACE};
    const int codes[]={1,2,3,4,5,6,7,8,9,10,0,11};
    for(int i=0;i<12;i++)freqButton(freqEditor,12+(i%3)*100,98+(i/3)*46,96,42,keys[i],0x1B3043,frequencyKey,reinterpret_cast<void*>(intptr_t(codes[i])));
    freqError=label(freqEditor,12,284,296,"--");lv_obj_set_height(freqError,22);
    freqButton(freqEditor,12,310,142,44,tr("ZRUSIT","CANCEL"),0x345368,frequencyCancel,nullptr);
    freqButton(freqEditor,160,310,148,44,page==ChannelsPage?tr("ULOZIT","SAVE"):tr("NALADIT","TUNE"),0x156B79,frequencyApply,nullptr);
    refreshFrequencyDraft();
}
void applyFrequencyEditor(){
    if(!freqEditor)return;
    uint32_t khz=0;
    if(!Sonde::parseFrequencyMHz(freqDraft,khz)){
        lv_label_set_text(freqError,tr("Neplatna frekvence 400-406 MHz","Invalid frequency 400-406 MHz"));
        lv_obj_set_style_text_color(freqError,lv_color_hex(0xFF877D),0);return;
    }
    const bool ok=page==ChannelsPage?Sonde::setChannel(channelSelection,khz,Sonde::channelState().config.entries[channelSelection].enabled!=0):Sonde::setProbeFrequency(khz);
    if(!ok){
        lv_label_set_text(freqError,page==ChannelsPage?tr("Ulozeni selhalo","Save failed"):tr("Ladeni selhalo","Tuning failed"));
        lv_obj_set_style_text_color(freqError,lv_color_hex(0xFF877D),0);return;
    }
    closeFrequencyEditor();
}
void buildHeardHistory(){
    label(panel,18,24,80,"ID RS41");
    label(panel,100,24,76,"MHz");
    label(panel,181,24,127,tr("Datum / cas","Date / time"));
    for(unsigned i=0;i<Sonde::History::Capacity;i++){
        auto* row=lv_obj_create(panel);heardRows[i]=row;
        lv_obj_remove_style_all(row);lv_obj_set_pos(row,12,43+30*i);lv_obj_set_size(row,296,28);
        lv_obj_set_style_bg_opa(row,LV_OPA_COVER,0);
        lv_obj_set_style_bg_color(row,lv_color_hex(i%2?0x101D31:0x132235),0);
        lv_obj_set_style_radius(row,5,0);
        lv_obj_clear_flag(row,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
        heardIds[i]=label(row,6,6,82,"--");
        heardFrequencies[i]=label(row,88,6,76,"--");
        lv_obj_set_style_text_color(heardFrequencies[i],lv_color_hex(0x64D8DA),0);
        heardTimes[i]=label(row,169,6,121,"--");
        lv_obj_set_style_text_color(heardTimes[i],lv_color_hex(0xA6BCCB),0);
        lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);
    }
    heardEmpty=label(panel,12,140,296,tr("Zatim zadna prijata sonda","No sondes received yet"));
    lv_obj_set_style_text_align(heardEmpty,LV_TEXT_ALIGN_CENTER,0);
    heardFooter=label(panel,12,343,296,"--");
    lv_obj_set_height(heardFooter,18);
    lv_label_set_long_mode(heardFooter,LV_LABEL_LONG_DOT);
    drawnHistory=0xffffffff;
}
void updateHeardHistory(){
    const auto& h=Sonde::historyState();
    if(drawnHistory==h.revision)return;
    drawnHistory=h.revision;
    for(unsigned i=0;i<Sonde::History::Capacity;i++){
        if(i>=h.list.count){lv_obj_add_flag(heardRows[i],LV_OBJ_FLAG_HIDDEN);continue;}
        const auto& e=h.list.entries[i];
        lv_label_set_text(heardIds[i],e.id);
        lv_label_set_text_fmt(heardFrequencies[i],"%.3f",e.frequencyKHz/1000.0);
        if(Sonde::History::validEpoch(e.utc)){
            auto t=Services::TimeService::localFromUtc(e.utc);
            lv_label_set_text_fmt(heardTimes[i],"%02u.%02u.%02u %02u:%02u",unsigned(t.day),unsigned(t.month),unsigned(t.year%100),unsigned(t.hour),unsigned(t.minute));
        }else lv_label_set_text(heardTimes[i],tr("Cas neznamy","Unknown time"));
        lv_obj_clear_flag(heardRows[i],LV_OBJ_FLAG_HIDDEN);
    }
    if(h.list.count)lv_obj_add_flag(heardEmpty,LV_OBJ_FLAG_HIDDEN);
    else lv_obj_clear_flag(heardEmpty,LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text_fmt(heardFooter,"%u/10 | %s",unsigned(h.list.count),h.storageError?tr("Chyba ulozeni","Storage error"):"CET/CEST");
    lv_obj_set_style_text_color(heardFooter,lv_color_hex(h.storageError?0xFF877D:0xA6BCCB),0);
}
void buildChannels(){
    channelScroll=lv_obj_create(panel);lv_obj_remove_style_all(channelScroll);
    lv_obj_set_size(channelScroll,320,306);lv_obj_set_pos(channelScroll,0,29);
    lv_obj_add_flag(channelScroll,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(channelScroll,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(channelScroll,LV_SCROLLBAR_MODE_AUTO);
    for(unsigned i=0;i<Sonde::Channels::Capacity;i++){
        auto* row=lv_obj_create(channelScroll);channelRows[i]=row;
        lv_obj_remove_style_all(row);lv_obj_set_pos(row,12,2+56*i);lv_obj_set_size(row,296,52);
        lv_obj_set_style_bg_opa(row,LV_OPA_COVER,0);lv_obj_set_style_bg_color(row,lv_color_hex(0x132235),0);
        lv_obj_set_style_border_width(row,1,0);lv_obj_set_style_border_color(row,lv_color_hex(0x345368),0);
        lv_obj_set_style_radius(row,8,0);lv_obj_clear_flag(row,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
        auto* on=lv_btn_create(row);channelOn[i]=on;
        lv_obj_set_pos(on,5,5);lv_obj_set_size(on,56,40);lv_obj_set_style_pad_all(on,0,0);
        lv_obj_set_style_radius(on,7,0);channelOnText[i]=lv_label_create(on);lv_obj_set_style_text_font(channelOnText[i],&lv_font_montserrat_14,0);lv_obj_center(channelOnText[i]);
        lv_obj_add_event_cb(on,channelToggleClick,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(intptr_t(i)));
        auto* edit=lv_btn_create(row);lv_obj_set_pos(edit,66,2);lv_obj_set_size(edit,224,46);
        lv_obj_set_style_pad_all(edit,0,0);lv_obj_set_style_bg_color(edit,lv_color_hex(0x1B3043),0);
        lv_obj_set_style_radius(edit,6,0);
        channelFreq[i]=label(edit,7,3,200,"--");lv_obj_set_style_text_font(channelFreq[i],&lv_font_montserrat_16,0);
        channelNames[i]=label(edit,7,25,200,"--");lv_obj_set_style_text_color(channelNames[i],lv_color_hex(0xA6BCCB),0);lv_label_set_long_mode(channelNames[i],LV_LABEL_LONG_DOT);
        lv_obj_add_event_cb(edit,channelEditClick,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(intptr_t(i)));
    }
    channelFooter=label(panel,12,340,296,"--");lv_obj_set_height(channelFooter,18);lv_label_set_long_mode(channelFooter,LV_LABEL_LONG_DOT);
    drawnChannels=0xffffffff;lv_obj_update_layout(channelScroll);lv_obj_scroll_to_view(channelRows[channelSelection],LV_ANIM_OFF);
}
void updateChannels(){
    const auto& c=Sonde::channelState();
    if(drawnChannels!=c.revision){
        drawnChannels=c.revision;
        for(unsigned i=0;i<Sonde::Channels::Capacity;i++){
            const auto& e=c.config.entries[i];
            lv_label_set_text_fmt(channelOnText[i],"%02u %s",i+1,e.enabled?LV_SYMBOL_OK:LV_SYMBOL_CLOSE);
            lv_obj_set_style_bg_color(channelOn[i],lv_color_hex(e.enabled?0x17633E:0x345368),0);
            lv_label_set_text_fmt(channelFreq[i],"%.3f MHz",e.khz/1000.0);
            lv_label_set_text(channelNames[i],e.name[0]?e.name:tr("Vlastni kanal","Custom channel"));
        }
    }
    for(unsigned i=0;i<Sonde::Channels::Capacity;i++)lv_obj_set_style_border_color(channelRows[i],lv_color_hex(i==channelSelection?0x64D8DA:0x345368),0);
    if(channelError||c.storageError){lv_label_set_text(channelFooter,tr("Chyba ulozeni","Storage error"));lv_obj_set_style_text_color(channelFooter,lv_color_hex(0xFF877D),0);}
    else {lv_label_set_text_fmt(channelFooter,"%u/16 %s | RS41",Sonde::Channels::count(c.config),tr("frekvenci","frequencies"));lv_obj_set_style_text_color(channelFooter,lv_color_hex(0xA6BCCB),0);}
}
// Draw directly through LVGL: no additional full-screen canvas or PSRAM buffer.
void huntDraw(lv_event_t* event){
    auto* ctx=lv_event_get_draw_ctx(event);if(!ctx)return;
    lv_area_t area;lv_obj_get_coords(lv_event_get_target(event),&area);
    const int cx=area.x1+DialCenter,cy=area.y1+DialCenter;
    auto p=[&](double angle,double radius,double side=0){
        auto v=Sonde::Navigation::polar(angle,radius,side);
        return lv_point_t{lv_coord_t(cx+v.x),lv_coord_t(cy+v.y)};
    };
    auto circle=[&](int radius,uint32_t bg,uint32_t border,int width){
        lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
        d.bg_color=lv_color_hex(bg);d.bg_opa=LV_OPA_COVER;
        d.border_color=lv_color_hex(border);d.border_width=width;d.border_opa=LV_OPA_COVER;
        lv_area_t r{lv_coord_t(cx-radius),lv_coord_t(cy-radius),lv_coord_t(cx+radius-1),lv_coord_t(cy+radius-1)};
        lv_draw_rect(ctx,&d,&r);
    };
    circle(129,0x101D31,0x345368,2);
    circle(115,0x0A111C,0x263B50,1);
    circle(60,0x101D31,0x263B50,1);
    lv_draw_line_dsc_t tick;lv_draw_line_dsc_init(&tick);tick.opa=LV_OPA_COVER;
    int rotation=huntRotation<0?0:huntRotation;
    for(int angle=0;angle<360;angle+=5){
        bool major=angle%30==0;bool mid=angle%10==0;
        tick.width=major?2:1;
        tick.color=lv_color_hex(angle==0?0xFF877D:major?0xB6C7D8:mid?0x6B859A:0x345368);
        auto a=p(angle-rotation,124),b=p(angle-rotation,major?114:mid?117:120);
        lv_draw_line(ctx,&tick,&a,&b);
    }
    // Top index is fixed: true north in north-up or direction of travel in course-up.
    lv_draw_rect_dsc_t tri;lv_draw_rect_dsc_init(&tri);tri.bg_opa=LV_OPA_COVER;tri.bg_color=lv_color_hex(0x64D8DA);
    lv_point_t top[3]={{lv_coord_t(cx-5),lv_coord_t(cy-127)},{lv_coord_t(cx+5),lv_coord_t(cy-127)},{lv_coord_t(cx),lv_coord_t(cy-116)}};
    lv_draw_triangle(ctx,&tri,top);
    if(!huntArrow)return;
    // Two-tone arrow outside the central distance readout, with its tip toward the target.
    const auto tip=p(huntRelative,89),tail=p(huntRelative,60),left=p(huntRelative,62,-16),right=p(huntRelative,62,16);
    lv_point_t leftHalf[3]={tip,left,tail},rightHalf[3]={tip,tail,right};
    tri.bg_color=lv_color_hex(huntStale?0xFFD18A:0xF4F7FF);lv_draw_triangle(ctx,&tri,leftHalf);
    tri.bg_color=lv_color_hex(huntStale?0xB88436:0x64D8DA);lv_draw_triangle(ctx,&tri,rightHalf);
}
void placeHuntMarks(int rotation){
    for(int i=0;i<12;i++){
        auto v=Sonde::Navigation::polar(i*30-rotation,100);
        lv_obj_set_pos(huntMarks[i],DialCenter+v.x-17,DialCenter+v.y-(i%3==0?11:8));
    }
}
lv_obj_t* huntText(lv_obj_t* parent,int x,int y,int w,const char* text,const lv_font_t* font,uint32_t color){
    auto* l=label(parent,x,y,w,text);lv_obj_set_style_text_font(l,font,0);
    lv_obj_set_style_text_align(l,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_color(l,lv_color_hex(color),0);
    lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);return l;
}
void buildHunt(){
    huntTarget=huntText(panel,12,23,296,"RS41 --",&lv_font_montserrat_14,0xA6BCCB);
    huntDial=lv_obj_create(panel);lv_obj_remove_style_all(huntDial);lv_obj_set_pos(huntDial,30,44);lv_obj_set_size(huntDial,DialSize,DialSize);
    lv_obj_clear_flag(huntDial,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(huntDial,huntDraw,LV_EVENT_DRAW_MAIN_END,nullptr);
    const char* marks[]={"N","30","60","E","120","150","S","210","240","W","300","330"};
    for(int i=0;i<12;i++)huntMarks[i]=huntText(huntDial,0,0,34,marks[i],i%3==0?&lv_font_montserrat_18:&lv_font_montserrat_14,i==0?0xFF877D:i%3==0?0xF4F7FF:0xA6BCCB);
    huntRotation=-1;huntRelative=0;huntArrow=huntStale=false;huntHeading=Sonde::Navigation::Heading{};
    placeHuntMarks(0);
    huntBearing=huntText(huntDial,67,103,126,"--",&lv_font_montserrat_18,0xA6BCCB);
    huntDistance=huntText(huntDial,62,127,136,"--",&lv_font_montserrat_22,0xF4F7FF);
    huntMode=huntText(panel,8,309,304,"--",&lv_font_montserrat_14,0x64D8DA);
    huntMeta=huntText(panel,8,327,304,"--",&lv_font_montserrat_14,0xA6BCCB);
    huntHint=huntText(panel,8,345,304,"--",&lv_font_montserrat_14,0xA6BCCB);
}
void updateHunt(const Services::PositionReference& ref,const Services::GpsService::ViewState& gps,const Sonde::ProbeState& state){
    using namespace Sonde::Navigation;
    huntHeading.update(huntForceNorth,ref.valid&&ref.fromGps&&gps.hasFix,gps.speedValid,gps.courseValid,gps.speedKmh,gps.courseDegrees);
    const auto& mag=Services::MagCompass::view();
    huntHeading.useMagnetic(huntForceNorth,Services::MagCompass::usable(millis()),mag.heading);
    const auto& t=state.navTarget;
    const auto v=solve(ref,t,huntHeading,millis());
    const int rotation=huntHeading.orientation,relative=wholeBearing(v.relative);
    if(huntRotation!=rotation){huntRotation=rotation;placeHuntMarks(rotation);lv_obj_invalidate(huntDial);}
    if(huntRelative!=relative||huntArrow!=v.showArrow||huntStale!=v.stale){
        huntRelative=relative;huntArrow=v.showArrow;huntStale=v.stale;lv_obj_invalidate(huntDial);
    }
    if(t.valid)lv_label_set_text_fmt(huntTarget,"RS41 %s | %.3f MHz",t.id,t.frequencyKHz/1000.0);
    else lv_label_set_text(huntTarget,tr("Cekam na GPS sondy","Waiting for sonde GPS"));
    if(v.valid){
        if(v.showArrow)lv_label_set_text_fmt(huntBearing,"%03d° %s",wholeBearing(v.bearing),Services::cardinalDirection(v.bearing));
        else lv_label_set_text(huntBearing,tr("Blizko cile","Near target"));
        if(v.distanceKm<1.0)lv_label_set_text_fmt(huntDistance,"%.0f m",v.distanceKm*1000.0);
        else if(v.distanceKm<100.0)lv_label_set_text_fmt(huntDistance,"%.2f km",v.distanceKm);
        else lv_label_set_text_fmt(huntDistance,"%.1f km",v.distanceKm);
    }else{lv_label_set_text(huntBearing,tr("Azimut --","Bearing --"));lv_label_set_text(huntDistance,"-- km");}
    if(!ref.valid)lv_label_set_text(huntMode,tr("Chybi vlastni poloha","Own position unavailable"));
    else if(huntHeading.magneticUp||huntHeading.courseUp){
        const char* source=huntHeading.magneticUp?"MAG": "GPS";
        if(v.showArrow){
            const int turn=int(std::lround(v.relative));
            if(std::abs(turn)<=5)lv_label_set_text_fmt(huntMode,tr("Kurz %s %03d° | rovne","%s %03d° | straight"),source,rotation);
            else lv_label_set_text_fmt(huntMode,tr("Kurz %s %03d° | %s %d°","%s %03d° | %s %d°"),source,rotation,turn<0?tr("vlevo","left"):tr("vpravo","right"),std::abs(turn));
        }else lv_label_set_text_fmt(huntMode,tr("Kurz %s %03d°","%s heading %03d°"),source,rotation);
    }else lv_label_set_text(huntMode,ref.fromGps?tr("Sever nahore | GPS","North up | GPS"):tr("Sever nahore | vychozi poloha","North up | default position"));
    if(t.valid){
        const unsigned long age=(unsigned long)(v.ageMs/1000u);
        if(std::isfinite(t.altitude))lv_label_set_text_fmt(huntMeta,tr("Vyska %.0f m | stari %lu s","Alt %.0f m | age %lu s"),t.altitude,age);
        else lv_label_set_text_fmt(huntMeta,tr("Vyska -- | stari %lu s","Alt -- | age %lu s"),age);
    }else lv_label_set_text(huntMeta,tr("Vyska -- | stari --","Alt -- | age --"));
    lv_obj_set_style_text_color(huntMeta,lv_color_hex(v.stale?0xFFD18A:0xA6BCCB),0);
    lv_label_set_text(huntHint,huntForceNorth?tr("OK: automaticky kurz","OK: automatic course"):tr("OK: sever nahore","OK: north up"));
}
void build(){
    if(freqEditor)closeFrequencyEditor();
    if(panel)lv_obj_del(panel);
    rxFrequencyValue=nullptr;homeList=nullptr;bandwidthButton=nullptr;channelScroll=channelFooter=nullptr;
    huntDial=huntTarget=huntBearing=huntDistance=huntMode=huntMeta=huntHint=nullptr;
    panel=lv_obj_create(lv_scr_act());lv_obj_remove_style_all(panel);lv_obj_set_size(panel,320,362);lv_obj_set_pos(panel,0,50);lv_obj_clear_flag(panel,LV_OBJ_FLAG_SCROLLABLE);
    title=body=status=chart=canvas=marker=own=line=rxHero=rxId=rxAltitude=nullptr;series=nullptr;mapRev=0xffffffff;scanAxis=scanList=scanHint=cursorLine=scanButton=scanButtonText=nullptr;drawnSpectrum=drawnCursor=0xffffffff;
    if(page==Home){
        using I=MenuIcons::Icon;
        const I symbols[]={I::Balloon,I::Radio,I::History,I::Scan,I::Gps,I::Map,I::Diagnostics,I::History,I::Trail,I::Settings};
        homeList=lv_obj_create(panel);lv_obj_remove_style_all(homeList);lv_obj_set_pos(homeList,0,0);lv_obj_set_size(homeList,320,336);
        lv_obj_add_flag(homeList,LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_scroll_dir(homeList,LV_DIR_VER);lv_obj_set_scrollbar_mode(homeList,LV_SCROLLBAR_MODE_OFF);
        for(int i=0;i<MenuCount;i++){auto* b=MenuCard::create(homeList,46,name(i),desc(i),symbols[i],i==7?0x6CE3A4:0x8AB9FF);tiles[i]=b;lv_obj_set_pos(b,12,2+i*48);lv_obj_add_event_cb(b,click,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(intptr_t(i)));}
        lv_obj_update_layout(homeList);lv_obj_scroll_to_view(tiles[selected],LV_ANIM_OFF);
        status=label(panel,12,340,296,"--");lv_obj_set_height(status,18);lv_label_set_long_mode(status,LV_LABEL_LONG_DOT);
    }else{
        title=label(panel,12,2,296,name(int(page)-1));lv_obj_set_style_text_font(title,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(title,lv_color_hex(0x56c7ff),0);
        if(page==Map){canvas=lv_canvas_create(panel);lv_obj_set_pos(canvas,0,22);lv_obj_set_size(canvas,Services::MapService::VIEW_WIDTH,Services::MapService::VIEW_HEIGHT);line=lv_line_create(panel);lv_obj_set_pos(line,0,22);lv_obj_set_style_line_color(line,lv_color_hex(0xffa040),0);lv_obj_set_style_line_width(line,2,0);marker=label(panel,0,0,70,"RS41");own=label(panel,0,0,65,"GPS");lv_obj_set_style_text_color(marker,lv_color_hex(0xff4040),0);lv_obj_set_style_text_color(own,lv_color_hex(0x40aaff),0);lv_obj_add_flag(canvas,LV_OBJ_FLAG_HIDDEN);}
        else if(page==Settings){
            body=label(panel,12,36,296,"--");
            lv_obj_set_style_text_font(body,&lv_font_montserrat_16,0);
            lv_obj_set_style_text_line_space(body,5,0);
            bandwidthButton=freqButton(panel,12,184,296,44,tr("Zmenit sirku RX","Change RX bandwidth"),
                0x156B79,[](lv_event_t*){ Sonde::cycleReceiverBandwidth(); },nullptr);
        }
        else if(page==Hunt)buildHunt();
        else if(page==ChannelsPage)buildChannels();
        else if(page==HeardHistory)buildHeardHistory();
        else if(page==Scan){
            body=label(panel,12,25,296,"--");lv_obj_set_height(body,42);
            lv_label_set_long_mode(body,LV_LABEL_LONG_DOT);
            chart=lv_chart_create(panel);lv_obj_set_size(chart,296,166);lv_obj_set_pos(chart,12,70);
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
            lv_obj_add_flag(chart,LV_OBJ_FLAG_CLICKABLE);lv_obj_clear_flag(chart,LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_event_cb(chart,spectrumTouch,LV_EVENT_CLICKED,nullptr);
            cursorLine=lv_line_create(panel);lv_obj_set_style_line_color(cursorLine,lv_color_hex(0xFFD18A),0);
            lv_obj_set_style_line_width(cursorLine,2,0);lv_obj_clear_flag(cursorLine,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
            cursorPoints[0]={0,0};cursorPoints[1]={0,150};lv_line_set_points(cursorLine,cursorPoints,2);
            scanAxis=label(panel,12,240,296,"400           402           404           406");
            lv_obj_set_style_text_color(scanAxis,lv_color_hex(0xA6BCCB),0);
            scanList=label(panel,12,263,296,"--");lv_obj_set_height(scanList,23);
            lv_obj_set_style_text_font(scanList,&lv_font_montserrat_16,0);
            lv_obj_set_style_text_color(scanList,lv_color_hex(0xFFD18A),0);
            scanHint=label(panel,12,287,296,"--");lv_obj_set_height(scanHint,20);
            lv_obj_set_style_text_color(scanHint,lv_color_hex(0xA6BCCB),0);
            scanButton=lv_btn_create(panel);lv_obj_set_size(scanButton,296,43);lv_obj_set_pos(scanButton,12,312);
            lv_obj_set_style_radius(scanButton,10,0);lv_obj_set_style_bg_color(scanButton,lv_color_hex(0x156B79),0);
            scanButtonText=lv_label_create(scanButton);lv_obj_set_style_text_font(scanButtonText,&lv_font_montserrat_18,0);lv_label_set_text(scanButtonText,tr("OVERIT RS41","VERIFY RS41"));lv_obj_center(scanButtonText);
            lv_obj_add_event_cb(scanButton,scanClick,LV_EVENT_CLICKED,nullptr);
        }
        else if(page==Rx||page==ChannelRx){
            rxHero=lv_obj_create(panel);lv_obj_set_size(rxHero,296,82);lv_obj_set_pos(rxHero,12,25);
            lv_obj_clear_flag(rxHero,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_style_bg_color(rxHero,lv_color_hex(0x132235),0);lv_obj_set_style_bg_opa(rxHero,LV_OPA_COVER,0);
            lv_obj_set_style_border_color(rxHero,lv_color_hex(0x263B50),0);lv_obj_set_style_border_width(rxHero,1,0);lv_obj_set_style_radius(rxHero,12,0);lv_obj_set_style_pad_all(rxHero,8,0);
            rxId=label(rxHero,0,0,274,"RS41 --");lv_obj_set_style_text_color(rxId,lv_color_hex(0xA6BCCB),0);
            rxAltitude=label(rxHero,0,24,274,"-- m");lv_obj_set_style_text_font(rxAltitude,&lv_font_montserrat_28,0);lv_obj_set_style_text_color(rxAltitude,lv_color_hex(0x64D8DA),0);
            auto* freq=lv_btn_create(panel);lv_obj_set_pos(freq,12,113);lv_obj_set_size(freq,296,42);
            lv_obj_set_style_bg_color(freq,lv_color_hex(0x156B79),0);lv_obj_set_style_radius(freq,10,0);lv_obj_set_style_pad_all(freq,0,0);
            rxFrequencyValue=label(freq,12,10,180,"403.500 MHz");lv_obj_set_style_text_font(rxFrequencyValue,&lv_font_montserrat_18,0);lv_obj_set_style_text_color(rxFrequencyValue,lv_color_hex(0xF4F7FF),0);
            auto* edit=label(freq,193,12,98,page==ChannelRx?tr("Seznam","Channels"):tr("Zmenit " LV_SYMBOL_EDIT,"Edit " LV_SYMBOL_EDIT));lv_obj_set_style_text_color(edit,lv_color_hex(0xD6E8F4),0);
            lv_obj_add_event_cb(freq,page==ChannelRx?openChannelsPage:frequencyOpen,LV_EVENT_CLICKED,nullptr);
            body=label(panel,12,162,296,"--");lv_obj_set_style_text_line_space(body,2,0);
            if(page==ChannelRx){lv_obj_set_height(body,143);freqButton(panel,12,312,296,43,tr("SPUSTIT / ZASTAVIT","START / STOP"),0x156B79,channelStartClick,nullptr);}
        }
        else {body=label(panel,12,36,296,"--");lv_obj_set_style_text_font(body,&lv_font_montserrat_16,0);lv_obj_set_style_text_line_space(body,5,0);if(page==Signal){chart=lv_chart_create(panel);lv_obj_set_size(chart,290,215);lv_obj_set_pos(chart,15,110);lv_chart_set_type(chart,LV_CHART_TYPE_LINE);lv_chart_set_range(chart,LV_CHART_AXIS_PRIMARY_Y,-130,-30);lv_chart_set_point_count(chart,Sonde::SignalCapacity);series=lv_chart_add_series(chart,lv_color_hex(0x56c7ff),LV_CHART_AXIS_PRIMARY_Y);}}
    }dirty=false;
}
void mark(lv_obj_t* obj,const Services::MapService::ViewState& m,double lat,double lon){auto p=Services::MapService::project(m,lat,lon);if(!p.valid||p.x<0||p.x>=m.width||p.y<0||p.y>=m.height){lv_obj_add_flag(obj,LV_OBJ_FLAG_HIDDEN);return;}lv_obj_set_pos(obj,int(p.x),int(p.y)+22);lv_obj_clear_flag(obj,LV_OBJ_FLAG_HIDDEN);}
}
void create(void (*handler)(App::Command,void*),void* context){resetScreen();createHeader(tr("Radiosondy","Radiosondes"));panel=nullptr;freqEditor=freqDraftLabel=freqError=rxFrequencyValue=nullptr;freqOpenPending=freqApplyPending=freqCancelPending=false;modeEnterPending=channelActionPending=false;channelTogglePending=-1;channelSelection=0;channelError=false;huntForceNorth=false;page=Home;selected=0;scanHandler=handler;scanContext=context;scanEnterPending=scanActionPending=false;build();}
bool back(){if(freqEditor||freqOpenPending){closeFrequencyEditor();return true;}if(page==Home)return false;if(page==Scan)Sonde::cancelScan();scanEnterPending=scanActionPending=false;channelActionPending=false;channelTogglePending=-1;enter(Home);return true;}
bool mapActive(){return page==Map;}
void navigate(App::NavigationAction action,void (*handler)(App::Command,void*),void* ctx){
    using A=App::NavigationAction;using C=App::Command;
    if(dirty)return; // Wait for the newly selected page to actually be rendered.
    if(freqEditor){if(action==A::Confirm)freqApplyPending=true;return;}
    if(page==Home){if(action==A::Up)selected=(selected+MenuCount-1)%MenuCount;else if(action==A::Down)selected=(selected+1)%MenuCount;else if(action==A::Confirm){enter(Page(selected+1));return;}if(homeList&&tiles[selected])lv_obj_scroll_to_view(tiles[selected],LV_ANIM_ON);return;}
    if(page==Hunt){if(action==A::Confirm)huntForceNorth=!huntForceNorth;return;}
    if(page==ChannelRx){if(action==A::Confirm)runChannelAction();else if(action==A::Up)Sonde::stepChannel(-1);else if(action==A::Down)Sonde::stepChannel(1);return;}
    if(page==ChannelsPage){if(action==A::Confirm){freqOpenPending=true;return;}if(action==A::Up)channelSelection=(channelSelection+Sonde::Channels::Capacity-1)%Sonde::Channels::Capacity;else if(action==A::Down)channelSelection=(channelSelection+1)%Sonde::Channels::Capacity;if(channelScroll)lv_obj_scroll_to_view(channelRows[channelSelection],LV_ANIM_ON);return;}
    if(page==Rx){if(action==A::Confirm&&handler)handler(C::SondeToggle,ctx);else if(action==A::Up)Sonde::tuneProbe(10);else if(action==A::Down)Sonde::tuneProbe(-10);return;}
    if(page==Scan){
        if(action==A::Confirm)runScanAction();
        else if(action==A::Up)Sonde::moveScanCursor(-1);
        else if(action==A::Down)Sonde::moveScanCursor(1);
        return;
    }
    if(page==Settings){if(action==A::Confirm)Sonde::togglePolarity();else if(handler&&action==A::Up)handler(C::SondeUp,ctx);else if(handler&&action==A::Down)handler(C::SondeDown,ctx);}
    if(page==History&&action==A::Confirm)Sonde::toggleLogging();
    if(page==Map&&handler){if(action==A::Up)handler(C::MapZoomIn,ctx);else if(action==A::Down)handler(C::MapZoomOut,ctx);else if(action==A::Confirm)handler(C::MapRecenter,ctx);}
}
void update(const Services::PositionReference& ref,const Services::MapService::ViewState& m,const Services::GpsService::ViewState& gps){
    if(modeEnterPending){modeEnterPending=false;if(Sonde::probeState().channelActive)Sonde::stopChannelScan();if(Sonde::probeState().scanning)Sonde::cancelScan();}
    if(channelActionPending){channelActionPending=false;if(page==ChannelRx)runChannelAction();}
    if(channelTogglePending>=0){unsigned i=unsigned(channelTogglePending);channelTogglePending=-1;if(page==ChannelsPage){auto e=Sonde::channelState().config.entries[i];channelError=!Sonde::setChannel(i,e.khz,!e.enabled);}}
    if(scanEnterPending){scanEnterPending=false;if(!Sonde::probeState().ready&&scanHandler)scanHandler(App::Command::SondeToggle,scanContext);if(Sonde::probeState().ready&&!Sonde::probeState().scanning)Sonde::startScan();}
    if(scanActionPending){scanActionPending=false;if(page==Scan)runScanAction();}
    if(dirty)build();if(!panel)return;
    if(freqOpenPending){freqOpenPending=false;openFrequencyEditor();}
    if(freqCancelPending){closeFrequencyEditor();}
    else if(freqApplyPending){freqApplyPending=false;applyFrequencyEditor();}
    const auto& s=Sonde::probeState();const auto& d=s.last;char b[480];char t[24]="--";if(s.temperatureValid)snprintf(t,sizeof(t),"%.1f C",s.temperature);
    if(page==Home){for(int i=0;i<MenuCount;i++)MenuCard::select(tiles[i],i==selected);snprintf(b,sizeof(b),"%s | %.3f MHz",s.ready?tr("PRIJEM RS41","RS41 RX"):"APRS",s.frequency/1000.0);lv_label_set_text(status,b);return;}
    if(page==Hunt){updateHunt(ref,gps,s);return;}
    if(page==ChannelsPage){updateChannels();return;}
    if(page==HeardHistory){updateHeardHistory();return;}
    if(page==Map){if(m.pixels&&m.centerValid){if(mapRev!=m.bufferRevision){lv_canvas_set_buffer(canvas,m.pixels,m.width,m.height,LV_IMG_CF_TRUE_COLOR);lv_obj_invalidate(canvas);mapRev=m.bufferRevision;}lv_obj_clear_flag(canvas,LV_OBJ_FLAG_HIDDEN);if(d.gpsValid)mark(marker,m,d.lat,d.lon);else lv_obj_add_flag(marker,LV_OBJ_FLAG_HIDDEN);if(ref.valid)mark(own,m,ref.latitude,ref.longitude);else lv_obj_add_flag(own,LV_OBJ_FLAG_HIDDEN);size_t n=0;for(size_t i=0;i<s.trackCount;i++){auto p=Services::MapService::project(m,s.track[i].lat,s.track[i].lon);if(p.valid&&p.x>=0&&p.x<m.width&&p.y>=0&&p.y<m.height)points[n++]={lv_coord_t(p.x),lv_coord_t(p.y)};}if(n>=2){lv_line_set_points(line,points,n);lv_obj_clear_flag(line,LV_OBJ_FLAG_HIDDEN);}else lv_obj_add_flag(line,LV_OBJ_FLAG_HIDDEN);}else{lv_obj_add_flag(canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(marker,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(own,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(line,LV_OBJ_FLAG_HIDDEN);}lv_label_set_text(title,m.sdMounted?tr("Mapa | UP/DOWN zoom | OK stred","Map | UP/DOWN zoom | OK center"):tr("SD nedostupna","SD unavailable"));return;}
    if(page==ChannelRx){
        const auto& c=Sonde::channelState().config;unsigned n=Sonde::Channels::count(c);
        lv_label_set_text_fmt(rxFrequencyValue,"%.3f MHz",s.frequency/1000.0);
        lv_label_set_text_fmt(rxId,"RS41 %s%s",d.id[0]?d.id:"--",d.gpsValid && !d.eccOk ? " | CRC" : "");
        if(d.gpsValid)lv_label_set_text_fmt(rxAltitude,"%.0f m",d.alt);else lv_label_set_text(rxAltitude,"-- m");
        if(s.channelActive&&s.channelIndex<Sonde::Channels::Capacity){
            auto& e=c.entries[s.channelIndex];
            snprintf(b,sizeof(b),tr("%s %u/%u | %s\n%s\nRSSI %.1f dBm | %s\nOK %lu | ERR %lu\nECC %d/%d | Tepl. %s\n%s","%s %u/%u | %s\n%s\nRSSI %.1f dBm | %s\nOK %lu | ERR %lu\nECC %d/%d | Temp %s\n%s"),
                s.channelLocked?tr("Sonda potvrzena","Sonde locked"):tr("Prochazim","Scanning"),
                Sonde::Channels::ordinal(c,s.channelIndex),n,s.inverted?"INV":"NORMAL",
                e.name[0]?e.name:tr("Vlastni kanal","Custom channel"),s.rssi,s.ready?"RX":"--",
                (unsigned long)s.valid,(unsigned long)(s.invalid+s.drops),d.ecc1,d.ecc2,t,tr("Sipky = dalsi / predchozi","Arrows = next / previous"));
        }else snprintf(b,sizeof(b),"%s\n%u %s\n%s",!n?tr("Zadne aktivni kanaly","No enabled channels"):channelError?tr("Prijem nelze spustit","Could not start RX"):tr("Seznam pripraven","Channel list ready"),n,tr("unikatnich frekvenci","unique frequencies"),tr("OK = spustit / zastavit","OK = start / stop"));
        lv_label_set_text(body,b);return;
    }
    if(page==Rx){lv_label_set_text_fmt(rxFrequencyValue,"%.3f MHz",s.frequency/1000.0);lv_label_set_text_fmt(rxId,"RS41 %s%s",d.id[0]?d.id:"--",d.gpsValid && !d.eccOk ? " | CRC" : "");if(d.gpsValid)lv_label_set_text_fmt(rxAltitude,"%.0f m",d.alt);else lv_label_set_text(rxAltitude,"-- m");char pos[110]="GPS --";if(d.gpsValid)snprintf(pos,sizeof(pos),"GPS %.5f %.5f\nV %.1f m/s | H %.1f km/h",d.lat,d.lon,d.vV,d.vH*3.6);snprintf(b,sizeof(b),tr("%s\nRSSI %.1f dBm | Ramec %u\nECC %d/%d | Tepl. %s\n%s\nOK %lu | ERR %lu\nPRE %lu | SYNC %lu\nFIFO %lu | PAY %lu\nOVR %lu | AFC %ld Hz\n%s","%s\nRSSI %.1f dBm | Frame %u\nECC %d/%d | Temp %s\n%s\nOK %lu | ERR %lu\nPRE %lu | SYNC %lu\nFIFO %lu | PAY %lu\nOVR %lu | AFC %ld Hz\n%s"),s.ready?tr("PRIJEM RS41","RS41 RX"):"APRS",s.rssi,unsigned(d.frameNb),d.ecc1,d.ecc2,t,pos,(unsigned long)s.valid,(unsigned long)(s.invalid+s.drops),(unsigned long)s.preambles,(unsigned long)s.syncHits,(unsigned long)s.fifoBytes,(unsigned long)s.payloads,(unsigned long)s.overruns,(long)s.afcHz,s.ready?tr("OK = zastavit | sipky 10 kHz","OK = stop | arrows 10 kHz"):tr("OK = spustit | sipky 10 kHz","OK = start | arrows 10 kHz"));}
    else if(page==Scan){
        using P=Sonde::ScanPhase;
        if(s.scanPhase==P::Sweep)snprintf(b,sizeof(b),"%s %u/3 | %u%%\n%s: %lu",tr("Skenuji","Scanning"),s.scanPass,s.scanProgress,tr("Cyklus","Cycle"),(unsigned long)(s.scanCycles+1));
        else if(s.scanPhase==P::Verify)snprintf(b,sizeof(b),"%s\n%.3f MHz | %s",tr("Overuji jen vybranou","Verifying selection only"),s.scanCursorKHz/1000.0,s.inverted?"INV":"NORMAL");
        else if(s.scanPhase==P::Locked)snprintf(b,sizeof(b),"RS41 %s\n%.3f MHz | OK",d.id,s.frequency/1000.0);
        else snprintf(b,sizeof(b),"%s",tr("400-406 MHz | pripraveno","400-406 MHz | ready"));
        lv_label_set_text(body,b);
        lv_obj_set_style_text_color(body,lv_color_hex(s.scanPhase==P::Locked?0x6CE3A4:0xF4F7FF),0);
        if(series&&drawnSpectrum!=s.scanRevision){
            drawnSpectrum=s.scanRevision;
            for(unsigned i=0;i<Sonde::RdzScan::Bins;i++){
                int value=s.scanHasSpectrum?-int(s.spectrum.bins[i])/2:LV_CHART_POINT_NONE;
                lv_chart_set_value_by_id(chart,series,i,value);
            }
            lv_chart_refresh(chart);
        }
        if(cursorLine&&drawnCursor!=s.scanCursorKHz){
            drawnCursor=s.scanCursorKHz;lv_obj_update_layout(chart);
            lv_area_t a,p;lv_obj_get_content_coords(chart,&a);lv_obj_get_coords(panel,&p);
            int x=a.x1+int((uint64_t(s.scanCursorKHz-400000)*(a.x2-a.x1))/6000);
            cursorPoints[0]={0,0};cursorPoints[1]={0,lv_coord_t(a.y2-a.y1)};
            lv_line_set_points(cursorLine,cursorPoints,2);
            lv_obj_set_pos(cursorLine,x-p.x1,a.y1-p.y1);lv_obj_invalidate(cursorLine);
        }
        if(s.scanHasSpectrum)snprintf(b,sizeof(b),"%.3f MHz   %.1f dBm",s.scanCursorKHz/1000.0,-0.5f*s.scanRaw[Sonde::RdzScan::cursorChannel(s.scanCursorKHz)]);
        else snprintf(b,sizeof(b),"%.3f MHz   -- dBm",s.scanCursorKHz/1000.0);
        lv_label_set_text(scanList,b);
        if(s.scanFailed)lv_label_set_text(scanHint,tr("RS41 nepotvrzena - skenuji","No RS41 - scanning resumed"));
        else if(s.scanPhase==P::Sweep)lv_label_set_text(scanHint,tr("Dotyk grafu | sipky +/- 5 kHz","Tap graph | arrows +/- 5 kHz"));
        else if(s.scanPhase==P::Verify)lv_label_set_text(scanHint,tr("Cekam na platny ramec","Waiting for valid frame"));
        else if(s.scanPhase==P::Locked)lv_label_set_text(scanHint,tr("Sonda potvrzena CRC","Sonde confirmed by CRC"));
        else lv_label_set_text(scanHint,tr("Spustte skener","Start scanner"));
        lv_label_set_text(scanButtonText,s.scanPhase==P::Sweep?tr("OVERIT RS41","VERIFY RS41"):s.scanPhase==P::Verify?tr("ZPET NA SKEN","RESUME SCAN"):s.scanPhase==P::Locked?tr("PRIJEM RS41","RS41 RECEIVER"):tr("SPUSTIT SKEN","START SCAN"));
        lv_obj_set_style_bg_color(scanButton,lv_color_hex(s.scanPhase==P::Locked?0x17633E:s.scanPhase==P::Verify?0x345368:0x156B79),0);
        return;
    }
    else if(page==Signal){float peak=-170;for(size_t i=0;i<s.signalCount;i++)if(s.signal[i]>peak)peak=s.signal[i];snprintf(b,sizeof(b),"RSSI %.1f dBm | MAX %.1f dBm\n%.3f MHz",s.rssi,peak,s.frequency/1000.0);if(series){for(size_t i=0;i<Sonde::SignalCapacity;i++)lv_chart_set_value_by_id(chart,series,i,i<s.signalCount?int(s.signal[i]):LV_CHART_POINT_NONE);lv_chart_refresh(chart);}}
    else if(page==History)snprintf(b,sizeof(b),"%s: %u / %u\nSD CSV: %s\n/SONDE/%s.csv\n%s",tr("Body trasy","Track points"),unsigned(s.trackCount),unsigned(Sonde::TrackCapacity),s.logError?"ERROR":s.logging?"ON":"OFF",d.id[0]?d.id:"--",tr("OK = zaznam zap/vyp","OK = toggle logging"));
    else {
        if(s.ready && !s.scanning && !s.channelActive) lv_obj_clear_state(bandwidthButton,LV_STATE_DISABLED);
        else lv_obj_add_state(bandwidthButton,LV_STATE_DISABLED);
        snprintf(b,sizeof(b),"%.3f MHz | %s\n%s: %s\nBW %s kHz | %u B\n%s",s.frequency/1000.0,s.legacyDecoder?"T-DECK":"RDZ",tr("Polarita","Polarity"),s.inverted?"INV":"NORMAL",s.bwProfile==0?"6.25":s.bwProfile==1?"12.5":"25",s.extended?510u:312u,tr("OK = polarita | sipky 10 kHz","OK = polarity | UP/DOWN 10 kHz"));
    }
    lv_label_set_text(body,b);
}
} }
