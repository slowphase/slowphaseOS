#include "fw_sig.h"

#include "fw_ed25519.h"
#include "fw_sha256.h"
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

namespace fwsig {
namespace {
int hexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1; // upper case is not canonical and is refused
}

bool isHex(const std::string &s, size_t len) {
    if (s.size() != len) return false;
    for (char c : s)
        if (hexNibble(c) < 0) return false;
    return true;
}

} // namespace

const char *statusText(Status s) {
    switch (s) {
    case Status::Missing: return "no signature (.sig) file";
    case Status::Malformed: return "signature file is damaged or incomplete";
    case Status::WrongKey: return "signed by a different key, not your release key";
    case Status::Mismatch: return "signature is for a different image";
    case Status::BadSignature: return "signature does NOT verify (image or .sig altered)";
    case Status::NoMemory: return "not enough free memory to check the signature";
    case Status::WrongTarget: return "built for a different device";
    case Status::WrongType: return "wrong kind of image for this slot";
    case Status::BadProtocol: return "needs a newer slowboot (hand-over protocol)";
    case Status::TooLarge: return "too large for this device's firmware slot";
    case Status::Valid: return "signed by your release key";
    }
    return "unknown";
}

std::string keyId(const uint8_t pk[32]) {
    FwSha256 h;
    h.update(pk, 32);
    uint8_t d[32];
    h.finish(d);
    return FwSha256::hex(d).substr(0, 16);
}

std::string signedMessage(const std::string &keyId, const std::string &sha256, const std::string &version, uint32_t size) {
    return "slowphaseOS-release:" + std::to_string(FORMAT) + "\nkey=" + keyId + "\nsha256=" + sha256 +
           "\nversion=" + version + "\nsize=" + std::to_string(size) + "\n";
}

std::string sigHex(const uint8_t sig[64]) {
    static const char *d = "0123456789abcdef";
    std::string s;
    for (int i = 0; i < 64; ++i) {
        s += d[sig[i] >> 4];
        s += d[sig[i] & 15];
    }
    return s;
}

bool sigFromHex(const std::string &hex, uint8_t sig[64]) {
    if (!isHex(hex, 128)) return false;
    for (int i = 0; i < 64; ++i) sig[i] = (uint8_t)(hexNibble(hex[2 * i]) << 4 | hexNibble(hex[2 * i + 1]));
    return true;
}

std::string format(const Signature &s) {
    return "slowphase-sig=" + std::to_string(FORMAT) + "\nkey=" + s.keyId + "\nsha256=" + s.sha256 +
           "\nversion=" + s.version + "\nsize=" + std::to_string(s.size) + "\nsig=" + sigHex(s.sig) + "\nend=1\n";
}

bool parse(const std::string &text, Signature &out) {
    if (text.size() > 2048) return false;
    Signature s;
    bool sawFormat = false, sawEnd = false, sawSig = false, sawSize = false;
    size_t pos = 0;
    int lineNo = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        if (sawEnd) return false; // nothing may follow end=1
        ++lineNo;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) return false;
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (lineNo == 1) {
            if (k != "slowphase-sig" || v != std::to_string(FORMAT)) return false;
            sawFormat = true;
            continue;
        }
        if (k == "key") s.keyId = v;
        else if (k == "sha256") s.sha256 = v;
        else if (k == "version") s.version = v;
        else if (k == "size") {
            if (v.empty() || v.size() > 10 || v.find_first_not_of("0123456789") != std::string::npos) return false;
            s.size = (uint32_t)strtoul(v.c_str(), nullptr, 10);
            sawSize = true;
        } else if (k == "sig") sawSig = sigFromHex(v, s.sig);
        else if (k == "end") sawEnd = v == "1";
    }
    if (!sawFormat || !sawEnd || !sawSig || !sawSize || !isHex(s.keyId, 16) || !isHex(s.sha256, 64) ||
        s.version.empty() || s.version.size() > 32 || s.size == 0)
        return false;
    out = s;
    return true;
}

int ed25519Verify(const uint8_t pk[32], const std::string &msg, const uint8_t sig[64]) {
    return fwEd25519Verify(pk, reinterpret_cast<const uint8_t *>(msg.data()), msg.size(), sig) ? 1 : 0;
}

Status checkParsed(const Signature &s, const uint8_t pk[32], const std::string &sha256, const std::string &version,
                   uint32_t size) {
    if (s.keyId != keyId(pk)) return Status::WrongKey;
    if (s.sha256 != sha256 || s.version != version || s.size != size) return Status::Mismatch;
    const int r = ed25519Verify(pk, signedMessage(s.keyId, s.sha256, s.version, s.size), s.sig);
    return r < 0 ? Status::NoMemory : r ? Status::Valid : Status::BadSignature;
}

Status check(const std::string &sigText, const uint8_t pk[32], const std::string &sha256, const std::string &version,
             uint32_t size, Signature *parsed) {
    if (sigText.empty()) return Status::Missing;
    Signature s;
    if (!parse(sigText, s)) return Status::Malformed;
    if (parsed) *parsed = s;
    return checkParsed(s, pk, sha256, version, size);
}
// ---------------- format 2 ----------------
uint32_t slotMinFor(uint32_t size) { return (uint32_t)(((uint64_t)size + 0xFFFF) & ~(uint64_t)0xFFFF); }

std::string signedMessage2(const Signature2 &s) {
    return "slowphaseOS-release:" + std::to_string(FORMAT2) + "\nkey=" + s.keyId + "\ntype=" + s.type +
           "\ntarget=" + s.target + "\nchip=" + s.chip + "\nflash=" + s.flash +
           "\nprotocol=" + std::to_string(s.protocol) + "\nslot-min=" + std::to_string(s.slotMin) +
           "\nsha256=" + s.sha256 + "\nversion=" + s.version + "\nsize=" + std::to_string(s.size) + "\n";
}

std::string format2(const Signature2 &s) {
    return "slowphase-sig=" + std::to_string(FORMAT2) + "\nkey=" + s.keyId + "\ntype=" + s.type +
           "\ntarget=" + s.target + "\nchip=" + s.chip + "\nflash=" + s.flash +
           "\nprotocol=" + std::to_string(s.protocol) + "\nslot-min=" + std::to_string(s.slotMin) +
           "\nsha256=" + s.sha256 + "\nversion=" + s.version + "\nsize=" + std::to_string(s.size) +
           "\nsig=" + sigHex(s.sig) + "\nend=1\n";
}

namespace {
bool parseUint(const std::string &v, uint32_t &out) {
    if (v.empty() || v.size() > 10 || v.find_first_not_of("0123456789") != std::string::npos) return false;
    const unsigned long long n = strtoull(v.c_str(), nullptr, 10);
    if (n > 0xFFFFFFFFull) return false;
    out = (uint32_t)n;
    return true;
}
bool plainWord(const std::string &v) { // letters, digits, '.', '-', '_' only; 1..32 chars
    if (v.empty() || v.size() > 32) return false;
    for (char c : v)
        if (!(isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_')) return false;
    return true;
}
} // namespace

bool parse2(const std::string &text, Signature2 &out) {
    if (text.size() > 2048) return false;
    static const char *order[] = {"slowphase-sig", "key", "type", "target", "chip", "flash", "protocol",
                                  "slot-min", "sha256", "version", "size", "sig", "end"};
    Signature2 s;
    size_t pos = 0;
    int idx = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        if (idx >= 13) return false; // nothing may follow end=1
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line.substr(0, eq) != order[idx]) return false; // exact order, no extras
        const std::string v = line.substr(eq + 1);
        uint32_t n = 0;
        switch (idx) {
        case 0: if (v != std::to_string(FORMAT2)) return false; break;
        case 1: if (!isHex(v, 16)) return false; s.keyId = v; break;
        case 2: if (!plainWord(v)) return false; s.type = v; break;
        case 3: if (!plainWord(v)) return false; s.target = v; break;
        case 4: if (!plainWord(v)) return false; s.chip = v; break;
        case 5: if (!plainWord(v)) return false; s.flash = v; break;
        case 6: if (!parseUint(v, n) || n == 0 || n > 1000) return false; s.protocol = (int)n; break;
        case 7: if (!parseUint(v, s.slotMin) || s.slotMin == 0) return false; break;
        case 8: if (!isHex(v, 64)) return false; s.sha256 = v; break;
        case 9: if (!plainWord(v)) return false; s.version = v; break;
        case 10: if (!parseUint(v, s.size) || s.size == 0) return false; break;
        case 11: if (!sigFromHex(v, s.sig)) return false; break;
        case 12: if (v != "1") return false; break;
        }
        ++idx;
    }
    if (idx != 13 || s.slotMin != slotMinFor(s.size)) return false;
    out = s;
    return true;
}

Status check2(const std::string &sigText, const uint8_t pk[32], const Expect2 &expect, const std::string &sha256,
              const std::string &version, uint32_t size, Signature2 *parsed) {
    if (sigText.empty()) return Status::Missing;
    Signature2 s;
    if (!parse2(sigText, s)) return Status::Malformed;
    if (parsed) *parsed = s;
    if (s.keyId != keyId(pk)) return Status::WrongKey;
    // The signature is checked before any of its claims are believed.
    if (!ed25519Verify(pk, signedMessage2(s), s.sig)) return Status::BadSignature;
    if (s.target != TARGET || s.chip != CHIP || s.flash != FLASH) return Status::WrongTarget;
    if (s.type != expect.type) return Status::WrongType;
    if (s.protocol != PROTOCOL) return Status::BadProtocol;
    if (s.sha256 != sha256 || s.version != version || s.size != size) return Status::Mismatch;
    if (s.slotMin > expect.partitionBytes) return Status::TooLarge;
    return Status::Valid;
}
} // namespace fwsig
