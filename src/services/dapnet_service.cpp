#include "services/dapnet_service.h"

#include <Arduino.h>
#include <WiFi.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <sys/time.h>
#include "dapnet_call.h"

namespace Dapnet {
namespace {

constexpr uint32_t ConnectTimeoutMs = 20000;
constexpr uint32_t ClockTimeoutMs = 12000;
constexpr time_t EarliestValidTime = 1704067200;  // 2024-01-01 UTC
constexpr int Waiting = -2;
constexpr int TransportError = -1;

struct Request {
    char login[33];
    char password[65];
    char payload[PayloadCapacity];
};

Request request{};
std::atomic<int> response{Waiting};
Status current = Status::Idle;
int lastHttp = 0;
bool startedWifi = false;
bool startedClock = false;
bool connecting = false;
uint32_t startedAt = 0;
uint32_t clockAt = 0;

void lower(char* text) {
    for (; *text; ++text) {
        if (*text >= 'A' && *text <= 'Z') *text += 'a' - 'A';
    }
}

void send(void*) {
    esp_http_client_config_t config{};
    config.url = Endpoint;
    config.username = request.login;
    config.password = request.password;
    config.auth_type = HTTP_AUTH_TYPE_BASIC;
    config.method = HTTP_METHOD_POST;
    config.timeout_ms = 7000;
    config.disable_auto_redirect = true;
    config.max_authorization_retries = -1;
    config.crt_bundle_attach = esp_crt_bundle_attach;

    int result = TransportError;
    if (auto client = esp_http_client_init(&config)) {
        if (esp_http_client_set_header(client, "Content-Type", "application/json") == ESP_OK &&
            esp_http_client_set_post_field(client, request.payload, std::strlen(request.payload)) == ESP_OK &&
            esp_http_client_perform(client) == ESP_OK) {
            result = esp_http_client_get_status_code(client);
        }
        esp_http_client_cleanup(client);
    }
    response.store(result);
    vTaskDelete(nullptr);
}

void finish(Status next, bool keepStation) {
    if (startedWifi && !keepStation) WiFi.enableSTA(false);
    startedWifi = startedClock = connecting = false;
    request = {};
    current = next;
}

}  // namespace

bool pending() { return current == Status::Connecting || current == Status::Sending; }
Status status() { return current; }
int httpStatus() { return lastHttp; }

bool submit(const char* login, const char* password, const char* recipient,
            const char* group, const char* message) {
    if (pending()) return false;
    lastHttp = 0;
    if (!ascii(login, 32, true) || !ascii(password, 64) ||
        !ascii(recipient, 32, true) || !ascii(group, 32, true)) {
        current = Status::InvalidInput;
        return false;
    }
    char target[33], txGroup[33];
    std::strcpy(target, recipient);
    std::strcpy(txGroup, group);
    lower(target);
    lower(txGroup);
    if (!makePayload(target, txGroup, message, request.payload)) {
        current = Status::InvalidInput;
        return false;
    }
    std::strcpy(request.login, login);
    lower(request.login);
    std::strcpy(request.password, password);
    current = Status::Connecting;
    return true;
}

void update(uint32_t now, const Services::SettingsService::ViewState& settings, int64_t utcEpoch) {
    const bool keepStation = settings.igateEnabled;
    if (current == Status::Sending) {
        const int result = response.load();
        if (result == Waiting) return;
        lastHttp = std::max(0, result);
        if (result >= 200 && result < 300) finish(Status::Accepted, keepStation);
        else if (result == 401 || result == 403) finish(Status::Unauthorized, keepStation);
        else finish(result > 0 ? Status::Rejected : Status::NetworkError, keepStation);
        return;
    }
    if (current != Status::Connecting) return;
    if (!connecting) {
        connecting = true;
        startedAt = now;
        if (WiFi.status() != WL_CONNECTED) {
            if (!settings.wifiSsid[0]) {
                finish(Status::MissingWifi, keepStation);
                return;
            }
            // With APRS suspended the iGate service cannot initiate a new STA
            // connection. Preserve an existing STA and the OTA soft AP.
            const auto mode = WiFi.getMode();
            startedWifi = mode != WIFI_STA && mode != WIFI_AP_STA;
            WiFi.persistent(false);
            WiFi.begin(settings.wifiSsid, settings.wifiPassword);
        }
    }
    if (WiFi.status() != WL_CONNECTED) {
        if (now - startedAt >= ConnectTimeoutMs) finish(Status::WifiTimeout, keepStation);
        return;
    }
    if (time(nullptr) < EarliestValidTime && utcEpoch >= EarliestValidTime) {
        const timeval timeFromTerminal{static_cast<time_t>(utcEpoch), 0};
        settimeofday(&timeFromTerminal, nullptr);
    }
    if (time(nullptr) < EarliestValidTime) {
        if (!startedClock) {
            startedClock = true;
            clockAt = now;
            configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
        }
        if (now - clockAt >= ClockTimeoutMs) finish(Status::ClockUnavailable, keepStation);
        return;
    }
    response.store(Waiting);
    current = Status::Sending;
    if (xTaskCreate(send, "dapnet-https", 8192, nullptr, 1, nullptr) != pdPASS) {
        finish(Status::NoMemory, keepStation);
    }
}

}  // namespace Dapnet
