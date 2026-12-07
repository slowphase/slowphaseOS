#pragma once

#include <stddef.h>
#include <stdint.h>

// Raw keyboard capture for the slowphaseOS terminal. While enabled, the Cardputer
// keyboard driver also pushes every key press here with its modifier state, so the
// terminal can send Ctrl/Alt combinations, arrows, Tab and Esc that Bruce's normal
// KeyStroke path drops or merges. Disabled (no effect) everywhere else.

enum : uint8_t {
    TAP_FN = 1,
    TAP_CTRL = 2,
    TAP_ALT = 4,
    TAP_TAB = 8,
    TAP_BACKSPACE = 16,
    TAP_ENTER = 32,
};

struct TapKey {
    char value;    // character after Shift/Caps, as the keyboard driver computed it
    uint8_t flags; // TAP_* bits
};

extern volatile bool slowphaseKeyTapEnabled;
void slowphaseKeyTapPush(char value, uint8_t flags);
bool slowphaseKeyTapPop(TapKey &out);
void slowphaseKeyTapSetEnabled(bool enabled); // also clears queued keys

// Bytes to send to the remote terminal for one key; returns the count (0 = nothing).
// *quit is set for Fn+Esc, which ends the session instead of sending anything.
size_t slowphaseTranslateKey(const TapKey &key, char out[8], bool *quit);
