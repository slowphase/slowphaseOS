#pragma once
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include "WString.h"
class __FlashStringHelper;
class Print;
class Printable { public: virtual ~Printable() {} virtual size_t printTo(Print &p) const = 0; };
class Print {
public:
    virtual ~Print() {}
    virtual size_t write(uint8_t) = 0;
    virtual size_t write(const uint8_t *b, size_t n) { size_t k = 0; while (n--) k += write(*b++); return k; }
    size_t write(const char *s) { return s ? write((const uint8_t *)s, strlen(s)) : 0; }
    size_t write(const char *s, size_t n) { return write((const uint8_t *)s, n); }
    virtual void flush() {}
    size_t print(const char *s) { return write(s); }
    size_t print(const String &s) { return write(s.c_str()); }
    size_t print(const __FlashStringHelper *s) { return write((const char *)s); }
    size_t print(const Printable &x) { return x.printTo(*this); }
    size_t print(char c) { return write((uint8_t)c); }
    size_t print(unsigned char v, int base = 10) { return print((unsigned long)v, base); }
    size_t print(int v, int base = 10) { return print((long)v, base); }
    size_t print(unsigned v, int base = 10) { return print((unsigned long)v, base); }
    size_t print(long v, int base = 10) { char b[70]; if (base == 16) snprintf(b, sizeof b, "%lX", v); else snprintf(b, sizeof b, "%ld", v); return write(b); }
    size_t print(unsigned long v, int base = 10) { char b[70]; if (base == 16) snprintf(b, sizeof b, "%lX", v); else snprintf(b, sizeof b, "%lu", v); return write(b); }
    size_t print(long long v, int base = 10) { char b[70]; snprintf(b, sizeof b, base == 16 ? "%llX" : "%lld", v); return write(b); }
    size_t print(unsigned long long v, int base = 10) { char b[70]; snprintf(b, sizeof b, base == 16 ? "%llX" : "%llu", v); return write(b); }
    size_t print(double v, int d = 2) { char b[64]; snprintf(b, sizeof b, "%.*f", d, v); return write(b); }
    size_t println() { return write("\r\n"); }
    template <class T> size_t println(T v) { size_t n = print(v); return n + println(); }
    template <class T> size_t println(T v, int base) { size_t n = print(v, base); return n + println(); }
    size_t printf(const char *f, ...) { char b[512]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return write(b); }
};
