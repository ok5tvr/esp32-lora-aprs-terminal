#include "services/pocsag_service.h"

#include <Arduino.h>
#include <cstring>
#include <soc/gpio_reg.h>
#include <soc/soc.h>
#include <esp_timer.h>
#include <freertos/queue.h>
#include "board_pins.h"
#include "drivers/shared_radio.h"

namespace Pocsag {
namespace {

namespace Radio = Drivers::SharedRadio;
static_assert(BoardPins::LORA_DIO2 == 32, "DATA uses GPIO32 input register");
struct Edge { uint32_t at; bool level; };
QueueHandle_t edges = nullptr;
portMUX_TYPE captureMutex = portMUX_INITIALIZER_UNLOCKED;
bool captureEnabled = false;
uint32_t droppedEdges = 0;
State view;
uint32_t lastPageAt = 0;

void IRAM_ATTR capture() {
    BaseType_t wake = pdFALSE;
    portENTER_CRITICAL_ISR(&captureMutex);
    if (captureEnabled) {
        const Edge edge{static_cast<uint32_t>(esp_timer_get_time()),
                        (REG_READ(GPIO_IN1_REG) & 1U) != 0};
        if (xQueueSendFromISR(edges, &edge, &wake) != pdTRUE) ++droppedEdges;
    }
    portEXIT_CRITICAL_ISR(&captureMutex);
    if (wake) portYIELD_FROM_ISR();
}

void remember(const Page& page) {
    if (view.filterEnabled && page.ric != view.filterRic) return;
    const uint32_t now = millis();
    if (view.count && now - lastPageAt < 2000U && page.ric == view.pages[0].ric &&
        page.function == view.pages[0].function && std::strcmp(page.text, view.pages[0].text) == 0) return;

    if (view.count < HistorySize) ++view.count;
    for (unsigned i = view.count - 1; i > 0; --i) view.pages[i] = view.pages[i - 1];
    view.pages[0] = page;
    lastPageAt = now;
    ++view.revision;
}

EdgeDecoder decoder(remember);

}  // namespace

const State& state() { return view; }
void busy() { view.error = Error::RadioBusy; ++view.revision; }

bool begin() {
    if (view.active) return true;
    ++view.revision;
    view.error = Error::RadioInit;
    if (!Radio::beginFsk(FrequencyMHz, false)) return false;

    auto& chip = Radio::chip();
    if (chip.setBitRate(1.2f) != RADIOLIB_ERR_NONE ||
        chip.setFrequencyDeviation(4.5f) != RADIOLIB_ERR_NONE ||
        chip.setRxBandwidth(20.8f) != RADIOLIB_ERR_NONE ||
        chip.receiveDirect() != RADIOLIB_ERR_NONE ||
        chip.standby() != RADIOLIB_ERR_NONE) {
        Radio::close();
        return false;
    }

    // Continuous FSK, DATA on DIO2, recovered NRZ with no sync/preamble gate.
    Radio::write(0x14, Radio::read(0x14) | 0x20);
    Radio::write(0x1F, Radio::read(0x1F) & 0x7F);
    Radio::write(0x27, Radio::read(0x27) & 0xEF);
    if (chip.receiveDirect() != RADIOLIB_ERR_NONE ||
        (Radio::read(0x31) & 0x40) || (Radio::read(0x40) & 0x0C)) {
        Radio::close();
        return false;
    }
    edges = xQueueCreate(768, sizeof(Edge));
    if (!edges) {
        view.error = Error::CaptureInit;
        Radio::close();
        return false;
    }
    decoder.reset();
    droppedEdges = view.drops = 0;
    view.stats = {};
    view.error = Error::None;
    view.active = true;
    portENTER_CRITICAL(&captureMutex);
    captureEnabled = true;
    portEXIT_CRITICAL(&captureMutex);
    attachInterrupt(BoardPins::LORA_DIO2, capture, CHANGE);
    Radio::diagnostics("POCSAG FSK DATA DIO2");
    return true;
}

void stop() {
    if (!view.active) return;
    portENTER_CRITICAL(&captureMutex);
    captureEnabled = false;
    portEXIT_CRITICAL(&captureMutex);
    detachInterrupt(BoardPins::LORA_DIO2);
    vQueueDelete(edges);
    edges = nullptr;
    Radio::close();
    view.active = false;
    ++view.revision;
}

void update() {
    if (!view.active) return;
    // Snapshot the clock first so an edge received during this pass can
    // never turn a negative idle interval into a large unsigned duration.
    const uint32_t now = static_cast<uint32_t>(esp_timer_get_time());
    portENTER_CRITICAL(&captureMutex);
    const uint32_t drops = droppedEdges;
    portEXIT_CRITICAL(&captureMutex);
    if (drops != view.drops) {
        view.drops = drops;
        xQueueReset(edges);
        decoder.reset();
        ++view.revision;
        return;
    }
    Edge edge{};
    unsigned drained = 0;
    while (drained < 768 && xQueueReceive(edges, &edge, 0) == pdTRUE) {
        decoder.edge(edge.at, edge.level);
        ++drained;
    }
    if (!drained) decoder.idle(now);
    view.stats = decoder.stats();
}

void setFilter(bool enabled, uint32_t ric) {
    if (view.filterEnabled == enabled && view.filterRic == ric) return;
    view.filterEnabled = enabled;
    view.filterRic = ric;
    view.count = 0;
    ++view.revision;
}

}  // namespace Pocsag
