#include "fw_store.h"

#include <ctype.h>
#include <set>
#include <stdio.h>
#include <string.h>

namespace fwstore {
namespace {
constexpr size_t BUF = 4096;
const std::string R = ROOT;
const std::string IMAGES = R + "/images";
const std::string INCOMING_DIR = R + "/incoming";
uint8_t releaseKey[32];
bool haveReleaseKey = false;

// Checks incoming/slowphaseOS.bin.sig against an image's measured hash, version and size.
fwsig::Status incomingSignature(FwFs &fs, const std::string &sha, const std::string &version, uint32_t size,
                                fwsig::Signature &sig);

void ensureDirs(FwFs &fs) {
    if (!fs.exists("/slowphase")) fs.mkdir("/slowphase");
    if (!fs.exists(R)) fs.mkdir(R);
    if (!fs.exists(IMAGES)) fs.mkdir(IMAGES);
    if (!fs.exists(INCOMING_DIR)) fs.mkdir(INCOMING_DIR);
}

std::string imageRel(const std::string &sha) { return "images/" + sha.substr(0, 16) + ".bin"; }
std::string absPath(const std::string &rel) { return R + "/" + rel; }

bool readText(FwFs &fs, const std::string &path, std::string &out, size_t max = 4096) {
    auto f = fs.open(path, false);
    if (!f) return false;
    out.clear();
    uint8_t buf[256];
    size_t n;
    while ((n = f->read(buf, sizeof(buf))) > 0) {
        out.append(reinterpret_cast<char *>(buf), n);
        if (out.size() > max) { f->close(); return false; }
    }
    f->close();
    return true;
}

// Writes path.tmp and confirms it reads back identically. Does not rename.
bool writeVerifiedTmp(FwFs &fs, const std::string &tmp, const std::string &text) {
    fs.remove(tmp);
    {
        auto f = fs.open(tmp, true);
        if (!f) return false;
        const size_t n = f->write(reinterpret_cast<const uint8_t *>(text.data()), text.size());
        f->close();
        if (n != text.size()) return false;
    }
    std::string back;
    return readText(fs, tmp, back) && back == text;
}

std::string hashFile(FwFs &fs, const std::string &path, uint32_t expectBytes, const Progress &progress,
                     const char *stage) {
    auto f = fs.open(path, false);
    if (!f) return "";
    FwSha256 sha;
    uint8_t buf[BUF];
    uint32_t done = 0;
    size_t n;
    while ((n = f->read(buf, sizeof(buf))) > 0) {
        sha.update(buf, n);
        done += n;
        if (progress) progress(done, expectBytes, stage);
    }
    f->close();
    uint8_t d[32];
    sha.finish(d);
    return done == expectBytes ? FwSha256::hex(d) : "";
}

std::string normaliseSha(const std::string &text) {
    std::string s;
    for (char c : text) {
        if (isxdigit(static_cast<unsigned char>(c))) s += static_cast<char>(tolower(c));
        else if (!s.empty()) break;
    }
    return s.size() == 64 ? s : "";
}

// Moves a verified temporary image into its content-addressed name.
bool commitImage(FwFs &fs, const std::string &tmp, const std::string &sha, uint32_t bytes, const Progress &progress,
                 std::string &error) {
    const std::string final = absPath(imageRel(sha));
    if (hashFile(fs, tmp, bytes, progress, "Verifying copy") != sha) {
        fs.remove(tmp);
        error = "the SD card copy did not read back correctly";
        return false;
    }
    if (fs.exists(final)) {
        if (fs.size(final) == (int64_t)bytes && hashFile(fs, final, bytes, progress, "Checking existing copy") == sha) {
            fs.remove(tmp); // identical image already stored
            return true;
        }
        fs.remove(final); // damaged leftover with the same name
    }
    if (!fs.rename(tmp, final)) {
        fs.remove(tmp);
        error = "could not rename the verified copy";
        return false;
    }
    return true;
}

// Copies `total` bytes from `pull` into tmp while checking the image.
FwImageReport copyChecked(FwFs &fs, const std::string &tmp, uint32_t total, uint32_t slot,
                          const std::function<size_t(uint8_t *, size_t, uint32_t)> &pull, const Progress &progress,
                          const char *stage, bool &writeOk) {
    FwImageChecker checker(slot);
    writeOk = false;
    fs.remove(tmp);
    auto out = fs.open(tmp, true);
    if (!out) return checker.finish();
    uint8_t buf[BUF];
    uint32_t done = 0;
    bool ok = true;
    while (done < total) {
        const size_t want = total - done < BUF ? total - done : BUF;
        const size_t got = pull(buf, want, done);
        if (got == 0) { ok = false; break; }
        checker.consume(buf, got);
        if (out->write(buf, got) != got) { ok = false; break; }
        done += got;
        if (progress) progress(done, total, stage);
    }
    out->close();
    writeOk = ok && done == total;
    return checker.finish();
}


fwsig::Status incomingSignature(FwFs &fs, const std::string &sha, const std::string &version, uint32_t size,
                                fwsig::Signature &sig) {
    if (!fs.exists(INCOMING_SIG)) return fwsig::Status::Missing;
    if (!haveReleaseKey) return fwsig::Status::WrongKey;
    std::string text;
    if (!readText(fs, INCOMING_SIG, text, 2048)) return fwsig::Status::Malformed;
    return fwsig::check(text, releaseKey, sha, version, size, &sig);
}

// Copies a valid incoming .sig2 for this image to images/<sha16>.sig2 (tmp, read back,
// rename). Returns its status; anything but Valid leaves no .sig2 behind.
fwsig::Status keepSig2(FwFs &fs, const FwImageReport &r, uint32_t slotBytes) {
    if (!fs.exists(INCOMING_SIG2)) return fwsig::Status::Missing;
    if (!haveReleaseKey) return fwsig::Status::WrongKey;
    std::string text;
    if (!readText(fs, INCOMING_SIG2, text, 2048)) return fwsig::Status::Malformed;
    const fwsig::Status st =
        fwsig::check2(text, releaseKey, {"slowphaseOS", slotBytes}, r.fileSha256, r.version, r.fileBytes);
    if (st != fwsig::Status::Valid) return st;
    const std::string path = sig2PathFor(r.fileSha256), tmp = path + ".tmp";
    if (!writeVerifiedTmp(fs, tmp, text)) {
        fs.remove(tmp);
        return fwsig::Status::Malformed;
    }
    fs.remove(path);
    if (!fs.rename(tmp, path)) return fwsig::Status::Malformed;
    return st;
}

std::string sig2Note(fwsig::Status s) {
    return s == fwsig::Status::Valid ? "; slowboot signature kept"
                                     : std::string("; no slowboot signature (") + fwsig::statusText(s) + ")";
}

void markAuthenticated(Manifest &m, const fwsig::Signature &sig) {
    m.authenticated = "yes";
    m.keyId = sig.keyId;
    m.sig = fwsig::sigHex(sig.sig);
}

Manifest manifestFrom(const FwImageReport &r, const std::string &source, const std::string &now, bool knownGood) {
    Manifest m;
    m.file = imageRel(r.fileSha256);
    m.version = r.version;
    m.size = r.fileBytes;
    m.sha256 = r.fileSha256;
    m.identity = r.name;
    m.structure = "ok";
    m.authenticated = "no";
    m.source = source;
    m.created = now;
    m.knownGood = knownGood ? "yes" : "no";
    return m;
}

std::string spaceError(uint64_t need, uint64_t free) {
    char b[120];
    snprintf(b, sizeof(b), "not enough SD space: need %llu KB, free %llu KB", (unsigned long long)(need / 1024),
             (unsigned long long)(free / 1024));
    return b;
}
} // namespace

std::string sig2PathFor(const std::string &sha256) { return IMAGES + "/" + sha256.substr(0, 16) + ".sig2"; }

fwsig::Status imageSignature2(FwFs &fs, const Manifest &m, const std::string &type, uint32_t partitionBytes,
                              fwsig::Signature2 *parsed) {
    if (!haveReleaseKey) return fwsig::Status::WrongKey;
    std::string text;
    if (!fs.exists(sig2PathFor(m.sha256))) return fwsig::Status::Missing;
    if (!readText(fs, sig2PathFor(m.sha256), text, 2048)) return fwsig::Status::Malformed;
    return fwsig::check2(text, releaseKey, {type, partitionBytes}, m.sha256, m.version, m.size, parsed);
}

void setReleaseKey(const uint8_t pk[32]) {
    memcpy(releaseKey, pk, 32);
    haveReleaseKey = true;
}

const char *slotName(Slot s) { return s == Slot::Staged ? "staged" : s == Slot::Current ? "current" : "previous"; }
std::string manifestPath(Slot s) { return R + "/" + slotName(s) + ".txt"; }

std::string formatManifest(const Manifest &m) {
    char size[16];
    snprintf(size, sizeof(size), "%lu", (unsigned long)m.size);
    std::string t;
    t += "slowphase-manifest=" + std::to_string(m.format) + "\n";
    t += "file=" + m.file + "\n";
    t += "version=" + m.version + "\n";
    t += std::string("size=") + size + "\n";
    t += "sha256=" + m.sha256 + "\n";
    t += "identity=" + m.identity + "\n";
    t += "structure=" + m.structure + "\n";
    t += "authenticated=" + m.authenticated + "\n";
    if (m.authenticated == "yes") {
        t += "key=" + m.keyId + "\n";
        t += "sig=" + m.sig + "\n";
    }
    t += "source=" + m.source + "\n";
    t += "created=" + m.created + "\n";
    t += "known_good=" + m.knownGood + "\n";
    t += "end=1\n";
    return t;
}

bool parseManifest(const std::string &text, Manifest &out, std::string *error) {
    Manifest m;
    bool sawFormat = false, sawEnd = false;
    size_t pos = 0;
    int lineNo = 0;
    while (pos < text.size()) {
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        ++lineNo;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) { if (error) *error = "malformed line"; return false; }
        const std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (lineNo == 1) {
            if (k != "slowphase-manifest") { if (error) *error = "not a slowphase manifest"; return false; }
            m.format = atoi(v.c_str());
            if (m.format != MANIFEST_FORMAT) { if (error) *error = "unsupported manifest format"; return false; }
            sawFormat = true;
            continue;
        }
        if (k == "file") m.file = v;
        else if (k == "version") m.version = v;
        else if (k == "size") m.size = strtoul(v.c_str(), nullptr, 10);
        else if (k == "sha256") m.sha256 = v;
        else if (k == "identity") m.identity = v;
        else if (k == "structure") m.structure = v;
        else if (k == "authenticated") m.authenticated = v;
        else if (k == "key") m.keyId = v;
        else if (k == "sig") m.sig = v;
        else if (k == "source") m.source = v;
        else if (k == "created") m.created = v;
        else if (k == "known_good") m.knownGood = v;
        else if (k == "end") sawEnd = true; // unknown keys are ignored for forward compatibility
    }
    const bool fileOk = m.file.rfind("images/", 0) == 0 && m.file.find("..") == std::string::npos;
    if (!sawFormat || !sawEnd || !fileOk || m.size == 0 || normaliseSha(m.sha256) != m.sha256 ||
        m.identity != "slowphaseOS" || m.structure != "ok" || m.version.empty() ||
        (m.authenticated != "yes" && m.authenticated != "no")) {
        if (error) *error = "manifest incomplete or invalid";
        return false;
    }
    if (m.authenticated == "yes") {
        uint8_t raw[64];
        if (m.keyId.size() != 16 || !fwsig::sigFromHex(m.sig, raw)) {
            if (error) *error = "authenticated manifest without a valid signature";
            return false;
        }
    }
    out = m;
    return true;
}

fwsig::Status manifestSignature(const Manifest &m) {
    if (m.authenticated != "yes") return fwsig::Status::Missing;
    if (!haveReleaseKey) return fwsig::Status::WrongKey;
    fwsig::Signature s;
    s.keyId = m.keyId;
    s.sha256 = m.sha256;
    s.version = m.version;
    s.size = m.size;
    if (!fwsig::sigFromHex(m.sig, s.sig)) return fwsig::Status::Malformed;
    return fwsig::checkParsed(s, releaseKey, m.sha256, m.version, m.size);
}

bool readSlot(FwFs &fs, Slot s, Manifest &out) {
    std::string text;
    Manifest m;
    if (!readText(fs, manifestPath(s), text) || !parseManifest(text, m)) return false;
    if (fs.size(absPath(m.file)) != (int64_t)m.size) return false;
    out = m;
    return true;
}

void collectGarbage(FwFs &fs) {
    // Finish or drop interrupted manifest updates first.
    for (Slot s : {Slot::Staged, Slot::Current, Slot::Previous}) {
        const std::string path = manifestPath(s), tmp = path + ".tmp";
        if (!fs.exists(tmp)) continue;
        std::string text;
        Manifest m;
        const bool tmpValid = readText(fs, tmp, text) && parseManifest(text, m) && fs.size(absPath(m.file)) == (int64_t)m.size;
        if (!fs.exists(path) && tmpValid) fs.rename(tmp, path); // complete the interrupted commit
        else fs.remove(tmp);
    }
    std::set<std::string> keep;
    for (Slot s : {Slot::Staged, Slot::Current, Slot::Previous}) {
        std::string text;
        Manifest m;
        if (readText(fs, manifestPath(s), text) && parseManifest(text, m)) {
            keep.insert(absPath(m.file));
            keep.insert(sig2PathFor(m.sha256)); // its format 2 signature, if any
        }
    }
    for (const std::string &name : fs.list(IMAGES)) {
        const std::string path = IMAGES + "/" + name;
        if (!keep.count(path)) fs.remove(path); // unreferenced image or *.tmp leftover
    }
}

Result checkIncoming(FwFs &fs, uint32_t slotBytes, Progress progress) {
    Result res;
    if (!fs.exists(INCOMING_BIN)) {
        res.message = "no update found in /slowphase/firmware/incoming/";
        return res;
    }
    std::string shaText;
    const std::string expected = readText(fs, INCOMING_SHA, shaText) ? normaliseSha(shaText) : "";
    const int64_t size = fs.size(INCOMING_BIN);
    auto in = fs.open(INCOMING_BIN, false);
    if (!in || size <= 0) {
        res.message = "could not open the update file";
        return res;
    }
    FwImageChecker checker(slotBytes);
    uint8_t buf[BUF];
    uint32_t done = 0;
    size_t n;
    while ((n = in->read(buf, sizeof(buf))) > 0) {
        checker.consume(buf, n);
        done += n;
        if (progress) progress(done, (uint32_t)size, "Checking update");
    }
    in->close();
    res.report = checker.finish();
    if (!res.report.ok) res.message = res.report.error;
    else if (expected.empty()) res.message = "missing or invalid slowphaseOS.bin.sha256 next to the update";
    else if (expected != res.report.fileSha256) res.message = "SHA-256 does not match slowphaseOS.bin.sha256 (damaged transfer?)";
    else {
        fwsig::Signature sig;
        res.sig = incomingSignature(fs, res.report.fileSha256, res.report.version, res.report.fileBytes, sig);
        if (res.sig == fwsig::Status::Valid) {
            res.ok = true;
            res.message = "update " + res.report.version + " passed integrity, identity and signature checks (authenticated)";
        } else {
            res.message = "update " + res.report.version + " is intact, but " + fwsig::statusText(res.sig) +
                          ". It cannot be staged.";
        }
    }
    return res;
}

Result stageIncoming(FwFs &fs, uint32_t slotBytes, const std::string &now, Progress progress) {
    Result res;
    ensureDirs(fs);
    collectGarbage(fs);
    if (!fs.exists(INCOMING_BIN)) {
        res.message = "no update found in /slowphase/firmware/incoming/";
        return res;
    }
    std::string shaText;
    const std::string expected = readText(fs, INCOMING_SHA, shaText) ? normaliseSha(shaText) : "";
    if (expected.empty()) {
        res.message = "missing or invalid slowphaseOS.bin.sha256 next to the update";
        return res;
    }
    const int64_t size = fs.size(INCOMING_BIN);
    if (size <= 0 || (uint64_t)size > slotBytes) {
        res.message = "update file is empty or larger than the firmware slot";
        return res;
    }
    const uint64_t need = (uint64_t)size + SPACE_MARGIN;
    if (fs.freeBytes() < need) {
        res.message = spaceError(need, fs.freeBytes());
        return res;
    }
    auto in = fs.open(INCOMING_BIN, false);
    if (!in) {
        res.message = "could not open the update file";
        return res;
    }
    const std::string tmp = IMAGES + "/incoming.tmp";
    bool writeOk = false;
    res.report = copyChecked(
        fs, tmp, (uint32_t)size, slotBytes, [&](uint8_t *b, size_t n, uint32_t) { return in->read(b, n); }, progress,
        "Checking update", writeOk
    );
    in->close();
    if (!writeOk) {
        fs.remove(tmp);
        res.message = "could not copy the update on the SD card";
        return res;
    }
    if (!res.report.ok) {
        fs.remove(tmp);
        res.message = res.report.error;
        return res;
    }
    if (res.report.fileSha256 != expected) {
        fs.remove(tmp);
        res.message = "SHA-256 does not match slowphaseOS.bin.sha256 (damaged transfer?)";
        return res;
    }
    fwsig::Signature sig;
    res.sig = incomingSignature(fs, res.report.fileSha256, res.report.version, (uint32_t)size, sig);
    if (res.sig != fwsig::Status::Valid) {
        fs.remove(tmp);
        res.message = std::string("not staged: ") + fwsig::statusText(res.sig);
        return res;
    }
    std::string err;
    if (!commitImage(fs, tmp, res.report.fileSha256, (uint32_t)size, progress, err)) {
        res.message = err;
        return res;
    }
    res.manifest = manifestFrom(res.report, "sd-incoming", now, false);
    markAuthenticated(res.manifest, sig);
    res.sig2 = keepSig2(fs, res.report, slotBytes);
    const std::string path = manifestPath(Slot::Staged), mtmp = path + ".tmp";
    if (!writeVerifiedTmp(fs, mtmp, formatManifest(res.manifest))) {
        fs.remove(mtmp);
        res.message = "could not write the staged manifest";
        collectGarbage(fs);
        return res;
    }
    fs.remove(path);
    if (!fs.rename(mtmp, path)) {
        res.message = "could not commit the staged manifest";
        return res;
    }
    collectGarbage(fs);
    res.ok = true;
    res.message = "staged " + res.manifest.version + " (integrity, identity and signature checked: authenticated)" +
                  sig2Note(res.sig2);
    return res;
}

Result saveRunningAsKnownGood(FwFs &fs, FwSource &running, const std::string &now, Progress progress) {
    Result res;
    ensureDirs(fs);
    collectGarbage(fs);
    const uint32_t len = running.length();
    if (len == 0) {
        res.message = "running firmware size unknown";
        return res;
    }
    const uint64_t need = (uint64_t)len + SPACE_MARGIN;
    if (fs.freeBytes() < need) {
        res.message = spaceError(need, fs.freeBytes());
        return res;
    }
    const std::string tmp = IMAGES + "/running.tmp";
    bool writeOk = false;
    res.report = copyChecked(
        fs, tmp, len, running.slotBytes(),
        [&](uint8_t *b, size_t n, uint32_t off) { return running.read(off, b, n) ? n : 0; }, progress,
        "Copying running firmware", writeOk
    );
    if (!writeOk || !res.report.ok) {
        fs.remove(tmp);
        res.message = writeOk ? res.report.error : "could not copy the running firmware";
        return res;
    }
    fwsig::Signature sig;
    res.sig = incomingSignature(fs, res.report.fileSha256, res.report.version, len, sig);
    const bool signedNow = res.sig == fwsig::Status::Valid;
    Manifest cur;
    if (readSlot(fs, Slot::Current, cur) && cur.sha256 == res.report.fileSha256 && cur.knownGood == "yes") {
        fs.remove(tmp);
        res.manifest = cur;
        if (cur.authenticated == "yes" || !signedNow) {
            res.ok = true;
            res.message = "running " + cur.version + " is already the last known-good";
            if (signedNow && !fs.exists(sig2PathFor(cur.sha256))) { // add the slowboot signature it lacks
                res.sig2 = keepSig2(fs, res.report, running.slotBytes());
                res.message += sig2Note(res.sig2);
            }
            return res;
        }
        // Same image, now with a valid signature: upgrade the record in place (no rotation).
        markAuthenticated(res.manifest, sig);
        res.sig2 = keepSig2(fs, res.report, running.slotBytes());
        const std::string path = manifestPath(Slot::Current), mtmp = path + ".tmp";
        if (!writeVerifiedTmp(fs, mtmp, formatManifest(res.manifest))) {
            fs.remove(mtmp);
            res.message = "could not write the known-good manifest";
            return res;
        }
        fs.remove(path); // if interrupted here, collectGarbage completes mtmp -> path
        if (!fs.rename(mtmp, path)) {
            res.message = "could not commit the known-good manifest";
            return res;
        }
        res.ok = true;
        res.message = "known-good " + cur.version + " is now marked authenticated (signature verified)" + sig2Note(res.sig2);
        return res;
    }
    std::string err;
    if (!commitImage(fs, tmp, res.report.fileSha256, len, progress, err)) {
        res.message = err;
        return res;
    }
    res.manifest = manifestFrom(res.report, "running-flash", now, true);
    if (signedNow) {
        markAuthenticated(res.manifest, sig);
        res.sig2 = keepSig2(fs, res.report, running.slotBytes());
    }
    const std::string curPath = manifestPath(Slot::Current), prevPath = manifestPath(Slot::Previous);
    const std::string curTmp = curPath + ".tmp";
    if (!writeVerifiedTmp(fs, curTmp, formatManifest(res.manifest))) {
        fs.remove(curTmp);
        collectGarbage(fs);
        res.message = "could not write the known-good manifest";
        return res;
    }
    // Rotation. At every step at least one valid known-good manifest exists:
    // (1) previous dropped: current still valid; (2) current -> previous: previous valid,
    // current.tmp complete (finished by collectGarbage if interrupted); (3) new current.
    if (fs.exists(curPath)) {
        fs.remove(prevPath);
        if (!fs.rename(curPath, prevPath)) {
            res.message = "could not rotate the previous known-good";
            return res;
        }
    }
    if (!fs.rename(curTmp, curPath)) {
        res.message = "could not commit the known-good manifest";
        return res;
    }
    collectGarbage(fs);
    res.ok = true;
    res.message = "saved " + res.manifest.version + " as last known-good" +
                  (signedNow ? " (signature verified: authenticated)" + sig2Note(res.sig2)
                             : std::string(" (no matching signature: not authenticated)"));
    return res;
}

Result discardStaged(FwFs &fs) {
    Result res;
    if (!fs.exists(manifestPath(Slot::Staged))) {
        res.message = "nothing is staged";
        return res;
    }
    fs.remove(manifestPath(Slot::Staged) + ".tmp");
    res.ok = fs.remove(manifestPath(Slot::Staged));
    collectGarbage(fs);
    res.message = res.ok ? "staged update discarded" : "could not remove the staged manifest";
    return res;
}

bool verifySlotImage(FwFs &fs, Slot s, Progress progress) {
    Manifest m;
    return readSlot(fs, s, m) && hashFile(fs, absPath(m.file), m.size, progress, "Verifying") == m.sha256;
}

std::string hashRunning(FwSource &running, Progress progress) {
    const uint32_t len = running.length();
    if (!len) return "";
    FwSha256 sha;
    uint8_t buf[BUF];
    for (uint32_t off = 0; off < len;) {
        const size_t n = len - off < BUF ? len - off : BUF;
        if (!running.read(off, buf, n)) return "";
        sha.update(buf, n);
        off += n;
        if (progress) progress(off, len, "Checking running firmware");
    }
    uint8_t d[32];
    sha.finish(d);
    return FwSha256::hex(d);
}
} // namespace fwstore
