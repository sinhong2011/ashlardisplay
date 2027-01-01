// Updates and plugins from GitHub Releases. The newest version's number is the last part of the address
// that /releases/latest leads to. Every file is compared with its published SHA-256 before it is written.
// An update swaps the program and the plugins in use by renaming, which Windows allows while they run. The
// old files stay in .update\old until the new version has run for a while; if it does not start, they go back.
#include "ash.h"
#include "version.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <shellapi.h>
#include <time.h>
#include <wctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef UP_HOST                                     // tests use a server on this PC
#define UP_HOST L"github.com"
#define UP_PORT INTERNET_DEFAULT_HTTPS_PORT
#define UP_FLAGS WINHTTP_FLAG_SECURE
#endif
#define UP_REPO L"/sinhong2011/ashlardisplay/releases"
#define EXE L"ashlardisplay.exe"
enum { MAX_SIZE = 64 << 20, MAX_FILES = 16, NOTES_MAX = 64 << 10 };

// The plugins published with every version. Release files have dots for spaces.
static const wchar_t *const SHOP[] = { L"LG TV.dll", L"RAM lights.dll" }; static volatile LONG shop[_countof(SHOP)];

static volatile LONG state, pct, want; static HANDLE wake;
static SRWLOCK text_lock = SRWLOCK_INIT; static wchar_t found[24];
static SRWLOCK swapping = SRWLOCK_INIT;             // held from the first rename until the new version runs; quitting waits for it

static int parse(const wchar_t *s, int v[3]) { wchar_t end; return wcslen(s) < 20 && swscanf_s(s, L"%d.%d.%d%c", &v[0], &v[1], &v[2], &end, 1) == 3 && v[0] >= 0 && v[1] >= 0 && v[2] >= 0; }
int update_newer(const wchar_t *a, const wchar_t *b) {
    int x[3], y[3]; if (!parse(a, x) || !parse(b, y)) return 0;
    for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i];
    return 0;
}

// Some WinHTTP installations reject automatic proxy initialization with
// ERROR_INVALID_PARAMETER. Reuse the user's proxy and bypass list in that case.
static HINTERNET update_session(void) {
    HINTERNET session = WinHttpOpen(L"AshlarDisplay", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, NULL, NULL, 0);
    if (session || GetLastError() != ERROR_INVALID_PARAMETER) return session;
    WINHTTP_CURRENT_USER_IE_PROXY_CONFIG cfg = {0};
    if (!WinHttpGetIEProxyConfigForCurrentUser(&cfg)) return NULL;
    if (cfg.lpszProxy && *cfg.lpszProxy) {
        // Windows proxy clients can use comma separators, CIDR loopback
        // and bare IPv6. WinHTTP expects semicolons, wildcards and brackets.
        wchar_t *list = cfg.lpszProxyBypass;
        size_t cap = list ? 2 * wcslen(list) + 1 : 0;
        wchar_t *normalized = list ? calloc(cap, sizeof(wchar_t)) : NULL;
        if (normalized) {
            wchar_t *ctx = NULL;
            for (wchar_t *p = wcstok_s(list, L";, \t", &ctx); p; p = wcstok_s(NULL, L";, \t", &ctx)) {
                const wchar_t *entry = !wcscmp(p, L"127.0.0.0/8") ? L"127.*" :
                    !wcscmp(p, L"::1") ? L"[::1]" : p;
                if (*normalized) wcscat_s(normalized, cap, L";");
                wcscat_s(normalized, cap, entry);
            }
        }
        if (!list || normalized)
            session = WinHttpOpen(L"AshlarDisplay", WINHTTP_ACCESS_TYPE_NAMED_PROXY, cfg.lpszProxy, normalized, 0);
        free(normalized);
    }
    else if (!cfg.fAutoDetect && !cfg.lpszAutoConfigUrl)
        session = WinHttpOpen(L"AshlarDisplay", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    GlobalFree(cfg.lpszProxy);
    GlobalFree(cfg.lpszProxyBypass);
    GlobalFree(cfg.lpszAutoConfigUrl);
    return session;
}

// Gets `path`. With `to`, only the address it redirects to; otherwise the body, freed by the caller.
static uint8_t *get(const wchar_t *path, wchar_t *to, DWORD to_cap, DWORD *size, int show) {
    uint8_t *body = NULL; int ok = 0; DWORD n = 0, code = 0, len = sizeof code, total = 0;
    HINTERNET s = update_session(), c = NULL, r = NULL;
    if (s) { WinHttpSetTimeouts(s, 10000, 10000, 15000, 15000); c = WinHttpConnect(s, UP_HOST, UP_PORT, 0); }
    if (c) r = WinHttpOpenRequest(c, to ? L"HEAD" : L"GET", path, NULL, NULL, NULL, UP_FLAGS);
    if (!r) goto end;
    if (to) { DWORD off = WINHTTP_DISABLE_REDIRECTS; WinHttpSetOption(r, WINHTTP_OPTION_DISABLE_FEATURE, &off, sizeof off); }
    if (!WinHttpSendRequest(r, NULL, 0, NULL, 0, 0, 0) || !WinHttpReceiveResponse(r, NULL)) goto end;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &len, NULL);
    if (to) { len = to_cap * sizeof *to; ok = code >= 301 && code <= 308 && WinHttpQueryHeaders(r, WINHTTP_QUERY_LOCATION, NULL, to, &len, NULL); goto end; }
    len = sizeof total; WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, NULL, &total, &len, NULL);
    if (code != 200 || !total || total > MAX_SIZE || !(body = malloc(total))) goto end;
    while (n < total && !g_stop) {
        DWORD got = 0; if (!WinHttpReadData(r, body + n, total - n, &got) || !got) break;
        n += got; if (show) {
            LONG progress = (LONG)((ULONGLONG)n * 100 / total);
            if (progress != pct) { pct = progress; ui_dirty(); }
        }
    }
    ok = n == total;
end:
    if (r) WinHttpCloseHandle(r); if (c) WinHttpCloseHandle(c); if (s) WinHttpCloseHandle(s);
    if (!ok) { free(body); body = NULL; }
    if (size) *size = n;
    if (to && !ok) to[0] = 0;
    return body;
}

// What changed, in the app's three languages: the text this version was built with, or the one of a newer version.
static const uint8_t OWN_EN[] = {
#embed "../CHANGELOG.md"
}, OWN_HANT[] = {
#embed "../docs/changelog/zh-Hant.md"
}, OWN_HANS[] = {
#embed "../docs/changelog/zh-Hans.md"
};
static const struct { const uint8_t *b; DWORD n; const char *file; } OWN[] = { { OWN_EN, sizeof OWN_EN, "CHANGELOG.md" }, { OWN_HANT, sizeof OWN_HANT, "CHANGELOG.zh-Hant.md" }, { OWN_HANS, sizeof OWN_HANS, "CHANGELOG.zh-Hans.md" } };
static struct { uint8_t *b; DWORD n; } later[_countof(OWN)]; static volatile LONG later_rev;
int update_notes(uint8_t *out, size_t cap) {
    int l = lang_now(); AcquireSRWLockShared(&text_lock);
    const uint8_t *b = later[l].b ? later[l].b : OWN[l].b; DWORD n = later[l].b ? later[l].n : OWN[l].n;
    int ok = n <= cap; if (ok) memcpy(out, b, n);
    ReleaseSRWLockShared(&text_lock); return ok ? (int)n : 0;
}
static uint8_t *asset(const wchar_t *v, const char *name, DWORD *n, int show); static int genuine(const uint8_t *b, DWORD n, const char *sums, DWORD sn, const char *name);
static void fetch_notes(const wchar_t *v) {         // without them the update still works
    DWORD sn = 0; char *sums = (char *)asset(v, "SHA256SUMS.txt", &sn, 0); if (!sums) return;
    for (int i = 0; i < (int)_countof(OWN); i++) {
        DWORD n = 0; uint8_t *b = asset(v, OWN[i].file, &n, 0); if (!b) continue;
        if (n > NOTES_MAX || !genuine(b, n, sums, sn, OWN[i].file)) { free(b); continue; }
        AcquireSRWLockExclusive(&text_lock); uint8_t *was = later[i].b; later[i].b = b; later[i].n = n; later_rev++; ReleaseSRWLockExclusive(&text_lock); free(was); ui_dirty();
    }
    free(sums);
}

static int check(void) {
    wchar_t to[512]; get(UP_REPO L"/latest", to, 512, NULL, 0);
    wchar_t *v = wcsstr(to, UP_REPO L"/tag/v"); int n[3];
    if (!v || !parse(v += wcslen(UP_REPO L"/tag/v"), n)) return UP_OFFLINE;
    cfg_set_int(L"update_at", (int)(time(NULL) / 3600));
    if (!update_newer(v, ASH_VERSION)) return UP_NEWEST;
    AcquireSRWLockExclusive(&text_lock); wcscpy_s(found, 24, v); ReleaseSRWLockExclusive(&text_lock);
    fetch_notes(v);
    return UP_FOUND;
}

// A file's line in SHA256SUMS.txt is "<64 hex digits>  <name>".
static int listed(const char *sums, DWORD sn, const char *name, const char *hash) {
    size_t nn = strlen(name);
    for (const char *p = sums, *end = sums + sn; p < end; p++) {
        const char *e = memchr(p, '\n', (size_t)(end - p)); if (!e) e = end;
        size_t n = (size_t)(e - p); if (n && p[n - 1] == '\r') n--;
        if (n == 66 + nn && !memcmp(p + 64, "  ", 2) && !memcmp(p + 66, name, nn)) return !hash || !memcmp(p, hash, 64);
        p = e;
    }
    return 0;
}
static int genuine(const uint8_t *b, DWORD n, const char *sums, DWORD sn, const char *name) {
    uint8_t h[32]; char hex[65]; if (BCryptHash(BCRYPT_SHA256_ALG_HANDLE, NULL, 0, (PUCHAR)b, n, h, 32)) return 0;
    for (int k = 0; k < 32; k++) sprintf_s(hex + k * 2, 3, "%02x", h[k]);
    return listed(sums, sn, name, hex);
}
static int published(const wchar_t *file, char out[96]) { // a file's name on GitHub; 0 when it cannot have one
    size_t i = 0;
    for (; file[i] && i < 95; i++) { wchar_t c = file[i]; if (c == L' ') c = L'.'; if (!(c == L'.' || c == L'-' || c == L'_' || (c < 128 && iswalnum(c)))) return 0; out[i] = (char)c; }
    out[i] = 0; return i > 0 && !file[i];
}
static int asset_plugin(char name[96]) {            // ARM64 plugins are published beside the x64 ones
#ifdef _M_ARM64
    size_t n = strlen(name); if (n < 5 || n > 86 || strcmp(name + n - 4, ".dll")) return 0;
    memcpy(name + n - 4, ".arm64.dll", 11); return 1;
#else
    (void)name; return 1;
#endif
}
static uint8_t *asset(const wchar_t *v, const char *name, DWORD *n, int show) {
    wchar_t path[256]; swprintf_s(path, 256, UP_REPO L"/download/v%s/%S", v, name); return get(path, NULL, 0, n, show);
}
static int save(const wchar_t *path, const uint8_t *b, DWORD n) {
    DWORD wrote = 0; HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL); if (h == INVALID_HANDLE_VALUE) return 0;
    int ok = WriteFile(h, b, n, &wrote, NULL) && wrote == n; CloseHandle(h); if (!ok) DeleteFileW(path); return ok;
}

static int home(wchar_t *dir, wchar_t *exe) {       // the app's folder and its own file name
    DWORD n = GetModuleFileNameW(NULL, dir, MAX_PATH); if (!n || n > MAX_PATH - 110) return 0;
    wchar_t *s = wcsrchr(dir, L'\\'); if (!s) return 0;
    wcscpy_s(exe, MAX_PATH, s + 1); *s = 0; return 1;
}
static void clear(const wchar_t *dir) {             // only ever .update
    wchar_t p[MAX_PATH]; WIN32_FIND_DATAW f; if (_snwprintf_s(p, MAX_PATH, _TRUNCATE, L"%s\\*", dir) < 0) return;
    HANDLE h = FindFirstFileW(p, &f); if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..") || _snwprintf_s(p, MAX_PATH, _TRUNCATE, L"%s\\%s", dir, f.cFileName) < 0) continue;
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW(p);
        else if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) RemoveDirectoryW(p);
        else clear(p);
    } while (FindNextFileW(h, &f));
    FindClose(h); RemoveDirectoryW(dir);
}
typedef struct { wchar_t rel[96]; int moved, placed; } File;
static void join(wchar_t *out, const wchar_t *a, const wchar_t *b) { _snwprintf_s(out, MAX_PATH, _TRUNCATE, L"%s\\%s", a, b); }
static void put_back(File *f, int n, const wchar_t *dir, const wchar_t *old, const wchar_t *fresh, const wchar_t *exe) {
    wchar_t at[MAX_PATH], o[MAX_PATH], w[MAX_PATH];
    for (int i = n - 1; i >= 0; i--) {
        join(at, dir, _wcsicmp(f[i].rel, EXE) ? f[i].rel : exe); join(o, old, f[i].rel); join(w, fresh, f[i].rel);
        if (f[i].placed) MoveFileExW(at, w, MOVEFILE_REPLACE_EXISTING);
        if (f[i].moved) MoveFileExW(o, at, 0);
    }
}
static int swap(File *f, int n, const wchar_t *dir, const wchar_t *old, const wchar_t *fresh, const wchar_t *exe) {
    wchar_t at[MAX_PATH], o[MAX_PATH], w[MAX_PATH];
    for (int i = 0; i < n; i++) {
        join(at, dir, _wcsicmp(f[i].rel, EXE) ? f[i].rel : exe); join(o, old, f[i].rel); join(w, fresh, f[i].rel);
        for (int k = 0; k < 2; k++) { wchar_t *p = k ? o : at, *s = wcsrchr(p, L'\\'); *s = 0; CreateDirectoryW(p, NULL); *s = L'\\'; }
        if (GetFileAttributesW(at) != INVALID_FILE_ATTRIBUTES) f[i].moved = MoveFileExW(at, o, 0) != 0;
        if (GetFileAttributesW(at) == INVALID_FILE_ATTRIBUTES) f[i].placed = MoveFileExW(w, at, 0) != 0;
        if (!f[i].placed) { put_back(f, i + 1, dir, old, fresh, exe); return 0; }
    }
    return 1;
}

// Downloads one file of version `v`, checks it and saves it under `dir`. Returns 0 or why not.
static int bring(const wchar_t *v, const char *sums, DWORD sn, const char *name, const wchar_t *to, int show) {
    DWORD n = 0; uint8_t *b = asset(v, name, &n, show); if (!b) return UP_OFFLINE;
    int r = !genuine(b, n, sums, sn, name) ? UP_BAD : save(to, b, n) ? 0 : UP_FOLDER; free(b); return r;
}
static int install(void) {
    static File f[MAX_FILES]; int n = 1, bad; DWORD sn = 0; char name[96];
    wchar_t v[24], dir[MAX_PATH], exe[MAX_PATH], tmp[MAX_PATH], fresh[MAX_PATH], old[MAX_PATH], p[MAX_PATH], cmd[MAX_PATH * 2], ev[64];
    AcquireSRWLockShared(&text_lock); wcscpy_s(v, 24, found); ReleaseSRWLockShared(&text_lock);
    if (!v[0]) return check();
    if (!home(dir, exe)) return UP_FOLDER;
    char *sums = (char *)asset(v, "SHA256SUMS.txt", &sn, 0); if (!sums) return UP_OFFLINE;
    join(tmp, dir, L".update"); join(fresh, tmp, L"new"); join(old, tmp, L"old"); clear(tmp);
    if (!CreateDirectoryW(tmp, NULL)) { free(sums); return UP_FOLDER; }
    SetFileAttributesW(tmp, FILE_ATTRIBUTE_HIDDEN);
    wchar_t *const make[] = { fresh, old }; for (int i = 0; i < 2; i++) { CreateDirectoryW(make[i], NULL); join(p, make[i], L"plugins"); CreateDirectoryW(p, NULL); }
    char ver[24] = "", asset_exe[64];
    WideCharToMultiByte(CP_UTF8, 0, v, -1, ver, sizeof ver, NULL, NULL);
#ifdef _M_ARM64
    snprintf(asset_exe, sizeof asset_exe, "AshlarDisplay-%s-win-arm64.exe", ver);
    if (!listed(sums, sn, asset_exe, NULL)) { free(sums); clear(tmp); return UP_BAD; }
#else
    snprintf(asset_exe, sizeof asset_exe, "AshlarDisplay-%s-win-x64.exe", ver);
    if (!listed(sums, sn, asset_exe, NULL)) strcpy_s(asset_exe, sizeof asset_exe, "ashlardisplay.exe");
#endif
    f[0] = (File){ .rel = EXE }; join(p, fresh, EXE); bad = bring(v, sums, sn, asset_exe, p, 1);
    WIN32_FIND_DATAW d; join(p, dir, L"plugins\\*.dll"); HANDLE h = bad ? INVALID_HANDLE_VALUE : FindFirstFileW(p, &d);
    if (h != INVALID_HANDLE_VALUE) {                // the published plugins that are here; others stay as they are
        do {
            if (n == MAX_FILES || wcslen(d.cFileName) > 80 || !published(d.cFileName, name) || !asset_plugin(name) || !listed(sums, sn, name, NULL)) continue;
            f[n] = (File){0}; swprintf_s(f[n].rel, 96, L"plugins\\%s", d.cFileName); join(p, fresh, f[n++].rel); bad = bring(v, sums, sn, name, p, 0);
        } while (!bad && FindNextFileW(h, &d));
        FindClose(h);
    }
    free(sums); if (bad) { clear(tmp); return bad; }

    state = UP_INSTALL; ui_dirty(); AcquireSRWLockExclusive(&swapping);
    if (g_stop || !swap(f, n, dir, old, fresh, exe)) { ReleaseSRWLockExclusive(&swapping); clear(tmp); return UP_FOLDER; }
    swprintf_s(ev, 64, L"Local\\AshlarDisplayUpdate-%lu", GetCurrentProcessId()); HANDLE up = CreateEventW(NULL, TRUE, FALSE, ev);
    join(p, dir, exe); swprintf_s(cmd, _countof(cmd), L"\"%s\" --updated %lu%s", p, GetCurrentProcessId(), portable ? L" --portable" : L"");
    STARTUPINFOW si = { .cb = sizeof si }; PROCESS_INFORMATION pi; int good = 0;
    if (up && CreateProcessW(NULL, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) {
        HANDLE w[2] = { up, pi.hProcess }; good = WaitForMultipleObjects(2, w, FALSE, 10000) != WAIT_OBJECT_0 + 1;
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    }
    if (up) CloseHandle(up);
    if (!good) put_back(f, n, dir, old, fresh, exe);
    ReleaseSRWLockExclusive(&swapping);
    if (!good) { clear(tmp); return UP_REFUSED; }
    tray_quit(); return UP_INSTALL;
}
// A plugin comes from the release this program came from, so the two fit together.
static int fetch_plugin(int i) {
    wchar_t dir[MAX_PATH], exe[MAX_PATH], to[MAX_PATH], part[MAX_PATH]; char name[96]; DWORD sn = 0;
    if (!home(dir, exe) || !published(SHOP[i], name) || !asset_plugin(name)) return UP_FOLDER;
    char *sums = (char *)asset(ASH_VERSION, "SHA256SUMS.txt", &sn, 0); if (!sums) return UP_OFFLINE;
    join(to, dir, L"plugins"); CreateDirectoryW(to, NULL); wcscat_s(to, MAX_PATH, L"\\"); wcscat_s(to, MAX_PATH, SHOP[i]);
    wcscpy_s(part, MAX_PATH, to); wcscat_s(part, MAX_PATH, L".part");
    int bad = bring(ASH_VERSION, sums, sn, name, part, 0); free(sums); if (bad) return bad;
    if (!MoveFileExW(part, to, 0)) { DeleteFileW(part); return UP_FOLDER; }
    plugin_enable(ash_hash(SHOP[i]), 1); return UP_IDLE; // also when it was turned off before
}

// First thing in a version started by an update: say it runs, then let the old one put the hardware back.
void update_begin(void) {
    const wchar_t *a = wcsstr(GetCommandLineW(), L" --updated "); if (!a) return;
    DWORD pid = wcstoul(a + 11, NULL, 10); wchar_t n[64]; swprintf_s(n, 64, L"Local\\AshlarDisplayUpdate-%lu", pid);
    HANDLE up = OpenEventW(EVENT_MODIFY_STATE, FALSE, n); if (!up) return;
    HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, pid);
    SetEvent(up); CloseHandle(up); if (old) { WaitForSingleObject(old, 20000); CloseHandle(old); }
}
static DWORD WINAPI work(void *arg) {
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Updates");
    (void)arg; WaitForSingleObject(wake, 20000);
    wchar_t dir[MAX_PATH], exe[MAX_PATH], tmp[MAX_PATH]; if (home(dir, exe) && !g_stop) { join(tmp, dir, L".update"); clear(tmp); }
    for (; !g_stop; WaitForSingleObject(wake, 3600000)) {
        for (int i = 0; i < (int)_countof(SHOP); i++) if (shop[i] == UP_LOAD) { shop[i] = fetch_plugin(i); ui_dirty(); }
        LONG w = InterlockedExchange(&want, 0); int due = (int)(time(NULL) / 3600) - cfg_int(L"update_at", 0);
        if (w == UP_DO_INSTALL) { state = UP_LOAD; state = install(); }
        else if (w == UP_DO_CHECK) { state = UP_CHECK; state = check(); }
        else if (cfg_int(L"update_auto", 0) && (due >= 24 || due < 0) && state != UP_FOUND) { int r = check(); if (r == UP_FOUND) state = r; } // quietly
        ui_dirty();
    }
    return 0;
}
void update_start(void) { wake = CreateEventW(NULL, FALSE, FALSE, NULL); HANDLE t = CreateThread(NULL, 0, work, NULL, 0, NULL); if (t) CloseHandle(t); }
void update_stop(void) { AcquireSRWLockExclusive(&swapping); } // never in the middle of a swap, and none after this
int update_get(int f) { return f == P_NOTES ? (int)later_rev * 4 + lang_now() + 1 : f == P_UPDATE_AUTO ? cfg_int(L"update_auto", 0) : f == P_UPDATE_PCT ? (int)pct : (int)state; }
void update_set(int f, int v) {
    if (f == P_UPDATE_AUTO) { cfg_set_int(L"update_auto", v != 0); if (v) SetEvent(wake); return; }
    if (v == UP_DO_PAGE) { ShellExecuteW(NULL, L"open", L"https://github.com" UP_REPO L"/latest", NULL, NULL, SW_SHOWNORMAL); return; }
    if (state == UP_CHECK || state == UP_LOAD || state == UP_INSTALL) return;
    state = v == UP_DO_INSTALL ? UP_LOAD : UP_CHECK; pct = 0; want = v; SetEvent(wake);
}
void update_text(int f, wchar_t *out, size_t cap) {
    if (f != P_UPDATE) { wcscpy_s(out, cap, ASH_VERSION); return; }
    AcquireSRWLockShared(&text_lock); wcscpy_s(out, cap, found); ReleaseSRWLockShared(&text_lock);
}
int shop_count(void) { return (int)_countof(SHOP); }
int shop_get(uint32_t id, int f) { int i = (int)id - 1; return i < 0 || i >= shop_count() ? -1 : f == S_HERE ? plugin_here(SHOP[i]) : (int)shop[i]; }
void shop_fetch(uint32_t id) { int i = (int)id - 1; if (i >= 0 && i < shop_count() && shop[i] != UP_LOAD && !plugin_here(SHOP[i])) { shop[i] = UP_LOAD; SetEvent(wake); } }
void shop_name(uint32_t id, wchar_t *out, size_t cap) { int i = (int)id - 1; out[0] = 0; if (i >= 0 && i < shop_count()) wcsncpy_s(out, cap, SHOP[i], wcslen(SHOP[i]) - 4); }
