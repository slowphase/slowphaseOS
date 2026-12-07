#include "firmware_menu.h"

#include "fw_arduino.h"
#include "fw_store.h"
#include "fw_trial.h"
#include "fw_tx.h"
#include "slowboot_entry.h"
#include "slowphase_ui.h"
#include "text_wrap.h"
#include "slowphase_release_key.h"
#include "slowphase_version.h"
#include "core/display.h"
#include "core/sd_functions.h"
#include <globals.h>

extern "C" const char slowphase_identity[];

namespace {
using namespace fwstore;

struct RunningState {
    bool checked = false;
    bool identityOk = false;
    std::string sha;
    std::string version;
};
RunningState running; // computed once per boot (hashing takes a few seconds)

// ---- screens (slowphaseUI, UI-2) ----
constexpr const char *TITLE = "FIRMWARE";

void resetProgress() { spui::progressReset(); }

void drawProgress(uint32_t done, uint32_t total, const char *stage) { spui::progress(TITLE, stage, done, total); }

void showLines(const char *, const std::vector<std::string> &lines) {
    std::vector<spui::Line> out;
    for (const auto &l : lines) out.push_back({"", l});
    spui::report(TITLE, -1, "", out);
}

// Install hand-over (docs/SLOWBOOT.md 5.2 step 2): record the request, then restart into
// slowboot, which re-checks everything and asks for confirmation before writing anything.
void requestInstall(FwFs &fs, const Manifest &m, bool hasKnownGood) {
    if (!hasKnownGood) {
        showLines("Install", {"Save a known-good first.", "slowboot only installs when it has a signed, intact known-good copy to recover with."});
        return;
    }
    if (!spui::confirm("Install", "Install " + m.version + "? The Cardputer restarts into slowboot, which checks everything again and asks you to confirm.", "Restart"))
        return;
    sb::TxRecord t;
    t.phase = sb::Phase::Requested;
    t.sha256 = m.sha256;
    t.version = m.version;
    if (!sb::writeTx(fs, t)) { showLines("Install", {"Could not write the install request to the SD card."}); return; }
    showLines("slowboot", {restartIntoSlowboot()}); // only returns on error
}

void reportResult(const char *, const Result &r) { // every result keeps the FIRMWARE title
    std::vector<spui::Line> lines;
    if (r.report.fileBytes) {
        lines.push_back({"Version", r.report.version.empty() ? std::string("unknown") : r.report.version});
        lines.push_back({"Integrity", r.report.structureOk ? "image valid" : "FAILED", r.report.structureOk ? 1 : -1,
                         r.report.structureOk ? spui::TEXT : spui::ERROR});
        lines.push_back({"Identity", r.report.identityOk ? r.report.name : "not slowphaseOS", r.report.identityOk ? 1 : -1,
                         r.report.identityOk ? spui::TEXT : spui::ERROR});
        const bool sigOk = r.sig == fwsig::Status::Valid;
        lines.push_back({"Signature", sigOk ? "release key " + std::string(SLOWPHASE_RELEASE_KEY_ID).substr(0, 8) : std::string(fwsig::statusText(r.sig)),
                         sigOk ? 1 : -1, sigOk ? spui::TEXT : spui::WARNING});
        lines.push_back({"SHA-256", r.report.fileSha256.substr(0, 16) + "...", 0, spui::MUTED});
    }
    spui::report(TITLE, r.ok ? 1 : 0, r.message, lines);
}

bool confirm(const char *, const std::string &question, const char *yesLabel, bool danger = false) {
    return spui::confirm(TITLE, question, yesLabel, danger);
}

struct StatusRow {
    const char *label;
    std::string value;
    uint16_t colour;
};

void drawStatusCard(void *ctx) {
    const auto &rows = *static_cast<const std::vector<StatusRow> *>(ctx);
    spui::card(4, 16, 232, 46);
    int y = 19;
    for (const auto &r : rows) {
        spui::label(10, y, r.label, spui::SURFACE);
        char v[28];
        snprintf(v, sizeof(v), "%.25s", r.value.c_str());
        spui::textRight(230, y, v, r.colour, spui::SURFACE);
        y += 11;
    }
}

void checkRunning(RunningFwSource &src) {
    if (running.checked) return;
    FwImageChecker checker(src.slotBytes());
    uint8_t buf[4096];
    bool readOk = src.length() > 0;
    for (uint32_t off = 0; readOk && off < src.length();) {
        const size_t n = src.length() - off < sizeof(buf) ? src.length() - off : sizeof(buf);
        readOk = src.read(off, buf, n);
        if (readOk) checker.consume(buf, n);
        off += n;
        drawProgress(off, src.length(), "Checking running firmware");
    }
    const FwImageReport r = checker.finish();
    running.checked = readOk;
    running.identityOk = readOk && r.ok;
    running.sha = readOk ? r.fileSha256 : "";
    running.version = r.version.empty() ? SLOWPHASE_VERSION : r.version;
}

std::string signedWord(const Manifest &m) {
    return m.authenticated == "yes" ? ", signed" : ", unsigned";
}
} // namespace

void showSlowphaseFirmware() {
    setReleaseKey(SLOWPHASE_RELEASE_PUBKEY);
    RunningFwSource src;
    int sel = 0;
    while (!returnToMenu) {
        const bool sd = setupSdCard();
        SdFwFs fs;
        if (sd) collectGarbage(fs); // finish or drop anything an interrupted operation left
        resetProgress();
        checkRunning(src);
        Manifest staged, cur;
        const bool hasStaged = sd && readSlot(fs, Slot::Staged, staged);
        const bool hasCur = sd && readSlot(fs, Slot::Current, cur);
        const bool runningIsKnownGood = hasCur && running.checked && cur.sha256 == running.sha;

        std::vector<StatusRow> status = {
            {"Running", running.version, spui::TEXT},
            {"Known-good", !sd ? "no SD card" : hasCur ? cur.version + signedWord(cur) : "none saved", hasCur ? spui::TEXT : spui::MUTED},
            {"Status", runningIsKnownGood ? "running is known-good" : hasCur ? "running not confirmed" : "no known-good yet",
             runningIsKnownGood ? spui::SUCCESS : spui::WARNING},
            {"Staged", !sd ? "no SD card" : hasStaged ? staged.version + signedWord(staged) : "none", hasStaged ? spui::TEXT : spui::MUTED},
        };
        std::vector<spui::MenuItem> items;
        if (sd) {
            items.push_back({"Check incoming", "", 1});
            items.push_back({"Stage incoming", "", 2});
            if (running.identityOk && !runningIsKnownGood) items.push_back({"Save known-good", "", 3});
            if (hasStaged && slowbootLayoutPresent()) items.push_back({"Install staged", staged.version, 7});
            if (hasStaged) items.push_back({"Discard staged", "", 4});
            items.push_back({"Verify SD copies", "", 5});
        }
        if (slowbootLayoutPresent()) items.push_back({"Open slowboot", "", 6});
        if (sd && slowbootLayoutPresent() && hasCur && !slowphaseTrialPending()) items.push_back({"Test rollback", "", 8});
        items.push_back({"Back", "", -1});

        spui::MenuSpec spec;
        spec.title = TITLE;
        spec.status = slowphaseTrialPending() ? "trial: checking" : slowbootLayoutPresent() ? "install: slowboot" : "install: later";
        if (slowphaseTrialPending()) spec.statusColour = spui::WARNING;
        spec.top = 65;
        spec.rows = 3;
        spec.above = drawStatusCard;
        spec.ctx = &status;
        const int choice = spui::menu(spec, items, sel);
        if (choice < 0) break;

        resetProgress(); // every operation starts on a fresh progress screen
        const uint32_t slot = src.slotBytes();
        if (choice == 1) {
            reportResult("Check incoming", checkIncoming(fs, slot, drawProgress));
        } else if (choice == 2) {
            const Result r = stageIncoming(fs, slot, fwNowString(), drawProgress);
            reportResult("Stage incoming", r);
            if (r.ok && slowbootLayoutPresent()) requestInstall(fs, r.manifest, hasCur); // offers it now
        } else if (choice == 7) {
            requestInstall(fs, staged, hasCur);
        } else if (choice == 8) {
            if (spui::confirm("Test rollback", "The next first start after a slowboot install will deliberately fail its check, so the "
                              "Cardputer goes back to slowboot by itself (about a minute). Then choose Restore known-good. Arm it?", "Arm", true)) {
                showLines("Test rollback", {slowphaseTrialArmTest() ? "Armed. Now install (or restore) through slowboot to try it."
                                                                    : "Could not write the marker to the SD card."});
            }
        } else if (choice == 3) {
            std::string q = "Save the running firmware (" + running.version +
                            ") as known-good? Only do this if it has been working well.";
            if (hasCur) q += " The current known-good (" + cur.version + ") becomes previous.";
            if (confirm("Save known-good", q, "Save")) {
                resetProgress();
                reportResult("Save known-good", saveRunningAsKnownGood(fs, src, fwNowString(), drawProgress));
            }
        } else if (choice == 4) {
            if (confirm("Discard staged", "Discard the staged update (" + staged.version + ")? The incoming files are not touched.", "Discard", true)) {
                reportResult("Discard staged", discardStaged(fs));
            }
        } else if (choice == 6) {
            if (confirm("slowboot", "Restart into slowboot? It checks your firmware and SD copies. Choose Start slowphaseOS there to come back.", "Restart")) {
                showLines("slowboot", {restartIntoSlowboot()}); // only returns on error
            }
        } else if (choice == 5) {
            std::vector<spui::Line> lines;
            bool allOk = true;
            for (Slot s : {Slot::Staged, Slot::Current, Slot::Previous}) {
                Manifest m;
                if (!readSlot(fs, s, m)) { lines.push_back({slotName(s), "none", 0, spui::MUTED}); continue; }
                resetProgress();
                const bool ok = verifySlotImage(fs, s, drawProgress);
                const fwsig::Status sg = manifestSignature(m);
                const bool sigOk = sg == fwsig::Status::Valid;
                lines.push_back({slotName(s), m.version + (ok ? " intact" : " DAMAGED") +
                                                  (sigOk ? ", signature OK" : sg == fwsig::Status::Missing ? ", unsigned" : ", SIGNATURE BAD"),
                                 ok && sigOk ? 1 : -1, ok && sigOk ? spui::TEXT : spui::ERROR});
                const fwsig::Status s2 = imageSignature2(fs, m, "slowphaseOS", src.slotBytes());
                lines.push_back({"  slowboot", s2 == fwsig::Status::Valid ? "ready" : fwsig::statusText(s2), 0,
                                 s2 == fwsig::Status::Valid ? spui::SUCCESS : spui::WARNING});
                allOk = allOk && ok && sigOk;
            }
            lines.push_back({"Release key", SLOWPHASE_RELEASE_KEY_ID, 0, spui::MUTED});
            lines.push_back({"", std::string("Build ID: ") + slowphase_identity, 0, spui::MUTED});
            spui::report(TITLE, allOk ? 1 : 0, allOk ? "SD copies intact and signed" : "Some SD copies have problems", lines);
        }
    }
    returnToMenu = false;
}
