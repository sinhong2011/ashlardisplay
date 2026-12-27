// Exercise the same draw list and strip clipping as the packaged UI, without a window.
#include <assert.h>
#include "../native/compact.h"

const uint8_t *ui_text_atlas(const UiText *text) {
    static const uint8_t pixels[] = {255, 128};
    return pixels;
}

int main(void) {
    AshSurface *s = calloc(1, sizeof *s);
    assert(s);
    s->width = 64; s->height = 768; s->scale = 1;
    RECT all = {0, 0, 64, 768};
    uint32_t stamp = 1;
    AshPart parts[] = {{&stamp, sizeof stamp}};
    bool shape = false;
    QuadInst q = {.rect = {4, 380, 20, 16}, .fill = ui_f16x4(1, 0, 0, 1)};
    RECT r = ash_damage(s, &q, 1, parts, 1, &shape);
    assert(shape && EqualRect(&all, &r));
    r = ash_damage(s, &q, 1, parts, 1, &shape);
    assert(!shape && IsRectEmpty(&r));
    q.rect[0] += 20;
    r = ash_damage(s, &q, 1, parts, 1, &shape);
    assert(!shape && r.left <= 4 && r.right >= 44 && r.top > 0 && r.bottom < all.bottom);
    r = ash_damage(s, NULL, 0, parts, 1, &shape);
    assert(!shape && r.left <= 24 && r.right >= 44);
    ++stamp;
    r = ash_damage(s, &q, 1, parts, 1, &shape);
    assert(shape && EqualRect(&all, &r));

    uint32_t pixels[64 * 4 + 2] = {0};
    pixels[0] = pixels[64 * 4 + 1] = 0xdeadbeef;
    s->top = 384;
    s->pixels = pixels + 1;
    RECT strip = {0, 384, 64, 388};
    ash_quad(s, strip, &q, 0);
    assert(s->pixels[23] == 0 && s->pixels[30] == 0xffff0000);
    assert(s->pixels[3 * 64 + 30] == 0xffff0000);
    s->total_clips = 1;
    s->clips[0].rect = (blood_f32x4){25, 384, 1, 2};
    s->glyphs[0] = (GlyphInst){.pos = {25, 385}, .size = ui_f16x2(2, 1), .color = ui_f16x4(0, 1, 0, 1)};
    ash_glyphs(s, strip, 0, 1);
    assert(s->pixels[64 + 25] == 0xff00ff00 && s->pixels[64 + 26] == 0xffff0000);
    assert(pixels[0] == 0xdeadbeef && pixels[64 * 4 + 1] == 0xdeadbeef);
    free(s->rest); free(s->quads); free(s);
    return 0;
}
