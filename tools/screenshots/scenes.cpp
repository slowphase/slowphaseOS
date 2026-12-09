// Screenshot scenes for the slowphaseOS renderer. Each scene starts the real firmware
// (setup() and loop() from src/main.cpp) in a fresh process and drives it with
// scripted key presses; "shot" steps save what the panel shows at that moment.
#include "host/host_runtime.h"
#include <LittleFS.h>
#include <SD.h>
#include <WiFi.h>
#include <globals.h>
#include "core/settingsColor.h"
#include "core/theme.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <sys/wait.h>
#include <unistd.h>

void setup();
void loop();
void cardputerKeyboard(); // host/board_cardputer.cpp

using namespace scr;

struct Scene {
    std::function<void()> prepare; // runs before the firmware starts (device state)
    std::vector<HostStep> steps;
};

// A settings file as the firmware writes it, with the launcher layout chosen in
// Config > Menu Layout (1 Grid, 2 List). Keys left out take the firmware's defaults.
// The firmware reads it from the microSD card when one is inserted, else from flash.
static void writeConfig(int menuStyle, const char *colours = "") {
    char json[256];
    snprintf(json, sizeof json, "{\"mainMenuStyle\":%d,\"slowphaseGrid\":true,\"slowphaseMenuList\":true%s}", menuStyle, colours);
    for (fs::FS *fs : {(fs::FS *)&LittleFS, (fs::FS *)&SD}) {
        auto f = fs->open("/bruce.conf", "w");
        f.print(json);
        f.close();
    }
}
static void gridLauncher() { writeConfig(1); }
static void listLauncher() { writeConfig(2); }
// A colour preset from Config > Display & UI > UI Color (values from core/settingsColor.h).
static void colourPreset(uint16_t pri, uint16_t sec, uint16_t bg) {
    char c[160];
    snprintf(c, sizeof c, ",\"priColor\":\"%x\",\"secColor\":\"%x\",\"bgColor\":\"%x\",\"slowphaseColors\":%d", pri, sec, bg,
             SLOWPHASE_COLORS_VERSION);
    writeConfig(1, c);
}

// Joins step lists, so a scene reads as one sequence.
static std::vector<HostStep> seq(std::initializer_list<std::vector<HostStep>> parts) {
    std::vector<HostStep> out;
    for (auto &p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
static std::vector<HostStep> keys(std::initializer_list<const char *> ks, uint32_t gap = 150) {
    std::vector<HostStep> v;
    for (auto k : ks) { v.push_back(key(k)); v.push_back(idle(gap)); }
    return v;
}
extern std::string hostSshTranscript;          // fake_libssh.cpp
extern std::atomic<bool> hostSshDelivered;
static std::string g_updateDir;
static std::string g_sdExport; // where the firmware scene leaves the card for slowboot // SD update package (slowphaseOS.bin, .sha256, .sig, .sig2)
static void copyToCard(const std::string &from, const std::string &to) {
    FILE *in = fopen(from.c_str(), "rb");
    if (!in) { fprintf(stderr, "missing %s\n", from.c_str()); exit(2); }
    for (std::string dir = to.substr(0, to.rfind('/')); !dir.empty(); dir = dir.substr(0, dir.rfind('/'))) SD.mkdir(dir.c_str());
    auto f = SD.open(to.c_str(), "w");
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) f.write(buf, n);
    f.close();
    fclose(in);
}
static std::string g_firmwareImage = "slowphaseOS/.pio/build/m5stack-cardputer/firmware.bin";
static const std::vector<HostStep> kBooted = {idle(9000)}; // boot logo finished, launcher showing

static std::map<std::string, Scene> scenes() {
    std::map<std::string, Scene> s;
    // Boot logo, then the two launcher pages.
    s["launcher"] = {gridLauncher, seq({{idle(4000), shot("boot"), idle(5000), shot("launcher-01")},
                                        keys({"down", "down"}), {idle(400), shot("launcher-02")}})};
    s["launcher-list"] = {listLauncher, seq({kBooted, {shot("launcher-list")}})};
    // The optional Classic Bruce interface (Config > Display & UI > UI Style).
    s["classic"] = {[] { writeConfig(1, ",\"slowphaseUi\":false"); }, seq({kBooted, {shot("classic")}})};
    // Other colour presets.
    s["theme-cyan"] = {[] { colourPreset(UI_COLOR_CYAN_PRI, UI_COLOR_CYAN_SEC, UI_COLOR_CYAN_BG); },
                       seq({kBooted, keys({"right", "right"}), {idle(300), shot("theme-cyan")}})};
    s["theme-bruce"] = {[] { colourPreset(UI_COLOR_DEFAULT_PRI, UI_COLOR_DEFAULT_SEC, UI_COLOR_DEFAULT_BG); },
                        seq({kBooted, keys({"right", "right"}), {idle(300), shot("theme-bruce")}})};
    // Lab: menu, periodic table search, calculator and an equation solver.
    s["lab"] = {gridLauncher, seq({kBooted, keys({"right", "right", "ok"}), {idle(600), shot("lab-menu")},
                                   keys({"down", "down", "down", "ok"}), keys({"ok"}), {idle(400)}, typeText("ca"),
                                   {idle(600), shot("lab-periodic-table")}})};
    s["lab-calculator"] = {gridLauncher, seq({kBooted, keys({"right", "right", "ok", "down", "ok", "ok"}), {idle(400)},
                                              typeText("0.5*2*3^2"), keys({"ok"}), typeText("sin(30)"), keys({"ok"}),
                                              typeText("sqrt(2)"), keys({"ok"}), typeText("ans*10"),
                                              {idle(600), shot("lab-calculator")}})};
    s["lab-solver"] = {gridLauncher, seq({kBooted, keys({"right", "right", "ok"}), keys({"down", "down", "down", "down", "down", "ok"}),
                                          keys({"down", "down", "down", "down", "down", "ok"}), {idle(400)},
                                          keys({"ok"}), typeText("12"), keys({"ok"}), keys({"down", "ok"}), typeText("0.5"),
                                          keys({"ok"}), {idle(600), shot("lab-solver")}})};
    // Vitals.
    s["vitals"] = {gridLauncher, seq({kBooted, keys({"right", "ok"}), {idle(2500), shot("vitals")}})};
    // Config > Firmware with a microSD card inserted and the real build output in the
    // application slot: the first visit hashes it, then it is saved as the known-good copy.
    // With --update, the signed update package is on the card's incoming folder.
    auto firmwareCard = [] {
        gridLauncher();
        hostInsertSd(true);
        if (!g_updateDir.empty()) {
            hostSetFirmwareImage(g_updateDir + "/slowphaseOS.bin");
            for (const char *ext : {"", ".sha256", ".sig", ".sig2"})
                copyToCard(g_updateDir + "/slowphaseOS.bin" + ext, std::string("/slowphase/firmware/incoming/slowphaseOS.bin") + ext);
        } else {
            hostSetFirmwareImage(g_firmwareImage);
        }
    };
    // Config (launcher page 2) > Firmware; check the incoming package, then save the
    // running firmware as the known-good copy and return to the overview.
    const auto toFirmware = seq({kBooted, keys({"down", "down", "down", "right", "right", "ok"}), {idle(500)}, keys({"up", "up", "up", "ok"}),
                                 {idle(15000)}});
    s["firmware"] = {firmwareCard, seq({toFirmware, keys({"ok"}), {idle(20000), shot("firmware-check")}, keys({"ok"}), {idle(800)},
                                        keys({"down", "down", "ok"}), {idle(800)}, keys({"right", "ok"}), {idle(20000), shot("firmware-saved")},
                                        keys({"ok"}), {idle(800)}, keys({"up", "up"}), {idle(400), shot("firmware"),
                                        call([] { if (!g_sdExport.empty()) hostSdExport(g_sdExport); })}})};
    // SSH: saved hosts, then a session with a fictional host (documentation addresses,
    // RFC 5737). The "server" is a scripted transcript; nothing touches a network.
    auto sshSetup = [] {
        gridLauncher();
        WiFi.hostConnected = true;
        WiFi.hostMode = WIFI_MODE_STA;
        hostAllowTask("slowSSH");
        LittleFS.mkdir("/slowphase");
        LittleFS.mkdir("/slowphase/ssh");
        for (const char *p : {"/slowphase/ssh/id_ed25519", "/slowphase/ssh/id_ed25519.pub"}) {
            auto f = LittleFS.open(p, "w"); // placeholders: only their presence matters here
            f.print("renderer placeholder, not a key");
            f.close();
        }
        auto f = LittleFS.open("/slowphase/ssh_hosts.txt", "w");
        f.print("lab-pi\t192.0.2.10\t22\tdemo\tk\tuptime -p\tls\n"
                "pocket-nas\t192.0.2.24\t22\tdemo\tk\tdf -h /\n"
                "build-box\t198.51.100.7\t2222\tdemo\tp\n");
        f.close();
        hostSshTranscript =
            "Linux lab-pi 6.6.51-v8+ aarch64\r\n\r\n"
            "Last login: Sun Jun 14 10:12:31 2026\r\n"
            "demo@lab-pi:~ $ uptime -p\r\n"
            "up 12 days, 3 hours, 7 minutes\r\n"
            "demo@lab-pi:~ $ ls\r\n"
            "data  notes.txt  scripts  sensors\r\n"
            "demo@lab-pi:~ $ python3 sensors/read.py\r\n"
            "temperature  22.4 C\r\n"
            "humidity     41 %\r\n"
            "pressure     1013 hPa\r\n"
            "demo@lab-pi:~ $ ";
    };
    s["ssh"] = {sshSetup, seq({kBooted, keys({"ok"}), {idle(600), shot("ssh-hosts")}, keys({"ok"}), {idle(400)}, keys({"ok"}),
                               {until([] { return hostSshDelivered.load(); }), idle(1000), shot("ssh")}})};
    return s;
}

int main(int argc, char **argv) {
    std::string out = ".";
    std::vector<std::string> want;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--firmware") && i + 1 < argc) g_firmwareImage = argv[++i];
        else if (!strcmp(argv[i], "--update") && i + 1 < argc) g_updateDir = argv[++i];
        else if (!strcmp(argv[i], "--sd-export") && i + 1 < argc) g_sdExport = argv[++i];
        else if (!strcmp(argv[i], "--list")) { for (auto &kv : scenes()) printf("%s\n", kv.first.c_str()); return 0; }
        else want.push_back(argv[i]);
    }
    auto all = scenes();
    if (want.empty()) for (auto &kv : all) want.push_back(kv.first);
    int failures = 0;
    for (auto &name : want) {
        if (!all.count(name)) { fprintf(stderr, "unknown scene %s\n", name.c_str()); return 2; }
        fflush(stdout);
        const pid_t pid = fork(); // each scene gets a freshly started firmware
        if (pid == 0) {
            hostSetOutput(out);
            // Find where the 240x135 view sits in the panel's frame memory for the
            // firmware's rotation: after a full-screen fill the last address window is it.
            tft.init();
            tft.setRotation(ROTATION);
            tft.fillScreen(TFT_BLACK);
            hostCalibrate();
            if (all[name].prepare) all[name].prepare();
            cardputerKeyboard();
            hostRun(all[name].steps);
            setup();
            for (;;) loop();
        }
        int status = 0;
        waitpid(pid, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            fprintf(stderr, "scene %s failed (status %d)\n", name.c_str(), status);
            ++failures;
        }
    }
    return failures ? 1 : 0;
}
