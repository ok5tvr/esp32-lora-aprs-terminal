#pragma once
#include "app/app_types.h"
namespace Ui::RfThScreen {
void create();void update();void navigate(App::NavigationAction action,App::CommandHandler handler,void* context);
}
