#include "ui/screens/sstv_screen.h"
#include "app/localization.h"
#include "services/sstv_service.h"
#include "services/robot36.h"
#include "ui/ui_components.h"
#include <cstdio>

namespace Ui::SstvScreen {
namespace {
lv_obj_t *canvas, *frequency, *progress, *details, *toggleLabel;
bool attached;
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
    lv_obj_set_style_bg_color(b, lv_color_hex(0x156B79), 0);
    lv_obj_add_event_cb(b, clicked, LV_EVENT_SHORT_CLICKED, reinterpret_cast<void*>(uintptr_t(action)));
    auto* l = lv_label_create(b);
    lv_label_set_text(l, name);
    lv_obj_center(l);
    return l;
}
void removed(lv_event_t*) {
    Sstv::releaseImage();
    canvas = nullptr;
    attached = false;
}
}
void create() {
    resetScreen();
    createHeader("SSTV Robot36");
    frequency = label(12, 57, &lv_font_montserrat_16);
    canvas = lv_canvas_create(lv_scr_act());
    lv_obj_set_pos(canvas, 0, 83);
    lv_obj_add_event_cb(canvas, removed, LV_EVENT_DELETE, nullptr);
    attached = false;
    progress = label(10, 331, &lv_font_montserrat_14);
    details = label(177, 331, &lv_font_montserrat_14);
    button(8, 84, "-12.5 k", App::NavigationAction::Down);
    toggleLabel = button(100, 120, "START", App::NavigationAction::Confirm);
    button(228, 84, "+12.5 k", App::NavigationAction::Up);
    update();
}

void navigate(App::NavigationAction action, App::CommandHandler handler, void* context) {
    if (action == App::NavigationAction::Confirm && handler) handler(App::Command::SstvToggle, context);
    if (action == App::NavigationAction::Up) Sstv::tune(1);
    if (action == App::NavigationAction::Down) Sstv::tune(-1);
    update();
}

void update() {
    if (!canvas) return;
    if (!attached) {
        if (auto* p = Sstv::prepareImage()) {
            lv_canvas_set_buffer(canvas, p, Sstv::Robot36::Width, Sstv::Robot36::Height, LV_IMG_CF_TRUE_COLOR);
            attached = true;
        }
    }
    const auto& s = Sstv::status();
    char text[64];
    snprintf(text, sizeof(text), "%u.%04u MHz   FM", unsigned(s.frequencyHz / 1000000),
             unsigned(s.frequencyHz % 1000000 / 100));
    lv_label_set_text(frequency, text);
    lv_label_set_text(toggleLabel, s.active ? "STOP" : "START");
    const char* state = s.active ? tr("Cekam na VIS", "Waiting for VIS") : tr("Pripraveno", "Ready");
    if (s.receiving) {
        snprintf(text, sizeof(text), "Robot36 %d/240", s.rows);
        state = text;
    } else if (s.error == Sstv::Error::Memory) state = tr("Chybi pamet", "Out of memory");
    else if (s.error == Sstv::Error::Busy) state = tr("Radio obsazeno", "Radio busy");
    else if (s.error == Sstv::Error::Radio) state = tr("Chyba radia", "Radio error");
    else if (s.error == Sstv::Error::Timer) state = tr("Chyba casovace", "Timer error");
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
