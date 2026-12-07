#pragma once

// slowphaseOS release signatures (Stage 2). Format documented in docs/FIRMWARE-FORMATS.md.
//
// A release ships three files: slowphaseOS.bin, slowphaseOS.bin.sha256 and
// slowphaseOS.bin.sig. The .sig file is text:
//
//   slowphase-sig=1
//   key=<first 16 hex of SHA-256 of the Ed25519 public key>
//   sha256=<64 hex, SHA-256 of slowphaseOS.bin>
//   version=<version from the image identity marker>
//   size=<bytes of slowphaseOS.bin>
//   sig=<128 hex Ed25519 signature over signedMessage()>
//   end=1
//
// The signature covers the key id, hash, version and size, so a signature cannot be
// moved to a different image, version or key. Only the public key is in the firmware.

#include <stdint.h>
#include <string>

namespace fwsig {
constexpr int FORMAT = 1;

struct Signature {
    std::string keyId, sha256, version;
    uint32_t size = 0;
    uint8_t sig[64] = {0};
};

enum class Status {
    Missing,      // no .sig file
    Malformed,    // unreadable or incomplete .sig
    WrongKey,     // signed by a different key
    Mismatch,     // .sig is for a different image, version or size
    BadSignature, // signature does not verify
    NoMemory,     // could not run the check (device out of memory)
    WrongTarget,  // format 2: built for another board, chip or flash size
    WrongType,    // format 2: not the expected kind of image (slowphaseOS vs slowboot)
    BadProtocol,  // format 2: hand-over protocol this updater does not support
    TooLarge,     // format 2: needs a bigger app partition than this device has
    Valid,
};
const char *statusText(Status s);

std::string keyId(const uint8_t pk[32]);
std::string signedMessage(const std::string &keyId, const std::string &sha256, const std::string &version, uint32_t size);
bool parse(const std::string &text, Signature &out);
std::string format(const Signature &s);
std::string sigHex(const uint8_t sig[64]);
bool sigFromHex(const std::string &hex, uint8_t sig[64]);

// Raw Ed25519 verification (fw_ed25519.cpp: small-stack, no heap, RFC 8032).
// Returns 1 valid, 0 invalid.
int ed25519Verify(const uint8_t pk[32], const std::string &msg, const uint8_t sig[64]);

// ---- Format 2 (.sig2): adds what the image is for, so slowboot can refuse an image built
// for another board, the wrong kind of image, or an unsupported hand-over protocol.
//
//   slowphase-sig=2
//   key=<16 hex>   type=<slowphaseOS|slowboot>   target=cardputer-adv   chip=esp32s3
//   flash=8MB      protocol=<n>   slot-min=<bytes: size rounded up to 64 KB>
//   sha256=<64 hex>   version=<v>   size=<bytes>   sig=<128 hex>   end=1
//
// The signature covers every field (signedMessage2). Readers ignore nothing: unknown
// keys make the file malformed, because these fields are security decisions.
constexpr int FORMAT2 = 2;
constexpr const char *TARGET = "cardputer-adv";
constexpr const char *CHIP = "esp32s3";
constexpr const char *FLASH = "8MB";
constexpr int PROTOCOL = 1; // slowphaseOS -> slowboot hand-over protocol

struct Signature2 {
    std::string keyId, type, target, chip, flash, sha256, version;
    int protocol = 0;
    uint32_t slotMin = 0, size = 0;
    uint8_t sig[64] = {0};
};
struct Expect2 {
    std::string type;          // "slowphaseOS" or "slowboot"
    uint32_t partitionBytes;   // the app partition it would be written to
};

uint32_t slotMinFor(uint32_t size); // size rounded up to 64 KB
std::string signedMessage2(const Signature2 &s);
bool parse2(const std::string &text, Signature2 &out);
std::string format2(const Signature2 &s);
Status check2(const std::string &sigText, const uint8_t pk[32], const Expect2 &expect, const std::string &sha256,
              const std::string &version, uint32_t size, Signature2 *parsed = nullptr);

// Full check of a .sig against an image's measured hash, version and size.
Status check(const std::string &sigText, const uint8_t pk[32], const std::string &sha256, const std::string &version,
             uint32_t size, Signature *parsed = nullptr);
Status checkParsed(const Signature &s, const uint8_t pk[32], const std::string &sha256, const std::string &version,
                   uint32_t size);
} // namespace fwsig
