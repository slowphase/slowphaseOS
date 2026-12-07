// slowphaseUI interactive pieces: menus, dialogs, report and progress screens. See slowphase_ui.h.
#include "slowphase_ui.h"

#include "text_wrap.h"
#include "core/display.h"
#include "core/powerSave.h"
#include <globals.h>
#include <stdio.h>
#include <string.h>

namespace spui {

Keys readKeys() {
    Keys k = {};
    inputLock(); // ';' raises Prev and Up together: read them as one snapshot
    k.esc = check(EscPress);
    k.sel = check(SelPress);
    k.pagePrev = check(PrevPagePress);
    k.pageNext = check(NextPagePress);
    k.up = check(UpPress);
    k.down = check(DownPress);
    k.prev = check(PrevPress);
    k.next = check(NextPress);
    inputUnlock();
    return k;
}

namespace {
void idle() {
    checkPowerSaveTime();
    vTaskDelay(pdMS_TO_TICKS(20));
}
} // namespace

int menu(const MenuSpec &spec, const std::vector<MenuItem> &items, int &sel) {
    const int n = (int)items.size();
    if (!n) return -1;
    if (sel < 0) sel = 0;
    if (sel >= n) sel = n - 1;
    const int visible = spec.rows < n ? spec.rows : n;
    int first = 0;
    bool full = true, rowsDirty = true;
    while (!returnToMenu) {
        if (sel < first) first = sel;
        if (sel >= first + visible) first = sel - visible + 1;
        if (full) {
            frame(spec.title);
            if (!spec.status.empty()) status(spec.status.c_str(), spec.statusColour);
            if (spec.above) spec.above(spec.ctx);
            footer(spec.hint);
            full = false;
            rowsDirty = true;
        }
        if (rowsDirty) {
            for (int i = 0; i < visible; ++i) {
                const MenuItem &it = items[first + i];
                row(spec.top + i * ROW_PITCH, it.label.c_str(), it.right.c_str(), first + i == sel, it.colour);
            }
            if (n > visible) scrollbar(234, spec.top, visible * ROW_PITCH - 2, first, visible, n);
            rowsDirty = false;
        }
        marqueeTick(); // a long selected label scrolls (v0.0.26)
        const Act a = listAction(readKeys());
        if (a == Act::Back) { marqueeClear(); return -1; }
        if (a == Act::Select) { marqueeClear(); return items[sel].id; }
        if (a == Act::Up) { sel = (sel + n - 1) % n; rowsDirty = true; }
        if (a == Act::Down) { sel = (sel + 1) % n; rowsDirty = true; }
        idle();
    }
    marqueeClear();
    return -1;
}

namespace {
void button(int x, int y, const char *s, bool focus, uint16_t fill, uint16_t fg) {
    tft.fillRoundRect(x, y, 90, 15, 3, fill);
    if (focus) tft.drawRoundRect(x, y, 90, 15, 3, TEXT);
    const int tx = x + 45 - (int)strlen(s) * 3;
    text(tx, y + 4, s, fg, fill);
}
} // namespace

bool confirm(const char *title, const std::string &question, const char *action, bool danger) {
    frame(title);
    tft.fillRoundRect(8, 18, 224, 104, 4, SURFACE);
    tft.drawRoundRect(8, 18, 224, 104, 4, danger ? ERROR : primary());
    int y = 26;
    for (const auto &w : slowphaseWrap(question, 34)) {
        if (y > 82) break;
        text(16, y, w.c_str(), TEXT, SURFACE);
        y += 11;
    }
    footer("</> choose  OK confirm  ` cancel");
    bool yes = false; // focus starts on Cancel
    bool dirty = true;
    const uint16_t actFill = danger ? ERROR : primary();
    while (!returnToMenu) {
        if (dirty) {
            button(20, 98, "Cancel", !yes, selected(), TEXT);
            button(130, 98, action, yes, actFill, bg());
            dirty = false;
        }
        const Act a = listAction(readKeys());
        if (a == Act::Back) return false;
        if (a == Act::Select) return yes;
        if (a == Act::Up || a == Act::Down) { yes = !yes; dirty = true; }
        idle();
    }
    return false;
}

void report(const char *title, int ok, const std::string &message, const std::vector<Line> &lines) {
    // Lay everything out as display rows first, then show a window of them.
    struct Row { std::string a, b; int mark; uint16_t colour; };
    std::vector<Row> rows;
    std::vector<std::string> msg = slowphaseWrap(message, ok < 0 ? 37 : 34);
    if (ok >= 0 && msg.size() > 2) for (size_t i = 2; i < msg.size(); ++i) rows.push_back({"", msg[i], 0, TEXT});
    if (ok < 0) for (const auto &m : msg) rows.push_back({"", m, 0, TEXT});
    for (const auto &l : lines) {
        if (l.label.empty()) {
            for (const auto &w : slowphaseWrap(l.value, 37)) rows.push_back({"", w, l.mark, l.colour});
        } else {
            rows.push_back({l.label, l.value, l.mark, l.colour});
        }
    }
    const int top = ok >= 0 ? (msg.size() > 1 ? 50 : 40) : CONTENT_Y + 2;
    const int pitch = 11;
    const int visible = (FOOTER_Y - 3 - top) / pitch;
    const int n = (int)rows.size();
    int first = 0;
    bool full = true;
    while (!returnToMenu) {
        if (full) {
            frame(title);
            if (ok >= 0) {
                status(ok ? "DONE" : "NOT DONE", ok ? SUCCESS : ERROR, DOT);
                verdict(18, ok, msg.empty() ? "" : msg[0].c_str(), msg.size() > 1 ? msg[1].c_str() : nullptr);
            }
            footer(n > visible ? ";. scroll  OK back" : "OK back");
            full = false;
        }
        tft.fillRect(0, top - 1, W, visible * pitch + 1, bg());
        for (int i = 0; i < visible && first + i < n; ++i) {
            const Row &r = rows[first + i];
            const int y = top + i * pitch;
            if (r.a.empty()) {
                text(8, y, r.b.c_str(), r.colour, bg());
            } else {
                label(8, y, r.a.c_str(), bg());
                // Room for the value: after the label, a gap and the tick or cross if any
                int room = (224 - (int)r.a.size() * 6 - 6 - (r.mark ? 14 : 0)) / 6;
                if (room < 4) room = 4;
                char v[40];
                if ((int)r.b.size() <= room) snprintf(v, sizeof(v), "%s", r.b.c_str());
                else snprintf(v, sizeof(v), "%.*s..", room - 2, r.b.c_str());
                textRight(232, y, v, r.colour, bg());
                if (r.mark) {
                    const int mx = 232 - (int)strlen(v) * 6 - 13;
                    if (r.mark > 0) tick(mx, y + 1, SUCCESS);
                    else cross(mx, y + 1, ERROR);
                }
            }
        }
        if (n > visible) scrollbar(236, top, visible * pitch - 2, first, visible, n);
        bool moved = false;
        while (!returnToMenu && !moved) {
            const Keys k = readKeys();
            const Act a = listAction(k);
            if (a == Act::Back || a == Act::Select) return;
            if (a == Act::Up && first > 0) { --first; moved = true; }
            if (a == Act::Down && first + visible < n) { ++first; moved = true; }
            idle();
        }
    }
}

namespace {
const char *pStage = nullptr;
uint32_t pPct = 101;
uint32_t pStart = 0;
} // namespace

void progressReset() { pStage = nullptr; pPct = 101; }

void progress(const char *title, const char *stage, uint32_t done, uint32_t total) {
    const uint32_t pct = total ? (uint32_t)((uint64_t)done * 100 / total) : 0;
    if (pct == pPct && stage == pStage) return;
    if (stage != pStage) {
        frame(title);
        status("WORKING", WARNING, DOT);
        char buf[40];
        snprintf(buf, sizeof(buf), "%.37s", stage ? stage : "");
        text(8, 22, buf, TEXT, bg());
        footer("Please wait");
        pStage = stage;
        pStart = millis();
    }
    char p[8];
    snprintf(p, sizeof(p), "%lu%%", (unsigned long)pct);
    char pp[8];
    snprintf(pp, sizeof(pp), "%-4s", p);
    text(8, 46, pp, TEXT, bg(), 3);
    char sizes[32];
    snprintf(sizes, sizeof(sizes), "%lu.%02lu / %lu.%02lu MB", (unsigned long)(done / 1048576),
             (unsigned long)(done % 1048576 * 100 / 1048576), (unsigned long)(total / 1048576),
             (unsigned long)(total % 1048576 * 100 / 1048576));
    field(232, 54, 20, sizes, MUTED, bg());
    bar(8, 80, 224, 8, done, total, primary());
    // Time left, once there is enough to go on (3% and a second in)
    const uint32_t elapsed = millis() - pStart;
    char left[24] = "";
    if (done && total > done && pct >= 3 && elapsed >= 1000) {
        const uint32_t secs = (uint32_t)((uint64_t)elapsed * (total - done) / done / 1000) + 1;
        if (secs < 600) snprintf(left, sizeof(left), "about %lu s left", (unsigned long)secs);
        else snprintf(left, sizeof(left), "about %lu min left", (unsigned long)(secs / 60));
    }
    char padded[24];
    snprintf(padded, sizeof(padded), "%-20s", left); // left-aligned, opaque: erases the old text
    text(8, 96, padded, MUTED, bg());
    pPct = pct;
}

} // namespace spui
