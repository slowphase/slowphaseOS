#pragma once
// Host file-system shim: an in-memory tree, enough for the screenshot scenes.
#include "Arduino.h"
#include <map>
#include <memory>
#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"
namespace fs {
enum SeekMode { SeekSet = 0, SeekCur = 1, SeekEnd = 2 };
struct MemNode { std::string data; bool dir = false; };
class File : public Stream {
public:
    std::shared_ptr<std::map<std::string, MemNode>> tree; std::string path; size_t pos = 0; bool ok = false, write_ = false;
    std::vector<std::string> kids; size_t kidPos = 0;
    File() {}
    explicit operator bool() const { return ok; }
    size_t write(uint8_t b) override { if (!ok || !write_) return 0; (*tree)[path].data.push_back((char)b); return 1; }
    size_t write(const uint8_t *b, size_t n) override { size_t k = 0; while (n--) k += write(*b++); return k; }
    int available() override { return ok ? (int)((*tree)[path].data.size() - pos) : 0; }
    int read() override { auto &d = (*tree)[path].data; return pos < d.size() ? (uint8_t)d[pos++] : -1; }
    int peek() override { auto &d = (*tree)[path].data; return pos < d.size() ? (uint8_t)d[pos] : -1; }
    size_t read(uint8_t *buf, size_t n) { size_t k = 0; int c; while (k < n && (c = read()) >= 0) buf[k++] = (uint8_t)c; return k; }
    void flush() override {}
    bool seek(uint32_t p, SeekMode m = SeekSet) { auto s = (*tree)[path].data.size(); pos = m == SeekSet ? p : m == SeekCur ? pos + p : s + p; return pos <= s; }
    size_t position() const { return pos; }
    size_t size() const { return ok ? (*tree)[path].data.size() : 0; }
    void close() { ok = false; }
    const char *name() const { auto s = path.rfind('/'); return path.c_str() + (s == std::string::npos ? 0 : s + 1); }
    const char *path_c() const { return path.c_str(); }
    bool isDirectory() const { return ok && (*tree)[path].dir; }
    File openNextFile(const char * = "r") { File f; if (kidPos < kids.size()) { f.tree = tree; f.path = kids[kidPos++]; f.ok = true; } return f; }
    String readStringUntil(char t) { String s; int c; while ((c = read()) >= 0 && c != t) s += (char)c; return s; }
    String readString() { String s; int c; while ((c = read()) >= 0) s += (char)c; return s; }
    time_t getLastWrite() { return 0; }
};
class FS {
public:
    std::shared_ptr<std::map<std::string, MemNode>> tree = std::make_shared<std::map<std::string, MemNode>>();
    bool mounted = false;
    File open(const char *p, const char *mode = FILE_READ, bool create = false) {
        File f; f.tree = tree; f.path = p;
        if (mode[0] == 'w') { (*tree)[p] = MemNode(); f.ok = true; f.write_ = true; return f; }
        if (mode[0] == 'a') { (*tree)[p]; f.ok = true; f.write_ = true; f.pos = (*tree)[p].data.size(); return f; }
        auto it = tree->find(p); if (it == tree->end()) return f;
        f.ok = true;
        if (it->second.dir) { std::string pre = std::string(p) + (std::string(p) == "/" ? "" : "/"); for (auto &kv : *tree) if (kv.first.rfind(pre, 0) == 0 && kv.first.find('/', pre.size()) == std::string::npos && kv.first != p) f.kids.push_back(kv.first); }
        return f;
    }
    File open(const String &p, const char *mode = FILE_READ, bool c = false) { return open(p.c_str(), mode, c); }
    bool exists(const char *p) { return tree->count(p) > 0; }
    bool exists(const String &p) { return exists(p.c_str()); }
    bool mkdir(const char *p) { (*tree)[p].dir = true; return true; }
    bool mkdir(const String &p) { return mkdir(p.c_str()); }
    bool remove(const char *p) { return tree->erase(p) > 0; }
    bool remove(const String &p) { return remove(p.c_str()); }
    bool rename(const char *a, const char *b) { auto it = tree->find(a); if (it == tree->end()) return false; (*tree)[b] = it->second; tree->erase(a); return true; }
    bool rename(const String &a, const String &b) { return rename(a.c_str(), b.c_str()); }
    bool rmdir(const char *p) { return remove(p); }
    bool rmdir(const String &p) { return remove(p.c_str()); }
    void put(const std::string &p, const std::string &d) { (*tree)[p].data = d; for (size_t s = p.find('/', 1); s != std::string::npos; s = p.find('/', s + 1)) (*tree)[p.substr(0, s)].dir = true; (*tree)["/"].dir = true; }
};
}
using fs::FS; using fs::File; using fs::SeekMode; using fs::SeekSet; using fs::SeekCur; using fs::SeekEnd;
