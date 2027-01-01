// Short-lived, click-through windows on the tray thread. No renderer or
// polling while idle. A repeat updates the same window and extends its timer.
#include "ash.h"
#include <stdio.h>

enum { IDENTIFY, LIGHT, VOLUME };
typedef struct {
    HWND hwnd;
    int type, value, muted, dpi;
    wchar_t name[128];
} Overlay;
static Overlay overlays[16];

static void rounded(HDC dc, RECT r, int radius, COLORREF colour) {
    HBRUSH brush = CreateSolidBrush(colour);
    HGDIOBJ old = SelectObject(dc, brush), pen = SelectObject(dc, GetStockObject(NULL_PEN));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, radius * 2, radius * 2);
    SelectObject(dc, pen); SelectObject(dc, old); DeleteObject(brush);
}
static void label(HDC dc, const wchar_t *text, RECT r, int size, COLORREF colour, UINT align, int symbol) {
    HFONT font = CreateFontW(-size, 0, 0, 0, symbol ? FW_NORMAL : FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH,
        symbol ? L"Segoe Fluent Icons" : L"Segoe UI");
    HGDIOBJ old = SelectObject(dc, font);
    SetTextColor(dc, colour);
    DrawTextW(dc, text, -1, &r, align | DT_NOPREFIX | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    SelectObject(dc, old); DeleteObject(font);
}
static void render(HDC dc, Overlay *o) {
    wchar_t value[16];
    COLORREF white = RGB(245,247,255), blue = RGB(128,183,255);
    SetBkMode(dc, TRANSPARENT);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 96, 96, NULL);
    SetViewportExtEx(dc, o->dpi, o->dpi, NULL);
    int h = o->type == IDENTIFY ? 122 : 76;
    rounded(dc, (RECT){0,0,304,h}, 16, RGB(92,96,106));
    rounded(dc, (RECT){1,1,303,h-1}, 15, RGB(34,36,42));
    if (o->type == IDENTIFY) {
        swprintf_s(value, 16, L"%d", o->value);
        label(dc, value, (RECT){8,4,296,82}, 62, blue, DT_CENTER, 0);
        label(dc, o->name, (RECT){15,78,289,109}, 17, white, DT_CENTER, 0);
        return;
    }
    const wchar_t *glyph = o->type == LIGHT ? L"\xE706" : o->muted ? L"\xE74F" : L"\xE767";
    rounded(dc, (RECT){14,16,58,60}, 22, RGB(51,64,87));
    label(dc, glyph, (RECT){14,16,58,60}, 21, blue, DT_CENTER, 1);
    label(dc, o->name, (RECT){72,11,222,40}, 14, white, DT_LEFT, 0);
    swprintf_s(value, 16, L"%d%%", o->value);
    label(dc, o->muted ? tr(L"Muted") : value, (RECT){220,11,286,40}, 14, white, DT_RIGHT, 0);
    int x = 72 + 212 * o->value / 100;
    rounded(dc, (RECT){72,48,285,54}, 3, RGB(80,83,92));
    if (x > 72) rounded(dc, (RECT){72,48,x+1,54}, 3, o->muted ? RGB(157,163,172) : blue);
    rounded(dc, (RECT){x-5,46,x+6,57}, 6, white);
}
static LRESULT CALLBACK overlay_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Overlay *o = (Overlay *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (msg == WM_NCCREATE) SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lp)->lpCreateParams);
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_TIMER || msg == WM_DISPLAYCHANGE) { DestroyWindow(h); return 0; }
    if (msg == WM_NCDESTROY && o) o->hwnd = NULL;
    if (msg == WM_PAINT && o) {
        PAINTSTRUCT ps; RECT r;
        HDC dc = BeginPaint(h, &ps); GetClientRect(h, &r);
        HDC buffer = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
        HGDIOBJ old = SelectObject(buffer, bmp);
        FillRect(buffer, &r, GetStockObject(BLACK_BRUSH));
        int saved = SaveDC(buffer);
        render(buffer, o);
        RestoreDC(buffer, saved);
        BitBlt(dc, 0, 0, r.right, r.bottom, buffer, 0, 0, SRCCOPY);
        SelectObject(buffer, old); DeleteObject(bmp); DeleteDC(buffer);
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static void show(Overlay *o, uint32_t id, int type, int value, int muted, const wchar_t *name) {
    static const wchar_t cls[] = L"AshlarDisplayOSD";
    static ATOM atom;
    HINSTANCE instance = GetModuleHandleW(NULL);
    if (!atom) {
        WNDCLASSW wc = { .lpfnWndProc = overlay_proc, .hInstance = instance, .lpszClassName = cls };
        atom = RegisterClassW(&wc);
        if (!atom) return;
    }
    POINT p = { display_get(id, D_X) + 1, display_get(id, D_Y) + 1 };
    MONITORINFO info = { .cbSize = sizeof info };
    if (!GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONULL), &info)) return;
    RECT area = info.rcWork;
    if (!o->hwnd) {
        DWORD flags = WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE;
        o->hwnd = CreateWindowExW(flags, cls, L"", WS_POPUP, p.x, p.y, 1, 1, NULL, NULL, instance, o);
        if (!o->hwnd) return;
        SetLayeredWindowAttributes(o->hwnd, RGB(0,0,0), 248, LWA_COLORKEY | LWA_ALPHA);
    }
    o->type = type; o->value = value; o->muted = muted;
    wcsncpy_s(o->name, _countof(o->name), name, _TRUNCATE);
    o->dpi = (int)GetDpiForWindow(o->hwnd);
    int w = MulDiv(304, o->dpi, 96), h = MulDiv(type == IDENTIFY ? 122 : 76, o->dpi, 96);
    int y = type == IDENTIFY ? (area.top + area.bottom - h) / 2 : area.bottom - h - MulDiv(36, o->dpi, 96);
    SetWindowPos(o->hwnd, HWND_TOPMOST, (area.left + area.right - w) / 2, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(o->hwnd, NULL, FALSE);
    if (!SetTimer(o->hwnd, 1, type == IDENTIFY ? 3000 : 1400, NULL)) DestroyWindow(o->hwnd);
}
static void screens(uint32_t target, int type) {
    int number = 0;
    for (int i = 0; i < display_count() && i < (int)_countof(overlays); i++) {
        uint32_t id = display_id(i);
        if (!id || display_get(id, D_ON) != 1) continue;
        number++;
        if (target && target != id) continue;
        uint8_t utf[256]; wchar_t name[96] = {0};
        int n = display_text(id, utf, sizeof utf);
        if (n > 0) MultiByteToWideChar(CP_UTF8, 0, (const char *)utf, n, name, 95);
        int value = type == IDENTIFY ? number : display_get(id, D_TRAY_LEVEL);
        if (value >= 0) show(&overlays[i], id, type, value, 0, *name ? name : tr(L"Brightness"));
    }
}
void osd_identify(void) { screens(0, IDENTIFY); }
void osd_brightness(uint32_t id) { if (cfg_int(L"osd", 1)) screens(id, LIGHT); }
void osd_volume(void) {
    if (!cfg_int(L"osd", 1)) return;
    uint32_t main = display_primary();
    for (int i = 0; i < audio_count(K_DEVICE); i++) {
        uint32_t id = audio_id(K_DEVICE, i);
        if (!id || audio_get(K_DEVICE, id, A_DEFAULT) != 1) continue;
        int volume = audio_get(K_DEVICE, id, A_VOL);
        for (int k = 0; volume >= 0 && k < (int)_countof(overlays) && k < display_count(); k++)
            if (display_id(k) == main) show(&overlays[k], main, VOLUME, volume, audio_get(K_DEVICE, id, A_MUTE) == 1, tr(L"Volume"));
        break;
    }
}
void osd_close(void) {
    for (int i = 0; i < (int)_countof(overlays); i++) if (overlays[i].hwnd) DestroyWindow(overlays[i].hwnd);
}
