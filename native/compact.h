// AshlarDisplay's windowed renderer for Blood UI 0.0.26. The local build
// includes this in shell_win.c only. Blood still owns the HWND, input, DPI,
// accessibility, frame ordering, DirectWrite shaping and glyph atlas.
//
// The UI process owns one window. Keep its draw list and reuse a small
// top-down BGRA strip across repaints, even on maximized UHD displays.
#pragma once
#include <windows.h>
#include <stdlib.h>
#include "ui_win.h"
#include "ui_clips.h"

typedef struct {
    uint32_t w, h;
    uint8_t *rgba;
} AshBitmap;
typedef struct {
    HWND hwnd;
    HDC dc;
    HBITMAP bitmap;
    uint32_t *pixels;
    int width, height, rows, top;
    float scale;
    UiText *text;
    AshBitmap images[257];
    GlyphInst glyphs[32768];
    ClipRect clips[UI_CLIP_CAP];
    // Remember the last draw list so that hover can invalidate just two buttons.
    QuadInst *quads;
    uint32_t count;
    uint8_t *rest;
    size_t bytes;
    uint32_t nimages, nruns, nclips, total_clips;
    struct {
        uint32_t start, count;
        bool used;
    } layers[512];
    bool valid;
} AshSurface;

static AshSurface *ash_surface;
static bool ash_compact(const UiGpu *g) {
    return g && g == (UiGpu *)ash_surface;
}
static void ash_drop_dib(AshSurface *s) {
    if (s->dc) DeleteDC(s->dc);
    if (s->bitmap) DeleteObject(s->bitmap);
}
static bool ash_size(AshSurface *s, uint32_t w, uint32_t h, float scale) {
    int width = (int)roundf(w * scale), height = (int)roundf(h * scale);
    if (width < 1 || height < 1 || (int64_t)width * height > 64000000) return false;
    if (s->width == width && s->height == height && s->scale == scale) return true;
    int rows = height < 384 ? height : 384;
    BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                   .biWidth = width,
                                   .biHeight = -rows,
                                   .biPlanes = 1,
                                   .biBitCount = 32,
                                   .biCompression = BI_RGB}};
    void *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP dib = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!dc || !dib || !SelectObject(dc, dib)) {
        if (dc) DeleteDC(dc);
        if (dib) DeleteObject(dib);
        return false;
    }
    ash_drop_dib(s);
    s->bitmap = dib;
    s->dc = dc;
    s->pixels = bits;
    s->width = width;
    s->height = height;
    s->rows = rows;
    s->scale = scale;
    s->valid = false;
    ui_text_set_scale(s->text, scale);
    return true;
}
static UiGpu *ash_create(const UiWinSurface *surface, uint32_t w, uint32_t h, float scale) {
    if (surface->kind == UI_WIN_SURFACE_HEADLESS || surface->prefer_warp || ash_surface ||
        GetEnvironmentVariableW(L"BLOOD_UI_FORCE_WARP", NULL, 0))
        return ui_gpu_create(surface, w, h, scale);
    // Decline the unredirected composition surface. Blood retries with a
    // standard Win32 HWND whose backing store is managed by the desktop.
    if (surface->kind == UI_WIN_SURFACE_DCOMP) return NULL;
    AshSurface *s = calloc(1, sizeof *s);
    if (s) {
        s->hwnd = surface->hwnd;
        s->text = ui_text_create(scale);
        if (s->text && ash_size(s, w, h, scale)) {
            ash_surface = s;
            return (UiGpu *)s;
        }
        if (s->text) ui_text_destroy(s->text);
        free(s);
    }
    return ui_gpu_create(surface, w, h, scale);
}
static void ash_destroy(UiGpu *g) {
    if (!ash_compact(g)) {
        ui_gpu_destroy(g);
        return;
    }
    AshSurface *s = ash_surface;
    ash_surface = NULL;
    ash_drop_dib(s);
    for (size_t i = 1; i < _countof(s->images); ++i)
        free(s->images[i].rgba);
    ui_text_destroy(s->text);
    free(s->quads);
    free(s->rest);
    free(s);
}
static uint32_t ash_upload(UiGpu *g, uint32_t id, const uint8_t *data, uint64_t n, uint32_t w, uint32_t h) {
    if (!ash_compact(g)) return ui_gpu_upload_image(g, id, data, n, w, h);
    AshSurface *s = ash_surface;
    if (!data || !w || !h || w > 4096 || h > 4096 || n < w * h * 4) return 0;
    if (!id)
        for (id = 1; id < _countof(s->images) && s->images[id].rgba; ++id) {
        }
    if (id >= _countof(s->images)) return 0;
    uint8_t *p = malloc(w * h * 4);
    if (!p) return 0;
    memcpy(p, data, w * h * 4);
    free(s->images[id].rgba);
    s->images[id] = (AshBitmap){w, h, p};
    s->valid = false;
    return id;
}
static void ash_release(UiGpu *g, uint32_t id) {
    if (!ash_compact(g)) {
        ui_gpu_release_image(g, id);
        return;
    }
    if (id < _countof(ash_surface->images)) {
        free(ash_surface->images[id].rgba);
        ash_surface->images[id] = (AshBitmap){0};
        ash_surface->valid = false;
    }
}

// On baseline x64 Clang lowers a direct half-to-float cast to __extendhfsf2,
// which the MSVC runtime does not provide. Use Blood's binary16 decoder there.
#if defined(__F16C__) || defined(__aarch64__)
#define ASH_HALF(v, i) ((float)(v)[i])
#else
static inline float ash_half(const void *v, int i) {
    uint16_t bits;
    memcpy(&bits, (const uint8_t *)v + i * sizeof bits, sizeof bits);
    return ui_f16_bits_to_f32(bits);
}
#define ASH_HALF(v, i) ash_half(&(v), i)
#endif

// Convert Blood's linear premultiplied colors once per primitive.
static uint32_t ash_channel(float x) {
    x = fminf(1, fmaxf(0, x));
    return (uint32_t)(255 * (x <= .0031308f ? 12.92f * x : 1.055f * powf(x, 1 / 2.4f) - .055f) + .5f);
}
static uint32_t ash_ink(blood_f16x4 col) {
    float a = ASH_HALF(col, 3);
    if (!(a > 0)) return 0;
    return (uint32_t)(a * 255 + .5f) << 24 | ash_channel(ASH_HALF(col, 0) / a) << 16 |
           ash_channel(ASH_HALF(col, 1) / a) << 8 | ash_channel(ASH_HALF(col, 2) / a);
}
static inline uint32_t ash_over(uint32_t dst, uint32_t color, unsigned alpha) {
    if (alpha >= 255) return color | 0xff000000u;
    if (!alpha) return dst;
    unsigned inv = 255 - alpha, mask = 0x00ff00ff;
    unsigned rb = (color & mask) * alpha + (dst & mask) * inv + 0x800080;
    unsigned ag = (((color >> 8) & mask) | 0xff0000) * alpha + ((dst >> 8) & mask) * inv + 0x800080;
    rb += (rb >> 8) & mask;
    ag += (ag >> 8) & mask;
    return ((rb >> 8) & mask) | (ag & 0xff00ff00);
}
static RECT ash_rect(blood_f32x4 v, float scale, float pad) {
    return (RECT){(LONG)floorf(v[0] * scale - pad), (LONG)floorf(v[1] * scale - pad),
                  (LONG)ceilf((v[0] + v[2]) * scale + pad), (LONG)ceilf((v[1] + v[3]) * scale + pad)};
}
static bool ash_clip(RECT *area, blood_f32x4 v, uint32_t flags, const ClipRect *clips, uint32_t nc, float scale) {
    if (flags & UI_FLAG_CLIP_INDEX) {
        if ((flags >> 16) >= nc) return false;
        v = clips[flags >> 16].rect;
    }
    if (!v[0] && !v[1] && !v[2] && !v[3]) return true;
    RECT box = ash_rect(v, scale, 0);
    return v[2] > 0 && v[3] > 0 && IntersectRect(area, area, &box);
}
static float ash_pad(const QuadInst *q, float scale) {
    return ASH_HALF(q->shadow, 3) > 0 ? 1 + (3 * ASH_HALF(q->shadow, 0) + fabsf(ASH_HALF(q->shadow, 1))) * scale : 1;
}
static void ash_span(uint32_t *p, int n, uint32_t ink) {
    unsigned a = ink >> 24;
    if (a == 255)
        for (int i = 0; i < n; ++i)
            p[i] = ink;
    else if (a)
        for (int i = 0; i < n; ++i)
            p[i] = ash_over(p[i], ink, a);
}
// Each scan line has a flat middle and two short antialiased ends. Evaluate
// the rounded-rect distance only on the ends and within the shadow fringe.
static inline float ash_distance(float x, float y, float radius) {
    float dx = x + radius, dy = y + radius;
    return dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) - radius : fmaxf(x, y);
}
static void ash_quad(AshSurface *s, RECT dirty, const QuadInst *q, uint32_t nc) {
    float scale = s->scale;
    RECT box = ash_rect(q->rect, scale, ash_pad(q, scale));
    if (!IntersectRect(&box, &box, &dirty) || !ash_clip(&box, q->clip, q->flags, s->clips, nc, scale)) return;
    float w = q->rect[2] * scale * .5f, h = q->rect[3] * scale * .5f;
    if (!(w > 0 && h > 0)) return;
    float cx = q->rect[0] * scale + w, cy = q->rect[1] * scale + h, bw = ASH_HALF(q->border, 0) * scale;
    float blur = ASH_HALF(q->shadow, 0) * scale, dy = ASH_HALF(q->shadow, 1) * scale, alpha = ASH_HALF(q->shadow, 3) * 255;
    uint32_t fill = ash_ink(q->fill), edge = ash_ink(q->second_ink);
    if (!fill && !edge && !alpha) return;
    float r[4], max_r = 0;
    for (int i = 0; i < 4; i++) {
        r[i] = fminf(fminf(w, h), ASH_HALF(q->radii, i) * scale);
        max_r = fmaxf(max_r, r[i]);
    }
    int x0 = (int)ceilf(cx - w + fmaxf(max_r, bw) + 1), x1 = (int)floorf(cx + w - fmaxf(max_r, bw) - 1);
    if (x0 < box.left) x0 = box.left;
    if (x1 > box.right) x1 = box.right;
    for (int y = box.top; y < box.bottom; ++y) {
        float yy = y + .5f - cy, ay = fabsf(yy) - h;
        uint32_t *p = s->pixels + (size_t)(y - s->top) * s->width;
        bool flat = ay < -bw - .5f && (!alpha || (fill >> 24) == 255);
        for (int x = box.left; x < box.right;) {
            if (flat && x == x0 && x1 > x0) {
                ash_span(p + x, x1 - x0, fill);
                x = x1;
                continue;
            }
            float xx = x + .5f - cx, ax = fabsf(xx) - w;
            float rad = r[yy < 0 ? (xx < 0 ? 0 : 1) : (xx < 0 ? 3 : 2)];
            float d = ash_distance(ax, ay, rad);
            uint32_t pixel = p[x];
            if (alpha > 0 && blur > 0 && d > -.5f) {
                float sd = ash_distance(ax, fabsf(yy - dy) - h, rad);
                float fade = fmaxf(0, fminf(1, .5f - sd / (4 * blur)));
                pixel = ash_over(pixel, 0, (unsigned)(alpha * fade * fade * (3 - 2 * fade)));
            }
            float cover = fminf(1, fmaxf(0, .5f - d));
            if (cover > 0) {
                pixel = ash_over(pixel, fill, (unsigned)((fill >> 24) * cover + .5f));
                if (bw > 0)
                    pixel =
                        ash_over(pixel, edge, (unsigned)((edge >> 24) * fminf(cover, fmaxf(0, d + bw + .5f)) + .5f));
            }
            p[x++] = pixel;
        }
    }
}

static void ash_image(AshSurface *s, RECT dirty, const ImageInst *im, uint32_t nc) {
    if (im->image >= _countof(s->images)) return;
    AshBitmap src = s->images[im->image];
    RECT r = ash_rect(im->rect, s->scale, 0), box;
    if (!src.rgba || !IntersectRect(&box, &r, &dirty) || !ash_clip(&box, im->clip, im->flags, s->clips, nc, s->scale))
        return;
    // App artwork always uses the full RGBA icon with a white tint.
    float opacity = ASH_HALF(im->tint, 3);
    for (int y = box.top; y < box.bottom; y++) {
        int sy = (int)((y - r.top + .5f) * src.h / (r.bottom - r.top));
        for (int x = box.left; x < box.right; x++) {
            int sx = (int)((x - r.left + .5f) * src.w / (r.right - r.left));
            const uint8_t *b = src.rgba + 4 * (sy * src.w + sx);
            uint32_t *p = s->pixels + (size_t)(y - s->top) * s->width + x;
            *p = ash_over(*p, b[0] << 16 | b[1] << 8 | b[2], (unsigned)(b[3] * opacity + .5f));
        }
    }
}
// Sample only this glyph. During a transition its screen bounds can extend
// beyond its unscaled atlas cell, whose neighbours belong to unrelated text.
static inline float ash_sample(const uint8_t *cell, int w, int h, int x, int y) {
    return (unsigned)x < (unsigned)w && (unsigned)y < (unsigned)h ? cell[y * UI_ATLAS_DIM + x] : 0;
}
static inline unsigned ash_coverage(const uint8_t *cell, int w, int h, float x, float y) {
    int i = (int)floorf(x), j = (int)floorf(y);
    float u = x - i, v = y - j;
    float a = ash_sample(cell, w, h, i, j) * (1 - u) + ash_sample(cell, w, h, i + 1, j) * u;
    float b = ash_sample(cell, w, h, i, j + 1) * (1 - u) + ash_sample(cell, w, h, i + 1, j + 1) * u;
    return (unsigned)(a * (1 - v) + b * v + .5f);
}
static void ash_glyphs(AshSurface *s, RECT dirty, uint32_t start, uint32_t n) {
    const uint8_t *atlas = ui_text_atlas(s->text);
    if (!atlas) return;
    uint32_t ink = 0;
    uint64_t prev = 0;
    for (uint32_t i = start; i < start + n; i++) {
        GlyphInst *g = &s->glyphs[i];
        float x = g->pos[0], y = g->pos[1], w = ASH_HALF(g->size, 0), h = ASH_HALF(g->size, 1);
        if (!(w > 0 && h > 0)) continue;
        RECT box = ash_rect((blood_f32x4){x, y, w, h}, 1, 0);
        if (!IntersectRect(&box, &box, &dirty)) continue;
        uint32_t slot = g->clip_ix & 65535u;
        if (slot >= s->total_clips || !ash_clip(&box, s->clips[slot].rect, 0, NULL, 0, s->scale)) continue;
        int u = (int)(ASH_HALF(g->uv_pos, 0) * UI_ATLAS_DIM), v = (int)(ASH_HALF(g->uv_pos, 1) * UI_ATLAS_DIM);
        int cols = (int)(ASH_HALF(g->uv_size, 0) * UI_ATLAS_DIM), rows = (int)(ASH_HALF(g->uv_size, 1) * UI_ATLAS_DIM);
        if (u < 0 || v < 0 || cols <= 0 || rows <= 0 || u + cols > UI_ATLAS_DIM || v + rows > UI_ATLAS_DIM) continue;
        const uint8_t *cell = atlas + v * UI_ATLAS_DIM + u;
        bool aligned = w == cols && h == rows && x == floorf(x) && y == floorf(y);
        uint64_t packed;
        memcpy(&packed, &g->color, sizeof packed);
        if (packed != prev) {
            ink = ash_ink(g->color);
            prev = packed;
        }
        for (int j = box.top; j < box.bottom; j++) {
            uint32_t *p = s->pixels + (size_t)(j - s->top) * s->width;
            const uint8_t *row = aligned ? cell + (j - (int)y) * UI_ATLAS_DIM : NULL;
            float sy = (j + .5f - y) * (rows / h) - .5f;
            for (int k = box.left; k < box.right; k++) {
                unsigned a = aligned ? row[k - (int)x] : ash_coverage(cell, cols, rows, (k + .5f - x) * (cols / w) - .5f, sy);
                if (a) p[k] = ash_over(p[k], ink, (a * (ink >> 24) + 127) / 255);
            }
        }
    }
}
#undef ASH_HALF
typedef struct {
    const ImageInst *images;
    uint32_t ni;
    const ClipRect *clips;
    uint32_t nc;
    const TextRun *runs;
    uint32_t nr;
    const uint8_t *text;
    size_t len;
} AshFrame;

// DirectWrite clips each run to its shifted box. Text can change length
// (9% to 10%) without moving or repainting any of the following labels.
static bool ash_text_damage(const AshSurface *s, const AshFrame *frame, RECT *dirty) {
    const TextRun *old = (const TextRun *)(s->rest + frame->ni * sizeof(ImageInst));
    const uint8_t *text = (const uint8_t *)(old + frame->nr);
    size_t len = s->bytes - (size_t)(text - s->rest);
    for (uint32_t i = 0; i < frame->nr; i++) {
        TextRun a = old[i], b = frame->runs[i];
        if ((size_t)a.byte_off + a.byte_len > len || (size_t)b.byte_off + b.byte_len > frame->len) return false;
        bool same = a.byte_len == b.byte_len &&
                    (!a.byte_len || !memcmp(text + a.byte_off, frame->text + b.byte_off, a.byte_len));
        a.byte_off = b.byte_off;
        if (same && !memcmp(&a, &b, sizeof a)) continue;
        // Feathered runs can extend to their parent clip.
        if (a.fade_y > 0 || b.fade_y > 0) return false;
        for (int j = 0; j < 2; ++j) {
            const TextRun *run = j ? &b : &a;
            blood_f32x4 box = run->rect;
            box[0] += run->shift[0];
            box[1] += run->shift[1];
            RECT r = ash_rect(box, s->scale, 1);
            UnionRect(dirty, dirty, &r);
        }
    }
    return true;
}
static RECT ash_damage(AshSurface *s, const QuadInst *q, uint32_t n, const AshFrame *frame, bool *reshape) {
    RECT all = {0, 0, s->width, s->height}, dirty = {0};
    size_t images = frame->ni * sizeof(ImageInst), runs = frame->nr * sizeof(TextRun);
    size_t bytes = images + runs + frame->len;
    bool full = !s->valid || s->nimages != frame->ni || s->nruns != frame->nr || s->nclips != frame->nc ||
                (images && memcmp(s->rest, frame->images, images)) ||
                (frame->nc && memcmp(s->clips, frame->clips, frame->nc * sizeof(ClipRect)));
    bool text_changed = full || bytes != s->bytes || (runs && memcmp(s->rest + images, frame->runs, runs)) ||
                        (frame->len && memcmp(s->rest + images + runs, frame->text, frame->len));
    if (!full && text_changed && runs) full = !ash_text_damage(s, frame, &dirty);
    if (bytes > s->bytes) {
        void *p = realloc(s->rest, bytes);
        if (!p) {
            s->valid = false;
            return all;
        }
        s->rest = p;
    }
    if (text_changed) {
        if (images) memcpy(s->rest, frame->images, images);
        if (runs) memcpy(s->rest + images, frame->runs, runs);
        if (frame->len) memcpy(s->rest + images + runs, frame->text, frame->len);
        if (frame->nc) memcpy(s->clips, frame->clips, frame->nc * sizeof(ClipRect));
        s->nclips = frame->nc;
        s->nimages = frame->ni;
        s->nruns = frame->nr;
        s->bytes = bytes;
    }
    if (!full) {
        // Hover may insert/remove a transparent background. Skip unchanged
        // prefixes and suffixes, and always include both old and new bounds.
        uint32_t lo = 0, a = s->count, b = n;
        while (lo < a && lo < b && !memcmp(s->quads + lo, q + lo, sizeof *q))
            ++lo;
        while (lo < a && lo < b && !memcmp(s->quads + a - 1, q + b - 1, sizeof *q)) {
            --a;
            --b;
        }
        for (uint32_t i = lo; i < a || i < b; i++) {
            if (a == b && !memcmp(s->quads + i, q + i, sizeof *q)) continue;
            if (i < a) {
                RECT r = ash_rect(s->quads[i].rect, s->scale, ash_pad(s->quads + i, s->scale));
                UnionRect(&dirty, &dirty, &r);
            }
            if (i < b) {
                RECT r = ash_rect(q[i].rect, s->scale, ash_pad(q + i, s->scale));
                UnionRect(&dirty, &dirty, &r);
            }
        }
        IntersectRect(&dirty, &dirty, &all);
    }
    if (n > s->count) {
        void *p = realloc(s->quads, n * sizeof *q);
        if (!p) {
            s->valid = false;
            return all;
        }
        s->quads = p;
    }
    if (n) memcpy(s->quads, q, n * sizeof *q);
    s->count = n;
    s->valid = true;
    *reshape = text_changed;
    return full ? all : dirty;
}

static unsigned ash_layer(uint32_t flags) {
    return ui_draw_band(flags) + ((flags & UI_FLAG_OVERLAY) ? 256 : 0);
}

static void ash_strip(AshSurface *s, RECT dirty, HDC target) {
    s->top = dirty.top;
    GdiFlush(); // The previous BitBlt must finish before its source is reused.
    for (int y = dirty.top; y < dirty.bottom; y++)
        memset(s->pixels + (size_t)(y - s->top) * s->width + dirty.left, 0, (dirty.right - dirty.left) * 4);
    const ImageInst *images = (const ImageInst *)s->rest;
    for (unsigned layer = 0; layer < _countof(s->layers); layer++) {
        if (!s->layers[layer].used) continue;
        for (uint32_t i = 0; i < s->count; i++)
            if (ash_layer(s->quads[i].flags) == layer) ash_quad(s, dirty, s->quads + i, s->nclips);
        for (uint32_t i = 0; i < s->nimages; i++)
            if (ash_layer(images[i].flags) == layer) ash_image(s, dirty, images + i, s->nclips);
        ash_glyphs(s, dirty, s->layers[layer].start, s->layers[layer].count);
    }
    BitBlt(target, dirty.left, dirty.top, dirty.right - dirty.left, dirty.bottom - dirty.top, s->dc, dirty.left, 0,
           SRCCOPY);
}

// Called by the window subclass for both our invalidations and Windows expose events.
int ash_paint(HWND h, UINT msg) {
    AshSurface *s = ash_surface;
    if (!s || s->hwnd != h) return 0;
    if (msg == WM_ERASEBKGND) return 1;
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT bounds = {0, 0, s->width, s->height}, dirty;
    if (dc && s->valid && IntersectRect(&dirty, &ps.rcPaint, &bounds)) {
        for (int y = dirty.top; y < dirty.bottom; y += s->rows) {
            RECT strip = {dirty.left, y, dirty.right, y + s->rows};
            if (strip.bottom > dirty.bottom) strip.bottom = dirty.bottom;
            ash_strip(s, strip, dc);
        }
    }
    EndPaint(h, &ps);
    return 1;
}

static uint64_t ash_render(UiGpu *g, const QuadInst *q, uint32_t nq, const TriInst *tri, uint32_t nt,
                           const TextRun *runs, uint32_t nr, const uint8_t *bytes, uint64_t len,
                           const StrokeInst *strokes, uint32_t ns, const ImageInst *images, uint32_t ni,
                           const ClipRect *clips, uint32_t nc, float sidebar, uint64_t flags) {
    if (!ash_compact(g))
        return ui_gpu_render(g, q, nq, tri, nt, runs, nr, bytes, len, strokes, ns, images, ni, clips, nc, sidebar,
                             flags);
    AshSurface *s = ash_surface;
    if (nc > UI_CLIP_CAP || (flags & UI_PRESENT_OFFSCREEN)) return 0;
    // Ashlar uses rounded boxes, text (including Fluent glyphs) and icons.
    // Retain the icons first so that the array stays aligned in the snapshot.
    AshFrame frame = {images, ni, clips, nc, runs, nr, bytes, len};
    bool reshape = false;
    RECT dirty = ash_damage(s, q, nq, &frame, &reshape);
    if (!s->valid) return 0;
    if (reshape) {
        // Shape only when text or its layout changes. Keep glyphs in device
        // coordinates so hover and expose paints can reuse them directly.
        s->total_clips = nc;
        memset(s->layers, 0, sizeof s->layers);
        for (uint32_t i = 0; i < ni; i++)
            s->layers[ash_layer(images[i].flags)].used = true;
        for (uint32_t i = 0; i < nr; i++) {
            unsigned layer = ui_run_band(runs + i) + ((runs[i].align & UI_RUN_OVERLAY) ? 256 : 0);
            s->layers[layer].used = true;
        }
        ui_text_begin_frame(s->text);
        uint32_t start = 0;
        for (unsigned layer = 0; layer < _countof(s->layers); layer++) {
            if (!s->layers[layer].used) continue;
            uint32_t ng = ui_text_shape_band(s->text, runs, nr, bytes, len, layer >= 256, layer % 256, s->glyphs, start,
                                             _countof(s->glyphs), s->clips, &s->total_clips, UI_CLIP_CAP, nc);
            s->layers[layer].start = start;
            s->layers[layer].count = ng;
            start += ng;
        }
    }
    for (uint32_t i = 0; i < nq; i++)
        s->layers[ash_layer(q[i].flags)].used = true;
    if (IsRectEmpty(&dirty)) return 1;
    InvalidateRect(s->hwnd, &dirty, FALSE);
    UpdateWindow(s->hwnd);
    return 1;
}
// These aliases only apply to the Blood Win32 shell translation unit. Other
// surfaces (including headless tests) still go through the stock renderer.
#define ui_gpu_create ash_create
#define ui_gpu_destroy ash_destroy
#define ui_gpu_upload_image ash_upload
#define ui_gpu_release_image ash_release
#define ui_gpu_render ash_render
#define ui_gpu_resize(g, w, h, k) (ash_compact(g) ? ash_size(ash_surface, w, h, k) : ui_gpu_resize(g, w, h, k))
#define ui_gpu_register_face(g, ...)                                                                                   \
    (ash_compact(g) ? ui_text_register_face(ash_surface->text, __VA_ARGS__) : ui_gpu_register_face(g, __VA_ARGS__))
#define ui_gpu_text(g) (ash_compact(g) ? ash_surface->text : ui_gpu_text(g))
#define ui_gpu_frame_latency_handle(g) (ash_compact(g) ? NULL : ui_gpu_frame_latency_handle(g))
#define ui_gpu_note_frame_latency_ready(g) (ash_compact(g) ? (void)0 : ui_gpu_note_frame_latency_ready(g))
#define ui_gpu_set_icon_run_prefix(g, n) (ash_compact(g) ? (void)0 : ui_gpu_set_icon_run_prefix(g, n))
#define ui_gpu_set_theme(g, t) (ash_compact(g) ? (void)0 : ui_gpu_set_theme(g, t))
// Only a real D3D12 instance owns a swapchain, shader worker and locks.
#define ui_gpu_swapchain(g) (ash_compact(g) ? NULL : ui_gpu_swapchain(g))
#define ui_gpu_swapchain_gen(g) (ash_compact(g) ? 0uLL : ui_gpu_swapchain_gen(g))
#define ui_gpu_set_shader_ready_cb(g, ...) (ash_compact(g) ? (void)0 : ui_gpu_set_shader_ready_cb(g, __VA_ARGS__))
#define ui_gpu_reload_shaders_async(g, ...) (ash_compact(g) ? false : ui_gpu_reload_shaders_async(g, __VA_ARGS__))
#define ui_gpu_shader_reload_status(g, ...) (ash_compact(g) ? 0uLL : ui_gpu_shader_reload_status(g, __VA_ARGS__))
#define ui_gpu_debug_error_count(g) (ash_compact(g) ? 0 : ui_gpu_debug_error_count(g))
#define ui_gpu_pending_fence(g, t) (ash_compact(g) ? 0 : ui_gpu_pending_fence(g, t))
#define ui_gpu_save_png(g, path) (ash_compact(g) ? false : ui_gpu_save_png(g, path))
#define ui_gpu_read_pixels(g, d, n)                                                                                    \
    (ash_compact(g) ? ((d) && (n) ? 0 : ((uint64_t)ash_surface->width << 32) | ash_surface->height)                    \
                    : ui_gpu_read_pixels(g, d, n))
#define ui_gpu_upload_external_pixels(g, ...) (ash_compact(g) ? false : ui_gpu_upload_external_pixels(g, __VA_ARGS__))
#define ui_gpu_clear_external_texture(g, t) (ash_compact(g) ? false : ui_gpu_clear_external_texture(g, t))
