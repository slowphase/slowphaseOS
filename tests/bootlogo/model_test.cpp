// Host test for the boot logo waveform: bounds, timing, calm ending, determinism.
// With an argument, also dumps frames as text for tests/bootlogo/contact_sheet.py.
#include "slowphaseOS/src/modules/slowphase/boot_logo_model.cpp"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

int main(int argc, char **argv) {
    const int W = 240, H = 135;
    BootLogoFrame f, g;
    for (float t = 0; t <= BOOT_LOGO_SECONDS; t += 1.0f / 30) {
        bootLogoModel(t, BOOT_LOGO_ANGER, W, H, 123, f);
        assert(f.points > 100 && f.points <= BOOT_LOGO_MAX_POINTS);
        assert(f.x[0] == 0 && f.x[f.points - 1] >= W - 2);
        for (int i = 0; i < f.points; ++i) assert(f.y[i] >= 1 && f.y[i] <= H - 2 && f.x[i] >= 0 && f.x[i] <= W);
        bootLogoModel(t, BOOT_LOGO_ANGER, W, H, 456, g); // waveform does not depend on the shake random
        for (int i = 0; i < f.points; ++i) assert(f.y[i] == g.y[i]);
        assert(abs(f.textJitter) <= 2);
    }
    // Starts flat, angry in the first second, calm and small at the end
    bootLogoModel(0, BOOT_LOGO_ANGER, W, H, 1, f);
    for (int i = 0; i < f.points; ++i) assert(abs(f.y[i] - H / 2) <= 1);
    assert(f.textLevel == 0);
    int angryRange = 0;
    for (float t = 0.3f; t < 1.2f; t += 0.1f) {
        bootLogoModel(t, BOOT_LOGO_ANGER, W, H, 1, f);
        int lo = H, hi = 0; for (int i = 0; i < f.points; ++i) { lo = f.y[i] < lo ? f.y[i] : lo; hi = f.y[i] > hi ? f.y[i] : hi; }
        angryRange = hi - lo > angryRange ? hi - lo : angryRange;
    }
    assert(angryRange > 50);
    bootLogoModel(2.95f, BOOT_LOGO_ANGER, W, H, 1, f);
    for (int i = 0; i < f.points; ++i) assert(abs(f.y[i] - H / 2) <= 6);
    assert(f.textLevel == 255 && f.textJitter == 0 && f.glitchY < 0);
    printf("PASS: boot logo waveform stays on screen, is angry early (range %d px), calm at the end, deterministic\n", angryRange);

    if (argc > 1) {
        FILE *o = fopen(argv[1], "w");
        for (float t : {0.15f, 0.5f, 0.9f, 1.5f, 2.0f, 2.4f, 2.8f, 3.0f}) {
            bootLogoModel(t, BOOT_LOGO_ANGER, W, H, 777, f);
            fprintf(o, "%.2f %d %d %d", t, f.textLevel, f.textJitter, f.glitchY);
            for (int i = 0; i < f.points; ++i) fprintf(o, " %d,%d", f.x[i], f.y[i]);
            fprintf(o, "\n");
        }
        fclose(o);
    }
}
