#pragma once

#include "app/app_types.h"

namespace Ui::PagingScreen {

void create();
void update();
bool back();
void navigate(App::NavigationAction action, App::CommandHandler handler, void* context);

}  // namespace Ui::PagingScreen
