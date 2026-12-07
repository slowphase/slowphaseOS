#pragma once
// The install hand-over record between slowphaseOS and slowboot (docs/SLOWBOOT.md 5.1).
// Two copies on SD with a sequence number and checksum. Advisory only: slowboot trusts flash
// facts first. Shared source: slowphaseOS writes "requested", slowboot the later phases.
#include "fw_store.h"
#include <stdint.h>
#include <string>

namespace sb {

enum class Phase { None, Requested, Writing, Written, Activated };
const char *phaseName(Phase p);
struct TxRecord {
    bool valid = false;
    uint32_t seq = 0;
    Phase phase = Phase::None;
    std::string sha256, version;
};
constexpr const char *TX_A = "/slowphase/firmware/slowboot-tx-a.txt";
constexpr const char *TX_B = "/slowphase/firmware/slowboot-tx-b.txt";
std::string formatTx(const TxRecord &t);                 // includes a checksum line
bool parseTx(const std::string &text, TxRecord &out);  // false if damaged in any way
TxRecord readTx(FwFs &fs);                               // best valid copy, or invalid
bool writeTx(FwFs &fs, TxRecord t);                      // next seq into the older copy

} // namespace sb
