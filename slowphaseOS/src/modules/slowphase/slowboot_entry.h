#pragma once
// Ways from slowphaseOS into slowboot (docs/SLOWBOOT.md, section 4). Only active on
// the slowboot layout (factory app at 0x10000, a single ota_0). Under Launcher they are hidden.

// True when the partition table is the slowboot layout.
bool slowbootLayoutPresent();

// Selects the factory partition (slowboot) and restarts. This is the only flash write in
// slowphaseOS: esp_ota_set_boot_partition(factory) erases otadata. Returns only on error.
const char *restartIntoSlowboot();

// Boot-time S key: call slowbootKeyWatchStart() before the input task starts and
// slowbootKeyRequested() after the boot logo; true if S was pressed meanwhile.
void slowbootKeyWatchStart();
bool slowbootKeyRequested();
