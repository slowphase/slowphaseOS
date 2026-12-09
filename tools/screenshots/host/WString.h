#pragma once
#include <string>
#include <cstring>
#include <cstdlib>
// Minimal Arduino String on std::string.
class String : public std::string {
public:
    String() {}
    String(const char *s) : std::string(s ? s : "") {}
    String(const std::string &s) : std::string(s) {}
    String(char c) : std::string(1, c) {}
    String(int v) : std::string(std::to_string(v)) {}
    String(unsigned v) : std::string(std::to_string(v)) {}
    String(long v) : std::string(std::to_string(v)) {}
    String(unsigned long v) : std::string(std::to_string(v)) {}
    String(long long v) : std::string(std::to_string(v)) {}
    String(unsigned long long v) : std::string(std::to_string(v)) {}
    String(unsigned char v, int base = 10) : std::string(std::to_string(v)) {}
    String(long v, int base) { char b[70]; snprintf(b, sizeof b, base == 16 ? "%lx" : "%ld", v); assign(b); }
    String(unsigned long v, int base) { char b[70]; snprintf(b, sizeof b, base == 16 ? "%lx" : "%lu", v); assign(b); }
    String(long long v, int base) { char b[70]; snprintf(b, sizeof b, base == 16 ? "%llx" : "%lld", v); assign(b); }
    String(unsigned long long v, int base) { char b[70]; snprintf(b, sizeof b, base == 16 ? "%llx" : "%llu", v); assign(b); }
    String(int v, int base) { char b[34]; snprintf(b, sizeof b, base == 16 ? "%x" : "%d", v); assign(b); }
    String(unsigned v, int base) { char b[34]; snprintf(b, sizeof b, base == 16 ? "%x" : "%u", v); assign(b); }
    String(float v, int d = 2) { char b[64]; snprintf(b, sizeof b, "%.*f", d, (double)v); assign(b); }
    String(double v, int d = 2) { char b[64]; snprintf(b, sizeof b, "%.*f", d, v); assign(b); }
    unsigned int length() const { return (unsigned)size(); }
    void toCharArray(char *buf, unsigned n) const { if (!n) return; strncpy(buf, c_str(), n - 1); buf[n - 1] = 0; }
    char charAt(unsigned i) const { return i < size() ? (*this)[i] : 0; }
    String substring(unsigned a, unsigned b = (unsigned)-1) const { if (a > size()) return String(); return String(std::string::substr(a, b == (unsigned)-1 ? npos : b - a)); }
    int indexOf(char c, unsigned from = 0) const { auto p = find(c, from); return p == npos ? -1 : (int)p; }
    int indexOf(const String &s, unsigned from = 0) const { auto p = find(s, from); return p == npos ? -1 : (int)p; }
    long toInt() const { return atol(c_str()); }
    bool isEmpty() const { return empty(); }
    void trim() { size_t a = find_first_not_of(" \t\r\n"); size_t b = find_last_not_of(" \t\r\n"); if (a == npos) clear(); else assign(std::string::substr(a, b - a + 1)); }
    void replace(const String &f, const String &t) { if (f.empty()) return; size_t p = 0; while ((p = find(f, p)) != npos) { std::string::replace(p, f.size(), t); p += t.size(); } }
    bool startsWith(const String &s) const { return rfind(s, 0) == 0; }
    void toUpperCase() { for (auto &c : *this) c = toupper(c); }
    bool concat(const String &s) { append(s); return true; }
    bool concat(const char *s) { if (s) append(s); return true; }
    bool concat(char c) { push_back(c); return true; }
    bool concat(const char *s, unsigned n) { append(s, n); return true; }
    bool concat(int v) { append(std::to_string(v)); return true; }
    bool equals(const String &s) const { return *this == s; }
    bool equalsIgnoreCase(const String &s) const { if (size() != s.size()) return false; for (size_t i = 0; i < size(); ++i) if (tolower((*this)[i]) != tolower(s[i])) return false; return true; }
    bool endsWith(const String &s) const { return size() >= s.size() && compare(size() - s.size(), s.size(), s) == 0; }
    int lastIndexOf(char c) const { auto p = rfind(c); return p == npos ? -1 : (int)p; }
    void toLowerCase() { for (auto &c : *this) c = tolower(c); }
    float toFloat() const { return atof(c_str()); }
    double toDouble() const { return atof(c_str()); }
    void remove(unsigned i, unsigned n = (unsigned)-1) { if (i < size()) erase(i, n); }
    void getBytes(unsigned char *b, unsigned n) const { toCharArray((char *)b, n); }
    void setCharAt(unsigned i, char c) { if (i < size()) (*this)[i] = c; }
    String &operator+=(const String &s) { append(s); return *this; }
    String &operator+=(int v) { append(std::to_string(v)); return *this; }
    String &operator+=(unsigned v) { append(std::to_string(v)); return *this; }
    String &operator+=(long v) { append(std::to_string(v)); return *this; }
    String &operator+=(unsigned long v) { append(std::to_string(v)); return *this; }
    String &operator+=(const char *s) { append(s ? s : ""); return *this; }
    String &operator+=(char c) { push_back(c); return *this; }
};
template <class T> inline String operator+(const String &a, T v) { String r(a); r += String(v); return r; }
inline String operator+(const String &a, const String &b) { String r(a); r += b; return r; }
inline String operator+(const String &a, const char *b) { String r(a); r += b; return r; }
inline String operator+(const char *a, const String &b) { String r(a); r += b; return r; }
