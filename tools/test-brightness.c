// Run from a Visual Studio developer prompt:
// clang -std=c23 tools/test-brightness.c -o .blood/test-brightness.exe -luser32 -lgdi32 -ldxva2
// Exercise the display queue directly, without starting the worker or touching any hardware.
#include "../native/display.c"
#include <assert.h>

static int allow_zero, sync_levels, dim[4];
int cfg_int(const wchar_t *key, int fallback) {
    if (!wcscmp(key, L"allow_zero")) return allow_zero;
    if (!wcscmp(key, L"sync")) return sync_levels;
    return fallback;
}
void cfg_set_int(const wchar_t *key, int value) {
    if (!wcsncmp(key, L"curve_", 6)) return;
    assert(!wcscmp(key, L"allow_zero"));
    allow_zero = value;
}
void dim_set(uint32_t id, const wchar_t *gdi, int value) { dim[id] = value; }
void dim_moved(uint32_t id, const wchar_t *gdi) {}
void tray_level_changed(void) {}
int main_visible(void) { return 0; }
int panel_visible(void) { return 0; }
volatile LONG g_stop;
void scene_event(int event) { abort(); }
uint32_t ash_hash(const wchar_t *s) { abort(); }
int ash_utf8(const wchar_t *w, uint8_t *out, size_t cap) { abort(); }

int main(void) {
    assert(display_delay(0,0,0,1,0) == 300000);
    assert(display_delay(0,0,1,1,0) == 5000);
    assert(display_delay(0,0,1,0,59000) == 1000);
    assert(display_delay(1,0,0,0,0) == 250);
    assert(display_delay(0,1,0,0,0) == 400);
    InitializeCriticalSection(&W.cs);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    N = 3;
    S[0] = (Disp){ .id = 1, .hdr = 1, .bright = 65, .sdr = 40 };
    S[1] = (Disp){ .id = 2, .hdr = 1, .bright = -1, .sdr = 80 };
    S[2] = (Disp){ .id = 3, .bright = 50, .sdr = -1 };

    // HDR with and without DDC, including the old 30% boundary.
    for (int i = 1; i <= 2; i++) {
        for (int p = 0; p <= 100; p++) {
            display_set(i, D_LEVEL, p);
            assert(dim[i] == (p ? p : 1));
            assert(display_get(i, D_LEVEL) == dim[i]);
        }
        assert(Q[i - 1].bright == -1 && Q[i - 1].sdr == -1);
    }
    display_set(1, D_SDR, 0);
    assert(Q[0].sdr == 0 && S[1].sdr == 80 && dim[1] == 100);
    display_set(3, D_SDR, 45);
    assert(Q[2].sdr == -1);
    display_set(3, D_LEVEL, 65);
    assert(Q[2].bright == 50 && dim[3] == 100);
    assert(raw_brightness(50, 30) == 15 && raw_brightness(1, 30) == 1);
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
    assert(Q[2].bright == 1 && dim[3] > 0);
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
    CloseHandle(W.wake);
    DeleteCriticalSection(&W.cs);
    puts("Brightness queue tests passed");
    return 0;
}
