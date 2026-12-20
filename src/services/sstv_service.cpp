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
constexpr int PeriodUs = 1000000 / Robot36::Rate;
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
uint32_t stepHz = 12500;
bool settingsLoaded = false;
bool automaticSave = true;
bool completeImage = false;
uint32_t imageFrequency = 433400000;
const char* storageState = "";
void put32(uint8_t* p, uint32_t v) {
    for (int i=0;i<4;++i) p[i] = uint8_t(v >> (8*i));
}
uint32_t get32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
void persist() {
    Preferences p;
    if (p.begin("sstv", false)) {
        p.putUInt("freq", view.frequencyHz);
        p.putUInt("step", stepHz);
        p.putBool("autosave", automaticSave);
        p.end();
    }
}
Robot36* decoder = nullptr;
uint16_t* pixels = nullptr;
int firstDirty = Robot36::Height, lastDirty = -1;

void render(int row, const uint16_t* pair, void*) {
    if (!pixels) return;
    if (row == 0) {
        completeImage = false;
        imageFrequency = view.frequencyHz;
        memset(pixels, 0, Robot36::Width * Robot36::Height * sizeof(*pixels));
        lastDirty = Robot36::Height - 1;
    }
    memcpy(pixels + row * Robot36::Width, pair, 2 * Robot36::Width * sizeof(*pixels));
    if (row < firstDirty) firstDirty = row;
    if (row + 1 > lastDirty) lastDirty = row + 1;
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
    automaticSave = p.getBool("autosave", true);
    p.end();
    if (f >= 430000000 && f <= 440000000) view.frequencyHz = f;
    if (s == 1000 || s == 5000 || s == 12500 || s == 25000) stepHz = s;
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
        storageState = "SD/image unavailable"; return false;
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
        snprintf(path, sizeof(path), "/SSTV/RX/%s_%lu_R36_%u.bmp", stamp, (unsigned long)imageFrequency, n++);
    } while (SD.exists(path) && n < 1000);
    if (SD.exists(path)) { storageState = "SD name collision"; return false; }
    File f = SD.open(path, FILE_WRITE);
    if (!f) { storageState = "SD open failed"; return false; }
    constexpr int W=Robot36::Width,H=Robot36::Height;
    uint8_t header[54]{};
    header[0]='B'; header[1]='M'; put32(header+2,54+W*H*3);
    put32(header+10,54); put32(header+14,40); put32(header+18,W); put32(header+22,H);
    header[26]=1; header[28]=24; put32(header+34,W*H*3);
    bool ok = f.write(header,54)==54;
    uint8_t line[W*3];
    for (int y=H-1;y>=0 && ok;--y) {
        for(int x=0;x<W;++x) {
            uint16_t p=pixels[y*W+x];
            line[x*3]=uint8_t((p&31)*255/31);
            line[x*3+1]=uint8_t(((p>>5)&63)*255/63);
            line[x*3+2]=uint8_t(((p>>11)&31)*255/31);
        }
        ok=f.write(line,sizeof(line))==sizeof(line);
    }
    f.close();
    if (!ok) SD.remove(path);
    storageState=ok?"SD OK":"SD write failed";
    return ok;
}
bool loadImage(const char* path) {
    if (view.active || !Drivers::SdCard::status().mounted || !prepareImage()) return false;
    File f=SD.open(path, FILE_READ);
    constexpr int W=Robot36::Width,H=Robot36::Height;
    uint8_t header[54];
    if (!f || f.read(header,54)!=54 || header[0]!='B' || header[1]!='M' ||
        get32(header+14)!=40 || get32(header+18)!=W || get32(header+22)!=H ||
        header[26]!=1 || header[27]!=0 || header[28]!=24 || header[29]!=0 || get32(header+30)!=0 ||
        get32(header+10)!=54 || f.size()<54+W*H*3) return false;
    auto* temp=static_cast<uint16_t*>(heap_caps_malloc(W*H*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if (!temp) return false;
    uint8_t line[W*3]; bool ok=true;
    for(int y=H-1;y>=0;--y) {
        if(f.read(line,sizeof(line))!=sizeof(line)){ok=false;break;}
        for(int x=0;x<W;++x) temp[y*W+x]=((line[x*3+2]&248)<<8)|((line[x*3+1]&252)<<3)|(line[x*3]>>3);
    }
    if(ok){memcpy(pixels,temp,W*H*2); firstDirty=0;lastDirty=H-1;completeImage=true;}
    heap_caps_free(temp);
    return ok;
}
void busy() { view.error = Error::Busy; }
uint16_t* prepareImage() {
    if (!pixels) pixels = static_cast<uint16_t*>(heap_caps_calloc(Robot36::Width * Robot36::Height,
                                        sizeof(*pixels), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!pixels) view.error = Error::Memory;
    return pixels;
}
void releaseImage() {
    completeImage = false;
    heap_caps_free(pixels);
    pixels = nullptr;
    firstDirty = Robot36::Height;
    lastDirty = -1;
}
bool takeDirtyRows(int& first, int& last) {
    first = firstDirty;
    last = lastDirty;
    firstDirty = Robot36::Height;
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
    decoder = new(std::nothrow) Robot36(render, nullptr);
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
        if (skipped > 125) decoder->loseSync();
        else for (unsigned k = 1; k <= skipped; ++k)
            decoder->sample(lastValue + (int(s.value) - lastValue) * int(k) / int(skipped + 1));
        const unsigned before = decoder->frames();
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
    view.rows = decoder->rows();
    view.frames = decoder->frames();
}
}
