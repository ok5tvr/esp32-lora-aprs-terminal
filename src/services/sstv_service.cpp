#include "services/sstv_station.h"
#include "services/sstv_patterns.h"
#include "services/robot36_tx.h"
#include "board_pins.h"
#include <Arduino.h>
#include <algorithm>
#include "services/sstv_bmp.h"
#include "app/localization.h"
#include "services/sstv_service.h"
#include "services/robot36.h"
#include "drivers/shared_radio.h"
#include <atomic>
#include <Preferences.h>
#include <SD.h>
#include <ctime>
#include <cstdio>
#include "drivers/sd_card_driver.h"
#include <cstring>
#include <new>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace Sstv {
namespace {
namespace R = Drivers::SharedRadio;
constexpr unsigned Capacity = 8192; // 1.31 seconds between app loop iterations
constexpr int PeriodUs = 1000000 / Decoder::Rate;
struct Sample { uint32_t tick; int16_t value; };
Sample* ring = nullptr;
std::atomic<unsigned> head{0}, tail{0};
SemaphoreHandle_t gate = nullptr;
esp_timer_handle_t timer = nullptr;
bool sampling = false; // protected by gate, also during radio shutdown
int64_t startUs = 0;
uint32_t lastTick = 0, lastReadTick = 0;
int16_t lastValue = 0;
Status view;
Mode selected = Mode::Auto;
Mode imageMode = Mode::Auto;
int imageWidth = 320, imageHeight = 240;
char imageInfo[24];
uint16_t* original = nullptr;
using App::Localization::text;
uint32_t stepHz = 12500;
bool settingsLoaded = false;
bool automaticSave = true;
bool completeImage = false;
bool edited = false;
uint16_t* draft = nullptr;
constexpr size_t CanvasBytes = 320*240*sizeof(uint16_t);
uint32_t imageFrequency = 433400000;
const char* storageState = "";
void persist() {
    Preferences p;
    if (p.begin("sstv", false)) {
        p.putUChar("mode", unsigned(selected));
        p.putUInt("freq", view.frequencyHz);
        p.putUInt("step", stepHz);
        p.putBool("autosave", automaticSave);
        p.end();
    }
}
Decoder* decoder = nullptr;
uint16_t* pixels = nullptr;
int firstDirty = Decoder::Height, lastDirty = -1;

void preview(int first, int end) {
    const int width = std::min(320, imageWidth * 240 / imageHeight);
    const int height = std::min(240, imageHeight * 320 / imageWidth);
    for (int y = 0; y < height; ++y) {
        const int source = (2*y+1) * imageHeight / (2*height);
        if (source < first || source >= end) continue;
        const int target = y + (240-height)/2;
        auto* dst = pixels + target*320 + (320-width)/2;
        auto* src = original + source*imageWidth;
        if (width == imageWidth) memcpy(dst, src, width * sizeof(*dst));
        else for (int x = 0; x < width; ++x) dst[x] = src[(2*x+1)*imageWidth/(2*width)];
        if (target < firstDirty) firstDirty = target;
        if (target > lastDirty) lastDirty = target;
    }
}

void render(int row, const uint16_t* pair, void*) {
    if (!pixels) return;
    if (row == 0) {
        completeImage = false;
        edited = false;
        imageFrequency = view.frequencyHz;
        imageMode = decoder->mode();
        imageWidth = format(imageMode).width;
        imageHeight = format(imageMode).height;
        heap_caps_free(original);
        original = static_cast<uint16_t*>(heap_caps_malloc(imageWidth*imageHeight*2,
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!original) { view.error = Error::Memory; return; }
        storageState = "";
        memset(pixels, 0, 320*240*2);
        firstDirty = 0;
        lastDirty = 239;
    }
    if (!original) return;
    memcpy(original + row*imageWidth, pair, 2*imageWidth*sizeof(*pixels));
    preview(row, row + 2);
}

uint16_t* snapshot = nullptr;
unsigned phase = 0, previousUs = 0;

// Continuous FSK samples the DIO2 data pin. A square wave switches between
// the two deviations. Use elapsed time to avoid accumulating timer jitter.
void modulate(void*) {
    if (xSemaphoreTake(gate, 0) != pdTRUE) return;
    if (sampling && snapshot) {
        const auto us = esp_timer_get_time() - startUs;
        if (us >= Tx::EndUs) {
            sampling = false;
            digitalWrite(BoardPins::LORA_DIO2, LOW);
            // End the RF carrier even if the UI task is late. The gate
            // excludes stop()/SPI teardown until this transaction finishes.
            R::write(0x01, (R::read(0x01) & 0xF8) | 0x01); // RegOpMode standby
        } else {
            phase = (phase + Tx::tone(snapshot, us) * (unsigned(us)-previousUs)) % 1000000;
            previousUs = us;
            digitalWrite(BoardPins::LORA_DIO2, phase >= 500000);
        }
    }
    xSemaphoreGive(gate);
}

void capture(void*) {
    // ESP_TIMER_TASK context. Never touch LVGL, allocate, or do DSP here.
    if (xSemaphoreTake(gate, 0) != pdTRUE) return;
    if (sampling) {
        uint32_t tick = static_cast<uint32_t>((esp_timer_get_time() - startUs + PeriodUs/2) / PeriodUs);
        const unsigned write = head.load(std::memory_order_relaxed);
        if (tick != lastTick && write - tail.load(std::memory_order_acquire) < Capacity) {
            ring[write % Capacity] = {tick, R::readFei()};
            head.store(write + 1, std::memory_order_release);
            lastTick = tick;
        }
    }
    xSemaphoreGive(gate);
}
}

const Status& status() { return view; }
void loadSettings() {
    if (settingsLoaded) return;
    settingsLoaded = true;
    Preferences p;
    if (!p.begin("sstv", true)) return;
    uint32_t f = p.getUInt("freq", 433400000);
    uint32_t s = p.getUInt("step", 12500);
    unsigned mode = p.getUChar("mode", 0);
    if (mode <= unsigned(LastMode)) selected = Mode(mode);
    automaticSave = p.getBool("autosave", true);
    p.end();
    if (f >= 430000000 && f <= 440000000) view.frequencyHz = f;
    if (s == 1000 || s == 5000 || s == 12500 || s == 25000) stepHz = s;
}
Mode selection() { loadSettings(); return selected; }
void selectMode(Mode mode) {
    loadSettings();
    if (view.active || mode > LastMode || mode == selected) return;
    selected = mode;
    persist();
}
uint32_t tuningStep() { loadSettings(); return stepHz; }
bool setFrequency(uint32_t hz) {
    loadSettings();
    if (view.active || hz < 430000000 || hz > 440000000) return false;
    if (view.frequencyHz != hz) { view.frequencyHz = hz; persist(); }
    return true;
}
bool setTuningStep(uint32_t hz) {
    loadSettings();
    if (view.active || (hz != 1000 && hz != 5000 && hz != 12500 && hz != 25000)) return false;
    if (stepHz != hz) { stepHz = hz; persist(); }
    return true;
}
void tune(int direction) {
    loadSettings();
    const int64_t next = int64_t(view.frequencyHz) + int64_t(direction) * stepHz;
    if (next >= 430000000 && next <= 440000000) setFrequency(uint32_t(next));
}
bool hasImage() { return (completeImage || edited) && pixels; }
bool hasEdits() { return edited; }
uint16_t* beginEdit() {
    if (view.active || draft || !prepareImage()) return nullptr;
    draft = static_cast<uint16_t*>(heap_caps_malloc(CanvasBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!draft) view.error = Error::Memory;
    return draft;
}
void endEdit(bool apply) {
    if (apply && draft && pixels && !view.active) {
        memcpy(pixels,draft,CanvasBytes);
        firstDirty = 0;
        lastDirty = 239;
        edited = true;
        view.error = Error::None;
        storageState = text("Upraveno 320x240","Edited 320x240");
    }
    heap_caps_free(draft);
    draft = nullptr;
}
void restoreOriginal() {
    if (view.active || !edited || !pixels) return;
    memset(pixels,0,CanvasBytes);
    if (completeImage && original) preview(0,imageHeight);
    edited = false;
    firstDirty = 0;
    lastDirty = 239;
    storageState = "";
}
bool loadPattern(unsigned index) {
    if (index >= Patterns::Count || view.active || !prepareImage()) return false;
    auto* buffer = static_cast<uint16_t*>(heap_caps_realloc(original, 320*240*2,
                                          MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!buffer) { view.error = Error::Memory; return false; }
    original = buffer;
    imageWidth = 320;
    imageHeight = 240;
    imageMode = Mode::Auto;
    imageFrequency = view.frequencyHz;
    for (int y=0; y<240; ++y)
        for (int x=0; x<320; ++x)
            original[y*320+x] = Patterns::pixel(Patterns::Id(index), x, y);
    preview(0,240);
    completeImage = true;
    edited = false;
    view.error = Error::None;
    storageState = "Test 320x240";
    return true;
}
bool autoSave() { loadSettings(); return automaticSave; }
void setAutoSave(bool enabled) { loadSettings(); automaticSave = enabled; persist(); }
const char* storageMessage() { return storageState; }
bool saveImage() {
    if (!hasImage() || !Drivers::SdCard::status().mounted) {
        storageState = text("Chybi SD/obraz","SD/image unavailable"); return false;
    }
    SD.mkdir("/SSTV"); SD.mkdir("/SSTV/RX"); SD.mkdir("/SSTV/TX");
    char path[96], stamp[32];
    time_t now = station.epoch ? time_t(station.epoch) : time(nullptr);
    struct tm tm{};
    if (now > 1700000000 && gmtime_r(&now, &tm))
        strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm);
    else snprintf(stamp, sizeof(stamp), "boot_%lu", (unsigned long)(esp_timer_get_time()/1000000));
    unsigned n = 0;
    do {
        snprintf(path, sizeof(path), "/SSTV/%s/%s_%lu_%s_%u.bmp", edited ? "TX" : "RX", stamp,
                 (unsigned long)(edited ? view.frequencyHz : imageFrequency),
                 edited ? "Text" : imageMode == Mode::Auto ? "BMP" : format(imageMode).name, n++);
    } while (SD.exists(path) && n < 1000);
    if (SD.exists(path)) { storageState = text("Shoda nazvu SD","SD name collision"); return false; }
    File f = SD.open(path, FILE_WRITE);
    if (!f) { storageState = text("Chyba otevreni SD","SD open failed"); return false; }
    bool ok = edited ? Bmp::write(f,pixels,240,320)
                     : Bmp::write(f,original,imageHeight,imageWidth);
    f.close();
    if (!ok) SD.remove(path);
    storageState=ok?"SD OK":text("Chyba zapisu SD","SD write failed");
    return ok;
}
bool loadImage(const char* path) {
    if (view.active || !Drivers::SdCard::status().mounted || !prepareImage()) return false;
    File f=SD.open(path, FILE_READ);
    int W = 0;
    const int H = Bmp::readHeight(f, &W);
    if (!H) return false;
    auto* temp=static_cast<uint16_t*>(heap_caps_malloc(W*H*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!temp && original) {
        // Two PD290 frames plus the canvas exceed the board's 2 MiB.
        // Reuse the old buffer after validating the new file header.
        temp = static_cast<uint16_t*>(heap_caps_realloc(original, W*H*2,
                                      MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (temp) {
            original = nullptr;
            completeImage = false;
        }
    }
    if (!temp) return false;
    bool ok = Bmp::readPixels(f, temp, H, W);
    if (ok) {
        heap_caps_free(original);
        original = temp;
        temp = nullptr;
        imageWidth = W;
        imageHeight = H;
        imageMode = Mode::Auto;
        imageFrequency = view.frequencyHz;
        const char* base = strrchr(path, '/');
        unsigned long hz;
        int offset = 0;
        if (base && sscanf(base+1, "%*[^_]_%*[^_]_%lu_%n", &hz, &offset) == 1 && offset) {
            if (hz >= 430000000 && hz <= 440000000) imageFrequency = hz;
            const char* tag = base+1+offset;
            if (!strncmp(tag,"R36_",4)) imageMode = Mode::R36;
            for (unsigned i=1; i<=unsigned(LastMode); ++i) {
                const auto& spec = format(Mode(i));
                if (spec.height == H && !strncmp(tag,spec.name,strlen(spec.name))) imageMode = Mode(i);
            }
        }
        memset(pixels,0,320*240*2);
        preview(0,H);
        completeImage=true;
        edited = false;
        view.error = Error::None;
        snprintf(imageInfo,sizeof(imageInfo),"BMP %dx%d",W,H);
        storageState = imageInfo;
        firstDirty = 0;
        lastDirty = 239;
    }
    heap_caps_free(temp);
    return ok;
}
void busy() { view.error = Error::Busy; }
uint16_t* prepareImage() {
    if (!pixels) pixels = static_cast<uint16_t*>(heap_caps_calloc(320 * 240,
                                        sizeof(*pixels), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!pixels) view.error = Error::Memory;
    return pixels;
}
void releaseImage() {
    completeImage = edited = false;
    storageState = "";
    heap_caps_free(original);
    original = nullptr;
    heap_caps_free(pixels);
    pixels = nullptr;
    firstDirty = Decoder::Height;
    lastDirty = -1;
}
bool takeDirtyRows(int& first, int& last) {
    first = firstDirty;
    last = lastDirty;
    firstDirty = Decoder::Height;
    lastDirty = -1;
    return first <= last;
}

bool transmit() {
    if (view.active || !hasImage()) return false;
    if (!gate) gate = xSemaphoreCreateMutex();
    snapshot = static_cast<uint16_t*>(heap_caps_malloc(320*240*2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!gate || !snapshot) { view.error = Error::Memory; stop(); return false; }
    memcpy(snapshot, pixels, 320*240*2);
    storageState = "";
    view.error = Error::Radio;
    if (!R::beginFsk(float(view.frequencyHz)/1e6f, false) ||
        R::chip().setOutputPower(2) != RADIOLIB_ERR_NONE ||
        R::chip().setBitRate(50.f) != RADIOLIB_ERR_NONE) {
        stop();
        return false;
    }
    esp_timer_create_args_t args{};
    args.callback = modulate;
    args.name = "sstv-tx";
    args.skip_unhandled_events = true;
    if (esp_timer_create(&args, &timer) != ESP_OK) {
        view.error = Error::Timer;
        stop();
        return false;
    }
    if (R::chip().transmitDirect() != RADIOLIB_ERR_NONE) { stop(); return false; }
    pinMode(BoardPins::LORA_DIO2, OUTPUT);
    phase = previousUs = 0;
    startUs = esp_timer_get_time();
    xSemaphoreTake(gate, portMAX_DELAY);
    sampling = true;
    xSemaphoreGive(gate);
    if (esp_timer_start_periodic(timer, 80) != ESP_OK) {
        view.error = Error::Timer;
        stop();
        return false;
    }
    view.active = view.transmitting = true;
    view.mode = Mode::R36;
    view.rows = 0;
    view.error = Error::None;
    return true;
}

bool begin() {
    loadSettings();
    if (view.active) return true;
    const uint32_t frequency = view.frequencyHz;
    view = Status{};
    view.frequencyHz = frequency;
    if (!gate) gate = xSemaphoreCreateMutex();
    if (!gate || !prepareImage()) { view.error = Error::Memory; return false; }
    ring = static_cast<Sample*>(heap_caps_malloc(sizeof(Sample) * Capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    decoder = new(std::nothrow) Decoder(render, nullptr, selected);
    storageState = "";
    if (!ring || !decoder) view.error = Error::Memory;
    else if (!R::beginFsk(float(frequency) / 1e6f, false) ||
             R::chip().setBitRate(25.f) != RADIOLIB_ERR_NONE ||
             R::chip().disableBitSync() != RADIOLIB_ERR_NONE ||
             R::chip().receiveDirect() != RADIOLIB_ERR_NONE) view.error = Error::Radio;
    else {
        // With AFC off, the signed FEI tracks FM deviation every four bits.
        esp_timer_create_args_t args{};
        args.callback = capture;
        args.dispatch_method = ESP_TIMER_TASK;
        args.name = "sstv-fei";
        args.skip_unhandled_events = true;
        if (esp_timer_create(&args, &timer) == ESP_OK) {
            xSemaphoreTake(gate, portMAX_DELAY);
            head = tail = 0;
            lastTick = lastReadTick = 0;
            startUs = esp_timer_get_time();
            sampling = true;
            xSemaphoreGive(gate);
            if (esp_timer_start_periodic(timer, PeriodUs) == ESP_OK) {
                view.active = true;
                return true;
            }
        }
        view.error = Error::Timer;
    }
    stop();
    return false;
}

void stop() {
    if (timer) {
        esp_timer_stop(timer);
        xSemaphoreTake(gate, portMAX_DELAY);
        sampling = false;
        xSemaphoreGive(gate);
        esp_timer_delete(timer);
        timer = nullptr;
    }
    if (snapshot) {
        pinMode(BoardPins::LORA_DIO2, INPUT);
        heap_caps_free(snapshot);
        snapshot = nullptr;
    }
    R::close();
    delete decoder;
    decoder = nullptr;
    heap_caps_free(ring);
    ring = nullptr;
    view.active = view.receiving = view.transmitting = false;
}

void update() {
    if (!view.active) return;
    if (view.transmitting) {
        const auto us = esp_timer_get_time() - startUs;
        if (us >= Tx::EndUs) {
            stop();
            view.rows = 240;
            storageState = text("TX hotovo 100%", "TX done 100%");
        } else if (us >= Tx::HeaderUs) view.rows = (us - Tx::HeaderUs) / 150000;
        return;
    }
    unsigned read = tail.load(std::memory_order_relaxed);
    const unsigned end = head.load(std::memory_order_acquire);
    while (read != end) {
        const Sample s = ring[read++ % Capacity];
        const uint32_t skipped = s.tick - lastReadTick - 1;
        view.missing += skipped;
        const unsigned before = decoder->frames();
        const int row = decoder->rows();
        const bool robot36 = decoder->receiving() && decoder->mode() == Mode::R36;
        if (skipped) decoder->resumeAfterGap(skipped, lastValue, s.value);
        decoder->sample(s.value);
        if (robot36 && !decoder->receiving() && decoder->frames() == before) {
            Serial.printf("SSTV R36 lost row=%d reason=%s gap=%lu total_missing=%lu\n",
                          row, skipped > Decoder::Rate ? "samples" : "sync",
                          (unsigned long)skipped, (unsigned long)view.missing);
        }
        if (view.error == Error::Memory) { stop(); return; }
        if (decoder->frames() != before) {
            completeImage = true;
            if (automaticSave) saveImage();
        }
        lastReadTick = s.tick;
        lastValue = s.value;
        tail.store(read, std::memory_order_release);
    }
    view.receiving = decoder->receiving();
    view.mode = decoder->mode();
    view.rows = decoder->rows();
    view.frames = decoder->frames();
}
}
