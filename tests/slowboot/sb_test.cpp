// Host tests for slowboot's core logic: transaction records, situation assessment from
// flash facts, and preflight refusals. Uses the real shared firmware-store sources.
#include "tests/firmware/test_support.h"
#include "slowboot/src/sb_core.cpp"
#include "slowphaseOS/src/modules/slowphase/fw_tx.cpp"
#include <algorithm>

using namespace sb;

static bool has(const Assessment &a, Action x) { return std::find(a.actions.begin(), a.actions.end(), x) != a.actions.end(); }
static const uint32_t OTA0 = 0x6D0000;

static FlashFacts slowbootFlash(const std::string &img, bool selectedNone = true, ImgState st = ImgState::Valid) {
    FlashFacts f;
    f.layout.slowbootLayout = true; f.layout.hasFactory = f.layout.hasOta0 = f.layout.hasOtadata = true;
    f.layout.factoryAddr = 0x10000; f.layout.factorySize = 0x80000; f.layout.ota0Addr = 0x90000; f.layout.ota0Size = OTA0;
    f.layout.summary = "slowboot layout";
    f.selected = selectedNone ? OtaSel::None : OtaSel::Ota0; f.otadataBlank = selectedNone; f.state = st;
    if (!img.empty()) {
        auto r = check(img, OTA0);
        f.image.present = true; f.image.ok = r.ok; f.image.name = r.name; f.image.version = r.version;
        f.image.sha256 = shaHex(img); f.image.length = img.size();
    }
    return f;
}

static SdFacts sdFrom(MemFs &fs) {
    SdFacts sd; sd.card = true;
    Manifest m;
    if (readSlot(fs, Slot::Staged, m)) { sd.staged.exists = true; sd.staged.m = m; sd.staged.sig2 = imageSignature2(fs, m, "slowphaseOS", OTA0); }
    if (readSlot(fs, Slot::Current, m)) { sd.knownGood.exists = true; sd.knownGood.m = m; sd.knownGood.sig2 = imageSignature2(fs, m, "slowphaseOS", OTA0); }
    sd.tx = readTx(fs);
    return sd;
}

int main() {
    TestKey tk(unhex("b420460f452e285a386d5fd25897225e5c8e0c0a1ea8a74fefd7c9e3eedca70c"));
    setReleaseKey(tk.pk);
    releaseKeyForTests = &tk;

    // ---- transaction records: two copies, checksum, newest wins, damage tolerated ----
    {
        MemFs fs; fs.mkdir("/slowphase"); fs.mkdir(ROOT);
        assert(!readTx(fs).valid);
        TxRecord t; t.phase = Phase::Requested; t.sha256 = std::string(64, 'a'); t.version = "0.0.17";
        assert(writeTx(fs, t)); TxRecord r = readTx(fs); assert(r.valid && r.seq == 1 && r.phase == Phase::Requested);
        t.phase = Phase::Writing; assert(writeTx(fs, t)); r = readTx(fs); assert(r.seq == 2 && r.phase == Phase::Writing);
        assert(fs.exists(TX_A) && fs.exists(TX_B));
        t.phase = Phase::Written; assert(writeTx(fs, t)); r = readTx(fs); assert(r.seq == 3 && r.phase == Phase::Written);
        // the copy being written is damaged by a power cut: the previous record survives
        std::string &newest = fs.files[r.seq % 2 ? TX_A : TX_B];
        newest = newest.substr(0, newest.size() / 2);
        r = readTx(fs); assert(r.valid && r.seq == 2 && r.phase == Phase::Writing);
        // one flipped character anywhere is detected
        for (const char *path : {TX_A, TX_B}) { std::string &x = fs.files[path]; if (x.size() > 20) x[20] ^= 1; }
        assert(!readTx(fs).valid);
        TxRecord bad; std::string txt = formatTx(t); assert(parseTx(txt, bad));
        assert(!parseTx(txt + "extra=1\n", bad) && !parseTx("", bad) && !parseTx(txt.substr(0, txt.size() - 3), bad));
        std::string ph = txt; ph.replace(ph.find("phase=written"), 13, "phase=explode"); assert(!parseTx(ph, bad));
        // power cut during the write itself, at every step
        for (long cut = 0; cut < 6; ++cut) {
            MemFs f2; TxRecord a; a.phase = Phase::Requested; a.sha256 = std::string(64, 'b'); a.version = "1";
            assert(writeTx(f2, a)); a.phase = Phase::Writing; assert(writeTx(f2, a));
            f2.crashAfter = cut; f2.steps = 0; a.phase = Phase::Written;
            try { writeTx(f2, a); } catch (Crash &) {}
            f2.crashAfter = -1;
            TxRecord got = readTx(f2); assert(got.valid && (got.phase == Phase::Writing || got.phase == Phase::Written));
        }
    }
    puts("PASS: transaction records keep two checksummed copies; newest valid wins; partial writes and bit flips are survived or detected");

    // ---- assessment from flash facts ----
    const std::string v16 = makeImage("0.0.16", 200000, true, 9, 31), v17 = makeImage("0.0.17", 200000, true, 9, 32);
    MemFs fs;
    { MemSource run(v16, OTA0); putIncoming(fs, v16, shaHex(v16), true, true); assert(saveRunningAsKnownGood(fs, run, "t").ok); }
    putIncoming(fs, v17, shaHex(v17), true, true); assert(stageIncoming(fs, OTA0, "t").ok);
    SdFacts sd = sdFrom(fs);
    assert(sd.staged.sig2 == fwsig::Status::Valid && sd.knownGood.sig2 == fwsig::Status::Valid);

    { // Launcher layout: prototype, dry runs only
        FlashFacts f = slowbootFlash(v16); f.layout.slowbootLayout = false; f.layout.summary = "Launcher layout";
        Assessment a = assess(f, sd); assert(a.situation == Situation::Prototype && has(a, Action::InstallStaged) && !has(a, Action::StartSlowphase));
    }
    { // entered by hand, slowphaseOS fine
        Assessment a = assess(slowbootFlash(v16), sd);
        assert(a.situation == Situation::Idle && has(a, Action::StartSlowphase) && has(a, Action::InstallStaged));
        assert(!has(a, Action::RestoreKnownGood)); // known-good is what is installed
    }
    { // install requested by slowphaseOS
        TxRecord t; t.phase = Phase::Requested; t.sha256 = shaHex(v17); t.version = "0.0.17"; assert(writeTx(fs, t));
        Assessment a = assess(slowbootFlash(v16), sdFrom(fs));
        assert(a.situation == Situation::InstallRequested && has(a, Action::InstallStaged) && has(a, Action::StartSlowphase));
    }
    { // interrupted during the write: ota_0 incomplete
        TxRecord t; t.phase = Phase::Writing; t.sha256 = shaHex(v17); t.version = "0.0.17"; assert(writeTx(fs, t));
        std::string half = v17.substr(0, v17.size() / 2) + std::string(v17.size() / 2, '\xff');
        FlashFacts f = slowbootFlash(half);
        Assessment a = assess(f, sdFrom(fs));
        assert(a.situation == Situation::InterruptedInstall && has(a, Action::InstallStaged) && has(a, Action::RestoreKnownGood) && !has(a, Action::StartSlowphase));
        // same flash, but both SD records lost: still recoverable from flash facts
        fs.files.erase(TX_A); fs.files.erase(TX_B);
        a = assess(f, sdFrom(fs));
        assert(a.situation == Situation::InterruptedInstall && has(a, Action::RestoreKnownGood));
    }
    { // written completely but never activated
        TxRecord t; t.phase = Phase::Written; t.sha256 = shaHex(v17); t.version = "0.0.17"; assert(writeTx(fs, t));
        Assessment a = assess(slowbootFlash(v17), sdFrom(fs));
        assert(a.situation == Situation::WrittenNotActivated && has(a, Action::ActivateWritten));
    }
    { // failed first boot: never retried, restore offered
        TxRecord t; t.phase = Phase::Activated; t.sha256 = shaHex(v17); t.version = "0.0.17"; assert(writeTx(fs, t));
        for (ImgState st : {ImgState::Aborted, ImgState::Invalid, ImgState::PendingVerify}) {
            Assessment a = assess(slowbootFlash(v17, false, st), sdFrom(fs));
            assert(a.situation == Situation::FailedTrial && has(a, Action::RestoreKnownGood));
            assert(!has(a, Action::InstallStaged) && !has(a, Action::StartSlowphase)); // staged == the failed image
        }
        // Stage 5: the failed image is the known-good itself (e.g. the rollback test): restore still offered
        SdFacts same = sdFrom(fs);
        same.knownGood.m.sha256 = shaHex(v17);
        Assessment a = assess(slowbootFlash(v17, false, ImgState::Aborted), same);
        assert(a.situation == Situation::FailedTrial && has(a, Action::RestoreKnownGood) && !has(a, Action::StartSlowphase));
    }
    { // nothing valid installed, no SD card at all
        SdFacts none; none.card = false;
        Assessment a = assess(slowbootFlash(""), none);
        assert(a.situation == Situation::NoSlowphase && !has(a, Action::InstallStaged) && has(a, Action::Partitions));
    }
    puts("PASS: slowboot recognises prototype, idle, requested, interrupted (with and without SD records), written-not-activated, failed-trial and empty states; failed images are never offered again");

    // ---- preflight ----
    {
        Preflight p = preflight(fs, slowbootFlash(v16), Source::Staged);
        for (auto &c : p.checks) if (!c.ok) printf("  unexpected fail: %s: %s\n", c.label.c_str(), c.detail.c_str());
        assert(p.ok && p.image.version == "0.0.17" && p.plan.size() == 4);
        Preflight r = preflight(fs, slowbootFlash(v16), Source::KnownGood); assert(r.ok && r.image.version == "0.0.16");
        // prototype layout: every check runs, but the result is a refusal
        FlashFacts proto = slowbootFlash(v16); proto.layout.slowbootLayout = false; proto.layout.summary = "Launcher layout";
        assert(!preflight(fs, proto, Source::Staged).ok);
    }
    auto refusedBy = [](const Preflight &p, const std::string &label) {
        for (auto &c : p.checks) if (c.label == label) return !c.ok;
        return false;
    };
    { // staged image corrupted on SD
        MemFs f2 = fs; Manifest st; assert(readSlot(f2, Slot::Staged, st));
        f2.files[std::string(ROOT) + "/" + st.file][1000] ^= 1;
        Preflight p = preflight(f2, slowbootFlash(v16), Source::Staged); assert(!p.ok && refusedBy(p, "image intact"));
    }
    { // known-good corrupted: install refused before anything is erased
        MemFs f2 = fs; Manifest kg; assert(readSlot(f2, Slot::Current, kg));
        f2.files[std::string(ROOT) + "/" + kg.file][5000] ^= 1;
        Preflight p = preflight(f2, slowbootFlash(v16), Source::Staged); assert(!p.ok && refusedBy(p, "known-good recovery image"));
    }
    { // no .sig2 for the staged image
        MemFs f2 = fs; Manifest st; assert(readSlot(f2, Slot::Staged, st)); f2.files.erase(sig2PathFor(st.sha256));
        Preflight p = preflight(f2, slowbootFlash(v16), Source::Staged); assert(!p.ok && refusedBy(p, "signature (format 2)"));
    }
    { // .sig2 replaced by one for a slowboot image
        MemFs f2 = fs; Manifest st; assert(readSlot(f2, Slot::Staged, st));
        f2.files[sig2PathFor(st.sha256)] = tk.sig2Text(st.sha256, st.version, st.size, "slowboot");
        Preflight p = preflight(f2, slowbootFlash(v16), Source::Staged); assert(!p.ok && refusedBy(p, "signature (format 2)"));
    }
    { // no known-good saved at all
        MemFs f2 = fs; f2.files.erase(manifestPath(Slot::Current));
        Preflight p = preflight(f2, slowbootFlash(v16), Source::Staged); assert(!p.ok && refusedBy(p, "known-good recovery image"));
    }
    { // slot too small
        FlashFacts small = slowbootFlash(v16); small.layout.ota0Size = 0x20000;
        Preflight p = preflight(fs, small, Source::Staged); assert(!p.ok && refusedBy(p, "fits the slot"));
    }
    puts("PASS: preflight refuses a corrupted staged image, a corrupted or missing known-good, a missing or wrong-type format 2 signature, a too-small slot and the prototype layout");
}
