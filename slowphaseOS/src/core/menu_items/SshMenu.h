#pragma once
#include <MenuItemInterface.h>
class SshMenu : public MenuItemInterface {
public:
    SshMenu() : MenuItemInterface("SSH") {}
    void optionsMenu() override;
    void drawIcon(float scale) override;
    bool hasTheme() override { return false; }
    const String &themePath() override { return bruceConfig.theme.paths.clock; }
};
