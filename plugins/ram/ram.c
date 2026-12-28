// The RAM lights plugin: RAM lighting through OpenRGB's local SDK server. RAM lights sit on the same bus as the memory's SPD
// chips and need a signed kernel driver to reach, so the bus work is left to OpenRGB.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ash_plugin.h"
#include "ram_text.h"

#ifndef RGB_PORT
#define RGB_PORT 6742
#endif
#define MAX_RAM 16
#define DEVICE_DRAM 1
enum { PK_COUNT = 0, PK_DATA = 1, PK_NAME = 50, PK_LIST_CHANGED = 100, PK_LEDS = 1050, PK_CUSTOM = 1100, PK_UPDATE_MODE = 1101 };

enum { I_ON = 1, I_BRIGHT, I_COLOR, I_RESTORE, I_EFFECT, I_PALETTE, I_SPEED, I_REVERSE };
static const AshHost *host; static HANDLE thread; static volatile LONG quit, rescan;
static struct { CRITICAL_SECTION cs; HANDLE wake; } W; // state below, under W.cs
static SOCKET line_to = INVALID_SOCKET;             // the open connection, so that `stop` can cut it
static int unsaved;
static ULONGLONG save_at;
typedef struct { int effect, palette, speed, reverse; } Style;
static Style style = { .speed = 50 };
static const char *effects[] = { "Solid", "Wave", "Comet", "Colour cycle", "Breathing" };
static const struct { const char *name; int rgb[6]; } palettes[] = {
    { "Rainbow", { 0xff0000, 0xffac00, 0x00ff40, 0x00dfff, 0x3020ff, 0xff00ac } },
    { "Aurora", { 0x00ff94, 0x00eaff, 0x176aff, 0x7722ff, 0x165aff, 0x00ffc8 } },
    { "Cyberpunk", { 0xff008c, 0xbc00ff, 0x381aff, 0x00ecff, 0x481aff, 0xff00ee } },
    { "Embers", { 0x910010, 0xff2600, 0xff9000, 0xffe05a, 0xff6000, 0xec0900 } },
    { "Glacier", { 0x071fbf, 0x008cff, 0x57faff, 0xeaffff, 0x21caff, 0x084aff } },
    { "Sunset", { 0x5100aa, 0xe42399, 0xff5750, 0xffbb42, 0xff436d, 0x9f16bb } }
};

// Phase wraps at 65536. Interpolate the last stop back to the first.
static uint32_t pixel(Style f, int solid, int level, unsigned phase, int j, int count) {
    unsigned pos = (unsigned)j * 65536 / count;
    unsigned t = phase;
    if (f.effect == 1 || f.effect == 2) t = (phase + (f.reverse ? pos : -pos)) & 65535;
    if (f.effect == 2) level = level * (100 - (int)(t * 94 / 65536)) / 100;
    if (f.effect == 4) {
        int x = (int)(phase % 32768) - 16384;
        level = level * (100 - x * x / 3000000) / 100;
    }
    const int *stops = palettes[f.palette].rgb;
    unsigned u = t * 6, i = u >> 16, mix = u & 65535;
    int a = f.effect ? stops[i] : solid, b = f.effect ? stops[(i+1)%6] : solid;
    uint32_t wire = 0;
    for (int shift = 0; shift <= 16; shift += 8) {
        unsigned v = ((a >> shift & 255) * (65536 - mix) + (b >> shift & 255) * mix) >> 16;
        wire |= (v * level / 100) << (16 - shift);
    }
    return wire;
}
static int status, sticks, color = 0xffffff, bright = 100, on = 1, dirty, chosen, want_restore;
static struct { uint32_t dev; int leds, orig_idx; uint8_t *orig_mode; size_t orig_len; } ram[MAX_RAM]; static int ram_n; // worker thread only
static int list_changed;
enum { NO_SERVER, NO_RAM, READY };                  // status

// WSAEventSelect makes the socket nonblocking. Wait only when a packet
// actually needs more bytes or send buffer space, never on a periodic tick.
static int ready(SOCKET s, int writing) {
    if (WSAGetLastError() != WSAEWOULDBLOCK || quit) return 0;
    fd_set fds; FD_ZERO(&fds); FD_SET(s, &fds);
    struct timeval timeout = { 5, 0 };
    return select(0, writing ? NULL : &fds, writing ? &fds : NULL, NULL, &timeout) == 1;
}
static int send_all(SOCKET s, const void *b, int n) {
    const char *p = b;
    while (n > 0) {
        int k = send(s, p, n, 0);
        if (k == SOCKET_ERROR && ready(s, 1)) continue;
        if (k <= 0) return 0;
        p += k; n -= k;
    }
    return 1;
}
static int recv_all(SOCKET s, void *b, int n) {
    char *p = b;
    while (n > 0) {
        int k = recv(s, p, n, 0);
        if (k == SOCKET_ERROR && ready(s, 0)) continue;
        if (k <= 0) return 0;
        p += k; n -= k;
    }
    return 1;
}
static int packet(SOCKET s, uint32_t dev, uint32_t id, const void *data, uint32_t n) {
    uint32_t h[4] = { 0x4247524fu, dev, id, n };    // "ORGB"
    return send_all(s, h, sizeof h) && (!n || send_all(s, data, (int)n));
}
static uint8_t *receive(SOCKET s, uint32_t *id, uint32_t *n) {
    uint32_t h[4];
    if (!recv_all(s, h, sizeof h) || h[0] != 0x4247524fu || h[3] > (1u << 22)) return NULL;
    uint8_t *b = malloc(h[3] + 1u); if (!b) return NULL;
    if (h[3] && !recv_all(s, b, (int)h[3])) { free(b); return NULL; }
    *id = h[2]; *n = h[3];
    if (*id == PK_LIST_CHANGED) list_changed = 1;
    return b;
}
// Notices can also arrive between a request and its reply.
static uint8_t *reply(SOCKET s, uint32_t id, uint32_t *n) {
    for (int i = 0; i < 64; i++) {
        uint32_t got;
        uint8_t *b = receive(s, &got, n);
        if (!b || got == id) return b;
        free(b);
    }
    return NULL;
}

typedef struct { const uint8_t *p, *end; int bad; } Rd;
static void skip(Rd *r, size_t n) { if ((size_t)(r->end - r->p) < n) { r->bad = 1; r->p = r->end; } else r->p += n; }
static uint32_t rd(Rd *r, int n) { uint32_t v = 0; if (r->end - r->p < n) { r->bad = 1; r->p = r->end; return 0; } memcpy(&v, r->p, (size_t)n); r->p += n; return v; }
static void skip_text(Rd *r) { skip(r, rd(r, 2)); }

static int str_has_ci(const uint8_t *s, uint32_t len, const char *sub) {
    size_t slen = strlen(sub);
    while (len > 0 && s[len - 1] == 0) len--;
    if (slen == 0 || len < slen) return 0;
    for (uint32_t i = 0; i + slen <= len; i++) if (!_strnicmp((const char *)s + i, sub, slen)) return 1;
    return 0;
}
static int str_eq_ci(const uint8_t *s, uint32_t len, const char *word) {
    while (len > 0 && s[len - 1] == 0) len--;
    size_t wlen = strlen(word);
    return len == wlen && !_strnicmp((const char *)s, word, wlen);
}
static int reset_score(const uint8_t *nm, uint32_t nlen, int is_active) {
    if (str_eq_ci(nm, nlen, "Direct") || str_eq_ci(nm, nlen, "Custom")) return 0;
    int plain = str_eq_ci(nm, nlen, "Off") || str_eq_ci(nm, nlen, "Static");
    if (is_active && !plain) return 100;
    if (str_has_ci(nm, nlen, "Rainbow")) return 80;
    if (str_has_ci(nm, nlen, "Spectrum") || str_has_ci(nm, nlen, "Cycle") || str_has_ci(nm, nlen, "Default")) return 70;
    if (!plain) return 50;
    return str_eq_ci(nm, nlen, "Static") ? 20 : 10;
}

// Protocol 0 device block: returns its type, LED count, first colour, and the best hardware reset mode bytes, or 0 when malformed.
static int parse(const uint8_t *b, uint32_t n, int *type, int *leds, int *first, int *orig_idx, const uint8_t **orig_p, size_t *orig_len) {
    Rd r = { b, b + n, 0 };
    *orig_idx = -1; *orig_p = NULL; *orig_len = 0;
    skip(&r, 4); *type = (int)rd(&r, 4);
    for (int i = 0; i < 5; i++) skip_text(&r);      // name, description, version, serial, location
    uint32_t k = rd(&r, 2); int active = (int)rd(&r, 4), best = 0;
    for (uint32_t m = 0; m < k && !r.bad; m++) {
        const uint8_t *start = r.p;
        uint32_t nlen = rd(&r, 2); const uint8_t *nm = r.p; skip(&r, nlen);
        skip(&r, 9 * 4); skip(&r, (size_t)rd(&r, 2) * 4);
        if (r.bad) break;
        size_t mlen = (size_t)(r.p - start);
        int sc = reset_score(nm, nlen, (int)m == active);
        if (sc > best) { best = sc; *orig_idx = (int)m; *orig_p = start; *orig_len = mlen; }
    }
    k = rd(&r, 2);
    while (k-- && !r.bad) { skip_text(&r); skip(&r, 4 * 4); skip(&r, rd(&r, 2)); }
    k = rd(&r, 2);
    while (k-- && !r.bad) { skip_text(&r); skip(&r, 4); }
    k = rd(&r, 2); uint32_t c = k ? rd(&r, 4) : 0; if (k) skip(&r, (size_t)(k - 1) * 4);
    *leds = (int)k; *first = (int)((c & 0xff) << 16 | (c & 0xff00) | (c >> 16 & 0xff)); // wire order is BGR
    return !r.bad;
}

static int direct, moving;
static int scan(SOCKET s) {
    direct = moving = 0;
    uint32_t n = 0, count = 0; int seen = -1;
    if (!packet(s, 0, PK_COUNT, NULL, 0)) return 0;
    uint8_t *b = reply(s, PK_COUNT, &n); if (!b) return 0;
    if (n >= 4) memcpy(&count, b, 4);
    free(b);
    int prev_n = ram_n;
    struct { uint32_t dev; int orig_idx; uint8_t *orig_mode; size_t orig_len; } prev[MAX_RAM];
    for (int i = 0; i < prev_n; i++) { prev[i].dev = ram[i].dev; prev[i].orig_idx = ram[i].orig_idx; prev[i].orig_mode = ram[i].orig_mode; prev[i].orig_len = ram[i].orig_len; }
    ram_n = 0;
    for (uint32_t i = 0; i < count && i < 128; i++) {
        int type, leds, first, oidx; const uint8_t *op; size_t olen;
        if (!packet(s, i, PK_DATA, NULL, 0) || !(b = reply(s, PK_DATA, &n))) {
            for (int k = 0; k < prev_n; k++) free(prev[k].orig_mode);
            return 0;
        }
        if (parse(b, n, &type, &leds, &first, &oidx, &op, &olen) && type == DEVICE_DRAM && leds > 0 && leds <= 1024 && ram_n < MAX_RAM) {
            ram[ram_n].dev = i; ram[ram_n].leds = leds; ram[ram_n].orig_idx = -1; ram[ram_n].orig_mode = NULL; ram[ram_n].orig_len = 0;
            for (int k = 0; k < prev_n; k++) if (prev[k].dev == i && prev[k].orig_mode) {
                ram[ram_n].orig_idx = prev[k].orig_idx; ram[ram_n].orig_mode = prev[k].orig_mode; ram[ram_n].orig_len = prev[k].orig_len;
                prev[k].orig_mode = NULL; break;
            }
            if (!ram[ram_n].orig_mode && oidx >= 0 && op && olen > 0) {
                uint8_t *cp = malloc(olen);
                if (cp) { memcpy(cp, op, olen); ram[ram_n].orig_idx = oidx; ram[ram_n].orig_mode = cp; ram[ram_n].orig_len = olen; }
            }
            ram_n++; if (seen < 0) seen = first;
        }
        free(b);
    }
    for (int k = 0; k < prev_n; k++) free(prev[k].orig_mode);
    EnterCriticalSection(&W.cs);
    sticks = ram_n; status = ram_n ? READY : NO_RAM;
    if (chosen) dirty = 1;                          // put the user's colour back after a restart
    else if (seen > 0) color = seen;
    LeaveCriticalSection(&W.cs);
    return 1;
}


static int paint(SOCKET s) {
    static ULONGLONG last;
    static double cycle;
    ULONGLONG now = GetTickCount64();
    int was_moving = moving;
    EnterCriticalSection(&W.cs);
    int rest_go = want_restore; want_restore = 0;
    Style f = style;
    moving = ram_n && chosen && on && bright && f.effect;
    int go = dirty || moving, c = color, k = on ? bright : 0; dirty = 0;
    LeaveCriticalSection(&W.cs);
    if (rest_go) {
        direct = 0;
        for (int i = 0; i < ram_n; i++) {
            if (ram[i].orig_idx < 0 || !ram[i].orig_mode || !ram[i].orig_len) continue;
            uint32_t total = (uint32_t)(8u + ram[i].orig_len);
            uint8_t *b = malloc(total); if (!b) return 0;
            int32_t midx = ram[i].orig_idx;
            memcpy(b, &total, 4); memcpy(b + 4, &midx, 4); memcpy(b + 8, ram[i].orig_mode, ram[i].orig_len);
            int ok = packet(s, ram[i].dev, PK_UPDATE_MODE, b, total);
            free(b); if (!ok) return 0;
        }
        return 1;
    }
    if (!go) return 1;
    if (moving && was_moving) {
        cycle += (now - last) * (1.0 + f.speed * 0.09) / 16000.0;
        cycle -= (unsigned long long)cycle;
    }
    last = now;
    unsigned phase = (unsigned)(cycle * 65536);
    uint8_t b[6 + 4 * 1024];
    for (int i = 0; i < ram_n; i++) {
        uint32_t n = 6u + 4u * (uint32_t)ram[i].leds;
        uint16_t l = (uint16_t)ram[i].leds;
        memcpy(b, &n, 4); memcpy(b + 4, &l, 2);
        for (int j = 0; j < ram[i].leds; j++) {
            uint32_t v = pixel(f, c, k, phase, j, l);
            memcpy(b + 6 + j * 4, &v, 4);
        }
        int ok = (direct || packet(s, ram[i].dev, PK_CUSTOM, NULL, 0)) && packet(s, ram[i].dev, PK_LEDS, b, n);
        if (!ok) return 0;
    }
    direct = 1;
    return 1;
}

static SOCKET dial(void) {
    SOCKADDR_IN a = { .sin_family = AF_INET, .sin_port = htons(RGB_PORT) }; a.sin_addr.S_un.S_addr = htonl(INADDR_LOOPBACK);
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    if (connect(s, (SOCKADDR *)&a, sizeof a)) { closesocket(s); return INVALID_SOCKET; }
    return s;
}
static int number(const wchar_t *k, int def) { wchar_t t[16]; host->get(host->ctx, k, t, 16); return t[0] ? _wtoi(t) : def; }
static void keep(const wchar_t *k, int v) { wchar_t t[16]; swprintf_s(t, 16, L"%d", v); host->set(host->ctx, k, t); }
static void save(void) {
    EnterCriticalSection(&W.cs); Style f = style; int go = unsaved, c = color, b = bright, o = on, ch = chosen; unsaved = 0; LeaveCriticalSection(&W.cs);
    if (go) { keep(L"color", c); keep(L"bright", b); keep(L"on", o); keep(L"set", ch);
        keep(L"effect", f.effect); keep(L"palette", f.palette);
        keep(L"speed", f.speed); keep(L"reverse", f.reverse); }
}
// With a steady colour (or lights off) there is no deadline after the
// last settings write. A disconnect, list change, edit or stop wakes us.
static DWORD rest(HANDLE network, DWORD ms) {
    HANDLE events[] = { W.wake, network };
    ULONGLONG end = ms == INFINITE ? UINT64_MAX : GetTickCount64() + ms;
    for (;;) {
        EnterCriticalSection(&W.cs);
        ULONGLONG due = unsaved ? save_at : UINT64_MAX;
        LeaveCriticalSection(&W.cs);
        ULONGLONG now = GetTickCount64();
        if (quit) return WAIT_OBJECT_0;
        if (now >= due) { save(); continue; }
        if (now >= end) return WAIT_TIMEOUT;
        if (end < due) due = end;
        DWORD delay = due == UINT64_MAX ? INFINITE : (DWORD)(due - now);
        DWORD result = WaitForMultipleObjects(network ? 2 : 1, events, FALSE, delay);
        if (result != WAIT_TIMEOUT) return result;
    }
}
static int read_notice(SOCKET s, WSAEVENT network) {
    WSANETWORKEVENTS ev = {0};
    if (WSAEnumNetworkEvents(s, network, &ev) == SOCKET_ERROR ||
        (ev.lNetworkEvents & FD_CLOSE) || ev.iErrorCode[FD_READ_BIT]) return 0;
    // A synchronous scan may already have consumed the signalled reply.
    u_long pending = 0;
    if (ioctlsocket(s, FIONREAD, &pending) == SOCKET_ERROR) return 0;
    if (!pending) return 1;
    uint32_t id, n;
    uint8_t *notice = receive(s, &id, &n);
    if (!notice) return 0;
    free(notice);
    return 1;
}
static void connected(SOCKET s, WSAEVENT network) {
    if (WSAEventSelect(s, network, FD_READ | FD_CLOSE) == SOCKET_ERROR ||
        !packet(s, 0, PK_NAME, "AshlarDisplay", 14)) return;
    list_changed = 1;
    while (!quit) {
        if (InterlockedExchange(&rescan, 0) || list_changed) {
            list_changed = 0;
            if (!scan(s)) return;
            if (list_changed) continue;
        }
        if (!paint(s)) return;
        // Unrelated notices must not accelerate or stall the animation.
        ULONGLONG next = GetTickCount64() + 50;
        while (!quit && !list_changed) {
            ULONGLONG now = GetTickCount64();
            if (moving && now >= next) break;
            DWORD reason = rest(network, moving ? (DWORD)(next - now) : INFINITE);
            if (reason == WAIT_FAILED) return;
            if (reason != WAIT_OBJECT_0 + 1) break;
            if (!read_notice(s, network)) return;
        }
    }
}
static DWORD WINAPI run(void *arg) {
    WSAEVENT network = (WSAEVENT)arg;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.RAM lights");
    DWORD retry = 1000;
    while (!quit) {
        SOCKET s = dial();
        if (s != INVALID_SOCKET) {
            EnterCriticalSection(&W.cs); line_to = s; LeaveCriticalSection(&W.cs);
            WSAResetEvent(network);
            if (!quit) connected(s, network);
            retry = 1000;
            EnterCriticalSection(&W.cs); line_to = INVALID_SOCKET; LeaveCriticalSection(&W.cs); closesocket(s);
        }
        EnterCriticalSection(&W.cs); status = NO_SERVER; sticks = 0; LeaveCriticalSection(&W.cs);
        if (!quit && rest(NULL, retry) == WAIT_TIMEOUT) retry = retry < 15000 ? retry * 2 : 30000;
    }
    WSACloseEvent(network);
    return 0;
}

static void event(int32_t what) {
    if (what == ASH_EV_RESUME) { InterlockedExchange(&rescan, 1); SetEvent(W.wake); }
}

static int start(const AshHost *h) {
    WSADATA wd; host = h; if (WSAStartup(MAKEWORD(2, 2), &wd)) return 0;
    InitializeCriticalSection(&W.cs); W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    chosen = number(L"set", 0);
    if (chosen) { color = number(L"color", 0xffffff) & 0xffffff; bright = number(L"bright", 100); on = number(L"on", 1) != 0; if (bright < 0 || bright > 100) bright = 100; }
    style.effect = chosen ? number(L"effect", 0) : 0;
    style.palette = number(L"palette", 0);
    style.speed = number(L"speed", 50);
    style.reverse = number(L"reverse", 0) != 0;
    if ((unsigned)style.effect >= _countof(effects)) style.effect = 0;
    if ((unsigned)style.palette >= _countof(palettes)) style.palette = 0;
    if ((unsigned)style.speed > 100) style.speed = 50;
    WSAEVENT network = WSACreateEvent();
    if (W.wake && network != WSA_INVALID_EVENT &&
        (thread = CreateThread(NULL, 0, run, network, 0, NULL))) return 1;
    if (network != WSA_INVALID_EVENT) WSACloseEvent(network);
    if (W.wake) CloseHandle(W.wake);
    DeleteCriticalSection(&W.cs);
    WSACleanup();
    return 0;
}
static int stop(uint32_t wait_ms) {
    InterlockedExchange(&quit, 1); save(); SetEvent(W.wake);
    EnterCriticalSection(&W.cs); if (line_to != INVALID_SOCKET) shutdown(line_to, SD_BOTH); LeaveCriticalSection(&W.cs);
    if (WaitForSingleObject(thread, wait_ms) != WAIT_OBJECT_0) return 0;
    for (int i = 0; i < ram_n; i++) { free(ram[i].orig_mode); ram[i].orig_mode = NULL; }
    CloseHandle(thread); CloseHandle(W.wake); DeleteCriticalSection(&W.cs); WSACleanup(); return 1;
}

static const char *tr(const char *en) {
    int l = host && host->language ? host->language(host->ctx) : 0;
    if (l == 1 || l == 2) for (size_t i = 0; i < _countof(RAM_TEXT); i++) if (!strcmp(en, RAM_TEXT[i][0])) return RAM_TEXT[i][l];
    return en;
}
typedef struct { AshItem *at; int n, cap; } List;
static void add(List *l, AshItem item, const char *label, const char *about) {
    if (l->n == l->cap) return;
    snprintf(item.label, sizeof item.label, "%s", label); snprintf(item.about, sizeof item.about, "%s", about); l->at[l->n++] = item;
}
#define ADD(label, about, ...) add(&l, (AshItem){ __VA_ARGS__ }, label, about)
static int items(AshItem *out, int cap) {
    static const struct { const char *name; int rgb; } C[] = { { "White", 0xffffff }, { "Warm", 0xff9a3c }, { "Red", 0xff0000 }, { "Orange", 0xff5000 }, { "Green", 0x00ff00 }, { "Cyan", 0x00ffff }, { "Blue", 0x0000ff }, { "Purple", 0x9000ff } };
    List l = { out, 0, cap }; char t[192];
    EnterCriticalSection(&W.cs); Style f = style; int st = status, k = sticks, c = color, b = bright, o = on, ch = chosen; LeaveCriticalSection(&W.cs);
    if (st == READY) snprintf(t, sizeof t, tr("%d sticks, through OpenRGB"), k);
    else snprintf(t, sizeof t, "%s", tr(st == NO_RAM ? "OpenRGB lists no RAM. It may need its PawnIO driver and administrator rights." : "Start OpenRGB and turn on its SDK server. This page connects by itself."));
    ADD(tr("RAM lights"), t, .kind = ASH_LINE, .icon = ASH_ICON_LIGHT);
    if (st != READY) { ADD(tr(st == NO_RAM ? "No RAM found" : "OpenRGB is not running"), "", .kind = ASH_PILL, .value = st == NO_RAM ? ASH_WARN : ASH_QUIET); return l.n; }
    ADD(tr("RAM lights"), "", .kind = ASH_SWITCH, .id = I_ON, .value = o, .flags = ASH_TRAY_HEAD | ASH_SCENE);
    ADD(tr("Brightness"), "", .kind = ASH_SLIDER, .id = I_BRIGHT, .icon = ASH_ICON_LIGHT, .value = b, .flags = ASH_SCENE | (o ? 0 : ASH_FADED));
    ADD(tr("Effect"), "", .kind = ASH_LINE, .icon = ASH_ICON_COLOR);
    ADD(tr("Effect"), "", .kind = ASH_SELECT, .id = I_EFFECT, .value = f.effect, .flags = ASH_SCENE);
    for (int i = 0; i < (int)_countof(effects); i++) ADD(tr(effects[i]), "", .kind = ASH_OPTION, .value = i);
    if (f.effect) {
        ADD(tr("Palette"), "", .kind = ASH_LINE, .icon = ASH_ICON_COLOR);
        ADD(tr("Palette"), "", .kind = ASH_SELECT, .id = I_PALETTE, .value = f.palette, .flags = ASH_SCENE);
        for (int i = 0; i < (int)_countof(palettes); i++) ADD(tr(palettes[i].name), "", .kind = ASH_OPTION, .value = i);
        ADD(tr("Speed"), "", .kind = ASH_SLIDER, .id = I_SPEED, .icon = ASH_ICON_SYNC, .value = f.speed, .flags = ASH_SCENE);
        if (f.effect <= 2) ADD(tr("Reverse"), "", .kind = ASH_SWITCH, .id = I_REVERSE, .value = f.reverse, .flags = ASH_SCENE);
    } else {
        ADD(tr("Colour"), "", .kind = ASH_LINE, .icon = ASH_ICON_COLOR);
        for (size_t i = 0; i < _countof(C); i++) ADD(tr(C[i].name), "", .kind = ASH_COLOR, .id = I_COLOR, .value = C[i].rgb, .flags = ASH_TRAY | ASH_SCENE | (o && ch && c == C[i].rgb ? ASH_MAIN : 0));
    }
    ADD(tr("Reset"), tr("Reset RAM lights to their default effect."), .kind = ASH_LINE, .icon = ASH_ICON_SYNC);
    ADD(tr("Reset"), "", .kind = ASH_BUTTON, .id = I_RESTORE, .value = 1, .flags = ASH_TRAY);
    return l.n;
}
static void set(int32_t id, int32_t v) {
    EnterCriticalSection(&W.cs);
    if ((id == I_EFFECT && (unsigned)v < _countof(effects)) ||
        (id == I_PALETTE && (unsigned)v < _countof(palettes)) ||
        (id == I_SPEED && (unsigned)v <= 100) || id == I_REVERSE) {
        if (id == I_EFFECT) style.effect = v;
        if (id == I_PALETTE) style.palette = v;
        if (id == I_SPEED) style.speed = v;
        if (id == I_REVERSE) style.reverse = v != 0;
        want_restore = 0; chosen = dirty = unsaved = 1;
    }
    else if (id == I_COLOR) { style.effect = 0; color = v & 0xffffff; on = 1; want_restore = 0; chosen = dirty = unsaved = 1; }
    else if (id == I_BRIGHT) { bright = v < 0 ? 0 : v > 100 ? 100 : v; want_restore = 0; chosen = dirty = unsaved = 1; }
    else if (id == I_ON) { on = v != 0; want_restore = 0; chosen = dirty = unsaved = 1; }
    else if (id == I_RESTORE) { style = (Style){ .speed = 50 }; chosen = 0; dirty = 0; on = 1; want_restore = 1; unsaved = 1; }
    save_at = GetTickCount64() + 400;
    LeaveCriticalSection(&W.cs); SetEvent(W.wake);
}

__declspec(dllexport) const AshPlugin *ash_plugin(uint32_t host_abi) {
    static const AshPlugin me = { ASH_PLUGIN_ABI, "ramlights", "RAM lights", ASH_ICON_LIGHT, start, stop, items, set, NULL, event };
    return host_abi == ASH_PLUGIN_ABI ? &me : NULL;
}
