#pragma once
#include <cstdint>

namespace Sstv {
enum class Error { None, Busy, Memory, Radio, Timer };
struct Status {
    bool active = false;
    bool receiving = false;
    int rows = 0;
    unsigned frames = 0;
    uint32_t missing = 0;
    uint32_t frequencyHz = 433400000;
    Error error = Error::None;
};
const Status& status();
void tune(int direction);
void busy();
bool begin();
void stop();
void update();

// The UI and decoder both use the framebuffer on the Arduino loop task.
uint16_t* prepareImage();
void releaseImage();
bool takeDirtyRows(int& first, int& last);
}
