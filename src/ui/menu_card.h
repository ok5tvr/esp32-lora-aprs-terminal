#pragma once
#include <cstdint>
#include <lvgl.h>
#include "ui/icons/menu_icons.h"
namespace Ui::MenuCard {
lv_obj_t* create(lv_obj_t* parent, int height, const char* title, const char* detail, MenuIcons::Icon icon, std::uint32_t accent);
void select(lv_obj_t* card, bool selected);
}
