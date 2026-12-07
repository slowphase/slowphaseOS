#include "../../slowphaseOS/src/modules/slowphase/rgb565.h"
#include <cassert>
#include <cstdio>
int main() {
    uint16_t v;
    assert(parseRgb565("B41F", v) && v == 0xB41F);
    assert(parseRgb565("b41f", v) && v == 0xB41F);
    assert(parseRgb565("0xCDDC", v) && v == 0xCDDC);
    assert(parseRgb565("#073F", v) && v == 0x073F);
    assert(parseRgb565("73f", v) && v == 0x073F);
    assert(parseRgb565(" 0 ", v) && v == 0);
    for (const char *bad : {"", "0x", "#", "12345", "G00D", "B4 1F", "-1"}) assert(!parseRgb565(bad, v));
    assert(formatRgb565(0xB41F) == "B41F" && formatRgb565(0x73F) == "073F" && formatRgb565(0) == "0000");
    for (uint32_t c = 0; c <= 0xFFFF; c += 257) { assert(parseRgb565(formatRgb565(c), v) && v == c); }
    puts("PASS: RGB565 colour entry accepts B41F, 0xB41F, #B41F and short forms, refuses bad input, and round-trips");
}
