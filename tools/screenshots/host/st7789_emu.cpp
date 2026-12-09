// Emulated ST7789 controller: decodes the command/data byte stream TFT_eSPI sends over SPI
// (DC pin low = command) and keeps the panel's frame memory. Only the commands that change
// pixels or addressing are modelled: CASET 0x2A, RASET 0x2B, RAMWR 0x2C, RAMWR-continue 0x3C,
// MADCTL 0x36. Everything else (sleep, gamma, inversion, ...) does not change RGB565 contents.
#include <cstdint>
#include <cstdio>
#include "SPI.h"
SPIClass SPI;
namespace emu {
uint16_t gram[320][240]; // ST7789: 240 columns x 320 rows of frame memory
static int dc = 1, cmd = 0, argn = 0, x0, x1, y0, y1, cx, cy, madctl = 0, hi = -1;
static uint8_t args[4];
static void plot(uint16_t c) {
    // Logical (column, row) as addressed by CASET/RASET -> frame memory, per MADCTL MV/MX/MY.
    int col = cx, row = cy;
    if (madctl & 0x20) { int t = col; col = row; row = t; }
    if (madctl & 0x40) col = 239 - col;
    if (madctl & 0x80) row = 319 - row;
    if (col >= 0 && col < 240 && row >= 0 && row < 320) gram[row][col] = c;
    if (++cx > x1) { cx = x0; if (++cy > y1) cy = y0; }
}
}
void emuDcPin(int v) { emu::dc = v; }
void st7789Byte(uint8_t b) {
    using namespace emu;
    if (!dc) { cmd = b; argn = 0; hi = -1; if (cmd == 0x2C) { cx = x0; cy = y0; } return; }
    switch (cmd) {
    case 0x2A: case 0x2B:
        if (argn < 4) args[argn++] = b;
        if (argn == 4) { int a = args[0] << 8 | args[1], z = args[2] << 8 | args[3]; if (cmd == 0x2A) { x0 = a; x1 = z; } else { y0 = a; y1 = z; } }
        break;
    case 0x36: madctl = b; break;
    case 0x2C: case 0x3C:
        if (hi < 0) hi = b; else { plot((uint16_t)(hi << 8 | b)); hi = -1; }
        break;
    default: break;
    }
}
// Reads back what the viewer sees for a given rotation: the same logical addressing TFT_eSPI uses.
uint16_t emuPixel(int x, int y, int colstart, int rowstart) {
    using namespace emu;
    int col = x + colstart, row = y + rowstart;
    if (madctl & 0x20) { int t = col; col = row; row = t; }
    if (madctl & 0x40) col = 239 - col;
    if (madctl & 0x80) row = 319 - row;
    return (col >= 0 && col < 240 && row >= 0 && row < 320) ? gram[row][col] : 0;
}
// The address window of the most recent RAMWR: after fillScreen() this is exactly the visible area.
void emuWindow(int &x, int &y) { x = emu::x0; y = emu::y0; }
