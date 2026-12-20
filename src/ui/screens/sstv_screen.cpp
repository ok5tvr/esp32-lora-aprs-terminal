#include "ui/screens/sstv_screen.h"
#include "app/localization.h"
#include "services/sstv_service.h"
#include "services/robot36.h"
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
lv_obj_t *canvas, *frequency, *progress, *details, *toggleLabel;
bool attached;
lv_obj_t* txButton;
lv_obj_t *modeButton, *modeLabel, *galleryTitle;
lv_obj_t* gallery = nullptr;
lv_obj_t* autoLabel = nullptr;
lv_obj_t *minusLabel, *plusLabel;
lv_obj_t *dialog = nullptr, *entry = nullptr, *stepSelect = nullptr, *hint = nullptr;
const char* tr(const char* cz, const char* en) { return App::Localization::text(cz,en); }
lv_obj_t* label(int x, int y, const lv_font_t* font) {
    auto* l = lv_label_create(lv_scr_act());
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xD4E5F5), 0);
    lv_obj_set_pos(l, x, y);
    return l;
}
void clicked(lv_event_t* e) {
    const auto action = static_cast<App::NavigationAction>(reinterpret_cast<uintptr_t>(lv_event_get_user_data(e)));
    requestNavigation(action);
}
lv_obj_t* button(int x, int width, const char* name, App::NavigationAction action) {
    auto* b = lv_btn_create(lv_scr_act());
    lv_obj_set_pos(b, x, 360);
    lv_obj_set_size(b, width, 39);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_set_style_text_font(b, &lv_font_montserrat_16, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0x156B79), 0);
    lv_obj_add_event_cb(b, clicked, LV_EVENT_SHORT_CLICKED, reinterpret_cast<void*>(uintptr_t(action)));
    auto* l = lv_label_create(b);
    lv_label_set_text(l, name);
    lv_obj_center(l);
    return l;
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
    if (dialog || gallery || Sstv::status().active) return;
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
void galleryClose(lv_event_t*) {
    if(gallery) lv_obj_del(gallery);
    gallery=nullptr;
}
void galleryPick(lv_event_t* e) {
    auto* b=lv_event_get_target(e);
    const char* name=lv_label_get_text(lv_obj_get_child(b,0));
    char path[128];snprintf(path,sizeof(path),"/SSTV/%s",name);
    if(Sstv::loadImage(path)){galleryClose(nullptr);update();}
    else lv_label_set_text(galleryTitle,tr("Chyba BMP - zavrit","BMP error - close"));
}
void storageAction(lv_event_t* e) {
    unsigned action=uintptr_t(lv_event_get_user_data(e));
    if (gallery || dialog || Sstv::status().transmitting) return;
    if(action==0){Sstv::saveImage();update();return;}
    if(action==2){Sstv::setAutoSave(!Sstv::autoSave());update();return;}
    if(Sstv::status().active)return;
    gallery=lv_obj_create(lv_scr_act());
    lv_obj_set_size(gallery,320,320);lv_obj_set_pos(gallery,0,65);
    auto* close=lv_btn_create(gallery);lv_obj_set_size(close,280,35);
    galleryTitle = lv_label_create(close);
    lv_label_set_text(galleryTitle,tr("Zavrit","Close"));
    lv_obj_center(galleryTitle);
    lv_obj_add_event_cb(close,galleryClose,LV_EVENT_SHORT_CLICKED,nullptr);
    auto* list=lv_obj_create(gallery);lv_obj_set_pos(list,0,40);lv_obj_set_size(list,280,240);
    lv_obj_set_flex_flow(list,LV_FLEX_FLOW_COLUMN);
    if (!Drivers::SdCard::status().mounted) {
        lv_label_set_text(galleryTitle,tr("Chybi SD - zavrit","No SD - close"));
        return;
    }
    unsigned count=0;
    for (const char* folder : {"TX", "RX"}) {
        char directory[16];
        snprintf(directory, sizeof(directory), "/SSTV/%s", folder);
        File dir = SD.open(directory);
        if (!dir || !dir.isDirectory()) continue;
        for (File f = dir.openNextFile(); f && count < 100; f = dir.openNextFile()) {
            const char* name = f.name();
            const char* slash = strrchr(name, '/');
            if (slash) name = slash+1;
            const size_t len = strlen(name);
            if (!f.isDirectory() && len > 4 && len < 100 && !strcasecmp(name+len-4, ".bmp")) {
                auto* b = lv_btn_create(list);
                lv_obj_set_width(b, lv_pct(100));
                auto* l = lv_label_create(b);
                lv_label_set_text_fmt(l, "%s/%s", folder, name);
                lv_obj_set_width(l, lv_pct(100));
                lv_label_set_long_mode(l, LV_LABEL_LONG_SCROLL_CIRCULAR);
                lv_obj_add_event_cb(b, galleryPick, LV_EVENT_SHORT_CLICKED, nullptr);
                ++count;
            }
            f.close();
        }
    }
    if (!count) lv_label_set_text(galleryTitle,tr("Prazdne - zavrit","Empty - close"));
}
void nextMode(lv_event_t*) {
    if (dialog || gallery || Sstv::status().active) return;
    Sstv::selectMode(Sstv::Mode((unsigned(Sstv::selection()) + 1) % (unsigned(Sstv::LastMode) + 1)));
    update();
}
void sendPicture(lv_event_t*) {
    if (gallery || dialog || Sstv::status().active || !Sstv::hasImage()) return;
    requestNavigation(App::NavigationAction::SstvTransmit);
}
void removed(lv_event_t*) {
    Sstv::releaseImage();
    canvas = nullptr;
    gallery=nullptr;
    attached = false;
    dialog = entry = stepSelect = hint = nullptr;
}
}
void create() {
    resetScreen();
    Sstv::loadSettings();
    createHeader("SSTV");
    modeButton = lv_btn_create(lv_scr_act());
    lv_obj_set_pos(modeButton, 75, 6);
    lv_obj_set_size(modeButton, 130, 38);
    lv_obj_set_style_pad_all(modeButton, 0, 0);
    modeLabel = lv_label_create(modeButton);
    lv_obj_center(modeLabel);
    lv_obj_add_event_cb(modeButton, nextMode, LV_EVENT_SHORT_CLICKED, nullptr);
    frequency = label(12, 57, &lv_font_montserrat_16);
    lv_obj_add_flag(frequency, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(frequency, openDialog, LV_EVENT_SHORT_CLICKED, nullptr);
    canvas = lv_canvas_create(lv_scr_act());
    lv_obj_set_pos(canvas, 0, 83);
    lv_obj_add_event_cb(canvas, removed, LV_EVENT_DELETE, nullptr);
    attached = false;
    progress = label(10, 331, &lv_font_montserrat_14);
    lv_obj_set_width(progress, 165);
    lv_label_set_long_mode(progress, LV_LABEL_LONG_DOT);
    details = label(177, 331, &lv_font_montserrat_14);
    txButton = lv_btn_create(lv_scr_act());
    lv_obj_set_pos(txButton, 245, 360);
    lv_obj_set_size(txButton, 71, 39);
    lv_obj_set_style_pad_all(txButton, 0, 0);
    lv_obj_set_style_bg_color(txButton, lv_color_hex(0x9E381F), 0);
    auto* tx = lv_label_create(txButton);
    lv_label_set_text(tx, "TX 36");
    lv_obj_center(tx);
    lv_obj_add_event_cb(txButton, sendPicture, LV_EVENT_LONG_PRESSED, nullptr);
    minusLabel = button(4, 76, "-12.5 k", App::NavigationAction::Down);
    toggleLabel = button(84, 78, "START", App::NavigationAction::Confirm);
    plusLabel = button(166, 75, "+12.5 k", App::NavigationAction::Up);
    for(unsigned i=0;i<3;++i){
        auto* b=lv_btn_create(lv_scr_act());
        lv_obj_set_pos(b,190+i*43,55);lv_obj_set_size(b,41,26);
        lv_obj_set_style_pad_all(b,0,0);
        auto* l=lv_label_create(b);lv_label_set_text(l,i==0?"SD":i==1?tr("Obr","Pic"):"A");
        lv_obj_center(l);
        lv_obj_add_event_cb(b,storageAction,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(uintptr_t(i)));
        if(i==2)autoLabel=l;
    }
    update();
}

void navigate(App::NavigationAction action, App::CommandHandler handler, void* context) {
    if (dialog || gallery) return;
    if (action == App::NavigationAction::Confirm && handler) handler(App::Command::SstvToggle, context);
    if (action == App::NavigationAction::SstvTransmit && handler) handler(App::Command::SstvTransmit, context);
    if (action == App::NavigationAction::Up) Sstv::tune(1);
    if (action == App::NavigationAction::Down) Sstv::tune(-1);
    update();
}

void update() {
    if (!canvas) return;
    if (!attached) {
        if (auto* p = Sstv::prepareImage()) {
            lv_canvas_set_buffer(canvas, p, Sstv::Decoder::Width, Sstv::Decoder::Height, LV_IMG_CF_TRUE_COLOR);
            attached = true;
        }
    }
    const auto& s = Sstv::status();
    if (s.active) lv_obj_add_state(modeButton, LV_STATE_DISABLED);
    else lv_obj_clear_state(modeButton, LV_STATE_DISABLED);
    if (s.active || !Sstv::hasImage()) lv_obj_add_state(txButton, LV_STATE_DISABLED);
    else lv_obj_clear_state(txButton, LV_STATE_DISABLED);
    auto mode = (s.receiving || s.transmitting) ? s.mode : Sstv::selection();
    lv_label_set_text(modeLabel, mode == Sstv::Mode::Auto ? tr("Rezim: Auto","Mode: Auto") : Sstv::format(mode).name);
    char text[64];
    snprintf(text, sizeof(text), "%u.%06u MHz", unsigned(s.frequencyHz / 1000000),
             unsigned(s.frequencyHz % 1000000));
    lv_label_set_text(frequency, text);
    snprintf(text, sizeof(text), "-%g k", double(Sstv::tuningStep()) / 1000);
    lv_label_set_text(minusLabel, text);
    snprintf(text, sizeof(text), "+%g k", double(Sstv::tuningStep()) / 1000);
    lv_label_set_text(plusLabel, text);
    lv_label_set_text(toggleLabel, s.active ? "STOP" : "START");
    lv_label_set_text(autoLabel,Sstv::autoSave()?"A+":"A-");
    const char* state = s.active ? tr("Cekam na VIS", "Waiting for VIS") : tr("Pripraveno", "Ready");
    if (s.transmitting) {
        snprintf(text, sizeof(text), "TX Robot36 %d/240", s.rows);
        state = text;
    } else if (s.receiving) {
        snprintf(text, sizeof(text), "%s %d/%d", Sstv::format(s.mode).name, s.rows, Sstv::format(s.mode).height);
        state = text;
    } else if (s.error == Sstv::Error::Memory) state = tr("Chybi pamet", "Out of memory");
    else if (s.error == Sstv::Error::Busy) state = tr("Radio obsazeno", "Radio busy");
    else if (s.error == Sstv::Error::Radio) state = tr("Chyba radia", "Radio error");
    else if (s.error == Sstv::Error::Timer) state = tr("Chyba casovace", "Timer error");
    if (s.active && !s.receiving && !s.transmitting && mode != Sstv::Mode::Auto) state = tr("Cekam na sync","Waiting for sync");
    if (!s.receiving && !s.transmitting && s.error == Sstv::Error::None && *Sstv::storageMessage()) state=Sstv::storageMessage();
    lv_label_set_text(progress, state);
    snprintf(text, sizeof(text), "RX %u | %s %lu", s.frames, tr("ztr.", "lost"), (unsigned long)s.missing);
    lv_label_set_text(details, text);
    int top, bottom;
    if (attached && Sstv::takeDirtyRows(top, bottom)) {
        lv_area_t area;
        lv_obj_get_coords(canvas, &area);
        area.y2 = area.y1 + bottom;
        area.y1 += top;
        lv_obj_invalidate_area(canvas, &area);
    }
}
}
