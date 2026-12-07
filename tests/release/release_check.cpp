// Release check: runs the REAL release files through the same firmware-store, signature and
// slowboot code the devices run (compiled for the host), with the public key from
// slowphaseOS/include/slowphase_release_key.h. Nothing here touches hardware.
//
// Usage: release_check <dir containing slowphaseOS.bin(.sha256/.sig/.sig2) and slowboot.bin(.sig2)> <version>
//
// What it shows (host-tested, not hardware-tested):
//  - slowphaseOS accepts the update package: Check incoming, Stage incoming, Save known-good
//    (authenticated, with the slowboot signature kept beside the image)
//  - slowboot's preflight accepts the staged update and the known-good copy
//  - slowboot's situation assessment offers "Start slowphaseOS" after a fresh USB install
//    (boot selection blank, no SD card) and "Restore known-good" after a failed first boot
//  - the slowboot image carries a valid format 2 signature of type slowboot that cannot be
//    used as a slowphaseOS image, and a one-bit change to any image is refused
#include "tests/firmware/test_support.h"
#include "slowboot/src/sb_core.cpp"
#include "slowphaseOS/src/modules/slowphase/fw_tx.cpp"
#include "slowphaseOS/include/slowphase_release_key.h"
#include <algorithm>

using namespace sb;
static const uint32_t OTA0 = 0x6D0000, FACTORY = 0xA0000;
static int checks = 0;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAILED: %s (line %d)\n", #x, __LINE__); return 1; } ++checks; } while (0)

static std::string slurp(const std::string &p) {
    std::ifstream f(p, std::ios::binary);
    if (!f) { fprintf(stderr, "missing %s\n", p.c_str()); exit(1); }
    std::stringstream ss; ss << f.rdbuf(); return ss.str();
}
static bool has(const Assessment &a, Action x) { return std::find(a.actions.begin(), a.actions.end(), x) != a.actions.end(); }

static FlashFacts flash(const std::string &img, bool otadataBlank, ImgState st) {
    FlashFacts f;
    f.layout.slowbootLayout = true; f.layout.hasFactory = f.layout.hasOta0 = f.layout.hasOtadata = true;
    f.layout.factoryAddr = 0x10000; f.layout.factorySize = FACTORY; f.layout.ota0Addr = 0xB0000; f.layout.ota0Size = OTA0;
    f.layout.summary = "slowboot layout";
    f.selected = otadataBlank ? OtaSel::None : OtaSel::Ota0; f.otadataBlank = otadataBlank; f.state = st;
    auto r = check(img, OTA0, 4096);
    f.image.present = true; f.image.ok = r.ok && r.name == "slowphaseOS"; f.image.name = r.name; f.image.version = r.version;
    f.image.sha256 = shaHex(img); f.image.length = img.size();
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

int main(int argc, char **argv) {
    if (argc != 3) { fprintf(stderr, "usage: release_check <dir> <version>\n"); return 2; }
    const std::string dir = argv[1], version = argv[2];
    setReleaseKey(SLOWPHASE_RELEASE_PUBKEY);
    CHECK(fwsig::keyId(SLOWPHASE_RELEASE_PUBKEY) == SLOWPHASE_RELEASE_KEY_ID);

    const std::string app = slurp(dir + "/slowphaseOS.bin"), sha = slurp(dir + "/slowphaseOS.bin.sha256");
    const std::string sig = slurp(dir + "/slowphaseOS.bin.sig"), sig2 = slurp(dir + "/slowphaseOS.bin.sig2");
    const std::string sb = slurp(dir + "/slowboot.bin"), sbSig2 = slurp(dir + "/slowboot.bin.sig2");

    // The image itself
    auto rep = check(app, OTA0, 4096);
    CHECK(rep.ok && rep.name == "slowphaseOS" && rep.version == version);
    CHECK(app.size() <= OTA0);
    puts("PASS: slowphaseOS.bin is a valid ESP32-S3 slowphaseOS image of the expected version that fits the 0x6D0000 slot");

    // slowphaseOS: Check incoming, Stage incoming (as after a WebUI or SD card upload)
    MemFs fs;
    fs.files[INCOMING_BIN] = app; fs.files[INCOMING_SHA] = sha; fs.files[INCOMING_SIG] = sig; fs.files[INCOMING_SIG2] = sig2;
    auto chk = checkIncoming(fs, OTA0);
    CHECK(chk.ok && chk.sig == fwsig::Status::Valid);
    auto st = stageIncoming(fs, OTA0, "release-check");
    CHECK(st.ok && st.sig == fwsig::Status::Valid && st.sig2 == fwsig::Status::Valid);
    puts("PASS: slowphaseOS accepts the update package (SHA-256 file, format 1 and format 2 signatures) and stages it");

    // slowphaseOS: Save known-good of the running image (installed by USB from the same file)
    MemSource running(app, OTA0);
    auto kg = saveRunningAsKnownGood(fs, running, "release-check");
    Manifest cur;
    CHECK(kg.ok && readSlot(fs, Slot::Current, cur) && cur.authenticated == "yes" && cur.sha256 == shaHex(app));
    CHECK(imageSignature2(fs, cur, "slowphaseOS", OTA0) == fwsig::Status::Valid);
    CHECK(verifySlotImage(fs, Slot::Current));
    puts("PASS: Save known-good with the release files in incoming/ gives an authenticated known-good with its slowboot signature");

    // slowboot: preflight for the staged update and for the known-good copy
    const FlashFacts installed = flash(app, false, ImgState::Valid);
    Preflight p1 = preflight(fs, installed, Source::Staged);
    for (auto &c : p1.checks) if (!c.ok) fprintf(stderr, "  staged check failed: %s: %s\n", c.label.c_str(), c.detail.c_str());
    CHECK(p1.ok);
    Preflight p2 = preflight(fs, installed, Source::KnownGood);
    for (auto &c : p2.checks) if (!c.ok) fprintf(stderr, "  known-good check failed: %s: %s\n", c.label.c_str(), c.detail.c_str());
    CHECK(p2.ok);
    puts("PASS: slowboot's preflight accepts the staged update and the known-good copy (layout, SHA-256, image, format 2 signature, fit)");

    // slowboot situations
    SdFacts noCard; // fresh USB install: boot selection blank, nothing on SD
    Assessment fresh = assess(flash(app, true, ImgState::Unknown), noCard);
    CHECK(fresh.situation == Situation::Idle && has(fresh, Action::StartSlowphase));
    Assessment failed = assess(flash(app, false, ImgState::Aborted), sdFrom(fs));
    CHECK(failed.situation == Situation::FailedTrial && has(failed, Action::RestoreKnownGood) && !has(failed, Action::StartSlowphase));
    Assessment failedNoKg = assess(flash(app, false, ImgState::Aborted), noCard);
    CHECK(failedNoKg.situation == Situation::FailedTrial && !has(failedNoKg, Action::RestoreKnownGood));
    puts("PASS: after a fresh USB install slowboot offers Start slowphaseOS; after a failed first boot it offers Restore known-good only when a signed known-good is on the SD card");

    // slowboot image signature
    fwsig::Signature2 s2;
    const fwsig::Expect2 sbExpect{"slowboot", FACTORY};
    CHECK(fwsig::parse2(sbSig2, s2) && s2.type == "slowboot");
    CHECK(fwsig::check2(sbSig2, SLOWPHASE_RELEASE_PUBKEY, sbExpect, shaHex(sb), s2.version, sb.size()) == fwsig::Status::Valid);
    CHECK(fwsig::check2(sbSig2, SLOWPHASE_RELEASE_PUBKEY, fwsig::Expect2{"slowphaseOS", OTA0}, shaHex(sb), s2.version, sb.size()) == fwsig::Status::WrongType);
    CHECK(sb.size() <= FACTORY * 85 / 100 && sb.find("SLOWPHASE_ID:1:slowboot:") != std::string::npos);
    puts("PASS: slowboot.bin has a valid format 2 signature of type slowboot (refused as a slowphaseOS image) and is within 85% of its partition");

    // Tampering
    std::string bad = app; bad[bad.size() / 2] ^= 0x01;
    MemFs fs2;
    fs2.files[INCOMING_BIN] = bad; fs2.files[INCOMING_SHA] = shaHex(bad) + "  slowphaseOS.bin\n"; fs2.files[INCOMING_SIG] = sig; fs2.files[INCOMING_SIG2] = sig2;
    CHECK(!checkIncoming(fs2, OTA0).ok && !stageIncoming(fs2, OTA0, "x").ok);
    std::string badSb = sb; badSb[1000] ^= 0x01;
    CHECK(fwsig::check2(sbSig2, SLOWPHASE_RELEASE_PUBKEY, sbExpect, shaHex(badSb), s2.version, badSb.size()) != fwsig::Status::Valid);
    puts("PASS: a one-bit change to slowphaseOS.bin or slowboot.bin is refused");

    printf("RELEASE CHECK PASSED (%d checks)\n", checks);
    return 0;
}
