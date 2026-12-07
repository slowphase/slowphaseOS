"""Compile the actual clock-update function with fake platform/network APIs.
Tests resource lifetime on success/timeout and repeated calls, not radio behaviour.
"""
import os
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'slowphaseOS/src/core/utils.cpp').read_text()
start = source.index('void updateClockTimezone() {')
end = source.index('\n#if !defined(HAS_RTC)', start)
function = source[start:end]
harness = r'''
#include <cassert>
#include <ctime>
#include <string>
#include <vector>
std::vector<std::string> events;
struct FakeClient {
    bool succeed=true, opened=false;
    int offset=0, attempts=0, closed=0;
    void begin() { assert(!opened); opened=true; events.push_back("begin"); }
    bool update() { assert(opened); ++attempts; events.push_back("update"); return succeed; }
    void end() { assert(opened); opened=false; ++closed; events.push_back("end"); }
    void setTimeOffset(int n) { offset=n; }
    time_t getEpochTime() { return 1800000000+offset; }
} timeClient;
struct { int tmz=10; bool dst=false; } bruceConfig;
struct FakeRtc {
    time_t epoch=0;
    void setTime(time_t t) { epoch=t; }
    tm getTimeStruct() { return {}; }
} rtc;
time_t localTime=0;
bool clock_set=false;
void updateTimeStr(tm) { events.push_back("display"); }
struct timeval { time_t tv_sec; long tv_usec; };
int settimeofday(timeval* tv, void*) { assert(tv->tv_sec==localTime); return 0; }
#define RAM_LOG(stage) events.push_back(stage)
'''
# Avoid a host timeval collision: use the platform-provided type instead.
harness = harness.replace('#include <ctime>', '#include <ctime>\n#include <sys/time.h>')
harness = harness.replace('struct timeval { time_t tv_sec; long tv_usec; };\n', '')
harness = harness.replace('int settimeofday(timeval* tv, void*)', 'int fakeSetTime(timeval* tv, void*)')
function = function.replace('settimeofday(', 'fakeSetTime(')
main = r'''
int main() {
    for (bool success : {true, false, true}) {
        events.clear(); timeClient.succeed=success;
        updateClockTimezone();
        assert(!timeClient.opened);
        assert(clock_set && rtc.epoch==1800036000 && localTime==rtc.epoch);
        assert(events==std::vector<std::string>({"begin","update","clock NTP returned","end","clock socket freed","display"}));
    }
    assert(timeClient.attempts==3 && timeClient.closed==3);
}
'''
with tempfile.TemporaryDirectory(prefix='clock-test-') as temp:
    test = Path(temp) / 'clock.cpp'
    test.write_text(harness + function + main)
    binary = Path(temp) / 'clock'
    subprocess.run([os.environ.get('CXX', 'clang++'), '-std=c++20', str(test), '-o', str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
print('PASS: actual clock function releases socket on success and timeout; repeated updates reopen it; existing clock/timezone/display flow retained. Platform calls simulated.')
