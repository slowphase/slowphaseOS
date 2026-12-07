// slowphaseUI host tests: key mapping (Cardputer ADV), number formatting, fields, menu rows,
// colours and screen bounds, run against the recording fake display.
#include "fake_env.h"
#include "slowphaseOS/src/modules/slowphase/slowphase_ui_draw.cpp"
#include "slowphaseOS/src/modules/slowphase/spui_icons.h"
#include <cassert>
#include <cstring>

using namespace spui;

int main() {
    int checks = 0;
    bruceConfig.priColor = 0xC81E; bruceConfig.secColor = 0xDD9F; bruceConfig.bgColor = 0;
    // Keys exactly as the ADV keyboard raises them
    const Keys SEMI{false, false, true, false, true, false, false, false};   // ';' Prev+Up
    const Keys DOT{false, false, false, true, false, true, false, false};    // '.' Next+Down
    const Keys COMMA{false, false, false, false, true, false, false, false}; // ',' Prev
    const Keys SLASH{false, false, false, false, false, true, false, false}; // '/' Next
    const Keys ENTER{false, true, false, false, false, false, false, false};
    const Keys ESC{true, false, false, false, false, false, false, false};
    const Keys OLD_SLASH{false, false, false, false, false, true, false, true}; // original Cardputer
    assert(pagedAction(SEMI) == Act::Up && pagedAction(DOT) == Act::Down); ++checks;
    assert(pagedAction(COMMA) == Act::PagePrev && pagedAction(SLASH) == Act::PageNext); ++checks;
    assert(pagedAction(OLD_SLASH) == Act::PageNext && pagedAction(ENTER) == Act::Select && pagedAction(ESC) == Act::Back); ++checks;
    assert(listAction(SEMI) == Act::Up && listAction(COMMA) == Act::Up); ++checks;
    assert(listAction(DOT) == Act::Down && listAction(SLASH) == Act::Down); ++checks;
    assert(listAction(Keys{}) == Act::None && pagedAction(Keys{}) == Act::None); ++checks;
    // Colours: palette v2 keeps the approved plum; other palettes get a 25% tint
    assert(selected() == 0x3107); ++checks;
    bruceConfig.priColor = 0x073F; assert(selected() == blend(0x073F, 0, 64) && selected() != 0x3107); ++checks;
    bruceConfig.priColor = 0xC81E;
    assert(blend(0xFFFF, 0, 256) == 0xFFFF && blend(0xFFFF, 0, 0) == 0); ++checks;
    // Numbers
    char b[16];
    thousands(0, b, sizeof b); assert(!strcmp(b, "0")); ++checks;
    thousands(999, b, sizeof b); assert(!strcmp(b, "999")); ++checks;
    thousands(52312, b, sizeof b); assert(!strcmp(b, "52,312")); ++checks;
    thousands(7143424, b, sizeof b); assert(!strcmp(b, "7,143,424")); ++checks;
    thousands(4294967295u, b, sizeof b); assert(!strcmp(b, "4,294,967,295")); ++checks;
    // Fields: right-aligned and padded, so a shorter value erases a longer one
    tft.writes.clear(); field(232, 50, 8, "12", TEXT, 0);
    assert(tft.writes.back().text == "      12" && tft.writes.back().x == 232 - 48); ++checks;
    field(232, 50, 4, "123456", TEXT, 0); assert(tft.writes.back().text == "1234"); ++checks;
    // Menu rows: always x2; too long is cut with ".." (v0.0.26, was x1); right note kept
    tft.writes.clear(); row(16, "Connect", ">", true, 0);
    assert(tft.writes[0].size == 2 && tft.writes[0].fg == TEXT && tft.writes[1].text == ">"); ++checks;
    tft.writes.clear(); row(36, "Run: docker ps --format '{{.Names}}\\t{{.Status}}'", "", false, 0);
    assert(tft.writes[0].size == 2 && tft.writes[0].text == "Run: docker ps -.." && 10 + (int)tft.writes[0].text.size() * 12 <= 230); ++checks;
    assert(tft.writes[0].fg == 0xDD9F); ++checks; // unselected rows use the secondary colour
    tft.writes.clear(); row(56, "example-host", "192.0.2.10", false, 0);
    assert(tft.writes[0].size == 2 && tft.writes[1].fg == MUTED); ++checks;
    // Header status: right-aligned, never past the edge
    tft.writes.clear(); status("user@192.0.2.10:22000", MUTED);
    assert(tft.writes[0].x + (int)tft.writes[0].text.size() * 6 == 236); ++checks;
    // Bars never overflow, even with part > whole or whole = 0 (the fake asserts bounds)
    bar(8, 80, 224, 8, 10, 0, primary()); bar(8, 80, 224, 8, 500, 100, primary()); bar(8, 80, 224, 8, 50, 100, primary()); ++checks;
    scrollbar(234, 16, 98, 0, 5, 3); scrollbar(234, 16, 98, 7, 5, 12); ++checks;
    // Verdict strip: one line 18 px, two lines 28 px
    assert(verdict(18, true, "ok") == 18 && verdict(18, false, "first", "second") == 28); ++checks;
    // Toasts (Bruce's messages in slowphase style): short text one x2 line, long text wrapped x1,
    // centred, within the screen (the fake asserts every shape's bounds)
    tft.writes.clear(); toast("Saved", SUCCESS, ICON_OK);
    assert(tft.writes.size() == 1 && tft.writes[0].size == 2 && tft.writes[0].x == 26); ++checks;
    tft.writes.clear(); toast("Could not connect to the network: the password may be wrong or the access point is out of range", ERROR, ICON_ERROR);
    assert(tft.writes.size() >= 3 && tft.writes.size() <= 6); ++checks;
    for (const auto &w : tft.writes) assert(w.size == 1 && w.x + (int)w.text.size() * 6 <= 236);
    tft.writes.clear(); toast("Typing", accentFor(0xF800)); // a direct stripe call: no icon, text further left
    assert(tft.writes[0].x == 14); ++checks;
    tft.writes.clear(); toast("one\ntwo", primary());
    assert(tft.writes.size() == 2 && tft.writes[0].text == "one" && tft.writes[1].text == "two"); ++checks;
    assert(accentFor(0xF800) == ERROR && accentFor(0xFFE0) == WARNING && accentFor(0x03E0) == SUCCESS); ++checks;
    assert(accentFor(0x001F) == primary() && accentFor(0x1234) == 0x1234); ++checks;
    assert(enabled()); bruceConfig.slowphaseUi = false; assert(!enabled()); bruceConfig.slowphaseUi = true; ++checks;
    // 18-character menu labels fit at x2 (UI-4 fix); 19 are cut at x2 (v0.0.26)
    tft.writes.clear(); row(16, "WiFi Pass Recovery", "", false, 0);
    assert(tft.writes[0].size == 2 && tft.writes[0].x == 10 && 10 + 18 * 12 <= 230); ++checks;
    tft.writes.clear(); row(16, "Allow /creds access", "", false, 0);
    assert(tft.writes[0].size == 2 && tft.writes[0].text == "Allow /creds acc.."); ++checks;
    // Scrolling label (v0.0.26): only the selected long row scrolls; timing 1 s, 125 ms/char, 1 s
    assert(marqueeOffset(0, 30, 18) == 0 && marqueeOffset(999, 30, 18) == 0 && marqueeOffset(1124, 30, 18) == 0); ++checks;
    assert(marqueeOffset(1125, 30, 18) == 1 && marqueeOffset(1000 + 12 * 125, 30, 18) == 12); ++checks;
    assert(marqueeOffset(1000 + 12 * 125 + 999, 30, 18) == 12 && marqueeOffset(1000 + 12 * 125 + 1000, 30, 18) == 0); ++checks; // hold, then back
    assert(marqueeOffset(5000, 10, 18) == 0); ++checks; // fits: never moves
    char mt[32];
    marqueeText("0123456789abcdefghijKLMNOPQRST", 0, 18, mt); assert(!strcmp(mt, "0123456789abcdef..")); ++checks;
    marqueeText("0123456789abcdefghijKLMNOPQRST", 5, 18, mt); assert(!strcmp(mt, "56789abcdefghijKLM")); ++checks;
    marqueeText("0123456789abcdefghijKLMNOPQRST", 99, 18, mt); assert(!strcmp(mt, "cdefghijKLMNOPQRST")); ++checks;
    marqueeText("short", 3, 8, mt); assert(!strcmp(mt, "short   ")); ++checks;
    testMillis = 0;
    row(16, "Settings", "", true, 0); assert(!marqueeActive()); ++checks; // fits: nothing scrolls
    row(36, "0123456789abcdefghijKLMNOPQRST", "", false, 0); assert(!marqueeActive()); ++checks; // not selected
    row(56, "0123456789abcdefghijKLMNOPQRST", "", true, 0); assert(marqueeActive()); ++checks;
    tft.writes.clear(); marqueeTick(900); assert(tft.writes.empty()); ++checks; // still resting
    marqueeTick(1125); assert(tft.writes.size() == 1 && tft.writes[0].text == "123456789abcdefghi" && tft.writes[0].x == 10 && tft.writes[0].y == 57 && tft.writes[0].size == 2 && tft.writes[0].fg == TEXT); ++checks;
    marqueeTick(1200); assert(tft.writes.size() == 1); ++checks; // redrawn only when it moves
    marqueeTick(1000 + 12 * 125 + 500); assert(tft.writes.back().text == "cdefghijKLMNOPQRST"); ++checks;
    marqueeTick(1000 + 12 * 125 + 1000 + 10); assert(tft.writes.back().text == "0123456789abcdef.."); ++checks; // back to the start
    bruceConfig.slowphaseUi = false; tft.writes.clear(); marqueeTick(1125 + 3000 + 1000); assert(tft.writes.empty()); bruceConfig.slowphaseUi = true; ++checks; // classic: never draws
    frame("NEXT"); assert(!marqueeActive()); ++checks; // a new screen stops it
    row(56, "0123456789abcdefghijKLMNOPQRST", "", true, 0); row(56, "Short", "", true, 0); assert(!marqueeActive()); ++checks;
    // Launcher (UI-4): icons for every app on this build; tiles, rows, header and dots on screen
    const char *apps[] = {"Lab", "SSH", "Vitals", "WiFi", "BLE", "RF", "NRF24", "IR", "RFID", "Files",
                          "Clock", "Others", "Config", "Power", "JS Interpreter", "Wire Tools"};
    for (const char *a : apps) { assert(appIcon(a) != nullptr); } ++checks;
    assert(appIcon("Ethernet") == nullptr && appIcon(nullptr) == nullptr); ++checks;
    for (const char *a : apps) { int ink = 0; for (int k = 0; k < 72; ++k) ink += __builtin_popcount(appIcon(a)[k]); assert(ink > 25); } ++checks;
    tft.writes.clear();
    for (int i = 0; i < 8; ++i) launcherTile(TILE_X0 + (i % 4) * TILE_PITCH_X, TILE_Y0 + (i / 4) * TILE_PITCH_Y, apps[i], appIcon(apps[i]), i == 0);
    assert(TILE_X0 + 3 * TILE_PITCH_X + TILE_W <= 240 && TILE_Y0 + TILE_PITCH_Y + TILE_H <= 123); ++checks;
    assert(tft.writes[0].text == "LAB" && tft.writes[0].fg == TEXT && tft.writes[1].text == "SSH" && tft.writes[1].fg == MUTED); ++checks;
    tft.writes.clear(); launcherTile(2, 17, "JS Interpreter", nullptr, false);
    assert(tft.writes[0].text == "JS INTERP" && tft.writes[0].x >= 2 && tft.writes[0].x + 54 <= 58); ++checks; // 9 letters fit the tile
    tft.writes.clear(); for (int r = 0; r < LIST_ROWS; ++r) launcherRow(LIST_Y0 + r * LIST_ROW_H, apps[r + 12], appIcon(apps[r + 12]), r == 1);
    assert(LIST_Y0 + LIST_ROWS * LIST_ROW_H <= 125 && tft.writes[1].fg == TEXT && tft.writes[0].size == 2); ++checks;
    tft.writes.clear(); launcherHeader("14:43", true, true, 86);
    assert(tft.writes[0].text == "14:43" && tft.writes.back().text == "86%"); ++checks;
    launcherHeader("slowphaseOS", false, false, -1); launcherHeader("14:43", true, true, 100); launcherHeader("14:43", true, true, 7); ++checks;
    launcherPageDots(2, 1); launcherPageDots(1, 0); ++checks;
    // Apps' own screens (UI-5/6): rows, colour pairs, hints, short tile label
    tft.writes.clear(); appRow(10, 40, 220, 12, "Adv ms", true, 1, "120 ms");
    assert(tft.writes[0].text == "Adv ms" && tft.writes[0].fg == TEXT && tft.writes[1].text == "120 ms"); ++checks;
    assert(tft.writes[1].x + 6 * 6 <= 226); ++checks;
    tft.writes.clear(); appRow(10, 52, 220, 12, "Gap ms", false, 1, "80 ms");
    assert(tft.writes[0].fg == 0xDD9F && tft.writes[1].fg == MUTED); ++checks;
    assert(rowFg(true) == TEXT && rowBg(true) == selected() && rowFg(false) == 0xDD9F && rowBg(false) == 0); ++checks;
    assert(barFill() == 0 && barText() == 0xC81E); ++checks;
    assert(!strcmp(appHint("Click=Select  ESC=Back"), ";. move  OK select  ` back")); ++checks;
    bruceConfig.slowphaseUi = false; // classic: Bruce's colours and words, untouched
    assert(rowFg(true) == 0 && rowBg(true) == 0xC81E && barFill() == 0xC81E && !strcmp(appHint("Click=Select  ESC=Back"), "Click=Select  ESC=Back")); ++checks;
    tft.writes.clear(); appRow(10, 40, 220, 12, "Restart", true, 1);
    assert(tft.writes[0].text == "> Restart" && tft.writes[0].fg == 0); ++checks;
    bruceConfig.slowphaseUi = true;
    assert(!strcmp(tileLabel("JS Interpreter", "JS Interpreter"), "JS") && !strcmp(tileLabel("WiFi", "WiFi"), "WiFi")); ++checks;
    for (const auto &w : tft.writes) assert(w.x >= 0 && w.x + (int)w.text.size() * 6 * w.size <= 240 && w.y + 8 * w.size <= 135);
    printf("PASS: %d slowphaseUI checks (ADV keys, colours, numbers, fields, rows, status, bars, verdict, toasts, style switch, launcher, icons, app screens, scrolling labels)\n", checks);
}
