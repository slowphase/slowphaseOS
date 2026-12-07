#pragma once
#include <MenuItemInterface.h>
// LAB: classroom science tools (timing, calculator, conversions, reference, random, practical).
class LabMenu : public MenuItemInterface {
public:
    LabMenu() : MenuItemInterface("Lab") {}
    void optionsMenu() override;
    void drawIcon(float scale) override;
    bool hasTheme() override { return false; }
    const String &themePath() override { return bruceConfig.theme.paths.others; }
};
