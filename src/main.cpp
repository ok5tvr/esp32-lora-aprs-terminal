#include <Arduino.h>
#ifdef SONDE_PROBE
#include "services/sonde_probe.h"
#include "board_pins.h"
#include <Wire.h>
void setup(){Serial.begin(115200);Wire.begin(BoardPins::I2C_SDA,BoardPins::I2C_SCL);Sonde::beginProbe();}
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
