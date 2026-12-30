// Exercise the same draw list and strip clipping as the packaged UI, without a window.
#include <assert.h>
#include "../native/compact.h"

const uint8_t *ui_text_atlas(const UiText *text) {
    static const uint8_t pixels[] = {255, 128, 255}; // last pixel belongs to another glyph
    return pixels;
}

// Stand in for D3D12. Parentheses suppress the shell's function-like aliases.
static int gpu_calls;
void (ui_gpu_set_theme)(UiGpu *g, bool light) { ++gpu_calls; }
void *(ui_gpu_swapchain)(UiGpu *g) { ++gpu_calls; return g; }
uint64_t (ui_gpu_swapchain_gen)(const UiGpu *g) { ++gpu_calls; return 1; }
void (ui_gpu_set_shader_ready_cb)(UiGpu *g, void (*cb)(void *), void *ctx) { ++gpu_calls; }
bool (ui_gpu_reload_shaders_async)(UiGpu *g, const uint8_t *src, uint64_t len) { ++gpu_calls; return true; }
uint64_t (ui_gpu_shader_reload_status)(UiGpu *g, uint8_t *msg, uint64_t cap) { ++gpu_calls; return 1; }

static void check_routing(AshSurface *s) {
    UiGpu *g = (UiGpu *)s;
    for (int stock = 0; stock <= 1; ++stock) {
        ash_surface = stock ? NULL : s;
        ui_gpu_set_theme(g, false);
        ui_gpu_set_shader_ready_cb(g, NULL, NULL);
        assert(ui_gpu_swapchain(g) == (stock ? g : NULL));
        assert(ui_gpu_swapchain_gen(g) == stock);
        assert(ui_gpu_reload_shaders_async(g, NULL, 0) == stock);
        assert(ui_gpu_shader_reload_status(g, NULL, 0) == stock);
        assert(gpu_calls == stock * 6);
    }
}

int main(void) {
    AshSurface *s = calloc(1, sizeof *s);
    assert(s);
    check_routing(s);
    s->width = 64; s->height = 768; s->scale = 1;
    RECT all = {0, 0, 64, 768};
    ImageInst stamp = {.image = 1};
    AshFrame frame = {.images = &stamp, .ni = 1};
    bool shape = false;
    QuadInst q = {.rect = {4, 380, 20, 16}, .fill = ui_f16x4(1, 0, 0, 1)};
    RECT r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && EqualRect(&all, &r));
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(!shape && IsRectEmpty(&r));
    // An opacity-only change during entry must still invalidate its bounds.
    q.fill = ui_f16x4(.5f, 0, 0, .5f);
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(!shape && r.left <= 4 && r.right >= 24 && r.right < all.right);
    q.fill = ui_f16x4(1, 0, 0, 1);
    q.rect[0] += 20;
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(!shape && r.left <= 4 && r.right >= 44 && r.top > 0 && r.bottom < all.bottom);
    r = ash_damage(s, NULL, 0, &frame, &shape);
    assert(!shape && r.left <= 24 && r.right >= 44);
    ++stamp.image;
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && EqualRect(&all, &r));

    // Only a slider and its label need repainting, even when the digit
    // count shifts byte offsets for labels at the far end of the window.
    TextRun labels[] = {{.rect = {36, 376, 24, 22}, .byte_len = 2},
                        {.rect = {0, 700, 20, 28}, .byte_off = 2, .byte_len = 3}};
    frame.runs = labels;
    frame.nr = 2;
    frame.text = (const uint8_t *)"9%End";
    frame.len = 5;
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && EqualRect(&all, &r));
    labels[0].byte_len = labels[1].byte_off = 3;
    frame.text = (const uint8_t *)"10%End";
    frame.len = 6;
    q.rect[2] += 2;
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && r.left <= 24 && r.right >= 60 && r.top == 375 && r.bottom == 399);
    frame.text = (const uint8_t *)"11%End";
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && r.left == 35 && r.right == 61 && r.top == 375 && r.bottom == 399);
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(!shape && IsRectEmpty(&r));
    labels[0].shift[0] = -15;
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && r.left == 20 && r.right == 61);
    labels[0].fade_y = 1;
    r = ash_damage(s, &q, 1, &frame, &shape);
    assert(shape && EqualRect(&all, &r));
    q.rect[2] -= 2;
    uint32_t pixels[64 * 4 + 2] = {0};
    pixels[0] = pixels[64 * 4 + 1] = 0xdeadbeef;
    s->top = 384;
    s->pixels = pixels + 1;
    RECT strip = {0, 384, 64, 388};
    ash_quad(s, strip, &q, 0);
    assert(s->pixels[23] == 0 && s->pixels[30] == 0xffff0000);
    assert(s->pixels[3 * 64 + 30] == 0xffff0000);
    q.fill = ui_f16x4(0, .5f, 0, .5f);
    RECT one = {30, 384, 31, 385};
    ash_quad(s, one, &q, 0);
    assert(s->pixels[30] == 0xff7f8000 && s->pixels[31] == 0xffff0000);
    s->total_clips = 1;
    s->clips[0].rect = (blood_f32x4){25, 384, 1, 2};
    s->glyphs[0] = (GlyphInst){.pos = {25, 385}, .size = ui_f16x2(2, 1), .color = ui_f16x4(0, 1, 0, 1),
                               .uv_size = ui_f16x2(2.f / UI_ATLAS_DIM, 1.f / UI_ATLAS_DIM)};
    ash_glyphs(s, strip, 0, 1);
    assert(s->pixels[64 + 25] == 0xff00ff00 && s->pixels[64 + 26] == 0xffff0000);
    // Half a pixel of vertical motion divides coverage across two rows.
    s->clips[0].rect = (blood_f32x4){0};
    s->glyphs[0].pos = (blood_f32x2){29, 385.5f};
    ash_glyphs(s, strip, 0, 1);
    assert(s->pixels[64 + 29] == 0xff7f8000 && s->pixels[2 * 64 + 29] == 0xff7f8000);
    // A stretched glyph samples the same atlas cell, including at the right edge.
    s->glyphs[0].pos = (blood_f32x2){29, 387};
    s->glyphs[0].size = ui_f16x2(4, 1);
    ash_glyphs(s, strip, 0, 1);
    assert(s->pixels[3 * 64 + 32] == 0xff9f6000 && s->pixels[3 * 64 + 33] == 0xffff0000);
    assert(pixels[0] == 0xdeadbeef && pixels[64 * 4 + 1] == 0xdeadbeef);
    free(s->rest); free(s->quads); free(s);
    return 0;
}
