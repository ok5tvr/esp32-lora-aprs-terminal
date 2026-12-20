#include "services/sstv_history.h"
#include "ui/screens/sstv_editor.h"
#include "ui/screens/sstv_screen.h"
#include "app/localization.h"
#include "services/sstv_service.h"
#include "services/robot36.h"
#include "services/sstv_patterns.h"
#include "ui/ui_components.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <SD.h>
#include <cstring>
#include <strings.h>
#include "drivers/sd_card_driver.h"

namespace Ui::SstvScreen {
namespace {
enum Page { Rx, Tx, Explorer };
enum Source { Tests, Received, Outgoing };
Page page;
namespace History = Sstv::History;
History::Page history;
lv_obj_t *newer, *older;
Source source;
bool attached, previewing;
constexpr int ImageY = 125;
lv_obj_t *canvas, *frequency, *progress, *details, *marker, *tabs[3];
lv_obj_t *modeButton, *txButton, *choose, *edit, *toggle, *save, *automatic, *minusKey, *plusKey;
lv_obj_t *sources[3], *gallery, *fileTitle, *returnList, *useTx, *exportBmp;
lv_obj_t *dialog = nullptr, *entry = nullptr, *stepSelect = nullptr, *hint = nullptr;
const char* tr(const char* cz, const char* en) { return App::Localization::text(cz,en); }
lv_obj_t* label(int x, int y, const lv_font_t* font) {
    auto* l = lv_label_create(lv_scr_act());
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xD4E5F5), 0);
    lv_obj_set_pos(l, x, y);
    return l;
}
void show(lv_obj_t* object, bool visible) {
    if (visible) lv_obj_clear_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
}
void enable(lv_obj_t* object, bool enabled) {
    if (enabled) lv_obj_clear_state(object, LV_STATE_DISABLED);
    else lv_obj_add_state(object, LV_STATE_DISABLED);
}
void caption(lv_obj_t* b, const char* text) {
    auto* l = lv_obj_get_child(b,0);
    if (strcmp(lv_label_get_text(l),text)) lv_label_set_text(l,text);
}
lv_obj_t* key(int x, int y, int w, const char* text, lv_event_cb_t callback,
              uintptr_t value=0, lv_event_code_t event=LV_EVENT_SHORT_CLICKED) {
    auto* b = lv_btn_create(lv_scr_act());
    lv_obj_set_pos(b,x,y);
    lv_obj_set_size(b,w,y == 91 ? 31 : 36);
    lv_obj_set_style_pad_all(b,0,0);
    lv_obj_set_style_text_font(b,&lv_font_montserrat_16,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x156B79),0);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x227BD3),LV_STATE_CHECKED);
    lv_obj_add_event_cb(b,callback,event,reinterpret_cast<void*>(value));
    auto* l = lv_label_create(b);
    lv_label_set_text(l,text);
    lv_obj_center(l);
    return b;
}
void selectKey(lv_obj_t** buttons, int selected) {
    for (int i=0; i<3; ++i) {
        if (i == selected) lv_obj_add_state(buttons[i],LV_STATE_CHECKED);
        else lv_obj_clear_state(buttons[i],LV_STATE_CHECKED);
    }
}
void closeDialog() {
    if (dialog) lv_obj_del(dialog);
    dialog = entry = stepSelect = hint = nullptr;
}
void dialogAction(lv_event_t* e) {
    if (!reinterpret_cast<uintptr_t>(lv_event_get_user_data(e))) { closeDialog(); return; }
    const char* input = lv_textarea_get_text(entry);
    char* end = nullptr;
    double mhz = strtod(input, &end);
    if (end == input || *end || !std::isfinite(mhz) || mhz < 430.0 || mhz > 440.0) {
        lv_label_set_text(hint, tr("Rozsah 430-440 MHz", "Range 430-440 MHz"));
        return;
    }
    const uint32_t steps[] = {1000, 5000, 12500, 25000};
    if (!Sstv::setFrequency(uint32_t(std::lround(mhz * 1000000.0))) ||
        !Sstv::setTuningStep(steps[lv_dropdown_get_selected(stepSelect)])) {
        lv_label_set_text(hint, tr("Nejprve STOP", "Stop RX first"));
        return;
    }
    closeDialog();
    update();
}
void numberKey(lv_event_t* e) {
    unsigned k=uintptr_t(lv_event_get_user_data(e));
    if(k==11) lv_textarea_del_char(entry);
    else if(k==10) {
        if (!strchr(lv_textarea_get_text(entry), '.')) lv_textarea_add_text(entry,".");
    }
    else {char s[2]={char('0'+k),0};lv_textarea_add_text(entry,s);}
}
void openDialog(lv_event_t*) {
    if (dialog || page == Explorer || Sstv::status().active) return;
    dialog = lv_obj_create(lv_scr_act());
    lv_obj_set_size(dialog, 320, 340);
    lv_obj_set_style_pad_all(dialog, 6, 0);
    lv_obj_set_pos(dialog, 0, 55);
    lv_obj_clear_flag(dialog, LV_OBJ_FLAG_SCROLLABLE);
    entry = lv_textarea_create(dialog);
    lv_obj_set_size(entry, 280, 40);
    lv_obj_set_pos(entry, 0, 0);
    lv_textarea_set_one_line(entry, true);
    lv_textarea_set_accepted_chars(entry, "0123456789.");
    lv_textarea_set_max_length(entry, 10);
    char f[24];
    snprintf(f, sizeof(f), "%.6f", double(Sstv::status().frequencyHz) / 1e6);
    lv_textarea_set_text(entry, f);
    stepSelect = lv_dropdown_create(dialog);
    lv_dropdown_set_options(stepSelect, "1 kHz\n5 kHz\n12.5 kHz\n25 kHz");
    lv_obj_set_size(stepSelect, 135, 38);
    lv_obj_set_pos(stepSelect, 0, 45);
    uint32_t step = Sstv::tuningStep();
    lv_dropdown_set_selected(stepSelect, step == 1000 ? 0 : step == 5000 ? 1 : step == 12500 ? 2 : 3);
    hint = lv_label_create(dialog);
    lv_obj_set_pos(hint, 0, 88);
    lv_label_set_text(hint, tr("Frekvence (MHz)", "Frequency (MHz)"));
    const unsigned keys[]={1,2,3,4,5,6,7,8,9,10,0,11};
    for(unsigned i=0;i<12;++i){
        auto* b=lv_btn_create(dialog);
        lv_obj_set_size(b,94,35);
        lv_obj_set_pos(b, (i%3)*100, 103+(i/3)*40);
        auto* l=lv_label_create(b);
        char s[2]={char('0'+keys[i]),0};
        lv_label_set_text(l,keys[i]==10?".":keys[i]==11?tr("Smaz","DEL"):s);
        lv_obj_center(l);
        lv_obj_add_event_cb(b,numberKey,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(uintptr_t(keys[i])));
    }
    lv_obj_move_foreground(dialog);
    for (int i = 0; i < 2; ++i) {
        auto* b = lv_btn_create(dialog);
        lv_obj_set_size(b, 125, 35);
        lv_obj_set_pos(b, i * 145, 265);
        lv_obj_add_event_cb(b, dialogAction, LV_EVENT_SHORT_CLICKED, reinterpret_cast<void*>(uintptr_t(i)));
        auto* l = lv_label_create(b);
        lv_label_set_text(l, i ? "OK" : tr("Zrusit", "Cancel"));
        lv_obj_center(l);
    }
}
void pick(lv_event_t* e) {
    if (page != Explorer || Sstv::status().active) return;
    auto* item = lv_event_get_target(e);
    const unsigned index = uintptr_t(lv_event_get_user_data(e));
    const char* name = source == Received ? history.rows[index].name :
                       lv_label_get_text(lv_obj_get_child(item,0));
    bool ok;
    if (source == Tests) {
        ok = Sstv::loadPattern(uintptr_t(lv_event_get_user_data(e)));
    } else {
        char path[128];
        snprintf(path,sizeof(path),"/SSTV/%s/%s",source == Received ? "RX" : "TX",name);
        ok = Sstv::loadImage(path);
    }
    if (!ok) {
        lv_label_set_text(details,tr("Chyba BMP nebo pameti","BMP or memory error"));
        return;
    }
    lv_label_set_text(fileTitle,name);
    previewing = true;
    update();
}

void addItem(const char* name, unsigned index) {
    auto* b = lv_btn_create(gallery);
    lv_obj_set_size(b,lv_pct(100),48);
    auto* l = lv_label_create(b);
    lv_obj_set_width(l,lv_pct(100));
    lv_label_set_long_mode(l,LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_label_set_text(l,name);
    lv_obj_center(l);
    lv_obj_add_event_cb(b,pick,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(uintptr_t(index)));
}

void historyRow(int index, uint8_t* line) {
    const char* name = history.rows[index].name;
    auto* b = lv_btn_create(gallery);
    lv_obj_set_size(b,lv_pct(100),68);
    lv_obj_set_style_pad_all(b,5,0);
    lv_obj_set_style_bg_color(b,lv_color_hex(0x163553),0);
    lv_obj_add_event_cb(b,pick,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(uintptr_t(index)));
    char path[128];
    snprintf(path,sizeof(path),"/SSTV/RX/%s",name);
    File f = SD.open(path,FILE_READ);
    auto* pixels = static_cast<uint16_t*>(lv_mem_alloc(History::Width*History::Height*2));
    if (pixels && line && f && History::thumbnail(f,pixels,line)) {
        auto* img = lv_canvas_create(b);
        lv_canvas_set_buffer(img,pixels,History::Width,History::Height,LV_IMG_CF_TRUE_COLOR);
        lv_obj_clear_flag(img,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(img,LV_ALIGN_LEFT_MID,0,0);
        lv_obj_add_event_cb(img,[](lv_event_t* e){lv_mem_free(lv_event_get_user_data(e));},
                            LV_EVENT_DELETE,pixels);
    } else {
        if (pixels) lv_mem_free(pixels);
        auto* icon = lv_label_create(b);
        lv_label_set_text(icon,"BMP");
        lv_obj_align(icon,LV_ALIGN_LEFT_MID,10,0);
    }
    auto* l = lv_label_create(b);
    lv_obj_set_style_text_font(l,&lv_font_montserrat_14,0);
    lv_obj_set_width(l,202);
    lv_label_set_long_mode(l,LV_LABEL_LONG_SCROLL_CIRCULAR);
    unsigned long hz;
    int offset = 0;
    if (sscanf(name,"%*[^_]_%*[^_]_%lu_%n",&hz,&offset)==1 && offset && history.rows[index].key>=20000101000000ULL) {
        const auto* tag = name+offset;
        lv_label_set_text_fmt(l,"%.4s-%.2s-%.2s  %.2s:%.2s:%.2s UTC\n%.*s  %lu.%04lu MHz",
            name,name+4,name+6,name+9,name+11,name+13,int(strcspn(tag,"_")),tag,hz/1000000,hz%1000000/100);
    } else lv_label_set_text(l,name);
    lv_obj_align(l,LV_ALIGN_LEFT_MID,80,0);
}

void listImages(int direction=0) {
    History::Entry boundary;
    if (direction && history.count) boundary = history.rows[direction<0 ? 0 : history.count-1];
    history = {};
    lv_obj_set_height(gallery,source == Received ? 240 : 282);
    lv_obj_set_style_pad_row(gallery,7,0);

    previewing = false;
    selectKey(sources,source);
    lv_obj_clean(gallery);
    lv_obj_scroll_to_y(gallery,0,LV_ANIM_OFF);
    lv_label_set_text(details,tr("Vyberte obrazek","Select a picture"));
    if (source == Tests) {
        addItem(tr("Barevne pruhy","Colour bars"),Sstv::Patterns::Bars);
        addItem(tr("Stupne sedi","Grayscale"),Sstv::Patterns::Gray);
        addItem(tr("Mrizka a kruh","Grid and circle"),Sstv::Patterns::Grid);
    } else if (!Drivers::SdCard::status().mounted) {
        lv_label_set_text(details,tr("Chybi SD karta","No SD card"));
    } else {
        File dir = SD.open(source == Received ? "/SSTV/RX" : "/SSTV/TX");
        unsigned count = 0;
        if (dir && dir.isDirectory()) {
            for (File f = dir.openNextFile(); f && (source == Received || count < 100); f = dir.openNextFile()) {
                const char* name = f.name();
                const char* slash = strrchr(name,'/');
                if (slash) name = slash+1;
                size_t len = strlen(name);
                if (!f.isDirectory() && len > 4 && len < 100 && !strcasecmp(name+len-4,".bmp")) {
                    if (source == Received) history.consider(name,boundary,direction<0);
                    else addItem(name,count++);
                }
                f.close();
            }
        }
        if (source == Received) {
            count = history.count;
            auto* line = static_cast<uint8_t*>(lv_mem_alloc(800*3));
            for (int i=0;i<history.count;++i) historyRow(i,line);
            if (line) lv_mem_free(line);
            lv_label_set_text(details,tr("Historie prijmu","Reception history"));
        }
        if (!count) lv_label_set_text(details,tr("Prazdna slozka","Empty folder"));
    }
    update();
}

void changeSource(lv_event_t* e) {
    source = Source(uintptr_t(lv_event_get_user_data(e)));
    listImages();
}
void changePage(lv_event_t* e) {
    if (dialog || Sstv::status().active) return;
    page = Page(uintptr_t(lv_event_get_user_data(e)));
    selectKey(tabs,page);
    if (page == Explorer) listImages();
    else {
        lv_obj_clean(gallery);
        update();
    }
}
void savePicture(lv_event_t*) { Sstv::saveImage(); update(); }
void autoSave(lv_event_t*) { Sstv::setAutoSave(!Sstv::autoSave()); update(); }
void nextMode(lv_event_t*) {
    if (dialog || Sstv::status().active) return;
    Sstv::selectMode(Sstv::Mode((unsigned(Sstv::selection())+1) % (unsigned(Sstv::LastMode)+1)));
    update();
}
void clicked(lv_event_t* e) {
    requestNavigation(App::NavigationAction(uintptr_t(lv_event_get_user_data(e))));
}
void removed(lv_event_t*) {
    Sstv::releaseImage();
    canvas = nullptr;
    attached = false;
    dialog = entry = stepSelect = hint = nullptr;
}
}

bool back() {
    if (SstvEditor::back()) return true;
    if (dialog) { closeDialog(); return true; }
    if (page == Explorer && previewing) {
        previewing = false;
        lv_label_set_text(details,tr("Vyberte obrazek","Select a picture"));
        update();
        return true;
    }
    return false;
}

void create() {
    resetScreen();
    Sstv::loadSettings();
    page = Rx;
    source = Tests;
    previewing = attached = false;
    createHeader("");
    progress = label(9,4,&lv_font_montserrat_16);
    details = label(9,26,&lv_font_montserrat_14);
    for (auto* l : {progress,details}) {
        lv_obj_set_width(l,195);
        lv_label_set_long_mode(l,LV_LABEL_LONG_DOT);
    }
    tabs[Rx] = key(3,52,84,tr("Prijem","Receive"),changePage,Rx);
    tabs[Tx] = key(91,52,94,tr("Vysilani","Transmit"),changePage,Tx);
    tabs[Explorer] = key(189,52,128,tr("Pruzkumnik","Pictures"),changePage,Explorer);
    selectKey(tabs,Rx);
    frequency = key(3,91,178,"MHz",openDialog);
    modeButton = key(185,91,132,"Auto",nextMode);
    choose = key(157,91,86,tr("Obrazky","Pictures"),changePage,Explorer);
    edit = key(247,91,70,"Text",[](lv_event_t*) { SstvEditor::open(); });
    canvas = lv_canvas_create(lv_scr_act());
    lv_obj_set_pos(canvas,0,ImageY);
    lv_obj_add_event_cb(canvas,removed,LV_EVENT_DELETE,nullptr);
    // Keep progress out of the framebuffer and the transmitted snapshot.
    marker = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(marker);
    lv_obj_set_size(marker,320,4);
    lv_obj_set_style_bg_opa(marker,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(marker,lv_color_hex(0x00FFAA),0);
    lv_obj_set_style_border_width(marker,1,0);
    lv_obj_set_style_border_color(marker,lv_color_black(),0);
    lv_obj_clear_flag(marker,LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    using N = App::NavigationAction;
    minusKey = key(3,370,69,"-",clicked,uintptr_t(N::Down));
    plusKey = key(248,370,69,"+",clicked,uintptr_t(N::Up));
    toggle = key(76,370,78,"START",clicked,uintptr_t(N::Confirm));
    save = key(158,370,40,"SD",savePicture);
    automatic = key(202,370,42,"A+",autoSave);
    txButton = key(76,370,168,tr("Drzet TX 36","Hold TX 36"),clicked,
                   uintptr_t(N::SstvTransmit),LV_EVENT_LONG_PRESSED);
    lv_obj_set_style_bg_color(txButton,lv_color_hex(0x9E381F),0);

    sources[Tests] = key(3,91,102,tr("Testy","Tests"),changeSource,Tests);
    sources[Received] = key(109,91,102,tr("Historie","History"),changeSource,Received);
    sources[Outgoing] = key(215,91,102,"SD / TX",changeSource,Outgoing);
    gallery = lv_obj_create(lv_scr_act());
    lv_obj_set_pos(gallery,0,ImageY);
    lv_obj_set_size(gallery,320,282);
    lv_obj_set_style_pad_all(gallery,8,0);
    lv_obj_set_flex_flow(gallery,LV_FLEX_FLOW_COLUMN);
    newer = key(3,370,155,tr("Novejsi","Newer"),[](lv_event_t*){listImages(-1);});
    older = key(162,370,155,tr("Starsi","Older"),[](lv_event_t*){listImages(1);});
    fileTitle = label(8,97,&lv_font_montserrat_16);
    lv_obj_set_width(fileTitle,304);
    lv_label_set_long_mode(fileTitle,LV_LABEL_LONG_SCROLL_CIRCULAR);
    returnList = key(3,370,95,tr("Seznam","List"),changePage,Explorer);
    exportBmp = key(102,370,84,"SD",savePicture);
    useTx = key(190,370,127,tr("Do TX","Open in TX"),changePage,Tx);
    update();
}

void navigate(App::NavigationAction action, App::CommandHandler handler, void* context) {
    if (dialog || SstvEditor::active()) return;
    if (page == Explorer) {
        if (!previewing && source == Received) {
            if (action == App::NavigationAction::Up && history.newer) listImages(-1);
            if (action == App::NavigationAction::Down && history.older) listImages(1);
        }
        return;
    }
    using N = App::NavigationAction;
    const bool active = Sstv::status().active;
    if (action == N::Confirm && handler && (page == Rx || active))
        handler(App::Command::SstvToggle,context);
    if (action == N::SstvTransmit && handler && page == Tx && !active && Sstv::hasImage())
        handler(App::Command::SstvTransmit,context);
    if (action == N::Up) Sstv::tune(1);
    if (action == N::Down) Sstv::tune(-1);
    update();
}

void update() {
    if (!canvas) return;
    if (SstvEditor::active()) { SstvEditor::refreshShortcuts(); return; }
    const auto& s = Sstv::status();
    const bool browsing = page == Explorer && !previewing;
    const bool preview = page == Explorer && previewing;
    for (auto* tab : tabs) enable(tab,!s.active);
    for (auto* b : sources) show(b,browsing);
    for (auto* b : {fileTitle,returnList,exportBmp,useTx}) show(b,preview);
    for (auto* b : {minusKey,plusKey,frequency}) {
        show(b,page != Explorer);
        enable(b,!s.active);
    }
    show(newer,browsing && source == Received);
    show(older,browsing && source == Received);
    enable(newer,history.newer);
    enable(older,history.older);
    show(gallery,browsing);
    show(canvas,!browsing);
    show(marker,s.transmitting && s.rows > 0);
    show(modeButton,page == Rx);
    enable(modeButton,!s.active);
    lv_obj_set_width(frequency,page == Tx ? 150 : 178);
    show(edit,page == Tx);
    enable(edit,!s.active);
    show(choose,page == Tx);
    enable(choose,!s.active);
    show(save,page == Rx);
    show(automatic,page == Rx);
    show(txButton,page == Tx && !s.active);
    enable(txButton,Sstv::hasImage());
    show(toggle,page == Rx || s.active);
    lv_obj_set_width(toggle,page == Tx ? 168 : 78);
    if (browsing) {
        lv_label_set_text(progress,tr("SSTV obrazky","SSTV pictures"));
        return;
    }
    if (!attached) {
        if (auto* p = Sstv::prepareImage()) {
            lv_canvas_set_buffer(canvas,p,320,240,LV_IMG_CF_TRUE_COLOR);
            attached = true;
        }
    }
    auto mode = s.receiving ? s.mode : Sstv::selection();
    caption(modeButton,mode == Sstv::Mode::Auto ? tr("Rezim Auto","Auto mode") : Sstv::format(mode).name);
    char text[64];
    snprintf(text,sizeof(text),"%u.%06u MHz",unsigned(s.frequencyHz/1000000),unsigned(s.frequencyHz%1000000));
    caption(frequency,text);
    snprintf(text,sizeof(text),"-%g k",double(Sstv::tuningStep())/1000);
    caption(minusKey,text);
    text[0] = '+';
    caption(plusKey,text);
    caption(toggle,s.active ? "STOP" : "START");
    caption(automatic,Sstv::autoSave() ? "A+" : "A-");
    const char* state = page == Tx ? "SSTV TX Robot36" : preview ? tr("Nahled","Preview") : "SSTV RX";
    if (s.transmitting) {
        lv_obj_set_pos(marker,0,ImageY + (s.rows > 236 ? 236 : s.rows));
        snprintf(text,sizeof(text),"TX Robot36  %d%%",s.rows*100/240);
        state = text;
    } else if (s.receiving) {
        snprintf(text,sizeof(text),"%s %d/%d",Sstv::format(s.mode).name,s.rows,Sstv::format(s.mode).height);
        state = text;
    } else if (s.error == Sstv::Error::Memory) state = tr("Chybi pamet","Out of memory");
    else if (s.error == Sstv::Error::Busy) state = tr("Radio obsazeno","Radio busy");
    else if (s.error == Sstv::Error::Radio) state = tr("Chyba radia","Radio error");
    else if (s.error == Sstv::Error::Timer) state = tr("Chyba casovace","Timer error");
    else if (s.active) state = mode == Sstv::Mode::Auto ? tr("Cekam na VIS","Waiting for VIS") : tr("Cekam na sync","Waiting for sync");
    lv_label_set_text(progress,state);
    if (s.transmitting) snprintf(text,sizeof(text),"%d / 240",s.rows);
    else if (page == Tx && !Sstv::hasImage()) snprintf(text,sizeof(text),"%s",tr("Vyberte obrazek","Select a picture"));
    else if (!s.receiving && *Sstv::storageMessage()) snprintf(text,sizeof(text),"%s",Sstv::storageMessage());
    else if (page == Rx) snprintf(text,sizeof(text),"RX %u | %s %lu",s.frames,tr("ztr.","lost"),(unsigned long)s.missing);
    else snprintf(text,sizeof(text),"320 x 240");
    lv_label_set_text(details,text);
    int top,bottom;
    if (attached && Sstv::takeDirtyRows(top,bottom)) {
        lv_area_t area;
        lv_obj_get_coords(canvas,&area);
        area.y2 = area.y1 + bottom;
        area.y1 += top;
        lv_obj_invalidate_area(canvas,&area);
    }
}
}
