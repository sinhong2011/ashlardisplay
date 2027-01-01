// Exported entry points, settings file and small helpers.
#include "ash.h"
#include <shlobj.h>
#include <stdio.h>

// A window program: Windows opens no console beside it. The entry point stays the ordinary main.
#pragma comment(linker, "/subsystem:windows /entry:mainCRTStartup")

volatile LONG g_stop = 0;

uint32_t ash_hash(const wchar_t *s) {
    uint32_t h = 2166136261u;
    for (; *s; s++) { h ^= (uint32_t)*s; h *= 16777619u; }
    h &= 0x7fffffffu;
    return h ? h : 1u;
}

int ash_utf8(const wchar_t *w, uint8_t *out, size_t cap) {
    char tmp[1024];
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, tmp, sizeof tmp, NULL, NULL);
    if (n <= 1) return 0;
    n--;
    if ((size_t)n > cap) {
        n = (int)cap;
        while (n > 0 && ((unsigned char)tmp[n] & 0xC0) == 0x80) n--;
    }
    memcpy(out, tmp, (size_t)n);
    return n;
}

static const wchar_t *cfg_path(void) {
    static wchar_t path[MAX_PATH];
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
    BOOL pending = FALSE;
    InitOnceBeginInitialize(&once, 0, &pending, NULL);
    if (pending) {
        wchar_t base[MAX_PATH] = L"";
        if (portable) {
            GetModuleFileNameW(NULL, path, MAX_PATH);
            wchar_t *slash = wcsrchr(path, L'\\'); if (slash) *slash = 0;
        } else {
            SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, base);
            _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%s\\AshlarDisplay", base);
            CreateDirectoryW(path, NULL);
        }
        wcsncat_s(path, MAX_PATH, L"\\settings.ini", _TRUNCATE);
        InitOnceComplete(&once, 0, NULL);
    }
    return path;
}
void cfg_set_text(const wchar_t *k, const wchar_t *v);
// Numbers are kept in memory: the window asks for them twice a second, and a dragged slider changes
// one on every step. They reach the file a moment after the last change, and on exit.
static struct { wchar_t k[32]; int v, known, dirty; } nums[128]; static int num_n;
static SRWLOCK num_lock = SRWLOCK_INIT; static PTP_TIMER num_timer;
static int num_at(const wchar_t *k) {               // num_lock held
    int i = 0; while (i < num_n && wcscmp(nums[i].k, k)) i++;
    if (i < num_n) return i;
    if (num_n == 128 || wcslen(k) > 31) return -1;
    wcscpy_s(nums[num_n].k, 32, k); return num_n++;
}
void cfg_flush(void) {
    for (int i = 0; i < 128; i++) {
        wchar_t b[16], k[32]; int go = 0;
        AcquireSRWLockExclusive(&num_lock);
        if (i < num_n && nums[i].dirty) { go = 1; nums[i].dirty = 0; wcscpy_s(k, 32, nums[i].k); _snwprintf_s(b, 16, _TRUNCATE, L"%d", nums[i].v); }
        ReleaseSRWLockExclusive(&num_lock);
        if (go) cfg_set_text(k, b);
    }
}
static VOID CALLBACK num_due(PTP_CALLBACK_INSTANCE a, PVOID b, PTP_TIMER t) { (void)a; (void)b; (void)t; cfg_flush(); }
int cfg_int(const wchar_t *k, int def) {
    int v = 0, known = 0;
    AcquireSRWLockShared(&num_lock);
    for (int i = 0; i < num_n; i++) if (!wcscmp(nums[i].k, k)) { v = nums[i].v; known = nums[i].known; }
    ReleaseSRWLockShared(&num_lock);
    if (known) return v;
    v = (int)GetPrivateProfileIntW(L"app", k, def, cfg_path());
    AcquireSRWLockExclusive(&num_lock);
    int i = num_at(k); if (i >= 0) { if (nums[i].known) v = nums[i].v; else { nums[i].v = v; nums[i].known = 1; } }
    ReleaseSRWLockExclusive(&num_lock);
    return v;
}
void cfg_set_int(const wchar_t *k, int v) {
    AcquireSRWLockExclusive(&num_lock);
    int i = num_at(k); if (i >= 0) { nums[i].v = v; nums[i].known = nums[i].dirty = 1; }
    if (!num_timer) num_timer = CreateThreadpoolTimer(num_due, NULL, NULL);
    PTP_TIMER t = num_timer; ReleaseSRWLockExclusive(&num_lock);
    if (i < 0) { wchar_t b[16]; _snwprintf_s(b, 16, _TRUNCATE, L"%d", v); cfg_set_text(k, b); }
    else if (t) { FILETIME due; ULARGE_INTEGER n; n.QuadPart = (ULONGLONG)-4000000LL; due.dwLowDateTime = n.LowPart; due.dwHighDateTime = n.HighPart; SetThreadpoolTimer(t, &due, 0, 0); }
    else cfg_flush();
}
void cfg_text_in(const wchar_t *s, const wchar_t *k, wchar_t *out, DWORD cap) { GetPrivateProfileStringW(s, k, L"", out, cap, cfg_path()); }
void cfg_set_text_in(const wchar_t *s, const wchar_t *k, const wchar_t *v) { WritePrivateProfileStringW(s, k, v, cfg_path()); }
void cfg_text(const wchar_t *k, wchar_t *out, DWORD cap) { cfg_text_in(L"app", k, out, cap); }
void cfg_set_text(const wchar_t *k, const wchar_t *v) { cfg_set_text_in(L"app", k, v); }

void ash_start(void) {
    static LONG started = 0;
    if (InterlockedExchange(&started, 1)) return;
    WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    tray_init(); display_start(); fx_init(); audio_start(); fx_start(); tray_start(); plugin_start(); scene_start(); update_start();
}
void ash_stop(void) { InterlockedExchange(&g_stop, 1); update_stop(); scene_stop(); fx_stop(); audio_stop(); display_stop(); plugin_stop(); tray_stop(); cfg_flush(); }

int32_t ash_count(int32_t kind) {
    if (kind == K_DISPLAY) return display_count();
    if (kind == K_DEVICE || kind == K_APP || kind == K_MIC) return audio_count(kind);
    if (kind == K_PLUGIN) return plugin_count();
    if (kind == K_SHOP) return shop_count();
    if (kind == K_SCENE) return scene_count();
    return 0;
}
uint32_t ash_id(int32_t kind, int32_t ix) {
    if (kind == K_DISPLAY) return display_id(ix);
    if (kind == K_DEVICE || kind == K_APP || kind == K_MIC) return audio_id(kind, ix);
    if (kind == K_PLUGIN) return plugin_id(ix);
    if (kind == K_SHOP) return (uint32_t)ix + 1;
    if (kind == K_SCENE) return scene_id(ix);
    return 0;
}
static AshItem items[MAX_ITEMS]; static int items_n;    // the list being read, on the UI thread
int32_t ash_get(int32_t kind, uint32_t id, int32_t f) {
    switch (kind) {
    case K_DISPLAY: return display_get(id, f);
    case K_DEVICE: case K_APP: case K_MIC: return audio_get(kind, id, f);
    case K_PLUGIN: {
        if (f == PL_ITEMS) return items_n = plugin_items(id, items, MAX_ITEMS);
        if (f < PL_ITEM_AT) return plugin_get(id, f);
        int i = (f - PL_ITEM_AT) / 8, k = (f - PL_ITEM_AT) % 8; if (i >= items_n || k > 5) return -1;
        const AshItem *t = &items[i]; return k == 0 ? t->kind : k == 1 ? t->id : k == 2 ? t->icon : k == 3 ? t->value : k == 4 ? t->flags : t->partner;
    }
    case K_SHOP: return shop_get(id, f);
    case K_SCENE: return scene_get(id, f);
    case K_PREF:
        if (f == P_TRAY) return cfg_int(L"close_hides", 1);
        if (f == P_ALLOW_ZERO) return display_allow_zero();
        if (f == P_TRAY_BRIGHT) return tray_bright_pref();
        if (f == P_TRAY_MODE) return tray_mode();
        if (f == P_TRAY_TARGET) return cfg_int(L"tray_target", 0);
        if (f == P_OSD) return cfg_int(L"osd", 1);
        if (f == P_PANEL_ORDER) return panel_order();
        if (f == P_PANEL_HIDDEN) return cfg_int(L"panel_hidden", 0) & 31;
        if (f == P_PANEL_FOLDED) return cfg_int(L"panel_folded", 0) & 31;
        if (f == P_NUMBER) return cfg_int(L"tray_number", 1);
        if (f == P_WHEEL) return cfg_int(L"tray_wheel", 1);
        if (f == P_UPDATE_AUTO || f == P_UPDATE || f == P_UPDATE_PCT || f == P_NOTES) return update_get(f);
        if (f == P_BRI_STEP) return cfg_int(L"bri_step", 10);
        if (f == P_VOL_STEP) return cfg_int(L"vol_step", 5);
        if (f == P_HK_BRI_UP) return cfg_int(L"hk_bri_up", ((MOD_CONTROL | MOD_ALT) << 16) | VK_PRIOR);
        if (f == P_HK_BRI_DN) return cfg_int(L"hk_bri_dn", ((MOD_CONTROL | MOD_ALT) << 16) | VK_NEXT);
        if (f == P_HK_VOL_UP) return cfg_int(L"hk_vol_up", ((MOD_CONTROL | MOD_ALT) << 16) | VK_UP);
        if (f == P_HK_VOL_DN) return cfg_int(L"hk_vol_dn", ((MOD_CONTROL | MOD_ALT) << 16) | VK_DOWN);
        if (f == P_HK_MUTE) return cfg_int(L"hk_mute", ((MOD_CONTROL | MOD_ALT) << 16) | 'M');
        if (f == P_LAT) {
            int lat = cfg_int(L"lat", 99999);
            if (lat == 99999) { TIME_ZONE_INFORMATION tz; GetTimeZoneInformation(&tz); lat = tz.Bias == -480 ? 2503 : 3500; }
            return lat;
        }
        if (f == P_LON) {
            int lon = cfg_int(L"lon", 99999);
            if (lon == 99999) { TIME_ZONE_INFORMATION tz; GetTimeZoneInformation(&tz); lon = tz.Bias == -480 ? 12156 : (int)(-tz.Bias * 25); }
            return lon;
        }
        if (f == P_SUNRISE || f == P_SUNSET) { int sr = -1, ss = -1; scene_sun_times(&sr, &ss); return f == P_SUNRISE ? sr : ss; }
        return f == P_HOTKEYS ? cfg_int(L"hotkeys", 0) : f == P_SYNC ? cfg_int(L"sync", 0) : f == P_BACKDROP ? backdrop_get() : f == P_VISIBLE ? main_visible() : f == P_LANG ? lang_pick() : f == P_LANG_NOW ? lang_now() : autostart_get();
    }
    return -1;
}
int32_t ash_notes(uint8_t *out, size_t cap) { return update_notes(out, cap); }
int32_t ash_picture(uint32_t app, uint8_t *out, size_t cap) { return pic_get(app, out, cap); }
void ash_set(int32_t kind, uint32_t id, int32_t f, int32_t v) {
    switch (kind) {
    case K_DISPLAY: if (f == D_IDENTIFY) tray_identify(); else display_set(id, f, v); break;
    case K_DEVICE: case K_APP: case K_MIC: audio_set(kind, id, f, v); break;
    case K_PLUGIN:
        if (f >= PL_ITEM_AT) plugin_set(id, f - PL_ITEM_AT, v);
        else if (f == PL_ENABLE) plugin_enable(id, v); else if (f == PL_SCAN) plugin_scan(); else if (f == PL_FOLDER) plugin_folder();
        break;
    case K_SHOP: shop_fetch(id); break;
    case K_SCENE: scene_set(id, f, v); break;
    case K_PREF:
        if (f == P_HOTKEYS) { cfg_set_int(L"hotkeys", v != 0); tray_prefs_changed(); }
        else if (f == P_LANG) lang_set(v);
        else if (f == P_SYNC) cfg_set_int(L"sync", v != 0);
        else if (f == P_ALLOW_ZERO) display_set_allow_zero(v);
        else if (f == P_OSD) cfg_set_int(L"osd", v != 0);
        else if (f == P_PANEL_ORDER) cfg_set_int(L"panel_order", v);
        else if (f == P_PANEL_HIDDEN) cfg_set_int(L"panel_hidden", v & 31);
        else if (f == P_PANEL_FOLDED) cfg_set_int(L"panel_folded", v & 31);
        else if (f == P_TRAY_BRIGHT && v >= 0 && v <= 3) { cfg_set_int(L"tray_brightness", v); tray_prefs_changed(); }
        else if (f == P_TRAY_MODE) tray_select(v, 0);
        else if (f == P_TRAY_TARGET && v > 0) tray_select(1, (uint32_t)v);
        else if (f == P_NUMBER || f == P_WHEEL) { cfg_set_int(f == P_NUMBER ? L"tray_number" : L"tray_wheel", v != 0); tray_prefs_changed(); }
        else if (f == P_AUTOSTART) autostart_set(v != 0);
        else if (f == P_TRAY) cfg_set_int(L"close_hides", v != 0);
        else if (f == P_BRI_STEP) cfg_set_int(L"bri_step", v < 1 ? 1 : v > 50 ? 50 : v);
        else if (f == P_VOL_STEP) cfg_set_int(L"vol_step", v < 1 ? 1 : v > 50 ? 50 : v);
        else if (f == P_HK_BRI_UP) { cfg_set_int(L"hk_bri_up", v); tray_prefs_changed(); }
        else if (f == P_HK_BRI_DN) { cfg_set_int(L"hk_bri_dn", v); tray_prefs_changed(); }
        else if (f == P_HK_VOL_UP) { cfg_set_int(L"hk_vol_up", v); tray_prefs_changed(); }
        else if (f == P_HK_VOL_DN) { cfg_set_int(L"hk_vol_dn", v); tray_prefs_changed(); }
        else if (f == P_HK_MUTE) { cfg_set_int(L"hk_mute", v); tray_prefs_changed(); }
        else if (f == P_LAT) cfg_set_int(L"lat", v < -9000 ? -9000 : v > 9000 ? 9000 : v);
        else if (f == P_LON) cfg_set_int(L"lon", v < -18000 ? -18000 : v > 18000 ? 18000 : v);
        else if (f == P_UPDATE_AUTO || f == P_UPDATE || f == P_UPDATE_PCT || f == P_NOTES) update_set(f, v);
        break;
    }
    ui_dirty();
}
// Writes UTF-8 without a terminator and returns its length.
int32_t ash_text(int32_t kind, uint32_t id, int32_t f, uint8_t *out, size_t cap) {
    if (kind == K_DISPLAY && f == D_MODEL) { wchar_t name[80]; display_model(id, name); return ash_utf8(name, out, cap); }
    if (kind == K_DISPLAY) return display_text(id, out, cap);
    if (kind == K_DEVICE || kind == K_APP || kind == K_MIC) return audio_text(kind, id, out, cap);
    if (kind == K_PREF || kind == K_SHOP) { wchar_t w[24]; if (kind == K_SHOP) shop_name(id, w, 24); else update_text(f, w, 24); return ash_utf8(w, out, cap); }
    if (kind == K_SCENE) { wchar_t w[128]; if (f == SCN_APP) scene_app(id, w, 128); else scene_name(id, w, 128); return ash_utf8(w, out, cap); }
    if (kind == K_PLUGIN) {
        int i = (f - PL_ITEM_AT) / 8; wchar_t w[192];
        if (f < PL_ITEM_AT) { plugin_name(id, w, 64); return ash_utf8(w, out, cap); }
        if (i >= items_n) return 0;
        const char *t = (f - PL_ITEM_AT) % 8 ? items[i].about : items[i].label; size_t n = strlen(t); if (n > cap) return 0;
        memcpy(out, t, n); return (int32_t)n;
    }
    return 0;
}
uint32_t ash_scene(uint32_t id, int32_t icon, const uint8_t *s, size_t n) { return scene_keep(id, icon, s, n); }
// Returns 1 when the plugin accepted the text.
int32_t ash_plugin_text(uint32_t id, int32_t item, const uint8_t *s, size_t n) { return plugin_set_text(id, item, s, n); }
