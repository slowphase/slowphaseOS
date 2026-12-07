#pragma once
#include <MenuItemInterface.h>
// VITALS (formerly Config > Diagnostics): live RAM, app slot, RAM trace, memory by app.
class VitalsMenu : public MenuItemInterface {
public:
    VitalsMenu() : MenuItemInterface("Vitals") {}
    void optionsMenu() override;
    void drawIcon(float scale) override;
    bool hasTheme() override { return false; }
    const String &themePath() override { return bruceConfig.theme.paths.others; }
};
