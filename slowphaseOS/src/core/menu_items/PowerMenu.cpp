#include "PowerMenu.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"
#include "core/settings.h"
#include "modules/slowphase/slowphase_ui.h"

void PowerMenu::optionsMenu() {
    // slowphaseOS v0.0.34: stays open after an app quits (Esc or "Main Menu" leaves)
    stayInSubmenu([&]() -> String {
        options = {
            {"Sleep",      setSleepMode           },
            {"Restart",    []() { ESP.restart(); }},
            {"Deep Sleep",
             []() {
                 if (spui::confirm("POWER", "Deep sleep? The screen and radios switch off until you press G0.", "Sleep", true))
                     goToDeepSleep();
             }},
        };
        addOptionToMainMenu();
        return String("Power");
    });
}

// The power symbol: a broken circle with a bar through the gap.
void PowerMenu::drawIcon(float scale) {
    clearIconArea();
    const int r = max(6, int(22 * scale));
    const int t = max(1, int(3 * scale));
    for (int i = 0; i < t; ++i) tft.drawCircle(iconCenterX, iconCenterY + int(2 * scale), r - i, bruceConfig.priColor);
    tft.fillRect(iconCenterX - int(8 * scale), iconCenterY - r - 2, int(16 * scale) + 1, r, bruceConfig.bgColor);
    tft.fillRect(iconCenterX - t / 2 - 1, iconCenterY - r - int(2 * scale), t + 1, r + int(2 * scale), bruceConfig.priColor);
}
