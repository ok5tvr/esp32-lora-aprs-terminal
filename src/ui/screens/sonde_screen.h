#pragma once
#include "app/app_types.h"
#include "services/geo_utils.h"
#include "services/map_service.h"
namespace Ui { namespace SondeScreen {
void create(void (*handler)(App::Command,void*),void* context);void update(const Services::PositionReference& reference,const Services::MapService::ViewState& map);
void navigate(App::NavigationAction action,void (*handler)(App::Command,void*),void* context);
bool back();bool mapActive();
} }
