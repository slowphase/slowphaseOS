// Real key translation and capture ring for the slowphaseOS terminal.
#include "tests/diagnostics/fakes/fake_env.h"
#include "slowphaseOS/src/modules/slowphase/keytap.cpp"
#include <cstring>

static std::string tr(char v, uint8_t f, bool *quit = nullptr) {
    char out[8]; bool q = false;
    size_t n = slowphaseTranslateKey({v, f}, out, &q);
    if (quit) *quit = q;
    return std::string(out, n);
}

int main() {
    assert(tr('a', 0) == "a" && tr('A', 0) == "A" && tr('~', 0) == "~");
    assert(tr('c', TAP_CTRL) == "\x03" && tr('C', TAP_CTRL) == "\x03" && tr('d', TAP_CTRL) == "\x04");
    assert(tr('z', TAP_CTRL) == "\x1a" && tr('[', TAP_CTRL) == "\x1b" && tr('l', TAP_CTRL) == "\x0c");
    assert(tr(';', TAP_FN) == "\x1b[A" && tr('.', TAP_FN) == "\x1b[B");
    assert(tr('/', TAP_FN) == "\x1b[C" && tr(',', TAP_FN) == "\x1b[D");
    assert(tr(';', 0) == ";" && tr('.', 0) == ".");           // plain keys still type
    assert(tr('`', 0) == "\x1b");                              // esc key sends Esc
    bool quit = false; assert(tr('`', TAP_FN, &quit).empty() && quit); // Fn+Esc quits
    assert(tr('*', TAP_BACKSPACE) == "\x7f" && tr('*', TAP_BACKSPACE | TAP_FN) == "\x1b[3~");
    assert(tr('(', TAP_ENTER) == "\r" && tr('+', TAP_TAB) == "\t");  // HID codes collide with ( and +
    assert(tr('+', 0) == "+" && tr('*', 0) == "*" && tr('(', 0) == "(");
    assert(tr('b', TAP_ALT) == "\x1b" "b");
    assert(tr('1', TAP_CTRL).empty());
    std::string all;
    for (int c = 0; c < 256; ++c) for (int f = 0; f < 64; ++f) assert(tr((char)c, f).size() <= 4);
    // Capture ring: off by default, ordered, bounded, cleared on enable
    TapKey k{};
    slowphaseKeyTapPush('x', 0); assert(!slowphaseKeyTapPop(k));
    slowphaseKeyTapSetEnabled(true);
    for (int i = 0; i < 40; ++i) slowphaseKeyTapPush('a' + (i % 26), 0);
    int n = 0; char first = 0;
    while (slowphaseKeyTapPop(k)) { if (!n) first = k.value; ++n; }
    assert(n == 31 && first == 'a');
    slowphaseKeyTapPush('q', TAP_CTRL); slowphaseKeyTapSetEnabled(true); assert(!slowphaseKeyTapPop(k));
    slowphaseKeyTapSetEnabled(false); slowphaseKeyTapPush('q', 0); assert(!slowphaseKeyTapPop(k));
    puts("PASS: Ctrl letters, Fn arrows, Esc and Fn+Esc quit, Delete, Alt meta prefix");
    puts("PASS: Enter/Tab/Backspace use physical-key flags, not colliding HID codes");
    puts("PASS: capture ring off by default, ordered, bounded at 31, cleared on enable");
}
