// slowphaseOS Lab: classroom science tools (timing, calculator, conversions, reference, random,
// practical calculators). Screens only; the maths and data are in lab_core / lab_elements.
// Memory: no permanent buffers. Everything here lives on the stack or heap while Lab is open.
#include "lab_app.h"
#include "lab_core.h"
#include "core/display.h"
#include "modules/others/audio.h"
#include "modules/slowphase/keytap.h"
#include "modules/slowphase/slowphase_ui.h"
#include <cmath>
#include <cstring>
#include <esp_random.h>
#include <esp_timer.h>
#include <globals.h>

using namespace spui;

namespace {

// ============================================================ keys

// Raw keys (letters, digits, symbols) for typing screens. Lists use spui::menu's keys instead.
struct Key {
    char c = 0;
    bool enter = false, back = false, del = false, tab = false;
    bool up = false, down = false, left = false, right = false; // Fn + ; . , /
};

struct Typing { // raw key capture for the life of a typing screen
    Typing() { slowphaseKeyTapSetEnabled(true); }
    ~Typing() { slowphaseKeyTapSetEnabled(false); (void)readKeys(); }
};

bool popKey(Key &k) {
    TapKey t;
    (void)readKeys(); // Bruce sets its own flags for the same press: drop them
    if (!slowphaseKeyTapPop(t)) return false;
    k = Key();
    const bool fn = t.flags & TAP_FN;
    if (t.flags & TAP_ENTER) k.enter = true;
    else if (t.flags & TAP_BACKSPACE) k.del = true;
    else if (t.flags & TAP_TAB) k.tab = true;
    else if (t.value == '`') k.back = true;
    else if (fn && t.value == ';') k.up = true;
    else if (fn && t.value == '.') k.down = true;
    else if (fn && t.value == ',') k.left = true;
    else if (fn && t.value == '/') k.right = true;
    else if (t.value >= 0x20 && t.value <= 0x7E) k.c = t.value;
    return true;
}

Key waitKey() {
    Key k;
    while (!popKey(k)) vTaskDelay(pdMS_TO_TICKS(10));
    return k;
}

int64_t nowUs() { return esp_timer_get_time(); }

// ============================================================ sound

// The alarm was asked for, so it sounds even if keyboard sounds are off in Config.
void beep(unsigned hz, unsigned ms) {
    const int was = bruceConfig.soundEnabled;
    bruceConfig.soundEnabled = 1;
    _tone(hz, ms);
    bruceConfig.soundEnabled = was;
}

// ============================================================ shared screens

int pick(const char *title, const std::vector<MenuItem> &items, int &sel, const std::string &st = "") {
    MenuSpec s;
    s.title = title;
    s.status = st;
    return menu(s, items, sel);
}

void show(const char *title, const std::vector<Line> &lines) { report(title, -1, "", lines); }

// A one-line text box (GLCD x2), showing the end of the text when it is long.
void drawBox(int y, const std::string &textIn, bool cursor) {
    tft.fillRoundRect(4, y, 232, 20, 3, SURFACE);
    std::string s = textIn + (cursor ? "_" : " ");
    const int room = 18;
    if ((int)s.size() > room) s = s.substr(s.size() - room);
    text(10, y + 3, s.c_str(), TEXT, SURFACE, 2);
}

// Type a line. Returns false for Esc. `error` (if any) is shown under the box until the next key.
bool editLine(const char *title, const char *prompt, std::string &value, const char *note = nullptr,
              std::string error = "", size_t maxLen = 40) {
    Typing typing;
    frame(title);
    text(8, 22, prompt, secondary(), bg());
    if (note) text(8, 66, note, MUTED, bg());
    footer("OK done  del erase  ` back");
    for (;;) {
        drawBox(36, value, true);
        tft.fillRect(0, 80, W, 30, bg());
        if (!error.empty()) text(8, 84, error.c_str(), ERROR, bg());
        Key k = waitKey();
        error.clear();
        if (k.back) return false;
        if (k.enter) return true;
        if (k.del) { if (!value.empty()) value.pop_back(); continue; }
        if (k.c && value.size() < maxLen) value += k.c;
    }
}

// Ask for a number (a small sum like 2*9.8 is fine). blank != nullptr allows an empty answer.
bool askNumber(const char *title, const char *prompt, double &out, bool *blank = nullptr, std::string start = "",
               const char *note = nullptr) {
    std::string t = start, err;
    for (;;) {
        if (!editLine(title, prompt, t, note, err)) return false;
        if (t.find_first_not_of(' ') == std::string::npos) {
            if (blank) { *blank = true; return true; }
            err = "Type a number";
            continue;
        }
        lab::Eval r = lab::number(t);
        if (r.ok) { out = r.value; if (blank) *blank = false; return true; }
        err = r.error;
    }
}

bool askDuration(const char *title, const char *prompt, double &secs, std::string &t) {
    std::string err;
    for (;;) {
        if (!editLine(title, prompt, t, "e.g. 90, 1:30 or 1:00:00", err)) return false;
        if (lab::parseDuration(t, secs)) return true;
        err = "Use seconds or m:ss";
    }
}

std::string withUnit(double v, const char *unit, int maxChars = 22) {
    std::string s = lab::fmt(v, maxChars);
    if (unit && *unit) { s += " "; s += unit; }
    return s;
}

// Big centred text, opaque, clearing the band first when the width changed.
void bigText(int y, const std::string &s, uint8_t size, uint16_t colour, int &lastW) {
    const int w = (int)s.size() * 6 * size;
    if (w != lastW) { tft.fillRect(0, y, W, 8 * size, bg()); lastW = w; }
    text((W - w) / 2, y, s.c_str(), colour, bg(), size);
}

// ============================================================ timing

void stopwatch() {
    Typing typing;
    bool running = false;
    int64_t startUs = 0;
    double held = 0;
    std::vector<double> splits;
    int scroll = 0, lastW = -1;
    bool full = true;
    auto elapsed = [&]() { return held + (running ? (nowUs() - startUs) / 1e6 : 0); };
    int64_t lastDraw = 0;
    const char *lastStatus = nullptr;
    for (;;) {
        if (full) {
            frame("Stopwatch");
            lastStatus = nullptr;
            footer("OK start/stop  spc split  r reset");
            lastW = -1;
            full = false;
            lastDraw = 0;
        }
        const int64_t t = nowUs();
        if (t - lastDraw > 40000 || lastDraw == 0) {
            const char *st = running ? "RUNNING" : (elapsed() > 0 ? "STOPPED" : "READY");
            if (st != lastStatus) { status(st, running ? SUCCESS : MUTED); lastStatus = st; }
            bigText(22, lab::clock(elapsed()), 3, TEXT, lastW);
            if (lastDraw == 0) {
                tft.fillRect(0, 50, W, 76, bg());
                if (!splits.empty()) {
                    text(8, 52, "Split", MUTED, bg());
                    text(70, 52, "Time", MUTED, bg());
                    text(160, 52, "Lap", MUTED, bg());
                    const int n = (int)splits.size();
                    for (int r = 0; r < 6; ++r) {
                        const int i = n - 1 - scroll - r; // newest first
                        if (i < 0) break;
                        const double lap = splits[i] - (i ? splits[i - 1] : 0);
                        char num[8];
                        snprintf(num, sizeof(num), "%d", i + 1);
                        const int y = 63 + r * 10;
                        text(8, y, num, secondary(), bg());
                        text(70, y, lab::clock(splits[i]).c_str(), TEXT, bg());
                        text(160, y, lab::clock(lap).c_str(), TEXT, bg());
                    }
                    if (n > 6) scrollbar(236, 63, 58, scroll, 6, n);
                }
            }
            lastDraw = t;
        }
        Key k;
        if (!popKey(k)) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
        if (k.back) return;
        if (k.enter) {
            if (running) { held = elapsed(); running = false; }
            else { startUs = nowUs(); running = true; }
            lastDraw = 0; // redraw time and status now
        } else if ((k.c == ' ' || k.c == 'l' || k.c == 's') && running) {
            splits.push_back(elapsed());
            scroll = 0;
            lastDraw = 0;
        } else if ((k.c == 'r' || k.c == 'R') && !running) {
            held = 0;
            splits.clear();
            scroll = 0;
            lastDraw = 0;
        } else if ((k.c == ';' || k.up) && scroll > 0) { --scroll; lastDraw = 0; }
        else if ((k.c == '.' || k.down) && scroll + 6 < (int)splits.size()) { ++scroll; lastDraw = 0; }
    }
}

// Alarm until a key: three short beeps a second, flashing "TIME UP".
void alarm(const char *title) {
    Typing typing;
    frame(title);
    footer("any key stops the alarm");
    int lastW = -1;
    for (int cycle = 0;; ++cycle) {
        const uint16_t c = cycle % 2 ? WARNING : TEXT;
        bigText(45, "TIME UP", 3, c, lastW);
        for (int b = 0; b < 3; ++b) {
            beep(2200, 120);
            Key k;
            if (popKey(k)) return;
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        for (int w = 0; w < 30; ++w) {
            Key k;
            if (popKey(k)) return;
            vTaskDelay(pdMS_TO_TICKS(16));
        }
    }
}

void countdown() {
    static std::string last = "5:00";
    for (;;) {
        double total;
        if (!askDuration("Countdown", "Time (m:ss or seconds)", total, last)) return;
        if (total <= 0) continue;
        Typing typing;
        bool running = true, full = true;
        double left = total;
        int64_t mark = nowUs();
        int lastW = -1;
        std::string shown;
        bool again = false;
        for (;;) {
            if (running) {
                const int64_t t = nowUs();
                left -= (t - mark) / 1e6;
                mark = t;
            }
            if (full) {
                frame("Countdown");
                footer("OK pause  r restart  ` back");
                full = false;
                shown.clear();
            }
            const std::string s = lab::clock(left, false);
            if (s != shown) {
                status(running ? "RUNNING" : "PAUSED", running ? SUCCESS : WARNING);
                bigText(40, s, 5, TEXT, lastW);
                shown = s;
            }
            if (left <= 0) {
                alarm("Countdown");
                again = true;
                break;
            }
            Key k;
            if (popKey(k)) {
                if (k.back) return;
                if (k.enter) { running = !running; mark = nowUs(); shown.clear(); }
                if (k.c == 'r' || k.c == 'R') { left = total; mark = nowUs(); running = true; shown.clear(); }
            }
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (!again) return;
    }
}

void intervalTimer() {
    static std::string workT = "0:30", restT = "0:10";
    double work, rest, roundsD;
    if (!askDuration("Interval timer", "Work time", work, workT) || work <= 0) return;
    if (!askDuration("Interval timer", "Rest time (0 for none)", rest, restT)) return;
    if (!askNumber("Interval timer", "Rounds (0 = until stopped)", roundsD, nullptr, "8")) return;
    const int rounds = roundsD < 0 ? 0 : (int)roundsD;
    Typing typing;
    int round = 1;
    bool resting = false, running = true, full = true;
    double left = work;
    int64_t mark = nowUs();
    int lastW = -1, lastTick = -1;
    std::string shown;
    beep(1500, 200);
    for (;;) {
        if (running) {
            const int64_t t = nowUs();
            left -= (t - mark) / 1e6;
            mark = t;
        }
        if (left <= 0) { // next phase
            if (!resting && rest > 0 && (rounds == 0 || round < rounds)) {
                resting = true;
                left += rest;
                beep(900, 300);
            } else if (rounds && round >= rounds) {
                beep(1500, 600);
                frame("Interval timer");
                text(8, 50, "All rounds done", SUCCESS, bg(), 2);
                footer("any key: back");
                waitKey();
                return;
            } else {
                resting = false;
                ++round;
                left += work;
                beep(1500, 200);
            }
            full = true;
            lastTick = -1;
        }
        const int whole = (int)ceil(left);
        if (running && whole <= 3 && whole >= 1 && whole != lastTick) { beep(1000, 60); lastTick = whole; }
        if (full) {
            frame("Interval timer");
            footer("OK pause  ` back");
            text(8, 20, resting ? "REST" : "WORK", resting ? WARNING : SUCCESS, bg(), 3);
            char r[32];
            if (rounds) snprintf(r, sizeof(r), "Round %d of %d", round, rounds);
            else snprintf(r, sizeof(r), "Round %d", round);
            textRight(232, 28, r, secondary(), bg());
            full = false;
            shown.clear();
            lastW = -1;
        }
        const std::string s = lab::clock(left, false);
        if (s != shown) {
            status(running ? "RUNNING" : "PAUSED", running ? SUCCESS : WARNING);
            bigText(56, s, 5, TEXT, lastW);
            shown = s;
        }
        Key k;
        if (popKey(k)) {
            if (k.back) return;
            if (k.enter) { running = !running; mark = nowUs(); shown.clear(); }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

void pendulum() {
    int sel = 0;
    for (;;) {
        const int c = pick("Pendulum", {{"From length", "", 0}, {"From timed swings", "", 1}}, sel, "T = 2pi sqrt(L/g)");
        if (c < 0) return;
        const double g = 9.8;
        if (c == 0) {
            double L;
            if (!askNumber("Pendulum", "Length L (m)", L) || L <= 0) continue;
            const double T = 2 * M_PI * sqrt(L / g);
            show("Pendulum", {{"Length", withUnit(L, "m")}, {"Period T", withUnit(T, "s")},
                              {"Frequency f", withUnit(1 / T, "Hz")}, {"10 swings take", withUnit(10 * T, "s")},
                              {"", "g = 9.8 m/s2"}});
        } else {
            double n, t;
            if (!askNumber("Pendulum", "Number of swings counted", n, nullptr, "10") || n <= 0) continue;
            if (!askNumber("Pendulum", "Total time (s)", t) || t <= 0) continue;
            const double T = t / n;
            show("Pendulum", {{"Period T", withUnit(T, "s")}, {"Frequency f", withUnit(1 / T, "Hz")},
                              {"Length L", withUnit(g * T * T / (4 * M_PI * M_PI), "m")},
                              {"", "T = time / swings, L = g T^2 / 4pi^2"}});
        }
    }
}

void timingMenu() {
    int sel = 0;
    for (;;) {
        const int c = pick("Timing", {{"Stopwatch", "", 0}, {"Countdown", "", 1}, {"Interval timer", "", 2},
                                      {"Pendulum", "", 3}}, sel);
        if (c < 0) return;
        if (c == 0) stopwatch();
        if (c == 1) countdown();
        if (c == 2) intervalTimer();
        if (c == 3) pendulum();
    }
}

// ============================================================ calculator

void calculator() {
    static bool degrees = true;
    static double ans = 0;
    struct Entry { std::string expr, result; bool ok; };
    std::vector<Entry> hist;
    std::string input;
    int recall = -1;
    Typing typing;
    bool full = true;
    for (;;) {
        if (full) {
            frame("Calculator");
            footer("OK =  tab DEG/RAD  fn;. recall");
            full = false;
        }
        status(degrees ? "DEG" : "RAD", primary());
        tft.fillRect(0, 16, W, 82, bg());
        const int n = (int)hist.size();
        int y = 18;
        for (int i = n - 3 < 0 ? 0 : n - 3; i < n; ++i) { // last three: sum, then answer on the right
            std::string e = hist[i].expr;
            if (e.size() > 38) e = ".." + e.substr(e.size() - 36);
            text(6, y, e.c_str(), MUTED, bg());
            std::string r = hist[i].ok ? "= " + hist[i].result : hist[i].result;
            if (r.size() > 19) r = r.substr(0, 19);
            textRight(234, y + 10, r.c_str(), hist[i].ok ? TEXT : ERROR, bg(), i == n - 1 ? 2 : 1);
            y += i == n - 1 ? 28 : 22;
        }
        drawBox(102, input, true);
        Key k = waitKey();
        if (k.back) return;
        if (k.tab) { degrees = !degrees; continue; }
        if (k.up || k.down) {
            if (hist.empty()) continue;
            if (recall < 0) recall = n;
            recall += k.up ? -1 : 1;
            if (recall < 0) recall = 0;
            if (recall >= n) { recall = -1; input.clear(); continue; }
            input = hist[recall].expr;
            continue;
        }
        recall = -1;
        if (k.del) { if (!input.empty()) input.pop_back(); continue; }
        if (k.enter) {
            if (input.empty()) continue;
            lab::Eval r = lab::eval(input, degrees, ans);
            if (r.ok) ans = r.value;
            hist.push_back({input, r.ok ? lab::fmt(r.value, 17) : r.error, r.ok});
            if (hist.size() > 30) hist.erase(hist.begin());
            input.clear();
            continue;
        }
        if (k.c && input.size() < 60) {
            if (input.empty() && !hist.empty() && strchr("+-*/^", k.c)) input = "ans"; // carry on from the answer
            input += k.c;
        }
    }
}

// A list of numbers typed one or several at a time, with a summary above.
void numberList(const char *title, void (*summary)(const std::vector<double> &, std::vector<Line> &)) {
    std::vector<double> v;
    std::string input, error;
    Typing typing;
    bool full = true;
    for (;;) {
        if (full) {
            frame(title);
            footer("OK add  del undo  tab clear  ` back");
            full = false;
        }
        char st[16];
        snprintf(st, sizeof(st), "n = %d", (int)v.size());
        status(st, secondary());
        tft.fillRect(0, 16, W, 84, bg());
        std::vector<Line> lines;
        summary(v, lines);
        int y = 18;
        for (const Line &l : lines) {
            label(8, y, l.label.c_str(), bg());
            textRight(232, y, l.value.c_str(), l.colour, bg());
            y += 11;
            if (y > 75) break;
        }
        std::string vals;
        for (double x : v) { if (!vals.empty()) vals += ", "; vals += lab::fmt(x, 14); }
        if (vals.size() > 38) vals = ".." + vals.substr(vals.size() - 36);
        if (!error.empty()) text(8, 88, error.c_str(), ERROR, bg());
        else text(8, 88, v.empty() ? "Type values, comma between" : vals.c_str(), MUTED, bg());
        drawBox(102, input, true);
        Key k = waitKey();
        error.clear();
        if (k.back) return;
        if (k.tab) { v.clear(); input.clear(); continue; }
        if (k.del) {
            if (!input.empty()) input.pop_back();
            else if (!v.empty()) v.pop_back();
            continue;
        }
        if (k.enter) {
            std::string cur;
            std::vector<double> got;
            bool bad = false;
            for (size_t i = 0; i <= input.size(); ++i) {
                const char c = i < input.size() ? input[i] : ',';
                if (c == ',' || c == ' ' || c == ';') {
                    if (!cur.empty()) {
                        lab::Eval r = lab::number(cur);
                        if (r.ok) got.push_back(r.value);
                        else bad = true;
                        cur.clear();
                    }
                } else cur += c;
            }
            if (bad) { error = "Not a number: check and retype"; continue; }
            for (double x : got) v.push_back(x);
            input.clear();
            continue;
        }
        if (k.c && input.size() < 60) input += k.c;
    }
}

void statsSummary(const std::vector<double> &v, std::vector<Line> &out) {
    lab::Stats s = lab::stats(v);
    if (!s.n) { out.push_back({"Mean", "-"}); return; }
    out.push_back({"Mean", lab::fmt(s.mean)});
    out.push_back({"Std dev (sample)", s.n > 1 ? lab::fmt(s.sd) : "-"});
    out.push_back({"Min / max", lab::fmt(s.min, 9) + " / " + lab::fmt(s.max, 9)});
    out.push_back({"Range", lab::fmt(s.max - s.min)});
    out.push_back({"Uncertainty", "+/- " + lab::fmt((s.max - s.min) / 2) + " (half range)"});
}

void resistorSummary(const std::vector<double> &v, std::vector<Line> &out) {
    if (v.empty()) { out.push_back({"Series total", "-"}); return; }
    double series = 0, inv = 0;
    bool zero = false;
    for (double r : v) { series += r; if (r == 0) zero = true; else inv += 1 / r; }
    out.push_back({"Series total", withUnit(series, "ohm")});
    out.push_back({"Parallel total", zero ? "0 ohm" : withUnit(1 / inv, "ohm")});
    out.push_back({"", ""});
    out.push_back({"Series", "R = R1 + R2 + ..."});
    out.push_back({"Parallel", "1/R = 1/R1 + 1/R2 + ..."});
}

void percentErrorTool() {
    for (;;) {
        double ex, ac;
        if (!askNumber("Percentage error", "Your measured value", ex)) return;
        if (!askNumber("Percentage error", "Accepted (true) value", ac)) return;
        if (ac == 0) { show("Percentage error", {{"", "The accepted value can't be 0."}}); continue; }
        show("Percentage error", {{"Measured", lab::fmt(ex)}, {"Accepted", lab::fmt(ac)},
                                  {"Difference", lab::fmt(fabs(ex - ac))},
                                  {"Percentage error", lab::fmt(lab::percentError(ex, ac)) + " %"},
                                  {"", "% error = |measured - accepted| / accepted x 100"}});
    }
}

void uncertaintyTool() {
    for (;;) {
        double v, u;
        if (!askNumber("Uncertainty", "Measured value", v)) return;
        if (!askNumber("Uncertainty", "Absolute uncertainty (+/-)", u, nullptr, "", "e.g. half the smallest division")) return;
        std::vector<Line> l = {{"Result", lab::fmt(v, 12) + " +/- " + lab::fmt(fabs(u), 10)},
                               {"Lowest", lab::fmt(v - fabs(u))}, {"Highest", lab::fmt(v + fabs(u))}};
        if (v != 0) l.push_back({"% uncertainty", lab::fmt(fabs(u) / fabs(v) * 100) + " %"});
        l.push_back({"", "% uncertainty = uncertainty / value x 100"});
        show("Uncertainty", l);
    }
}

void calculatorMenu() {
    int sel = 0;
    for (;;) {
        const int c = pick("Calculator", {{"Calculator", "", 0}, {"Statistics", "", 1}, {"Percentage error", "", 2},
                                          {"Uncertainty", "", 3}}, sel);
        if (c < 0) return;
        if (c == 0) calculator();
        if (c == 1) numberList("Statistics", statsSummary);
        if (c == 2) percentErrorTool();
        if (c == 3) uncertaintyTool();
    }
}

// ============================================================ conversions

void convertCategory(const lab::Category &cat) {
    int sel = 0;
    for (;;) {
        std::vector<MenuItem> items;
        for (int i = 0; i < cat.count; ++i) items.push_back({cat.units[i].name, "", i});
        const int u = pick(cat.title, items, sel, "convert from");
        if (u < 0) return;
        double v;
        char prompt[48];
        snprintf(prompt, sizeof(prompt), "Value in %s", cat.units[u].name);
        if (!askNumber(cat.title, prompt, v)) continue;
        const double base = lab::toBase(cat, u, v);
        std::vector<Line> lines;
        for (int i = 0; i < cat.count; ++i)
            lines.push_back({cat.units[i].name, lab::fmt(lab::fromBase(cat, i, base), 24), 0, i == u ? primary() : TEXT});
        if (cat.temperature && base < -273.15) lines.push_back({"", "Below absolute zero (-273.15 C)!", 0, WARNING});
        show(cat.title, lines);
    }
}

struct Prefix { const char *name, *symbol; int power; };
const Prefix PREFIXES[] = {{"tera", "T", 12}, {"giga", "G", 9}, {"mega", "M", 6}, {"kilo", "k", 3}, {"hecto", "h", 2},
                           {"deca", "da", 1}, {"(none)", "", 0}, {"deci", "d", -1}, {"centi", "c", -2}, {"milli", "m", -3},
                           {"micro", "u", -6}, {"nano", "n", -9}, {"pico", "p", -12}};
const int PREFIX_COUNT = sizeof(PREFIXES) / sizeof(PREFIXES[0]);

void prefixes() {
    int sel = 0;
    for (;;) {
        const int c = pick("SI prefixes", {{"Prefix table", "", 0}, {"Convert", "", 1}}, sel);
        if (c < 0) return;
        if (c == 0) {
            std::vector<Line> l;
            for (const Prefix &p : PREFIXES) {
                if (!p.power) continue;
                char lab_[24], val[24];
                snprintf(lab_, sizeof(lab_), "%s (%s)", p.name, p.symbol);
                snprintf(val, sizeof(val), "x10^%d", p.power);
                l.push_back({lab_, val});
            }
            l.push_back({"", "u = micro (the Greek letter mu)"});
            show("SI prefixes", l);
            continue;
        }
        int psel = 6;
        std::vector<MenuItem> items;
        for (int i = 0; i < PREFIX_COUNT; ++i)
            items.push_back({std::string(PREFIXES[i].name) + (PREFIXES[i].power ? std::string(" (") + PREFIXES[i].symbol + ")" : ""), "", i});
        const int p = pick("Convert from", items, psel);
        if (p < 0) continue;
        double v;
        if (!askNumber("SI prefixes", "Value", v, nullptr, "", "e.g. 2.5 (kilo) metres")) continue;
        std::vector<Line> l;
        for (int i = 0; i < PREFIX_COUNT; ++i) {
            const double out = v * pow(10.0, PREFIXES[p].power - PREFIXES[i].power);
            std::string name = std::string(PREFIXES[i].name) + (PREFIXES[i].power ? std::string(" ") + PREFIXES[i].symbol : "");
            l.push_back({name, lab::fmt(out, 24), 0, i == p ? primary() : TEXT});
        }
        show("SI prefixes", l);
    }
}

const char *emRegion(double metres) {
    if (metres > 0.1) return "Radio waves";
    if (metres > 1e-3) return "Microwaves";
    if (metres > 700e-9) return "Infrared";
    if (metres >= 400e-9) return "Visible light";
    if (metres > 10e-9) return "Ultraviolet";
    if (metres > 0.01e-9) return "X-rays";
    return "Gamma rays";
}

void waveTool() {
    const double c = 3.00e8, h = 6.63e-34, eV = 1.60e-19;
    int sel = 0;
    for (;;) {
        const int k = pick("Wavelength & freq.", {{"From wavelength", "", 0}, {"From frequency", "", 1}}, sel, "c = f L");
        if (k < 0) return;
        double lambda, f, v;
        if (k == 0) {
            if (!askNumber("Wavelength", "Wavelength (nm)", v, nullptr, "", "1 nm = 0.000000001 m") || v <= 0) continue;
            lambda = v * 1e-9;
            f = c / lambda;
        } else {
            if (!askNumber("Frequency", "Frequency (Hz)", v, nullptr, "", "e.g. 5e14 or 5x10^14") || v <= 0) continue;
            f = v;
            lambda = c / f;
        }
        const double E = h * f;
        show("Wavelength & freq.", {{"Wavelength", withUnit(lambda * 1e9, "nm")}, {"Wavelength", withUnit(lambda, "m")},
                                    {"Frequency", withUnit(f, "Hz")}, {"Photon energy", withUnit(E, "J")},
                                    {"Photon energy", withUnit(E / eV, "eV")}, {"Region", emRegion(lambda)},
                                    {"", "c = 3.00 x10^8 m/s, E = h f"}});
    }
}

void conversionsMenu() {
    int sel = 0;
    for (;;) {
        std::vector<MenuItem> items = {{"SI prefixes", "", 100}};
        for (int i = 0; i < lab::CATEGORY_COUNT; ++i) items.push_back({lab::CATEGORIES[i].title, "", i});
        items.push_back({"Wavelength & frequency", "", 101});
        const int c = pick("Conversions", items, sel);
        if (c < 0) return;
        if (c == 100) prefixes();
        else if (c == 101) waveTool();
        else convertCategory(lab::CATEGORIES[c]);
    }
}

// ============================================================ reference

void elementDetail(const lab::Element &e) {
    char z[8], g[24], p[8];
    snprintf(z, sizeof(z), "%u", e.z);
    const int grp = lab::group(e.z);
    if (grp) snprintf(g, sizeof(g), "%d", grp);
    else snprintf(g, sizeof(g), "f-block");
    snprintf(p, sizeof(p), "%d", lab::period(e.z));
    std::vector<Line> l = {{"Symbol", e.symbol}, {"Atomic number", z}, {"Relative atomic mass", lab::massText(e)},
                           {"Group", g}, {"Period", p}, {"Type", lab::metalType(e.category)},
                           {"Family", lab::categoryName(e.category)}};
    const std::string sh = lab::shells(e.z);
    if (!sh.empty()) l.push_back({"Electron shells", sh});
    if (e.massNumber) l.push_back({"", "[ ] mass number of the longest-lived isotope (no stable isotope)", 0, MUTED});
    show(e.name, l);
}

void periodicTable() {
    std::string q;
    int sel = 0, first = 0;
    for (;;) {
        std::vector<int> hits;
        {
            Typing typing;
            bool full = true;
            for (;;) {
                hits.clear();
                for (int i = 0; i < lab::ELEMENT_COUNT; ++i)
                    if (lab::matches(lab::ELEMENTS[i], q)) hits.push_back(i);
                const int n = (int)hits.size();
                if (sel >= n) sel = n ? n - 1 : 0;
                if (sel < first) first = sel;
                if (sel >= first + 4) first = sel - 3;
                if (full) {
                    frame("Periodic table");
                    footer(";. move  OK open  del erase  ` back");
                    full = false;
                }
                char st[16];
                snprintf(st, sizeof(st), "%d found", n);
                status(st, MUTED);
                tft.fillRoundRect(4, 17, 232, 15, 3, SURFACE);
                text(10, 21, "Search:", MUTED, SURFACE);
                text(58, 21, (q + "_").c_str(), TEXT, SURFACE);
                tft.fillRect(0, 34, W, 92, bg());
                if (!n) text(10, 60, "No match. Name, symbol or number.", MUTED, bg());
                for (int r = 0; r < 4 && first + r < n; ++r) {
                    const lab::Element &e = lab::ELEMENTS[hits[first + r]];
                    char lbl[32], right[16];
                    snprintf(lbl, sizeof(lbl), "%s %s", e.symbol, e.name);
                    snprintf(right, sizeof(right), "%u", e.z);
                    row(35 + r * 22, lbl, right, first + r == sel, 0);
                }
                if (n > 4) scrollbar(236, 35, 84, first, 4, n);
                Key k;
                while (!popKey(k)) { marqueeTick(); vTaskDelay(pdMS_TO_TICKS(15)); }
                if (k.back) { marqueeClear(); return; }
                if (k.enter && n) break; // open, outside the typing scope
                if (k.del) { if (!q.empty()) q.pop_back(); sel = first = 0; continue; }
                if (k.c == ';' || k.up) { if (sel > 0) --sel; continue; }
                if (k.c == '.' || k.down) { if (sel + 1 < n) ++sel; continue; }
                if (k.c == ',' || k.left) { sel = sel > 4 ? sel - 4 : 0; continue; }
                if (k.c == '/' || k.right) { sel = sel + 4 < n ? sel + 4 : (n ? n - 1 : 0); continue; }
                if (k.c && k.c != ' ' && q.size() < 14) { q += k.c; sel = first = 0; }
            }
        }
        marqueeClear();
        elementDetail(lab::ELEMENTS[hits[sel]]);
    }
}

void constants() {
    show("Physical constants",
         {{"Speed of light c", "3.00 x10^8 m/s"}, {"Gravity on Earth g", "9.8 m/s2"},
          {"Gravitational const. G", "6.67 x10^-11 N m2/kg2"}, {"Avogadro NA", "6.02 x10^23 /mol"},
          {"Planck h", "6.63 x10^-34 J s"}, {"Electron charge e", "1.60 x10^-19 C"},
          {"Electron mass", "9.11 x10^-31 kg"}, {"Proton mass", "1.673 x10^-27 kg"},
          {"Neutron mass", "1.675 x10^-27 kg"}, {"Gas constant R", "8.31 J/mol/K"},
          {"Molar vol. 25C 100kPa", "24.8 L/mol"}, {"Molar vol. 0C 100kPa", "22.7 L/mol"},
          {"Speed of sound (20C)", "343 m/s"}, {"Water: density", "1.00 g/mL"},
          {"Water: specific heat", "4.18 J/g/C"}, {"1 atmosphere", "101.3 kPa"},
          {"Absolute zero", "0 K = -273.15 C"}, {"Earth's mass", "5.97 x10^24 kg"},
          {"Earth's radius", "6.37 x10^6 m"}});
}

struct Equation { const char *name, *eq, *legend; };
const Equation EQUATIONS[] = {
    {"Speed", "v = d / t", "v speed (m/s)|d distance (m)|t time (s)"},
    {"Acceleration", "a = (v - u) / t", "a acceleration (m/s2)|v final speed (m/s)|u starting speed (m/s)|t time (s)"},
    {"Motion: final speed", "v = u + a t", "v final speed|u starting speed|a acceleration|t time"},
    {"Motion: displacement", "s = u t + 1/2 a t^2", "s displacement (m)|u starting speed|a acceleration|t time"},
    {"Motion: no time", "v^2 = u^2 + 2 a s", "v final speed|u starting speed|a acceleration|s displacement"},
    {"Newton's 2nd law", "F = m a", "F net force (N)|m mass (kg)|a acceleration (m/s2)"},
    {"Weight", "W = m g", "W weight (N)|m mass (kg)|g 9.8 m/s2 on Earth"},
    {"Momentum", "p = m v", "p momentum (kg m/s)|m mass (kg)|v velocity (m/s)"},
    {"Kinetic energy", "Ek = 1/2 m v^2", "Ek kinetic energy (J)|m mass (kg)|v speed (m/s)"},
    {"Gravitational PE", "Ep = m g h", "Ep potential energy (J)|m mass (kg)|g 9.8 m/s2|h height (m)"},
    {"Work", "W = F d", "W work done (J)|F force (N)|d distance moved (m)"},
    {"Power", "P = E / t", "P power (W)|E energy or work (J)|t time (s)"},
    {"Efficiency", "eff = useful out / total in x 100", "both in joules (or watts); result in %"},
    {"Density", "d = m / V", "d density (g/mL or kg/m3)|m mass|V volume"},
    {"Pressure", "P = F / A", "P pressure (Pa)|F force (N)|A area (m2)"},
    {"Heat energy", "Q = m c dT", "Q heat (J)|m mass (g)|c specific heat (J/g/C)|dT temperature change (C)"},
    {"Ohm's law", "V = I R", "V voltage (V)|I current (A)|R resistance (ohm)"},
    {"Electrical power", "P = V I", "P power (W)|V voltage (V)|I current (A)"},
    {"Electrical energy", "E = P t", "E energy (J)|P power (W)|t time (s)"},
    {"Charge", "Q = I t", "Q charge (C)|I current (A)|t time (s)"},
    {"Resistors in series", "R = R1 + R2 + ...", "total resistance (ohm)"},
    {"Resistors in parallel", "1/R = 1/R1 + 1/R2 + ...", "total resistance (ohm)"},
    {"Wave speed", "v = f L", "v wave speed (m/s)|f frequency (Hz)|L wavelength (m)"},
    {"Period", "T = 1 / f", "T period (s)|f frequency (Hz)"},
    {"Pendulum", "T = 2 pi sqrt(L / g)", "T period (s)|L length (m)|g 9.8 m/s2"},
    {"Photon energy", "E = h f", "E energy (J)|h 6.63 x10^-34 J s|f frequency (Hz)"},
    {"Half-life", "N = N0 x (1/2)^(t / T)", "N amount left|N0 starting amount|t time|T half-life"},
    {"Moles from mass", "n = m / M", "n amount (mol)|m mass (g)|M molar mass (g/mol)"},
    {"Moles from particles", "n = N / NA", "n amount (mol)|N number of particles|NA 6.02 x10^23"},
    {"Concentration", "c = n / V", "c concentration (mol/L)|n amount (mol)|V volume (L)"},
    {"Dilution", "C1 V1 = C2 V2", "C concentration|V volume (same units both sides)"},
    {"Gas volume", "V = n x 24.8", "V volume (L) at 25C and 100 kPa|n amount (mol)"},
    {"Percentage yield", "% yield = actual / theoretical x 100", "both masses in the same units"},
};

void equations() {
    int sel = 0;
    for (;;) {
        std::vector<MenuItem> items;
        const int n = sizeof(EQUATIONS) / sizeof(EQUATIONS[0]);
        for (int i = 0; i < n; ++i) items.push_back({EQUATIONS[i].name, "", i});
        const int c = pick("Equations", items, sel);
        if (c < 0) return;
        std::vector<Line> l = {{"", EQUATIONS[c].eq, 0, primary()}, {"", ""}};
        std::string leg = EQUATIONS[c].legend, cur;
        for (size_t i = 0; i <= leg.size(); ++i) {
            if (i == leg.size() || leg[i] == '|') { l.push_back({"", cur}); cur.clear(); }
            else cur += leg[i];
        }
        show(EQUATIONS[c].name, l);
    }
}

void spectrum() {
    struct Band { const char *name, *wave, *freq, *uses; };
    static const Band B[] = {
        {"Radio waves", "over 0.1 m", "under 3 x10^9 Hz", "radio, TV"},
        {"Microwaves", "1 mm to 0.1 m", "3 x10^9 to 3 x10^11 Hz", "cooking, phones, Wi-Fi"},
        {"Infrared", "700 nm to 1 mm", "3 x10^11 to 4.3 x10^14 Hz", "heat, remotes, night vision"},
        {"Visible light", "400 to 700 nm", "4.3 to 7.5 x10^14 Hz", "seeing, photography"},
        {"Ultraviolet", "10 to 400 nm", "7.5 x10^14 to 3 x10^16 Hz", "sterilising, sun tans"},
        {"X-rays", "0.01 to 10 nm", "3 x10^16 to 3 x10^19 Hz", "medical imaging, airport scans"},
        {"Gamma rays", "under 0.01 nm", "over 3 x10^19 Hz", "cancer treatment, sterilising"},
    };
    std::vector<Line> l = {{"", "Long wavelength, low energy first", 0, MUTED}};
    for (const Band &b : B) {
        l.push_back({"", b.name, 0, primary()});
        l.push_back({"Wavelength", b.wave});
        l.push_back({"Frequency", b.freq});
        l.push_back({"Uses", b.uses});
    }
    l.push_back({"", "Visible colours", 0, primary()});
    l.push_back({"Red", "620 to 700 nm"});
    l.push_back({"Orange", "590 to 620 nm"});
    l.push_back({"Yellow", "570 to 590 nm"});
    l.push_back({"Green", "495 to 570 nm"});
    l.push_back({"Blue", "450 to 495 nm"});
    l.push_back({"Violet", "400 to 450 nm"});
    l.push_back({"", "Boundaries are approximate.", 0, MUTED});
    show("EM spectrum", l);
}

void ions() {
    show("Common ions",
         {{"", "Positive ions (cations)", 0, primary()},
          {"hydrogen", "H +"}, {"lithium", "Li +"}, {"sodium", "Na +"}, {"potassium", "K +"}, {"silver", "Ag +"},
          {"ammonium", "NH4 +"}, {"copper(I)", "Cu +"},
          {"magnesium", "Mg 2+"}, {"calcium", "Ca 2+"}, {"barium", "Ba 2+"}, {"zinc", "Zn 2+"},
          {"iron(II)", "Fe 2+"}, {"copper(II)", "Cu 2+"}, {"lead(II)", "Pb 2+"}, {"nickel(II)", "Ni 2+"},
          {"tin(II)", "Sn 2+"}, {"aluminium", "Al 3+"}, {"iron(III)", "Fe 3+"}, {"chromium(III)", "Cr 3+"},
          {"", "Negative ions (anions)", 0, primary()},
          {"fluoride", "F -"}, {"chloride", "Cl -"}, {"bromide", "Br -"}, {"iodide", "I -"},
          {"hydroxide", "OH -"}, {"nitrate", "NO3 -"}, {"nitrite", "NO2 -"}, {"hydrogen carbonate", "HCO3 -"},
          {"hydrogen sulfate", "HSO4 -"}, {"ethanoate (acetate)", "CH3COO -"}, {"permanganate", "MnO4 -"},
          {"oxide", "O 2-"}, {"sulfide", "S 2-"}, {"sulfate", "SO4 2-"}, {"sulfite", "SO3 2-"},
          {"carbonate", "CO3 2-"}, {"dichromate", "Cr2O7 2-"}, {"nitride", "N 3-"}, {"phosphate", "PO4 3-"}});
}

void solubility() {
    show("Solubility rules",
         {{"", "Soluble", 0, SUCCESS},
          {"", "All nitrates and ethanoates (acetates)."},
          {"", "All sodium, potassium and ammonium compounds (group 1 and NH4+)."},
          {"", "Most chlorides, bromides and iodides, EXCEPT silver, lead(II) and mercury(I)."},
          {"", "Most sulfates, EXCEPT barium, lead(II) and calcium (calcium only slightly)."},
          {"", ""},
          {"", "Insoluble", 0, ERROR},
          {"", "Most carbonates and phosphates, EXCEPT group 1 and ammonium."},
          {"", "Most hydroxides, EXCEPT group 1 and ammonium (barium and calcium slightly)."},
          {"", "Most sulfides and oxides, EXCEPT group 1 and ammonium."},
          {"", ""},
          {"", "An insoluble product forms a precipitate.", 0, MUTED}});
}

void referenceMenu() {
    int sel = 0;
    for (;;) {
        const int c = pick("Reference", {{"Periodic table", "", 0}, {"Constants", "", 1}, {"Equations", "", 2},
                                         {"EM spectrum", "", 3}, {"Common ions", "", 4}, {"Solubility rules", "", 5}}, sel);
        if (c < 0) return;
        if (c == 0) periodicTable();
        if (c == 1) constants();
        if (c == 2) equations();
        if (c == 3) spectrum();
        if (c == 4) ions();
        if (c == 5) solubility();
    }
}

// ============================================================ random

// Uniform whole number in [lo, hi] from the hardware random number generator.
long randomIn(long lo, long hi) {
    const uint32_t span = (uint32_t)(hi - lo) + 1;
    if (span == 0) return lo + (long)esp_random();
    const uint32_t limit = UINT32_MAX - (UINT32_MAX % span);
    uint32_t r;
    do { r = esp_random(); } while (r >= limit);
    return lo + (long)(r % span);
}

// A screen that shows one big result per Enter, with a line of history.
template <typename F> void rollScreen(const char *title, const char *hint, F next) {
    Typing typing;
    frame(title);
    footer(hint);
    std::string hist;
    int lastW = -1;
    next(true, hist, lastW); // first result straight away
    for (;;) {
        Key k = waitKey();
        if (k.back) return;
        if (k.enter || k.c == ' ') next(false, hist, lastW);
        if (k.tab) next(true, hist, lastW); // reset where it means something
    }
}

void randomNumber() {
    double lo, hi;
    if (!askNumber("Random number", "Lowest", lo, nullptr, "1")) return;
    if (!askNumber("Random number", "Highest", hi, nullptr, "6")) return;
    long a = lround(lo), b = lround(hi);
    if (a > b) { long t = a; a = b; b = t; }
    std::vector<long> last;
    rollScreen("Random number", "OK again  ` back", [&](bool, std::string &, int &w) {
        const long v = randomIn(a, b);
        last.insert(last.begin(), v);
        if (last.size() > 8) last.pop_back();
        char st[32];
        snprintf(st, sizeof(st), "%ld to %ld", a, b);
        status(st, MUTED);
        bigText(30, std::to_string(v), 5, TEXT, w);
        std::string h = "Last:";
        for (size_t i = 1; i < last.size(); ++i) h += " " + std::to_string(last[i]);
        tft.fillRect(0, 100, W, 12, bg());
        text(8, 104, h.c_str(), MUTED, bg());
    });
}

void pickNoRepeat() {
    double nd;
    if (!askNumber("Pick without repeats", "How many to pick from (1 to N)", nd, nullptr, "25", "e.g. students in the class") || nd < 1 || nd > 1000) return;
    const int N = (int)nd;
    std::vector<int> bag;
    std::vector<int> picked;
    auto refill = [&]() { bag.clear(); for (int i = 1; i <= N; ++i) bag.push_back(i); picked.clear(); };
    refill();
    rollScreen("Pick without repeats", "OK next  tab start again  ` back", [&](bool reset, std::string &, int &w) {
        if (reset) refill();
        tft.fillRect(0, 16, W, 110, bg());
        if (bag.empty()) {
            status("all picked", WARNING);
            text(8, 50, "Every number is picked.", TEXT, bg(), 1);
            text(8, 64, "Tab starts again.", MUTED, bg(), 1);
            w = -1;
            return;
        }
        const int i = (int)randomIn(0, (long)bag.size() - 1);
        const int v = bag[i];
        bag.erase(bag.begin() + i);
        picked.push_back(v);
        char st[32];
        snprintf(st, sizeof(st), "%d of %d", (int)picked.size(), N);
        status(st, MUTED);
        w = -1;
        bigText(26, std::to_string(v), 5, TEXT, w);
        std::string h;
        for (int k = (int)picked.size() - 2; k >= 0 && h.size() < 34; --k) h += std::to_string(picked[k]) + " ";
        text(8, 100, ("Before: " + h).substr(0, 38).c_str(), MUTED, bg());
        text(8, 112, ("Left: " + std::to_string(bag.size())).c_str(), MUTED, bg());
    });
}

void coin() {
    long heads = 0, tails = 0;
    Typing typing;
    frame("Coin toss");
    footer("OK toss  tab x100  r reset  ` back");
    int lastW = -1;
    std::string face;
    auto draw = [&]() {
        bigText(28, face.empty() ? "-" : face, 4, face == "HEADS" ? SUCCESS : TEXT, lastW);
        const long n = heads + tails;
        char b[48];
        snprintf(b, sizeof(b), "Heads %ld   Tails %ld   (%ld tosses)", heads, tails, n);
        tft.fillRect(0, 78, W, 40, bg());
        text(8, 82, b, secondary(), bg());
        if (n) {
            snprintf(b, sizeof(b), "Heads %s %%   Tails %s %%", lab::fmt(100.0 * heads / n, 7).c_str(), lab::fmt(100.0 * tails / n, 7).c_str());
            text(8, 96, b, MUTED, bg());
        }
    };
    draw();
    for (;;) {
        Key k = waitKey();
        if (k.back) return;
        if (k.enter || k.c == ' ') { if (randomIn(0, 1)) { ++heads; face = "HEADS"; } else { ++tails; face = "TAILS"; } }
        if (k.tab) for (int i = 0; i < 100; ++i) { if (randomIn(0, 1)) { ++heads; face = "HEADS"; } else { ++tails; face = "TAILS"; } }
        if (k.c == 'r' || k.c == 'R') { heads = tails = 0; face.clear(); }
        draw();
    }
}

void dice() {
    double nd, sd;
    if (!askNumber("Dice", "How many dice (1 to 6)", nd, nullptr, "1") || nd < 1 || nd > 6) return;
    if (!askNumber("Dice", "Sides on each die (2 to 20)", sd, nullptr, "6") || sd < 2 || sd > 20) return;
    const int n = (int)nd, s = (int)sd;
    for (;;) {
        bool simulate = false;
        {
            Typing typing;
            frame("Dice");
            footer("OK roll  tab simulate many  ` back");
            char st[24];
            snprintf(st, sizeof(st), "%dd%d", n, s);
            status(st, MUTED);
            int lastW = -1;
            auto roll = [&]() {
                int total = 0;
                std::string faces;
                for (int i = 0; i < n; ++i) {
                    const int v = (int)randomIn(1, s);
                    total += v;
                    faces += (i ? "  " : "") + std::to_string(v);
                }
                bigText(30, faces, faces.size() * 24 <= 230 ? 4 : 2, TEXT, lastW);
                tft.fillRect(0, 80, W, 30, bg());
                if (n > 1) text(8, 90, ("Total " + std::to_string(total)).c_str(), secondary(), bg(), 2);
            };
            roll();
            for (;;) {
                Key k = waitKey();
                if (k.back) return;
                if (k.enter || k.c == ' ') roll();
                if (k.tab) { simulate = true; break; }
            }
        }
        if (simulate) {
            double timesD;
            if (!askNumber("Dice", "How many rolls to simulate", timesD, nullptr, "100") || timesD < 1 || timesD > 100000) continue;
            const long times = (long)timesD;
            const int lo = n, hi = n * s;
            std::vector<long> count(hi - lo + 1, 0);
            for (long t = 0; t < times; ++t) {
                int total = 0;
                for (int i = 0; i < n; ++i) total += (int)randomIn(1, s);
                ++count[total - lo];
            }
            std::vector<Line> l;
            char b[48];
            snprintf(b, sizeof(b), "%ld rolls of %d dice", times, n);
            l.push_back({"", b, 0, MUTED});
            for (int v = lo; v <= hi; ++v) {
                const long c = count[v - lo];
                snprintf(b, sizeof(b), "%ld  (%s %%)", c, lab::fmt(100.0 * c / times, 8).c_str());
                l.push_back({n > 1 ? "Total " + std::to_string(v) : "Face " + std::to_string(v), b});
            }
            show("Dice simulation", l);
        }
    }
}

void randomMenu() {
    int sel = 0;
    for (;;) {
        const int c = pick("Random", {{"Random number", "", 0}, {"Pick without repeats", "", 1}, {"Coin toss", "", 2},
                                      {"Dice", "", 3}}, sel);
        if (c < 0) return;
        if (c == 0) randomNumber();
        if (c == 1) pickNoRepeat();
        if (c == 2) coin();
        if (c == 3) dice();
    }
}

// ============================================================ practical

void molarMassTool() {
    static std::string formula = "";
    std::string err;
    for (;;) {
        if (!editLine("Molar mass", "Formula (capitals matter)", formula, "e.g. H2O  Ca(OH)2  CuSO4.5H2O", err, 30)) return;
        double g;
        std::vector<lab::Part> parts;
        if (!lab::molarMass(formula, g, parts, err)) continue;
        std::vector<Line> l = {{"Molar mass M", withUnit(g, "g/mol"), 0, primary()}};
        for (const lab::Part &p : parts) {
            const lab::Element &e = lab::ELEMENTS[p.z - 1];
            char lb[32];
            snprintf(lb, sizeof(lb), "%s  %s x %s", e.symbol, lab::fmt(p.count, 6).c_str(), lab::massText(e).c_str());
            l.push_back({lb, lab::fmt(p.count * lab::mass(e))});
        }
        l.push_back({"", "Year 10 masses (Cl 35.5, Cu 63.5).", 0, MUTED});
        show(formula.c_str(), l);
    }
}

struct SolveCtx { const lab::Solver *s; };
void solverAbove(void *ctx) {
    const lab::Solver *s = static_cast<SolveCtx *>(ctx)->s;
    tft.fillRect(0, 15, W, 14, bg());
    text(8, 18, s->note ? s->note : "Leave one blank to work it out", MUTED, bg());
}

void solverScreen(const lab::Solver &s) {
    const int n = s.count;
    std::vector<double> v(n, 0);
    std::vector<bool> typed(n, false);
    int solved = -1, sel = 0;
    bool impossible = false;
    if (!strcmp(s.title, "Potential energy")) { v[2] = 9.8; typed[2] = true; } // g
    SolveCtx ctx{&s};
    for (;;) {
        // work out the blank, if exactly one is left
        solved = -1;
        impossible = false;
        int blanks = 0;
        for (int i = 0; i < n; ++i) if (!typed[i]) ++blanks;
        if (blanks == 1) {
            double w[4];
            bool k[4];
            for (int i = 0; i < n; ++i) { w[i] = v[i]; k[i] = typed[i]; }
            const int r = s.solve(w, k);
            if (r >= 0) { solved = r; v[r] = w[r]; }
            else if (r == -2) impossible = true;
        }
        std::vector<MenuItem> items;
        for (int i = 0; i < n; ++i) {
            const lab::Quantity &q = s.q[i];
            std::string right;
            uint16_t colour = 0;
            if (typed[i]) right = withUnit(v[i], q.unit, 14);
            else if (i == solved) { right = "= " + withUnit(v[i], q.unit, 14); colour = SUCCESS; }
            else if (blanks == 1 && impossible) { right = "can't (check)"; colour = ERROR; }
            else right = std::string("? ") + q.unit;
            items.push_back({std::string(q.symbol) + " " + q.name, right, i, colour});
        }
        items.push_back({"Clear all", "", 100});
        MenuSpec spec;
        spec.title = s.title;
        spec.status = s.equation;
        spec.statusColour = primary();
        spec.top = 31;
        spec.rows = 4;
        spec.hint = ";. move  OK type  ` back";
        spec.above = solverAbove;
        spec.ctx = &ctx;
        const int c = menu(spec, items, sel);
        if (c < 0) return;
        if (c == 100) { for (int i = 0; i < n; ++i) typed[i] = false; continue; }
        char prompt[48];
        snprintf(prompt, sizeof(prompt), "%s  %s (%s)", s.q[c].symbol, s.q[c].name, s.q[c].unit);
        double x;
        bool blank;
        std::string start = typed[c] ? lab::fmt(v[c], 30) : "";
        if (!askNumber(s.title, prompt, x, &blank, start, "Leave empty to make it the unknown")) continue;
        typed[c] = !blank;
        if (!blank) v[c] = x;
        // typing over the one that was worked out: the next blank becomes the unknown
    }
}

void practicalMenu() {
    int sel = 0;
    for (;;) {
        std::vector<MenuItem> items = {{"Molar mass", "", 100}};
        for (int i = 0; i < lab::SOLVER_COUNT; ++i) {
            items.push_back({lab::SOLVERS[i].title, "", i});
            if (!strcmp(lab::SOLVERS[i].title, "Electrical power")) items.push_back({"Resistors", "", 101});
        }
        const int c = pick("Practical", items, sel);
        if (c < 0) return;
        if (c == 100) molarMassTool();
        else if (c == 101) numberList("Resistors (ohm)", resistorSummary);
        else solverScreen(lab::SOLVERS[c]);
    }
}

} // namespace

void labMain() {
    returnToMenu = false;
    int sel = 0;
    for (;;) {
        const int c = pick("Lab", {{"Timing", "", 0}, {"Calculator", "", 1}, {"Conversions", "", 2},
                                   {"Reference", "", 3}, {"Random", "", 4}, {"Practical", "", 5}}, sel);
        if (c < 0) return;
        if (c == 0) timingMenu();
        if (c == 1) calculatorMenu();
        if (c == 2) conversionsMenu();
        if (c == 3) referenceMenu();
        if (c == 4) randomMenu();
        if (c == 5) practicalMenu();
        returnToMenu = false; // a tool may have set it to break its own loop
    }
}
