#include <Arduino.h>
#ifdef SONDE_PROBE
#include "services/sonde_probe.h"
void setup(){Sonde::beginProbe();}
void loop(){Sonde::updateProbe();}
#else
#include "app/app_controller.h"

namespace {
App::AppController application;
}

void setup() {
    application.begin();
}

void loop() {
    application.update();
}
#endif
