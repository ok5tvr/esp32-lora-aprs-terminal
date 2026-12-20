#include "services/sstv_station.h"
#include "ui/screens/sstv_editor.h"
#include "services/sstv_service.h"
#include "app/localization.h"
#include <lvgl.h>
#include <algorithm>
#include <cstring>

namespace Ui::SstvEditor {
namespace {
constexpr uint32_t colors[] = {0xffffff,0x000000,0xff3030,0xffe000,0x00ff60,0x00ffff,0x2860ff,0xff50ff};
constexpr uint32_t backgrounds[] = {0,0x000000,0x163568,0xffffff};
constexpr const char* sizes[] = {"14 px","18 px","22 px","28 px","30 px","36 px","42 px"};
const lv_font_t* const fonts[] = {&lv_font_montserrat_14,&lv_font_montserrat_18,
                                  &lv_font_montserrat_22,&lv_font_montserrat_28,
                                  &lv_font_montserrat_30,&lv_font_montserrat_36,&lv_font_montserrat_42};
constexpr int sizeCount = sizeof(fonts)/sizeof(fonts[0]);
static_assert(sizeCount == sizeof(sizes)/sizeof(sizes[0]));
enum Face { Standard, Bold, Italic };
Face face;
lv_obj_t *panel, *picture, *input, *keyboard, *hint, *sizeLabel, *faceLabel, *baseLabel;
lv_obj_t *shortcuts[6];
lv_obj_t *swatches[8], *applyButton, *saveButton;
uint16_t* draft;
int x, y, color, sizeIndex, background;
const char* tr(const char* cz,const char* en) { return App::Localization::text(cz,en); }

// Offset the background before drawing, then reverse the shift on the
// composite. Only the lettering slants, without allocating a second bitmap.
void slantRows(int top, int height, int lineHeight, bool reverse) {
    for (int row = 0; row < height; ++row) {
        const int offset = (lineHeight - 1 - row % lineHeight) / 5;
        auto* scan = draft + (top + row)*320;
        std::rotate(scan,scan + (reverse ? 320-offset : offset),scan + 320);
    }
}

void redraw() {
    if (background == 0) memcpy(draft,Sstv::prepareImage(),320*240*sizeof(*draft));
    else lv_canvas_fill_bg(picture,lv_color_hex(backgrounds[background]),LV_OPA_COVER);
    lv_obj_invalidate(picture);
    lv_label_set_text(baseLabel, background == 0 ? tr("Obraz","Image") :
                      background == 1 ? tr("Cerna","Black") :
                      background == 2 ? tr("Modra","Blue") : tr("Bila","White"));
    lv_label_set_text(sizeLabel, sizes[sizeIndex]);
    lv_label_set_text(faceLabel,face == Standard ? "Standard" :
                      face == Bold ? tr("Tucne","Bold") : tr("Kurziva","Italic"));
    for (int i=0;i<8;++i)
        lv_obj_set_style_outline_width(swatches[i], i == color ? 2 : 0,0);
    const char* text = lv_textarea_get_text(input);
    lv_point_t bounds{};
    const int lineHeight = fonts[sizeIndex]->line_height;
    const int weight = face == Bold ? std::max(1,lineHeight/16) : 0;
    const int slant = face == Italic ? (lineHeight-1)/5 : 0;
    const int width = 316 - slant - weight;
    lv_txt_get_size(&bounds,text,fonts[sizeIndex],weight,0,width,LV_TEXT_FLAG_NONE);
    const bool fits = bounds.y <= 236 && bounds.x <= width;
    const bool valid = fits && *text;
    for (auto* b : {applyButton,saveButton}) {
        if (valid) lv_obj_clear_state(b,LV_STATE_DISABLED);
        else lv_obj_add_state(b,LV_STATE_DISABLED);
    }
    lv_label_set_text(hint, !fits ? tr("Zkratte text","Shorten the text") :
                      !*text ? tr("Zadejte text","Enter text") :
                      tr("Klepnutim umistite text","Tap the picture to position text"));
    if (!valid) return;
    const int left = std::clamp(x,1,319-int(bounds.x)-slant-weight);
    const int top = std::clamp(y,1,239-int(bounds.y));
    lv_draw_label_dsc_t style;
    lv_draw_label_dsc_init(&style);
    style.font = fonts[sizeIndex];
    style.letter_space = weight;
    if (slant) slantRows(top,bounds.y,lineHeight,false);
    // Keep strokes visible over both bright and dark parts of the picture.
    style.color = color == 1 || color == 6 ? lv_color_white() : lv_color_black();
    for (int delta : {-1,1}) {
        lv_canvas_draw_text(picture,left + (delta < 0 ? -1 : weight+1),top,width,&style,text);
        for (int dx=0; dx<=weight; ++dx)
            lv_canvas_draw_text(picture,left+dx,top+delta,width,&style,text);
    }
    style.color = lv_color_hex(colors[color]);
    for (int dx=0; dx<=weight; ++dx)
        lv_canvas_draw_text(picture,left+dx,top,width,&style,text);
    if (slant) slantRows(top,bounds.y,lineHeight,true);
}

void place(lv_event_t*) {
    lv_point_t point;
    lv_indev_get_point(lv_indev_get_act(),&point);
    lv_area_t area;
    lv_obj_get_coords(picture,&area);
    x = point.x - area.x1;
    y = point.y - area.y1;
    redraw();
}
void change(lv_event_t* e) {
    const unsigned id = uintptr_t(lv_event_get_user_data(e));
    if (id < 8) color = id;
    else if (id == 8) sizeIndex = (sizeIndex+1)%sizeCount;
    else if (id == 11) face = Face((face+1)%3);
    else if (id == 9) {
        background = (background+1)%4;
        if (!background && !Sstv::hasImage()) background = 1;
    }
    redraw();
}
void updateAvailability() {
    const auto& data = Sstv::station;
    for (int i=0; i<6; ++i) {
        const bool available = i < 4 ? *data.call : i == 4 ? *data.locator : *data.utc;
        if (available) lv_obj_clear_state(shortcuts[i],LV_STATE_DISABLED);
        else lv_obj_add_state(shortcuts[i],LV_STATE_DISABLED);
    }
}
void type(lv_event_t*) {
    updateAvailability();
    for (auto* b : shortcuts) lv_obj_clear_flag(b,LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
}
void hideKeys(lv_event_t*) {
    for (auto* b : shortcuts) lv_obj_add_flag(b,LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(keyboard,LV_OBJ_FLAG_HIDDEN);
}
void insert(lv_event_t* e) {
    const auto id = uintptr_t(lv_event_get_user_data(e));
    const auto& data = Sstv::station;
    if (id < 3) {
        if (!*data.call) return;
        char text[65];
        data.caption(text,id);
        lv_textarea_set_text(input,text);
        hideKeys(nullptr);
        return;
    }
    const char* value = id == 3 ? data.call : id == 4 ? data.locator : data.utc;
    if (!*value) return;
    const auto* old = lv_textarea_get_text(input);
    const auto pos = _lv_txt_encoded_get_byte_id(old,lv_textarea_get_cursor_pos(input));
    char token[20];
    snprintf(token,sizeof(token),"%s%s%s",pos && old[pos-1]!=' ' ? " " : "",
             value,old[pos] && old[pos]!=' ' ? " " : "");
    if (strlen(old)+strlen(token) <= 64) lv_textarea_add_text(input,token);
}
void deleted(lv_event_t*) {
    panel = nullptr;
    if (draft) Sstv::endEdit(false);
    draft = nullptr;
}
void finish(lv_event_t* e) {
    const unsigned action = uintptr_t(lv_event_get_user_data(e));
    if (action == 1 || action == 2) {
        Sstv::endEdit(true);
        draft = nullptr;
        if (action == 2) Sstv::saveImage();
    } else if (action == 3) Sstv::restoreOriginal();
    lv_obj_del(panel);
}
lv_obj_t* button(int left,int top,int width,const char* title,lv_event_cb_t cb,unsigned id) {
    auto* b = lv_btn_create(panel);
    lv_obj_set_pos(b,left,top);
    lv_obj_set_size(b,width,36);
    lv_obj_set_style_pad_all(b,0,0);
    lv_obj_set_style_text_font(b,&lv_font_montserrat_14,0);
    lv_obj_add_event_cb(b,cb,LV_EVENT_SHORT_CLICKED,reinterpret_cast<void*>(uintptr_t(id)));
    if (title) {
        auto* l = lv_label_create(b);
        lv_label_set_text(l,title);
        lv_obj_center(l);
    }
    return b;
}
}

void refreshShortcuts() {
    if (panel && !lv_obj_has_flag(keyboard,LV_OBJ_FLAG_HIDDEN)) updateAvailability();
}
bool active() { return panel != nullptr; }
bool back() {
    if (!panel) return false;
    if (!lv_obj_has_flag(keyboard,LV_OBJ_FLAG_HIDDEN)) hideKeys(nullptr);
    else lv_obj_del(panel);
    return true;
}
void open() {
    if (panel || Sstv::status().active) return;
    draft = Sstv::beginEdit();
    if (!draft) return;
    x = 12;
    y = 12;
    background = Sstv::hasImage() ? 0 : 2;
    color = 0;
    sizeIndex = 2;
    face = Standard;
    panel = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel,320,412);
    lv_obj_set_style_bg_opa(panel,LV_OPA_COVER,0);
    lv_obj_set_style_bg_color(panel,lv_color_hex(0x101D31),0);
    lv_obj_clear_flag(panel,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(panel,deleted,LV_EVENT_DELETE,nullptr);
    input = lv_textarea_create(panel);
    lv_textarea_set_one_line(input,true);
    lv_obj_set_size(input,112,40);
    lv_obj_set_pos(input,4,3);
    lv_obj_set_style_pad_all(input,6,0);
    lv_textarea_set_max_length(input,64);
    lv_textarea_set_placeholder_text(input,"Text");
    sizeLabel = lv_obj_get_child(button(120,5,55,"",change,8),0);
    faceLabel = lv_obj_get_child(button(179,5,74,"",change,11),0);
    baseLabel = lv_obj_get_child(button(257,5,59,"",change,9),0);
    for (int i=0;i<8;++i) {
        auto* b = swatches[i] = button(6+39*i,49,32,nullptr,change,i);
        lv_obj_set_size(b,32,31);
        lv_obj_set_style_bg_color(b,lv_color_hex(colors[i]),0);
        lv_obj_set_style_outline_color(b,lv_color_hex(0xffad33),0);
        lv_obj_set_style_outline_pad(b,2,0);
    }
    picture = lv_canvas_create(panel);
    lv_obj_set_pos(picture,0,86);
    lv_canvas_set_buffer(picture,draft,320,240,LV_IMG_CF_TRUE_COLOR);
    lv_obj_add_flag(picture,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(picture,place,LV_EVENT_SHORT_CLICKED,nullptr);
    hint = lv_label_create(panel);
    lv_obj_set_pos(hint,6,337);
    lv_obj_set_style_text_font(hint,&lv_font_montserrat_14,0);
    button(4,369,75,tr("Zrusit","Cancel"),finish,0);
    auto* restore = button(83,369,85,tr("Puvodni","Original"),finish,3);
    if (!Sstv::hasEdits()) lv_obj_add_state(restore,LV_STATE_DISABLED);
    saveButton = button(172,369,66,"SD",finish,2);
    applyButton = button(242,369,74,tr("Pouzit","Apply"),finish,1);
    const char* names[] = {"CQ","QSL","73","CALL","GPS","UTC"};
    for (int i=0; i<6; ++i) {
        shortcuts[i] = button(3+i*53,92,49,names[i],insert,i);
        lv_obj_set_style_bg_color(shortcuts[i],lv_color_hex(i < 3 ? 0x156B79 : 0x33589B),0);
    }
    keyboard = lv_keyboard_create(panel);
    lv_obj_set_size(keyboard,320,275);
    lv_obj_align(keyboard,LV_ALIGN_BOTTOM_MID,0,0);
    lv_keyboard_set_mode(keyboard,LV_KEYBOARD_MODE_TEXT_UPPER);
    lv_keyboard_set_textarea(keyboard,input);
    lv_obj_add_event_cb(keyboard,hideKeys,LV_EVENT_READY,nullptr);
    lv_obj_add_event_cb(keyboard,hideKeys,LV_EVENT_CANCEL,nullptr);
    lv_obj_add_event_cb(input,hideKeys,LV_EVENT_READY,nullptr);
    lv_obj_add_event_cb(input,type,LV_EVENT_CLICKED,nullptr);
    lv_obj_add_event_cb(input,change,LV_EVENT_VALUE_CHANGED,reinterpret_cast<void*>(10));
    type(nullptr);
    redraw();
}
}
