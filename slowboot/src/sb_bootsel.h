#pragma once
#include "sb_core.h"
// Stage 4a: the only flash write slowboot can make. Selects the slowphaseOS slot in
// otadata (esp_ota_set_boot_partition) and restarts. Refuses unless this is the slowboot
// layout and the installed image is a valid slowphaseOS. Returns only on refusal or error.
const char *startSlowphase(const sb::FlashFacts &f);
