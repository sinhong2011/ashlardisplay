#pragma once
#include <math.h>
#define BANDS 5
#define RATE 48000
// ---- sound shaping
typedef struct {
    float b0, b1, b2, a1, a2, x1[2], x2[2], y1[2], y2[2];
    int flat;
} Band;
typedef struct {
    Band b[BANDS];
    float gain, gain_to, open, limit;
} Shape;
static const float HZ[BANDS] = {60, 230, 910, 3600, 14000};
static void tune(Shape *s, const int band[BANDS], int boost,
                 float scale) { // peaking filters, up to 12 dB either way
    for (int i = 0; i < BANDS; i++) {
        Band *b = &s->b[i];
        float A = powf(10, (band[i] - 50) * 0.24f / 40), w = 6.2831853f * HZ[i] / RATE, al = sinf(w) / 1.8f,
              a0 = 1 + al / A;
        b->flat = band[i] == 50;
        b->b0 = (1 + al * A) / a0;
        b->b1 = b->a1 = -2 * cosf(w) / a0;
        b->b2 = (1 - al * A) / a0;
        b->a2 = (1 - al / A) / a0;
    }
    s->gain_to = (1 + boost * 0.02f) * scale;
}
static void shape(Shape *s, float *x, UINT32 frames, int open) {
    for (UINT32 i = 0; i < frames; i++, x += 2) {
        s->gain += (s->gain_to - s->gain) * 0.002f;
        s->open += ((open ? 1.0f : 0.0f) - s->open) * (open ? 0.002f : 0.05f);
        float peak = 0;
        for (int c = 0; c < 2; c++) {
            float v = x[c] * s->gain;
            for (int k = 0; k < BANDS; k++) {
                Band *b = &s->b[k];
                float y =
                    b->b0 * v + b->b1 * b->x1[c] + b->b2 * b->x2[c] - b->a1 * b->y1[c] - b->a2 * b->y2[c];
                if (!(y > -1e4f && y < 1e4f))
                    y = 0;
                b->x2[c] = b->x1[c];
                b->x1[c] = v;
                b->y2[c] = b->y1[c];
                b->y1[c] = y;
                if (!b->flat)
                    v = y;
            }
            x[c] = v;
            v = fabsf(v);
            if (v > peak)
                peak = v;
        }
        s->limit += (1 - s->limit) * 0.0002f;
        if (peak * s->limit > 0.97f)
            s->limit = 0.97f / peak; // no louder than full scale
        x[0] *= s->limit * s->open;
        x[1] *= s->limit * s->open;
    }
}
