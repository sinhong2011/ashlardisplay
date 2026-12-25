// Scenes: the setup of the moment under a name, and putting it back. Taking a setup only reads the
// snapshots. Applying one runs on its own thread, because screens and a TV need seconds to follow:
// each value is asked for, looked at again, and asked for once more when it did not stick.
#include "ash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_S 8
#define MAX_G 96
typedef struct { int kind; uint32_t id; int f, v; } Goal;
typedef struct { int used, icon, skip, missed, live, n; wchar_t name[32]; Goal g[MAX_G]; } Scene;
static Scene S[MAX_S]; static SRWLOCK lock = SRWLOCK_INIT; // held before any other subsystem's lock, never after
static HANDLE wake, thread; static int want = -1, busy = -1; static ULONGLONG looked;

typedef struct { uint32_t id; int n; AshItem it[MAX_ITEMS]; } Reader; // one plugin's items, read once per round
static int part(int kind) { return kind == K_DISPLAY ? 1 : kind == K_DEVICE ? 2 : 4; }
static int now_of(Reader *r, const Goal *g) {       // -1 when it is not there now
    if (g->kind == K_DISPLAY) return display_get(g->id, g->f);
    if (g->kind == K_DEVICE) return audio_get(K_DEVICE, g->id, g->f);
    if (r->id != g->id) { r->id = g->id; r->n = plugin_items(g->id, r->it, MAX_ITEMS); }
    for (int i = 0; i < r->n; i++) if (r->it[i].id == g->f - PL_ITEM_AT && r->it[i].flags & ASH_SCENE && (r->it[i].kind != ASH_COLOR || r->it[i].flags & ASH_MAIN)) return r->it[i].value;
    return -1;
}
static int glides(const Goal *g) { return g->kind == K_DISPLAY ? g->f == D_LEVEL || g->f == D_CONTRAST : g->kind == K_DEVICE && g->f == A_VOL; }
static int is_slider(const Reader *r, const Goal *g) { if (g->kind == K_PLUGIN && r->id == g->id) for (int i = 0; i < r->n; i++) if (r->it[i].id == g->f - PL_ITEM_AT) return r->it[i].kind == ASH_SLIDER; return 0; }
// A volume in a plugin has a mute switch beside it.
static int is_volume(const Reader *r, const Goal *g) { if (g->kind == K_PLUGIN && r->id == g->id) for (int i = 0; i < r->n; i++) if (r->it[i].id == g->f - PL_ITEM_AT) return r->it[i].kind == ASH_SLIDER && r->it[i].partner; return 0; }
static int same(const Reader *r, const Goal *g, int now) { int d = now - g->v; return now >= 0 && (glides(g) || is_slider(r, g) ? d >= -2 && d <= 2 : !d); }

static void add(Scene *s, int kind, uint32_t id, int f, int v) { if (v >= 0 && s->n < MAX_G) s->g[s->n++] = (Goal){ kind, id, f, v }; }
static void take(Scene *s) {                        // lock held: the setup of this moment
    static Reader r; static const int LOOK[] = { D_HDR, D_LEVEL, D_CONTRAST, D_WARM, D_GAMMA, D_SOFT };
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
}
static void load(int i) {
    static wchar_t t[MAX_G * 48]; wchar_t sec[16]; Scene *s = &S[i]; int n = 0; unsigned c; swprintf_s(sec, 16, L"scene%d", i + 1);
    cfg_text_in(sec, L"name", t, _countof(t));
    for (wchar_t *p = t; n < 31 && wcslen(p) >= 4 && swscanf_s(p, L"%4x", &c) == 1 && c >= 32; p += 4) s->name[n++] = (wchar_t)c;
    s->name[n] = 0; if (!n) return;
    cfg_text_in(sec, L"icon", t, _countof(t)); s->icon = _wtoi(t); cfg_text_in(sec, L"skip", t, _countof(t)); s->skip = _wtoi(t) & 7;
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
static int run_one(const Scene *s) {                // returns how many values could not be set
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
        WaitForSingleObject(wake, 500);
    }
    for (int i = 0; i < n; i++) missed += !G[i].done && !G[i].held;
    return missed;
}
static DWORD WINAPI run(void *arg) {
    (void)arg; static Scene s;
    while (!g_stop) {
        AcquireSRWLockExclusive(&lock); int i = want; want = -1; if (i >= 0) { s = S[i]; if (!s.used) i = -1; } busy = i; ReleaseSRWLockExclusive(&lock);
        if (i < 0) { WaitForSingleObject(wake, INFINITE); continue; }
        int missed = run_one(&s);
        AcquireSRWLockExclusive(&lock); busy = -1; looked = 0; if (S[i].used && want < 0) S[i].missed = missed; ReleaseSRWLockExclusive(&lock);
    }
    return 0;
}
void scene_start(void) {
    AcquireSRWLockExclusive(&lock); for (int i = 0; i < MAX_S; i++) load(i); ReleaseSRWLockExclusive(&lock);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL); thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
}
void scene_stop(void) { if (wake) SetEvent(wake); if (thread) WaitForSingleObject(thread, 1000); }

// ---- for the window and the tray panel. An id is the scene's place, counted from 1.
static void look(void) {                            // lock held: which scenes match what is set now, volumes aside
    static Reader r; ULONGLONG t = GetTickCount64(); if (looked && t - looked < 300) return;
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
        else v = f == SCN_ICON ? s->icon : f == SCN_ACTIVE ? s->live : f == SCN_BUSY ? busy == i || want == i : f == SCN_MISSED ? s->missed : f == SCN_SKIP ? s->skip : -1;
    }
    ReleaseSRWLockExclusive(&lock); return v;
}
void scene_set(uint32_t id, int f, int v) {
    int i = (int)id - 1; if (id < 1 || id > MAX_S) return;
    AcquireSRWLockExclusive(&lock); Scene *s = &S[i]; looked = 0;
    if (s->used) {
        if (f == SCN_APPLY) { want = i; s->missed = 0; }
        else if (f == SCN_ICON) { s->icon = v; save(i); }
        else if (f == SCN_SKIP) { s->skip = v & 7; save(i); }
        else if (f == SCN_STORE) { take(s); save(i); }
        else if (f == SCN_DELETE) { memset(s, 0, sizeof *s); if (want == i) want = -1; save(i); }
    }
    ReleaseSRWLockExclusive(&lock); if (f == SCN_APPLY && wake) SetEvent(wake);
}
void scene_name(uint32_t id, wchar_t *out, size_t cap) { out[0] = 0; if (id < 1 || id > MAX_S) return; AcquireSRWLockShared(&lock); wcsncpy_s(out, cap, S[id - 1].name, _TRUNCATE); ReleaseSRWLockShared(&lock); }
// Renames scene `id`, or keeps the current setup as a new one when it is 0. Returns the id; 0 when the name is no good or there is no room.
uint32_t scene_keep(uint32_t id, int icon, const uint8_t *text, size_t n) {
    wchar_t w[32]; int len = n && n < 96 ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)text, (int)n, w, 31) : 0; if (len <= 0 || id > MAX_S) return 0;
    w[len] = 0; for (int i = 0; i < len; i++) if (w[i] < 32) return 0;
    AcquireSRWLockExclusive(&lock); int i = (int)id - 1, fresh = !id;
    if (fresh) for (i = 0; i < MAX_S && S[i].used; i++) { }
    if (i >= MAX_S || (!fresh && !S[i].used)) i = -1;
    else { if (fresh) { memset(&S[i], 0, sizeof S[i]); S[i].used = 1; S[i].icon = icon; take(&S[i]); } wcscpy_s(S[i].name, 32, w); looked = 0; save(i); }
    ReleaseSRWLockExclusive(&lock); return (uint32_t)(i + 1);
}
