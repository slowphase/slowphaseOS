#include "boot_logo.h"

#include "boot_logo_model.h"
#include <esp_random.h>
#include "core/mykeyboard.h"
#include <globals.h>

namespace {
enum : uint8_t { C_BLACK = 0, C_GRID = 1, C_TRACE = 2, C_GLITCH = 3, C_TEXT = 4 };
constexpr uint32_t FRAME_MS = 30;

void drawFrame(TFT_eSprite *s, const BootLogoFrame &f, int w, int h) {
    s->fillSprite(C_BLACK);
    const int cy = h / 2;
    for (int x = 0; x <= w; x += 24) s->drawFastVLine(x, 0, h, C_GRID);
    for (int y = cy % 27; y <= h; y += 27) s->drawFastHLine(0, y, w, C_GRID);
    if (f.glitchY >= 0) s->drawFastHLine(0, f.glitchY, w, C_GLITCH);
    for (int i = 1; i < f.points; ++i) { // 2 px trace
        s->drawLine(f.x[i - 1], f.y[i - 1], f.x[i], f.y[i], C_TRACE);
        s->drawLine(f.x[i - 1], f.y[i - 1] + 1, f.x[i], f.y[i] + 1, C_TRACE);
    }
    if (f.textLevel) { // drawn last with no background: the wave runs behind the letters
        s->setPaletteColor(C_TEXT, tft.color565(f.textLevel, f.textLevel, f.textLevel));
        s->setTextSize(2);
        s->setTextDatum(MC_DATUM);
        s->setTextColor(C_TEXT);
        const int x = w / 2 + f.textJitter;
        s->drawString("slowphaseOS", x, cy + 1, 1);
        s->drawString("slowphaseOS", x + 1, cy + 1, 1); // a touch bolder
    }
}
} // namespace

void slowphaseBootLogo() {
    const int w = tftWidth, h = tftHeight;
    tft_sprite holder(&tft);
    TFT_eSprite *s = holder.nativeSprite();
    s->setColorDepth(4);
    if (!s->createSprite(w, h)) return; // not enough memory: skip the logo, never block boot
    uint16_t palette[16] = {0};
    palette[C_BLACK] = TFT_BLACK;
    palette[C_GRID] = tft.color565(0x22, 0x16, 0x3A);
    palette[C_TRACE] = tft.color565(0xB2, 0x66, 0xFF); // electric violet
    palette[C_GLITCH] = tft.color565(0x2C, 0x1A, 0x40);
    palette[C_TEXT] = TFT_BLACK;
    s->createPalette(palette, 16);

    static BootLogoFrame frame; // ~1.3 KB, kept off the stack
    const uint32_t start = millis();
    uint32_t next = start;
    while (true) {
        const uint32_t now = millis();
        const float t = (now - start) / 1000.0f;
        if (t >= BOOT_LOGO_SECONDS) break;
        if (check(AnyKeyPress)) break; // any key skips straight to the menu
        bootLogoModel(t, BOOT_LOGO_ANGER, w, h, esp_random(), frame);
        drawFrame(s, frame, w, h);
        s->pushSprite(0, 0);
        next += FRAME_MS;
        const uint32_t after = millis();
        vTaskDelay(pdMS_TO_TICKS(next > after ? next - after : 1));
    }
    s->deleteSprite();
    tft.fillScreen(bruceConfig.bgColor);
}
