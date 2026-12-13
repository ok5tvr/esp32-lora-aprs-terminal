#pragma once
#include <stdint.h>
#include "sonde/third_party/rs41.h"
namespace Sonde::Rdz {
bool init();
// Raw bytes after the 8-byte sync, exactly 312 or 510 bytes.
// With full ECC, accepts CRC-valid identity. With incomplete ECC, also requires a CRC-valid GPS fix.
bool decode(const uint8_t* raw,int count,bool inverted,Rs41Result& result);
}
