// Host runtime for the screenshot renderer: simulated clock, scripted input,
// stand-ins for ESP32 globals and partition data, and frame capture.
// Nothing here is part of the device firmware.
#include "host_runtime.h"

#include <Arduino.h>
#include <ESPmDNS.h>
#include <ELECHOUSE_CC1101_SRC_DRV.h>
#include <FastLED.h>
#include <JPEGDecoder.h>
#include <LittleFS.h>
#include <SD.h>
#include <SPIFFS.h>
#include <WiFi.h>
#include <Wire.h>
#include <esp_heap_caps.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_timer.h>

#include <atomic>
#include <cstdio>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

void emuDcPin(int v);
uint16_t emuPixel(int x, int y, int colstart, int rowstart);
void emuWindow(int &x, int &y);

// ---- globals the Arduino core and libraries would provide ----
HardwareSerial Serial;
EspClass ESP;
WiFiClass WiFi;
MDNSResponder MDNS;
CFastLED FastLED;
JPEGDecoder JpegDec;
ELECHOUSE_CC1101 ELECHOUSE_cc1101;
fs::SPIFFSFS SPIFFS;
fs::LittleFSFS LittleFS;
fs::SDFS SD;
TwoWire Wire, Wire1;
HostHeap hostHeap;

uint32_t EspClass::getFreeHeap() { return hostHeap.freeBytes; }
uint32_t EspClass::getHeapSize() { return hostHeap.total; }
uint32_t EspClass::getMinFreeHeap() { return hostHeap.minFree; }
uint32_t EspClass::getMaxAllocHeap() { return hostHeap.largest; }
void EspClass::restart() { fprintf(stderr, "renderer: firmware asked for a restart\n"); exit(3); }
uint32_t EspClass::getSketchSize() { return 4704080; } // slowphaseOS v0.1.0 image size (build-info.json)
static bool g_sdInserted = false;
void hostInsertSd(bool in) { g_sdInserted = in; }
bool hostSdInserted() { return g_sdInserted; }
uint32_t EspClass::getFreeSketchSpace() { return 0x6D0000; }

// ---- pins: the display's data/command line feeds the panel emulator ----
void digitalWrite(int pin, int v) {
#ifdef TFT_DC
    if (pin == TFT_DC) emuDcPin(v);
#endif
}

// ---- partitions: the slowboot layout from docs/PARTITIONS.md ----
static const esp_partition_t kParts[] = {
    {nullptr, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, 0x9000, 0x5000, 0x1000, "nvs", false, false},
    {nullptr, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, 0xE000, 0x2000, 0x1000, "otadata", false, false},
    {nullptr, ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, 0x10000, 0xA0000, 0x1000, "slowboot", false, false},
    {nullptr, ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, 0xB0000, 0x6D0000, 0x1000, "slowph", false, false},
    {nullptr, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, 0x780000, 0x70000, 0x1000, "spiffs", false, false},
    {nullptr, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_COREDUMP, 0x7F0000, 0x10000, 0x1000, "coredump", false, false},
};
const esp_partition_t *esp_partition_find_first(esp_partition_type_t t, esp_partition_subtype_t st, const char *label) {
    for (const auto &p : kParts) {
        if (t != ESP_PARTITION_TYPE_ANY && p.type != t) continue;
        if (st != ESP_PARTITION_SUBTYPE_ANY && p.subtype != st) continue;
        if (label && strcmp(label, p.label)) continue;
        return &p;
    }
    return nullptr;
}
// The application slot holds a real slowphaseOS image when one is given (hostSetFirmwareImage),
// so the Firmware screen hashes and identifies actual build output.
static std::vector<uint8_t> g_appImage;
void hostSetFirmwareImage(const std::string &path) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { fprintf(stderr, "renderer: cannot read firmware image %s\n", path.c_str()); exit(2); }
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) g_appImage.insert(g_appImage.end(), buf, buf + n);
    fclose(f);
}
esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *dst, size_t n) {
    // otadata holds a boot selection (the slowphaseOS slot), so it is not blank.
    memset(dst, p && p->subtype == ESP_PARTITION_SUBTYPE_DATA_OTA && p->type == ESP_PARTITION_TYPE_DATA ? 0x00 : 0xFF, n);
    if (p && p->address == 0xB0000 && off < g_appImage.size())
        memcpy(dst, g_appImage.data() + off, std::min(n, g_appImage.size() - off));
    return ESP_OK;
}
esp_err_t esp_partition_write(const esp_partition_t *, size_t, const void *, size_t) { return ESP_OK; }
esp_err_t esp_partition_erase_range(const esp_partition_t *, size_t, size_t) { return ESP_OK; }
const esp_partition_t *esp_ota_get_running_partition() { return &kParts[3]; }
const esp_partition_t *esp_ota_get_boot_partition() { return &kParts[3]; }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *) { return &kParts[3]; }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *, esp_ota_img_states_t *s) { *s = ESP_OTA_IMG_VALID; return ESP_OK; }
esp_err_t esp_ota_set_boot_partition(const esp_partition_t *) { return ESP_OK; }
esp_err_t esp_ota_mark_app_valid_cancel_rollback() { return ESP_OK; }
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot() { return ESP_OK; }
esp_err_t esp_ota_begin(const esp_partition_t *, size_t, esp_ota_handle_t *h) { *h = 1; return ESP_OK; }
esp_err_t esp_ota_write(esp_ota_handle_t, const void *, size_t) { return ESP_OK; }
esp_err_t esp_ota_end(esp_ota_handle_t) { return ESP_OK; }
esp_err_t esp_ota_abort(esp_ota_handle_t) { return ESP_OK; }
const esp_app_desc_t *esp_app_get_description() {
    static esp_app_desc_t d = {0xABCD5432, 0, {0, 0}, "0.1.0", "slowphaseOS", "00:00:00", "Jan  1 2026", "v5.5.4", {0}};
    return &d;
}
esp_err_t esp_ota_get_partition_description(const esp_partition_t *, esp_app_desc_t *d) { *d = *esp_app_get_description(); return ESP_OK; }
esp_err_t esp_image_get_metadata(const esp_partition_pos_t *pos, esp_image_metadata_t *m) {
    memset(m, 0, sizeof *m);
    m->start_addr = pos->offset;
    m->image_len = pos->offset == 0x10000 ? 458544 : g_appImage.empty() ? 4704080 : (uint32_t)g_appImage.size();
    return ESP_OK;
}

// ---- esp_timer: periodic timers never fire in the renderer ----
esp_err_t esp_timer_create(const esp_timer_create_args_t *, esp_timer_handle_t *h) { *h = (void *)1; return ESP_OK; }
esp_err_t esp_timer_start_once(esp_timer_handle_t, uint64_t) { return ESP_OK; }
esp_err_t esp_timer_start_periodic(esp_timer_handle_t, uint64_t) { return ESP_OK; }
esp_err_t esp_timer_stop(esp_timer_handle_t) { return ESP_OK; }
esp_err_t esp_timer_delete(esp_timer_handle_t) { return ESP_OK; }

// ---- stubs generated by build.py call this ----
extern "C" long hostStubCalled(const char *name) {
    static std::set<std::string> seen;
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    if (seen.insert(name).second && getenv("SCREENSHOT_TRACE")) fprintf(stderr, "stub called: %s\n", name);
    return 0;
}

// ---- tasks: only those a scene names are started, each on its own thread ----
static std::set<std::string> g_allowedTasks;
static std::atomic<int> g_liveTasks{0};
static std::thread::id g_mainThread = std::this_thread::get_id();
static std::recursive_mutex g_critical;
void hostAllowTask(const char *name) { g_allowedTasks.insert(name); }
void hostCritical(bool enter) { enter ? g_critical.lock() : g_critical.unlock(); }
BaseType_t hostTaskCreate(TaskFunction_t fn, const char *name, void *arg, TaskHandle_t *h) {
    if (h) *h = nullptr;
    if (!g_allowedTasks.count(name)) return pdPASS; // pretend it started; it never runs
    ++g_liveTasks;
    std::thread([fn, arg] { fn(arg); }).detach();
    return pdPASS;
}
void hostTaskDelete(TaskHandle_t h) {
    if (h == nullptr && std::this_thread::get_id() != g_mainThread) {
        --g_liveTasks;
        for (;;) std::this_thread::sleep_for(std::chrono::hours(1)); // a task deleting itself never returns
    }
}

// ---- simulated clock and scripted input ----
static std::atomic<uint32_t> g_ms{1000};
static uint32_t g_millisCalls = 0;
static std::vector<HostStep> g_script;
static size_t g_pc = 0;
static uint32_t g_waitUntil = 0;
static std::string g_outDir = ".";
static int g_colStart = 0, g_rowStart = 0;
static bool g_inEngine = false;
static bool g_running = false; // input script active (set by hostRun)

uint32_t millis() {
    if (std::this_thread::get_id() == g_mainThread && ++g_millisCalls > 20000) {
        // A loop polling the clock without ever sleeping: keep time and input moving.
        g_millisCalls = 0;
        hostDelay(1);
    }
    return g_ms;
}

void hostSetOutput(const std::string &dir) { g_outDir = dir; }
void hostCalibrate() { emuWindow(g_colStart, g_rowStart); }
void hostRun(const std::vector<HostStep> &script) { g_script = script; g_pc = 0; g_waitUntil = 0; g_running = true; }


void hostCapture(const std::string &name) {
    const std::string path = g_outDir + "/" + name + ".rgb565";
    FILE *f = fopen(path.c_str(), "wb");
    if (!f) { perror(path.c_str()); exit(2); }
    for (int y = 0; y < 135; ++y)
        for (int x = 0; x < 240; ++x) {
            const uint16_t c = emuPixel(x, y, g_colStart, g_rowStart);
            const uint8_t le[2] = {(uint8_t)(c & 0xFF), (uint8_t)(c >> 8)};
            fwrite(le, 1, 2, f);
        }
    fclose(f);
    fprintf(stderr, "captured %s\n", name.c_str());
}

// Key input is device specific: board_cardputer.cpp (slowphaseOS) and slowboot_host.cpp
// (slowboot) register how a named key press reaches the program and when it has been read.
static void (*g_pressKey)(const std::string &) = nullptr;
static bool (*g_keyBusy)() = nullptr;
void hostSetKeyHandlers(void (*press)(const std::string &), bool (*busy)()) { g_pressKey = press; g_keyBusy = busy; }
uint32_t hostNow() { return g_ms; }

static void engine() {
    if (g_inEngine || !g_running) return;
    g_inEngine = true;
    while (true) {
        const bool keyBusy = g_keyBusy && g_keyBusy(); // also lets the board's input task run
        if (g_ms < g_waitUntil || keyBusy) break;
        if (g_pc >= g_script.size()) {
            fflush(stdout);
            _exit(0); // scene finished: frames are on disk
        }
        const HostStep &s = g_script[g_pc];
        if (s.op == "wait") { g_waitUntil = g_ms + s.n; ++g_pc; break; }
        if (s.op == "until") { // wait for a condition a background task sets (real time, bounded)
            if (!s.cond()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
                static int spins = 0;
                if (++spins > 5000) { fprintf(stderr, "renderer: condition never became true (step %zu)\n", g_pc); exit(4); }
                break;
            }
            ++g_pc;
            continue;
        }
        ++g_pc;
        if (s.op == "shot") { hostCapture(s.arg); continue; }
        if (s.op == "call") { s.fn(); continue; }
        if (s.op == "key") { // keys at most every 60 ms
            if (!g_pressKey) { fprintf(stderr, "renderer: no keyboard\n"); exit(2); }
            g_pressKey(s.arg);
            g_waitUntil = g_ms + 60;
            break;
        }
        fprintf(stderr, "renderer: unknown step '%s'\n", s.op.c_str());
        exit(2);
    }
    g_inEngine = false;
}

void hostDelay(uint32_t ms) {
    if (std::this_thread::get_id() != g_mainThread) { // background task: real (short) sleep
        std::this_thread::sleep_for(std::chrono::microseconds(250 * (ms ? ms : 1)));
        return;
    }
    g_millisCalls = 0;
    g_ms += ms ? ms : 1;
    if (g_liveTasks) std::this_thread::sleep_for(std::chrono::microseconds(500));
    engine();
}

// ---- the in-memory microSD card can be saved to and loaded from a folder ----
#include <dirent.h>
#include <sys/stat.h>
void hostSdExport(const std::string &dir) {
    for (auto &kv : *SD.tree) {
        const std::string path = dir + kv.first;
        if (kv.second.dir) { mkdir(path.c_str(), 0755); continue; }
        for (size_t i = dir.size() + 1; (i = path.find('/', i)) != std::string::npos; ++i) mkdir(path.substr(0, i).c_str(), 0755);
        FILE *f = fopen(path.c_str(), "wb");
        if (!f) { perror(path.c_str()); exit(2); }
        fwrite(kv.second.data.data(), 1, kv.second.data.size(), f);
        fclose(f);
    }
}
static void importDir(const std::string &root, const std::string &rel) {
    DIR *d = opendir((root + rel).c_str());
    if (!d) return;
    while (dirent *e = readdir(d)) {
        const std::string name = e->d_name;
        if (name == "." || name == "..") continue;
        const std::string r = rel + "/" + name, full = root + r;
        struct stat st;
        if (stat(full.c_str(), &st)) continue;
        if (S_ISDIR(st.st_mode)) { (*SD.tree)[r].dir = true; importDir(root, r); continue; }
        FILE *f = fopen(full.c_str(), "rb");
        std::string data;
        char buf[65536];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, f)) > 0) data.append(buf, n);
        fclose(f);
        (*SD.tree)[r].data = data;
    }
    closedir(d);
}
void hostSdImport(const std::string &dir) { importDir(dir, ""); }
