#pragma once
#include "compass_core.h"
namespace Services::MagCompass {
struct View {
    bool present=false,sampleValid=false,headingValid=false,calibrating=false,storageError=false,txPaused=false;
    Compass::Raw raw{};
    Compass::Config config{};
    double heading=0,magnetic=0,relativeField=0;
    uint32_t samples=0,lastSampleAt=0,revision=0;
};
const View& view();
void update(uint32_t now,bool wanted,bool transmitting);
bool usable(uint32_t now);
bool startCalibration();
bool finishCalibration();
void cancelCalibration();
void adjustOffset(int tenths);
void adjustDeclination(int tenths);
void reverseDirection();
bool saveSettings();
}
