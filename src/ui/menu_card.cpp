#include "ui/menu_card.h"
#include "menu_card_geometry.h"
namespace Ui::MenuCard {
namespace {
lv_obj_t* text(lv_obj_t* parent,const char* value,int x,int y,int w,int h,const lv_font_t* font,std::uint32_t color){
    auto* label=lv_label_create(parent);lv_obj_remove_style_all(label);
    lv_obj_set_style_pad_all(label,0,0);lv_obj_set_style_text_font(label,font,0);
    lv_obj_set_style_text_color(label,lv_color_hex(color),0);lv_obj_set_style_text_line_space(label,0,0);
    lv_label_set_long_mode(label,LV_LABEL_LONG_DOT);lv_obj_set_size(label,w,h);
    lv_obj_set_pos(label,x,y);lv_label_set_text(label,value);lv_obj_clear_flag(label,LV_OBJ_FLAG_CLICKABLE);
    return label;
}
}
void select(lv_obj_t* card,bool selected){
    // Never change padding, border width or geometry on selection.
    lv_obj_set_style_bg_color(card,lv_color_hex(selected?0x12475A:0x132235),0);
    lv_obj_set_style_border_color(card,lv_color_hex(selected?0x64D8DA:0x345368),0);
}
lv_obj_t* create(lv_obj_t* parent,int height,const char* title,const char* detail,MenuIcons::Icon icon,std::uint32_t accent){
    using namespace MenuGeometry;
    auto* card=lv_obj_create(parent);lv_obj_remove_style_all(card);lv_obj_set_size(card,Width,height);
    lv_obj_set_style_pad_all(card,0,0);lv_obj_set_style_border_width(card,Border,0);lv_obj_set_style_radius(card,10,0);
    lv_obj_set_style_bg_opa(card,LV_OPA_COVER,0);lv_obj_clear_flag(card,LV_OBJ_FLAG_SCROLLABLE);lv_obj_add_flag(card,LV_OBJ_FLAG_CLICKABLE);
    select(card,false);
    lv_obj_set_style_bg_color(card,lv_color_hex(0x1C5367),LV_STATE_PRESSED);
    lv_obj_set_style_border_color(card,lv_color_hex(0x64D8DA),LV_STATE_PRESSED);
    auto* image=lv_img_create(card);lv_img_set_src(image,MenuIcons::get(icon));lv_obj_set_pos(image,IconX,iconY(height));
    lv_obj_set_style_img_recolor(image,lv_color_hex(accent),0);lv_obj_set_style_img_recolor_opa(image,LV_OPA_COVER,0);lv_obj_clear_flag(image,LV_OBJ_FLAG_CLICKABLE);
    auto* divider=lv_obj_create(card);lv_obj_remove_style_all(divider);lv_obj_set_size(divider,1,height-12);lv_obj_set_pos(divider,45,4);lv_obj_set_style_bg_opa(divider,LV_OPA_COVER,0);lv_obj_set_style_bg_color(divider,lv_color_hex(0x345368),0);lv_obj_clear_flag(divider,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_SCROLLABLE);
    text(card,title,TextX,titleY(height),TextWidth,TitleHeight,&lv_font_montserrat_18,0xF4F7FF);
    text(card,detail,TextX,detailY(height),TextWidth,DetailHeight,&lv_font_montserrat_14,0xA6BCCB);
    text(card,LV_SYMBOL_RIGHT,ArrowX,(height-2*Border-18)/2,ArrowWidth,18,&lv_font_montserrat_14,0x64D8DA);
    return card;
}
}
