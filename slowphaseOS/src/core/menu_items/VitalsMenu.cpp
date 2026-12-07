#include "VitalsMenu.h"
#include "modules/slowphase/diagnostics.h"

void VitalsMenu::optionsMenu() { showSlowphaseDiagnostics(); }

// A monitor with a pulse line.
void VitalsMenu::drawIcon(float scale) {
    clearIconArea();
    const int w = max(12, int(60 * scale)), h = max(10, int(44 * scale));
    const int x = iconCenterX - w / 2, y = iconCenterY - h / 2;
    tft.drawRoundRect(x, y, w, h, max(1, int(4 * scale)), bruceConfig.priColor);
    const int my = iconCenterY, s = max(1, int(scale * 6));
    const int px[] = {x + int(6 * scale), x + int(18 * scale), x + int(24 * scale), x + int(32 * scale),
                      x + int(38 * scale), x + int(42 * scale), x + w - int(6 * scale)};
    const int py[] = {my, my, my - 2 * s, my + 2 * s, my - s, my, my};
    for (int i = 1; i < 7; ++i) {
        tft.drawLine(px[i - 1], py[i - 1], px[i], py[i], bruceConfig.priColor);
        tft.drawLine(px[i - 1], py[i - 1] + 1, px[i], py[i] + 1, bruceConfig.priColor);
    }
}
