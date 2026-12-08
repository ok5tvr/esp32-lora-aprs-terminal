#pragma once
#include <lvgl.h>
#include "sonde_navigation.h"
namespace Ui {
// One dial per screen. Its draw event is owned by the LVGL object.
class CompassDial {
public:
    void create(lv_obj_t* parent,int x,int y,int size){
        size_=size;rotation_=0;arrow_=0;valid_=false;
        dial_=lv_obj_create(parent);lv_obj_remove_style_all(dial_);
        lv_obj_set_size(dial_,size,size);lv_obj_set_pos(dial_,x,y);
        lv_obj_clear_flag(dial_,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(dial_,draw,LV_EVENT_DRAW_MAIN_END,this);
        const char* names[]={"N","E","S","W"};
        for(int i=0;i<4;i++){
            marks_[i]=lv_label_create(dial_);
            lv_obj_set_style_text_font(marks_[i],&lv_font_montserrat_16,0);
            lv_obj_set_style_text_color(marks_[i],lv_color_hex(i==0?0xFF877D:0xF4F7FF),0);
            lv_obj_set_style_text_align(marks_[i],LV_TEXT_ALIGN_CENTER,0);
            lv_obj_set_width(marks_[i],24);lv_label_set_text(marks_[i],names[i]);
        }
        place();
    }
    void set(int rotation,int arrow,bool valid){
        if(!dial_||(rotation==rotation_&&arrow==arrow_&&valid==valid_))return;
        if(rotation!=rotation_){rotation_=rotation;place();}
        arrow_=arrow;valid_=valid;lv_obj_invalidate(dial_);
    }
private:
    lv_obj_t* dial_=nullptr;lv_obj_t* marks_[4]{};
    int size_=0,rotation_=0,arrow_=0;bool valid_=false;
    void place(){
        for(int i=0;i<4;i++){
            auto p=Sonde::Navigation::polar(i*90-rotation_,size_/2-24);
            lv_obj_set_pos(marks_[i],size_/2+p.x-12,size_/2+p.y-9);
        }
    }
    static void draw(lv_event_t* e){
        auto* self=static_cast<CompassDial*>(lv_event_get_user_data(e));
        auto* ctx=lv_event_get_draw_ctx(e);if(!self||!ctx)return;
        lv_area_t a;lv_obj_get_coords(lv_event_get_target(e),&a);
        const int c=self->size_/2,cx=a.x1+c,cy=a.y1+c;
        auto point=[&](double angle,double radius,double side=0){
            auto p=Sonde::Navigation::polar(angle,radius,side);
            return lv_point_t{lv_coord_t(cx+p.x),lv_coord_t(cy+p.y)};
        };
        auto circle=[&](int radius,uint32_t fill,uint32_t border){
            lv_draw_rect_dsc_t d;lv_draw_rect_dsc_init(&d);d.radius=LV_RADIUS_CIRCLE;
            d.bg_color=lv_color_hex(fill);d.bg_opa=LV_OPA_COVER;d.border_width=1;
            d.border_color=lv_color_hex(border);d.border_opa=LV_OPA_COVER;
            lv_area_t box{lv_coord_t(cx-radius),lv_coord_t(cy-radius),lv_coord_t(cx+radius-1),lv_coord_t(cy+radius-1)};
            lv_draw_rect(ctx,&d,&box);
        };
        circle(c-1,0x132235,0x345368);circle(c-13,0x0A111C,0x263B50);
        lv_draw_line_dsc_t l;lv_draw_line_dsc_init(&l);l.opa=LV_OPA_COVER;
        for(int i=0;i<360;i+=10){
            l.color=lv_color_hex(i==0?0xFF877D:i%30==0?0xA6BCCB:0x526B80);
            l.width=i%30==0?2:1;
            auto p=point(i-self->rotation_,c-4),q=point(i-self->rotation_,c-(i%30==0?13:9));
            lv_draw_line(ctx,&l,&p,&q);
        }
        lv_draw_rect_dsc_t t;lv_draw_rect_dsc_init(&t);t.bg_opa=LV_OPA_COVER;
        t.bg_color=lv_color_hex(0x64D8DA);
        lv_point_t marker[3]={{lv_coord_t(cx-5),lv_coord_t(cy-c+2)},{lv_coord_t(cx+5),lv_coord_t(cy-c+2)},{lv_coord_t(cx),lv_coord_t(cy-c+12)}};
        lv_draw_triangle(ctx,&t,marker);
        if(!self->valid_)return;
        auto tip=point(self->arrow_,c-38),left=point(self->arrow_,c*0.15,-c*0.12),right=point(self->arrow_,c*0.15,c*0.12),tail=point(self->arrow_,c*0.27);
        lv_point_t one[3]={tip,left,tail},two[3]={tip,tail,right};
        t.bg_color=lv_color_hex(0xF4F7FF);lv_draw_triangle(ctx,&t,one);
        t.bg_color=lv_color_hex(0x64D8DA);lv_draw_triangle(ctx,&t,two);
    }
};
}
