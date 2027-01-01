// From a Visual Studio developer PowerShell at the repository root:
// New-Item -ItemType Directory -Force .blood | Out-Null
// $sources = (Get-ChildItem native/*.c | Where-Object Name -ne 'panel.c').FullName
// clang -std=c23 -DNOMINMAX -DUNICODE -D_UNICODE -DCOBJMACROS -D_CRT_SECURE_NO_WARNINGS tools/test-panel-motion.c @sources -o .blood/test-panel-motion.exe -luser32 -lgdi32 -lshell32 -lole32 -ldxva2 -lws2_32 -ladvapi32 -lgdiplus -ldwmapi -ld2d1 -lruntimeobject -lshlwapi -lversion -lmmdevapi -lavrt -lwinhttp -lbcrypt
// if ($LASTEXITCODE -eq 0) { ./.blood/test-panel-motion.exe }
// Exercise the actual panel easing and timer code. Do not create a window.
#include "../native/ash.h"
#include <stdio.h>

static int visible = 1, arms, stops, reject;
static int level, changes, partial, synced, last_field;
static uint32_t last_id;
static int remaining, app_level, app_output, invalidations;
static const wchar_t *scene_label = L"Work";
#define display_get(id,f) ((f) == D_REVERT ? remaining : 0)
#define display_count() 0
#define plugin_count() 0
#define scene_count() 1
#define scene_id(i) 1u
#define scene_get(id,f) 0
#define scene_name(id,out,cap) wcscpy_s(out,cap,scene_label)
#define audio_count(kind) ((kind) == K_APP)
#define audio_id(kind,i) 3u
#define audio_get(kind,id,f) ((f) == A_LEVEL ? app_level : (f) == A_ON ? app_output : 0)
#define audio_text(kind,id,out,cap) 0
static int invalidate(const RECT *r) { ++invalidations; partial = r != NULL; return 1; }
#define InvalidateRect(h,r,clear) invalidate(r)
#define UpdateWindow(h) abort()
#define SetWindowPos(...) abort()
#define display_set(id,f,v) (last_id = (id), last_field = (f), level = (v), ++changes)
#define SetCapture(h) ((void)0)
#define ReleaseCapture() ((void)0)
#define display_allow_zero() 0
#define cfg_int(key,fallback) (!wcscmp(key, L"sync") ? synced : (fallback))
#define IsWindowVisible(h) visible
#define SetTimer(h,id,dt,cb) (++arms, !reject)
#define KillTimer(h,id) (++stops)
#include "../native/panel.c"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d failed: %s\n", __LINE__, #x); return 1; } } while (0)

// Same UTF-8 spans as the Blood service. Preview never writes the real preference.
extern bool ash_tray_text(const uint8_t *, size_t, const uint8_t *, size_t, const uint8_t *, size_t);
#define LABEL(s) (const uint8_t *)(s), sizeof(s) - 1

static int check_label_fonts(float scale) {
    K = scale;
    // Switch languages at the same DPI, including on runners without CJK fonts.
    for (int i = 1; i <= 3; ++i) {
        int choice = i % 3;
        lang_preview(choice + 1);
        fonts();
        const wchar_t *family = NULL;
        if (choice == 1) family = face(L"Microsoft JhengHei UI", NULL);
        if (choice == 2) family = face(L"Microsoft YaHei UI", NULL);
        CHECK(form_lang == choice && form_k == scale);
        for (int f = F_BODY; f <= F_SMALL; ++f) {
            CHECK(forms[f] && label_font(f, L"BenQ EW3280U") == forms[f]);
            CHECK(label_font(f, L"100%") == forms[f]);
            HFONT selected = label_font(f, choice == 2 ? L"麦克风" : L"麥克風");
            CHECK(label_font(f, choice == 2 ? L"收起" : L"收合") == selected);
            CHECK(label_font(f, L"HDMI 1 電視") == selected);
            if (family) {
                LOGFONTW actual, original;
                CHECK(GetObjectW(selected, sizeof actual, &actual));
                CHECK(GetObjectW(forms[f], sizeof original, &original));
                CHECK(!_wcsicmp(actual.lfFaceName, family));
                CHECK(actual.lfHeight == original.lfHeight && actual.lfWeight == original.lfWeight);
            }
            if (!choice) CHECK(!chinese[f] && selected == forms[f]);
        }
        CHECK(label_font(F_SIGN, L"\xE720") == forms[F_SIGN]);
    }
    release_fonts();
    CHECK(!chinese[F_SMALL] && !forms[F_SMALL]);
    return 0;
}

// Compare the strip painter against drawing the same track directly into
// a full-sized panel, including the text and antialiasing at fractional DPI.
static int check_strip(float scale, int value, int field) {
    K = scale;
    fonts();
    int y = 67, w = (int)(W_PT * K), h = (int)(110 * K);
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = w, .biHeight = -h,
        .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    HDC dc = CreateCompatibleDC(NULL);
    DWORD *pixels;
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    CHECK(dc && bitmap);
    HGDIOBJ old = SelectObject(dc, bitmap);
    RECT panel = {0, 0, w, h};
    SetDCBrushColor(dc, RGB(0x2b, 0x2d, 0x32));
    FillRect(dc, &panel, GetStockObject(DC_BRUSH));
    hn = said_n = 0; drag = 0; drag_v = value;
    held_slider = (Hit){.what = H_SLIDER, .kind = K_DISPLAY, .id = 7, .f = field};
    Y = y - 6;
    GdipCreateFromHDC(dc, &G); GdipSetSmoothingMode(G, 4);
    slider(field == D_SDR ? L"SDR" : L"", value, 0, C_FILL, K_DISPLAY, 7, field, -1);
    GdipDeleteGraphics(G);
    text_out(dc, &panel); GdiFlush();
    size_t size = w * h * sizeof(DWORD);
    DWORD *reference = malloc(size);
    CHECK(reference);
    memcpy(reference, pixels, size);
    RECT strip = track_rect(hits[0]);
    CHECK(!paint_track(dc, panel));
    FillRect(dc, &strip, GetStockObject(BLACK_BRUSH));
    CHECK(paint_track(dc, strip));
    GdiFlush();
    for (int i = 0; i < w * h; ++i) CHECK(((pixels[i] ^ reference[i]) & 0xffffff) == 0);
    free(reference);
    SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc);
    return 0;
}

static int check_meters(float scale) {
    K = scale; fonts(); tall = 240;
    int w = (int)(W_PT * K), h = (int)(tall * K);
    BITMAPINFO info = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER), .biWidth = w, .biHeight = -h,
        .biPlanes = 1, .biBitCount = 32, .biCompression = BI_RGB}};
    DWORD *pixels;
    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, (void **)&pixels, NULL, 0);
    CHECK(dc && bitmap);
    HGDIOBJ old = SelectObject(dc, bitmap);
    RECT client = {0, 0, w, h};
    int size = w * h * sizeof(DWORD);
    DWORD *reference = malloc(size);
    CHECK(reference);
    dry = still = meter_count = said_n = dancing = 0;
    bars(165, 83, K_APP, 3, 100);
    bars(117, 156, K_DEVICE, 7, 60);
    text(F_BOLD, C_TEXT, 54, 65, 265, 36, 0, L"Long output name over a meter");
    CHECK(dancing && meter_count == 2);
    SetDCBrushColor(dc, RGB(43, 45, 50));
    FillRect(dc, &client, GetStockObject(DC_BRUSH));
    CHECK(cache_tiles(dc, client));
    // Leave a tall frame behind and shrink both meters, then compare the whole image.
    text_out(dc, &client);
    CHECK(paint_meters(dc, 1.72f));
    meters[0].level = 1; meters[1].level = 14;
    CHECK(paint_meters(dc, 2.31f));
    GdiFlush();
    memcpy(reference, pixels, size);
    FillRect(dc, &client, GetStockObject(DC_BRUSH));
    GdipCreateFromHDC(dc, &G); GdipSetSmoothingMode(G, 4);
    draw_bars(165, 83, 1, 2.31f); draw_bars(117, 156, 14, 2.31f);
    GdipDeleteGraphics(G);
    text_out(dc, &client); GdiFlush();
    for (int i = 0; i < w * h; ++i) CHECK(((pixels[i] ^ reference[i]) & 0xffffff) == 0);
    discard_tiles(); CHECK(!tiles && !pitch);
    free(reference); SelectObject(dc, old); DeleteObject(bitmap); DeleteDC(dc);
    return 0;
}

int main(void) {
    CHECK(needs_meters(0, 31) && needs_meters(0, 2) && needs_meters(0, 4) && needs_meters(0, 8));
    CHECK(!needs_meters(SCN_APPLY, 31) && !needs_meters(D_ROT, 31) && !needs_meters(0, 17));
    lang_preview(1);
    last_stamp = panel_stamp();
    // A burst schedules one check. A static panel must leave no periodic timer.
    proc(NULL, WM_PANEL_DIRTY, 0, 0);
    proc(NULL, WM_PANEL_DIRTY, 0, 0);
    CHECK(checking && arms == 1);
    proc(NULL, WM_TIMER, 1, 0);
    CHECK(!checking && stops == 1);
    arms = stops = 0;
    // Stale timer messages must not start a redraw cycle.
    for (int i = 0; i < 150; ++i) proc(NULL, WM_TIMER, 1, 0);
    CHECK(!invalidations);
    app_level = 20;
    CHECK(panel_changed(panel_stamp()) && !panel_changed(panel_stamp()));
    app_level = 75;
    CHECK(!panel_changed(panel_stamp())); // amplitude alone only repaints the bars
    app_output = 7;
    CHECK(panel_changed(panel_stamp())); // the output icon can change independently
    app_level = 0;
    CHECK(panel_changed(panel_stamp()));
    pick.kind = K_SCENE; pick.f = SCN_APPLY;
    last_stamp = panel_stamp();
    for (int i = 0; i < 150; ++i) {
        app_level = i % 2 ? 30 : 0;
        proc(NULL, WM_TIMER, 1, 0);
    }
    CHECK(!invalidations);
    scene_label = L"Study";
    CHECK(panel_changed(panel_stamp()) && !panel_changed(panel_stamp()));
    remaining = 15;
    CHECK(panel_changed(panel_stamp()));
    remaining = 14;
    CHECK(panel_changed(panel_stamp()));
    remaining = 0; app_level = 0; pick.f = 0;
    puts("ok: no idle tray redraws, meter transitions, silent Scenes menu and display confirmation");
    CHECK(valid_order(54321) == 54321 && valid_order(51234) == 51234);
    CHECK(valid_order(12245) == 12345 && valid_order(-12345) == 12345);
    CHECK(valid_order(0) == 12345 && valid_order(123456) == 12345);
    CHECK(valid_order(4132) == 12345 && valid_order(12340) == 12345);
    wchar_t input[32];
    CHECK(ash_tray_text(LABEL("Input %d"), LABEL("輸入 %d"), LABEL("输入 %d")));
    CHECK(ash_tray_text(LABEL("Sound"), LABEL("聲音"), LABEL("声音")));
    CHECK(!ash_tray_text(LABEL("Bad"), LABEL("A\0B"), LABEL("C")));
    CHECK(!ash_tray_text(LABEL("Bad %d"), LABEL("A %d %s"), LABEL("C %d")));
    const wchar_t *expected[] = { L"Input 38", L"輸入 38", L"输入 38" };
    const wchar_t *sounds[] = { L"Sound", L"聲音", L"声音" };
    for (int lang = 0; lang < 3; lang++) {
        lang_preview(lang + 1);
        value_name(D_INPUT, 38, input);
        CHECK(!wcscmp(input, expected[lang]));
        CHECK(!wcscmp(tr(L"Sound"), sounds[lang]));
        // A user-created scene called "Sound" must stay literal.
        said_n = 0;
        text(F_BODY, C_TEXT, 0, 0, 100, 30, 0, L"Sound");
        CHECK(said_n == 1 && !wcscmp(said[0].s, L"Sound"));
    }
    printf("ok: English, Traditional and Simplified Chinese tray labels, literal scene names\n");
    CHECK(!check_label_fonts(1) && !check_label_fonts(1.25f) && !check_label_fonts(1.5f) && !check_label_fonts(2));
    puts("ok: Chinese tray fonts, fallback, Latin labels, icons and language switching at four DPI scales");
    // Idle and dry passes are stable. A wheel or keyboard update starts a timer.
    pace = 0.25f;
    CHECK(ease(1, 0.3f) == 0.3f && !moving);
    dry = 1;
    CHECK(ease(1, 0.6f) == 0.3f && !moving);
    dry = 0;
    float v = ease(1, 0.6f);
    CHECK(v > 0.3f && v < 0.6f && moving);
    frame_done(NULL); frame_done(NULL);
    CHECK(arms == 1 && animating);
    for (int n = 0; n < 60 && moving; n++) {
        moving = 0;
        float next = ease(1, 0.6f);
        CHECK(next > v && next <= 0.6f);
        v = next; frame_done(NULL);
    }
    CHECK(v == 0.6f && !moving && !animating && arms == 1 && stops == 1);
    // Hover reversals start from the current value, independent of the slider cache.
    hot = hn = 3;
    dry = 1;
    CHECK(hover() == 0 && !moving);
    dry = 0;
    v = hover();
    CHECK(v > 0 && v < 1 && moving);
    hot = -1;
    float reversed = hover();
    CHECK(reversed > 0 && reversed < v);
    clear_hover();
    CHECK(hover() == 0 && hot == -1 && eased_n == 1);
    // Timer creation failures must allow retries without starving idle refresh.
    reject = 1; frame_done(NULL); CHECK(!animating && arms == 2);
    reject = 0; frame_done(NULL); CHECK(animating && arms == 3);
    visible = 0; frame_done(NULL); CHECK(!animating && stops == 2);
    frame_done(NULL); CHECK(!animating && arms == 3);
    visible = 1; moving = 0; opened = 0.5f;
    frame_done(NULL); CHECK(animating && arms == 4);
    // Reduce Motion interrupts an open transition and snaps all values.
    still = 1; frame_done(NULL); CHECK(stops == 3 && !animating);
    hot = hn; CHECK(hover() == 1 && !moving);
    hot = -1; CHECK(hover() == 0 && !moving);
    CHECK(ease(1, 0.1f) == 0.1f && !moving);
    // A rapid drag repaints the track and percentage. A missing or replaced
    // slider must never receive the previous display's last pointer position.
    K = 1.5f;
    hn = 1;
    drag = 0;
    held_slider = hits[0] = (Hit){ .r = {81, 90, 414, 132}, .what = H_SLIDER, .kind = K_DISPLAY, .id = 7, .f = D_TRAY_LEVEL };
    drag_v = 20;
    RECT area = track_rect(held_slider);
    CHECK(area.left == 80 && area.right == 484 && area.top == 90 && area.bottom == 132);
    slide(248);
    CHECK(level == 50 && changes == 1 && partial);
    slide(248);
    CHECK(changes == 1);
    slide(-100);
    CHECK(level == 1 && changes == 2 && partial);
    synced = 1;
    slide(500);
    CHECK(level == 100 && changes == 3 && !partial);
    hits[0].f = D_SDR;
    slide(248);
    CHECK(level == 100 && changes == 3);
    printf("ok: brightness drag, sync, stale rows, clamping and partial repaint at 150%% DPI\n");
    // Count requests at the tray boundary. A queue that merges rapid writes
    // must not mask the cost of sending intermediate SDR values to Windows.
    drag = -1;
    hits[0].v = 20;
    changes = 0;
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(248, 100));
    CHECK(drag == 0 && drag_v == 50 && partial && changes == 0);
    for (int i = 0; i < 1000; ++i) {
        proc(NULL, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(i % 2 ? 93 : 402, 100));
        CHECK(drag_v == (i % 2 ? 0 : 100) && partial && changes == 0);
    }
    // Release can land beyond the last mouse move.
    proc(NULL, WM_LBUTTONUP, 0, MAKELPARAM(248, 100));
    CHECK(drag == -1 && changes == 1 && level == 50 && last_id == 7 && last_field == D_SDR);
    hits[0].v = 50;
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(93, 100));
    CHECK(drag_v == 0 && changes == 1);
    proc(NULL, WM_LBUTTONUP, 0, MAKELPARAM(93, 100));
    CHECK(level == 0 && changes == 2);
    // Returning to the initial position, changing displays or losing capture
    // must discard the preview. A fresh drag still works after cancellation.
    hits[0].v = 0;
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(248, 100));
    proc(NULL, WM_LBUTTONUP, 0, MAKELPARAM(93, 100));
    CHECK(changes == 2);
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(248, 100));
    hits[0].id = 8;
    proc(NULL, WM_LBUTTONUP, 0, MAKELPARAM(248, 100));
    CHECK(changes == 2);
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(248, 100));
    int before = invalidations;
    proc(NULL, WM_CAPTURECHANGED, 0, 0);
    CHECK(drag == -1 && changes == 2 && invalidations > before);
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(248, 100));
    proc(NULL, WM_LBUTTONUP, 0, MAKELPARAM(500, 100));
    CHECK(changes == 3 && level == 100 && last_id == 8);
    proc(NULL, WM_LBUTTONDOWN, 0, MAKELPARAM(248, 100));
    hn = 0;
    proc(NULL, WM_LBUTTONUP, 0, MAKELPARAM(248, 100));
    CHECK(changes == 3);
    puts("ok: 1000 SDR drag moves, no intermediate writes, one final value, cancellation and stale rows");
    gp_init();
    CHECK(!check_meters(1) && !check_meters(1.25f) && !check_meters(1.5f) && !check_meters(2));
    puts("ok: meter tiles match full frames with overlapping text at four DPI scales");
    CHECK(!check_strip(1, 9, D_TRAY_LEVEL) && !check_strip(1.25f, 55, D_TRAY_LEVEL) && !check_strip(1.5f, 100, D_TRAY_LEVEL) && !check_strip(2, 1, D_TRAY_LEVEL));
    CHECK(!check_strip(1, 0, D_SDR) && !check_strip(1.25f, 55, D_SDR) && !check_strip(1.5f, 100, D_SDR) && !check_strip(2, 1, D_SDR));
    release_fonts();
    puts("ok: tray strip matches full paint at 100%, 125%, 150% and 200% DPI");
    printf("ok: idle, dry pass, slider frames, hover reversal, menu reset, timers, hidden window, reduced motion\n");
    return 0;
}
