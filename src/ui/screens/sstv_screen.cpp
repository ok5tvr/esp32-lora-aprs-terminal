#include "ui/screens/sstv_screen.h"
#include "app/localization.h"
#include "services/sstv_service.h"
#include "services/robot36.h"
#include "ui/ui_components.h"
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace Ui::SstvScreen {
namespace {
lv_obj_t *canvas, *frequency, *progress, *details, *toggleLabel;
bool attached;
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
void openDialog(lv_event_t*) {
    if (dialog || Sstv::status().active) return;
    dialog = lv_obj_create(lv_scr_act());
    lv_obj_set_size(dialog, 320, 340);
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
    lv_label_set_text(hint, "MHz");
    auto* kb = lv_keyboard_create(dialog);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_NUMBER);
    lv_keyboard_set_textarea(kb, entry);
    lv_obj_set_size(kb, 280, 145);
    lv_obj_set_pos(kb, 0, 112);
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
void removed(lv_event_t*) {
    Sstv::releaseImage();
    canvas = nullptr;
    attached = false;
    dialog = entry = stepSelect = hint = nullptr;
}
}
void create() {
    resetScreen();
    Sstv::loadSettings();
    createHeader("SSTV Robot36");
    frequency = label(12, 57, &lv_font_montserrat_16);
    lv_obj_add_flag(frequency, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(frequency, openDialog, LV_EVENT_SHORT_CLICKED, nullptr);
    canvas = lv_canvas_create(lv_scr_act());
    lv_obj_set_pos(canvas, 0, 83);
    lv_obj_add_event_cb(canvas, removed, LV_EVENT_DELETE, nullptr);
    attached = false;
    progress = label(10, 331, &lv_font_montserrat_14);
    details = label(177, 331, &lv_font_montserrat_14);
    minusLabel = button(8, 84, "-12.5 k", App::NavigationAction::Down);
    toggleLabel = button(100, 120, "START", App::NavigationAction::Confirm);
    plusLabel = button(228, 84, "+12.5 k", App::NavigationAction::Up);
    update();
}

void navigate(App::NavigationAction action, App::CommandHandler handler, void* context) {
    if (dialog) { if (action == App::NavigationAction::Confirm) return; return; }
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
    snprintf(text, sizeof(text), "-%g k", double(Sstv::tuningStep()) / 1000);
    lv_label_set_text(minusLabel, text);
    snprintf(text, sizeof(text), "+%g k", double(Sstv::tuningStep()) / 1000);
    lv_label_set_text(plusLabel, text);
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
