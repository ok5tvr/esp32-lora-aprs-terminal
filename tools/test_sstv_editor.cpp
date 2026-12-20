#include "services/sstv_station.h"
// Exercise the real LVGL editor with a memory-backed TX preview.
#include "ui/screens/sstv_editor.h"
#include "services/sstv_service.h"
#include "app/localization.h"
#include <lvgl.h>
#include <algorithm>
#include <iterator>
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" void* app_lvgl_malloc(size_t n) { return std::malloc(n); }
extern "C" void* app_lvgl_realloc(void* p, size_t n) { return std::realloc(p,n); }
extern "C" void app_lvgl_free(void* p) { std::free(p); }

namespace Sstv {
Status state;
uint16_t pixels[320*240], scratch[320*240];
bool busyEditing, edited, saved;
const Status& status() { return state; }
bool hasImage() { return true; }
bool hasEdits() { return edited; }
uint16_t* prepareImage() { return pixels; }
uint16_t* beginEdit() {
    assert(!busyEditing);
    busyEditing = true;
    return scratch;
}
void endEdit(bool apply) {
    assert(busyEditing);
    busyEditing = false;
    if (apply) {
        memcpy(pixels,scratch,sizeof(pixels));
        edited = true;
    }
}
bool saveImage() { assert(edited); return saved = true; }
void restoreOriginal() { memset(pixels,0,sizeof(pixels)); edited = false; }
}

static lv_obj_t* findButton(const char* name) {
    auto* panel = lv_obj_get_child(lv_scr_act(),-1);
    for (unsigned i=0; i<lv_obj_get_child_cnt(panel); ++i) {
        auto* b = lv_obj_get_child(panel,i);
        if (!lv_obj_check_type(b,&lv_btn_class) || !lv_obj_get_child_cnt(b)) continue;
        if (!strcmp(lv_label_get_text(lv_obj_get_child(b,0)),name)) return b;
    }
    assert(false);
    return nullptr;
}

int main() {
    namespace Editor = Ui::SstvEditor;
    lv_init();
    static lv_color_t buffer[320*10];
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t driver;
    lv_disp_draw_buf_init(&draw,buffer,nullptr,320*10);
    lv_disp_drv_init(&driver);
    driver.hor_res = 320;
    driver.ver_res = 480;
    driver.draw_buf = &draw;
    driver.flush_cb = [](lv_disp_drv_t* d,const lv_area_t*,lv_color_t*) { lv_disp_flush_ready(d); };
    lv_disp_drv_register(&driver);
    App::Localization::setLanguage(App::UiLanguage::English);
    auto tap = [](lv_obj_t* b) { lv_event_send(b,LV_EVENT_SHORT_CLICKED,nullptr); };
    Sstv::station.update("OK5TVR-15","JN79aa",1704112440);
    for (auto key : {"CQ","QSL","73"}) {
        Editor::open();
        auto* field = lv_obj_get_child(lv_obj_get_child(lv_scr_act(),-1),0);
        tap(findButton(key));
        const auto* caption = lv_textarea_get_text(field);
        assert(!strncmp(caption,key,strlen(key)));
        assert(strstr(caption,"DE OK5TVR JN79aa 12:34 UTC"));
        tap(findButton("Cancel"));
    }
    Editor::open();
    auto* field = lv_obj_get_child(lv_obj_get_child(lv_scr_act(),-1),0);
    for (auto key : {"CALL","GPS","UTC"}) tap(findButton(key));
    assert(!strcmp(lv_textarea_get_text(field),"OK5TVR JN79aa 12:34 UTC"));
    assert(Editor::back() && Editor::back());
    Sstv::station.update("OK5TVR-15","",0);
    Editor::open();
    field = lv_obj_get_child(lv_obj_get_child(lv_scr_act(),-1),0);
    assert(lv_obj_has_state(findButton("GPS"),LV_STATE_DISABLED));
    assert(lv_obj_has_state(findButton("UTC"),LV_STATE_DISABLED));
    Sstv::station.update("OK5TVR-15","JN79aa",1704112440);
    Editor::refreshShortcuts();
    assert(!lv_obj_has_state(findButton("GPS"),LV_STATE_DISABLED));
    Sstv::station.update("OK5TVR-15","",0);
    Editor::refreshShortcuts();
    tap(findButton("CQ"));
    assert(!strcmp(lv_textarea_get_text(field),"CQ SSTV DE OK5TVR"));
    tap(findButton("Cancel"));
    auto start = [] {
        Editor::open();
        assert(Editor::active() && lv_obj_has_state(findButton("Apply"),LV_STATE_DISABLED));
        auto* panel = lv_obj_get_child(lv_scr_act(),-1);
        lv_textarea_set_text(lv_obj_get_child(panel,0),"CQ OK5TVR");
        assert(Editor::back() && Editor::active()); // dismiss keyboard
    };
    Sstv::state.active = true;
    Editor::open();
    assert(!Editor::active());
    Sstv::state.active = false;
    start();
    auto whitePixels = [] { return std::count(std::begin(Sstv::scratch),std::end(Sstv::scratch),0xffff); };
    const auto normal = whitePixels();
    assert(normal > 0);
    tap(findButton("22 px"));
    assert(whitePixels() > normal);
    auto* panel = lv_obj_get_child(lv_scr_act(),-1);
    auto* input = lv_obj_get_child(panel,0);
    lv_textarea_set_text(input,"CQ 73");
    static uint16_t standard[320*240];
    for (auto size : {"28 px","30 px","36 px","42 px","14 px","18 px","22 px"}) {
        const auto regular = whitePixels();
        assert(regular > 0);
        memcpy(standard,Sstv::scratch,sizeof(standard));
        tap(findButton("Standard"));
        assert(whitePixels() > regular);
        tap(findButton("Bold"));
        assert(whitePixels() == regular);
        assert(memcmp(standard,Sstv::scratch,sizeof(standard)) != 0);
        tap(findButton("Italic"));
        assert(!memcmp(standard,Sstv::scratch,sizeof(standard)));
        tap(findButton(size));
    }
    const auto yellow = lv_color_hex(0xffe000).full;
    for (unsigned i=0; i<lv_obj_get_child_cnt(panel); ++i) {
        auto* b = lv_obj_get_child(panel,i);
        if (lv_obj_check_type(b,&lv_btn_class) && lv_obj_get_style_bg_color(b,0).full == yellow)
            tap(b);
    }
    assert(!whitePixels() && std::count(std::begin(Sstv::scratch),std::end(Sstv::scratch),yellow) > 0);
    tap(findButton("Cancel"));
    assert(!Sstv::edited && !Editor::active());
    start();
    tap(findButton("Apply"));
    assert(Sstv::edited && !Sstv::saved && !memcmp(Sstv::pixels,Sstv::scratch,sizeof(Sstv::pixels)));
    start();
    tap(findButton("Original"));
    assert(!Sstv::edited);
    start();
    tap(findButton("SD"));
    assert(Sstv::saved && !Sstv::busyEditing);
    puts("SSTV editor preview, size, colour, cancel, apply, restore and save passed");
}
