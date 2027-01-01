// Scenes: the setup of the moment under a name, and putting it back. Taking a setup only reads the
// snapshots. Applying one runs on its own thread, because screens and a TV need seconds to follow:
// each value is asked for, looked at again, and asked for once more when it did not stick.
#include "ash.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_S 8
#define MAX_G 96
typedef struct { int kind; uint32_t id; int f, v; } Goal;
typedef struct { int used, icon, skip, missed, live, n, hotkey, sched, time_val, events, last_fired, restore; wchar_t name[32], app[128]; Goal g[MAX_G]; } Scene;
static Scene S[MAX_S]; static SRWLOCK lock = SRWLOCK_INIT; // held before any other subsystem's lock, never after
static HANDLE wake, thread; static int want = -1, busy = -1, pending_ev = 0; static ULONGLONG looked, ev_at;
// The worker owns the running process handle. Only the queued handle is shared.
static HANDLE queued_app;
static wchar_t last_app[128];
static void discard_queued(void) {
    if (queued_app) CloseHandle(queued_app);
    queued_app = NULL;
}

typedef struct { uint32_t id; int n; AshItem it[MAX_ITEMS]; } Reader; // one plugin's items, read once per round
static int part(int kind) { return kind == K_DISPLAY ? 1 : kind == K_DEVICE ? 2 : 4; }
static int now_of(Reader *r, const Goal *g) {       // -1 when it is not there now
    if (g->kind == K_DISPLAY) return display_get(g->id, g->f);
    if (g->kind == K_DEVICE) return audio_get(K_DEVICE, g->id, g->f);
    if (r->id != g->id) { r->id = g->id; r->n = plugin_items(g->id, r->it, MAX_ITEMS); }
    for (int i = 0; i < r->n; i++) if (r->it[i].id == g->f - PL_ITEM_AT && r->it[i].flags & ASH_SCENE && (r->it[i].kind != ASH_COLOR || r->it[i].flags & ASH_MAIN)) return r->it[i].value;
    return -1;
}
static int glides(const Goal *g) { return g->kind == K_DISPLAY ? g->f == D_LEVEL || g->f == D_SDR || g->f == D_CONTRAST || g->f == D_VOL : g->kind == K_DEVICE && g->f == A_VOL; }
static int is_slider(const Reader *r, const Goal *g) { if (g->kind == K_PLUGIN && r->id == g->id) for (int i = 0; i < r->n; i++) if (r->it[i].id == g->f - PL_ITEM_AT) return r->it[i].kind == ASH_SLIDER; return 0; }
// A volume in a plugin has a mute switch beside it.
static int is_volume(const Reader *r, const Goal *g) { if (g->kind == K_PLUGIN && r->id == g->id) for (int i = 0; i < r->n; i++) if (r->it[i].id == g->f - PL_ITEM_AT) return r->it[i].kind == ASH_SLIDER && r->it[i].partner; return 0; }
static int same(const Reader *r, const Goal *g, int now) { int d = now - g->v; return now >= 0 && (glides(g) || is_slider(r, g) ? d >= -2 && d <= 2 : !d); }

static void add(Scene *s, int kind, uint32_t id, int f, int v) { if (v >= 0 && s->n < MAX_G) s->g[s->n++] = (Goal){ kind, id, f, v }; }
static void take(Scene *s) {                        // lock held: the setup of this moment
    static Reader r; static const int LOOK[] = { D_HDR, D_LEVEL, D_SDR, D_CONTRAST, D_WARM, D_GAMMA, D_SOFT, D_VOL };
    s->n = s->missed = 0;
    for (int i = 0, n = display_count(); i < n; i++) {
        uint32_t id = display_id(i); int on = id ? display_get(id, D_ON) : -1; add(s, K_DISPLAY, id, D_ON, on);
        for (int k = 0; on == 1 && k < (int)_countof(LOOK); k++) if (LOOK[k] != D_HDR || display_get(id, D_HDR_OK) == 1) add(s, K_DISPLAY, id, LOOK[k], display_get(id, LOOK[k]));
    }
    for (int i = 0, n = audio_count(K_DEVICE); i < n; i++) {
        uint32_t id = audio_id(K_DEVICE, i); if (!id || audio_get(K_DEVICE, id, A_DEFAULT) != 1) continue;
        add(s, K_DEVICE, id, A_DEFAULT, 1); add(s, K_DEVICE, id, A_VOL, audio_get(K_DEVICE, id, A_VOL)); add(s, K_DEVICE, id, A_MUTE, audio_get(K_DEVICE, id, A_MUTE));
    }
    for (int i = 0, n = plugin_count(); i < n; i++) {
        r.id = plugin_id(i); r.n = plugin_items(r.id, r.it, MAX_ITEMS);
        for (int k = 0; k < r.n; k++) if (r.it[k].flags & ASH_SCENE && r.it[k].id > 0 && (r.it[k].kind != ASH_COLOR || r.it[k].flags & ASH_MAIN)) add(s, K_PLUGIN, r.id, PL_ITEM_AT + r.it[k].id, r.it[k].value);
    }
    r.id = 0;
}

// ---- the settings file: a section per scene. The name is kept as numbers, because the file is not Unicode.
static void save(int i) {                           // lock held
    static wchar_t t[MAX_G * 48]; wchar_t sec[16]; size_t at = 0; Scene *s = &S[i];
    swprintf_s(sec, 16, L"scene%d", i + 1); cfg_set_text_in(sec, NULL, NULL); if (!s->used) return;
    t[0] = 0; for (const wchar_t *c = s->name; *c; c++) at += (size_t)swprintf_s(t + at, _countof(t) - at, L"%04x", *c);
    cfg_set_text_in(sec, L"name", t); at = 0; t[0] = 0;
    for (int k = 0; k < s->n; k++) at += (size_t)swprintf_s(t + at, _countof(t) - at, L"%d %u %d %d;", s->g[k].kind, s->g[k].id, s->g[k].f, s->g[k].v);
    cfg_set_text_in(sec, L"setup", t);
    swprintf_s(t, 16, L"%d", s->icon); cfg_set_text_in(sec, L"icon", t); swprintf_s(t, 16, L"%d", s->skip); cfg_set_text_in(sec, L"skip", t);
    swprintf_s(t, 16, L"%d", s->hotkey); cfg_set_text_in(sec, L"hotkey", t);
    swprintf_s(t, 16, L"%d", s->sched); cfg_set_text_in(sec, L"sched", t);
    swprintf_s(t, 16, L"%d", s->time_val); cfg_set_text_in(sec, L"time", t);
    swprintf_s(t, 16, L"%d", s->events); cfg_set_text_in(sec, L"events", t);
    t[0] = 0; at = 0;
    for (const wchar_t *c = s->app; *c; c++) at += (size_t)swprintf_s(t + at, _countof(t) - at, L"%04x", *c);
    cfg_set_text_in(sec, L"app", t);
    cfg_set_text_in(sec, L"restore", s->restore ? L"1" : L"0");
}
static void load(int i) {
    static wchar_t t[MAX_G * 48]; wchar_t sec[16]; Scene *s = &S[i]; int n = 0; unsigned c; swprintf_s(sec, 16, L"scene%d", i + 1);
    cfg_text_in(sec, L"name", t, _countof(t));
    for (wchar_t *p = t; n < 31 && wcslen(p) >= 4 && swscanf_s(p, L"%4x", &c) == 1 && c >= 32; p += 4) s->name[n++] = (wchar_t)c;
    s->name[n] = 0; if (!n) return;
    cfg_text_in(sec, L"icon", t, _countof(t)); s->icon = _wtoi(t); cfg_text_in(sec, L"skip", t, _countof(t)); s->skip = _wtoi(t) & 7;
    cfg_text_in(sec, L"hotkey", t, _countof(t)); s->hotkey = _wtoi(t);
    cfg_text_in(sec, L"sched", t, _countof(t)); s->sched = _wtoi(t);
    if (s->sched < 0 || s->sched > 3) s->sched = 0;
    cfg_text_in(sec, L"time", t, _countof(t)); s->time_val = _wtoi(t);
    cfg_text_in(sec, L"events", t, _countof(t)); s->events = _wtoi(t) & 3;
    cfg_text_in(sec, L"restore", t, _countof(t)); s->restore = _wtoi(t) == 1;
    cfg_text_in(sec, L"app", t, _countof(t)); n = 0;
    for (wchar_t *p = t; n < 127 && wcslen(p) >= 4 && swscanf_s(p, L"%4x", &c) == 1 && c >= 32; p += 4) s->app[n++] = (wchar_t)c;
    s->app[n] = 0;
    cfg_text_in(sec, L"setup", t, _countof(t)); Goal g;
    for (wchar_t *p = t; p && *p && swscanf_s(p, L"%d %u %d %d", &g.kind, &g.id, &g.f, &g.v) == 4; p = wcschr(p, L';'), p = p ? p + 1 : p)
        if (g.id && (g.kind == K_DISPLAY || g.kind == K_DEVICE || (g.kind == K_PLUGIN && g.f > PL_ITEM_AT))) add(s, g.kind, g.id, g.f, g.v);
    s->used = 1;
}

// ---- applying
static void put(const Goal *g) {
    if (g->kind == K_DISPLAY) display_set_one(g->id, g->f, g->v); else if (g->kind == K_DEVICE) audio_set(K_DEVICE, g->id, g->f, g->v); else plugin_set(g->id, g->f - PL_ITEM_AT, g->v);
}
static int stopped(void) { AcquireSRWLockShared(&lock); int w = want; ReleaseSRWLockShared(&lock); return g_stop || w >= 0; }
static int run_one(const Scene *s, HANDLE app) {                // returns how many values could not be set
    static struct { Goal g; int tries, held, done; ULONGLONG last; } G[MAX_G]; static Reader r; int n = 0, missed = 0, slow = 0; ULONGLONG t0 = GetTickCount64();
    r.id = 0;
    for (int i = 0; i < s->n; i++) if (!(s->skip & part(s->g[i].kind))) { memset(&G[n], 0, sizeof G[n]); G[n].g = s->g[i]; int now = now_of(&r, &G[n].g); slow |= G[n].g.kind == K_PLUGIN && !same(&r, &G[n].g, now) && r.n > 0; n++; }
    ULONGLONG room = slow ? 45000 : 15000;           // a TV that was off takes a while, and may be the screen or output others wait for
    for (;;) {
        ULONGLONG t = GetTickCount64() - t0; int on_left = 0, look_left = 0, seen = 0, left = 0; r.id = 0;
        for (int i = 0; i < n; i++) if (G[i].g.kind == K_DISPLAY && (G[i].g.f == D_ON || G[i].g.f == D_HDR)) {
            int now = now_of(&r, &G[i].g), moving = !G[i].done && now >= 0 && (now != G[i].g.v || G[i].tries); // one that is not there holds nothing up
            look_left |= moving; on_left |= moving && G[i].g.f == D_ON && G[i].g.v;
            if (G[i].g.f == D_ON && G[i].g.v && display_get(G[i].g.id, D_ON) == 1) seen = 1;
        }
        for (int i = 0; i < n; i++) {
            Goal *g = &G[i].g; if (G[i].done) continue;
            int now = now_of(&r, g), layout = g->kind == K_DISPLAY && g->f == D_ON, power = 0;
            if (same(&r, g, now)) { if (++G[i].held >= 3) { G[i].done = 1; continue; } left = 1; continue; } // looked at three times: a new mode may undo it
            G[i].held = 0; left = 1;
            if (now < 0) continue;
            if (layout && !g->v && (!seen || (on_left && t < 8000))) continue;        // never dark: first the screens that stay
            if (g->kind == K_DISPLAY && g->f == D_HDR && on_left && t < 8000) continue;
            if (g->kind == K_DISPLAY && !layout && g->f != D_HDR && look_left && t < 10000) continue;
            if (g->kind == K_PLUGIN) for (int k = 0; k < r.n; k++) if (r.it[k].id == g->f - PL_ITEM_AT) power = (r.it[k].flags & ASH_TRAY_HEAD) != 0;
            // Going back to the old layout is the user's answer, so a screen is not switched again after it.
            if (layout && G[i].tries && (g->v || display_get(0, D_REVERT) <= 0)) continue;
            if (G[i].tries >= (layout ? 2 : g->kind == K_PLUGIN ? 3 : 4) || (G[i].tries && GetTickCount64() - G[i].last < (power ? 20000u : g->kind == K_PLUGIN ? 5000u : 1500u))) continue;
            put(g); G[i].tries++; G[i].last = GetTickCount64();
        }
        if (!left || t > room || stopped()) break;
        HANDLE signals[] = { wake, app };
        if (WaitForMultipleObjects(app ? 2 : 1, signals, FALSE, 500) == WAIT_OBJECT_0 + 1) break;
    }
    for (int i = 0; i < n; i++) missed += !G[i].done && !G[i].held;
    return missed;
}
// ---- solar calculation (NOAA simplified) for sunrise and sunset in local minutes since midnight.
static int day_of_year(const SYSTEMTIME *st) {
    static const int MD[12] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
    int y = st->wYear, leap = (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0));
    int m = st->wMonth >= 1 && st->wMonth <= 12 ? st->wMonth - 1 : 0;
    return MD[m] + st->wDay + (leap && m >= 2 ? 1 : 0);
}
void scene_sun_times(int *sunrise, int *sunset) {
    *sunrise = -1; *sunset = -1;
    SYSTEMTIME st; GetLocalTime(&st);
    TIME_ZONE_INFORMATION tz; DWORD tz_id = GetTimeZoneInformation(&tz);
    int bias = tz.Bias + (tz_id == TIME_ZONE_ID_DAYLIGHT ? tz.DaylightBias : tz_id == TIME_ZONE_ID_STANDARD ? tz.StandardBias : 0);
    double tz_hrs = -(double)bias / 60.0;
    int lat_i = cfg_int(L"lat", 99999), lon_i = cfg_int(L"lon", 99999);
    if (lat_i == 99999) lat_i = tz.Bias == -480 ? 2503 : 3500;
    if (lon_i == 99999) lon_i = tz.Bias == -480 ? 12156 : (int)(-tz.Bias * 25);
    double lat = lat_i / 100.0, lon = lon_i / 100.0;
    const double PI = 3.14159265358979323846, D2R = PI / 180.0, R2D = 180.0 / PI;
    double doy = (double)day_of_year(&st);
    double gamma = 2.0 * PI / 365.0 * (doy - 1.0);
    double eqtime = 229.18 * (0.000075 + 0.001868 * cos(gamma) - 0.032077 * sin(gamma) - 0.014615 * cos(2 * gamma) - 0.040849 * sin(2 * gamma));
    double decl = 0.006918 - 0.399912 * cos(gamma) + 0.070257 * sin(gamma) - 0.006758 * cos(2 * gamma) + 0.000907 * sin(2 * gamma) - 0.002697 * cos(3 * gamma) + 0.00148 * sin(3 * gamma);
    double cos_ha = (cos(90.833 * D2R) / (cos(lat * D2R) * cos(decl))) - tan(lat * D2R) * tan(decl);
    if (cos_ha < -1.0 || cos_ha > 1.0) return;
    double ha = acos(cos_ha) * R2D;
    double sr = 720.0 - 4.0 * (lon + ha) - eqtime + tz_hrs * 60.0;
    double ss = 720.0 - 4.0 * (lon - ha) - eqtime + tz_hrs * 60.0;
    int sri = (int)floor(sr + 0.5) % 1440; if (sri < 0) sri += 1440;
    int ssi = (int)floor(ss + 0.5) % 1440; if (ssi < 0) ssi += 1440;
    *sunrise = sri; *sunset = ssi;
}

static int check_schedule(SYSTEMTIME st) {         // lock held; returns scene index to apply, or -1
    if (pending_ev && GetTickCount64() - ev_at >= 1500) {
        int ev = pending_ev; pending_ev = 0;
        for (int i = 0; i < MAX_S; i++) if (S[i].used && (S[i].events & ev)) return i;
    }
    int now_min = st.wHour * 60 + st.wMinute;
    int day_key = st.wYear * 1000 + day_of_year(&st);
    int sr = -1, ss = -1, sun_ok = 0;
    for (int i = 0; i < MAX_S; i++) {
        Scene *s = &S[i];
        if (!s->used || !s->sched) continue;
        int target = -1;
        if (s->sched == 1) target = s->time_val;
        else {
            if (!sun_ok) { scene_sun_times(&sr, &ss); sun_ok = 1; }
            int base = s->sched == 2 ? sr : ss;
            if (base >= 0) { target = (base + s->time_val) % 1440; if (target < 0) target += 1440; }
        }
        if (target >= 0 && now_min == target && s->last_fired != day_key * 1440 + target) {
            s->last_fired = day_key * 1440 + target;
            return i;
        }
    }
    return -1;
}

static DWORD schedule_delay(SYSTEMTIME st) {        // same clock sample as check_schedule
    if (pending_ev) {
        ULONGLONG age = GetTickCount64() - ev_at;
        return age >= 1500 ? 0 : 1500 - (DWORD)age;
    }
    for (int i = 0; i < MAX_S; i++) if (S[i].used && S[i].sched) {
        return 60000 - 1000 * st.wSecond - st.wMilliseconds;
    }
    return INFINITE;
}
// Temporary scenes share a baseline across focus changes. Only the categories
// touched by a temporary scene are restored. A later explicit choice wins.
typedef struct { int index; HANDLE process; wchar_t file[128]; } Watch;
static Watch watching[MAX_S];
static int watches;
static Scene before;

static void drop_watch(int at) {
    CloseHandle(watching[at].process);
    watches--;
    memmove(&watching[at], &watching[at + 1], (watches - at) * sizeof(Watch));
}
static void cancel_restore(void) {
    while (watches) drop_watch(watches - 1);
    before.n = 0;
}
static int scope(const Scene *s) {
    int parts = 0;
    for (int k = 0; k < s->n; k++) parts |= part(s->g[k].kind);
    return parts & ~s->skip;
}
static void watch_app(int i, HANDLE process) {       // lock held
    int mask = scope(&S[i]), fresh = mask & ~scope(&before);
    if (fresh) {
        Scene snapshot = {0}; take(&snapshot);
        for (int k = 0; k < snapshot.n; k++) {
            Goal g = snapshot.g[k];
            if (fresh & part(g.kind)) add(&before, g.kind, g.id, g.f, g.v);
        }
    }
    for (int k = 0; k < watches; k++) if (watching[k].index == i) { drop_watch(k); break; }
    Watch *w = &watching[watches++];
    w->index = i; w->process = process;
    wcscpy_s(w->file, _countof(w->file), S[i].app);
}
static int watch_valid(const Watch *w) {
    Scene *s = &S[w->index];
    return s->used && s->restore && !_wcsicmp(s->app, w->file);
}
static DWORD WINAPI run(void *arg) {
    (void)arg; static Scene s;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Scenes");
    while (!g_stop) {
        AcquireSRWLockExclusive(&lock);
        SYSTEMTIME st; GetLocalTime(&st);
        if (want < 0) want = check_schedule(st);
        int i = want, restore = 0; want = -1;
        if (i >= 0 && !S[i].used) { discard_queued(); i = -1; }
        if (watches && !watch_valid(&watching[watches - 1])) cancel_restore();
        if (i >= 0) {
            if (!queued_app) cancel_restore();
            else if (WaitForSingleObject(queued_app, 0) != WAIT_TIMEOUT) { discard_queued(); i = -1; }
            else { watch_app(i, queued_app); queued_app = NULL; }
        }
        if (i < 0 && watches && WaitForSingleObject(watching[watches - 1].process, 0) == WAIT_OBJECT_0) {
            if (!_wcsicmp(last_app, watching[watches - 1].file)) last_app[0] = 0;
            do { drop_watch(watches - 1); }
            while (watches && (!watch_valid(&watching[watches - 1]) ||
                   WaitForSingleObject(watching[watches - 1].process, 0) != WAIT_TIMEOUT));
            // Restore the previous app's scene if it is still running. Revert
            // any additional categories used only by the app which just quit.
            if (watches) i = watching[watches - 1].index;
            else { s = before; before.n = 0; restore = 1; }
        }
        if (i >= 0) {
            s = S[i];
            if (watches) {
                int mask = scope(&s);
                s.skip = 0; s.n = 0;
                for (int k = 0; k < S[i].n; k++) {
                    Goal g = S[i].g[k];
                    if (mask & part(g.kind)) add(&s, g.kind, g.id, g.f, g.v);
                }
                for (int k = 0; k < before.n; k++) {
                    Goal g = before.g[k];
                    if (!(mask & part(g.kind))) add(&s, g.kind, g.id, g.f, g.v);
                }
            }
        }
        busy = i;
        DWORD wait_ms = schedule_delay(st);
        HANDLE app = watches ? watching[watches - 1].process : NULL;
        ReleaseSRWLockExclusive(&lock);
        if (i < 0 && !restore) {
            HANDLE signals[] = { wake, app };
            WaitForMultipleObjects(app ? 2 : 1, signals, FALSE, wait_ms);
            continue;
        }
        ui_dirty();
        int missed = run_one(&s, app);
        AcquireSRWLockExclusive(&lock);
        busy = -1; looked = 0;
        if (i >= 0 && S[i].used && want < 0) S[i].missed = missed;
        ReleaseSRWLockExclusive(&lock);
        ui_dirty();
    }
    AcquireSRWLockExclusive(&lock);
    cancel_restore();
    discard_queued();
    ReleaseSRWLockExclusive(&lock);
    return 0;
}
void scene_event(int ev) {
    AcquireSRWLockExclusive(&lock); pending_ev |= ev; ev_at = GetTickCount64(); ReleaseSRWLockExclusive(&lock);
    if (wake) SetEvent(wake);
}
int scene_hotkey_get(uint32_t id) {
    if (id < 1 || id > MAX_S) return 0;
    AcquireSRWLockShared(&lock); int hk = S[id - 1].used ? S[id - 1].hotkey : 0; ReleaseSRWLockShared(&lock);
    return hk;
}
void scene_start(void) {
    AcquireSRWLockExclusive(&lock); for (int i = 0; i < MAX_S; i++) load(i); ReleaseSRWLockExclusive(&lock);
    tray_prefs_changed();
    wake = CreateEventW(NULL, FALSE, FALSE, NULL); thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
}
void scene_stop(void) { if (wake) SetEvent(wake); if (thread) WaitForSingleObject(thread, 1000); }

// ---- for the window and the tray panel. An id is the scene's place, counted from 1.
static volatile LONG invalid;
void scene_invalidate(void) { InterlockedExchange(&invalid, 1); }
int scene_uses_plugins(void) {
    int found = 0;
    AcquireSRWLockShared(&lock);
    for (int i = 0; i < MAX_S && !found; i++) if (S[i].used && !(S[i].skip & part(K_PLUGIN))) {
        for (int j = 0; j < S[i].n; j++) if (S[i].g[j].kind == K_PLUGIN) { found = 1; break; }
    }
    ReleaseSRWLockShared(&lock);
    return found;
}
static void look(void) {                            // lock held: which scenes match what is set now, volumes aside
    static Reader r; ULONGLONG t = GetTickCount64(); if (!InterlockedExchange(&invalid, 0) && looked && t - looked < 300) return;
    looked = t; r.id = 0;
    for (int i = 0; i < MAX_S; i++) {
        Scene *s = &S[i]; int all = 0, bad = 0;
        for (int k = 0; s->used && k < s->n && !bad; k++) {
            const Goal *g = &s->g[k]; if (s->skip & part(g->kind) || (g->kind == K_DEVICE && g->f != A_DEFAULT)) continue;
            int now = now_of(&r, g); if (is_volume(&r, g)) continue;
            all++; bad = !same(&r, g, now);
        }
        s->live = all && !bad;
    }
}
int scene_count(void) { int n = 0; AcquireSRWLockShared(&lock); for (int i = 0; i < MAX_S; i++) n += S[i].used; ReleaseSRWLockShared(&lock); return n; }
uint32_t scene_id(int ix) { uint32_t id = 0; AcquireSRWLockShared(&lock); for (int i = 0; i < MAX_S && !id; i++) if (S[i].used && !ix--) id = (uint32_t)i + 1; ReleaseSRWLockShared(&lock); return id; }
int scene_get(uint32_t id, int f) {
    int v = -1, i = (int)id - 1; if (id < 1 || id > MAX_S) return v;
    AcquireSRWLockExclusive(&lock); Scene *s = &S[i];
    if (s->used) {
        if (f == SCN_ACTIVE) look();
        if (f == SCN_HAS) { v = 0; for (int k = 0; k < s->n; k++) v |= part(s->g[k].kind); }
        else v = f == SCN_ICON ? s->icon : f == SCN_ACTIVE ? s->live : f == SCN_BUSY ? busy == i || want == i : f == SCN_MISSED ? s->missed : f == SCN_SKIP ? s->skip
            : f == SCN_HOTKEY ? s->hotkey : f == SCN_SCHED ? s->sched : f == SCN_TIME ? s->time_val : f == SCN_EVENTS ? s->events : f == SCN_RESTORE ? s->restore : -1;
    }
    ReleaseSRWLockExclusive(&lock); return v;
}
void scene_set(uint32_t id, int f, int v) {
    int i = (int)id - 1, hk_changed = 0; if (id < 1 || id > MAX_S) return;
    AcquireSRWLockExclusive(&lock); Scene *s = &S[i]; looked = 0;
    if (s->used) {
        if (f == SCN_APPLY) { discard_queued(); want = i; s->missed = 0; }
        else if (f == SCN_ICON) { s->icon = v; save(i); }
        else if (f == SCN_SKIP) { s->skip = v & 7; save(i); }
        else if (f == SCN_HOTKEY) { s->hotkey = v; hk_changed = 1; save(i); }
        else if (f == SCN_SCHED) { s->sched = v < 0 ? 0 : v > 3 ? 3 : v; s->last_fired = 0; if (s->sched == 1 && (s->time_val < 0 || s->time_val >= 1440)) s->time_val = 22 * 60; else if (s->sched >= 2 && (s->time_val < -120 || s->time_val > 120)) s->time_val = 0; save(i); }
        else if (f == SCN_TIME) { s->time_val = s->sched == 1 ? (v < 0 ? 0 : v >= 1440 ? 1439 : v) : (v < -120 ? -120 : v > 120 ? 120 : v); s->last_fired = 0; save(i); }
        else if (f == SCN_EVENTS) { s->events = v & 3; save(i); }
        else if (f == SCN_RESTORE) {
            s->restore = v && *s->app;
            if (!s->restore && want == i && queued_app) { discard_queued(); want = -1; }
            save(i);
        }
        else if (f == SCN_STORE) { take(s); save(i); }
        else if (f == SCN_DELETE) { hk_changed = s->hotkey != 0 || s->app[0]; memset(s, 0, sizeof *s); if (want == i) { discard_queued(); want = -1; } save(i); }
    }
    ReleaseSRWLockExclusive(&lock);
    ui_dirty();
    if (hk_changed) tray_prefs_changed();
    if (wake && (f == SCN_APPLY || f == SCN_SCHED || f == SCN_TIME || f == SCN_DELETE || f == SCN_RESTORE)) SetEvent(wake);
}
void scene_name(uint32_t id, wchar_t *out, size_t cap) { out[0] = 0; if (id < 1 || id > MAX_S) return; AcquireSRWLockShared(&lock); wcsncpy_s(out, cap, S[id - 1].name, _TRUNCATE); ReleaseSRWLockShared(&lock); }
void scene_app(uint32_t id, wchar_t *out, size_t cap) {
    out[0] = 0; if (!id || id > MAX_S) return;
    AcquireSRWLockShared(&lock); wcsncpy_s(out, cap, S[id - 1].app, _TRUNCATE); ReleaseSRWLockShared(&lock);
}
int scene_has_apps(void) {
    int any = 0;
    AcquireSRWLockShared(&lock);
    for (int i = 0; i < MAX_S; i++) any |= S[i].used && S[i].app[0];
    ReleaseSRWLockShared(&lock);
    return any;
}
int32_t ash_scene_app(uint32_t id, const uint8_t *text, size_t n) {
    if (!id || id > MAX_S || n > 255) return 0;
    wchar_t app[128] = {0};
    if (n) {
        int len = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)n, app, 127);
        if (len <= 4 || _wcsicmp(app + len - 4, L".exe") || wcspbrk(app, L"\\/:*?\"<>|")) return 0;
        for (int i = 0; i < len; i++) if (app[i] < 32) return 0;
    }
    AcquireSRWLockExclusive(&lock);
    int at = (int)id - 1, ok = S[at].used;
    for (int i = 0; i < MAX_S && *app; i++) if (i != at && S[i].used && !_wcsicmp(S[i].app, app)) ok = 0;
    if (ok) {
        if (want == at && queued_app) { discard_queued(); want = -1; }
        wcscpy_s(S[at].app, 128, app);
        if (!*app) S[at].restore = 0;
        last_app[0] = 0; save(at);
    }
    ReleaseSRWLockExclusive(&lock);
    if (ok) { ui_dirty(); tray_prefs_changed(); if (wake) SetEvent(wake); }
    return ok;
}
static void focus_app(const wchar_t *app, HANDLE process) {
    int fire = 0;
    AcquireSRWLockExclusive(&lock);
    if (!g_stop && _wcsicmp(last_app, app)) {
        wcsncpy_s(last_app, 128, app, _TRUNCATE);
        for (int i = 0; *app && i < MAX_S; i++) if (S[i].used && !_wcsicmp(S[i].app, app)) {
            if (want < 0 && busy != i) {
                if (S[i].restore && !DuplicateHandle(GetCurrentProcess(), process,
                        GetCurrentProcess(), &queued_app, SYNCHRONIZE, FALSE, 0)) {
                    queued_app = NULL; S[i].missed = 1; ui_dirty();
                    break;
                }
                want = i; S[i].missed = 0; fire = 1;
            }
            break;
        }
    }
    ReleaseSRWLockExclusive(&lock);
    if (fire && wake) SetEvent(wake);
}
void scene_foreground(void) {
    HWND h = GetForegroundWindow(); DWORD pid = 0;
    if (!h || !GetWindowThreadProcessId(h, &pid) || pid == GetCurrentProcessId()) return;
    // A packaged app (including Windows Settings) can share ApplicationFrameHost
    // with other apps. Its CoreWindow belongs to the executable the user chose.
    wchar_t cls[64];
    if (GetClassNameW(h, cls, _countof(cls)) && !wcscmp(cls, L"ApplicationFrameWindow")) {
        HWND content = FindWindowExW(h, NULL, L"Windows.UI.Core.CoreWindow", NULL);
        DWORD owner = 0;
        if (content && GetWindowThreadProcessId(content, &owner) && owner) pid = owner;
    }
    wchar_t path[1024]; DWORD n = _countof(path);
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid);
    if (!process) process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    int got = process && QueryFullProcessImageNameW(process, 0, path, &n);
    const wchar_t *slash = got ? wcsrchr(path, L'\\') : NULL;
    if (GetForegroundWindow() == h) focus_app(slash ? slash + 1 : L"", process);
    if (process) CloseHandle(process);
}
// Renames a scene, or keeps the current setup as a new one when id is 0.
uint32_t scene_keep(uint32_t id, int icon, const uint8_t *text, size_t n) {
    wchar_t w[32]; int len = n && n < 96 ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)n, w, 31) : 0; if (len <= 0 || id > MAX_S) return 0;
    w[len] = 0; for (int i = 0; i < len; i++) if (w[i] < 32) return 0;
    AcquireSRWLockExclusive(&lock); int i = (int)id - 1, fresh = !id;
    if (fresh) for (i = 0; i < MAX_S && S[i].used; i++) { }
    if (i >= MAX_S || (!fresh && !S[i].used)) i = -1;
    else { if (fresh) { memset(&S[i], 0, sizeof S[i]); S[i].used = 1; S[i].icon = icon; take(&S[i]); } wcscpy_s(S[i].name, 32, w); looked = 0; save(i); }
    ReleaseSRWLockExclusive(&lock); ui_dirty(); return (uint32_t)(i + 1);
}
