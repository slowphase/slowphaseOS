#include "SshMenu.h"
#include "modules/slowphase/ssh_menu.h"

void SshMenu::optionsMenu() { slowphaseSshMenu(); }

// A terminal window with a ">_" prompt.
void SshMenu::drawIcon(float scale) {
    clearIconArea();
    const int w = max(12, int(60 * scale)), h = max(10, int(44 * scale));
    const int x = iconCenterX - w / 2, y = iconCenterY - h / 2;
    const int r = max(1, int(4 * scale));
    tft.drawRoundRect(x, y, w, h, r, bruceConfig.priColor);
    tft.fillRect(x, y, w, max(2, int(8 * scale)), bruceConfig.priColor);
    const int px = x + int(10 * scale), py = y + int(20 * scale), s = max(2, int(8 * scale));
    tft.drawLine(px, py, px + s, py + s / 2 + s / 2, bruceConfig.priColor);
    tft.drawLine(px + s, py + s, px, py + 2 * s, bruceConfig.priColor);
    tft.drawFastHLine(px + s + int(6 * scale), py + 2 * s, max(3, int(16 * scale)), bruceConfig.priColor);
}
