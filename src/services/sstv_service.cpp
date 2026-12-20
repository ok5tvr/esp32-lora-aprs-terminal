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
int imageHeight = 240;
using App::Localization::text;
uint32_t stepHz = 12500;
bool settingsLoaded = false;
bool automaticSave = true;
bool completeImage = false;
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

// Native rows follow the fixed 320x240 LVGL canvas in PSRAM.
uint16_t* native() { return pixels + 320 * 240; }
void preview(int first, int end) {
    const int width = 320 * 240 / imageHeight;
    for (int y = 0; y < 240; ++y) {
        const int source = (2 * y + 1) * imageHeight / 480;
        if (source < first || source >= end) continue;
        auto* dst = pixels + y * 320 + (320 - width) / 2;
        auto* src = native() + source * 320;
        if (width == 320) memcpy(dst, src, width * sizeof(*dst));
        else for (int x = 0; x < width; ++x) dst[x] = src[(2 * x + 1) * 160 / width];
        if (y < firstDirty) firstDirty = y;
        if (y > lastDirty) lastDirty = y;
    }
}

void render(int row, const uint16_t* pair, void*) {
    if (!pixels) return;
    if (row == 0) {
        completeImage = false;
        imageFrequency = view.frequencyHz;
        imageMode = decoder->mode();
        imageHeight = format(imageMode).height;
        storageState = "";
        memset(pixels, 0, Decoder::Width * Decoder::Height * sizeof(*pixels));
        lastDirty = Decoder::Height - 1;
    }
    memcpy(native() + row * Decoder::Width, pair, 2 * Decoder::Width * sizeof(*pixels));
    preview(row, row + 2);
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
    if (mode <= unsigned(Mode::S2)) selected = Mode(mode);
    automaticSave = p.getBool("autosave", true);
    p.end();
    if (f >= 430000000 && f <= 440000000) view.frequencyHz = f;
    if (s == 1000 || s == 5000 || s == 12500 || s == 25000) stepHz = s;
}
Mode selection() { loadSettings(); return selected; }
void selectMode(Mode mode) {
    loadSettings();
    if (view.active || mode > Mode::S2 || mode == selected) return;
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
bool hasImage() { return completeImage && pixels; }
bool autoSave() { loadSettings(); return automaticSave; }
void setAutoSave(bool enabled) { loadSettings(); automaticSave = enabled; persist(); }
const char* storageMessage() { return storageState; }
bool saveImage() {
    if (!hasImage() || !Drivers::SdCard::status().mounted) {
        storageState = text("Chybi SD/obraz","SD/image unavailable"); return false;
    }
    SD.mkdir("/SSTV"); SD.mkdir("/SSTV/RX"); SD.mkdir("/SSTV/TX");
    char path[96], stamp[32];
    time_t now = time(nullptr);
    struct tm tm{};
    if (now > 1700000000 && gmtime_r(&now, &tm))
        strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", &tm);
    else snprintf(stamp, sizeof(stamp), "boot_%lu", (unsigned long)(esp_timer_get_time()/1000000));
    unsigned n = 0;
    do {
        snprintf(path, sizeof(path), "/SSTV/RX/%s_%lu_%s_%u.bmp", stamp, (unsigned long)imageFrequency,
                 imageMode == Mode::Auto ? "BMP" : format(imageMode).name, n++);
    } while (SD.exists(path) && n < 1000);
    if (SD.exists(path)) { storageState = text("Shoda nazvu SD","SD name collision"); return false; }
    File f = SD.open(path, FILE_WRITE);
    if (!f) { storageState = text("Chyba otevreni SD","SD open failed"); return false; }
    bool ok = Bmp::write(f, native(), imageHeight);
    f.close();
    if (!ok) SD.remove(path);
    storageState=ok?"SD OK":text("Chyba zapisu SD","SD write failed");
    return ok;
}
bool loadImage(const char* path) {
    if (view.active || !Drivers::SdCard::status().mounted || !prepareImage()) return false;
    File f=SD.open(path, FILE_READ);
    constexpr int W=320;
    const int H = Bmp::readHeight(f);
    if (!H) return false;
    auto* temp=static_cast<uint16_t*>(heap_caps_malloc(W*H*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!temp) return false;
    bool ok = Bmp::readPixels(f, temp, H);
    if (ok) {
        memcpy(native(),temp,W*H*2);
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
            for (unsigned i=1; i<=unsigned(Mode::S2); ++i) {
                const auto& spec = format(Mode(i));
                if (spec.height == H && !strncmp(tag,spec.name,strlen(spec.name))) imageMode = Mode(i);
            }
        }
        memset(pixels,0,320*240*2);
        preview(0,H);
        completeImage=true;
        storageState = H == 240 ? "BMP 320x240" : "BMP 320x256";
    }
    heap_caps_free(temp);
    return ok;
}
void busy() { view.error = Error::Busy; }
uint16_t* prepareImage() {
    if (!pixels) pixels = static_cast<uint16_t*>(heap_caps_calloc(320 * (240 + 256),
                                        sizeof(*pixels), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!pixels) view.error = Error::Memory;
    return pixels;
}
void releaseImage() {
    completeImage = false;
    storageState = "";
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
    R::close();
    delete decoder;
    decoder = nullptr;
    heap_caps_free(ring);
    ring = nullptr;
    view.active = view.receiving = false;
}

void update() {
    if (!view.active) return;
    unsigned read = tail.load(std::memory_order_relaxed);
    const unsigned end = head.load(std::memory_order_acquire);
    while (read != end) {
        const Sample s = ring[read++ % Capacity];
        const uint32_t skipped = s.tick - lastReadTick - 1;
        view.missing += skipped;
        // Interpolate isolated late samples without shortening the scan line.
        // On a long outage reacquire VIS instead of drawing a shifted frame.
        const unsigned before = decoder->frames();
        if (skipped > 125) decoder->loseSync();
        else for (unsigned k = 1; k <= skipped; ++k)
            decoder->sample(lastValue + (int(s.value) - lastValue) * int(k) / int(skipped + 1));
        decoder->sample(s.value);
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
