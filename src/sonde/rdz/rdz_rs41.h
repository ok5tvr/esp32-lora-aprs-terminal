#pragma once
#include <stdint.h>
#include "sonde/third_party/rs41.h"
namespace Sonde::Rdz {
bool init();
// Raw bytes after the 8-byte sync, exactly 312 or 510 bytes.
// Returns true only for two successful RS corrections and CRC-valid identity.
bool decode(const uint8_t* raw,int count,bool inverted,Rs41Result& result);
}
