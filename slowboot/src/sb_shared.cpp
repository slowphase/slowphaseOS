// The firmware-store sources are shared with slowphaseOS, not copied: slowboot compiles
// the very same files, so the two can never disagree about what is valid.
#include "../../slowphaseOS/src/modules/slowphase/fw_ed25519.cpp"
#include "../../slowphaseOS/src/modules/slowphase/fw_sha256.cpp"
#include "../../slowphaseOS/src/modules/slowphase/fw_sig.cpp"
#include "../../slowphaseOS/src/modules/slowphase/fw_image.cpp"
#include "../../slowphaseOS/src/modules/slowphase/fw_store.cpp"
#include "../../slowphaseOS/src/modules/slowphase/fw_arduino.cpp"
#include "../../slowphaseOS/src/modules/slowphase/fw_tx.cpp"
#include "../../slowphaseOS/src/modules/slowphase/text_wrap.cpp"
