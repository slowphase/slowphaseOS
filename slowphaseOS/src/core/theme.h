#ifndef __THEME_H
#define __THEME_H
#include "sd_functions.h"
#include <ArduinoJson.h>

#define DEFAULT_PRICOLOR 0xA80F
// slowphaseOS palette. Applied once to an existing config (key "slowphaseColors"); can still
// be changed in the colour settings afterwards.
// Version 2 (UI-1, approved 2026-12-06): palette A, violet on black.
#define SLOWPHASE_PRICOLOR 0xC81E // Violet #CE00F7
#define SLOWPHASE_SECCOLOR 0xDD9F // Lilac #DEB2FF
#define SLOWPHASE_BGCOLOR 0x0000  // Black
#define SLOWPHASE_COLORS_VERSION 2
#define DEFAULT_SECCOLOR 0xCB76

struct themeFiles {
    String wifi = "";
    String ble = "";
    String ethernet = "";
    String rf = "";
    String rfid = "";
    String fm = "";
    String ir = "";
    String files = "";
    String gps = "";
    String nrf = "";
    String interpreter = "";
    String others = "";
    String clock = "";
    String connect = "";
    String config = "";
    String boot_img = "";
    String boot_sound = "";
    String lora = "";
    String wire = "";
};

struct themeInfo {
    // Default storage (speed up loading)
    uint8_t fs = 0;
    // control booleans to not try to read unnecessary files, defined on validateTheme
    bool border = true;
    bool label = true;
    bool wifi = false;
    bool ble = false;
    bool ethernet = false;
    bool rf = false;
    bool rfid = false;
    bool fm = false;
    bool ir = false;
    bool files = false;
    bool gps = false;
    bool nrf = false;
    bool interpreter = false;
    bool others = false;
    bool clock = false;
    bool connect = false;
    bool config = false;
    bool boot_img = false;
    bool boot_sound = false;
    bool lora = false;
    bool wire = false;
    int gifDuration = 0;

    // Theme file paths, colors and border
    themeFiles paths;
};

class BruceTheme {
public:
    themeInfo theme;
    String themePath = "";

    // Theme colors in RGB565 format
    // slowphaseOS palette v2: Violet, Lilac, Black
    uint16_t priColor = SLOWPHASE_PRICOLOR;
    uint16_t secColor = SLOWPHASE_SECCOLOR;
    uint16_t bgColor = SLOWPHASE_BGCOLOR;

    // UI Color
    void _setUiColor(uint16_t primary, uint16_t *secondary = nullptr, uint16_t *background = nullptr);

    bool openThemeFile(FS *fs, String filepath, bool overwriteConfigSettings);
    bool validateImgFile(FS *fs, String filepath);
    const String& getThemeItemImg(const String& item) const {
        return item;
    };
    void removeTheme(void);
    FS *themeFS(void);
};

#endif
