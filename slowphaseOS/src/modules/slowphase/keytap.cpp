#include "keytap.h"

#include <freertos/FreeRTOS.h>

volatile bool slowphaseKeyTapEnabled = false;

namespace {
constexpr size_t CAPACITY = 32;
TapKey ring[CAPACITY];
size_t head = 0, tail = 0;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
}

void slowphaseKeyTapPush(char value, uint8_t flags) {
    if (!slowphaseKeyTapEnabled) return;
    portENTER_CRITICAL(&mux);
    const size_t next = (head + 1) % CAPACITY;
    if (next != tail) { // full: drop the newest rather than corrupt order
        ring[head] = {value, flags};
        head = next;
    }
    portEXIT_CRITICAL(&mux);
}

bool slowphaseKeyTapPop(TapKey &out) {
    portENTER_CRITICAL(&mux);
    const bool has = head != tail;
    if (has) {
        out = ring[tail];
        tail = (tail + 1) % CAPACITY;
    }
    portEXIT_CRITICAL(&mux);
    return has;
}

void slowphaseKeyTapSetEnabled(bool enabled) {
    portENTER_CRITICAL(&mux);
    head = tail = 0;
    slowphaseKeyTapEnabled = enabled;
    portEXIT_CRITICAL(&mux);
}

size_t slowphaseTranslateKey(const TapKey &key, char out[8], bool *quit) {
    if (quit) *quit = false;
    const bool fn = key.flags & TAP_FN, ctrl = key.flags & TAP_CTRL, alt = key.flags & TAP_ALT;
    char c = key.value;

    if (key.flags & TAP_ENTER) { out[0] = '\r'; return 1; }
    if (key.flags & TAP_TAB) { out[0] = '\t'; return 1; }
    if (key.flags & TAP_BACKSPACE) {
        if (fn) { out[0] = 0x1B; out[1] = '['; out[2] = '3'; out[3] = '~'; return 4; } // Delete
        out[0] = 0x7F;
        return 1;
    }
    if (c == '`') { // the key labelled "esc"
        if (fn) { if (quit) *quit = true; return 0; }
        out[0] = 0x1B;
        return 1;
    }
    if (fn) { // Fn + ; , . /  are the printed arrow keys
        char dir = 0;
        if (c == ';') dir = 'A';
        else if (c == '.') dir = 'B';
        else if (c == '/') dir = 'C';
        else if (c == ',') dir = 'D';
        if (dir) { out[0] = 0x1B; out[1] = '['; out[2] = dir; return 3; }
    }
    if (ctrl) {
        if (c >= 'a' && c <= 'z') c = c - 'a' + 'A';
        if (c >= '@' && c <= '_') { out[0] = c & 0x1F; return 1; } // Ctrl+A..Z, [ \ ] ^ _
        if (c == ' ') { out[0] = 0; return 1; }
        if (c == '?') { out[0] = 0x7F; return 1; }
        return 0;
    }
    if (c < 0x20 || c > 0x7E) return 0;
    if (alt) { out[0] = 0x1B; out[1] = c; return 2; } // Meta prefix
    out[0] = c;
    return 1;
}
