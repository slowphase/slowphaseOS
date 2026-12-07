// slowphaseUI drawing. See slowphase_ui.h. Uses only basic display calls (rectangles,
// circles, lines, cursor text) so host tests can run it against a recording display.
#include "slowphase_ui.h"

#include "core/display.h"
#include <stdio.h>
#include <string.h>

namespace spui {

bool enabled() { return bruceConfig.slowphaseUi; }

uint16_t bg() { return bruceConfig.bgColor; }
uint16_t primary() { return bruceConfig.priColor; }
uint16_t secondary() { return bruceConfig.secColor; }

uint16_t blend(uint16_t a, uint16_t b, int amount) {
    const int ra = (a >> 11) & 31, ga = (a >> 5) & 63, ba = a & 31;
    const int rb = (b >> 11) & 31, gb = (b >> 5) & 63, bb = b & 31;
    const int r = (ra * amount + rb * (256 - amount) + 128) >> 8;
    const int g = (ga * amount + gb * (256 - amount) + 128) >> 8;
    const int bl = (ba * amount + bb * (256 - amount) + 128) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

uint16_t selected() { return primary() == 0xC81E ? SELECTED_V2 : blend(primary(), bg(), 64); }
uint16_t primaryDim() { return blend(primary(), bg(), 128); }

void text(int x, int y, const char *s, uint16_t fg, uint16_t bgc, uint8_t size) {
    tft.setTextSize(size);
    tft.setTextColor(fg, bgc);
    tft.setCursor(x, y);
    tft.print(s);
}

void textRight(int xr, int y, const char *s, uint16_t fg, uint16_t bgc, uint8_t size) {
    text(xr - (int)strlen(s) * 6 * size, y, s, fg, bgc, size);
}

void field(int xr, int y, int chars, const char *s, uint16_t fg, uint16_t bgc, uint8_t size) {
    char buf[48];
    if (chars > (int)sizeof(buf) - 1) chars = sizeof(buf) - 1;
    const int len = (int)strlen(s);
    const int pad = chars > len ? chars - len : 0;
    memset(buf, ' ', pad);
    snprintf(buf + pad, sizeof(buf) - pad, "%.*s", chars - pad, s);
    text(xr - chars * 6 * size, y, buf, fg, bgc, size);
}

void label(int x, int y, const char *s, uint16_t bgc) { text(x, y, s, MUTED, bgc, 1); }

void frame(const char *title) {
    marqueeClear(); // a new screen: no label may keep scrolling over it
    tft.fillRect(0, 0, W, H, bg());
    text(4, 3, title, primary(), bg());
    tft.drawFastHLine(0, HEADER_H - 1, W, DIVIDER);
}

void status(const char *s, uint16_t colour, Dot dot, uint16_t dotColour) {
    tft.fillRect(100, 0, W - 100, HEADER_H - 1, bg());
    const int x = W - 4 - (int)strlen(s) * 6;
    text(x, 3, s, colour, bg());
    const uint16_t dc = dotColour ? dotColour : colour;
    if (dot == DOT) tft.fillCircle(x - 6, 6, 2, dc);
    else if (dot == RING) tft.drawCircle(x - 6, 6, 2, dc);
}

void footer(const char *hint) {
    tft.fillRect(0, FOOTER_Y - 1, W - 30, H - FOOTER_Y + 1, bg());
    text(4, FOOTER_Y, hint, MUTED, bg());
}

void pageDots(int count, int current) {
    for (int i = 0; i < count; ++i)
        tft.fillCircle(W - 4 - (count - 1 - i) * 7, 130, 2, i == current ? primary() : DIVIDER);
}

void card(int x, int y, int w, int h) { tft.fillRoundRect(x, y, w, h, 3, SURFACE); }

void bar(int x, int y, int w, int h, uint32_t part, uint32_t whole, uint16_t colour) {
    int filled = whole ? (int)((uint64_t)(part > whole ? whole : part) * w / whole) : 0;
    if (filled < w) tft.fillRect(x + filled, y, w - filled, h, DIVIDER);
    if (filled > 0) tft.fillRect(x, y, filled, h, colour);
}

void scrollbar(int x, int y, int h, int first, int visible, int total) {
    tft.fillRect(x, y, 2, h, DIVIDER);
    if (total <= visible || total <= 0) return;
    int th = h * visible / total;
    if (th < 6) th = 6;
    const int ty = y + (h - th) * first / (total - visible);
    tft.fillRect(x, ty, 2, th, primary());
}

void tick(int x, int y, uint16_t c) {
    tft.drawLine(x, y + 3, x + 2, y + 5, c);
    tft.drawLine(x + 2, y + 5, x + 6, y, c);
    tft.drawLine(x, y + 2, x + 2, y + 4, c);
    tft.drawLine(x + 2, y + 4, x + 6, y - 1, c);
}

void cross(int x, int y, uint16_t c) {
    tft.drawLine(x, y, x + 5, y + 5, c);
    tft.drawLine(x + 1, y, x + 6, y + 5, c);
    tft.drawLine(x + 5, y, x, y + 5, c);
    tft.drawLine(x + 6, y, x + 1, y + 5, c);
}

void row(int y, const char *labelText, const char *right, bool sel, uint16_t colour) {
    const uint16_t back = sel ? selected() : bg();
    tft.fillRect(4, y, 226, ROW_PITCH - 2, bg());
    if (sel) {
        tft.fillRoundRect(4, y, 226, ROW_PITCH - 2, 3, back);
        tft.fillRect(4, y + 2, 3, ROW_PITCH - 6, primary());
    }
    // Text starts at x 10 and may run to the row's right edge (x 230): 18 characters at x2.
    const int rightW = right && *right ? (int)strlen(right) * 6 + 6 : 0;
    const int room = 230 - 10 - rightW;
    const int len = (int)strlen(labelText);
    const uint16_t fg = sel ? TEXT : (colour ? colour : secondary());
    if (len * 12 <= room) {
        text(10, y + 1, labelText, fg, back, 2);
        if (sel) marqueeClear();
    } else { // too long: stays x2, cut with ".."; the selected row scrolls (v0.0.26)
        const int chars = room / 12;
        char buf[48];
        marqueeText(labelText, 0, chars < (int)sizeof(buf) - 1 ? chars : (int)sizeof(buf) - 1, buf);
        text(10, y + 1, buf, fg, back, 2);
        if (sel) marqueeSet(10, y + 1, chars, labelText, 2, fg, back, millis());
    }
    if (rightW) textRight(226, y + 5, right, sel ? primary() : MUTED, back, 1);
}

namespace {
struct Marquee {
    bool active = false;
    int x = 0, y = 0, chars = 0, len = 0;
    uint8_t size = 2;
    uint16_t fg = 0, bgc = 0;
    uint32_t start = 0;
    int shown = -1; // offset last drawn; -1: the cut start form
    char label[64] = {};
} mq;
} // namespace

void marqueeText(const char *label, int offset, int chars, char *out) {
    const int len = (int)strlen(label);
    if (chars < 0) chars = 0;
    if (len <= chars) {
        snprintf(out, (size_t)chars + 1, "%-*s", chars, label);
        return;
    }
    if (offset <= 0) { // the resting form: cut with ".."
        const int keep = chars > 2 ? chars - 2 : 0;
        snprintf(out, (size_t)chars + 1, "%.*s%.*s", keep, label, chars - keep, "..");
        return;
    }
    if (offset > len - chars) offset = len - chars;
    snprintf(out, (size_t)chars + 1, "%.*s", chars, label + offset);
}

void marqueeSet(int x, int y, int chars, const char *label, uint8_t size, uint16_t fg, uint16_t bgc,
                uint32_t nowMs) {
    snprintf(mq.label, sizeof(mq.label), "%s", label ? label : "");
    mq.len = (int)strlen(mq.label);
    if (chars > (int)sizeof(mq.label) - 1) chars = (int)sizeof(mq.label) - 1;
    if (chars < 3 || mq.len <= chars) { // nothing to scroll
        mq.active = false;
        return;
    }
    mq.active = true;
    mq.x = x;
    mq.y = y;
    mq.chars = chars;
    mq.size = size;
    mq.fg = fg;
    mq.bgc = bgc;
    mq.start = nowMs;
    mq.shown = -1; // the caller has just drawn the cut form
}

void marqueeClear() { mq.active = false; }

bool marqueeActive() { return mq.active; }

void marqueeTick(uint32_t nowMs) {
    if (!mq.active || !enabled()) return;
    const uint32_t elapsed = nowMs - mq.start;
    int off = marqueeOffset(elapsed, mq.len, mq.chars);
    // Offset 0 inside a start pause is the cut form; after the end pause it is too.
    const int want = off == 0 ? -1 : off;
    if (want == mq.shown) return;
    char buf[64];
    marqueeText(mq.label, want < 0 ? 0 : want, mq.chars, buf);
    text(mq.x, mq.y, buf, mq.fg, mq.bgc, mq.size);
    mq.shown = want;
}

void marqueeTick() { marqueeTick(millis()); }

void thousands(uint32_t v, char *out, size_t n) {
    char digits[12];
    snprintf(digits, sizeof(digits), "%lu", (unsigned long)v);
    const int len = (int)strlen(digits);
    size_t o = 0;
    for (int i = 0; i < len && o + 1 < n; ++i) {
        if (i && (len - i) % 3 == 0 && o + 2 < n) out[o++] = ',';
        out[o++] = digits[i];
    }
    out[o] = 0;
}

int verdict(int y, bool ok, const char *line1, const char *line2) {
    const uint16_t c = ok ? SUCCESS : ERROR;
    const int h = line2 && *line2 ? 28 : 18;
    card(4, y, 232, h);
    tft.fillRect(4, y + 2, 3, h - 4, c);
    if (ok) tick(12, y + 6, c);
    else cross(12, y + 6, c);
    char buf[36];
    snprintf(buf, sizeof(buf), "%.34s", line1);
    text(24, y + 5, buf, TEXT, SURFACE);
    if (h > 18) {
        snprintf(buf, sizeof(buf), "%.34s", line2);
        text(24, y + 15, buf, TEXT, SURFACE);
    }
    return h;
}

uint16_t launcherIconColour(bool sel) { return sel ? primary() : secondary(); }
uint16_t launcherTileFill(bool sel) { return sel ? selected() : SURFACE; }

void launcherHeader(const char *left, bool sd, bool wifi, int batteryPct) {
    tft.fillRect(0, 0, W, HEADER_H - 1, bg());
    char l[16];
    snprintf(l, sizeof(l), "%.12s", left ? left : "");
    text(4, 3, l, primary(), bg());
    int x = W - 4;
    if (batteryPct >= 0) {
        if (batteryPct > 100) batteryPct = 100;
        x -= 16; // gauge 14 x 8 plus a 2 px tip
        tft.drawRect(x, 3, 14, 8, primary());
        tft.fillRect(x + 14, 5, 2, 4, primary());
        const int fill = 10 * batteryPct / 100;
        if (fill > 0) tft.fillRect(x + 2, 5, fill, 4, batteryPct <= 15 ? WARNING : primary());
        char pct[8];
        snprintf(pct, sizeof(pct), "%d%%", batteryPct);
        x -= 4 + (int)strlen(pct) * 6;
        text(x, 3, pct, MUTED, bg());
    }
    if (wifi) { // three signal bars
        x -= 12;
        for (int i = 0; i < 3; ++i) tft.fillRect(x + i * 3, 9 - i * 2, 2, 2 + i * 2, MUTED);
    }
    if (sd) { // a small card with a clipped corner
        x -= 10;
        tft.fillRect(x, 3, 6, 8, MUTED);
        tft.fillRect(x, 3, 2, 2, bg());
    }
    tft.drawFastHLine(0, HEADER_H - 1, W, DIVIDER);
}

void launcherTile(int x, int y, const char *label, const uint8_t *icon, bool sel) {
    tft.fillRect(x, y, TILE_W, TILE_H, bg());
    tft.fillRoundRect(x, y, TILE_W, TILE_H, 4, launcherTileFill(sel));
    if (sel) tft.drawRoundRect(x, y, TILE_W, TILE_H, 4, primary());
    if (icon) tft.drawXBitmap(x + (TILE_W - 24) / 2, y + 6, icon, 24, 24, launcherIconColour(sel));
    char up[10];
    int n = 0;
    for (; label && label[n] && n < 9; ++n) up[n] = (label[n] >= 'a' && label[n] <= 'z') ? label[n] - 32 : label[n];
    up[n] = 0;
    text(x + TILE_W / 2 - n * 3, y + 35, up, sel ? TEXT : MUTED, launcherTileFill(sel));
}

void launcherRow(int y, const char *label, const uint8_t *icon, bool sel) {
    const uint16_t back = sel ? selected() : bg();
    tft.fillRect(4, y, 226, LIST_ROW_H - 2, bg());
    if (sel) {
        tft.fillRoundRect(4, y, 226, LIST_ROW_H - 2, 3, back);
        tft.fillRect(4, y + 2, 3, LIST_ROW_H - 6, primary());
    }
    if (icon) tft.drawXBitmap(12, y, icon, 24, 24, launcherIconColour(sel));
    char name[16];
    snprintf(name, sizeof(name), "%.15s", label ? label : "");
    text(44, y + 5, name, sel ? TEXT : secondary(), back, 2);
}

void launcherPageDots(int pages, int current) {
    tft.fillRect(0, 123, W, 9, bg());
    if (pages < 2) return;
    const int x0 = W / 2 - (pages - 1) * 7;
    for (int i = 0; i < pages; ++i) tft.fillCircle(x0 + i * 14, 127, 2, i == current ? primary() : DIVIDER);
}

void appRow(int x, int y, int w, int h, const char *label, bool sel, uint8_t size, const char *value) {
    const int ty = y + (h - 8 * size) / 2;
    char buf[48];
    if (!enabled()) { // Bruce's own look, unchanged
        const uint16_t back = sel ? primary() : bg(), fg = sel ? bg() : primary();
        tft.fillRect(x, y, w, h, back);
        snprintf(buf, sizeof(buf), "%s%s", sel ? "> " : "  ", label ? label : "");
        text(x + 2, ty, buf, fg, back, size);
        if (value) textRight(x + w - 2, ty, value, fg, back, size);
        return;
    }
    const uint16_t back = sel ? selected() : bg();
    tft.fillRect(x, y, w, h, bg());
    if (sel) {
        tft.fillRoundRect(x, y, w, h, 2, back);
        tft.fillRect(x, y + 1, 2, h - 2, primary());
    }
    snprintf(buf, sizeof(buf), "%s", label ? label : "");
    text(x + 6, ty, buf, sel ? TEXT : secondary(), back, size);
    if (value) textRight(x + w - 4, ty, value, sel ? TEXT : MUTED, back, size);
}

const char *appHint(const char *classic) {
    if (!enabled()) return classic;
    return ";. move  OK select  ` back";
}

uint16_t rowFg(bool sel) { return enabled() ? (sel ? TEXT : secondary()) : (sel ? bg() : primary()); }
uint16_t rowBg(bool sel) { return enabled() ? (sel ? selected() : bg()) : (sel ? primary() : bg()); }
uint16_t barFill() { return enabled() ? bg() : primary(); }
uint16_t barText() { return enabled() ? primary() : bg(); }

uint16_t appHintColour() { return enabled() ? MUTED : 0x7BEF; /* TFT_DARKGREY */ }

uint16_t accentFor(uint16_t c) {
    switch (c) {
        case 0xF800: return ERROR;   // TFT_RED
        case 0xFFE0: return WARNING; // TFT_YELLOW
        case 0x03E0: return SUCCESS; // TFT_DARKGREEN
        case 0x001F: return primary(); // TFT_BLUE (info)
        default: return c;
    }
}

void toast(const char *message, uint16_t accent, Icon icon) {
    // One line of GLCD x2 if it fits, else up to 6 wrapped lines of x1.
    const int textX = icon == ICON_NONE ? 14 : 26;
    const int room = 232 - (textX - 4) - 6;
    const int len = (int)strlen(message);
    const bool big = len * 12 <= room && !strchr(message, '\n');
    const int perLine = room / 6;
    // Simple word wrap into fixed lines
    char lines[6][40];
    int n = 0;
    if (big) {
        snprintf(lines[0], sizeof(lines[0]), "%s", message);
        n = 1;
    } else {
        const char *p = message;
        while (*p && n < 6) {
            while (*p == ' ') ++p;
            int take = 0, lastSpace = -1;
            while (p[take] && p[take] != '\n' && take < perLine) {
                if (p[take] == ' ') lastSpace = take;
                ++take;
            }
            if (p[take] && p[take] != '\n' && lastSpace > 0) take = lastSpace;
            snprintf(lines[n], sizeof(lines[n]), "%.*s", take, p);
            ++n;
            p += take;
            if (*p == '\n') ++p;
        }
    }
    const int lineH = big ? 18 : 10;
    const int h = n * lineH + 12;
    const int y = (H - h) / 2;
    tft.fillRoundRect(4, y, 232, h, 4, SURFACE);
    tft.drawRoundRect(4, y, 232, h, 4, DIVIDER);
    tft.fillRect(4, y + 3, 3, h - 6, accent);
    const int iy = y + h / 2 - 3;
    if (icon == ICON_OK) tick(12, iy, accent);
    else if (icon == ICON_ERROR) cross(12, iy - 1, accent);
    else if (icon == ICON_WARN) {
        tft.drawLine(15, iy - 3, 11, iy + 5, accent);
        tft.drawLine(15, iy - 3, 19, iy + 5, accent);
        tft.drawFastHLine(11, iy + 5, 9, accent);
        tft.drawFastVLine(15, iy, 3, accent);
    } else if (icon == ICON_INFO) {
        tft.drawCircle(15, iy + 1, 5, accent);
        tft.drawFastVLine(15, iy + 1, 3, accent);
    }
    for (int i = 0; i < n; ++i) text(textX, y + 6 + i * lineH + (big ? 0 : 0), lines[i], TEXT, SURFACE, big ? 2 : 1);
}

} // namespace spui
