// Run from a Visual Studio developer prompt:
// clang -std=c23 tools/test-brightness.c -o .blood/test-brightness.exe -luser32 -lgdi32 -ldxva2
// Exercise the display queue directly, without starting the worker or touching any hardware.
#include "../native/ash.h"
static LONG fake_color(DISPLAYCONFIG_DEVICE_INFO_HEADER *header);
#define DisplayConfigGetDeviceInfo fake_color
#include "../native/display.c"
#include <assert.h>

static int allow_zero, sync_levels, dim[4];
static int mode;
static LONG fake_color(DISPLAYCONFIG_DEVICE_INFO_HEADER *header) {
#if defined(NTDDI_WIN11_GA) && NTDDI_VERSION >= NTDDI_WIN11_GA
    if (header->type == DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO_2 && mode >= 0) {
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO_2 *info = (void *)header;
        info->highDynamicRangeSupported = 1;
        info->activeColorMode = mode;
        info->advancedColorActive = 1;
        return 0;
    }
#endif
    if (header->type == DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO) {
        DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO *info = (void *)header;
        info->advancedColorEnabled = info->advancedColorSupported = 1;
        return 0;
    }
    return ERROR_NOT_SUPPORTED;
}
static wchar_t stored[128];
void cfg_text_in(const wchar_t *s, const wchar_t *k, wchar_t *out, DWORD cap) { wcscpy_s(out, cap, stored); }
void cfg_set_text_in(const wchar_t *s, const wchar_t *k, const wchar_t *v) { wcscpy_s(stored, 128, v ? v : L""); }
void tray_prefs_changed(void) {}
static int priority, modes[4];
int cfg_int(const wchar_t *key, int fallback) {
    if (!wcscmp(key, L"allow_zero")) return allow_zero;
    if (!wcscmp(key, L"tray_brightness")) return priority;
    if (!wcsncmp(key, L"brightness_mode_", 16)) return modes[_wtoi(key + 16)];
    if (!wcscmp(key, L"sync")) return sync_levels;
    return fallback;
}
void cfg_set_int(const wchar_t *key, int value) {
    if (!wcsncmp(key, L"curve_", 6) || !wcsncmp(key, L"gamma_", 6)) return;
    if (!wcsncmp(key, L"brightness_mode_", 16)) { modes[_wtoi(key + 16)] = value; return; }
    assert(!wcscmp(key, L"allow_zero"));
    allow_zero = value;
}
void dim_set(uint32_t id, const wchar_t *gdi, int value) { dim[id] = value; }
void dim_moved(uint32_t id, const wchar_t *gdi) {}
void tray_level_changed(void) {}
int main_visible(void) { return 0; }
int panel_visible(void) { return 0; }
void ui_dirty(void) {}
volatile LONG g_stop;
void scene_event(int event) { abort(); }
uint32_t ash_hash(const wchar_t *s) { abort(); }
int ash_utf8(const wchar_t *w, uint8_t *out, size_t cap) {
    return WideCharToMultiByte(CP_UTF8, 0, w, -1, (char *)out, (int)cap, NULL, NULL) - 1;
}

int main(void) {
    // A transition invalidates stale scales. Extra probes must eventually
    // return the worker to its original wait, even for a silent display.
    Disp link = { .bmax = 100, .cmax = 50, .bright = 90, .contrast = 30, .verify_bright = 1 };
    assert(probe_delay(&link, 1, 100, INFINITE) == INFINITE);
    color_changed(&link, 100);
    assert(link.bright == -1 && link.contrast == -1 && !link.bmax && !link.cmax && !link.verify_bright);
    assert(probe_delay(&link, 1, 100, INFINITE) == 2000);
    assert(probe_delay(&link, 1, 100, 400) == 400);
    assert(!probe_delay(&link, 1, 2100, INFINITE));
    probe_done(&link, 2100);
    assert(probe_delay(&link, 1, 2100, INFINITE) == 2500);
    link.cmax = 100; link.contrast = 45;
    probe_done(&link, 4600);
    assert(!link.silent && link.contrast == 45 && link.probe_at == 9600);
    link.bmax = 100;
    probe_done(&link, 9600);
    assert(!link.probe_at);
    color_changed(&link, 10000);
    link.bmax = link.cmax = 100;
    probe_done(&link, 12000);
    assert(!link.probe_at && !link.silent);
    color_changed(&link, 13000);
    link.off = 1;
    assert(probe_delay(&link, 1, 16000, INFINITE) == INFINITE);
    link.off = 0;
    probe_done(&link, 15000);
    probe_done(&link, 17500);
    probe_done(&link, 22500);
    assert(link.silent && link.retry_at == 322500 && probe_delay(&link, 1, 22500, INFINITE) == INFINITE);
    assert(display_delay(0,0,0,1,0) == 300000);
    assert(display_delay(0,0,1,1,0) == 5000);
    assert(display_delay(0,0,1,0,59000) == 1000);
    assert(display_delay(1,0,0,0,0) == 250);
    assert(display_delay(0,1,0,0,0) == 400);
    assert(!controls_due(0, 60000, 0, 0));
    assert(controls_due(0, 300000, 0, 0));
    assert(controls_due(1, 300001, 300000, 0));
    assert(!controls_due(1, 300001, 300000, 300000));
    InitializeCriticalSection(&W.cs);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    display_watch(0, 1);
    assert(main_watch && WaitForSingleObject(W.wake, 0) == WAIT_OBJECT_0);
    display_watch(0, 1);
    assert(WaitForSingleObject(W.wake, 0) == WAIT_TIMEOUT);
    display_watch(1, 1);
    display_watch(0, 0);
    assert(panel_watch && !main_watch);
    display_watch(1, 0);
    assert(!main_watch && !panel_watch);
    WaitForSingleObject(W.wake, 0);
    N = 3;
    S[0] = (Disp){ .id = 1, .hdr = 1, .bright = 65, .sdr = 40 };
    S[1] = (Disp){ .id = 2, .hdr = 1, .bright = -1, .sdr = 80 };
    S[2] = (Disp){ .id = 3, .bright = 50, .sdr = -1 };
    Disp sample = {0};
    mode = -1; read_color(&sample);
    assert(sample.hdr && sample.hdr_ok);
#if defined(NTDDI_WIN11_GA) && NTDDI_VERSION >= NTDDI_WIN11_GA
    mode = DISPLAYCONFIG_ADVANCED_COLOR_MODE_WCG; read_color(&sample);
    assert(!sample.hdr && sample.hdr_ok && sample.sdr == -1);
    mode = DISPLAYCONFIG_ADVANCED_COLOR_MODE_HDR; read_color(&sample);
    assert(sample.hdr && sample.hdr_ok);
#endif
    wcscpy_s(S[0].name, 80, L"Model");
    uint8_t name[128], alias[] = "主螢幕";
    assert(display_rename(1, alias, sizeof alias - 1));
    memset(aliases, 0, sizeof aliases);
    assert(display_text(1, name, sizeof name) == sizeof alias - 1 && !memcmp(name, alias, sizeof alias));
    assert(!wcscmp(S[0].name, L"Model"));
    assert(!display_rename(1, (const uint8_t *)"bad\n", 4));
    assert(display_rename(1, NULL, 0));
    assert(display_text(1, name, sizeof name) == 5 && !memcmp(name, "Model", 6));

    // HDR with and without DDC, including the old 30% boundary.
    for (int i = 1; i <= 2; i++) {
        for (int p = 0; p <= 100; p++) {
            display_set(i, D_LEVEL, p);
            assert(dim[i] == (p ? p : 1));
            assert(display_get(i, D_LEVEL) == dim[i]);
        }
        assert(QN == 0 && WaitForSingleObject(W.wake, 0) == WAIT_TIMEOUT);
    }
    display_set(1, D_SDR, 40);
    assert(QN == 0);
    for (int p = 1; p <= 100; p++) display_set(1, D_SDR, p);
    display_set(1, D_SDR, 0);
    assert(QN == 1 && Q[0].sdr == 0 && S[1].sdr == 80 && dim[1] == 100);
    assert(WaitForSingleObject(W.wake, 0) == WAIT_OBJECT_0);
    display_set(3, D_SDR, 45);
    assert(QN == 1 && Q[0].id == 1);
    display_set(3, D_LEVEL, 65);
    assert(QN == 1 && dim[3] == 100);
    display_set(3, D_LEVEL, 70);
    assert(QN == 2 && Q[1].id == 3 && Q[1].bright == 57);
    display_set(3, D_LEVEL, 65);
    assert(QN == 2 && Q[1].bright == 50 && !Q[1].picture);
    assert(raw_brightness(50, 30) == 15 && raw_brightness(1, 30) == 1);
    Disp probe = { .bright = 1, .bmax = 30, .verify_bright = 1 };
    check_backlight(&probe, 3, 30); // nearest nonzero hardware step
    assert(!probe.ddc_unconfirmed && !probe.verify_bright);
    probe.bright = 50;
    check_backlight(&probe, 80, 30); // preset ignored the request
    assert(probe.ddc_unconfirmed && probe.bright == 80);
    check_backlight(&probe, -1, 0);
    assert(probe.ddc_unconfirmed && probe.bright == 80 && probe.bmax == 30);
    check_backlight(&probe, 80, 30);
    assert(!probe.ddc_unconfirmed);
    for (int c = 0; c <= 100; c++) {
        assert(!calibrated(0, c) && calibrated(100, c) == 100);
        for (int v = 1; v <= 100; v++) {
            int out = calibrated(v, c);
            assert(out >= calibrated(v - 1, c) && out > 0 && out <= 100);
            assert(calibrated(uncalibrated(out, c), c) == out);
        }
    }
    display_set(1, D_LEVEL, 50);
    display_set(1, D_CURVE, 0);
    assert(dim[1] == 30 && display_get(1, D_LEVEL) == 50 && dim[2] == 100);
    display_set(1, D_CURVE, 100);
    assert(dim[1] == 70 && display_get(1, D_LEVEL) == 50);
    display_set(1, D_CURVE, 50);
    assert(dim[1] == 50);

    sync_levels = 1;
    pic_of(1)->ratio = 100;
    pic_of(2)->ratio = 0;
    display_set(1, D_LEVEL, 1);
    assert(dim[2] == 1);
    display_brightness(-10, 1);
    for (int i = 1; i <= 3; i++) assert(display_get(i, D_LEVEL) == 1);
    display_set_one(3, D_LEVEL, 0); // old scene
    assert(Q[1].bright == 1 && dim[3] > 0);
    display_set(1, D_LIT, 0);
    assert(dim[1] == 1);

    display_set_allow_zero(1);
    display_set(1, D_LIT, 0);
    assert(!dim[1] && !dim[2] && !dim[3] && !raw_brightness(0, 30));
    S[1].off = 1;
    display_set_allow_zero(0);
    S[1].off = 0;
    for (int i = 1; i <= 3; i++) assert(display_get(i, D_LEVEL) == 1 && dim[i] > 0);
    assert(S[0].sdr == 0 && S[0].bright == 65);
    assert(!Q[0].picture && !Q[1].picture);
    display_set_one(3, D_GAMMA, 62);
    assert(Q[1].picture && Q[1].bright == 1);
    probe = (Disp){ .contrast = 51, .cmax = 30, .verify_contrast = 1 };
    check_contrast(&probe, 50, 30);
    assert(!probe.verify_contrast && !probe.contrast_unconfirmed && probe.contrast == 50);
    check_contrast(&probe, 73, 30);
    assert(probe.contrast_unconfirmed && probe.contrast == 73);
    check_contrast(&probe, -1, 0);
    assert(probe.contrast_unconfirmed && probe.cmax == 30 && !raw_contrast(0, 30));

    sync_levels = QN = 0;
    WaitForSingleObject(W.wake, 0);
    display_set(3, D_BRIGHT_MODE, BR_SOFTWARE);
    display_set(3, D_LEVEL, 42);
    display_set(3, D_CURVE, 0);
    assert(modes[3] == BR_SOFTWARE && display_get(3, D_TRAY_LEVEL) == 42 && S[2].bright == 1);
    display_set(3, D_BRIGHT_MODE, BR_NATIVE);
    assert(!QN && dim[3] == 100 && display_get(3, D_LEVEL) == 1);
    display_set(3, D_BRIGHT_MODE, BR_SOFTWARE);
    display_set(3, D_LEVEL, 42);
    display_set(2, D_BRIGHT_MODE, BR_NATIVE); // no backlight, but contrast works
    display_set(2, D_LEVEL, 43);
    assert(dim[2] == 43 && !QN && WaitForSingleObject(W.wake, 0) == WAIT_TIMEOUT);
    display_set(2, D_CONTRAST, 59);
    assert(QN == 1 && Q[0].contrast == 59 && Q[0].bright == -1);
    QN = 0;
    priority = 2;
    assert(display_get(3, D_TRAY_LEVEL) == 1);
    display_set(3, D_TRAY_LEVEL, 33);
    assert(QN == 1 && Q[0].bright == 33 && dim[3] == 100);
    assert(display_get(3, D_BRIGHT_MODE) == BR_SOFTWARE);
    display_set(1, D_BRIGHT_MODE, BR_NATIVE);
    display_set(1, D_LEVEL, 12);
    assert(S[0].bright == 12 && S[0].sdr == 0 && display_get(1, D_LEVEL) == 12);
    QN = 0;
    priority = 3;
    display_set(1, D_TRAY_LEVEL, 37);
    display_brightness(2, 1);
    assert(!QN && dim[1] == 39 && display_get(1, D_LEVEL) == 12);
    display_set_allow_zero(1);
    display_set(1, D_TRAY_LIT, 0);
    assert(!dim[1]);
    display_set(1, D_TRAY_LIT, 1);
    assert(dim[1] == 39);
    display_set(1, D_TRAY_LIT, 0);
    display_set_allow_zero(0);
    assert(dim[1] > 0 && S[0].bright == 12);
    priority = 1;
    display_set(3, D_TRAY_LEVEL, 50);
    assert(display_get(3, D_BRIGHT) == 1 && display_get(3, D_TRAY_LEVEL) == 50);
    priority = 0;
    sync_levels = 1;
    display_set(1, D_TRAY_LEVEL, 60);
    assert(S[0].bright == 60 && dim[2] == 20 && dim[3] == 40);
    PN = 0;
    assert(display_get(3, D_BRIGHT_MODE) == BR_SOFTWARE);
    CloseHandle(W.wake);
    DeleteCriticalSection(&W.cs);
    puts("Brightness queue tests passed");
    return 0;
}
