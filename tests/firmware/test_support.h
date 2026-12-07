// Shared host-test support: the real firmware-store sources, an in-memory filesystem
// with power-cut injection, synthetic ESP32-S3 images and a test signing key.
#pragma once
#include "slowphaseOS/src/modules/slowphase/fw_ed25519.cpp"
#include "slowphaseOS/src/modules/slowphase/fw_sha256.cpp"
#include "slowphaseOS/src/modules/slowphase/fw_sig.cpp"
#include "slowphaseOS/src/modules/slowphase/fw_image.cpp"
#include "slowphaseOS/src/modules/slowphase/fw_store.cpp"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>

using namespace fwstore;

extern "C" {
int crypto_sign_ed25519_keypair(unsigned char *pk, unsigned char *sk);
int crypto_sign_ed25519(unsigned char *sm, uint64_t *smlen, const unsigned char *m, uint64_t mlen, const unsigned char *sk);
extern unsigned char shim_test_seed[32];
#include "tests/firmware/shim/libssh/wrapper.h"
}

std::string unhex(const std::string &h) { std::string o; for (size_t i = 0; i < h.size(); i += 2) o += (char)strtol(h.substr(i, 2).c_str(), nullptr, 16); return o; }

// A test signing key (never used for releases): seed -> libssh keypair.
struct TestKey {
    uint8_t pk[32], sk[64];
    explicit TestKey(const std::string &seed) { memcpy(shim_test_seed, seed.data(), 32); crypto_sign_ed25519_keypair(pk, sk); }
    std::string sigText(const std::string &sha, const std::string &version, uint32_t size, const uint8_t *idPk = nullptr) const {
        fwsig::Signature s; s.keyId = fwsig::keyId(idPk ? idPk : pk); s.sha256 = sha; s.version = version; s.size = size;
        const std::string msg = fwsig::signedMessage(s.keyId, sha, version, size);
        std::vector<uint8_t> sm(msg.size() + 64); uint64_t smlen = 0;
        crypto_sign_ed25519(sm.data(), &smlen, (const uint8_t *)msg.data(), msg.size(), sk);
        memcpy(s.sig, sm.data(), 64);
        return fwsig::format(s);
    }
    // Format 2 (.sig2). Fields can be overridden to build deliberately wrong signatures.
    std::string sig2Text(const std::string &sha, const std::string &version, uint32_t size,
                         const std::string &type = "slowphaseOS", const std::string &target = fwsig::TARGET,
                         int protocol = fwsig::PROTOCOL) const {
        fwsig::Signature2 s; s.keyId = fwsig::keyId(pk); s.type = type; s.target = target; s.chip = fwsig::CHIP;
        s.flash = fwsig::FLASH; s.protocol = protocol; s.slotMin = fwsig::slotMinFor(size); s.sha256 = sha;
        s.version = version; s.size = size;
        const std::string msg = fwsig::signedMessage2(s);
        std::vector<uint8_t> sm(msg.size() + 64); uint64_t smlen = 0;
        crypto_sign_ed25519(sm.data(), &smlen, (const uint8_t *)msg.data(), msg.size(), sk);
        memcpy(s.sig, sm.data(), 64);
        return fwsig::format2(s);
    }
};

// ---------- in-memory FS with crash injection ----------
struct Crash {};
struct MemFs : FwFs {
    std::map<std::string, std::string> files;
    std::set<std::string> dirs;
    uint64_t capacity = 64ull << 20;
    long crashAfter = -1; // mutating steps allowed before a simulated power cut
    long steps = 0;
    void step() {
        if (crashAfter >= 0 && steps++ >= crashAfter) throw Crash();
    }
    struct F : FwFile {
        MemFs *fs; std::string path; bool w; size_t pos = 0;
        size_t read(uint8_t *b, size_t n) override {
            auto it = fs->files.find(path); if (it == fs->files.end()) return 0;
            size_t k = std::min(n, it->second.size() - pos); memcpy(b, it->second.data() + pos, k); pos += k; return k;
        }
        size_t write(const uint8_t *b, size_t n) override { fs->step(); fs->files[path].append((const char *)b, n); return n; }
        void close() override {}
    };
    bool exists(const std::string &p) override { return files.count(p) || dirs.count(p); }
    bool remove(const std::string &p) override { if (!files.count(p)) return false; step(); files.erase(p); return true; }
    bool rename(const std::string &a, const std::string &b) override {
        if (!files.count(a) || files.count(b)) return false; step(); files[b] = files[a]; files.erase(a); return true;
    }
    bool mkdir(const std::string &p) override { dirs.insert(p); return true; }
    std::unique_ptr<FwFile> open(const std::string &p, bool w) override {
        if (w) {
            step();
            files[p].clear();
        } else if (!files.count(p)) {
            return nullptr;
        }
        auto f = std::make_unique<F>(); f->fs = this; f->path = p; f->w = w; return f;
    }
    int64_t size(const std::string &p) override { auto it = files.find(p); return it == files.end() ? -1 : (int64_t)it->second.size(); }
    uint64_t freeBytes() override { uint64_t u = 0; for (auto &kv : files) u += kv.second.size(); return u > capacity ? 0 : capacity - u; }
    std::vector<std::string> list(const std::string &d) override {
        std::vector<std::string> v; std::string pre = d + "/";
        for (auto &kv : files) if (kv.first.rfind(pre, 0) == 0 && kv.first.find('/', pre.size()) == std::string::npos) v.push_back(kv.first.substr(pre.size()));
        return v;
    }
};

struct MemSource : FwSource {
    std::string img; uint32_t slot;
    MemSource(std::string i, uint32_t s) : img(std::move(i)), slot(s) {}
    uint32_t length() override { return img.size(); }
    uint32_t slotBytes() override { return slot; }
    bool read(uint32_t off, uint8_t *b, size_t n) override { if (off + n > img.size()) return false; memcpy(b, img.data() + off, n); return true; }
};

// ---------- synthetic but fully valid ESP32-S3 images ----------
std::string makeImage(const std::string &version, size_t payload, bool marker = true, uint16_t chip = 9, unsigned seed = 1) {
    std::string seg1(payload, '\0');
    for (size_t i = 0; i < payload; ++i) { seed = seed * 1103515245 + 12345; seg1[i] = (char)(seed >> 16); }
    if (marker) {
        std::string id = std::string("SLOWPHASE_ID:1:slowphaseOS:") + version + ":";
        seg1.replace(payload / 2, id.size(), id);
    }
    std::string seg2(1000, '\x5a');
    std::string img(24, '\0');
    img[0] = (char)0xE9; img[1] = 2; img[12] = chip & 0xff; img[13] = chip >> 8; img[23] = 1;
    uint8_t x = 0xEF;
    for (auto *s : {&seg1, &seg2}) {
        uint32_t len = s->size(); char h[8] = {0, 0, 0, 0, (char)len, (char)(len >> 8), (char)(len >> 16), (char)(len >> 24)};
        img.append(h, 8); img += *s; for (char c : *s) x ^= (uint8_t)c;
    }
    while (img.size() % 16 != 15) img += '\0';
    img += (char)x;
    FwSha256 sha; sha.update((const uint8_t *)img.data(), img.size()); uint8_t d[32]; sha.finish(d);
    img.append((const char *)d, 32);
    return img;
}
std::string shaHex(const std::string &s) { FwSha256 h; h.update((const uint8_t *)s.data(), s.size()); uint8_t d[32]; h.finish(d); return FwSha256::hex(d); }
FwImageReport check(const std::string &img, uint32_t slot, size_t chunk = 777) {
    FwImageChecker c(slot);
    for (size_t i = 0; i < img.size(); i += chunk) c.consume((const uint8_t *)img.data() + i, std::min(chunk, img.size() - i));
    return c.finish();
}
const TestKey *releaseKeyForTests = nullptr;
std::string versionOf(const std::string &img) { return check(img, 0x600000).version; }
// Uploads an image with its .sha256 and (by default) a valid release signature.
void putIncoming(MemFs &fs, const std::string &img, const std::string &shaText, bool withSig = true, bool withSig2 = false) {
    fs.files[INCOMING_BIN] = img; fs.files[INCOMING_SHA] = shaText;
    if (withSig) fs.files[INCOMING_SIG] = releaseKeyForTests->sigText(shaHex(img), versionOf(img), img.size());
    else fs.files.erase(INCOMING_SIG);
    if (withSig2) fs.files[INCOMING_SIG2] = releaseKeyForTests->sig2Text(shaHex(img), versionOf(img), img.size());
    else fs.files.erase(INCOMING_SIG2);
}
int validKnownGood(MemFs &fs) { Manifest m; int n = 0; for (Slot s : {Slot::Current, Slot::Previous}) if (readSlot(fs, s, m) && verifySlotImage(fs, s)) ++n; return n; }

