#pragma once

// slowphaseOS firmware store on the SD card (staging only, never flashes).
// Stage 2: staging requires a valid release signature (fw_sig.h).
//
// Layout (documented in docs/FIRMWARE-FORMATS.md):
//   /slowphase/firmware/incoming/slowphaseOS.bin (+ .sha256, .sig)  uploaded, untrusted
//   /slowphase/firmware/images/<sha256 first 16 hex>.bin       content-addressed, never overwritten
//   /slowphase/firmware/staged.txt | current.txt | previous.txt  manifests (format v1)
//
// Crash safety: images are written as *.tmp, re-read and verified, then renamed.
// Manifests are written as *.tmp, read back and parsed, then renamed into place.
// A manifest is the only thing that makes an image "staged" or "known-good", so an
// interrupted operation leaves either the old valid state or the new one. Images are
// only deleted when no manifest references them.

#include "fw_image.h"
#include "fw_sig.h"
#include <functional>
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

class FwFile {
public:
    virtual ~FwFile() {}
    virtual size_t read(uint8_t *buf, size_t len) = 0;
    virtual size_t write(const uint8_t *buf, size_t len) = 0;
    virtual void close() = 0;
};

class FwFs {
public:
    virtual ~FwFs() {}
    virtual bool exists(const std::string &path) = 0;
    virtual bool remove(const std::string &path) = 0;
    virtual bool rename(const std::string &from, const std::string &to) = 0;
    virtual bool mkdir(const std::string &path) = 0;
    virtual std::unique_ptr<FwFile> open(const std::string &path, bool forWrite) = 0;
    virtual int64_t size(const std::string &path) = 0; // -1 if missing
    virtual uint64_t freeBytes() = 0;
    virtual std::vector<std::string> list(const std::string &dir) = 0; // file names only
};

// The firmware currently running, read straight from flash.
class FwSource {
public:
    virtual ~FwSource() {}
    virtual uint32_t length() = 0;  // image length (0 if unknown)
    virtual uint32_t slotBytes() = 0;
    virtual bool read(uint32_t offset, uint8_t *buf, size_t len) = 0;
};

namespace fwstore {
constexpr const char *ROOT = "/slowphase/firmware";
constexpr const char *INCOMING_BIN = "/slowphase/firmware/incoming/slowphaseOS.bin";
constexpr const char *INCOMING_SHA = "/slowphase/firmware/incoming/slowphaseOS.bin.sha256";
constexpr const char *INCOMING_SIG = "/slowphase/firmware/incoming/slowphaseOS.bin.sig";
constexpr const char *INCOMING_SIG2 = "/slowphase/firmware/incoming/slowphaseOS.bin.sig2";
constexpr int MANIFEST_FORMAT = 1;
constexpr uint64_t SPACE_MARGIN = 256 * 1024;

struct Manifest {
    int format = MANIFEST_FORMAT;
    std::string file;        // relative to ROOT, e.g. images/269082115281db9d.bin
    std::string version;
    uint32_t size = 0;
    std::string sha256;      // hex, whole image file
    std::string identity;    // "slowphaseOS"
    std::string structure;   // "ok"
    std::string authenticated = "no"; // "yes" only with a verified release signature
    std::string keyId;       // release key id (authenticated manifests only)
    std::string sig;         // 128 hex Ed25519 signature (authenticated manifests only)
    std::string source;      // "sd-incoming" or "running-flash"
    std::string created;
    std::string knownGood = "no"; // "yes" only for user-confirmed known-good
};

// The release public key this build trusts. Without it nothing can be staged.
void setReleaseKey(const uint8_t pk[32]);

std::string formatManifest(const Manifest &m);
bool parseManifest(const std::string &text, Manifest &out, std::string *error = nullptr);

enum class Slot { Staged, Current, Previous };
const char *slotName(Slot s);
std::string manifestPath(Slot s);

// Reads a manifest and checks its image exists with the recorded size (fast).
bool readSlot(FwFs &fs, Slot s, Manifest &out);

using Progress = std::function<void(uint32_t done, uint32_t total, const char *stage)>;

struct Result {
    bool ok = false;
    std::string message;
    FwImageReport report;
    Manifest manifest;
    fwsig::Status sig = fwsig::Status::Missing;
    fwsig::Status sig2 = fwsig::Status::Missing; // format 2 copy kept for slowboot
};

// Runs every check on incoming/slowphaseOS.bin (integrity, identity, signature)
// without writing anything.
Result checkIncoming(FwFs &fs, uint32_t slotBytes, Progress progress = nullptr);

// Verifies incoming/slowphaseOS.bin against its .sha256, the image checks and its
// release signature, then stages it. Unsigned or wrongly signed images are refused.
// Never touches flash.
Result stageIncoming(FwFs &fs, uint32_t slotBytes, const std::string &now, Progress progress = nullptr);

// Copies the running firmware to the SD card and records it as the user-confirmed
// last known-good image (current); the previous known-good becomes "previous".
// If incoming/ holds a valid release signature for exactly the running image, the
// record is marked authenticated (an unsigned record for the same image is upgraded).
Result saveRunningAsKnownGood(FwFs &fs, FwSource &running, const std::string &now, Progress progress = nullptr);

// Removes the staged manifest (the image is garbage-collected).
Result discardStaged(FwFs &fs);

// Re-hashes a slot's image fully and compares with its manifest (slow).
bool verifySlotImage(FwFs &fs, Slot s, Progress progress = nullptr);

// Re-checks the signature recorded in a manifest (Missing if it was never signed).
fwsig::Status manifestSignature(const Manifest &m);

// Format 2 signature kept beside an image (images/<sha16>.sig2), checked as an image of
// `type` for an app partition of `partitionBytes`. slowboot installs only on Valid.
std::string sig2PathFor(const std::string &sha256);
fwsig::Status imageSignature2(FwFs &fs, const Manifest &m, const std::string &type, uint32_t partitionBytes,
                              fwsig::Signature2 *parsed = nullptr);

// Deletes *.tmp leftovers and images no manifest references.
void collectGarbage(FwFs &fs);

// Hashes the running image from flash (hex), or "" on failure.
std::string hashRunning(FwSource &running, Progress progress = nullptr);
} // namespace fwstore
