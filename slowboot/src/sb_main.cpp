// slowboot: firmware management and recovery for slowphaseOS.
// Design: docs/SLOWBOOT.md. AGPL-3.0, like the Bruce code it builds on.
// Stage 5: installs and restores are real on the slowboot layout (sb_install.cpp, after every
// preflight check passes and an on-screen confirmation). Outside that layout they stay dry runs.
#include <Adafruit_TCA8418.h>
#include <Arduino.h>
#include <SD.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

#include "fw_arduino.h"
#include "fw_image.h"
#include "fw_store.h"
#include "sb_bootsel.h"
#include "sb_core.h"
#include "sb_install.h"
#include "sb_version.h"
#include "slowphase_release_key.h"
#include "text_wrap.h"

extern "C" __attribute__((used)) const char slowboot_identity[] = "SLOWPHASE_ID:1:slowboot:" SLOWBOOT_VERSION ":";

// Same main-task stack as slowphaseOS. Arduino's default 8 KB overflowed after the first
// firmware check (SD reads plus the ~4 KB signature check) and rebooted the device in a loop.
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

namespace {
TFT_eSPI tft;
Adafruit_TCA8418 tca;
SPIClass sdSPI(FSPI);
bool keyboardOk = false;

constexpr uint16_t FG = TFT_CYAN, DIM = 0x7BEF, BG = TFT_BLACK, BAD = TFT_RED, GOOD = TFT_GREEN;
constexpr int PAD = 6, W = 240, H = 135;
int cols() { return (W - 2 * PAD) / 6; }

// ---------------- keyboard (TCA8418, Cardputer ADV) ----------------
enum class Key { None, Up, Down, Select, Back, Other };
const char KEYMAP[4][14] = {
    {'`', '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 0x08},
    {0x09, 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\\'},
    {0x01, 0x02, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', 0x0D},
    {0x03, 0x04, 0x05, 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', ' '}};

Key readKey() {
    if (!keyboardOk) return Key::None;
    while (tca.available() > 0) {
        const int ev = tca.getEvent();
        if (!(ev & 0x80)) continue; // presses only
        const uint8_t v = ev & 0x7F, u = v % 10, t = v / 10;
        if (u < 1 || u > 8 || t > 6) continue;
        const uint8_t row = (u - 1) & 3, col = (t << 1) | ((u - 1) >> 2);
        if (row > 3 || col > 13) continue;
        switch (KEYMAP[row][col]) {
        case ';': return Key::Up;
        case '.': return Key::Down;
        case 0x0D: return Key::Select;
        case '`':
        case 0x08: return Key::Back;
        default: return Key::Other;
        }
    }
    return Key::None;
}
Key waitKey() {
    for (;;) {
        const Key k = readKey();
        if (k != Key::None) return k;
        delay(15);
    }
}

// ---------------- drawing ----------------
void header(const char *title) {
    // The version sits at the right; long titles get the short form so the two never overlap.
    static const char LONG_VERSION[] = "slowboot " SLOWBOOT_VERSION, SHORT_VERSION[] = "v" SLOWBOOT_VERSION;
    const std::string t(title ? title : "");
    const auto fits = [&](size_t versionChars) { return PAD + 6 * (int)(t.size() + 1 + versionChars) <= W - PAD; };
    const char *version = fits(sizeof(LONG_VERSION) - 1) ? LONG_VERSION : SHORT_VERSION;
    const size_t versionChars = strlen(version);
    const size_t maxTitle = (size_t)((W - 2 * PAD) / 6) - versionChars - 1;
    tft.fillScreen(BG);
    tft.setTextSize(1);
    tft.setTextColor(FG, BG);
    tft.setCursor(PAD, 4);
    tft.print((t.size() <= maxTitle ? t : t.substr(0, maxTitle - 2) + "..").c_str());
    tft.setTextColor(DIM, BG);
    tft.setCursor(W - PAD - 6 * (int)versionChars, 4);
    tft.print(version);
    tft.drawFastHLine(PAD, 14, W - 2 * PAD, FG);
    tft.setTextColor(FG, BG);
}
void footer(const char *text) {
    tft.setTextColor(DIM, BG);
    tft.setCursor(PAD, H - 10);
    tft.print(text);
    tft.setTextColor(FG, BG);
}

// Scrollable text page; any key but Up/Down returns.
void page(const char *title, const std::vector<std::string> &lines, const std::vector<uint16_t> &colors = {}) {
    std::vector<std::pair<std::string, uint16_t>> rows;
    for (size_t i = 0; i < lines.size(); ++i)
        for (const auto &w : slowphaseWrap(lines[i], cols())) rows.push_back({w, i < colors.size() ? colors[i] : FG});
    const int visible = (H - 18 - 14) / 10;
    int top = 0;
    for (;;) {
        header(title);
        for (int i = 0; i < visible && top + i < (int)rows.size(); ++i) {
            tft.setTextColor(rows[top + i].second, BG);
            tft.setCursor(PAD, 18 + i * 10);
            tft.print(rows[top + i].first.c_str());
        }
        footer((int)rows.size() > visible ? "; . scroll   any other key: back" : "any key: back");
        const Key k = waitKey();
        if (k == Key::Up && top > 0) --top;
        else if (k == Key::Down && top + visible < (int)rows.size()) ++top;
        else if (k != Key::Up && k != Key::Down) return;
    }
}

// ---------------- splash ----------------
// Amber recovery logo, shown only while slowboot checks the installed firmware (no added
// delay). The four bars are the progress bar; the status word reports the outcome.
constexpr uint16_t AMBER = 0xFD48, BAR_DIM = 0x39E7, LOGO_GREY = 0x8410;
enum class SplashState { Checking, Ready, Attention };
void drawSplash(float p, SplashState st, bool full) {
    const int base = 78, bw = 7, gap = 3, x0 = 30;
    const int hs[4] = {8, 16, 24, 32};
    if (full) {
        tft.fillScreen(BG);
        tft.setTextColor(TFT_WHITE, BG);
        tft.setTextSize(3);
        tft.setTextDatum(BL_DATUM);
        tft.drawString("slowboot", 74, base + 1, 1);
        tft.drawString("slowboot", 75, base + 1, 1); // a touch bolder
        tft.drawFastHLine(30, 88, 180, BAR_DIM);
        tft.setTextSize(1);
        tft.setTextColor(LOGO_GREY, BG);
        tft.drawString("R E C O V E R Y", 30, 106, 1);
    }
    for (int i = 0; i < 4; ++i) {
        const int bx = x0 + i * (bw + gap);
        float fill = (p - i / 4.0f) * 4;
        fill = fill < 0 ? 0 : fill > 1 ? 1 : fill;
        const int h = (int)(hs[i] * fill + 0.5f);
        tft.fillRect(bx, base - hs[i], bw, hs[i] - h, BAR_DIM);
        if (h) tft.fillRect(bx, base - h, bw, h, st == SplashState::Attention ? BAD : AMBER);
    }
    tft.setTextSize(1);
    tft.setTextDatum(BR_DATUM);
    tft.fillRect(130, 96, 80, 12, BG);
    tft.setTextColor(st == SplashState::Attention ? BAD : AMBER, BG);
    tft.drawString(st == SplashState::Checking ? "CHECKING" : st == SplashState::Ready ? "READY" : "ATTENTION", 210, 106, 1);
    tft.setTextDatum(TL_DATUM);
}
bool splashMode = false;
uint32_t splashPct = 101;

const char *progressStage = nullptr;
uint32_t progressPct = 101;
void progress(uint32_t done, uint32_t total, const char *stage) {
    const uint32_t pct = total ? (uint32_t)((uint64_t)done * 100 / total) : 0;
    if (splashMode) { // first check after start: the logo's bars are the progress bar
        if (pct != splashPct) drawSplash(pct / 100.0f, SplashState::Checking, splashPct == 101);
        splashPct = pct;
        return;
    }
    if (pct == progressPct && stage == progressStage) return;
    if (stage != progressStage) {
        header("Working");
        tft.setCursor(PAD, 40);
        tft.print(stage);
        tft.drawRect(PAD + 4, 62, W - 2 * (PAD + 4), 12, FG);
        progressStage = stage;
    }
    tft.fillRect(PAD + 6, 64, (W - 2 * (PAD + 6)) * (int)pct / 100, 8, FG);
    tft.setCursor(W / 2 - 12, 82);
    tft.printf("%3lu%%", (unsigned long)pct);
    progressPct = pct;
}
void resetProgress() { progressStage = nullptr; progressPct = 101; }

// ---------------- facts from flash ----------------
class PartitionSource : public FwSource {
public:
    PartitionSource(const esp_partition_t *p, uint32_t len) : _p(p), _len(len) {}
    uint32_t length() override { return _len; }
    uint32_t slotBytes() override { return _p ? _p->size : 0; }
    bool read(uint32_t off, uint8_t *buf, size_t n) override {
        return _p && off + n <= _len && esp_partition_read(_p, off, buf, n) == ESP_OK;
    }
private:
    const esp_partition_t *_p;
    uint32_t _len;
};

std::string hexAddr(uint32_t a) {
    char b[16];
    snprintf(b, sizeof b, "0x%06lX", (unsigned long)a);
    return b;
}

sb::FlashFacts readFlash() {
    sb::FlashFacts f;
    const esp_partition_t *factory = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_FACTORY, nullptr);
    const esp_partition_t *ota0 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, nullptr);
    const esp_partition_t *ota1 = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, nullptr);
    const esp_partition_t *otadata = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
    sb::Layout &l = f.layout;
    l.hasFactory = factory; l.hasOta0 = ota0; l.hasOtadata = otadata;
    if (factory) { l.factoryAddr = factory->address; l.factorySize = factory->size; }
    if (ota0) { l.ota0Addr = ota0->address; l.ota0Size = ota0->size; }
    l.slowbootLayout = factory && factory->address == 0x10000 && ota0 && !ota1 && otadata;
    l.summary = l.slowbootLayout ? "slowboot (factory " + hexAddr(l.factoryAddr) + ", slowphaseOS " + hexAddr(l.ota0Addr) + ")"
                                 : std::string(factory ? "has factory" : "no factory app") + ", not slowboot layout";

    if (otadata) { // both sectors entirely 0xFF?
        bool blank = true;
        uint8_t buf[512];
        for (uint32_t off = 0; blank && off < otadata->size; off += sizeof buf) {
            if (esp_partition_read(otadata, off, buf, sizeof buf) != ESP_OK) { blank = false; break; }
            for (uint8_t b : buf) if (b != 0xFF) { blank = false; break; }
        }
        f.otadataBlank = blank;
    }
    const esp_partition_t *boot = esp_ota_get_boot_partition();
    f.selected = (!boot || boot == factory || f.otadataBlank) ? sb::OtaSel::None : boot == ota0 ? sb::OtaSel::Ota0 : sb::OtaSel::Other;

    if (ota0) {
        esp_ota_img_states_t st;
        if (esp_ota_get_state_partition(ota0, &st) == ESP_OK) {
            f.state = st == ESP_OTA_IMG_NEW ? sb::ImgState::New
                    : st == ESP_OTA_IMG_PENDING_VERIFY ? sb::ImgState::PendingVerify
                    : st == ESP_OTA_IMG_VALID ? sb::ImgState::Valid
                    : st == ESP_OTA_IMG_INVALID ? sb::ImgState::Invalid
                    : st == ESP_OTA_IMG_ABORTED ? sb::ImgState::Aborted : sb::ImgState::Undefined;
        }
        const esp_partition_pos_t pos = {.offset = ota0->address, .size = ota0->size};
        esp_image_metadata_t meta = {};
        if (esp_image_get_metadata(&pos, &meta) == ESP_OK && meta.image_len > 0 && meta.image_len <= ota0->size) {
            PartitionSource src(ota0, meta.image_len);
            FwImageChecker c(ota0->size);
            static uint8_t buf[4096]; // off the stack
            resetProgress();
            bool readOk = true;
            for (uint32_t off = 0; readOk && off < meta.image_len;) {
                const size_t n = meta.image_len - off < sizeof buf ? meta.image_len - off : sizeof buf;
                readOk = src.read(off, buf, n);
                if (readOk) c.consume(buf, n);
                off += n;
                progress(off, meta.image_len, "Checking the installed firmware");
            }
            const FwImageReport r = c.finish();
            f.image.present = readOk;
            f.image.name = r.name;
            f.image.version = r.version;
            f.image.sha256 = r.fileSha256;
            f.image.length = meta.image_len;
            f.image.ok = readOk && r.ok && r.name == "slowphaseOS";
        }
    }
    return f;
}

std::vector<std::string> partitionLines() {
    std::vector<std::string> out;
    esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
    for (; it; it = esp_partition_next(it)) {
        const esp_partition_t *p = esp_partition_get(it);
        char b[64];
        snprintf(b, sizeof b, "%-9s %s %02x %06lX %5luK", p->label, p->type == ESP_PARTITION_TYPE_APP ? "app " : "data",
                 p->subtype, (unsigned long)p->address, (unsigned long)(p->size / 1024));
        out.push_back(b);
    }
    esp_partition_iterator_release(it);
    const esp_partition_t *run = esp_ota_get_running_partition();
    if (run) out.push_back(std::string("Running: ") + run->label);
    out.push_back("Read-only view. Layout changes need a USB flash.");
    return out;
}

// ---------------- SD ----------------
bool mountSd() { // re-mounted on every visit to the main screen, so a card can be swapped
    static bool spiStarted = false;
    if (!spiStarted) {
        sdSPI.begin(40, 39, 14, 12);
        spiStarted = true;
        delay(20);
    }
    SD.end();
    return SD.begin(12, sdSPI, 4000000UL, "/sd", 5);
}

sb::SdFacts readSd(bool card, uint32_t slot) {
    sb::SdFacts sd;
    sd.card = card;
    if (!card) return sd;
    SdFwFs fs; // never collects garbage or writes here: slowboot only reads the store
    fwstore::Manifest m;
    if (fwstore::readSlot(fs, fwstore::Slot::Staged, m)) {
        sd.staged.exists = true;
        sd.staged.m = m;
        sd.staged.sig2 = fwstore::imageSignature2(fs, m, "slowphaseOS", slot);
    }
    if (fwstore::readSlot(fs, fwstore::Slot::Current, m)) {
        sd.knownGood.exists = true;
        sd.knownGood.m = m;
        sd.knownGood.sig2 = fwstore::imageSignature2(fs, m, "slowphaseOS", slot);
    }
    sd.tx = sb::readTx(fs);
    return sd;
}

// ---------------- actions ----------------
void dryRun(const char *title, sb::Source src, const sb::FlashFacts &f) {
    SdFwFs fs;
    resetProgress();
    const sb::Preflight p = sb::preflight(fs, f, src, progress);
    std::vector<std::string> lines;
    std::vector<uint16_t> colors;
    for (const auto &c : p.checks) {
        lines.push_back(std::string(c.ok ? "OK  " : "NO  ") + c.label + ": " + c.detail);
        colors.push_back(c.ok ? GOOD : BAD);
    }
    lines.push_back(p.ok ? "All checks passed. This build would now:" : "Refused. This build would stop here. With every check passing it would:");
    colors.push_back(p.ok ? GOOD : BAD);
    for (const auto &s : p.plan) { lines.push_back("- " + s); colors.push_back(FG); }
    lines.push_back("DRY RUN: nothing was written (not the slowboot layout).");
    colors.push_back(DIM);
    page(title, lines, colors);
}

// OK = go ahead, Esc = cancel.
bool confirmScreen(const char *title, const std::vector<std::string> &lines) {
    header(title);
    int y = 22;
    for (const auto &l : lines)
        for (const auto &w : slowphaseWrap(l, cols())) { tft.setCursor(PAD, y); tft.print(w.c_str()); y += 10; }
    tft.setCursor(PAD, H - 22);
    tft.print("OK:  go ahead");
    footer("Esc: cancel");
    Key k;
    do k = waitKey(); while (k != Key::Select && k != Key::Back);
    return k == Key::Select;
}

bool flashChanged = false; // re-read the flash facts after any install attempt

void runInstall(const char *title, sb::Source src, const sb::FlashFacts &f) {
    if (!f.layout.slowbootLayout) { dryRun(title, src, f); return; }
    SdFwFs fs;
    resetProgress();
    const sb::Preflight p = sb::preflight(fs, f, src, progress);
    if (!p.ok) {
        std::vector<std::string> lines;
        std::vector<uint16_t> colors;
        for (const auto &c : p.checks) {
            lines.push_back(std::string(c.ok ? "OK  " : "NO  ") + c.label + ": " + c.detail);
            colors.push_back(c.ok ? GOOD : BAD);
        }
        lines.push_back("Refused: nothing was written.");
        colors.push_back(BAD);
        page(title, lines, colors);
        return;
    }
    const std::string what = (src == sb::Source::Staged ? "Install " : "Restore ") + p.image.version;
    if (!confirmScreen(title, {"Every check passed.", what + " into the slowphaseOS slot?",
                               "Takes about a minute. Keep the Cardputer powered until it restarts.",
                               "slowphaseOS then checks itself on its first start; if it fails, it comes back here."}))
        return;
    flashChanged = true;
    resetProgress();
    const std::string why = sbInstall(fs, f, p.image, progress); // returns only on failure
    page(title, {"Stopped: " + why, "Nothing was activated. Choose again from the menu (it re-reads the flash).",
                 "USB recovery always works: restore your backup."}, {BAD, FG, DIM});
}

void verifyCopies(uint32_t slot) {
    SdFwFs fs;
    std::vector<std::string> lines;
    std::vector<uint16_t> colors;
    for (fwstore::Slot s : {fwstore::Slot::Staged, fwstore::Slot::Current, fwstore::Slot::Previous}) {
        fwstore::Manifest m;
        if (!fwstore::readSlot(fs, s, m)) { lines.push_back(std::string(fwstore::slotName(s)) + ": none"); colors.push_back(DIM); continue; }
        resetProgress();
        const bool intact = fwstore::verifySlotImage(fs, s, progress);
        const fwsig::Status st = fwstore::imageSignature2(fs, m, "slowphaseOS", slot);
        const bool good = intact && st == fwsig::Status::Valid;
        lines.push_back(std::string(fwstore::slotName(s)) + ": " + m.version + (intact ? ", intact, " : ", DAMAGED, ") + fwsig::statusText(st));
        colors.push_back(good ? GOOD : BAD);
    }
    lines.push_back(std::string("Release key: ") + SLOWPHASE_RELEASE_KEY_ID);
    colors.push_back(DIM);
    page("Verify SD copies", lines, colors);
}

int chooseAction(const sb::Assessment &a, int sel) {
    const int listY = 18 + 4 * 10 + 6, visible = (H - listY) / 12;
    const int n = (int)a.actions.size();
    if (sel >= n) sel = n - 1;
    int top = 0;
    for (;;) {
        if (sel < top) top = sel;
        if (sel >= top + visible) top = sel - visible + 1;
        header(sb::situationTitle(a.situation));
        for (int i = 0; i < 4 && i < (int)a.lines.size(); ++i) {
            tft.setCursor(PAD, 18 + i * 10);
            tft.print(a.lines[i].substr(0, cols()).c_str());
        }
        tft.drawFastHLine(PAD, listY - 4, W - 2 * PAD, FG);
        for (int i = 0; i < visible && top + i < n; ++i) {
            const bool on = top + i == sel;
            if (on) tft.fillRect(PAD - 2, listY + i * 12 - 2, W - 2 * PAD + 4, 11, FG);
            tft.setTextColor(on ? BG : FG, on ? FG : BG);
            tft.setCursor(PAD + 2, listY + i * 12);
            tft.print(sb::actionLabel(a.actions[top + i]));
        }
        tft.setTextColor(FG, BG);
        const Key k = waitKey();
        if (k == Key::Up) sel = (sel + n - 1) % n;
        else if (k == Key::Down) sel = (sel + 1) % n;
        else if (k == Key::Select) return sel;
    }
}
} // namespace

const char *crashReason(esp_reset_reason_t r) {
    switch (r) {
    case ESP_RST_PANIC: return "a crash (panic)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: return "a watchdog timeout";
    case ESP_RST_BROWNOUT: return "a power dip (brownout)";
    default: return nullptr;
    }
}

void setup() {
    Serial.begin(115200);
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(BG);
    Wire1.begin(8, 9);
    keyboardOk = tca.begin(0x34, &Wire1);
    if (keyboardOk) {
        tca.matrix(7, 8);
        tca.flush();
    }
    fwstore::setReleaseKey(SLOWPHASE_RELEASE_PUBKEY);
    // Never loop silently: after an abnormal restart, say why and wait for a key.
    if (const char *why = crashReason(esp_reset_reason())) {
        header("slowboot restarted");
        std::vector<std::string> lines = {std::string("The last run ended with ") + why + ".",
                                          "Please photograph this screen.", "Any key: continue"};
        int y = 22;
        for (const auto &l : lines)
            for (const auto &w : slowphaseWrap(l, cols())) { tft.setCursor(PAD, y); tft.print(w.c_str()); y += 10; }
        if (keyboardOk) waitKey();
        else delay(10000);
    }
}

sb::FlashFacts firstCheck() {
    splashMode = true;
    drawSplash(0, SplashState::Checking, true);
    splashPct = 0;
    sb::FlashFacts f = readFlash();
    splashMode = false;
    return f;
}

void loop() {
    static sb::FlashFacts f = firstCheck();
    if (flashChanged) { // an install attempt stopped: measure the flash again
        resetProgress();
        f = readFlash();
        flashChanged = false;
    }
    const bool card = mountSd();
    const sb::SdFacts sd = readSd(card, f.layout.ota0Size);
    const sb::Assessment a = sb::assess(f, sd);
    static bool splashDone = false;
    if (!splashDone) { // show the outcome on the logo briefly, then the menu
        const bool attention = a.situation == sb::Situation::FailedTrial || a.situation == sb::Situation::InterruptedInstall ||
                               a.situation == sb::Situation::WrittenNotActivated || a.situation == sb::Situation::NoSlowphase;
        drawSplash(1, attention ? SplashState::Attention : SplashState::Ready, false);
        delay(attention ? 1500 : 700);
        splashDone = true;
    }
    if (!keyboardOk) {
        page("Keyboard not found", a.lines);
        delay(5000);
        return;
    }
    static int sel = 0;
    sel = chooseAction(a, sel);
    switch (a.actions[sel]) {
    case sb::Action::InstallStaged: runInstall("Install staged", sb::Source::Staged, f); break;
    case sb::Action::RestoreKnownGood: runInstall("Restore known-good", sb::Source::KnownGood, f); break;
    case sb::Action::ActivateWritten:
        if (confirmScreen("Activate", {"The new image is complete and checked in flash.",
                                       "Start it now? slowphaseOS checks itself on its first start."})) {
            SdFwFs fs;
            page("Activate", {sbActivate(fs, f, sd.staged.m)}, {BAD}); // returns only on failure
        }
        break;
    case sb::Action::StartSlowphase:
        if (!f.layout.slowbootLayout) {
            page("Start slowphaseOS (dry run)", {"Would select the slowphaseOS slot (otadata) and restart.",
                                                 "DRY RUN: nothing was written (prototype layout)."});
        } else {
            header("Start slowphaseOS");
            tft.setCursor(PAD, 30);
            tft.print(("Start slowphaseOS " + f.image.version + "?").c_str());
            tft.setCursor(PAD, H - 22);
            tft.print("OK:  start");
            footer("Esc: cancel");
            Key k;
            do k = waitKey(); while (k != Key::Select && k != Key::Back);
            if (k == Key::Select) page("Start slowphaseOS", {startSlowphase(f)}); // returns only on refusal or error
        }
        break;
    case sb::Action::VerifyCopies: verifyCopies(f.layout.ota0Size); break;
    case sb::Action::Partitions: page("Partition table", partitionLines()); break;
    case sb::Action::Details: {
        std::vector<std::string> d = a.lines;
        d.push_back(std::string("Boot selection: ") + (f.otadataBlank ? "clear" : f.selected == sb::OtaSel::Ota0 ? "slowphaseOS slot" : "other"));
        d.push_back(std::string("Keyboard: ") + (keyboardOk ? "ok" : "missing"));
        d.push_back(std::string("Build: ") + slowboot_identity);
        d.push_back("Stack never used: " + std::to_string(uxTaskGetStackHighWaterMark(nullptr)) + " of 16384 bytes");
        d.push_back("Free memory: " + std::to_string(ESP.getFreeHeap()) + " bytes");
        page("Details", d);
        break;
    }
    }
}
