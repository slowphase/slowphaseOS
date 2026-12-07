#pragma once
#include <MenuItemInterface.h>
// Power (UI-4): Sleep, Restart, Deep Sleep. No Power Off: this hardware has no software power-off.
class PowerMenu : public MenuItemInterface {
public:
    PowerMenu() : MenuItemInterface("Power") {}
    void optionsMenu() override;
    void drawIcon(float scale) override;
    bool hasTheme() override { return false; }
    const String &themePath() override { return bruceConfig.theme.paths.others; }
};
