// clang -std=c23 tools/test-osd.c -o .blood/test-osd.exe -luser32 -lgdi32
// Exercise the production renderer on a memory DC. No desktop windows or
// display changes, even when running in a Windows CI session.
#include "../native/ash.h"
#include <assert.h>
#include <stdio.h>

static int enabled = 1, shown, duration;
static DWORD style;
static HWND mock_window(DWORD flags, void *overlay) {
    style = flags;
    return (HWND)overlay;
}
#define RegisterClassW(wc) 1
#define GetMonitorInfoW(h,mi) ((mi)->rcWork=(RECT){0,0,1920,1080}, TRUE)
#define CreateWindowExW(ex,cls,title,s,x,y,w,h,parent,menu,inst,data) mock_window(ex,data)
#define SetLayeredWindowAttributes(...) TRUE
#define GetDpiForWindow(h) 144
#define SetWindowPos(h,order,x,y,w,t,flags) (++shown)
#define InvalidateRect(...) TRUE
#define SetTimer(h,id,ms,cb) (duration=(ms))
#define DestroyWindow(h) ((void)0)
#include "../native/osd.c"

int cfg_int(const wchar_t *key, int def) { return enabled; }
int display_count(void) { return 3; }
uint32_t display_id(int i) { return i + 1; }
uint32_t display_primary(void) { return 3; }
int display_get(uint32_t id, int f) {
    if (f == D_ON) return id != 2;
    if (f == D_TRAY_LEVEL) return id * 25;
    return 0;
}
int display_text(uint32_t id, uint8_t *out, size_t cap) {
    memcpy(out, "Desk", 4); return 4;
}
int audio_count(int kind) { return 1; }
uint32_t audio_id(int kind, int ix) { return 7; }
int audio_get(int kind, uint32_t id, int f) { return f == A_VOL ? 65 : 1; }
const wchar_t *tr(const wchar_t *s) { return s; }

int main(void) {
    enabled = 0;
    osd_volume(); osd_brightness(0);
    assert(!shown);
    osd_identify();
    assert(shown == 2 && overlays[0].value == 1 && overlays[2].value == 2);
    assert(duration == 3000 && !overlays[1].hwnd);
    assert((style & WS_EX_TRANSPARENT) && (style & WS_EX_NOACTIVATE));
    enabled = 1;
    osd_brightness(3);
    assert(shown == 3 && overlays[2].value == 75 && overlays[2].type == LIGHT);
    assert(duration == 1400 && !wcscmp(overlays[2].name, L"Desk"));
    osd_volume();
    assert(shown == 4 && overlays[2].muted && overlays[2].value == 65);

    HDC dc = CreateCompatibleDC(NULL);
    HBITMAP bmp = CreateBitmap(456, 183, 1, 32, NULL);
    HGDIOBJ old = SelectObject(dc, bmp);
    assert(old);
    for (int type = IDENTIFY; type <= VOLUME; type++) {
        Overlay o = overlays[2]; o.type = type;
        int saved = SaveDC(dc);
        render(dc, &o);
        RestoreDC(dc, saved);
        COLORREF pixel = GetPixel(dc, 30, 12);
        assert(pixel == RGB(34,36,42));
    }
    SelectObject(dc, old);
    DeleteObject(bmp); DeleteDC(dc);
    puts("Overlay targeting, timing, identification and painting passed");
}
