#pragma once
// Interface between the screenshot scenes and the host runtime.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <initializer_list>

struct HostStep {
    std::string op;   // key | wait | shot | call | until
    std::string arg;  // key name or shot name
    uint32_t n = 0;   // wait: simulated milliseconds
    std::function<void()> fn;
    std::function<bool()> cond;
};

namespace scr {
inline HostStep key(const std::string &k) { return {"key", k}; }
// Types text on the keyboard, one key every 60 ms.
inline std::vector<HostStep> typeText(const std::string &t) { std::vector<HostStep> v; for (char c : t) v.push_back(key(std::string("char:") + c)); return v; }
inline HostStep idle(uint32_t ms) { return {"wait", "", ms}; }
inline HostStep shot(const std::string &name) { return {"shot", name}; }
inline HostStep call(std::function<void()> f) { HostStep s{"call"}; s.fn = std::move(f); return s; }
inline HostStep until(std::function<bool()> c) { HostStep s{"until"}; s.cond = std::move(c); return s; }
} // namespace scr

void hostSetOutput(const std::string &dir);
void hostCalibrate();
void hostRun(const std::vector<HostStep> &script);
void hostCapture(const std::string &name);
void hostAllowTask(const char *name);
void hostSetKeyHandlers(void (*press)(const std::string &), bool (*busy)());
uint32_t hostNow();
void hostSetFirmwareImage(const std::string &path); // contents of the slowph application slot
void hostInsertSd(bool inserted);                    // a microSD card (in-memory) is present
bool hostSdInserted();
void hostSdExport(const std::string &dir); // save the card's files to a folder
void hostSdImport(const std::string &dir); // load a folder onto the card
