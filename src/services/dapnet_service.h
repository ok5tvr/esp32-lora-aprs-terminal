#pragma once

#include <cstdint>
#include "services/settings_service.h"

namespace Dapnet {

enum class Status {
    Idle, InvalidInput, Connecting, MissingWifi, WifiTimeout, ClockUnavailable,
    Sending, Accepted, Unauthorized, Rejected, NetworkError, NoMemory
};

bool submit(const char* login, const char* password, const char* recipient,
            const char* group, const char* message);
bool pending();
Status status();
int httpStatus();
void update(uint32_t now, const Services::SettingsService::ViewState& settings, int64_t utcEpoch);

}  // namespace Dapnet
