// Notification-area icon, global shortcuts, power events and the Start with Windows entry.
#include "ash.h"
#include <shellapi.h>
#include <dwmapi.h>
#include <stdio.h>

#define WM_TRAY (WM_APP + 1)
#define WM_PREFS (WM_APP + 2)
#define WM_QUITTRAY (WM_APP + 3)
#define WM_DIM (WM_APP + 4)
#define WM_LEVEL (WM_APP + 5)
#define WM_SCROLL_ICON (WM_APP + 6)
#define WM_HIDE_MAIN (WM_APP + 7)
#define WM_IDENTIFY (WM_APP + 8)

static HWND tray; static UINT taskbar_created; static NOTIFYICONDATAW nid;
static HANDLE open_main;
static volatile LONG tray_only, quitting;
static HWND volatile main_hwnd;
static volatile LONG pending_hide;

// Software dimming: two click-through tiles avoid a fullscreen window. Both belong to this process, so
// quitting always brings the picture back.
typedef struct { wchar_t gdi[32]; int dim, dirty; } DimTarget;
static struct { uint32_t id; DimTarget target; HWND h[2]; } dims[16];
static int dim_n, dim_pending;
static CRITICAL_SECTION dim_cs;
// One message represents all outstanding opacity changes, even when several
// synced displays are dragged together. dim_cs protects only the targets.
static void queue_dim(DimTarget *d, const wchar_t *gdi, int value) {
    if (d->dim != value || wcscmp(d->gdi, gdi)) {
        d->dim = value;
        wcscpy_s(d->gdi, 32, gdi);
        d->dirty = 1;
    }
    if (d->dirty && !dim_pending && tray) dim_pending = PostMessageW(tray, WM_DIM, 0, 0);
}
void dim_set(uint32_t id, const wchar_t *gdi, int dim) {
    EnterCriticalSection(&dim_cs);
    int i = 0; while (i < dim_n && dims[i].id != id) i++;
    if (i == dim_n && dim_n < 16) { dim_n++; dims[i].id = id; dims[i].target.dim = 100; }
    if (i < dim_n) queue_dim(&dims[i].target, gdi, dim);
    LeaveCriticalSection(&dim_cs);
}
void dim_moved(uint32_t id, const wchar_t *gdi) {
    EnterCriticalSection(&dim_cs);
    for (int i = 0; i < dim_n; i++) if (dims[i].id == id && dims[i].target.dim < 100)
        queue_dim(&dims[i].target, gdi, dims[i].target.dim);
    LeaveCriticalSection(&dim_cs);
}
static int dimmed(void) {
    int any = 0;
    EnterCriticalSection(&dim_cs);
    for (int i = 0; i < dim_n; i++) any |= dims[i].target.dim < 100;
    LeaveCriticalSection(&dim_cs);
    return any;
}
static void dim_apply(int topology) {
    // Window creation and driver calls must not block slider input. All
    // window handles and cached rectangles are owned by the tray thread.
    static struct { wchar_t gdi[32]; RECT rect; int valid; } geometry[16];
    DimTarget targets[16];
    EnterCriticalSection(&dim_cs);
    int count = dim_n;
    for (int i = 0; i < count; i++) {
        targets[i] = dims[i].target;
        dims[i].target.dirty = 0;
    }
    if (!topology) dim_pending = 0;
    LeaveCriticalSection(&dim_cs);
    for (int i = 0; i < count; i++) {
        DimTarget *d = &targets[i];
        if (topology) geometry[i].valid = 0;
        if (!d->dirty && !topology) continue;
        int show = d->dim < 100 && *d->gdi;
        int position = !geometry[i].valid || wcscmp(geometry[i].gdi, d->gdi);
        if (show && position) {
            DEVMODEW m = { .dmSize = sizeof m };
            show = EnumDisplaySettingsW(d->gdi, ENUM_CURRENT_SETTINGS, &m);
            geometry[i].valid = show;
            if (show) {
                wcscpy_s(geometry[i].gdi, 32, d->gdi);
                geometry[i].rect = (RECT){ m.dmPosition.x, m.dmPosition.y,
                    m.dmPosition.x + (LONG)m.dmPelsWidth, m.dmPosition.y + (LONG)m.dmPelsHeight };
            }
        }
        RECT r = geometry[i].rect;
        int middle = r.left + (r.right - r.left) / 2;
        for (int tile = 0; tile < 2; tile++) {
            HWND *h = &dims[i].h[tile];
            if (!show) {
                if (*h) DestroyWindow(*h);
                *h = NULL;
                continue;
            }
            int create = !*h;
            if (create) {
                *h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                    L"AshlarDisplayDim", L"", WS_POPUP, 0, 0, 1, 1, NULL, NULL, GetModuleHandleW(NULL), NULL);
                if (!*h) continue;
                SetWindowDisplayAffinity(*h, WDA_EXCLUDEFROMCAPTURE);
            }
            SetLayeredWindowAttributes(*h, 0, (BYTE)((100 - d->dim) * 255 / 100), LWA_ALPHA);
            if (position || create)
                SetWindowPos(*h, NULL, tile ? middle : r.left, r.top, tile ? r.right - middle : middle - r.left,
                    r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
}

static BOOL CALLBACK pick(HWND h, LPARAM lp) {
    DWORD pid; wchar_t t[64];
    GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && h != tray && GetWindowTextW(h, t, 64) && !wcscmp(t, L"AshlarDisplay")) { *(HWND *)lp = h; return FALSE; }
    return TRUE;
}
static HWND main_window(void) { return main_hwnd; }
int main_visible(void) {
    HWND h = main_window();
    return h && IsWindowVisible(h) && !IsIconic(h);
}
void tray_show_main(void) {
    if (tray_only) { SetEvent(open_main); return; }
    InterlockedExchange(&pending_hide, 0);
    HWND h = main_window(); if (!h) return;
    ShowWindowAsync(h, IsIconic(h) ? SW_RESTORE : SW_SHOW); SetForegroundWindow(h);
}
void tray_hide_main(void) {
    if (tray_only) return;
    InterlockedExchange(&pending_hide, 1);
    HWND h = main_window(); if (h) PostMessageW(h, WM_HIDE_MAIN, 0, 0);
}
void tray_bind(HWND window) {
    main_hwnd = window;
    audio_look(); display_look();
    if (quitting) PostMessageW(window, WM_CLOSE, 0, 0);
    else if (pending_hide) PostMessageW(window, WM_HIDE_MAIN, 0, 0);
}
void tray_unbind(int notify) {
    InterlockedExchange(&tray_only, 1);
    main_hwnd = NULL;
    InterlockedExchange(&pending_hide, 0);
    if (notify && nid.hWnd && !cfg_int(L"close_told", 0)) {
        NOTIFYICONDATAW n = { .cbSize = sizeof n, .hWnd = nid.hWnd, .uID = nid.uID, .uFlags = NIF_INFO, .dwInfoFlags = NIIF_NONE };
        wcscpy_s(n.szInfoTitle, 64, tr(L"AshlarDisplay is still running")); wcscpy_s(n.szInfo, 256, tr(L"Double-click the tray icon to open it. Quit from its menu."));
        Shell_NotifyIconW(NIM_MODIFY, &n); cfg_set_int(L"close_told", 1);
    }
}

// The window's close button hides it while the tray icon is there to bring it back. Only the button and
// Alt+F4 arrive as SC_CLOSE; quitting from the tray, an update and Windows itself close the window for real.
static WNDPROC main_proc;
#ifdef ASH_COMPACT
int ash_paint(HWND h, UINT msg);
#endif
static LRESULT CALLBACK closing(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
#ifdef ASH_COMPACT
    if ((msg == WM_PAINT || msg == WM_ERASEBKGND) && ash_paint(h, msg)) return msg == WM_ERASEBKGND;
#endif
    if (msg == WM_HIDE_MAIN || (msg == WM_SYSCOMMAND && (wp & 0xfff0) == SC_CLOSE)) {
        if (window_closing(h, msg == WM_HIDE_MAIN)) ShowWindow(h, SW_HIDE);
        PostMessageW(h, WM_CLOSE, 0, 0);
        return 0;
    }
    if (msg == WM_NCDESTROY) main_hwnd = NULL;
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
// The window process installs its subclass before dispatching input.
void ash_attach(void) {
    HWND h = NULL; EnumThreadWindows(GetCurrentThreadId(), pick, (LPARAM)&h);
    if (!h) return;
    main_proc = (WNDPROC)SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)closing);
    main_hwnd = h;
    WINDOWPLACEMENT placement = {0};
    window_attached(h, &placement);
    if (placement.length) {
        if (placement.showCmd != SW_SHOWMAXIMIZED) placement.showCmd = SW_SHOWNORMAL;
        SetWindowPlacement(h, &placement);
    }
    if (!IsWindowVisible(h)) ShowWindow(h, SW_SHOWNORMAL);
    SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)icon_app(64));
    SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)icon_app(32));
    backdrop_apply();
}

// The taskbar's scale and theme decide the icon's size and colour.
enum { TR_PRIMARY, TR_SINGLE, TR_ALL, TR_EACH };
enum { ICON_LIMIT = 16 };
static NOTIFYICONDATAW extra[ICON_LIMIT - 1];
static struct { uint32_t id; int value, added; } slots[ICON_LIMIT];
static int icon_count, current_mode;
static UINT hovered;
static void stop_wheel(void);
static NOTIFYICONDATAW *icon_at(int i) { return i ? &extra[i - 1] : &nid; }

int tray_mode(void) {
    int m = cfg_int(L"tray_mode", TR_PRIMARY);
    return m >= TR_PRIMARY && m <= TR_EACH ? m : TR_PRIMARY;
}
void tray_select(int mode, uint32_t id) {
    if (mode < TR_PRIMARY || mode > TR_EACH) return;
    if (mode == TR_SINGLE && id) cfg_set_int(L"tray_target", (int)id);
    cfg_set_int(L"tray_mode", mode);
    tray_prefs_changed();
}
static void remove_icon(int i) {
    NOTIFYICONDATAW *n = icon_at(i);
    if (slots[i].added) Shell_NotifyIconW(NIM_DELETE, n);
    if (n->hIcon) DestroyIcon(n->hIcon);
    n->hIcon = NULL;
    slots[i].added = 0;
}
// add = 1 after Explorer starts, 0 for a settings/theme change, -1 for display updates.
static void set_icon(int add) {
    int mode = tray_mode(), count = 0, sum = 0;
    uint32_t ids[ICON_LIMIT] = {0};
    int values[ICON_LIMIT] = {0};
    int total = display_count();
    for (int i = 0; i < total && count < ICON_LIMIT; i++) {
        uint32_t id = display_id(i);
        if (!id || display_get(id, D_ON) != 1) continue;
        ids[count] = id;
        values[count] = display_get(id, D_TRAY_LEVEL);
        sum += values[count++];
    }
    int wanted = mode == TR_EACH && count ? count : 1;
    int changed = current_mode != mode || wanted != icon_count;
    if (mode != TR_EACH || !count) {
        uint32_t id = mode == TR_SINGLE ? (uint32_t)cfg_int(L"tray_target", 0) : display_primary();
        ids[0] = id && display_get(id, D_ON) == 1 ? id : 0;
        values[0] = !ids[0] ? -1 : mode == TR_ALL && count ? (sum + count / 2) / count : display_get(id, D_TRAY_LEVEL);
    }
    for (int i = 0; i < wanted; i++) if (slots[i].id != ids[i]) changed = 1;
    if (changed || add == 1) stop_wheel();
    for (int i = wanted; i < icon_count; i++) remove_icon(i);
    icon_count = wanted;
    current_mode = mode;
    for (int i = 0; i < wanted; i++) {
        if (add < 0 && !changed && slots[i].added && slots[i].value == values[i]) continue;
        NOTIFYICONDATAW *n = icon_at(i);
        if (i) *n = (NOTIFYICONDATAW){ .cbSize = sizeof *n, .hWnd = tray, .uID = i + 1,
            .uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP, .uCallbackMessage = WM_TRAY, .hIcon = n->hIcon };
        slots[i].id = ids[i];
        slots[i].value = values[i];
        if (!ids[i]) wcscpy_s(n->szTip, 128, L"AshlarDisplay");
        else if (mode == TR_ALL) swprintf_s(n->szTip, 128, L"AshlarDisplay  ·  %d ×  ☀  ·  Ø %d%%", count, values[i]);
        else {
            uint8_t utf[320] = {0}; wchar_t name[96] = L"";
            int len = display_text(ids[i], utf, sizeof utf);
            if (len > 0) MultiByteToWideChar(CP_UTF8, 0, (char *)utf, len, name, 95);
            if (mode == TR_EACH) swprintf_s(n->szTip, 128, L"%d · %s  ·  %d%%", i + 1, name, values[i]);
            else swprintf_s(n->szTip, 128, L"%s  ·  %d%%", name, values[i]);
        }
        UINT dpi = GetDpiForWindow(FindWindowW(L"Shell_TrayWnd", NULL));
        HICON old = n->hIcon;
        n->hIcon = icon_tray(GetSystemMetricsForDpi(SM_CXSMICON, dpi ? dpi : 96), cfg_int(L"tray_number", 1) ? values[i] : -1);
        int create = add == 1 || !slots[i].added;
        slots[i].added = Shell_NotifyIconW(create ? NIM_ADD : NIM_MODIFY, n)
            || Shell_NotifyIconW(create ? NIM_MODIFY : NIM_ADD, n);
        if (old) DestroyIcon(old);
    }
}
// Icon rasterisation and synchronous Explorer calls can take longer than
// an input frame. Keep the final value, at most one shell update per 80 ms.
static volatile LONG level_pending;
void tray_level_changed(void) {
    if (tray && !InterlockedExchange(&level_pending, 1) && !PostMessageW(tray, WM_LEVEL, 0, 0))
        InterlockedExchange(&level_pending, 0);
}
static void update_level_icon(void) {
    InterlockedExchange(&level_pending, 0);
    set_icon(-1);
}
void tray_identify(void) { if (tray) PostMessageW(tray, WM_IDENTIFY, 0, 0); }

// Explorer sends hover notifications but no wheel messages. Listen only while the
// pointer is on our own icon. Keep display I/O and shell calls out of the hook.
static HHOOK wheel_hook;
static RECT wheel_rect;
static int wheel_delta;
static LRESULT CALLBACK wheel_proc(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && wp == WM_MOUSEWHEEL) {
        const MSLLHOOKSTRUCT *e = (const MSLLHOOKSTRUCT *)lp;
        if (PtInRect(&wheel_rect, e->pt)) {
            PostMessageW(tray, WM_SCROLL_ICON, (WPARAM)(short)HIWORD(e->mouseData), hovered);
            return 1;
        }
    }
    return CallNextHookEx(NULL, code, wp, lp);
}
static void stop_wheel(void) {
    if (wheel_hook) UnhookWindowsHookEx(wheel_hook);
    wheel_hook = NULL; hovered = 0; wheel_delta = 0; KillTimer(tray, 4);
}
static void hover_icon(UINT uid) {
    if (!uid || uid > (UINT)icon_count || !slots[uid - 1].id) { stop_wheel(); return; }
    if (hovered != uid) { wheel_delta = 0; hovered = uid; }
    NOTIFYICONIDENTIFIER icon = { .cbSize = sizeof icon, .hWnd = tray, .uID = uid };
    POINT p;
    if (!cfg_int(L"tray_wheel", 1) || !GetCursorPos(&p) ||
        Shell_NotifyIconGetRect(&icon, &wheel_rect) != S_OK || !PtInRect(&wheel_rect, p)) { stop_wheel(); return; }
    if (!wheel_hook) wheel_hook = SetWindowsHookExW(WH_MOUSE_LL, wheel_proc, GetModuleHandleW(NULL), 0);
    if (wheel_hook) SetTimer(tray, 4, 150, NULL);
}
static HWINEVENTHOOK foreground;
static void CALLBACK focus_changed(HWINEVENTHOOK hook, DWORD event, HWND window, LONG obj, LONG child, DWORD tid, DWORD time) {
    if (window && tray && window != main_window()) SetTimer(tray, 5, 500, NULL);
}
static void watch_apps(void) {
    int enabled = scene_has_apps();
    if (enabled && !foreground) foreground = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, NULL,
        focus_changed, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    if (!enabled && foreground) { UnhookWinEvent(foreground); foreground = NULL; KillTimer(tray, 5); }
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
void tray_quit(void) {
    InterlockedExchange(&quitting, 1);
    if (tray_only) { SetEvent(open_main); return; }
    HWND w = main_window(); if (w) PostMessageW(w, WM_CLOSE, 0, 0);
}
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    static int was_open;
    if (taskbar_created && msg == taskbar_created) { set_icon(1); return 0; }
    switch (msg) {
    case WM_COPYDATA: return cli_receive(h, (HWND)wp, (const COPYDATASTRUCT *)lp);
    case WM_TRAY:
        if (lp == WM_MOUSEMOVE && (!wheel_hook || hovered != (UINT)wp)) hover_icon((UINT)wp);
        if (lp == WM_LBUTTONDOWN || lp == WM_RBUTTONDOWN) was_open = panel_open_or_just_closed();
        else if (lp == WM_LBUTTONUP || lp == WM_RBUTTONUP) { if (was_open) panel_close(); else panel_open(h, (UINT)wp); was_open = 0; }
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
        if (wp == 1 || wp == 2) osd_brightness(0);
        if (wp >= 3 && wp <= 5) osd_volume();
        return 0;
    }
    case WM_IDENTIFY: osd_identify(); return 0;
    case WM_PREFS: hotkeys(h); set_icon(0); watch_apps(); if (!cfg_int(L"tray_wheel", 1)) stop_wheel(); return 0;
    case WM_LEVEL:
        if (!SetTimer(h, 6, 80, NULL)) update_level_icon();
        return 0;
    case WM_SCROLL_ICON: {
        if (!wheel_hook || !hovered || lp != hovered || hovered > (UINT)icon_count) return 0;
        wheel_delta += (int)wp;
        int steps = wheel_delta / WHEEL_DELTA; wheel_delta %= WHEEL_DELTA;
        if (!steps) return 0;
        int all = current_mode == TR_ALL;
        int n = all ? display_count() : 1;
        for (int i = 0; i < n; i++) {
            uint32_t id = all ? display_id(i) : slots[hovered - 1].id;
            if (id && display_get(id, D_ON) == 1)
                display_set_one(id, D_TRAY_LEVEL, display_get(id, D_TRAY_LEVEL) + steps);
        }
        osd_brightness(all ? 0 : slots[hovered - 1].id);
        return 0;
    }
    case WM_DIM: {
        static int was;
        dim_apply(0);
        int now = dimmed();
        if (now != was) { was = now; hotkeys(h); }
        return 0;
    }
    case WM_SETTINGCHANGE:
        if (lp && !wcscmp((const wchar_t *)lp, L"ImmersiveColorSet")) set_icon(0);
        if (lp && !wcscmp((const wchar_t *)lp, L"Display")) display_look();
        return 0;
    case WM_TIMECHANGE: scene_event(0); return 0;
    case WM_TIMER:
        if (wp == 6) { KillTimer(h, 6); update_level_icon(); return 0; }
        if (wp == 4) { hover_icon(hovered); return 0; }
        if (wp == 5) { KillTimer(h, 5); if (foreground && GetForegroundWindow() != main_window()) scene_foreground(); return 0; }
        if (wp == 3) {                              // ask about a new layout even when the window is hidden
            HWND w = main_window(); KillTimer(h, 3);
            if (display_get(0, D_REVERT) > 0 && !panel_visible() && !(w && IsWindowVisible(w) && !IsIconic(w))) panel_open(h, nid.uID);
            return 0;
        }
        return 0;
    case WM_DISPLAYCHANGE: dim_apply(1); display_refresh(); SetTimer(h, 3, 900, NULL); return 0;
    case WM_POWERBROADCAST:
        if (wp == PBT_APMSUSPEND) plugin_event(ASH_EV_SUSPEND);
        else if (wp == PBT_APMRESUMEAUTOMATIC) { audio_devices_changed(); display_refresh(); plugin_event(ASH_EV_RESUME); scene_event(SCN_EV_WAKE); }
        return TRUE;
    case WM_QUERYENDSESSION: return TRUE;
    case WM_ENDSESSION: if (wp) fx_stop(); if (wp && !(lp & ENDSESSION_LOGOFF)) plugin_event(ASH_EV_SHUTDOWN); return 0;
    case WM_CLOSE: tray_quit(); return 0;
    case WM_QUITTRAY: DestroyWindow(h); return 0;
    case WM_DESTROY:
        osd_close();
        stop_wheel(); if (foreground) UnhookWinEvent(foreground);
        for (int i = 0; i < icon_count; i++) remove_icon(i);
        PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static DWORD WINAPI run(void *arg) {
    (void)arg;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Tray and panel");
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
    dim_apply(1);
    set_icon(1);
    hotkeys(h); watch_apps();
    MSG m; while (GetMessageW(&m, NULL, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); }
    return 0;
}
static HANDLE thread;
void tray_init(void) {
    InitializeCriticalSection(&dim_cs);
    open_main = CreateEventW(NULL, FALSE, FALSE, NULL);
    tray_only = start_hidden && open_main != NULL;
}
int tray_wait_main(void) {
    if (quitting || (tray_only && (!thread || !open_main))) return 0;
    if (tray_only && thread) {
        HANDLE handles[] = { open_main, thread };
        if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0) return 0;
    }
    InterlockedExchange(&tray_only, 0);
    return !quitting;
}
void tray_start(void) { thread = CreateThread(NULL, 0, run, NULL, 0, NULL); }
void tray_stop(void) { if (tray) { PostMessageW(tray, WM_QUITTRAY, 0, 0); WaitForSingleObject(thread, 1000); } }
void tray_prefs_changed(void) { ui_dirty(); if (tray) PostMessageW(tray, WM_PREFS, 0, 0); }

static const wchar_t RUN[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
int autostart_get(void) { return RegGetValueW(HKEY_CURRENT_USER, RUN, L"AshlarDisplay", RRF_RT_REG_SZ, NULL, NULL, NULL) == ERROR_SUCCESS; }
void autostart_set(int on) {
    if (!on) { RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, L"AshlarDisplay"); return; }
    wchar_t p[MAX_PATH], q[MAX_PATH + 32]; DWORD n = GetModuleFileNameW(NULL, p, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    swprintf_s(q, _countof(q), L"\"%s\" --tray%s", p, portable ? L" --portable" : L"");
    RegSetKeyValueW(HKEY_CURRENT_USER, RUN, L"AshlarDisplay", REG_SZ, q, (DWORD)((wcslen(q) + 1) * sizeof *q));
}
