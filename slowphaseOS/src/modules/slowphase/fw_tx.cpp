#include "fw_tx.h"

#include "fw_sha256.h"
#include <stdio.h>
#include <stdlib.h>

namespace sb {
namespace {
std::string hex16(const std::string &text) {
    FwSha256 h;
    h.update(reinterpret_cast<const uint8_t *>(text.data()), text.size());
    uint8_t d[32];
    h.finish(d);
    return FwSha256::hex(d).substr(0, 16);
}

bool readSmall(FwFs &fs, const std::string &path, std::string &out) {
    auto f = fs.open(path, false);
    if (!f) return false;
    out.clear();
    uint8_t b[256];
    size_t n;
    while ((n = f->read(b, sizeof b)) > 0) {
        out.append(reinterpret_cast<char *>(b), n);
        if (out.size() > 1024) { f->close(); return false; }
    }
    f->close();
    return true;
}

} // namespace

const char *phaseName(Phase p) {
    switch (p) {
    case Phase::Requested: return "requested";
    case Phase::Writing: return "writing";
    case Phase::Written: return "written";
    case Phase::Activated: return "activated";
    default: return "none";
    }
}

std::string formatTx(const TxRecord &t) {
    std::string body = "slowboot-tx=1\nseq=" + std::to_string(t.seq) + "\nphase=" + phaseName(t.phase) +
                       "\nsha256=" + t.sha256 + "\nversion=" + t.version + "\n";
    return body + "check=" + hex16(body) + "\n";
}

bool parseTx(const std::string &text, TxRecord &out) {
    const size_t at = text.rfind("check=");
    if (at == std::string::npos || at == 0 || text[at - 1] != '\n') return false;
    const std::string body = text.substr(0, at);
    std::string check = text.substr(at + 6);
    while (!check.empty() && (check.back() == '\n' || check.back() == '\r')) check.pop_back();
    if (check != hex16(body)) return false;
    static const char *keys[] = {"slowboot-tx", "seq", "phase", "sha256", "version"};
    TxRecord t;
    size_t pos = 0;
    for (int i = 0; i < 5; ++i) {
        const size_t nl = body.find('\n', pos);
        if (nl == std::string::npos) return false;
        const std::string line = body.substr(pos, nl - pos);
        pos = nl + 1;
        const size_t eq = line.find('=');
        if (eq == std::string::npos || line.substr(0, eq) != keys[i]) return false;
        const std::string v = line.substr(eq + 1);
        if (i == 0 && v != "1") return false;
        if (i == 1) {
            if (v.empty() || v.size() > 9 || v.find_first_not_of("0123456789") != std::string::npos) return false;
            t.seq = (uint32_t)strtoul(v.c_str(), nullptr, 10);
        }
        if (i == 2) {
            if (v == "requested") t.phase = Phase::Requested;
            else if (v == "writing") t.phase = Phase::Writing;
            else if (v == "written") t.phase = Phase::Written;
            else if (v == "activated") t.phase = Phase::Activated;
            else if (v == "none") t.phase = Phase::None;
            else return false;
        }
        if (i == 3) t.sha256 = v;
        if (i == 4) t.version = v;
    }
    if (pos != body.size()) return false;
    t.valid = true;
    out = t;
    return true;
}

TxRecord readTx(FwFs &fs) {
    TxRecord a, b;
    std::string text;
    if (!(readSmall(fs, TX_A, text) && parseTx(text, a))) a = TxRecord();
    if (!(readSmall(fs, TX_B, text) && parseTx(text, b))) b = TxRecord();
    if (a.valid && b.valid) return a.seq >= b.seq ? a : b;
    return a.valid ? a : b;
}

bool writeTx(FwFs &fs, TxRecord t) {
    TxRecord a, b;
    std::string text;
    const bool av = readSmall(fs, TX_A, text) && parseTx(text, a);
    const bool bv = readSmall(fs, TX_B, text) && parseTx(text, b);
    const uint32_t top = (av ? a.seq : 0) > (bv ? b.seq : 0) ? (av ? a.seq : 0) : (bv ? b.seq : 0);
    t.seq = top + 1;
    // Overwrite the older or damaged copy only, so the newer one survives an interruption.
    const char *path = !av ? TX_A : !bv ? TX_B : (a.seq <= b.seq ? TX_A : TX_B);
    const std::string body = formatTx(t);
    {
        auto f = fs.open(path, true);
        if (!f) return false;
        const size_t n = f->write(reinterpret_cast<const uint8_t *>(body.data()), body.size());
        f->close();
        if (n != body.size()) return false;
    }
    std::string back;
    return readSmall(fs, path, back) && back == body;
}

} // namespace sb
