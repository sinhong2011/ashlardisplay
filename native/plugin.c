// Finds, loads and unloads plugins. Loading and unloading happen on a worker thread. Calls into a
// plugin hold `gate` shared; publishing or withdrawing one holds it alone, so none is in use then.
#include "ash.h"
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_P 8
typedef struct { AshHost api; wchar_t section[40]; } Host;
static int host_language(void *ctx) { (void)ctx; return lang_now(); }
typedef struct { uint32_t id; wchar_t file[64]; int state, there; HMODULE dll; const AshPlugin *api; Host *host; } Plug;
static Plug P[MAX_P]; static int PN;
static SRWLOCK gate = SRWLOCK_INIT; static HANDLE wake, thread;

static void host_get(void *ctx, const wchar_t *k, wchar_t *out, uint32_t cap) { cfg_text_in(((Host *)ctx)->section, k, out, cap); }
static void host_set(void *ctx, const wchar_t *k, const wchar_t *v) { cfg_set_text_in(((Host *)ctx)->section, k, v); }

static int folder(wchar_t *out) {                   // beside the app, whatever the current directory is
    DWORD n = GetModuleFileNameW(NULL, out, MAX_PATH); if (!n || n >= MAX_PATH - 80) return 0;
    wchar_t *s = wcsrchr(out, L'\\'); if (!s) return 0;
    wcscpy_s(s, 10, L"\\plugins"); return 1;
}
// The LG TV remote and the RAM lights were part of the app before they became plugins; their settings move over once.
static void adopt(const Host *h) {
    static const struct { const wchar_t *section, *old, *now; } K[] = {
        { L"plugin.lgtv", L"tv_ip", L"ip" }, { L"plugin.lgtv", L"tv_pin", L"pin" }, { L"plugin.lgtv", L"tv_mac", L"mac" }, { L"plugin.lgtv", L"tv_key", L"key" }, { L"plugin.lgtv", L"follow", L"follow" },
        { L"plugin.ramlights", L"ram_color", L"color" }, { L"plugin.ramlights", L"ram_bright", L"bright" }, { L"plugin.ramlights", L"ram_on", L"on" }, { L"plugin.ramlights", L"ram_set", L"set" } };
    for (size_t i = 0; i < _countof(K); i++) {
        static wchar_t old[2048], now[2048]; if (wcscmp(h->section, K[i].section)) continue;
        cfg_text(K[i].old, old, 2048); if (!old[0]) continue;
        cfg_text_in(h->section, K[i].now, now, 2048); if (!now[0]) cfg_set_text_in(h->section, K[i].now, old);
        cfg_text_in(h->section, K[i].now, now, 2048); if (now[0]) cfg_set_text(K[i].old, NULL);
    }
}
static int good_id(const char *s) {
    size_t n = 0; if (!s) return 0;
    for (; s[n]; n++) if (n >= 24 || !((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= '0' && s[n] <= '9') || s[n] == '-' || s[n] == '_')) return 0;
    return n > 0;
}
static void load(int i) {                           // worker thread; only it changes P, so reading is safe here
    wchar_t path[MAX_PATH]; int state = PLUG_FAILED; const AshPlugin *a = NULL; Host *h = NULL;
    if (!folder(path)) return;
    wcscat_s(path, MAX_PATH, L"\\"); wcscat_s(path, MAX_PATH, P[i].file);
    HMODULE dll = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    AshPluginEntry entry = dll ? (AshPluginEntry)(void *)GetProcAddress(dll, "ash_plugin") : NULL;
    if (entry) {
        a = entry(ASH_PLUGIN_ABI);
        if (!a || a->abi != ASH_PLUGIN_ABI) state = PLUG_OTHER_VERSION;
        else if (good_id(a->id) && a->name && a->start && a->stop && a->items && a->set && (h = calloc(1, sizeof *h))) {
            h->api = (AshHost){ ASH_PLUGIN_ABI, h, host_get, host_set, host_language }; swprintf_s(h->section, 40, L"plugin.%S", a->id);
            adopt(h); if (a->start(&h->api)) state = PLUG_ON;
        }
    }
    if (state != PLUG_ON) { if (dll) FreeLibrary(dll); free(h); dll = NULL; h = NULL; a = NULL; }
    AcquireSRWLockExclusive(&gate); P[i].state = state; P[i].dll = dll; P[i].api = a; P[i].host = h; ReleaseSRWLockExclusive(&gate);
}
static void unload(int i) {
    AcquireSRWLockExclusive(&gate); const AshPlugin *a = P[i].api; P[i].api = NULL; P[i].state = PLUG_BUSY; ReleaseSRWLockExclusive(&gate); ui_dirty();
    int done = a->stop(20000);                      // a plugin still running after that keeps its DLL
    if (done) { FreeLibrary(P[i].dll); free(P[i].host); }
    AcquireSRWLockExclusive(&gate); P[i].state = done ? PLUG_OFF : PLUG_STUCK; P[i].dll = NULL; P[i].host = NULL; ReleaseSRWLockExclusive(&gate);
}
static void pref(uint32_t id, wchar_t *k) { swprintf_s(k, 24, L"off_%08x", id); }
static void scan(void) {
    wchar_t dir[MAX_PATH], k[24], v[8]; WIN32_FIND_DATAW f; if (!folder(dir)) return;
    wcscat_s(dir, MAX_PATH, L"\\*.dll"); for (int i = 0; i < PN; i++) P[i].there = 0;
    HANDLE h = FindFirstFileW(dir, &f);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || wcslen(f.cFileName) > 63) continue;
            int i = 0; while (i < PN && _wcsicmp(P[i].file, f.cFileName)) i++;
            if (i == MAX_P) continue;
            if (i == PN) { AcquireSRWLockExclusive(&gate); P[i] = (Plug){ .id = ash_hash(f.cFileName) }; wcscpy_s(P[i].file, 64, f.cFileName); PN++; ReleaseSRWLockExclusive(&gate); }
            P[i].there = 1;
        } while (FindNextFileW(h, &f));
        FindClose(h);
    }
    for (int i = PN - 1; i >= 0 && !g_stop; i--) {
        pref(P[i].id, k); cfg_text(k, v, 8); int want = P[i].there && v[0] != L'1';
        if (!want && P[i].state == PLUG_ON) unload(i);
        else if (!want && (P[i].state == PLUG_FAILED || P[i].state == PLUG_OTHER_VERSION)) P[i].state = PLUG_OFF;
        else if (want && P[i].state <= PLUG_OTHER_VERSION && P[i].state != PLUG_ON) load(i); // tries a failed one again
        if (!P[i].there && P[i].state == PLUG_OFF) { AcquireSRWLockExclusive(&gate); memmove(&P[i], &P[i + 1], sizeof *P * (size_t)(PN - i - 1)); PN--; ReleaseSRWLockExclusive(&gate); }
    }
}
static DWORD WINAPI run(void *arg) {
    (void)arg;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Plugin discovery");
    while (!g_stop) { scan(); ui_dirty(); WaitForSingleObject(wake, INFINITE); }
    return 0;
}
void plugin_start(void) { wake = CreateEventW(NULL, FALSE, FALSE, NULL); thread = CreateThread(NULL, 0, run, NULL, 0, NULL); }
void plugin_stop(void) {                            // on exit: say goodbye, leave the unloading to Windows
    plugin_scan(); if (thread) WaitForSingleObject(thread, 1500);
    for (int i = 0; i < MAX_P; i++) {
        AcquireSRWLockExclusive(&gate); const AshPlugin *a = P[i].api; P[i].api = NULL; ReleaseSRWLockExclusive(&gate);
        if (a) a->stop(0);
    }
}
void plugin_scan(void) { if (wake) SetEvent(wake); }
void plugin_folder(void) { wchar_t d[MAX_PATH]; if (folder(d)) { CreateDirectoryW(d, NULL); ShellExecuteW(NULL, L"open", d, NULL, NULL, SW_SHOWNORMAL); } }

static Plug *find(uint32_t id) { for (int i = 0; i < PN; i++) if (P[i].id == id) return &P[i]; return NULL; } // gate held
int plugin_here(const wchar_t *file) {               // the same file downloaded by hand has dots for spaces
    int here = 0; AcquireSRWLockShared(&gate);
    for (int i = 0; i < PN && !here; i++) { const wchar_t *a = P[i].file, *b = file; while (*a && (towlower(*a) == towlower(*b) || (*a == L'.' && *b == L' '))) a++, b++; here = !*a && !*b; }
    ReleaseSRWLockShared(&gate); return here;
}
int plugin_count(void) { AcquireSRWLockShared(&gate); int n = PN; ReleaseSRWLockShared(&gate); return n; }
uint32_t plugin_id(int ix) { AcquireSRWLockShared(&gate); uint32_t v = ix >= 0 && ix < PN ? P[ix].id : 0; ReleaseSRWLockShared(&gate); return v; }
int plugin_get(uint32_t id, int f) {
    AcquireSRWLockShared(&gate); Plug *p = find(id);
    int v = !p ? -1 : f == PL_STATE ? p->state : f == PL_ICON ? p->api ? p->api->icon : 0 : -1;
    ReleaseSRWLockShared(&gate); return v;
}
void plugin_name(uint32_t id, wchar_t *out, int cap) { // the file's name until the plugin can say its own
    AcquireSRWLockShared(&gate); Plug *p = find(id); out[0] = 0;
    if (p && p->api) MultiByteToWideChar(CP_UTF8, 0, p->api->name, -1, out, cap);
    else if (p) { wcsncpy_s(out, (size_t)cap, p->file, _TRUNCATE); wchar_t *dot = wcsrchr(out, L'.'); if (dot) *dot = 0; }
    ReleaseSRWLockShared(&gate);
}
int plugin_items(uint32_t id, AshItem *out, int cap) {
    AcquireSRWLockShared(&gate); Plug *p = find(id); int n = p && p->api ? p->api->items(out, cap) : 0; ReleaseSRWLockShared(&gate);
    n = n < 0 ? 0 : n > cap ? cap : n;
    for (int i = 0; i < n; i++) out[i].label[sizeof out[i].label - 1] = out[i].about[sizeof out[i].about - 1] = 0;
    return n;
}
void plugin_set(uint32_t id, int item, int v) { AcquireSRWLockShared(&gate); Plug *p = find(id); if (p && p->api) p->api->set(item, v); ReleaseSRWLockShared(&gate); }
int plugin_set_text(uint32_t id, int item, const uint8_t *s, size_t n) {
    char t[256]; if (n >= sizeof t || memchr(s, 0, n)) return 0;
    memcpy(t, s, n); t[n] = 0;
    AcquireSRWLockShared(&gate); Plug *p = find(id); int ok = p && p->api && p->api->set_text && p->api->set_text(item, t); ReleaseSRWLockShared(&gate); return ok;
}
void plugin_event(int what) { AcquireSRWLockShared(&gate); for (int i = 0; i < PN; i++) if (P[i].api && P[i].api->event) P[i].api->event(what); ReleaseSRWLockShared(&gate); }
void plugin_enable(uint32_t id, int on) {
    wchar_t k[24]; pref(id, k); cfg_set_text(k, on ? NULL : L"1"); plugin_scan();
}
