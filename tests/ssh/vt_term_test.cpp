// Exercises the real slowphaseOS terminal emulator with typical shell output.
#include "slowphaseOS/src/modules/slowphase/vt_term.cpp"
#include <cassert>
#include <cstdio>
#include <string>

static std::string row(const VtTerm &t, int r) {
    std::string s;
    for (int c = 0; c < t.cols(); ++c) s += t.cell(r, c);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}
static void feed(VtTerm &t, const char *s) { t.feed(s, strlen(s)); }

int main() {
    VtTerm t;
    t.reset(40, 15);
    feed(t, "user@hostname:~$ ");
    assert(row(t, 0) == "user@hostname:~$" && t.cursorX() == 17);
    // Typing, then bash-style backspace erase: BS, space, BS
    feed(t, "ls -lx\b \b");
    assert(row(t, 0) == "user@hostname:~$ ls -l" && t.cursorX() == 22);
    feed(t, "\r\nfile1  file2\r\n");
    assert(row(t, 1) == "file1  file2" && t.cursorY() == 2 && t.cursorX() == 0);
    // History recall redraw: CR then erase-to-end, new text
    feed(t, "user@hostname:~$ uptime");
    feed(t, "\r\x1b[Kuser@hostname:~$ df -h");
    assert(row(t, 2) == "user@hostname:~$ df -h");
    // Colours and OSC title are ignored, not printed
    feed(t, "\r\n\x1b[01;32mgreen\x1b[0m \x1b]0;title\x07" "end");
    assert(row(t, 3) == "green end");
    // Auto-wrap at 40 columns with deferred wrap
    t.reset(40, 15);
    std::string longLine(45, 'a');
    feed(t, longLine.c_str());
    assert(row(t, 0) == std::string(40, 'a') && row(t, 1) == "aaaaa" && t.cursorX() == 5);
    // Exactly 40 chars then CRLF must not leave a blank line
    t.reset(40, 15);
    feed(t, std::string(40, 'b').c_str()); feed(t, "\r\nnext");
    assert(row(t, 1) == "next");
    // Scrolling past the bottom keeps the newest lines
    t.reset(40, 3);
    feed(t, "1\r\n2\r\n3\r\n4");
    assert(row(t, 0) == "2" && row(t, 1) == "3" && row(t, 2) == "4");
    // Cursor addressing, clear screen, erase line modes
    t.reset(40, 5);
    feed(t, "hello world\x1b[1;7HX\x1b[1;3H\x1b[1K");
    assert(row(t, 0) == "   lo Xorld");
    feed(t, "\x1b[2J\x1b[H");
    for (int r = 0; r < 5; ++r) assert(row(t, r).empty());
    assert(t.cursorX() == 0 && t.cursorY() == 0);
    // Insert/delete characters (readline editing)
    feed(t, "abcdef\x1b[4D\x1b[2P");
    assert(row(t, 0) == "abef");
    feed(t, "\x1b[2@XY");
    assert(row(t, 0) == "abXYef");
    // Scroll region and reverse index (as used by less/nano)
    t.reset(40, 5);
    feed(t, "top\r\nr1\r\nr2\r\nr3\r\nbot\x1b[2;4r\x1b[4;1H\n");
    assert(row(t, 0) == "top" && row(t, 1) == "r2" && row(t, 3).empty() && row(t, 4) == "bot");
    feed(t, "\x1b[2;1H\x1bM");
    assert(row(t, 1).empty() && row(t, 2) == "r2");
    // Cursor visibility and hostile input never escape bounds
    feed(t, "\x1b[?25l"); assert(!t.cursorVisible());
    feed(t, "\x1b[?25h"); assert(t.cursorVisible());
    feed(t, "\x1b[999;999H\x1b[99999C\x1b[99999A\x1b[50P\x1b[50@\x1b[99L\x1b[99M");
    assert(t.cursorX() >= 0 && t.cursorX() < 40 && t.cursorY() >= 0 && t.cursorY() < 5);
    unsigned seed = 1;
    for (int i = 0; i < 200000; ++i) {
        seed = seed * 1103515245 + 12345;
        t.feedByte(static_cast<uint8_t>(seed >> 16));
        assert(t.cursorX() >= 0 && t.cursorX() < t.cols() && t.cursorY() >= 0 && t.cursorY() < t.rows());
    }
    // UTF-8 shows one placeholder per character
    t.reset(40, 5);
    feed(t, "a\xc3\xa9" "b\xe2\x94\x80" "c");
    assert(row(t, 0) == "a?b?c");
    // Dirty tracking: only touched rows are marked
    t.reset(40, 5);
    for (int r = 0; r < 5; ++r) t.clearDirty(r);
    feed(t, "\x1b[3;1Hx");
    assert(!t.rowDirty(0) && t.rowDirty(2));
    puts("PASS: shell prompt, typing, backspace erase and history redraw render correctly");
    puts("PASS: colours/OSC ignored; deferred auto-wrap; scrolling keeps newest lines");
    puts("PASS: cursor addressing, erase, insert/delete chars, scroll region, reverse index");
    puts("PASS: 200,000 random bytes and extreme parameters never leave the grid");
    puts("PASS: UTF-8 placeholder and per-row dirty tracking");
}
