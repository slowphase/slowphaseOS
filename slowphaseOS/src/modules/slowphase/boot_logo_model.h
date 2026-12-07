#pragma once
// slowphaseOS boot logo: the waveform maths, separate from drawing so it can be
// rendered and checked on the host. Look:
// electric violet, anger 50%, scope grid, wave runs through the wordmark, ~3 s.
#include <stdint.h>

constexpr float BOOT_LOGO_SECONDS = 3.0f;
constexpr float BOOT_LOGO_ANGER = 0.5f;
constexpr int BOOT_LOGO_MAX_POINTS = 321;

struct BootLogoFrame {
    int points = 0;
    int16_t x[BOOT_LOGO_MAX_POINTS];
    int16_t y[BOOT_LOGO_MAX_POINTS];
    int glitchY = -1;      // faint full-width glitch line, or -1
    uint8_t textLevel = 0; // wordmark brightness 0..255 (fade-in)
    int8_t textJitter = 0; // horizontal shake in pixels while angry
};

// t: seconds since the logo started. shakeRandom: any random number (only used for
// the wordmark shake, so the waveform itself is deterministic for a given t).
void bootLogoModel(float t, float anger, int width, int height, uint32_t shakeRandom, BootLogoFrame &f);
