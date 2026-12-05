#pragma once
#include <lvgl.h>
namespace Ui::MenuIcons {
enum class Icon : unsigned {Radio,Balloon,Thermometer,Stations,Message,Weather,Map,Tracker,Beacon,Trail,Gateway,Gps,Astronomy,Diagnostics,Power,Settings,Scan,History};
const lv_img_dsc_t* get(Icon icon);
}
