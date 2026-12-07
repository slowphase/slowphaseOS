#pragma once
// slowphaseUI (UI-2): the shared look for slowphaseOS's own screens (VITALS, FIRMWARE,
// TERMINAL). Approved identity: palette v2 (A + S1), GLCD font only.
// Draws straight to the display with partial redraws: no full-screen buffer.
// Drawing (slowphase_ui_draw.cpp) is separate from the key-driven loops (slowphase_ui.cpp)
// so the drawing can be exercised in host tests.
#include "spui_keys.h"
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace spui {

constexpr int W = 240, H = 135;
constexpr int HEADER_H = 14, CONTENT_Y = 16, FOOTER_Y = 127;
constexpr int ROW_PITCH = 20; // GLCD x2 menu rows

// Fixed colour roles (palette v2). Primary, secondary and background follow the colour
// settings, so the Cyan and Bruce default presets still apply.
constexpr uint16_t TEXT = 0xFFFF, MUTED = 0x8C12, SUCCESS = 0x66D4, WARNING = 0xFDAA, ERROR = 0xFB4D;
constexpr uint16_t DIVIDER = 0x2106, SURFACE = 0x1083, SELECTED_V2 = 0x3107;
constexpr uint32_t LOW_BLOCK = 20000; // largest free block below this: large apps may fail

// UI style setting (Config > Display & UI > UI Style): true = slowphase, false = classic Bruce.
// Bruce's shared screens (menus, status bar, messages, progress) check this.
bool enabled();

uint16_t bg();
uint16_t primary();
uint16_t secondary();
uint16_t selected();   // plum for palette v2, else the primary at 25%
uint16_t primaryDim(); // the primary at 50%
uint16_t blend(uint16_t a, uint16_t b, int amount256);

enum Dot : uint8_t { NO_DOT, DOT, RING };

// ---- drawing ----
void frame(const char *title);                                      // clear, title, divider
void status(const char *text, uint16_t colour = MUTED, Dot dot = NO_DOT, uint16_t dotColour = 0); // header, right side
void footer(const char *hint);
void pageDots(int count, int current);
void card(int x, int y, int w, int h);
void text(int x, int y, const char *s, uint16_t fg, uint16_t bgc, uint8_t size = 1);
void textRight(int xr, int y, const char *s, uint16_t fg, uint16_t bgc, uint8_t size = 1);
// Right-aligned, padded to `chars` with spaces and drawn opaque: rewriting it erases the old value.
void field(int xr, int y, int chars, const char *s, uint16_t fg, uint16_t bgc, uint8_t size = 1);
void label(int x, int y, const char *s, uint16_t bgc); // muted label
void bar(int x, int y, int w, int h, uint32_t part, uint32_t whole, uint16_t colour);
void scrollbar(int x, int y, int h, int first, int visible, int total);
void tick(int x, int y, uint16_t c);
void cross(int x, int y, uint16_t c);
// One menu row at GLCD x2. A label too long for the row is cut with ".."; on the selected
// row it then scrolls sideways (see marquee below). `right` is a short note at the right edge.
void row(int y, const char *labelText, const char *right, bool sel, uint16_t colour);

// ---- scrolling label (v0.0.26) ----
// One label at a time: the selected row's, when it does not fit. It waits, scrolls one
// character at a time to the end, waits, then jumps back. Only the text strip is redrawn,
// opaque, so there is no flicker and no screen buffer. Input loops call marqueeTick().
constexpr uint32_t MARQUEE_PAUSE_MS = 1000, MARQUEE_STEP_MS = 125; // about 8 characters a second
// Characters scrolled after `elapsed` ms, for a label of `len` characters in `chars` columns.
inline int marqueeOffset(uint32_t elapsed, int len, int chars) {
    const int maxOff = len - chars;
    if (maxOff <= 0) return 0;
    const uint32_t scroll = (uint32_t)maxOff * MARQUEE_STEP_MS;
    const uint32_t t = elapsed % (MARQUEE_PAUSE_MS + scroll + MARQUEE_PAUSE_MS);
    if (t < MARQUEE_PAUSE_MS) return 0;
    const uint32_t off = (t - MARQUEE_PAUSE_MS) / MARQUEE_STEP_MS;
    return off > (uint32_t)maxOff ? maxOff : (int)off;
}
// The text shown: at the start the label cut with "..", otherwise `chars` characters from
// `offset`. `out` must hold chars + 1.
void marqueeText(const char *label, int offset, int chars, char *out);
void marqueeSet(int x, int y, int chars, const char *label, uint8_t size, uint16_t fg, uint16_t bgc,
                uint32_t nowMs);
void marqueeClear();
bool marqueeActive();
void marqueeTick(uint32_t nowMs);
void marqueeTick(); // uses millis()
// 52312 -> "52,312"
void thousands(uint32_t v, char *out, size_t n);
// Verdict strip: green tick or red cross, then one or two lines of message (x1).
// Returns the strip's height.
int verdict(int y, bool ok, const char *line1, const char *line2 = nullptr);

// Message toast drawn over the current screen (replaces Bruce's coloured stripe in slowphase
// style). `accent` colours the side bar; the icon marks the kind of message.
enum Icon : uint8_t { ICON_NONE, ICON_OK, ICON_WARN, ICON_ERROR, ICON_INFO };
void toast(const char *message, uint16_t accent, Icon icon = ICON_NONE);
// Maps a Bruce stripe background colour onto the palette (red -> ERROR and so on).
uint16_t accentFor(uint16_t bruceColour);

// ---- launcher (UI-4): 4 x 2 tiles per page, or 4 list rows, under a one-line header ----
constexpr int TILE_W = 56, TILE_H = 48, TILE_PITCH_X = 60, TILE_PITCH_Y = 52;
constexpr int TILE_X0 = 2, TILE_Y0 = 17, TILE_COLS = 4, TILE_ROWS = 2;
constexpr int LIST_Y0 = 16, LIST_ROW_H = 27, LIST_ROWS = 4;
// Clock (or name) on the left; SD and Wi-Fi marks, battery % and gauge on the right.
void launcherHeader(const char *left, bool sd, bool wifi, int batteryPct);
// One tile. `icon` is a 24 x 24 XBM, or nullptr when the caller draws its own icon.
void launcherTile(int x, int y, const char *label, const uint8_t *icon, bool selected);
// One list row (icon and name in GLCD x2).
void launcherRow(int y, const char *label, const uint8_t *icon, bool selected);
void launcherPageDots(int pages, int current);
// Colours the caller should use when drawing its own icon in a tile or row.
uint16_t launcherIconColour(bool selected);
uint16_t launcherTileFill(bool selected);

// ---- apps' own screens (UI-5/6, frame-only: each screen keeps its geometry) ----
// A selectable row. slowphase: plum bar with a violet edge, white text; others lilac.
// classic: Bruce's inverted row with "> ". `value` (optional) is right-aligned.
void appRow(int x, int y, int w, int h, const char *label, bool sel, uint8_t size = 1, const char *value = nullptr);
// Key-hint footer text for apps' own screens: our wording in slowphase style, theirs in classic.
const char *appHint(const char *classic);
// Colour pairs for apps' own rows and title bars (slowphase style vs Bruce's).
uint16_t rowFg(bool sel);  // slowphase: white on the selection, lilac otherwise; classic: inverted
uint16_t rowBg(bool sel);  // slowphase: plum selection; classic: primary
uint16_t barFill();        // app title bars: background in slowphase (with a divider), primary in classic
uint16_t barText();        // primary in slowphase, background in classic
uint16_t appHintColour(); // muted grey in slowphase style, Bruce's dark grey in classic

// ---- interactive (slowphase_ui.cpp) ----
Keys readKeys(); // one consistent snapshot of the button flags

struct MenuItem {
    std::string label;
    std::string right;
    int id = 0;
    uint16_t colour = 0; // 0: secondary
};
struct MenuSpec {
    const char *title = "";
    std::string status;
    uint16_t statusColour = MUTED;
    int top = CONTENT_Y;   // y of the first row
    int rows = 5;          // rows visible
    const char *hint = ";. move  OK select  ` back";
    void (*above)(void *) = nullptr; // draws anything between the header and the rows
    void *ctx = nullptr;
};
// Returns the chosen item's id, or -1 for Esc. `selected` is kept between calls.
int menu(const MenuSpec &spec, const std::vector<MenuItem> &items, int &selected);

// Dialog: Esc or Cancel = false. ',' '/' (or ';' '.') switch buttons, OK confirms.
bool confirm(const char *title, const std::string &question, const char *action, bool danger = false);

// A result or report screen. `ok` < 0: no verdict strip.
struct Line {
    std::string label; // empty: the value is a full-width line (wrapped)
    std::string value;
    int mark = 0;      // 0 none, 1 tick, -1 cross
    uint16_t colour = TEXT;
};
void report(const char *title, int ok, const std::string &message, const std::vector<Line> &lines);

// Progress screen: redraws only what changed. Call reset() before a new operation.
void progressReset();
void progress(const char *title, const char *stage, uint32_t done, uint32_t total);

} // namespace spui
