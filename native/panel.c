// The panel that opens from the tray icon, and the app's icons. Everything here runs on the tray
// thread. The panel is drawn in one pass that also records what can be clicked.
#include "ash.h"
#include <dwmapi.h>
#include <math.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <windowsx.h>

// GDI+'s C entry points; its own headers are C++ only.
typedef void Gp; typedef float R;
typedef struct { UINT32 version; void *debug; BOOL no_thread, no_codecs; } GpInput;
typedef struct { R x, y; } GpPt;
#define GP(ret, name, ...) __declspec(dllimport) int __stdcall name(__VA_ARGS__);
GP(int, GdiplusStartup, ULONG_PTR *, const GpInput *, void *)
GP(int, GdipCreateFromHDC, HDC, Gp **) GP(int, GdipDeleteGraphics, Gp *) GP(int, GdipSetSmoothingMode, Gp *, int) GP(int, GdipFlush, Gp *, int)
GP(int, GdipTranslateWorldTransform, Gp *, R, R, int)
GP(int, GdipCreateSolidFill, DWORD, Gp **) GP(int, GdipDeleteBrush, Gp *) GP(int, GdipCreateLineBrush, const GpPt *, const GpPt *, DWORD, DWORD, int, Gp **)
GP(int, GdipCreatePath, int, Gp **) GP(int, GdipAddPathArc, Gp *, R, R, R, R, R, R) GP(int, GdipClosePathFigure, Gp *) GP(int, GdipDeletePath, Gp *)
GP(int, GdipFillPath, Gp *, Gp *, Gp *) GP(int, GdipDrawPath, Gp *, Gp *, Gp *) GP(int, GdipDrawLine, Gp *, Gp *, R, R, R, R)
GP(int, GdipCreatePen1, DWORD, R, int, Gp **) GP(int, GdipDeletePen, Gp *) GP(int, GdipSetPenLineCap197819, Gp *, int, int, int)
GP(int, GdipCreateBitmapFromScan0, int, int, int, int, BYTE *, Gp **) GP(int, GdipGetImageGraphicsContext, Gp *, Gp **)
GP(int, GdipDrawImageRect, Gp *, Gp *, R, R, R, R) GP(int, GdipSetInterpolationMode, Gp *, int) GP(int, GdipSetPixelOffsetMode, Gp *, int)
GP(int, GdipCreateHICONFromBitmap, Gp *, HICON *) GP(int, GdipDisposeImage, Gp *)

static Gp *round_path(R x, R y, R w, R h, R r) {
    Gp *p; GdipCreatePath(0, &p);
    if (r * 2 > h) r = h / 2; if (r * 2 > w) r = w / 2; R d = r * 2; if (d < 0.1f) d = 0.1f;
    GdipAddPathArc(p, x, y, d, d, 180, 90); GdipAddPathArc(p, x + w - d, y, d, d, 270, 90);
    GdipAddPathArc(p, x + w - d, y + h - d, d, d, 0, 90); GdipAddPathArc(p, x, y + h - d, d, d, 90, 90);
    GdipClosePathFigure(p); return p;
}
static void fill(Gp *g, R x, R y, R w, R h, R r, DWORD c) {
    Gp *p = round_path(x, y, w, h, r), *b; GdipCreateSolidFill(c, &b); GdipFillPath(g, b, p); GdipDeleteBrush(b); GdipDeletePath(p);
}
static void outline(Gp *g, R x, R y, R w, R h, R r, R t, DWORD c) {
    Gp *p = round_path(x, y, w, h, r), *n; GdipCreatePen1(c, t, 2, &n); GdipDrawPath(g, n, p); GdipDeletePen(n); GdipDeletePath(p);
}

// ---- icons: a monitor whose picture is part lit, like a brightness bar
static void monitor(Gp *g, R x, R y, R s, DWORD c) {
    R t = s * 0.085f; if (t < 1.25f) t = 1.25f;
    R w = s - t, h = s * 0.66f;
    outline(g, x + t / 2, y + s * 0.08f, w, h, s * 0.13f, t, c);
    R in = t * 1.9f; fill(g, x + in, y + s * 0.08f + in - t / 2, (s - in * 2) * 0.58f, h - in * 2 + t, s * 0.04f, c);
    fill(g, x + s * 0.28f, y + s * 0.87f, s * 0.44f, t, t / 2, c);
}
static HICON icon(int px, int tile, DWORD c) {
    Gp *b, *g; HICON h = NULL;
    if (GdipCreateBitmapFromScan0(px, px, 0, 0x26200A, NULL, &b)) return NULL;
    GdipGetImageGraphicsContext(b, &g); GdipSetSmoothingMode(g, 4);
    if (tile) {
        GpPt a = { 0, 0 }, z = { 0, (R)px }; Gp *br, *p = round_path(px * 0.04f, px * 0.04f, px * 0.92f, px * 0.92f, px * 0.22f);
        GdipCreateLineBrush(&a, &z, 0xff5b95ff, 0xff2458d8, 0, &br); GdipFillPath(g, br, p); GdipDeleteBrush(br); GdipDeletePath(p);
        monitor(g, px * 0.23f, px * 0.24f, px * 0.54f, 0xffffffff);
    } else monitor(g, px * 0.03f, px * 0.05f, px * 0.94f, c);
    GdipDeleteGraphics(g); GdipCreateHICONFromBitmap(b, &h); GdipDisposeImage(b); return h;
}
static void gp_init(void) {
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    BOOL pending = FALSE;
    if (InitOnceBeginInitialize(&once, 0, &pending, NULL) && pending) {
        ULONG_PTR token; GpInput in = { 1 };
        int failed = GdiplusStartup(&token, &in, NULL);
        InitOnceComplete(&once, failed ? INIT_ONCE_INIT_FAILED : 0, NULL);
    }
}
// Render a grayscale coverage mask first, then apply the taskbar foreground colour.
static HICON level_icon(int px, int value, DWORD color) {
    BITMAPINFO info = { .bmiHeader = { sizeof(BITMAPINFOHEADER), px, -px, 1, 32, BI_RGB } };
    DWORD *bits = NULL;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP b = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    HFONT font = CreateFontW(-px, value == 100 ? px / 3 : px * 7 / 16, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    HICON result = NULL;
    if (dc && b && font) {
        HGDIOBJ old = SelectObject(dc, b), prev = SelectObject(dc, font);
        wchar_t number[4]; swprintf_s(number, 4, L"%d", value);
        SetTextColor(dc, RGB(255,255,255)); SetBkColor(dc, 0);
        SIZE size; GetTextExtentPoint32W(dc, number, (int)wcslen(number), &size);
        int w = size.cx > px ? px : size.cx;
        SetTextCharacterExtra(dc, (w - size.cx - (value == 100)) / (value == 100 ? 2 : 1));
        TextOutW(dc, (px - w) / 2, (px - size.cy) / 2 - px / 16, number, (int)wcslen(number));
        GdiFlush();
        for (int i = 0; i < px * px; i++) bits[i] = ((bits[i] & 255) << 24) | (color & 0xffffff);
        Gp *bitmap = NULL;
        if (!GdipCreateBitmapFromScan0(px, px, px * 4, 0x26200A, (BYTE *)bits, &bitmap)) {
            GdipCreateHICONFromBitmap(bitmap, &result); GdipDisposeImage(bitmap);
        }
        SelectObject(dc, old); SelectObject(dc, prev);
    }
    if (font) DeleteObject(font);
    if (b) DeleteObject(b);
    if (dc) DeleteDC(dc);
    return result;
}
HICON icon_tray(int px, int level) {
    DWORD light = 0, n = sizeof light; gp_init();
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"SystemUsesLightTheme", RRF_RT_REG_DWORD, NULL, &light, &n);
    DWORD color = light ? 0xff1b1c1f : 0xffffffff;
    HICON number = level >= 0 && level <= 100 ? level_icon(px, level, color) : NULL;
    return number ? number : icon(px, 0, color);
}
HICON icon_app(int px) { gp_init(); return icon(px, 1, 0); }

// ---- panel
enum { H_SLIDER, H_TOGGLE, H_BUTTON, H_OPEN, H_QUIT, H_MENU, H_MORE, H_BACK, H_CHOICE, H_FOLD };
typedef struct { RECT r; int what, kind, f, v; uint32_t id; int track_y; } Hit;
static HWND win; static Hit hits[128]; static int hn, hot = -1, focus = -1, drag = -1, drag_v, keys;
static Hit held_slider;
static R K; static int dry, Y; static Gp *G; static ULONGLONG closed_at; static uint32_t open_id; static int tall = 1000; // room on the screen, in points
static struct { uint32_t id; int kind, f, top, n; } pick; // the list shown in place of the panel, when f is set
enum { W_PT = 344, PAD = 10, EDGE = 22, ROOM = W_PT - 2 * EDGE, SHOWN = 9 };
#define C_BG 0xff1c1d20
#define C_CARD 0xff2b2d32
#define C_HOVER 0xff3d4048
#define C_WELL 0xff494d56
#define C_TEXT 0xfff5f6f8
#define C_SOFT 0xffbcc0c9
#define C_FILL 0xffa6abb3
#define C_BLUE 0xff3d7eff

// Use grayscale GDI text so the tray does not retain a Direct2D device after closing.
enum { F_BODY, F_BOLD, F_SMALL, F_ICON, F_SIGN, F_MINI, F_COUNT };
static struct { wchar_t s[128]; RECT r; int f, align; DWORD c; } said[192]; static int said_n;
static HFONT forms[F_COUNT], chinese[F_SMALL + 1];
static float form_k;
static int form_lang;
static void release_fonts(void) {
    for (int i = 0; i < F_COUNT; i++) {
        if (forms[i]) DeleteObject(forms[i]);
        forms[i] = NULL;
    }
    for (int i = F_BODY; i <= F_SMALL; i++) {
        if (chinese[i]) DeleteObject(chinese[i]);
        chinese[i] = NULL;
    }
    form_k = 0;
}
static const wchar_t *face(const wchar_t *want, const wchar_t *other) {
    HFONT f = CreateFontW(-20, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, want); HDC dc = GetDC(NULL); HGDIOBJ o = SelectObject(dc, f);
    wchar_t got[64] = L""; GetTextFaceW(dc, 64, got); SelectObject(dc, o); ReleaseDC(NULL, dc); DeleteObject(f); return _wcsicmp(got, want) ? other : want;
}
static HFONT make_font(const wchar_t *name, int weight, float pt) {
    return CreateFontW(-(int)(pt * K + 0.5f), 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET,
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, name);
}
static void fonts(void) {
    int lang = lang_now();
    if (form_k == K && form_lang == lang) return;
    release_fonts();
    const wchar_t *t = face(L"Segoe UI Variable Text", L"Segoe UI"), *g = face(L"Segoe Fluent Icons", L"Segoe MDL2 Assets");
    // At small sizes GDI can link Segoe UI to a bitmap Chinese font. Use
    // the same UI families as the main window where they are installed.
    const wchar_t *zh = NULL;
    if (lang) {
        zh = face(lang == 1 ? L"Microsoft JhengHei UI" : L"Microsoft YaHei UI", NULL);
        if (!zh) zh = face(lang == 1 ? L"Noto Sans TC" : L"Noto Sans SC", NULL);
    }
    const struct { const wchar_t *name; int weight; float pt; } want[F_COUNT] = { { t, 400, 14 }, { t, 600, 14 }, { t, 400, 12.5f }, { g, 400, 16 }, { g, 400, 14 }, { g, 400, 10 } };
    for (int i = 0; i < F_COUNT; i++) {
        forms[i] = make_font(want[i].name, want[i].weight, want[i].pt);
        if (zh && i <= F_SMALL) chinese[i] = make_font(zh, want[i].weight, want[i].pt);
    }
    form_k = K;
    form_lang = lang;
}
// Measure and draw a label with the same font. Numeric values, Latin-only
// names and Fluent icon glyphs retain their original faces and metrics.
static HFONT label_font(int f, const wchar_t *s) {
    if (f <= F_SMALL && chinese[f]) {
        for (; *s; ++s)
            if ((*s >= 0x3400 && *s <= 0x9fff) || (*s >= 0xf900 && *s <= 0xfaff)) return chinese[f];
    }
    return forms[f];
}
static void text(int f, DWORD c, int x, int y, int w, int h, int align, const wchar_t *s) {
    if (dry || said_n == 192) return;
    // Callers translate only app captions. Window, device and scene names are literal.
    wcsncpy_s(said[said_n].s, 128, s, _TRUNCATE); said[said_n].f = f; said[said_n].align = align; said[said_n].c = c;
    said[said_n++].r = (RECT){ (LONG)(x * K), (LONG)(y * K), (LONG)((x + w) * K), (LONG)((y + h) * K) };
}
static void text_out(HDC dc, const RECT *r) {       // every label at once, over the finished shapes
    int saved = SaveDC(dc);
    if (!saved) return;
    IntersectClipRect(dc, r->left, r->top, r->right, r->bottom);
    SetBkMode(dc, TRANSPARENT);
    for (int i = 0; i < said_n; i++) {
        RECT overlap;
        if (!IntersectRect(&overlap, r, &said[i].r)) continue;
        DWORD c = said[i].c;
        SelectObject(dc, label_font(said[i].f, said[i].s));
        SetTextColor(dc, RGB(c >> 16 & 255, c >> 8 & 255, c & 255));
        UINT align = said[i].align == 1 ? DT_CENTER : said[i].align == 2 ? DT_RIGHT : DT_LEFT;
        DrawTextW(dc, said[i].s, -1, &said[i].r, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }
    RestoreDC(dc, saved);
}

static void box(R x, R y, R w, R h, R r, DWORD c) { if (!dry) fill(G, x * K, y * K, w * K, h * K, r * K, c); }
static int hit(int x, int y, int w, int h, Hit a) {
    if (hn == (int)_countof(hits)) return -1;
    a.r = (RECT){ (int)(x * K), (int)(y * K), (int)((x + w) * K), (int)((y + h) * K) };
    if (!dry && keys && focus == hn) outline(G, a.r.left + 1.0f, a.r.top + 1.0f, a.r.right - a.r.left - 2.0f, a.r.bottom - a.r.top - 2.0f, 8 * K, 2 * K, 0xffffffff);
    hits[hn] = a; return hn++;
}
static int wide(int f, const wchar_t *s) {          // in points, of text already in the language in use
    HDC dc = GetDC(NULL);
    if (!dc) return 0;
    HGDIOBJ old = SelectObject(dc, label_font(f, s));
    SIZE size = {0};
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &size);
    SelectObject(dc, old);
    ReleaseDC(NULL, dc);
    return (int)(size.cx / K) + 2;
}
// Tooltips: a button that only shows a picture says what it does once the pointer rests on it.
static wchar_t tip[256]; static RECT tip_at; static ULONGLONG hot_at;
#define TIP_MS 450
static void hint(int x, int y, int w, int h, const wchar_t *s, const wchar_t *name) { // call right before `hit`
    if (dry || hot != hn || GetTickCount64() - hot_at < TIP_MS) return;
    if (name) _snwprintf_s(tip, 256, _TRUNCATE, tr(s), name); else wcsncpy_s(tip, 256, tr(s), _TRUNCATE);
    tip_at = (RECT){ x, y, x + w, y + h };
}
static void tip_out(HDC dc, const RECT *r) {        // over everything else, above its button or below when there is no room
    if (!*tip || !forms[F_SMALL]) return;
    int most = W_PT - 2 * PAD - 20, w = wide(F_SMALL, tip); if (w > most) w = most; w += 20;
    int x = (tip_at.left + tip_at.right - w) / 2, y = tip_at.top - 32; if (x > W_PT - PAD - w) x = W_PT - PAD - w; if (x < PAD) x = PAD; if (y < 4) y = tip_at.bottom + 4;
    GdipCreateFromHDC(dc, &G); GdipSetSmoothingMode(G, 4); box(x - 1, y - 1, w + 2, 30, 8, 0xff5b606b); box(x, y, w, 28, 7, 0xff15161a); GdipFlush(G, 1); GdipDeleteGraphics(G); GdiFlush();
    said_n = 0; text(F_SMALL, C_TEXT, x + 8, y, w - 16, 28, 1, tip); text_out(dc, r);
}
// Motion: every number drawn through `ease` glides to its new value. `moving` asks for another frame.
static struct { uint32_t key; float v; } eased[64]; static int eased_n, moving, still; static float pace = 1;
static int reduced_motion(void) {
    BOOL enabled = TRUE;
    return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0) && !enabled;
}
static float glide(float *v, float to, float by) {
    if (dry) return *v;
    float d = to - *v;
    if (still || fabsf(d) < 0.004f) *v = to;
    else { *v += d * by; moving = 1; }
    return *v;
}
static float ease(uint32_t key, float to) {
    int i = 0; while (i < eased_n && eased[i].key != key) i++;
    if (i == eased_n) { if (i == 64) return to; eased_n++; eased[i].key = key; eased[i].v = to; }
    return glide(&eased[i].v, to, pace);
}
// Hover is visual only. Never delay hit-testing or carry highlights across menus.
static float glow[ARRAYSIZE(hits)];
static void clear_hover(void) { hot = -1; ZeroMemory(glow, sizeof glow); }
static float hover(void) {
    return hn < (int)ARRAYSIZE(glow) ? glide(&glow[hn], hot == hn, pace * (2 - pace)) : 0;
}
static void ease_set(uint32_t key, float v) { for (int i = 0; i < eased_n; i++) if (eased[i].key == key) eased[i].v = v; }
static uint32_t key_of(int kind, uint32_t id, int f) { return id * 31u + (uint32_t)(kind * 1000 + f + 1); }
static DWORD blend(DWORD a, DWORD b, float t) {
    DWORD o = 0xff000000u; for (int s = 0; s < 24; s += 8) { float x = (float)(a >> s & 255), y = (float)(b >> s & 255); o |= (DWORD)(x + (y - x) * t + 0.5f) << s; } return o;
}
// Cards: the dry pass measures each one, the real pass draws its background first.
static int card_h[32], card_n, card_y;
static void card_on(void) {
    card_y = Y; if (card_n >= (int)_countof(card_h)) card_n = (int)_countof(card_h) - 1;
    int h = card_h[card_n]; if (!dry && h > 0) box(PAD, Y, W_PT - 2 * PAD, h, 11, C_CARD);
    Y += 6;
}
static void card_off(void) { Y += 6; if (dry) card_h[card_n] = Y - card_y; card_n++; Y += 8; }
// Three bars that dance with the sound: whatever they stand beside is playing. 13 points wide, `y` is the middle.
typedef struct { int x, y, kind; uint32_t id; int level; RECT rect; } Meter;
static Meter meters[32]; // up to six displays, four outputs and twelve app rows
static int dancing, meter_count, meter_frame;
static void bars(int x, int y, int kind, uint32_t id, int level) {
    if (dry || y < -8 || y > tall + 8 || meter_count == _countof(meters)) return;
    meters[meter_count++] = (Meter){ x, y, kind, id, level };
    if (level > 0) dancing = 1;
}
static void draw_bars(int x, int y, int level, R t) {
    for (int i = 0; i < 3; i++) {
        R up = still ? 0.55f + 0.3f * (i == 1) : 0.35f + 0.65f * fabsf(sinf(t * (4.1f + 1.7f * i) + 1.3f * i)), h = 4 + 10 * up * (0.35f + 0.65f * level / 100.0f);
        box(x + 5 * i, y - h / 2, 3, h, 1.5f, 0xff8fb8ff);
    }
}
static void lit(int x, int y, int w, int h) {
    float t = hover();
    if (t > 0) box(x, y, w, h, 7, (C_HOVER & 0xffffff) | ((DWORD)(255 * t + 0.5f) << 24));
}

static void knob(int x, int y, int on, int kind, uint32_t id, int f) {
    R t = ease(key_of(kind, id, f), on ? 1.0f : 0.0f);
    box(x, y, 40, 20, 10, blend(0xff5b606b, C_BLUE, t)); box(x + 2 + 20 * t, y + 2, 16, 16, 8, 0xffffffff);
}
// A section's name; on < 0 means it has no switch.
static void head(const wchar_t *sign, const wchar_t *name, int on, int kind, uint32_t id, int f, const wchar_t *hint) {
    text(F_ICON, C_TEXT, EDGE - 2, Y, 24, 36, 1, sign);
    text(F_BOLD, C_TEXT, EDGE + 32, Y, ROOM - (on < 0 ? 32 : hint ? 124 : 82), 36, 0, name);
    if (on >= 0) {
        int x = W_PT - EDGE - 40, y = Y + 8;
        if (hint) text(F_SMALL, on ? C_TEXT : C_SOFT, x - 48, Y, 40, 36, 2, tr(hint));
        knob(x, y, on, kind, id, f);
        hit(x - 4, y - 4, 48, 28, (Hit){ .what = H_TOGGLE, .kind = kind, .id = id, .f = f, .v = !on });
    }
    Y += 36;
}
static void slider_track(int y, int v, int muted, DWORD tint, R part) {
    wchar_t num[8]; swprintf_s(num, 8, L"%d%%", v);
    int x = EDGE + 32, w = ROOM - 32 - 46;
    text(F_SMALL, C_TEXT, W_PT - EDGE - 44, y, 44, 24, 2, num);
    R go = (w - 16) * part;
    box(x, y + 4, w, 16, 8, C_WELL); box(x, y + 4, go + 16, 16, 8, muted ? 0xff747985 : tint);
    for (int i = 0; i <= 10; i++) box(x + 7 + (w - 16) * i / 10.0f, y + 11, 2, 2, 1, i / 10.0f <= part ? 0xffe2e4e8 : 0xff7d828d);
    box(x + go + 2, y + 6, 12, 12, 6, muted ? 0xffc4c7ce : 0xffffffff);
}
// `mute` is the field its icon switches, or -1; `muted` says that switch is off.
static void slider(const wchar_t *sign, int v, int muted, DWORD tint, int kind, uint32_t id, int f, int mute) {
    int held = drag == hn && held_slider.kind == kind && held_slider.id == id && held_slider.f == f;
    if (held) v = drag_v;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    int x = EDGE + 32, w = ROOM - 32 - 46, y = Y + 6;
    R part = v / 100.0f;
    if (held) ease_set(key_of(kind, id, f), part);
    else part = ease(key_of(kind, id, f), part);
    slider_track(y, v, muted, tint, part);
    int sdr = kind == K_DISPLAY && f == D_SDR;
    if (sdr) hint(x, y - 2, w, 28, L"SDR content brightness", NULL);
    hit(x, y - 2, w, 28, (Hit){ .what = H_SLIDER, .kind = kind, .id = id, .f = f, .v = v, .track_y = y });
    if (mute >= 0) {                                // blue while on, like the switches
        R on = ease(key_of(kind, id, f) ^ 0x5a5a0000u, muted ? 0.0f : 1.0f); DWORD bg = blend(0xff3a3d44, 0xff2c4f94, on);
        box(EDGE - 4, y - 2, 28, 28, 14, blend(bg, 0xffffffff, 0.14f * hover()));
        hint(EDGE - 4, y - 2, 28, 28, kind == K_DISPLAY ? muted ? L"Restore brightness" : L"Black out the screen" : muted ? L"Unmute" : L"Mute", NULL);
        hit(EDGE - 4, y - 2, 28, 28, (Hit){ .what = H_BUTTON, .kind = kind, .id = id, .f = mute, .v = kind == K_DISPLAY ? muted : !muted });
    }
    if (sdr) text(F_SMALL, C_SOFT, EDGE - 4, y, 30, 24, 1, sign);
    else text(F_SIGN, mute < 0 ? C_SOFT : muted ? 0xffa4a9b3 : 0xffffffff, EDGE - 2, y, 24, 24, 1, sign);
    Y += 34;
}
// An app's own icon, `s` points wide; 0 when it has none (yet).
static int app_icon(uint32_t id, int x, int y, int s) {
    static struct { uint32_t id; Gp *b; } F[48]; static int n; int i = 0; while (i < n && F[i].id != id) i++;
    if (i == n) {
        static uint8_t t[PIC_BYTES]; uint8_t *px; if (n == 48 || pic_get(id, t, sizeof t) != 1 || !(px = malloc(PIC_BYTES))) return 0;
        for (int k = 0; k < PIC_BYTES; k += 4) { px[k] = t[k + 2]; px[k + 1] = t[k + 1]; px[k + 2] = t[k]; px[k + 3] = t[k + 3]; }
        if (GdipCreateBitmapFromScan0(PIC_PX, PIC_PX, PIC_PX * 4, 0x26200A, px, &F[n].b)) { free(px); return 0; } // it draws from px, so px stays
        F[n++].id = id;
    }
    if (!dry) { GdipSetInterpolationMode(G, 7); GdipSetPixelOffsetMode(G, 2); GdipDrawImageRect(G, F[i].b, x * K, y * K, s * K, s * K); GdipSetPixelOffsetMode(G, 0); }
    return 1;
}
// One app on one line: its icon, which mutes it, name, volume, and a button with the picture of the output it plays on.
// `to` names that output; `own` says the app was sent there and does not just follow the main one. No button without `out`.
static void app_row(uint32_t id, const wchar_t *name, const wchar_t *out, const wchar_t *to, int own) {
    int v = audio_get(K_APP, id, A_VOL), muted = audio_get(K_APP, id, A_MUTE) == 1, x = EDGE + 162, w = 90, y = Y + 6, held; wchar_t num[8];
    float over = hover();
    if (over > 0 || muted) box(EDGE - 4, y - 2, 28, 28, 14, blend(muted ? 0xff3a3d44 : C_CARD, C_HOVER, over));
    int level = audio_get(K_APP, id, A_LEVEL);       // the icon turns into a speaker under the pointer, and stays one while muted
    if (muted || hot == hn || !app_icon(id, EDGE, y + 2, 20)) text(F_SIGN, muted ? 0xff8a8f9a : C_TEXT, EDGE - 2, y, 24, 24, 1, muted ? L"\xE74F" : L"\xE767");
    hint(EDGE - 4, y - 2, 28, 28, muted ? L"Unmute %s" : L"Mute %s", name);
    hit(EDGE - 4, y - 2, 28, 28, (Hit){ .what = H_BUTTON, .kind = K_APP, .id = id, .f = A_MUTE, .v = !muted });
    if ((held = drag == hn)) v = drag_v;
    v = v < 0 ? 0 : v > 100 ? 100 : v; swprintf_s(num, 8, L"%d%%", v);
    text(level > 0 ? F_BOLD : F_BODY, muted ? C_SOFT : C_TEXT, EDGE + 32, y, held ? 80 : level > 0 ? 104 : 124, 24, 0, name); if (held) text(F_SMALL, C_TEXT, EDGE + 112, y, 42, 24, 2, num); else bars(EDGE + 142, y + 12, K_APP, id, level); // the number shows while it changes
    R part = ease(key_of(K_APP, id, A_VOL), v / 100.0f); if (held) { part = v / 100.0f; ease_set(key_of(K_APP, id, A_VOL), part); }
    R go = (w - 16) * part;
    box(x, y + 4, w, 16, 8, C_WELL); box(x, y + 4, go + 16, 16, 8, muted ? 0xff747985 : C_FILL); box(x + go + 2, y + 6, 12, 12, 6, muted ? 0xffc4c7ce : 0xffffffff);
    hit(x, y - 2, w, 28, (Hit){ .what = H_SLIDER, .kind = K_APP, .id = id, .f = A_VOL, .v = v });
    if (out) {
        int b = W_PT - EDGE - 40; lit(b, y - 2, 42, 28); // blue picture: this app has its own output
        text(F_SIGN, own ? 0xff7aa8ff : C_TEXT, b + 3, y, 24, 24, 1, out); text(F_MINI, C_SOFT, b + 26, y, 12, 24, 1, L"\xE76C");
        hint(b, y - 2, 42, 28, level > 0 ? L"Playing on %s" : own ? L"Output: %s" : L"Output: %s (default)", to);
        hit(b, y - 2, 42, 28, (Hit){ .what = H_MENU, .kind = K_APP, .id = id, .f = A_OUT });
    }
    Y += 36;
}
static void row(const wchar_t *sign, const wchar_t *label, Hit a) {
    lit(PAD + 5, Y, W_PT - 2 * PAD - 10, 34);
    text(F_SIGN, C_SOFT, EDGE - 2, Y, 24, 34, 1, sign); text(F_BODY, C_TEXT, EDGE + 32, Y, ROOM - 32, 34, 0, a.kind == K_PLUGIN ? label : tr(label));
    hit(PAD + 5, Y, W_PT - 2 * PAD - 10, 34, a); Y += 34;
}
static void row_switch(const wchar_t *sign, const wchar_t *label, int on, Hit a) {
    int y = Y; row(sign, label, a); knob(W_PT - EDGE - 40, y + 7, on, a.kind, a.id, a.f);
}
static void row_value(const wchar_t *sign, const wchar_t *label, const wchar_t *value, Hit a) {
    int y = Y; row(sign, label, a);
    text(F_SMALL, C_SOFT, W_PT - EDGE - 156, y, 138, 34, 2, value); text(F_MINI, C_SOFT, W_PT - EDGE - 12, y, 12, 34, 2, L"\xE76C");
}
static void push(int x, int w, const wchar_t *label, int main, Hit a) {
    box(x, Y, w, 32, 8, blend(main ? C_BLUE : C_WELL, main ? 0xff5a92ff : 0xff5b606b, hover())); text(F_BOLD, C_TEXT, x, Y, w, 32, 1, tr(label)); hit(x, Y, w, 32, a);
}
#define APPS 0xa995u                                // stands for the app list where a display's id goes
static void name_of(int kind, uint32_t id, wchar_t *out) {
    char b[256]; int n = kind == K_DISPLAY ? display_text(id, (uint8_t *)b, 200) : audio_text(kind, id, (uint8_t *)b, 200);
    n = MultiByteToWideChar(CP_UTF8, 0, b, n, out, 200); out[n > 0 ? n : 0] = 0;
    if (kind == K_APP && !wcscmp(out, L"System sounds")) wcscpy_s(out, 201, tr(L"System sounds"));
    wchar_t *p = kind == K_DEVICE ? wcsstr(out, L" (") : NULL; if (p && p > out) *p = 0;
}
// The sound output named after this screen, as Windows does over HDMI; 0 when unsure.
static uint32_t sound_of(uint32_t display) {
    wchar_t a[201], b[201]; int same = 0; uint32_t found = 0; display_model(display, a);
    for (int i = 0, n = display_count(); i < n; i++) { display_model(display_id(i), b); same += !wcscmp(a, b); }
    for (int i = 0, n = audio_count(K_DEVICE); same == 1 && i < n && !found; i++) { uint32_t id = audio_id(K_DEVICE, i); if (id) { name_of(K_DEVICE, id, b); if (!wcscmp(a, b)) found = id; } }
    return found;
}
static const wchar_t *out_sign(uint32_t id) {        // the picture Windows uses for this kind of output
    int f = audio_get(K_DEVICE, id, A_FORM); return f == 3 ? L"\xE7F6" : f == 5 ? L"\xE95B" : f == 9 ? L"\xE7F4" : f == 7 || f == 8 ? L"\xE95D" : L"\xE7F5";
}
static void out_name(uint32_t id, wchar_t *out) {   // its hardware instead, when another output has the same name
    wchar_t b[201]; int same = 0; name_of(K_DEVICE, id, out);
    for (int i = 0, n = audio_count(K_DEVICE); i < n; i++) { uint32_t o = audio_id(K_DEVICE, i); if (!o) continue; name_of(K_DEVICE, o, b); same += !wcscmp(out, b); }
    if (same < 2) return;
    char u[256]; int n = audio_text(K_DEVICE, id, (uint8_t *)u, 200); n = MultiByteToWideChar(CP_UTF8, 0, u, n, b, 200); b[n > 0 ? n : 0] = 0;
    wchar_t *p = wcsstr(b, L" ("), *z = wcsrchr(b, L')'); if (p && z && z > p + 2) { *z = 0; wcscpy_s(out, 201, p + 2); }
}
static uint32_t out_at(int tag) { for (int i = 0, n = audio_count(K_DEVICE); i < n; i++) { uint32_t id = audio_id(K_DEVICE, i); if (id && audio_get(K_DEVICE, id, A_TAG) == tag) return id; } return 0; }
static uint32_t out_main(void) { for (int i = 0, n = audio_count(K_DEVICE); i < n; i++) { uint32_t id = audio_id(K_DEVICE, i); if (id && audio_get(K_DEVICE, id, A_DEFAULT) == 1) return id; } return 0; }
// A plugin's card: its name, and the sliders and switches it wants here.
static void plugin_card(uint32_t id) {
    static const wchar_t *const SIGN[] = { L"\xEA86", L"\xEC15", L"\xE767", L"\xE74F", L"\xE7F4", L"\xE71B", L"\xE7E8", L"\xEA80", L"\xE895", L"\xE790" };
    static AshItem it[MAX_ITEMS]; int n = plugin_items(id, it, MAX_ITEMS), any = 0; const AshItem *top = NULL; wchar_t s[64];
    for (int i = 0; i < n; i++) { any |= it[i].flags & (ASH_TRAY | ASH_TRAY_HEAD); if (it[i].kind == ASH_SWITCH && it[i].flags & ASH_TRAY_HEAD) top = &it[i]; }
    if (!any) return;
#define SIGN_OF(i) SIGN[(i) >= 0 && (i) < 10 ? (i) : 0]
    int head_off = top && !top->value;
    plugin_name(id, s, 64); card_on(); head(SIGN_OF(plugin_get(id, PL_ICON)), !wcscmp(s, L"RAM lights") ? tr(s) : s, top ? top->value != 0 : -1, K_PLUGIN, id, PL_ITEM_AT + (top ? top->id : 0), NULL);
    int sign = 0, colors = 0;
    for (int i = 0; i < n; i++) {
        if (it[i].kind == ASH_LINE) sign = it[i].icon;
        if (!(it[i].flags & ASH_TRAY)) continue;
        if (it[i].kind == ASH_SLIDER) slider(SIGN_OF(it[i].icon), it[i].value, (it[i].flags & ASH_FADED) != 0, C_FILL, K_PLUGIN, id, PL_ITEM_AT + it[i].id, it[i].partner ? PL_ITEM_AT + it[i].partner : -1);
        if (it[i].kind == ASH_COLOR) {              // up to eight side by side; a ring marks the one in use
            if (!colors) Y += 4; int x = EDGE + colors * 39; if (colors++ == 8) { colors = 1; Y += 34; x = EDGE; }
            DWORD col = 0xff000000u | (DWORD)it[i].value;
            if (head_off) col = blend(col, C_CARD, 0.62f);
            if (!head_off && (it[i].flags & ASH_MAIN) && !dry) outline(G, (x - 1.5f) * K, (Y - 1.5f) * K, 29 * K, 29 * K, 14.5f * K, 2 * K, C_TEXT);
            box(x + 2, Y + 2, 22, 22, 11, col);
            MultiByteToWideChar(CP_UTF8, 0, it[i].label, -1, s, 64); hint(x - 2, Y - 2, 30, 30, s, NULL);
            hit(x - 2, Y - 2, 30, 30, (Hit){ .what = H_BUTTON, .kind = K_PLUGIN, .id = id, .f = PL_ITEM_AT + it[i].id, .v = it[i].value });
            if (i + 1 == n || it[i + 1].kind != ASH_COLOR || !(it[i + 1].flags & ASH_TRAY)) { Y += 32; colors = 0; }
        }
        if (it[i].kind == ASH_SWITCH) { MultiByteToWideChar(CP_UTF8, 0, it[i].label, -1, s, 64); row_switch(SIGN_OF(sign), s, it[i].value != 0, (Hit){ .what = H_BUTTON, .kind = K_PLUGIN, .id = id, .f = PL_ITEM_AT + it[i].id, .v = !it[i].value }); }
        if (it[i].kind == ASH_BUTTON) { MultiByteToWideChar(CP_UTF8, 0, it[i].label, -1, s, 64); row(SIGN_OF(sign), s, (Hit){ .what = H_BUTTON, .kind = K_PLUGIN, .id = id, .f = PL_ITEM_AT + it[i].id, .v = it[i].value }); }
    }
    card_off();
}
static const wchar_t *scene_sign(int k) {
    static const wchar_t *const SIGN[] = { L"\xE821", L"\xE8B2", L"\xE7FC", L"\xE708", L"\xE706", L"\xE8D6", L"\xE734" };
    return SIGN[k >= 0 && k < 7 ? k : 6];
}
// Scenes: one row showing the active scene, opening the full-panel choice list on click.
static void scenes_card(void) {
    int n = scene_count(), busy = 0, missed = 0, active = 0; if (n < 1) return;
    wchar_t right[64] = L"";
    for (int i = 0; i < n; i++) {
        uint32_t id = scene_id(i);
        if (scene_get(id, SCN_BUSY) == 1) busy = 1;
        if (scene_get(id, SCN_MISSED) > 0) missed = 1;
        if (!active && scene_get(id, SCN_ACTIVE) == 1) { active = 1; scene_name(id, right, 64); }
    }
    if (busy) wcscpy_s(right, 64, tr(L"Setting everything up..."));
    else if (missed && !active) wcscpy_s(right, 64, tr(L"Not everything could be set"));
    card_on();
    lit(PAD + 5, Y, W_PT - 2 * PAD - 10, 36);
    text(F_MINI, C_SOFT, W_PT - EDGE - 12, Y, 12, 36, 2, L"\xE76C");
    hit(PAD + 5, Y, W_PT - 2 * PAD - 10, 36, (Hit){ .what = H_MENU, .kind = K_SCENE, .id = 0, .f = SCN_APPLY });
    if (right[0]) text(F_SMALL, active && !busy ? 0xff8fb8ff : C_SOFT, EDGE + 92, Y, ROOM - 92 - 18, 36, 2, right);
    head(L"\xE81E", tr(L"Scenes"), -1, 0, 0, 0, NULL);
    card_off();
}
// ---- a list of choices, shown in place of the panel
static int of_sound(void) { return pick.kind == K_APP || pick.kind == K_DEVICE; }
static int choice_n(void) { return pick.kind == K_SCENE ? scene_count() : of_sound() ? audio_count(K_DEVICE) + (pick.kind == K_APP) : pick.f == D_RES ? display_get(pick.id, D_RES_N) : pick.f == D_HZ ? display_get(pick.id, D_HZ_N) : pick.f == D_SCALE ? display_get(pick.id, D_SCALE_N) : pick.f == D_INPUT ? display_get(pick.id, D_INPUT_N) : 4; }
static int choice(int i) {                           // rates are listed fastest first
    if (pick.kind == K_SCENE) return (int)scene_id(i);
    if (of_sound()) { int k = i - (pick.kind == K_APP); uint32_t id = k < 0 ? 0 : audio_id(K_DEVICE, k); return id ? audio_get(K_DEVICE, id, A_TAG) : 0; }
    return pick.f == D_ROT ? i : pick.f == D_RES ? display_get(pick.id, D_RES_AT + i) : pick.f == D_HZ ? display_get(pick.id, D_HZ_AT + choice_n() - 1 - i) : pick.f == D_INPUT ? display_get(pick.id, D_INPUT_AT + i) : display_get(pick.id, D_SCALE_AT + i);
}
static int chosen(void) {
    if (pick.kind == K_SCENE) {
        for (int i = 0, n = scene_count(); i < n; i++) { uint32_t id = scene_id(i); if (scene_get(id, SCN_BUSY) == 1 || scene_get(id, SCN_ACTIVE) == 1) return (int)id; }
        return 0;
    }
    uint32_t m; return pick.kind == K_APP ? audio_get(K_APP, pick.id, A_OUT) : pick.kind == K_DEVICE ? (m = out_main()) ? audio_get(K_DEVICE, m, A_TAG) : -1 : display_get(pick.id, pick.f);
}
static void value_name(int f, int v, wchar_t *t) {
    if (f == D_RES) swprintf_s(t, 32, L"%d \x00D7 %d", v >> 16, v & 0xffff); else if (f == D_HZ) swprintf_s(t, 32, L"%d Hz", v);
    else if (f == D_SCALE) swprintf_s(t, 32, L"%d%%", v);
    else if (f == D_INPUT) {
        const wchar_t *nm = v == 1 ? L"VGA 1" : v == 2 ? L"VGA 2" : v == 3 ? L"DVI 1" : v == 4 ? L"DVI 2" : v == 15 ? L"DisplayPort 1" : v == 16 ? L"DisplayPort 2" : v == 17 ? L"HDMI 1" : v == 18 ? L"HDMI 2" : v == 19 ? L"HDMI 3" : v == 20 ? L"HDMI 4" : v == 27 ? L"USB-C" : NULL;
        if (nm) wcscpy_s(t, 32, nm); else swprintf_s(t, 32, tr(L"Input %d"), v);
    } else swprintf_s(t, 32, L"%d\x00B0", (v & 3) * 90);
}
static void scroll(int by) { int most = pick.n - SHOWN; pick.top += by; if (pick.top > most) pick.top = most; if (pick.top < 0) pick.top = 0; }
static void choices(void) {
    wchar_t s[201], t[201]; int now = chosen(), snd = of_sound(), scn = pick.kind == K_SCENE; pick.n = choice_n(); scroll(0);
    if (pick.kind == K_DEVICE || scn) s[0] = 0; else name_of(pick.kind == K_APP ? K_APP : K_DISPLAY, pick.id, s);
    lit(PAD, Y, W_PT - 2 * PAD, 40);
    text(F_SIGN, C_TEXT, EDGE - 2, Y, 24, 40, 1, L"\xE72B");
    text(F_BOLD, C_TEXT, EDGE + 32, Y, 120, 40, 0, tr(scn ? L"Scenes" : snd ? L"Sound output" : pick.f == D_RES ? L"Resolution" : pick.f == D_HZ ? L"Refresh rate" : pick.f == D_SCALE ? L"Scale" : pick.f == D_INPUT ? L"Input source" : L"Rotation"));
    text(F_SMALL, C_SOFT, W_PT - EDGE - 140, Y, 140, 40, 2, s);
    hit(PAD, Y, W_PT - 2 * PAD, 40, (Hit){ .what = H_BACK }); Y += 46;
    card_on(); int shown = pick.n < SHOWN ? pick.n : SHOWN, first = Y, bar = pick.n > shown ? 8 : 0;
    for (int i = pick.top; i < pick.top + shown; i++) {
        int v = choice(i); uint32_t to = snd ? v ? out_at(v) : out_main() : 0;
        if (scn) scene_name((uint32_t)v, t, 201); else if (!snd) value_name(pick.f, v, t); else if (v && to) out_name(to, t); else wcscpy_s(t, 201, tr(L"Default output"));
        float over = hover();
        if (over > 0 || v == now) box(PAD + 6, Y + 1, W_PT - 2 * PAD - 12 - bar, 34, 8, blend(v == now ? C_HOVER : C_CARD, C_WELL, over));
        if (v == now) text(F_SIGN, 0xff8fb8ff, W_PT - EDGE - 20 - bar, Y, 20, 36, 1, L"\xE73E");
        if (scn) text(F_SIGN, v == now ? 0xff8fb8ff : C_TEXT, EDGE - 2, Y, 24, 36, 1, scene_sign(scene_get((uint32_t)v, SCN_ICON)));
        else if (snd) text(F_SIGN, v == now ? 0xff8fb8ff : C_TEXT, EDGE - 2, Y, 24, 36, 1, to ? out_sign(to) : L"\xE7F5");
        text(v == now ? F_BOLD : F_BODY, C_TEXT, (snd || scn) ? EDGE + 32 : EDGE - 2, Y, (snd || scn) ? ROOM - 60 - bar : 180, 36, 0, t);
        hit(PAD + 6, Y, W_PT - 2 * PAD - 12 - bar, 36, (Hit){ .what = H_CHOICE, .v = v }); Y += 36;
    }
    if (pick.n > shown) {                           // how much of the list is in view
        R all = shown * 36 - 8, part = all * shown / pick.n, off = (all - part) * pick.top / (pick.n - shown);
        box(W_PT - PAD - 10, first + 4 + off, 4, part, 2, 0xff8a8f9a);
    }
    card_off(); Y += PAD - 8;
}
// Digits 1..5 correspond to scenes, displays, sound, apps and plugins.
static int valid_order(int value) {
    int seen = 0;
    for (int v = value; v > 0; v /= 10) {
        int part = v % 10;
        if (part < 1 || part > 5 || (seen & (1 << part))) return 12345;
        seen |= 1 << part;
    }
    return seen == 62 ? value : 12345;
}
int panel_order(void) { return valid_order(cfg_int(L"panel_order", 12345)); }

static void displays_section(void) {
    wchar_t s[201], t[64], u[32]; int live = 0;
    for (int i = 0, n = display_count(); i < n; i++) live += display_get(display_id(i), D_ON) == 1;
    for (int i = 0, n = display_count(); i < n && i < 6; i++) {
        uint32_t id = display_id(i); if (!id) continue;
        name_of(K_DISPLAY, id, s); int was = Y; card_on();
        if (display_get(id, D_ON) != 1) { head(L"\xE7F4", s, 0, K_DISPLAY, id, D_ON, L"Off"); card_off(); continue; }
        head(L"\xE7F4", s, display_get(id, D_HDR_OK) == 1 ? display_get(id, D_HDR) == 1 : -1, K_DISPLAY, id, D_HDR, L"HDR");
        int level = display_get(id, D_TRAY_LEVEL); slider(level > 0 ? L"\xE706" : L"\xE708", level, level <= 0, C_FILL, K_DISPLAY, id, D_TRAY_LEVEL, display_allow_zero() ? D_TRAY_LIT : -1);
        int sdr = display_get(id, D_SDR);
        if (sdr >= 0 && display_get(id, D_HDR) == 1) slider(L"SDR", sdr, 0, C_FILL, K_DISPLAY, id, D_SDR, -1);
        uint32_t snd = sound_of(id); if (snd) { int at = wide(F_BOLD, s), most = display_get(id, D_HDR_OK) == 1 ? ROOM - 124 : ROOM - 32; if (at > most - 20) at = most - 20; bars(EDGE + 32 + at + 8, was + 24, K_DEVICE, snd, audio_get(K_DEVICE, snd, A_LEVEL)); }
        int plays = snd && audio_get(K_DEVICE, snd, A_DEFAULT) == 1, quiet = snd && audio_get(K_DEVICE, snd, A_MUTE) == 1;
        if (plays) slider(quiet ? L"\xE74F" : L"\xE767", audio_get(K_DEVICE, snd, A_VOL), quiet, C_FILL, K_DEVICE, snd, A_VOL, A_MUTE);
        int open = open_id == id, size = display_get(id, D_RES), y = Y;
        if (open) {
            slider(L"\xE9CA", display_get(id, D_WARM), 0, 0xffe5a84b, K_DISPLAY, id, D_WARM, -1);
            if (display_get(id, D_VOL) >= 0) { int mm = display_get(id, D_MUTE) == 1; slider(mm ? L"\xE74F" : L"\xE767", display_get(id, D_VOL), mm, C_FILL, K_DISPLAY, id, D_VOL, D_MUTE); }
            if (snd && !plays) row(L"\xE767", L"Play sound here", (Hit){ .what = H_BUTTON, .kind = K_DEVICE, .id = snd, .f = A_DEFAULT, .v = 1 });
            if (display_get(id, D_INPUT) > 0 && display_get(id, D_INPUT_N) > 0) { value_name(D_INPUT, display_get(id, D_INPUT), u); row_value(L"\xE71B", L"Input source", u, (Hit){ .what = H_MENU, .id = id, .f = D_INPUT }); }
            value_name(D_RES, size, u); row_value(L"\xE740", L"Resolution", u, (Hit){ .what = H_MENU, .id = id, .f = D_RES });
            value_name(D_HZ, display_get(id, D_HZ), u); row_value(L"\xE72C", L"Refresh rate", u, (Hit){ .what = H_MENU, .id = id, .f = D_HZ });
            if (display_get(id, D_SCALE) > 0) { value_name(D_SCALE, display_get(id, D_SCALE), u); row_value(L"\xE8E9", L"Scale", u, (Hit){ .what = H_MENU, .id = id, .f = D_SCALE }); }
            value_name(D_ROT, display_get(id, D_ROT), u); row_value(L"\xE7AD", L"Rotation", u, (Hit){ .what = H_MENU, .id = id, .f = D_ROT });
            if (display_get(id, D_PRIMARY) != 1) row(L"\xE734", L"Make main display", (Hit){ .what = H_BUTTON, .kind = K_DISPLAY, .id = id, .f = D_PRIMARY, .v = 1 });
            if (live > 1) row(L"\xE7E8", L"Turn off display", (Hit){ .what = H_BUTTON, .kind = K_DISPLAY, .id = id, .f = D_ON, .v = 0 });
            y = Y;
        }
        swprintf_s(t, 64, L"%d \x00D7 %d, %d Hz", size >> 16, size & 0xffff, display_get(id, D_HZ));
        lit(PAD + 5, y, W_PT - 2 * PAD - 10, 30);
        text(F_SMALL, C_SOFT, EDGE + 32, y, 220, 30, 0, open ? tr(L"Show less") : t); text(F_MINI, C_SOFT, W_PT - EDGE - 16, y, 16, 30, 2, open ? L"\xE70E" : L"\xE70D");
        hit(PAD + 5, y, W_PT - 2 * PAD - 10, 30, (Hit){ .what = H_MORE, .id = id }); Y = y + 28; card_off();
    }
}
static void sound_section(uint32_t out, int joined, int apps) {
    wchar_t s[201];
    uint32_t mic = 0;
    for (int i = 0, n = audio_count(K_MIC); i < n && !mic; i++) if (audio_get(K_MIC, audio_id(K_MIC, i), A_DEFAULT) == 1) mic = audio_id(K_MIC, i);
    if (out || mic || apps) {
        card_on();
        if (out) {                                  // the whole line opens the list
            out_name(out, s); lit(PAD + 5, Y, W_PT - 2 * PAD - 10, 36); text(F_MINI, C_SOFT, W_PT - EDGE - 12, Y, 12, 36, 2, L"\xE76C");
            hit(PAD + 5, Y, W_PT - 2 * PAD - 10, 36, (Hit){ .what = H_MENU, .kind = K_DEVICE, .id = out, .f = A_DEFAULT }); text(F_SMALL, C_SOFT, EDGE + 92, Y, ROOM - 92 - 18, 36, 2, s); bars(EDGE + 32 + wide(F_BOLD, tr(L"Sound")) + 8, Y + 18, K_DEVICE, out, audio_get(K_DEVICE, out, A_LEVEL)); head(out_sign(out), tr(L"Sound"), -1, 0, 0, 0, NULL);
        }
        if (out && !joined) { int m = audio_get(K_DEVICE, out, A_MUTE) == 1; slider(m ? L"\xE74F" : L"\xE767", audio_get(K_DEVICE, out, A_VOL), m, C_FILL, K_DEVICE, out, A_VOL, A_MUTE); }
        for (int i = 0, n = audio_count(K_DEVICE), k = 0; i < n && k < 3; i++) { // other outputs, only while something plays on them
            uint32_t o = audio_id(K_DEVICE, i); int v = o && o != out ? audio_get(K_DEVICE, o, A_LEVEL) : 0; if (v <= 0) continue;
            k++; out_name(o, s); text(F_SIGN, C_SOFT, EDGE - 2, Y, 24, 30, 1, out_sign(o)); text(F_BODY, C_TEXT, EDGE + 32, Y, ROOM - 32 - 24, 30, 0, s); bars(W_PT - EDGE - 13, Y + 15, K_DEVICE, o, v); Y += 30;
        }
        if (mic) {
            if (out) { box(EDGE, Y + 4, ROOM, 1, 0, 0xff3b3e45); text(F_SMALL, C_SOFT, EDGE + 32, Y + 8, ROOM - 32, 18, 0, tr(L"Microphone")); Y += 24; }
            int off = audio_get(K_MIC, mic, A_MUTE) == 1; slider(off ? L"\xF781" : L"\xE720", audio_get(K_MIC, mic, A_VOL), off, C_FILL, K_MIC, mic, A_VOL, A_MUTE);
        }
        card_off();
    }
}
static void apps_section(int apps) {
    wchar_t s[201], t[64];
    uint32_t out = out_main();
    if (apps) {
        // As many as this screen has room for below the other cards.
        int room = (tall - 640) / 36, few = room < 2 ? 2 : room > 3 ? 3 : room, open = open_id == APPS; if (room < 4) room = 4;
        if (few + 1 == apps) few = apps;            // no "1 more"
        int shown = open ? room : few; if (shown > apps) shown = apps;
        card_on(); head(L"\xE71D", tr(L"Apps"), -1, 0, 0, 0, NULL);
        for (int i = 0; i < shown; i++) {
            uint32_t id = audio_id(K_APP, i); if (!id) continue;
            int tag = audio_get(K_APP, id, A_OUT); uint32_t to = tag > 0 ? out_at(tag) : 0, at = audio_get(K_APP, id, A_LEVEL) > 0 ? out_at(audio_get(K_APP, id, A_ON)) : 0;
            if (!at) at = to ? to : out;            // where it is heard now, or where it will be
            wchar_t on[201]; if (at) out_name(at, on); else wcscpy_s(on, 201, tr(L"Default output"));
            name_of(K_APP, id, s); app_row(id, s, tag < 0 ? NULL : at ? out_sign(at) : L"\xE7F5", on, to != 0);
        }
        if (apps > few) {
            swprintf_s(t, 64, tr(L"%d more"), apps - few); lit(PAD + 5, Y, W_PT - 2 * PAD - 10, 30);
            text(F_SMALL, C_SOFT, EDGE + 32, Y, 220, 30, 0, open ? tr(L"Show less") : t); text(F_MINI, C_SOFT, W_PT - EDGE - 16, Y, 16, 30, 2, open ? L"\xE70E" : L"\xE70D");
            hit(PAD + 5, Y, W_PT - 2 * PAD - 10, 30, (Hit){ .what = H_MORE, .id = APPS }); Y += 28;
        }
        card_off();
    }
}

static int unfolded, panel_scroll, overflow, confirming;
static int panel_sections(void) {
    return ~(cfg_int(L"panel_hidden", 0) | (cfg_int(L"panel_folded", 0) & ~unfolded)) & 31;
}
static int needs_meters(int menu, int sections) {
    return !menu && (sections & (2 | 4 | 8)) != 0; // display speakers, Sound or Apps
}
// Coalesce worker publications on the panel thread. Never touch layout from a worker.
#define WM_PANEL_DIRTY (WM_APP + 31)
static PVOID volatile subscriber;
static volatile LONG posted;
void panel_dirty(void) {
    HWND h = InterlockedCompareExchangePointer(&subscriber, NULL, NULL);
    if (h && !InterlockedExchange(&posted, 1) && !PostMessageW(h, WM_PANEL_DIRTY, 0, 0))
        InterlockedExchange(&posted, 0);
}
static int checking, playing_meter;
static void check_later(HWND h) {
    if (!checking) checking = SetTimer(h, 1, 400, NULL) != 0;
}
static void watch_panel(HWND h) {
    int sections = panel_sections();
    audio_panel_watch(needs_meters(pick.f, sections));
    display_watch(1, pick.f ? pick.kind == K_DISPLAY : (sections & 2) != 0);
    // Only countdowns and visible third-party plugin controls still need a clock.
    if (display_get(0, D_REVERT) > 0) check_later(h);
    int scenes = pick.f ? pick.kind == K_SCENE : (sections & 1) != 0;
    if ((!pick.f && (sections & 16)) || (scenes && scene_uses_plugins()))
        for (int i = 0; i < plugin_count(); i++)
            if (plugin_get(plugin_id(i), PL_STATE) == PLUG_ON) { check_later(h); break; }
}
static uint32_t mix_panel(uint32_t stamp, uint32_t value) { return stamp * 16777619u ^ value; }
static uint32_t mix_name(uint32_t stamp, int kind, uint32_t id) {
    wchar_t name[201];
    if (kind == K_SCENE) scene_name(id, name, _countof(name));
    else name_of(kind, id, name);
    for (int i = 0; name[i]; ++i) stamp = mix_panel(stamp, name[i]);
    return mix_panel(stamp, id);
}
static uint32_t panel_stamp(void) {
    playing_meter = 0;
    int sections = panel_sections();
    uint32_t stamp = mix_panel(lang_now(), display_get(0, D_REVERT));
    if (pick.f) {
        stamp = mix_panel(mix_panel(stamp, pick.kind), pick.f);
        stamp = mix_panel(stamp, chosen());
        if (pick.kind == K_APP || pick.kind == K_DISPLAY) stamp = mix_name(stamp, pick.kind, pick.id);
        int n = choice_n();
        for (int i = 0; i < n; ++i) {
            int value = choice(i);
            stamp = mix_panel(stamp, value);
            if (pick.kind == K_SCENE) {
                stamp = mix_name(stamp, K_SCENE, value);
                stamp = mix_panel(stamp, scene_get(value, SCN_ICON));
            } else if (of_sound() && value) {
                uint32_t id = audio_id(K_DEVICE, i - (pick.kind == K_APP));
                stamp = mix_name(stamp, K_DEVICE, id);
                stamp = mix_panel(stamp, audio_get(K_DEVICE, id, A_FORM));
            }
        }
        if (pick.kind == K_DISPLAY) stamp = mix_panel(stamp, display_get(pick.id, D_ON));
        return stamp;
    }
    stamp = mix_panel(mix_panel(stamp, panel_order()), sections);
    stamp = mix_panel(stamp, cfg_int(L"panel_hidden", 0));
    int folded = cfg_int(L"panel_folded", 0);
    stamp = mix_panel(stamp, folded);
    if (folded & 1) stamp = mix_panel(stamp, scene_count() > 0);
    if (folded & 2) stamp = mix_panel(stamp, display_count() > 0);
    if (folded & 4) stamp = mix_panel(stamp, audio_count(K_DEVICE) + audio_count(K_MIC) > 0);
    if (folded & 8) stamp = mix_panel(stamp, audio_count(K_APP) > 0);
    stamp = mix_panel(stamp, display_allow_zero());
    if (sections & 1) for (int i = 0, n = scene_count(); i < n; ++i) {
        uint32_t id = scene_id(i);
        stamp = mix_name(stamp, K_SCENE, id);
        for (int f = SCN_ICON; f <= SCN_MISSED; ++f) stamp = mix_panel(stamp, scene_get(id, f));
    }
    if (sections & 2) for (int i = 0, n = display_count(); i < n; ++i) {
        uint32_t id = display_id(i);
        stamp = mix_name(stamp, K_DISPLAY, id);
        const int fields[] = { D_ON, D_HDR_OK, D_HDR, D_TRAY_LEVEL, D_SDR, D_RES, D_HZ, D_WARM,
            D_VOL, D_MUTE, D_INPUT, D_INPUT_N, D_ROT, D_SCALE, D_PRIMARY };
        for (int j = 0; j < _countof(fields); ++j) stamp = mix_panel(stamp, display_get(id, fields[j]));
    }
    if (needs_meters(0, sections)) {
        const int kinds[] = { K_DEVICE, K_APP, K_MIC };
        for (int k = 0; k < _countof(kinds); ++k) {
            int kind = kinds[k];
            if ((kind == K_APP && !(sections & 8)) || (kind == K_MIC && !(sections & 4))) continue;
            for (int i = 0, n = audio_count(kind); i < n; ++i) {
                uint32_t id = audio_id(kind, i);
                stamp = kind == K_MIC ? mix_panel(stamp, id) : mix_name(stamp, kind, id);
                if (kind == K_DEVICE) stamp = mix_panel(stamp, audio_get(kind, id, A_FORM));
                stamp = mix_panel(stamp, audio_get(kind, id, A_VOL));
                stamp = mix_panel(stamp, audio_get(kind, id, A_MUTE));
                stamp = mix_panel(stamp, audio_get(kind, id, kind == K_APP ? A_OUT : A_DEFAULT));
                if (kind != K_MIC) {
                    int active = audio_get(kind, id, A_LEVEL) > 0;
                    // Playback can move between two already-active outputs. The row's
                    // route icon and tooltip are outside the animated rectangles.
                    if (active && kind == K_APP) stamp = mix_panel(stamp, audio_get(kind, id, A_ON));
                    playing_meter |= active;
                    stamp = mix_panel(stamp, active);
                }
            }
        }
    }
    if ((sections | folded) & 16) for (int i = 0, n = plugin_count(); i < n; ++i) {
        uint32_t id = plugin_id(i);
        stamp = mix_panel(stamp, id);
        int state = plugin_get(id, PL_STATE);
        stamp = mix_panel(stamp, state);
        if (state != PLUG_ON || !(sections & 16)) continue;
        static AshItem items[MAX_ITEMS];
        int count = plugin_items(id, items, MAX_ITEMS);
        for (int j = 0; j < count; ++j) if (items[j].flags & (ASH_TRAY | ASH_TRAY_HEAD)) {
            stamp = mix_panel(stamp, items[j].kind);
            stamp = mix_panel(stamp, items[j].icon);
            stamp = mix_panel(stamp, items[j].partner);
            for (const char *s = items[j].label; *s; ++s) stamp = mix_panel(stamp, (uint8_t)*s);
            stamp = mix_panel(stamp, items[j].id);
            stamp = mix_panel(stamp, items[j].flags);
            stamp = mix_panel(stamp, items[j].value);
        }
    }
    return stamp;
}
static uint32_t last_stamp;
static int panel_changed(uint32_t stamp) {
    int changed = last_stamp != stamp;
    last_stamp = stamp;
    return changed;
}
static void sections(void) {
    static const wchar_t *names[] = { L"Scenes", L"Displays", L"Sound", L"Apps", L"Plugins" };
    int order = panel_order(), hidden = cfg_int(L"panel_hidden", 0);
    int folded = cfg_int(L"panel_folded", 0), closed = folded & ~unfolded;
    int apps = audio_count(K_APP); if (apps > 12) apps = 12;
    int plugins = 0;
    for (int i = 0; i < plugin_count(); i++) plugins |= plugin_get(plugin_id(i), PL_STATE) == PLUG_ON;
    int available[] = { scene_count(), display_count(), audio_count(K_DEVICE) + audio_count(K_MIC), apps, plugins };
    for (int place = 10000; place; place /= 10) {
        int index = order / place % 10 - 1, bit = 1 << index;
        if (!available[index] || (hidden & bit)) continue;
        if (folded & bit) {
            card_on();
            row(closed & bit ? L"\xE70D" : L"\xE70E", names[index], (Hit){ .what = H_FOLD, .v = bit });
            card_off();
            if (closed & bit) continue;
        }
        switch (bit) {
        case 1: scenes_card(); break;
        case 2: displays_section(); break;
        case 4: {
            // Output controls follow the monitor when its card is visible,
            // independent of section order.
            uint32_t out = out_main();
            int joined = 0;
            if (out && !((hidden | closed) & 2)) {
                for (int i = 0; i < display_count() && i < 6; i++) {
                    uint32_t id = display_id(i);
                    if (display_get(id, D_ON) == 1 && sound_of(id) == out) { joined = 1; break; }
                }
            }
            sound_section(out, joined, apps);
            break;
        }
        case 8: apps_section(apps); break;
        case 16:
            for (int i = 0; i < plugin_count(); i++) {
                uint32_t id = plugin_id(i);
                if (plugin_get(id, PL_STATE) == PLUG_ON) plugin_card(id);
            }
            break;
        }
    }
}
static void layout(void) {
    wchar_t s[201]; hn = card_n = 0; Y = PAD; int left = display_get(0, D_REVERT);
    if (!left && pick.f && (pick.kind == K_SCENE ? scene_count() > 0 : pick.kind == K_DEVICE ? audio_count(K_DEVICE) > 0 : pick.kind == K_APP ? audio_get(K_APP, pick.id, A_OUT) >= 0 : display_get(pick.id, D_ON) == 1)) { choices(); return; }
    pick.f = 0;
    if (left && !confirming) panel_scroll = 0;
    confirming = left > 0;
    Y -= panel_scroll;
    if (left > 0) {
        card_on(); swprintf_s(s, 201, tr(L"Keep this layout? Going back in %d s"), left); head(L"\xE7BA", s, -1, 0, 0, 0, NULL); Y += 2;
        push(EDGE, (ROOM - 8) / 2, L"Go back", 0, (Hit){ .what = H_BUTTON, .kind = K_DISPLAY, .f = D_KEEP, .v = 0 });
        push(EDGE + (ROOM + 8) / 2, (ROOM - 8) / 2, L"Keep", 1, (Hit){ .what = H_BUTTON, .kind = K_DISPLAY, .f = D_KEEP, .v = 1 }); Y += 36; card_off();
    }
    sections();
    lit(PAD, Y, W_PT - 2 * PAD - 44, 36); text(F_SIGN, C_SOFT, EDGE - 2, Y, 24, 36, 1, L"\xE8A7"); text(F_BODY, C_TEXT, EDGE + 32, Y, 200, 36, 0, tr(L"Open AshlarDisplay"));
    hit(PAD, Y, W_PT - 2 * PAD - 44, 36, (Hit){ .what = H_OPEN });
    lit(W_PT - PAD - 40, Y, 40, 36); text(F_SIGN, C_SOFT, W_PT - PAD - 40, Y, 40, 36, 1, L"\xE7E8"); hint(W_PT - PAD - 40, Y, 40, 36, L"Quit AshlarDisplay", NULL); hit(W_PT - PAD - 40, Y, 40, 36, (Hit){ .what = H_QUIT });
    Y += 36 + PAD - 2;
    // A tall configuration must still leave every section reachable.
    int total = Y + panel_scroll, limit = tall > 120 ? tall - 20 : 100;
    overflow = total > limit ? total - limit : 0;
    if (panel_scroll > overflow) panel_scroll = overflow;
    Y = total - overflow;
    if (overflow) {
        int height = limit * limit / total;
        box(W_PT - 6, panel_scroll * (limit - height) / overflow, 3, height, 1, C_SOFT);
    }
}
static void place(HWND h) {                         // keeps the bottom edge still when the height changes
    static int last; RECT r; GetWindowRect(h, &r);
    MONITORINFO mi = { .cbSize = sizeof mi }; if (GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi)) tall = (int)((mi.rcWork.bottom - mi.rcWork.top) / K);
    dry = 1; layout(); dry = 0; int w = (int)(W_PT * K), t = (int)(Y * K);
    if (r.right - r.left == w && r.bottom - r.top == t && last == t) return;
    if (!still && r.right - r.left == w) {           // grows and shrinks a step per frame
        int now = r.bottom - r.top, d = t - now, go = (int)(d * pace); if (!go) go = d > 0 ? 1 : d < 0 ? -1 : 0;
        if (d > 2 || d < -2) { t = now + go; moving = 1; }
    }
    last = t; int low = r.top + r.bottom > mi.rcWork.top + mi.rcWork.bottom;
    SetWindowPos(h, NULL, r.left, low ? r.bottom - t : r.top, w, t, SWP_NOZORDER | SWP_NOACTIVATE);
}
static ULONGLONG shown_at; static int seat; static float opened = 1;
// A keyboard, wheel or hover repaint can start motion between timer ticks.
// Arm the timer once, even when mouse events arrive faster than the frame rate.
static int animating;
static void frame_done(HWND h) {
    int want = !still && (moving || opened < 1) && IsWindowVisible(h);
    if (want && !animating) animating = SetTimer(h, 2, 10, NULL) != 0;
    else if (!want && animating) { KillTimer(h, 2); animating = 0; }
}
static void step(HWND h) {                          // one animation frame
    static LARGE_INTEGER was, hz; LARGE_INTEGER n; QueryPerformanceCounter(&n); if (!hz.QuadPart) QueryPerformanceFrequency(&hz);
    float dt = was.QuadPart ? (float)(n.QuadPart - was.QuadPart) / (float)hz.QuadPart : 0.016f; was = n; if (dt > 0.05f) dt = 0.016f;
    pace = 1 - expf(-dt / 0.055f); moving = 0;
    if (opened < 1) {                               // fades in while rising into place
        float t = still ? 1 : (float)(GetTickCount64() - shown_at) / 170.0f; opened = t >= 1 ? 1 : 1 - (1 - t) * (1 - t) * (1 - t);
        RECT r; GetWindowRect(h, &r); SetLayeredWindowAttributes(h, 0, (BYTE)(255 * opened + 0.5f), LWA_ALPHA);
        SetWindowPos(h, NULL, r.left, seat + (int)(14 * K * (1 - opened)), 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE); if (opened < 1) moving = 1;
    } else if (drag < 0) place(h);
    InvalidateRect(h, NULL, FALSE); UpdateWindow(h); frame_done(h);
}
static int current_slider(void) {
    if (drag < 0 || drag >= hn) return 0;
    Hit a = hits[drag];
    return a.what == H_SLIDER && a.kind == held_slider.kind && a.id == held_slider.id && a.f == held_slider.f;
}
static int brightness_slider(Hit a) {
    return a.kind == K_DISPLAY && (a.f == D_TRAY_LEVEL || a.f == D_SDR);
}
static int sdr_slider(Hit a) {
    return a.kind == K_DISPLAY && a.f == D_SDR;
}
static RECT track_rect(Hit a) {
    RECT r = a.r;
    r.left -= 1;
    r.right = (LONG)((W_PT - EDGE) * K) + 1;
    return r;
}
// Use the last layout for a drag. A larger invalidation (including resize,
// sync, mute state or a timer) always goes through the full painter.
static int paint_track(HDC dc, RECT dirty) {
    if (!current_slider() || !brightness_slider(held_slider) || IsRectEmpty(&dirty)) return 0;
    Hit a = hits[drag];
    RECT r = track_rect(a);
    if (!EqualRect(&dirty, &r)) return 0;
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC buf = CreateCompatibleDC(dc);
    HBITMAP bitmap = CreateCompatibleBitmap(dc, w, h);
    if (!buf || !bitmap) { if (buf) DeleteDC(buf); if (bitmap) DeleteObject(bitmap); return 0; }
    HGDIOBJ old = SelectObject(buf, bitmap);
    RECT local = {0, 0, w, h};
    SetDCBrushColor(buf, RGB(0x2b, 0x2d, 0x32));
    FillRect(buf, &local, GetStockObject(DC_BRUSH));
    said_n = 0;
    GdipCreateFromHDC(buf, &G); GdipSetSmoothingMode(G, 4);
    GdipTranslateWorldTransform(G, (R)-r.left, (R)-r.top, 0);
    slider_track(a.track_y, drag_v, a.f == D_TRAY_LEVEL && drag_v == 0, C_FILL, drag_v / 100.0f);
    GdipFlush(G, 1); GdipDeleteGraphics(G);
    OffsetRect(&said[0].r, -r.left, -r.top);
    text_out(buf, &local);
    BitBlt(dc, r.left, r.top, w, h, buf, 0, 0, SRCCOPY);
    SelectObject(buf, old); DeleteObject(bitmap); DeleteDC(buf);
    return 1;
}
// Cache just the pixels behind the bars, before the GDI text pass. Replay
// intersecting labels on top so ellipses and long device names stay intact.
static HDC tiles;
static HBITMAP tile_bitmap;
static HGDIOBJ tile_old;
static int pitch;
static void discard_tiles(void) {
    if (tiles) {
        if (tile_old) SelectObject(tiles, tile_old);
        DeleteDC(tiles);
    }
    if (tile_bitmap) DeleteObject(tile_bitmap);
    tiles = NULL; tile_bitmap = NULL; tile_old = NULL;
    pitch = 0;
}
static int cache_tiles(HDC dc, RECT client) {
    int size = (int)ceilf(18 * K) + 4;
    if (size != pitch) {
        discard_tiles();
        tiles = CreateCompatibleDC(dc);
        tile_bitmap = CreateCompatibleBitmap(dc, size, size * (1 + _countof(meters)));
        if (!tiles || !tile_bitmap || !(tile_old = SelectObject(tiles, tile_bitmap))) {
            discard_tiles(); return 0;
        }
        pitch = size;
    }
    for (int i = 0; i < meter_count; i++) {
        Meter *m = &meters[i];
        RECT r = { (LONG)(m->x * K) - 2, (LONG)(m->y * K - 7 * K) - 2,
            (LONG)ceilf((m->x + 13) * K) + 2, (LONG)ceilf((m->y + 7) * K) + 2 };
        if (m->level <= 0 || !IntersectRect(&m->rect, &r, &client)) continue;
        r = m->rect;
        if (!BitBlt(tiles, 0, (i + 1) * pitch, r.right - r.left, r.bottom - r.top, dc, r.left, r.top, SRCCOPY)) return 0;
    }
    return 1;
}
static R bar_time(void) { return still ? 0 : (R)(GetTickCount64() % 60000) / 1000.0f; }
static int paint_meters(HDC dc, R t) {
    for (int i = 0; i < meter_count; i++) {
        Meter m = meters[i];
        RECT r = m.rect;
        if (m.level <= 0 || IsRectEmpty(&r)) continue;
        int w = r.right - r.left, h = r.bottom - r.top;
        // First tile is scratch. Use the exact fractional coordinates of the full pass.
        if (!BitBlt(tiles, 0, 0, w, h, tiles, 0, (i + 1) * pitch, SRCCOPY)) return 0;
        if (GdipCreateFromHDC(tiles, &G)) return 0;
        GdipSetSmoothingMode(G, 4);
        GdipTranslateWorldTransform(G, (R)-r.left, (R)-r.top, 0);
        draw_bars(m.x, m.y, m.level, t);
        GdipFlush(G, 1); GdipDeleteGraphics(G);
        SetViewportOrgEx(tiles, -r.left, -r.top, NULL);
        text_out(tiles, &r);
        SetViewportOrgEx(tiles, 0, 0, NULL);
        if (!BitBlt(dc, r.left, r.top, w, h, tiles, 0, 0, SRCCOPY)) return 0;
    }
    return 1;
}
static int tick_meters(HWND h) {
    if (!tiles || still || animating || drag >= 0 || *tip || GetUpdateRect(h, NULL, FALSE)) return 0;
    for (int i = 0; i < meter_count; i++) {
        Meter *m = &meters[i];
        int level = audio_get(m->kind, m->id, A_LEVEL);
        if ((level > 0) != (m->level > 0)) return 0; // label weight or row visibility changed
        m->level = level;
    }
    for (int i = 0; i < meter_count; i++) if (!IsRectEmpty(&meters[i].rect))
        InvalidateRect(h, &meters[i].rect, FALSE);
    meter_frame = 1;
    UpdateWindow(h);
    meter_frame = 0;
    return 1;
}
static void paint(HWND h) {
    PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps); RECT c; GetClientRect(h, &c);
    if (meter_frame && paint_meters(dc, bar_time())) { EndPaint(h, &ps); return; }
    if (paint_track(dc, ps.rcPaint)) { discard_tiles(); EndPaint(h, &ps); return; }
    HDC D = CreateCompatibleDC(dc); HBITMAP b = CreateCompatibleBitmap(dc, c.right, c.bottom); HGDIOBJ o = SelectObject(D, b);
    HBRUSH bg = CreateSolidBrush(RGB(0x1c, 0x1d, 0x20)); FillRect(D, &c, bg); DeleteObject(bg);
    dry = 1; layout(); dry = 0; said_n = 0; *tip = 0; dancing = meter_count = 0; // measures the cards
    GdipCreateFromHDC(D, &G); GdipSetSmoothingMode(G, 4); layout(); GdipFlush(G, 1); GdipDeleteGraphics(G); GdiFlush();
    if (!dancing || still || *tip || !cache_tiles(D, c)) discard_tiles();
    if (dancing) {
        GdipCreateFromHDC(D, &G); GdipSetSmoothingMode(G, 4);
        R t = bar_time();
        for (int i = 0; i < meter_count; i++) if (meters[i].level > 0)
            draw_bars(meters[i].x, meters[i].y, meters[i].level, t);
        GdipFlush(G, 1); GdipDeleteGraphics(G);
    }
    text_out(D, &c); tip_out(D, &c); BitBlt(dc, 0, 0, c.right, c.bottom, D, 0, 0, SRCCOPY);
    SelectObject(D, o); DeleteObject(b); DeleteDC(D); EndPaint(h, &ps);
    frame_done(h);
    if (IsWindowVisible(h)) {
        watch_panel(h);
        if (dancing && !still) SetTimer(h, 4, 70, NULL);
        else KillTimer(h, 4);
    }
}
static int at(int x, int y) { POINT p = { x, y }; for (int i = 0; i < hn; i++) if (PtInRect(&hits[i].r, p)) return i; return -1; }
static void apply(Hit a, int v) {
    if (a.kind == K_DISPLAY) display_set(a.id, a.f, v); else if (a.kind == K_DEVICE || a.kind == K_APP || a.kind == K_MIC) audio_set(a.kind, a.id, a.f, v);
    else if (a.kind == K_SCENE) scene_set(a.id, a.f, v);
    else if (a.kind == K_PLUGIN) plugin_set(a.id, a.f - PL_ITEM_AT, v);
}
static void slide(int x) {
    // An HDR change can remove a row mid-drag. Never send its value to the next slider.
    Hit a = held_slider;
    if (!current_slider()) return;
    R w = a.r.right - a.r.left - 16 * K; int v = (int)((x - a.r.left - 8 * K) * 100 / w + 0.5f);
    if (a.kind == K_DISPLAY && a.f == D_TRAY_LEVEL && v < 1 && !display_allow_zero()) v = 1;
    v = v < 0 ? 0 : v > 100 ? 100 : v;
    if (v == drag_v) return;
    int local = brightness_slider(a) && (a.f == D_SDR || (!cfg_int(L"sync", 0) && v > 0 && drag_v > 0));
    drag_v = v;
    // SDR sets a Windows display property. Preview it locally until mouse-up.
    if (!sdr_slider(a)) apply(a, v);
    if (brightness_slider(a)) ease_set(key_of(a.kind, a.id, a.f), v / 100.0f);
    RECT r = track_rect(hits[drag]);
    InvalidateRect(win, local ? &r : NULL, FALSE);
}
static void hide(void) { if (IsWindowVisible(win)) { closed_at = GetTickCount64(); InterlockedExchangePointer(&subscriber, NULL); checking = 0; display_watch(1, 0); drag = -1; KillTimer(win, 1); KillTimer(win, 2); KillTimer(win, 3); KillTimer(win, 4); animating = moving = 0; ShowWindow(win, SW_HIDE); audio_panel_watch(0); discard_tiles(); release_fonts(); } }
static void choose(Hit a) {                         // opens the list with the current value in view
    pick.kind = a.kind; pick.id = a.id; pick.f = a.f; pick.n = choice_n(); pick.top = 0; int now = chosen();
    for (int i = 0; i < pick.n; i++) if (choice(i) == now) scroll(i - SHOWN / 2);
    clear_hover(); focus = 0; step(win);
}
static void back(void) { pick.f = 0; clear_hover(); focus = 0; step(win); }
static void act(int i) {
    Hit a = hits[i];
    if (a.what == H_MENU) { choose(a); return; }
    if (a.what == H_BACK) { back(); return; }
    if (a.what == H_CHOICE) {
        uint32_t to;
        if (pick.kind == K_SCENE) scene_set((uint32_t)a.v, SCN_APPLY, 1);
        else if (a.v == chosen()) { } else if (pick.kind == K_APP) audio_set(K_APP, pick.id, A_OUT, a.v);
        else if (pick.kind == K_DEVICE) { if ((to = out_at(a.v))) audio_set(K_DEVICE, to, A_DEFAULT, 1); } else display_set(pick.id, pick.f, a.v);
        back(); return;
    }
    if (a.what == H_FOLD) { unfolded ^= a.v; clear_hover(); step(win); return; }
    if (a.what == H_MORE) { open_id = open_id == a.id ? 0 : a.id; clear_hover(); step(win); return; }
    if (a.what == H_OPEN) { hide(); tray_show_main(); } else if (a.what == H_QUIT) { hide(); tray_quit(); }
    else if (a.what != H_SLIDER) { apply(a, a.v); step(win); }
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
    switch (m) {
    case WM_PAINT: paint(h); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) hide(); return 0;
    case WM_SETTINGCHANGE:
        if (IsWindowVisible(h) && still != reduced_motion()) {
            still = !still;
            if (still) KillTimer(h, 4);
            step(h);
        }
        return 0;
    case WM_PANEL_DIRTY:
        InterlockedExchange(&posted, 0);
        if (IsWindowVisible(h)) check_later(h);
        return 0;
    case WM_TIMER:
        if (!IsWindowVisible(h)) return 0;
        if (wp == 1) {
            if (checking) { KillTimer(h, 1); checking = 0; }
            if (animating || drag >= 0) { check_later(h); return 0; }
            watch_panel(h);
        }
        if (wp == 4 && tick_meters(h)) return 0;
        if (wp == 3 || wp == 4) { KillTimer(h, wp); InvalidateRect(h, NULL, FALSE); return 0; }
        if (wp == 2 || (wp == 1 && panel_changed(panel_stamp()))) step(h);
        if (wp == 1 && playing_meter) check_later(h);
        return 0;
    case WM_LBUTTONDOWN: { int i = at(x, y); keys = 0; if (i >= 0 && hits[i].what == H_SLIDER) { drag = i; held_slider = hits[i]; drag_v = hits[i].v; SetCapture(h); slide(x); } return 0; }
    case WM_MOUSEMOVE: {
        if (drag >= 0) { slide(x); return 0; }
        int i = at(x, y); if (i != hot) { hot = i; hot_at = GetTickCount64(); SetTimer(h, 3, TIP_MS + 20, NULL); InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT t = { sizeof t, TME_LEAVE, h, 0 }; TrackMouseEvent(&t); return 0;
    }
    case WM_MOUSEWHEEL: {
        static int turn;
        if (!pick.f) {
            POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(h, &pt);
            int i = at(pt.x, pt.y);
            if (drag >= 0) return 0;
            if (i < 0 || hits[i].what != H_SLIDER) {
                if (overflow) {
                    panel_scroll -= GET_WHEEL_DELTA_WPARAM(wp) * 54 / WHEEL_DELTA;
                    if (panel_scroll < 0) panel_scroll = 0;
                    if (panel_scroll > overflow) panel_scroll = overflow;
                    clear_hover(); InvalidateRect(h, NULL, FALSE);
                }
                return 0;
            }
            static int wheel, last_kind, last_field; static uint32_t last_id;
            Hit a = hits[i];
            int audio = (a.kind == K_DEVICE || a.kind == K_MIC || a.kind == K_APP) && a.f == A_VOL;
            if (!audio && !(a.kind == K_DISPLAY && (a.f == D_TRAY_LEVEL || a.f == D_SDR || a.f == D_VOL))) return 0;
            if (a.kind != last_kind || a.id != last_id || a.f != last_field) {
                wheel = 0; last_kind = a.kind; last_id = a.id; last_field = a.f;
            }
            wheel += GET_WHEEL_DELTA_WPARAM(wp);
            int steps = wheel / WHEEL_DELTA; wheel %= WHEEL_DELTA;
            if (steps) {
                int v = audio ? audio_get(a.kind, a.id, a.f) : display_get(a.id, a.f);
                if (v < 0) return 0;
                int next = v + steps;
                if (next < 0) next = 0;
                if (next > 100) next = 100;
                if (next != v) { apply(a, next); InvalidateRect(h, NULL, FALSE); }
            }
            return 0;
        }
        turn += GET_WHEEL_DELTA_WPARAM(wp); int by = turn / 40; turn -= by * 40; if (by) { scroll(-by); InvalidateRect(h, NULL, FALSE); } return 0;
    }
    case WM_MOUSELEAVE: hot = -1; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONUP:
        if (drag >= 0) {
            if (brightness_slider(held_slider)) slide(x);
            if (sdr_slider(held_slider) && current_slider() && drag_v != held_slider.v)
                apply(held_slider, drag_v);
            drag = -1; ReleaseCapture(); InvalidateRect(h, NULL, FALSE);
        } else { int i = at(x, y); if (i >= 0) act(i); }
        return 0;
    case WM_CAPTURECHANGED:
        if (drag >= 0 && sdr_slider(held_slider)) InvalidateRect(h, NULL, FALSE);
        drag = -1;
        return 0;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, hot >= 0 ? IDC_HAND : IDC_ARROW)); return TRUE;
    case WM_KEYDOWN: {
        if (wp == VK_ESCAPE) { if (pick.f) back(); else hide(); return 0; }
        if (pick.f && hn > 1) {                     // arrows run through the whole list, not just what shows
            if (wp == VK_DOWN && keys && focus == hn - 1 && pick.top + SHOWN < pick.n) { scroll(1); InvalidateRect(h, NULL, FALSE); return 0; }
            if (wp == VK_UP && keys && focus == 1 && pick.top > 0) { scroll(-1); InvalidateRect(h, NULL, FALSE); return 0; }
            if (wp == VK_NEXT || wp == VK_PRIOR) { scroll(wp == VK_NEXT ? SHOWN - 1 : 1 - SHOWN); InvalidateRect(h, NULL, FALSE); return 0; }
        }
        int step = wp == VK_RIGHT ? 1 : wp == VK_LEFT ? -1 : wp == VK_PRIOR ? 10 : wp == VK_NEXT ? -10 : 0;
        if (wp == VK_DOWN || wp == VK_UP || wp == VK_TAB) {
            int back = wp == VK_UP || (wp == VK_TAB && GetKeyState(VK_SHIFT) < 0);
            focus = hn ? !keys ? (back ? hn - 1 : 0) : (focus + (back ? hn - 1 : 1)) % hn : -1; keys = 1;
            if (!pick.f && overflow && focus >= 0) {
                RECT r = hits[focus].r;
                if (r.top < 0) panel_scroll += (int)(r.top / K) - PAD;
                else if (r.bottom > (tall - 20) * K) panel_scroll += (int)(r.bottom / K) - (tall - 20) + PAD;
                if (panel_scroll < 0) panel_scroll = 0;
                if (panel_scroll > overflow) panel_scroll = overflow;
            }
        } else if (keys && focus >= 0 && focus < hn) {
            Hit a = hits[focus];
            if (step && a.what == H_SLIDER) { int v = a.v + step; apply(a, v < 0 ? 0 : v > 100 ? 100 : v); }
            else if (wp == VK_RETURN || wp == VK_SPACE) act(focus);
        }
        InvalidateRect(h, NULL, FALSE); return 0;
    }
    }
    return DefWindowProcW(h, m, wp, lp);
}
int panel_visible(void) { return win && IsWindowVisible(win); }
int panel_open_or_just_closed(void) { return win && (IsWindowVisible(win) || GetTickCount64() - closed_at < 150); }
void panel_close(void) { if (win) hide(); }
void panel_open(HWND owner, UINT uid) {
    gp_init();
    if (!win) {
        WNDCLASSW wc = { .style = CS_DROPSHADOW, .lpfnWndProc = proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"AshlarDisplayPanel" };
        RegisterClassW(&wc);
        win = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED, wc.lpszClassName, L"AshlarDisplay controls", WS_POPUP, 0, 0, 1, 1, NULL, NULL, wc.hInstance, NULL);
        if (!win) return;
        DWORD v = 2; DwmSetWindowAttribute(win, 33, &v, sizeof v);               // rounded corners
        v = 1; DwmSetWindowAttribute(win, 20, &v, sizeof v); v = 0x00514a47; DwmSetWindowAttribute(win, 34, &v, sizeof v); // dark frame, border colour
    }
    SetWindowTextW(win, tr(L"AshlarDisplay controls"));
    NOTIFYICONIDENTIFIER ni = { .cbSize = sizeof ni, .hWnd = owner, .uID = uid }; RECT a; POINT p;
    if (Shell_NotifyIconGetRect(&ni, &a) != S_OK) { GetCursorPos(&p); a = (RECT){ p.x, p.y, p.x + 1, p.y + 1 }; }
    p = (POINT){ (a.left + a.right) / 2, (a.top + a.bottom) / 2 };
    MONITORINFO mi = { .cbSize = sizeof mi }; GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi); RECT k = mi.rcWork;
    SetWindowPos(win, NULL, k.left + 1, k.top + 1, 1, 1, SWP_NOZORDER | SWP_NOACTIVATE); // takes on that monitor's scale
    int dpi = (int)GetDpiForWindow(win); K = dpi / 96.0f; fonts(); pick.f = 0; panel_scroll = unfolded = 0; clear_hover(); focus = drag = -1; keys = 0; tall = (int)((k.bottom - k.top) / K);
    dry = 1; layout(); dry = 0;
    int w = (int)(W_PT * K), t = (int)(Y * K), gap = (int)(10 * K), x = p.x - w / 2;
    if (x > k.right - w - gap) x = k.right - w - gap; if (x < k.left + gap) x = k.left + gap;
    int y = p.y > (mi.rcMonitor.top + mi.rcMonitor.bottom) / 2 ? k.bottom - t - gap : k.top + gap;
    still = reduced_motion(); opened = still ? 1.0f : 0.0f; seat = y; shown_at = GetTickCount64(); eased_n = 0;
    SetLayeredWindowAttributes(win, 0, still ? 255 : 0, LWA_ALPHA);
    SetWindowPos(win, HWND_TOPMOST, x, y + (still ? 0 : (int)(14 * K)), w, t, SWP_SHOWWINDOW); frame_done(win); SetForegroundWindow(win); InterlockedExchangePointer(&subscriber, win); InvalidateRect(win, NULL, FALSE);
    last_stamp = panel_stamp();
    if (playing_meter) check_later(win);
    watch_panel(win);
    display_look();
}
