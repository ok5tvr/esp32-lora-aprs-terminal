#pragma once
#include "app/app_types.h"

namespace Ui::SstvScreen {
void create();
void update();
void navigate(App::NavigationAction action, App::CommandHandler handler, void* context);
}
