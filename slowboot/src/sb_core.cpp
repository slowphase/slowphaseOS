#include "sb_core.h"

#include "fw_image.h"
#include "fw_sha256.h"
#include <stdio.h>

namespace sb {
namespace {
std::string imagePath(const fwstore::Manifest &m) { return std::string(fwstore::ROOT) + "/" + m.file; }

// Reads an SD image in full: SHA-256 and the ESP image checks in one pass.
FwImageReport checkFile(FwFs &fs, const std::string &path, uint32_t slotBytes, const fwstore::Progress &progress,
                        const char *stage) {
    FwImageChecker c(slotBytes);
    auto f = fs.open(path, false);
    if (!f) return c.finish();
    const int64_t total = fs.size(path);
    static uint8_t buf[4096]; // off the stack (device main task)
    uint32_t done = 0;
    size_t n;
    while ((n = f->read(buf, sizeof buf)) > 0) {
        c.consume(buf, n);
        done += n;
        if (progress) progress(done, (uint32_t)(total > 0 ? total : done), stage);
    }
    f->close();
    return c.finish();
}

std::string kb(uint32_t bytes) {
    char b[24];
    snprintf(b, sizeof b, "%lu KB", (unsigned long)(bytes / 1024));
    return b;
}
std::string hexAddr(uint32_t a) {
    char b[16];
    snprintf(b, sizeof b, "0x%06lX", (unsigned long)a);
    return b;
}
bool sameImage(const Ota0Image &img, const std::string &sha) { return img.present && !sha.empty() && img.sha256 == sha; }
} // namespace


const char *situationTitle(Situation s) {
    switch (s) {
    case Situation::Prototype: return "Prototype (Launcher layout)";
    case Situation::FailedTrial: return "Update failed its first boot";
    case Situation::InterruptedInstall: return "Install was interrupted";
    case Situation::WrittenNotActivated: return "Update written, not activated";
    case Situation::InstallRequested: return "Install requested";
    case Situation::NoSlowphase: return "No working slowphaseOS";
    case Situation::Idle: return "slowphaseOS is installed";
    }
    return "?";
}

const char *actionLabel(Action a) {
    switch (a) {
    case Action::StartSlowphase: return "Start slowphaseOS";
    case Action::InstallStaged: return "Install staged update";
    case Action::RestoreKnownGood: return "Restore known-good";
    case Action::ActivateWritten: return "Activate written update";
    case Action::VerifyCopies: return "Verify SD copies";
    case Action::Partitions: return "Partition table";
    case Action::Details: return "Details";
    }
    return "?";
}

Assessment assess(const FlashFacts &f, const SdFacts &sd) {
    Assessment a;
    const Ota0Image &img = f.image;
    const bool ota0Ok = img.ok;
    const bool stagedUsable = sd.staged.exists;
    const bool kgUsable = sd.knownGood.exists && sd.knownGood.sig2 == fwsig::Status::Valid;

    a.lines.push_back("Layout: " + f.layout.summary);
    if (img.present)
        a.lines.push_back("Installed: " + (img.name.empty() ? std::string("unknown") : img.name + " " + img.version) +
                          (ota0Ok ? "" : " (NOT valid)"));
    else
        a.lines.push_back("Installed: nothing valid in the slowphaseOS slot");
    if (!sd.card) a.lines.push_back("SD card: not found (install and restore need it)");
    else {
        a.lines.push_back("Staged: " + (sd.staged.exists ? sd.staged.m.version + " (" + fwsig::statusText(sd.staged.sig2) + ")" : "none"));
        a.lines.push_back("Known-good: " + (sd.knownGood.exists ? sd.knownGood.m.version + " (" + fwsig::statusText(sd.knownGood.sig2) + ")" : "none"));
    }
    if (sd.tx.valid) a.lines.push_back(std::string("Last record: ") + phaseName(sd.tx.phase) + " " + sd.tx.version);
    else if (sd.card) a.lines.push_back("Last record: none or unreadable (flash state used)");

    auto add = [&](Action x) { a.actions.push_back(x); };

    if (!f.layout.slowbootLayout) {
        a.situation = Situation::Prototype;
        a.lines.push_back("Running as an ordinary app. Every action is a dry run: nothing is written.");
        if (stagedUsable) add(Action::InstallStaged);
        if (sd.knownGood.exists) add(Action::RestoreKnownGood);
        add(Action::VerifyCopies);
        add(Action::Partitions);
        add(Action::Details);
        return a;
    }

    const bool trialFailed = f.state == ImgState::Aborted || f.state == ImgState::Invalid ||
                             f.state == ImgState::PendingVerify; // pending while slowboot runs = it never validated
    const bool txMentionsWrite = sd.tx.valid && (sd.tx.phase == Phase::Writing || sd.tx.phase == Phase::Written);

    if (trialFailed && img.present) {
        a.situation = Situation::FailedTrial;
        a.lines.push_back("slowphaseOS " + img.version + " did not pass its first-boot check. It will not be retried.");
        // Known-good is offered even when it is the same image: it has worked before, the failure may
        // be the deliberate rollback test, and the user still confirms. Never retried automatically.
        if (kgUsable) add(Action::RestoreKnownGood);
        if (stagedUsable && !sameImage(img, sd.staged.m.sha256)) add(Action::InstallStaged); // a different update only
    } else if (f.selected == OtaSel::None && sd.staged.exists && ota0Ok && sameImage(img, sd.staged.m.sha256) &&
               sd.tx.valid && sd.tx.phase == Phase::Written && sd.tx.sha256 == sd.staged.m.sha256) {
        a.situation = Situation::WrittenNotActivated;
        a.lines.push_back("The new image is complete in flash but was never activated.");
        add(Action::ActivateWritten);
        add(Action::InstallStaged);
        if (kgUsable) add(Action::RestoreKnownGood);
    } else if (f.selected == OtaSel::None && !ota0Ok && (txMentionsWrite || img.present)) {
        a.situation = Situation::InterruptedInstall;
        a.lines.push_back("The slowphaseOS slot is incomplete, probably an interrupted write.");
        if (stagedUsable) add(Action::InstallStaged);
        if (kgUsable) add(Action::RestoreKnownGood);
    } else if (!ota0Ok) {
        a.situation = Situation::NoSlowphase;
        if (stagedUsable) add(Action::InstallStaged);
        if (kgUsable) add(Action::RestoreKnownGood);
    } else if (sd.tx.valid && sd.tx.phase == Phase::Requested && sd.staged.exists && sd.tx.sha256 == sd.staged.m.sha256) {
        a.situation = Situation::InstallRequested;
        a.lines.push_back("slowphaseOS asked to install " + sd.staged.m.version + ". Nothing has been written yet.");
        add(Action::InstallStaged);
        add(Action::StartSlowphase);
    } else {
        a.situation = Situation::Idle;
        add(Action::StartSlowphase);
        if (stagedUsable) add(Action::InstallStaged);
        if (kgUsable && !sameImage(img, sd.knownGood.m.sha256)) add(Action::RestoreKnownGood);
    }
    add(Action::VerifyCopies);
    add(Action::Partitions);
    add(Action::Details);
    return a;
}

Preflight preflight(FwFs &fs, const FlashFacts &f, Source src, fwstore::Progress progress) {
    Preflight p;
    auto check = [&](const std::string &label, bool ok, const std::string &detail) { p.checks.push_back({label, ok, detail}); };
    const uint32_t slot = f.layout.ota0Size;

    check("slowboot layout", f.layout.slowbootLayout,
          f.layout.slowbootLayout ? f.layout.summary : "not the slowboot layout (" + f.layout.summary + ")");

    fwstore::Manifest m, kg;
    const bool haveSrc = fwstore::readSlot(fs, src == Source::Staged ? fwstore::Slot::Staged : fwstore::Slot::Current, m);
    check("image record", haveSrc, haveSrc ? m.version + ", " + kb(m.size) : "no valid record for this image");
    if (haveSrc) {
        p.image = m;
        const FwImageReport r = checkFile(fs, imagePath(m), slot ? slot : 0xFFFFFFFF, progress, "Checking image");
        check("image intact", r.fileSha256 == m.sha256, r.fileSha256 == m.sha256 ? "SHA-256 matches" : "SHA-256 differs from its record");
        check("image valid", r.ok && r.name == "slowphaseOS" && r.version == m.version,
              r.ok ? r.name + " " + r.version : (r.error.empty() ? std::string("not a valid image") : r.error));
        fwsig::Signature2 s2;
        const fwsig::Status st = fwstore::imageSignature2(fs, m, "slowphaseOS", slot, &s2);
        check("signature (format 2)", st == fwsig::Status::Valid, fwsig::statusText(st));
        check("fits the slot", slot > 0 && m.size <= slot, kb(m.size) + " of " + kb(slot));
    }

    // A signed, intact known-good image must exist before anything is erased.
    const bool haveKg = fwstore::readSlot(fs, fwstore::Slot::Current, kg);
    if (!haveKg) {
        check("known-good recovery image", false, "none saved: save a signed known-good first");
    } else {
        bool kgIntact = true;
        if (!(src == Source::KnownGood && haveSrc && kg.sha256 == m.sha256)) { // already read in full above
            const FwImageReport r = checkFile(fs, imagePath(kg), slot ? slot : 0xFFFFFFFF, progress, "Checking known-good");
            kgIntact = r.fileSha256 == kg.sha256 && r.ok;
        }
        const fwsig::Status st = fwstore::imageSignature2(fs, kg, "slowphaseOS", slot);
        check("known-good recovery image", kgIntact && st == fwsig::Status::Valid,
              kg.version + (kgIntact ? ", intact, " : ", DAMAGED, ") + fwsig::statusText(st));
    }

    check("boot selection", true,
          f.otadataBlank ? "already cleared" : "would be cleared first, then both sectors checked blank");

    p.ok = true;
    for (const auto &c : p.checks) p.ok = p.ok && c.ok;
    if (haveSrc) {
        p.plan.push_back(f.otadataBlank ? "Boot selection is already clear" : "Clear the boot selection (otadata) and read both sectors back");
        p.plan.push_back("Write " + std::to_string(m.size) + " bytes to the slowphaseOS slot at " + hexAddr(f.layout.ota0Addr) +
                         " (esp_ota_begin/write/end)");
        p.plan.push_back("Read back " + std::to_string(m.size) + " bytes and compare SHA-256 with the signed record");
        p.plan.push_back("Activate the slowphaseOS slot and restart into its first-boot check");
    }
    return p;
}

} // namespace sb
