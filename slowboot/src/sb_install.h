#pragma once
#include "sb_core.h"
// Stage 5 installer (sb_install.cpp, the only file that writes the slowphaseOS slot).
// sbInstall: clears the boot selection (both otadata sectors checked blank), writes the image
// into ota_0 with esp_ota_begin/write/end, reads it back and compares SHA-256 with the signed
// record, then activates and restarts. Run only after preflight() passed and the user confirmed.
// Returns only on failure (the reason); on success the device restarts into the trial boot.
std::string sbInstall(FwFs &fs, const sb::FlashFacts &f, const fwstore::Manifest &m, const fwstore::Progress &progress);
// Selects the already-written, verified image in ota_0 and restarts (no write).
std::string sbActivate(FwFs &fs, const sb::FlashFacts &f, const fwstore::Manifest &m);
