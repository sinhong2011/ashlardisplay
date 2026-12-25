// Notification-area icon, global shortcuts, power events and the Start with Windows entry.
#include "ash.h"
#include <shellapi.h>
#include <dwmapi.h>
#include <stdio.h>

#define WM_TRAY (WM_APP + 1)
#define WM_PREFS (WM_APP + 2)
#define WM_QUITTRAY (WM_APP + 3)
#define WM_DIM (WM_APP + 4)

static HWND tray; static UINT taskbar_created; static NOTIFYICONDATAW nid;

// Software dimming: a click-through black window over the screen. It belongs to this process, so
// quitting always brings the picture back.
static struct { uint32_t id; wchar_t gdi[32]; int dim; HWND h; } dims[16]; static int dim_n;
static CRITICAL_SECTION dim_cs;
void dim_set(uint32_t id, const wchar_t *gdi, int dim) {
    EnterCriticalSection(&dim_cs);
    int i = 0; while (i < dim_n && dims[i].id != id) i++;
    if (i == dim_n && dim_n < 16) { dim_n++; dims[i].id = id; }
    if (i < dim_n) { dims[i].dim = dim; wcscpy_s(dims[i].gdi, 32, gdi); }
    LeaveCriticalSection(&dim_cs);
    if (tray) PostMessageW(tray, WM_DIM, 0, 0);
}
void dim_moved(uint32_t id, const wchar_t *gdi) {
    int moved = 0;
    EnterCriticalSection(&dim_cs);
    for (int i = 0; i < dim_n; i++) if (dims[i].id == id && dims[i].dim < 100) { wcscpy_s(dims[i].gdi, 32, gdi); moved = 1; }
    LeaveCriticalSection(&dim_cs);
    if (moved && tray) PostMessageW(tray, WM_DIM, 0, 0);
}
static int dimmed(void) { int n = 0; EnterCriticalSection(&dim_cs); for (int i = 0; i < dim_n; i++) n |= dims[i].dim < 100; LeaveCriticalSection(&dim_cs); return n; }
static void dim_apply(void) {                       // tray thread only: it owns the windows
    EnterCriticalSection(&dim_cs);
    for (int i = 0; i < dim_n; i++) {
        DEVMODEW m = {0}; m.dmSize = sizeof m;
        if (dims[i].dim >= 100 || !EnumDisplaySettingsW(dims[i].gdi, ENUM_CURRENT_SETTINGS, &m)) {
            if (dims[i].h) { DestroyWindow(dims[i].h); dims[i].h = NULL; }
            continue;
        }
        if (!dims[i].h) {
            dims[i].h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                L"AshlarDisplayDim", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, GetModuleHandleW(NULL), NULL);
            if (!dims[i].h) continue;
            SetWindowDisplayAffinity(dims[i].h, WDA_EXCLUDEFROMCAPTURE); // screenshots keep normal brightness
        }
        SetLayeredWindowAttributes(dims[i].h, 0, (BYTE)((100 - dims[i].dim) * 255 / 100), LWA_ALPHA);
        SetWindowPos(dims[i].h, HWND_TOPMOST, m.dmPosition.x, m.dmPosition.y, (int)m.dmPelsWidth, (int)m.dmPelsHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    LeaveCriticalSection(&dim_cs);
}

static BOOL CALLBACK pick(HWND h, LPARAM lp) {
    DWORD pid; wchar_t t[64];
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && h != tray && GetWindowTextW(h, t, 64) && !wcscmp(t, L"AshlarDisplay")) { *(HWND *)lp = h; return FALSE; }
    return TRUE;
}
static HWND main_window(void) { HWND h = NULL; EnumWindows(pick, (LPARAM)&h); return h; }
int main_visible(void) {                           // asked by the UI thread, which owns the window
    static HWND h; if (!h || !IsWindow(h)) h = main_window();
    return h && IsWindowVisible(h) && !IsIconic(h);
}
void tray_show_main(void) {
    HWND h = main_window(); if (!h) return;
    ShowWindow(h, IsIconic(h) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(h);
}
void tray_hide_main(void) { HWND h = main_window(); if (h && nid.hWnd) ShowWindowAsync(h, SW_HIDE); }

// The window's close button hides it while the tray icon is there to bring it back. Only the button and
// Alt+F4 arrive as SC_CLOSE; quitting from the tray, an update and Windows itself close the window for real.
static WNDPROC main_proc;
static LRESULT CALLBACK closing(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_SYSCOMMAND && (wp & 0xfff0) == SC_CLOSE && nid.hWnd && cfg_int(L"close_hides", 1)) {
        ShowWindow(h, SW_HIDE);
        if (!cfg_int(L"close_told", 0)) {           // once, so nobody wonders where it went
            NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = nid.hWnd, .uID = nid.uID, .uFlags = NIF_INFO, .dwInfoFlags = NIIF_NONE };
            wcscpy_s(n.szInfoTitle, 64, tr(L"AshlarDisplay is still running")); wcscpy_s(n.szInfo, 256, tr(L"Double-click the tray icon to open it. Quit from its menu."));
            Shell_NotifyIconW(NIM_MODIFY, &n); cfg_set_int(L"close_told", 1);
        }
        return 0;
    }
    return CallWindowProcW(main_proc, h, msg, wp, lp);
}

// Mica behind the whole window. The UI paints translucent layers over it, and an opaque background
// when Windows does not offer the material.
static volatile LONG backdrop_ok;
static void backdrop_apply(void) {
    HWND w = main_window(); if (!w) return;
    int type = 2; MARGINS all = { -1, -1, -1, -1 };
    backdrop_ok = SUCCEEDED(DwmExtendFrameIntoClientArea(w, &all)) && SUCCEEDED(DwmSetWindowAttribute(w, 38, &type, sizeof type));
}
int backdrop_get(void) { return backdrop_ok != 0; }

// The taskbar's scale and theme decide the icon's size and colour.
static void set_icon(int add) {
    HWND bar = FindWindowW(L"Shell_TrayWnd", NULL); UINT dpi = bar ? GetDpiForWindow(bar) : 96;
    HICON old = nid.hIcon; nid.hIcon = icon_tray(GetSystemMetricsForDpi(SM_CXSMICON, dpi));
    Shell_NotifyIconW(add ? NIM_ADD : NIM_MODIFY, &nid); if (old) DestroyIcon(old);
}
static void reg_hk(HWND h, int id, int packed, int norepeat) {
    int vk = packed & 0xFFFF, mods = (packed >> 16) & 0xF;
    if (vk <= 0) return;
    RegisterHotKey(h, id, (UINT)(mods | (norepeat ? MOD_NOREPEAT : 0)), (UINT)vk);
}
static void hotkeys(HWND h) {
    for (int i = 1; i <= 18; i++) UnregisterHotKey(h, i);
    int on = cfg_int(L"hotkeys", 0);
    int bri_up = cfg_int(L"hk_bri_up", ((MOD_CONTROL | MOD_ALT) << 16) | VK_PRIOR);
    int bri_dn = cfg_int(L"hk_bri_dn", ((MOD_CONTROL | MOD_ALT) << 16) | VK_NEXT);
    if (!on && !dimmed()) return;                   // a dimmed screen always has a way back
    reg_hk(h, 1, bri_up > 0 ? bri_up : (((MOD_CONTROL | MOD_ALT) << 16) | VK_PRIOR), 0);
    if (on || dimmed()) reg_hk(h, 2, bri_dn, 0);
    if (!on) return;
    reg_hk(h, 3, cfg_int(L"hk_mute", ((MOD_CONTROL | MOD_ALT) << 16) | 'M'), 1);
    reg_hk(h, 4, cfg_int(L"hk_vol_up", ((MOD_CONTROL | MOD_ALT) << 16) | VK_UP), 0);
    reg_hk(h, 5, cfg_int(L"hk_vol_dn", ((MOD_CONTROL | MOD_ALT) << 16) | VK_DOWN), 0);
    for (uint32_t id = 1; id <= 8; id++) {
        int hk = scene_hotkey_get(id);
        if (hk > 0) reg_hk(h, 10 + (int)id, hk, 1);
    }
}
void tray_quit(void) { HWND w = main_window(); if (w) PostMessageW(w, WM_CLOSE, 0, 0); }
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    static int was_open;
    if (taskbar_created && msg == taskbar_created) { set_icon(1); return 0; }
    switch (msg) {
    case WM_TRAY:
        if (lp == WM_LBUTTONDOWN || lp == WM_RBUTTONDOWN) was_open = panel_open_or_just_closed();
        else if (lp == WM_LBUTTONUP || lp == WM_RBUTTONUP) { if (was_open) panel_close(); else panel_open(h, nid.uID); was_open = 0; }
        else if (lp == WM_LBUTTONDBLCLK) { panel_close(); tray_show_main(); was_open = 1; }
        return 0;
    case WM_HOTKEY: {
        int bstep = cfg_int(L"bri_step", 10), vstep = cfg_int(L"vol_step", 5);
        if (bstep < 1) bstep = 1; else if (bstep > 50) bstep = 50;
        if (vstep < 1) vstep = 1; else if (vstep > 50) vstep = 50;
        if (wp == 1) display_brightness(bstep, 1);
        else if (wp == 2) display_brightness(-bstep, 1);
        else if (wp == 3) audio_toggle_mute();
        else if (wp == 4) audio_volume(vstep);
        else if (wp == 5) audio_volume(-vstep);
        else if (wp >= 11 && wp <= 18) scene_set((uint32_t)(wp - 10), SCN_APPLY, 1);
        return 0;
    }
    case WM_PREFS: hotkeys(h); backdrop_apply(); return 0;
    case WM_DIM: {
        static int was; int now = dimmed();
        dim_apply();
        if (now != was) { was = now; hotkeys(h); if (now) SetTimer(h, 1, 1000, NULL); else KillTimer(h, 1); }
        return 0;
    }
    case WM_SETTINGCHANGE: if (lp && !wcscmp((const wchar_t *)lp, L"ImmersiveColorSet")) set_icon(0); return 0;
    case WM_TIMER:
        if (wp == 2) {                              // the window's own icon, once it exists
            HWND w = main_window(); if (!w) return 0;
            KillTimer(h, 2); backdrop_apply();
            if (!main_proc) { main_proc = (WNDPROC)GetWindowLongPtrW(w, GWLP_WNDPROC); if (main_proc) SetWindowLongPtrW(w, GWLP_WNDPROC, (LONG_PTR)closing); }
            PostMessageW(w, WM_SETICON, ICON_BIG, (LPARAM)icon_app(64)); PostMessageW(w, WM_SETICON, ICON_SMALL, (LPARAM)icon_app(32)); return 0;
        }
        if (wp == 3) {                              // ask about a new layout even when the window is hidden
            HWND w = main_window(); KillTimer(h, 3);
            if (display_get(0, D_REVERT) > 0 && !panel_visible() && !(w && IsWindowVisible(w) && !IsIconic(w))) panel_open(h, nid.uID);
            return 0;
        }
        dim_apply(); return 0;           // stay above windows that became topmost later
    case WM_DISPLAYCHANGE: dim_apply(); display_refresh(); SetTimer(h, 3, 900, NULL); return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) plugin_event(ASH_EV_SUSPEND);
        else if (wp == PBT_APMRESUMEAUTOMATIC) { plugin_event(ASH_EV_RESUME); scene_event(SCN_EV_WAKE); }
        return TRUE;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION: if (wp) fx_stop(); if (wp && !(lp & ENDSESSION_LOGOFF)) plugin_event(ASH_EV_SHUTDOWN); return 0;
    case WM_QUITTRAY: DestroyWindow(h); return 0;
    case WM_DESTROY: Shell_NotifyIconW(NIM_DELETE, &nid); PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI run(void *arg) {
    (void)arg;
    WNDCLASSW wc = { .lpfnWndProc = proc, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"AshlarDisplayTray" };
    WNDCLASSW dc = { .lpfnWndProc = DefWindowProcW, .hInstance = wc.hInstance, .lpszClassName = L"AshlarDisplayDim", .hbrBackground = GetStockObject(BLACK_BRUSH) };
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    RegisterClassW(&dc); RegisterClassW(&wc); taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    // A hidden top-level window: message-only windows do not get power or shutdown broadcasts.
    HWND h = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    if (!h) return 1;
    tray = h;
    nid = (NOTIFYICONDATAW){ .cbSize = sizeof nid, .hWnd = h, .uID = 1, .uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP, .uCallbackMessage = WM_TRAY };
    wcscpy_s(nid.szTip, 128, L"AshlarDisplay");
    set_icon(1); SetTimer(h, 2, 300, NULL);
    hotkeys(h);
    MSG m; while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
static HANDLE thread;
void tray_init(void) { InitializeCriticalSection(&dim_cs); }
void tray_start(void) { thread = CreateThread(NULL, 0, run, NULL, 0, NULL); }
void tray_stop(void) { if (tray) { PostMessageW(tray, WM_QUITTRAY, 0, 0); WaitForSingleObject(thread, 1000); } }
void tray_prefs_changed(void) { if (tray) PostMessageW(tray, WM_PREFS, 0, 0); }

static const wchar_t RUN[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
int autostart_get(void) { return RegGetValueW(HKEY_CURRENT_USER, RUN, L"AshlarDisplay", RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS; }
void autostart_set(int on) {
    if (!on) { RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, L"AshlarDisplay"); return; }
    wchar_t p[MAX_PATH], q[MAX_PATH + 2]; DWORD n = GetModuleFileNameW(NULL, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    swprintf_s(q, MAX_PATH + 2, L"\"%s\"", p);
    RegSetKeyValueW(HKEY_CURRENT_USER, RUN, L"AshlarDisplay", REG_SZ, q, (DWORD)((wcslen(q) + 1) * sizeof *q));
}
