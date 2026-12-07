#pragma once
// RGB565 text entry for the colour settings: accepts "B41F", "b41f", "0xB41F" or "#B41F"
// (1 to 4 hex digits). Pure, host-tested.
#include <stdint.h>
#include <string>

inline bool parseRgb565(const std::string &in, uint16_t &out) {
    size_t i = 0, end = in.size();
    while (i < end && in[i] == ' ') ++i;
    while (end > i && in[end - 1] == ' ') --end;
    if (end - i >= 2 && in[i] == '0' && (in[i + 1] == 'x' || in[i + 1] == 'X')) i += 2;
    else if (end - i >= 1 && in[i] == '#') i += 1;
    if (end <= i || end - i > 4) return false;
    uint32_t v = 0;
    for (; i < end; ++i) {
        const char c = in[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0) return false;
        v = v * 16 + (uint32_t)d;
    }
    out = (uint16_t)v;
    return true;
}

inline std::string formatRgb565(uint16_t v) {
    static const char *d = "0123456789ABCDEF";
    std::string s(4, '0');
    for (int k = 3; k >= 0; --k, v >>= 4) s[k] = d[v & 15];
    return s;
}
