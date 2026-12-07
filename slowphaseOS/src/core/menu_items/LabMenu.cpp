#include "LabMenu.h"
#include "modules/lab/lab_app.h"

void LabMenu::optionsMenu() { labMain(); }

// A conical flask with liquid, for the classic Bruce menu (the slowphase launcher uses its 24 x 24 icon).
void LabMenu::drawIcon(float scale) {
    clearIconArea();
    const uint16_t c = bruceConfig.priColor;
    const int cx = iconCenterX, cy = iconCenterY;
    const int neckW = max(4, int(12 * scale)), neckH = max(6, int(20 * scale));
    const int baseW = max(14, int(56 * scale)), bodyH = max(10, int(34 * scale));
    const int top = cy - (neckH + bodyH) / 2, neckBottom = top + neckH, base = neckBottom + bodyH;
    const int lw = max(1, int(scale * 3));
    tft.fillRect(cx - neckW / 2 - lw * 2, top - lw, neckW + lw * 4, lw * 2, c);          // rim
    tft.drawWideLine(cx - neckW / 2, top, cx - neckW / 2, neckBottom, lw, c, c);       // neck
    tft.drawWideLine(cx + neckW / 2, top, cx + neckW / 2, neckBottom, lw, c, c);
    tft.drawWideLine(cx - neckW / 2, neckBottom, cx - baseW / 2, base, lw, c, c);      // body
    tft.drawWideLine(cx + neckW / 2, neckBottom, cx + baseW / 2, base, lw, c, c);
    tft.drawWideLine(cx - baseW / 2, base, cx + baseW / 2, base, lw, c, c);            // base
    const int liquid = neckBottom + bodyH / 2;                                          // liquid, half full
    for (int y = liquid; y < base; ++y) {
        const int half = neckW / 2 + (baseW - neckW) / 2 * (y - neckBottom) / bodyH;
        tft.drawFastHLine(cx - half, y, half * 2, c);
    }
}
