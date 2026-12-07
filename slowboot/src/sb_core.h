#pragma once
// slowboot core logic (pure, host-tested). Design: docs/SLOWBOOT.md, section 5.
//
// Flash is the source of truth. Every slowboot start rebuilds the situation from facts
// it measures itself (partition layout, what otadata selects, the ota_0 image state and
// whether the ota_0 image validates). The SD transaction record is advisory: two copies
// with a sequence number and checksum; if both are missing or damaged, slowboot still
// offers safe choices built from flash facts. Nothing is ever installed automatically.

#include "fw_sig.h"
#include "fw_store.h"
#include "fw_tx.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace sb {

// ---------------- facts ----------------
enum class OtaSel { None, Ota0, Other };  // None: otadata blank or invalid (bootloader picks factory)
enum class ImgState { Unknown, New, PendingVerify, Valid, Invalid, Aborted, Undefined };

struct Layout {
    bool slowbootLayout = false;   // factory at 0x10000 and exactly one ota slot (ota_0)
    bool hasFactory = false, hasOta0 = false, hasOtadata = false;
    uint32_t factoryAddr = 0, factorySize = 0, ota0Addr = 0, ota0Size = 0;
    std::string summary;           // one line for the screen
};
struct Ota0Image {
    bool present = false;     // something that parses as an ESP image
    bool ok = false;          // structure, appended hash and slowphaseOS identity all valid
    std::string name, version, sha256;
    uint32_t length = 0;
};
struct FlashFacts {
    Layout layout;
    OtaSel selected = OtaSel::None;
    bool otadataBlank = false;     // both sectors read back entirely 0xFF
    ImgState state = ImgState::Unknown;
    Ota0Image image;
};

// ---------------- advisory transaction record: fw_tx.h (shared with slowphaseOS) ----------------

struct Candidate {
    bool exists = false;
    fwstore::Manifest m;
    fwsig::Status sig2 = fwsig::Status::Missing;
};
struct SdFacts {
    bool card = false;
    Candidate staged, knownGood;
    TxRecord tx;
};

// ---------------- assessment ----------------
enum class Situation {
    Prototype,           // not the slowboot layout (running as an ordinary Launcher app)
    FailedTrial,         // a new slowphaseOS failed its first boot (rolled back)
    InterruptedInstall,  // an install started and ota_0 is not the complete image
    WrittenNotActivated, // ota_0 holds the complete new image but was never activated
    InstallRequested,    // slowphaseOS asked for an install; nothing written yet
    NoSlowphase,         // ota_0 has no valid slowphaseOS
    Idle,                // entered by hand; slowphaseOS is fine
};
const char *situationTitle(Situation s);
enum class Action { StartSlowphase, InstallStaged, RestoreKnownGood, ActivateWritten, VerifyCopies, Partitions, Details };
const char *actionLabel(Action a);
struct Assessment {
    Situation situation = Situation::Idle;
    std::vector<std::string> lines;  // what slowboot found, for the screen
    std::vector<Action> actions;     // what it may offer (each still needs a confirmation)
};
Assessment assess(const FlashFacts &f, const SdFacts &sd);

// ---------------- preflight ----------------
enum class Source { Staged, KnownGood };
struct Check {
    std::string label;
    bool ok = false;
    std::string detail;
};
struct Preflight {
    bool ok = false;                  // every check passed
    std::vector<Check> checks;
    fwstore::Manifest image;          // what would be written
    std::vector<std::string> plan;    // the exact steps that would run
};
// Re-verifies everything before any destructive step: layout, image hash and structure,
// format 2 signature (type, target, protocol, slot), a signed and intact known-good
// recovery image, fit, and the otadata state. Reads the SD images in full.
Preflight preflight(FwFs &fs, const FlashFacts &f, Source src, fwstore::Progress progress = nullptr);

} // namespace sb
