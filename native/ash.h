// AshlarDisplay native layer. Each subsystem owns a worker thread and a locked snapshot;
// every ash_* call only touches the snapshot, so the UI thread never waits on hardware.
#pragma once
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include "ash_plugin.h"

enum { K_DISPLAY = 0, K_DEVICE = 1, K_APP = 2, K_PLUGIN = 3, K_PREF = 4, K_SHOP = 5, K_MIC = 6, K_SCENE = 7 };

// Display fields.
enum { D_W, D_H, D_HZ, D_PRIMARY, D_BRIGHT, D_CONTRAST, D_HDR_OK, D_HDR, D_REVERT, D_KEEP, D_HZ_N, D_SDR, D_LEVEL,
    D_RES, D_RES_N, D_ROT, D_SCALE, D_SCALE_N, D_ON, D_WARM, D_GAMMA, D_SOFT, D_MIRROR, D_X, D_Y, D_LIT,
    D_INPUT, D_INPUT_N, D_VOL, D_MUTE, D_RATIO, D_CURVE, D_MODEL, D_IDENTIFY, D_DDC_UNCONFIRMED,
    D_BRIGHT_MODE, D_CONTRAST_UNCONFIRMED, D_TRAY_LEVEL, D_TRAY_LIT,
    D_HZ_AT = 100, D_RES_AT = 200, D_SCALE_AT = 300, D_INPUT_AT = 400 };
// Setting D_X and then D_Y moves a display. D_LIT switches between black and the brightness before it. D_REVERT, D_KEEP and D_MIRROR concern the whole layout and use id 0.
// Fields of an output, app or microphone. A_OUT is the A_TAG of the output an app was sent to, 0 for the default one.
enum { A_VOL, A_MUTE, A_DEFAULT, A_TAG, A_OUT, A_FX, A_BOOST, A_EQ, A_FXBAD = 12, A_PRESET, A_FORM, A_LEVEL, A_ON }; // A_FORM: what an output is, one of Windows' EndpointFormFactor values; // A_BOOST 0-100 is 100%-300%; A_EQ has five bands, 50 is flat
// A_LEVEL is how loud an output or app is right now: 0 silent, else 1 to 100. A_ON is the A_TAG of the output an app is heard on.
// Plugin fields. Reading PL_ITEMS takes a new list of items; item i then has its six numbers from
// PL_ITEM_AT + i * 8 and its two texts at the same place. Setting PL_SCAN or PL_FOLDER uses id 0, and
// setting an item uses PL_ITEM_AT + its own id.
enum { PL_STATE, PL_ICON, PL_ITEMS, PL_ENABLE, PL_SCAN, PL_FOLDER, PL_ITEM_AT = 1000 };
enum { PLUG_OFF, PLUG_ON, PLUG_FAILED, PLUG_OTHER_VERSION, PLUG_BUSY, PLUG_STUCK };
#define MAX_ITEMS 96
// Preference fields. P_TRAY hides the window on close. P_NOTES changes when ash_notes has new text.
enum { P_HOTKEYS = 1, P_AUTOSTART, P_SYNC, P_BACKDROP, P_VISIBLE, P_LANG, P_LANG_NOW, P_UPDATE_AUTO, P_UPDATE, P_UPDATE_PCT, P_TRAY, P_NOTES,
    P_BRI_STEP, P_VOL_STEP, P_HK_BRI_UP, P_HK_BRI_DN, P_HK_VOL_UP, P_HK_VOL_DN, P_HK_MUTE,
    P_LAT, P_LON, P_SUNRISE, P_SUNSET, P_ALLOW_ZERO = 25, P_NUMBER, P_WHEEL, P_TRAY_MODE, P_TRAY_TARGET,
    P_OSD, P_PANEL_ORDER, P_PANEL_HIDDEN, P_PANEL_FOLDED, P_TRAY_BRIGHT };
enum { BR_HYBRID, BR_NATIVE, BR_SOFTWARE }; // 24 is the window's city selector

// P_UPDATE reads what the updater is doing, and is set to what it should do.
enum { UP_IDLE, UP_CHECK, UP_NEWEST, UP_FOUND, UP_LOAD, UP_INSTALL, UP_OFFLINE, UP_BAD, UP_FOLDER, UP_REFUSED };
enum { S_STATE, S_HERE }; // a published plugin: how its download goes, as UP_*, and whether it is installed. Setting S_STATE installs it.
// A scene. SCN_HAS and SCN_SKIP are made of 1 displays, 2 sound, 4 plugins. SCN_ACTIVE: what is set now matches it. Setting SCN_APPLY, SCN_STORE (take the current setup) or SCN_DELETE does that.
enum { SCN_ICON = 1, SCN_ACTIVE, SCN_BUSY, SCN_MISSED, SCN_HAS, SCN_SKIP, SCN_APPLY, SCN_STORE, SCN_DELETE,
    SCN_HOTKEY, SCN_SCHED, SCN_TIME, SCN_EVENTS, SCN_APP, SCN_RESTORE };
enum { SCN_EV_CONNECT = 1, SCN_EV_WAKE = 2 };
enum { UP_DO_CHECK = 1, UP_DO_INSTALL, UP_DO_PAGE };

typedef struct { CRITICAL_SECTION cs; HANDLE wake; } Worker;
extern volatile LONG g_stop;
extern int start_hidden, portable;
LRESULT cli_receive(HWND tray, HWND sender, const COPYDATASTRUCT *packet);

uint32_t ash_hash(const wchar_t *s);
int  ash_utf8(const wchar_t *w, uint8_t *out, size_t cap);
int  cfg_int(const wchar_t *key, int def);
// 0 follows each display, 1..3 override its mode for tray commands.
static inline int tray_bright_pref(void) {
    int v = cfg_int(L"tray_brightness", 0);
    return v >= 1 && v <= 3 ? v : 0;
}
int lang_pick(void); void lang_set(int v); int lang_now(void); const wchar_t *tr(const wchar_t *en);
void *font_fallback(void); int font_asked(void);
void cfg_set_int(const wchar_t *key, int v);
void cfg_text(const wchar_t *key, wchar_t *out, DWORD cap);
void cfg_set_text(const wchar_t *key, const wchar_t *v); // NULL removes the key
void cfg_text_in(const wchar_t *section, const wchar_t *key, wchar_t *out, DWORD cap);
void cfg_set_text_in(const wchar_t *section, const wchar_t *key, const wchar_t *v);

void display_start(void); void display_stop(void); void display_refresh(void); void display_brightness(int value, int relative);
int display_allow_zero(void); void display_set_allow_zero(int allow);
uint32_t display_primary(void);
int display_count(void); uint32_t display_id(int ix);
int display_get(uint32_t id, int f); void display_set(uint32_t id, int f, int v); void display_set_one(uint32_t id, int f, int v);
int display_text(uint32_t id, uint8_t *out, size_t cap);
void display_model(uint32_t id, wchar_t name[80]);
int display_rename(uint32_t id, const uint8_t *s, size_t n);
void tray_identify(void);
void osd_brightness(uint32_t id);
void osd_volume(void);
void osd_identify(void);
void osd_close(void);
int panel_order(void);

enum { PIC_PX = 48, PIC_BYTES = PIC_PX * PIC_PX * 4 };
void pic_want(uint32_t id, DWORD pid); int pic_get(uint32_t id, uint8_t *out, size_t cap);
void audio_start(void); void audio_look(void); void audio_toggle_mute(void); void audio_volume(int delta);
void audio_watch(int enabled); void audio_panel_watch(int enabled); void audio_stop(void); void audio_devices_changed(void);
void fx_devices_changed(void);
uint32_t audio_app(DWORD pid, wchar_t file[128]); int audio_route(DWORD pid, wchar_t key[300]);
void fx_init(void); void fx_start(void); void fx_stop(void); int fx_get(uint32_t app, int f); void fx_set(uint32_t app, int f, int v);
int audio_count(int kind); uint32_t audio_id(int kind, int ix);
int audio_get(int kind, uint32_t id, int f); void audio_set(int kind, uint32_t id, int f, int v);
int audio_text(int kind, uint32_t id, uint8_t *out, size_t cap);

void plugin_start(void); void plugin_stop(void); void plugin_scan(void); void plugin_folder(void); void plugin_event(int what);
int plugin_count(void); uint32_t plugin_id(int ix); int plugin_get(uint32_t id, int f); void plugin_name(uint32_t id, wchar_t *out, int cap);
int plugin_items(uint32_t id, AshItem *out, int cap); void plugin_set(uint32_t id, int item, int v);
int plugin_set_text(uint32_t id, int item, const uint8_t *s, size_t n); void plugin_enable(uint32_t id, int on);

void update_begin(void); void update_start(void); void update_stop(void); int update_get(int f); void update_set(int f, int v); void update_text(int f, wchar_t *out, size_t cap); int update_notes(uint8_t *out, size_t cap);
int shop_count(void); int shop_get(uint32_t id, int f); void shop_fetch(uint32_t id); void shop_name(uint32_t id, wchar_t *out, size_t cap); int plugin_here(const wchar_t *file);
int scene_uses_plugins(void);
void scene_invalidate(void);
void scene_start(void); void scene_stop(void); int scene_count(void); uint32_t scene_id(int ix); int scene_get(uint32_t id, int f); void scene_set(uint32_t id, int f, int v);
void scene_name(uint32_t id, wchar_t *out, size_t cap); uint32_t scene_keep(uint32_t id, int icon, const uint8_t *text, size_t n);
void scene_event(int ev); void scene_sun_times(int *sunrise, int *sunset); int scene_hotkey_get(uint32_t id);
void scene_app(uint32_t id, wchar_t *out, size_t cap);
int scene_has_apps(void); void scene_foreground(void);
void tray_init(void); void tray_start(void); void tray_stop(void); void tray_hide_main(void); void tray_prefs_changed(void); int tray_mode(void); void tray_select(int mode, uint32_t id);
void tray_show_main(void); void tray_quit(void);
int tray_wait_main(void);
void tray_bind(HWND window);
void tray_unbind(int notify);
void window_attached(HWND window, WINDOWPLACEMENT *placement);
int window_closing(HWND window, int explicit_hide);
void lang_preview(int value);
DWORD pic_pid(uint32_t id);
int pic_package(DWORD pid, uint8_t *out, size_t cap);
HICON icon_tray(int px, int level); HICON icon_app(int px);
void tray_level_changed(void);
void panel_open(HWND owner, UINT uid); void panel_close(void); int panel_open_or_just_closed(void); int panel_visible(void); int backdrop_get(void); int main_visible(void);
void display_look(void);
void display_watch(int panel, int enabled);
void ui_dirty(void);
void panel_dirty(void);
void dim_set(uint32_t id, const wchar_t *gdi, int dim); void dim_moved(uint32_t id, const wchar_t *gdi);
int autostart_get(void); void autostart_set(int on);
