#include "../../slowphaseOS/src/modules/slowphase/text_wrap.h"
#include <cassert>
#include <cstdio>
int main() {
    auto w = slowphaseWrap("Save the running firmware (0.0.14) as known-good? Only do this if it has been working well.", 38);
    for (auto &l : w) { assert(l.size() <= 38); std::printf("|%s|\n", l.c_str()); }
    assert(w.size() == 3 && w[0] == "Save the running firmware (0.0.14) as");
    auto x = slowphaseWrap("SLOWPHASE_ID:1:slowphaseOS:0.0.15:abcdefghijklmnop", 20);
    for (auto &l : x) assert(l.size() <= 20);
    assert(x.size() == 3);
    assert(slowphaseWrap("", 10).empty());
    assert(slowphaseWrap("  two   spaces ", 10).size() == 1 && slowphaseWrap("  two   spaces ", 10)[0] == "two spaces");
    std::puts("wrap tests passed");
}
