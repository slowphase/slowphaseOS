// Screenshot scenes for slowboot, the recovery program. It runs slowboot's own setup()
// and loop() (slowboot/src/sb_main.cpp) against the emulated panel, with key presses
// delivered as keyboard-controller events and the microSD card loaded from a folder.
#include "host_runtime.h"
#include <SD.h>
#include <cstdio>
#include <cstring>
#include <deque>
#include <map>
#include <sys/wait.h>
#include <unistd.h>

void setup();
void loop();

using namespace scr;

// ---- keyboard: TCA8418 events for the keys slowboot reads (sb_main.cpp readKey) ----
static std::deque<int> g_events;
int hostTcaAvailable() { return (int)g_events.size(); }
int hostTcaGetEvent() {
    if (g_events.empty()) return 0;
    const int e = g_events.front();
    g_events.pop_front();
    return e;
}
// Inverse of slowboot's key decoding: physical row/column -> controller key number.
static int eventFor(int row, int col) {
    const int t = col >> 1, u = row + ((col & 1) << 2) + 1;
    return 0x80 | (t * 10 + u);
}
static void press(const std::string &k) {
    if (k == "up") g_events.push_back(eventFor(2, 11));        // ';'
    else if (k == "down") g_events.push_back(eventFor(3, 11)); // '.'
    else if (k == "ok") g_events.push_back(eventFor(2, 13));   // Enter
    else if (k == "back") g_events.push_back(eventFor(0, 0));  // '`'
    else { fprintf(stderr, "renderer: unknown key '%s'\n", k.c_str()); exit(2); }
}
static bool busy() { return !g_events.empty(); }

static std::string g_card; // folder with the microSD card's files (written by the slowphaseOS firmware scene)

static std::map<std::string, std::vector<HostStep>> scenes() {
    std::map<std::string, std::vector<HostStep>> s;
    // Normal entry (Config > Firmware > Open slowboot): the start-up check of the installed
    // firmware, then the main menu.
    s["slowboot"] = {idle(30000), shot("slowboot"), key("down"), key("down"), key("down"), key("ok"), idle(1500),
                     shot("slowboot-details")};
    return s;
}

int main(int argc, char **argv) {
    std::string out = ".", firmware;
    std::vector<std::string> want;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!strcmp(argv[i], "--card") && i + 1 < argc) g_card = argv[++i];
        else if (!strcmp(argv[i], "--firmware") && i + 1 < argc) firmware = argv[++i];
        else want.push_back(argv[i]);
    }
    auto all = scenes();
    if (want.empty()) for (auto &kv : all) want.push_back(kv.first);
    int failures = 0;
    for (auto &name : want) {
        if (!all.count(name)) { fprintf(stderr, "unknown scene %s\n", name.c_str()); return 2; }
        fflush(stdout);
        const pid_t pid = fork();
        if (pid == 0) {
            hostSetOutput(out);
            if (!firmware.empty()) hostSetFirmwareImage(firmware);
            if (!g_card.empty()) { hostInsertSd(true); SD.mounted = true; hostSdImport(g_card); }
            hostSetKeyHandlers(press, busy);
            hostRun(all[name]);
            setup();
            hostCalibrate(); // setup() filled the whole screen: its address window is the view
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
