// slowphaseOS identity marker, embedded in every build from v0.0.14.
// The Stage 1 firmware checker refuses images without it, so non-slowphaseOS
// firmware cannot be staged by accident. It identifies; it does not authenticate.
#include "slowphase_version.h"

extern "C" __attribute__((used)) const char slowphase_identity[] =
    "SLOWPHASE_ID:1:" SLOWPHASE_APP_NAME ":" SLOWPHASE_VERSION ":";
