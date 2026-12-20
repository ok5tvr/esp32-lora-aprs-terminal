#pragma once
#include <cstdint>
#include "services/robot36.h"

namespace Sstv {
enum class Error { None, Busy, Memory, Radio, Timer };
struct Status {
    Mode mode = Mode::Auto;
    bool active = false;
    bool transmitting = false;
    bool receiving = false;
    int rows = 0;
    unsigned frames = 0;
    uint32_t missing = 0;
    uint32_t frequencyHz = 433400000;
    Error error = Error::None;
};
const Status& status();
Mode selection();
void selectMode(Mode mode);
void tune(int direction);
void loadSettings();
bool saveImage();
// The editor draws into a separate 320x240 RGB565 buffer.
uint16_t* beginEdit();
void endEdit(bool apply);
bool hasEdits();
void restoreOriginal();
bool loadImage(const char* path);
bool hasImage();
bool loadPattern(unsigned index);
bool autoSave();
void setAutoSave(bool enabled);
const char* storageMessage();
bool setFrequency(uint32_t hz);
uint32_t tuningStep();
bool setTuningStep(uint32_t hz);
void busy();
bool begin();
bool transmit();
void stop();
void update();

// The UI and decoder both use the framebuffer on the Arduino loop task.
uint16_t* prepareImage();
void releaseImage();
bool takeDirtyRows(int& first, int& last);
}
