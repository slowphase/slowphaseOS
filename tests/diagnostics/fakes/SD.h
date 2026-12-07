#pragma once
#include "fake_env.h"
#define FILE_WRITE "w"
inline std::string testSdText;
inline bool testSdOpenOk = true;
struct FakeFile {
    bool ok = false;
    explicit operator bool() const { return ok; }
    void print(const char *t) { testSdText += t; }
    void printf(const char *fmt, ...) {
        char b[256]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof(b), fmt, a); va_end(a); testSdText += b;
    }
    void close() {}
};
using File = FakeFile;
struct {
    bool exists(const char *) { return true; }
    bool mkdir(const char *) { return true; }
    File open(const char *, const char *) { testSdText.clear(); return File{testSdOpenOk}; }
} inline SD;
