#include "boot_logo_model.h"

#include <math.h>

namespace {
float ease(float u) {
    if (u < 0) u = 0;
    if (u > 1) u = 1;
    return u * u * (3 - 2 * u);
}
struct Lcg {
    uint32_t s;
    float next() { // 0..1, same sequence as the browser mock
        s = (s * 1103515245u + 12345u) & 0x7fffffffu;
        return (float)s / (float)0x7fffffff;
    }
};
} // namespace

void bootLogoModel(float t, float anger, int width, int height, uint32_t shakeRandom, BootLogoFrame &f) {
    const float W = (float)width;
    const int cy = height / 2;
    const float k = ease((t - 1.5f) / 1.3f); // calming from 1.5 s to 2.8 s
    const float rage = (1 - k) * anger;
    const float rise = ease(t / 0.25f);
    const float calmAmp = 5.0f; // ends on a calm, slow wave
    const float A = (18 + 44 * anger) * rise * (1 - k) + calmAmp * k;
    const float drive = 1 + 9 * rage;
    const float f1 = 0.05f + 0.03f * rage - 0.015f * k;
    const float ph = t * (3 + 14 * rage), ph2 = t * (9 + 30 * rage);
    Lcg r{(uint32_t)(floorf(t * 30) * 7919 + 13)};

    float sx[6], sh[6];
    const int ns = (int)lroundf(rage * 6);
    for (int i = 0; i < ns; ++i) {
        sx[i] = r.next() * W;
        sh[i] = (r.next() * 2 - 1) * (20 + 40 * rage);
    }
    const int step = rage > 0.3f ? 2 : 1;
    const float tdrive = tanhf(drive);
    f.points = 0;
    for (int px = 0; px <= width && f.points < BOOT_LOGO_MAX_POINTS; px += step) {
        const float env = sinf(3.14159265f * px / W) * 0.3f + 0.7f;
        float s = sinf(px * f1 + ph) * 0.7f + sinf(px * f1 * 3.1f - ph2) * 0.35f * rage +
                  sinf(px * f1 * 7.3f + ph2 * 1.7f) * 0.2f * rage;
        s = tanhf(s * drive) / tdrive;
        s += (r.next() * 2 - 1) * 0.35f * rage;
        float y = cy + A * env * s;
        for (int i = 0; i < ns; ++i) {
            const float d = fabsf(px - sx[i]);
            if (d < 3) y += sh[i] * rise * (1 - d / 3); // spikes grow with the wave
        }
        if (y < 1) y = 1;
        if (y > height - 2) y = (float)(height - 2);
        f.x[f.points] = (int16_t)px;
        f.y[f.points] = (int16_t)lroundf(y);
        ++f.points;
    }
    f.glitchY = (rage > 0.5f && r.next() < rage * 0.5f) ? (int)(r.next() * height) : -1;

    f.textLevel = (uint8_t)lroundf(255 * ease((t - 0.3f) / 0.7f));
    const float shake = (1 - k) * anger;
    f.textJitter = 0;
    if (shake > 0.4f) {
        const float u = (float)(shakeRandom % 1000) / 999.0f * 2 - 1;
        f.textJitter = (int8_t)lroundf(u * 2 * shake);
    }
}
