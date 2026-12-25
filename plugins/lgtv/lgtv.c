// AshlarDisplay plugin for LG webOS TVs: SSDP discovery, pairing and control over the TV's TLS
// websocket, Wake-on-LAN. Two threads talk to the TV; the plugin calls only touch the state below.
#include <winsock2.h>
#include <windows.h>
#include "ash_plugin.h"
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tv_manifest.h"
#include "tv_text.h"

// Item numbers.
enum { T_VOL = 1, T_MUTE, T_SCREEN, T_INPUT, T_POWER, T_PAIR, T_FIND, T_FORGET, T_ADDRESS, T_FOLLOW, T_SOUND, T_APP, T_KEY };
enum { TV_NONE, TV_OFFLINE, TV_CONNECTING, TV_APPROVE, TV_READY, TV_REFUSED, TV_CERT, TV_SEARCHING };

static const AshHost *host; static volatile LONG quit; static HANDLE threads[2];
static struct { CRITICAL_SECTION cs; HANDLE wake; } W; // state below, under W.cs
static CRITICAL_SECTION tx;                         // serialises websocket sends
static HANDLE cmd;                                  // wakes the command thread
static HINTERNET ws;                                // live socket, under tx
static wchar_t ip[48], key[128], pin[65], mac[18];
static int status = TV_NONE, want_pair, want_find, follow;
static char problem[160];                           // the TV's last error, shown on the TV page
static int vol = -1, mute, screen = 1, backlight = -1;
static struct { int vol, mute, screen, input, power, sound, app; } P = { -1, -1, -1, -1, -1, -1, -1 };
static char model[32], mode[32], front[96], sound[32], pad_path[256]; // model, picture mode, app in front, sound output, remote socket
static struct { int port, live; char name[40]; } In[6]; static int in_n;
#define MAX_APPS 30
static struct { char id[96], name[56]; } App[MAX_APPS]; static int app_n;
static int keys[16], key_n, wide, no_pad;           // remote buttons waiting; paired with the wider permissions; TV refuses remote buttons
static const struct { const char *id, *name; } SOUND[] = { { "tv_speaker", "TV speakers" }, { "external_arc", "HDMI ARC" }, { "external_optical", "Optical" }, { "headphone", "Headphones or line out" }, { "bt_soundbar", "Bluetooth" } };
static const struct { const char *id, *name; } KEY[] = { { "UP", "Up" }, { "DOWN", "Down" }, { "LEFT", "Left" }, { "RIGHT", "Right" }, { "ENTER", "OK" }, { "HOME", "Home" }, { "BACK", "Back" }, { "MENU", "Settings" }, { "PLAY", "Play" }, { "PAUSE", "Pause" }, { "REWIND", "Rewind" }, { "FASTFORWARD", "Forward" } };
// Offered until the TV lists its own; one that is not installed gives an error from the TV.
static const struct { const char *id, *name; } KNOWN[] = { { "youtube.leanback.v4", "YouTube" }, { "netflix", "Netflix" }, { "amazon", "Prime Video" }, { "com.disney.disneyplus-prod", "Disney+" }, { "com.apple.appletv", "Apple TV" }, { "spotify-beehive", "Spotify" }, { "com.webos.app.browser", "Web browser" } };

static void cfg_text(const wchar_t *k, wchar_t *out, DWORD cap) { host->get(host->ctx, k, out, cap); }
static void cfg_set_text(const wchar_t *k, const wchar_t *v) { host->set(host->ctx, k, v); }

// ---- helpers -------------------------------------------------------------------------------
static void hex(const BYTE *b, DWORD n, wchar_t *out) { for (DWORD i = 0; i < n; i++) swprintf_s(out + i * 2, 3, L"%02x", b[i]); }

// The pairing key is stored encrypted for this Windows user.
static void save_key(const wchar_t *k) {
    DATA_BLOB in = { (DWORD)((wcslen(k) + 1) * 2), (BYTE *)k }, out = {0};
    if (!k[0]) { cfg_set_text(L"key", L""); return; }
    if (!CryptProtectData(&in, L"AshlarDisplay", NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return;
    wchar_t *h = calloc(out.cbData * 2 + 1, sizeof *h);
    if (h) { hex(out.pbData, out.cbData, h); cfg_set_text(L"key", h); free(h); }
    LocalFree(out.pbData);
}
static void load_key(wchar_t *out, size_t cap) {
    static wchar_t h[2048]; static BYTE raw[1024]; DWORD n = 0; unsigned b;
    out[0] = 0; cfg_text(L"key", h, 2048);
    while (n < sizeof raw && h[n * 2] && h[n * 2 + 1] && swscanf_s(h + n * 2, L"%2x", &b) == 1) raw[n++] = (BYTE)b;
    DATA_BLOB in = { n, raw }, dec = {0};
    if (!n || !CryptUnprotectData(&in, NULL, NULL, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &dec)) return;
    if (dec.cbData >= 2 && dec.cbData % 2 == 0 && dec.cbData / 2 <= cap) { memcpy(out, dec.pbData, dec.cbData); out[dec.cbData / 2 - 1] = 0; }
    SecureZeroMemory(dec.pbData, dec.cbData); LocalFree(dec.pbData);
}

static const char *after(const char *s, const char *name) {
    char pat[48]; snprintf(pat, sizeof pat, "\"%s\"", name);
    for (const char *p = strstr(s, pat); p; p = strstr(p + 1, pat)) { // skip values that look like the name
        const char *v = p + strlen(pat); while (*v == ' ') v++;
        if (*v++ != ':') continue;
        while (*v == ' ') v++;
        return v;
    }
    return NULL;
}
static int jint(const char *s, const char *name, int def) {
    const char *p = after(s, name); if (!p) return def;
    if (*p == '"') p++;
    if (!strncmp(p, "true", 4)) return 1;
    if (!strncmp(p, "false", 5)) return 0;
    return *p == '-' || (*p >= '0' && *p <= '9') ? atoi(p) : def;
}
static int jstr(const char *s, const char *name, char *out, size_t cap) {
    const char *p = after(s, name); size_t n = 0;
    if (!p || *p++ != '"') return 0;
    while (*p && *p != '"' && n + 4 < cap) {
        if (*p != '\\') { out[n++] = *p++; continue; }
        p++; if (!*p) break;
        if (*p != 'u') { out[n++] = *p == 'n' || *p == 't' ? ' ' : *p; p++; continue; }
        unsigned u = 0; int k = 0; if (sscanf_s(p + 1, "%4x%n", &u, &k) != 1 || k != 4) break;
        p += 5; if (u < 0x80) out[n++] = (char)u; else if (u < 0x800) { out[n++] = (char)(0xc0 | u >> 6); out[n++] = (char)(0x80 | (u & 63)); } else { out[n++] = (char)(0xe0 | u >> 12); out[n++] = (char)(0x80 | (u >> 6 & 63)); out[n++] = (char)(0x80 | (u & 63)); }
    }
    while (*p && *p != '"') p += *p == '\\' && p[1] ? 2 : 1; // the rest of one that did not fit
    out[n] = 0; return *p == '"';
}

static int private_ip(const wchar_t *s, IN_ADDR *out) {
    IN_ADDR a; if (InetPtonW(AF_INET, s, &a) != 1) return 0;
    BYTE b1 = a.S_un.S_un_b.s_b1, b2 = a.S_un.S_un_b.s_b2;
    if (out) *out = a;
    return b1 == 10 || (b1 == 172 && b2 >= 16 && b2 < 32) || (b1 == 192 && b2 == 168);
}

static int send_text(const char *s) {
    EnterCriticalSection(&tx);
    int ok = ws && WinHttpWebSocketSend(ws, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (void *)s, (DWORD)strlen(s)) == NO_ERROR;
    LeaveCriticalSection(&tx); return ok;
}
static int request(const char *type, const char *id, const char *uri, const char *payload) {
    char b[1024];
    int n = snprintf(b, sizeof b, "{\"type\":\"%s\",\"id\":\"%s\",\"uri\":\"ssap://%s\",\"payload\":%s}", type, id, uri, payload);
    return n > 0 && n < (int)sizeof b && send_text(b);
}

// ---- discovery and wake --------------------------------------------------------------------
static int discover(wchar_t *found) {
    static const char q[] = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: urn:lge-com:service:webos-second-screen:1\r\n\r\n";
    ULONG sz = 32768; IP_ADAPTER_ADDRESSES *aa = malloc(sz); SOCKET s[16]; int n = 0, hit = 0;
    if (aa && GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, aa, &sz) == NO_ERROR)
        for (IP_ADAPTER_ADDRESSES *a = aa; a; a = a->Next) {
            if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
            for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u && n < 16; u = u->Next) {
                SOCKADDR_IN me = *(SOCKADDR_IN *)u->Address.lpSockaddr, to = { .sin_family = AF_INET, .sin_port = htons(1900) };
                me.sin_port = 0; InetPtonW(AF_INET, L"239.255.255.250", &to.sin_addr);
                SOCKET k = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (k == INVALID_SOCKET) continue;
                setsockopt(k, IPPROTO_IP, IP_MULTICAST_IF, (char *)&me.sin_addr, sizeof me.sin_addr);
                if (bind(k, (SOCKADDR *)&me, sizeof me) || sendto(k, q, sizeof q - 1, 0, (SOCKADDR *)&to, sizeof to) < 0) { closesocket(k); continue; }
                s[n++] = k;
            }
        }
    free(aa);
    ULONGLONG end = GetTickCount64() + 3000;
    while (n && !hit && GetTickCount64() < end) {
        fd_set r; FD_ZERO(&r); for (int i = 0; i < n; i++) FD_SET(s[i], &r);
        struct timeval tv = { 0, 300000 };
        if (select(0, &r, NULL, NULL, &tv) <= 0) continue;
        for (int i = 0; i < n && !hit; i++) if (FD_ISSET(s[i], &r)) {
            char b[2048]; SOCKADDR_IN f; int fl = sizeof f, got = recvfrom(s[i], b, sizeof b - 1, 0, (SOCKADDR *)&f, &fl);
            if (got <= 0) continue;
            b[got] = 0;
            if (strstr(b, "webos-second-screen")) { InetNtopW(AF_INET, &f.sin_addr, found, 48); hit = private_ip(found, NULL); }
        }
    }
    for (int i = 0; i < n; i++) closesocket(s[i]);
    return hit;
}

static void learn_mac(const wchar_t *addr) {
    IN_ADDR a; BYTE m[8]; ULONG n = 6; wchar_t t[18];
    if (!private_ip(addr, &a) || SendARP(a.S_un.S_addr, 0, m, &n) != NO_ERROR || n != 6) return;
    swprintf_s(t, 18, L"%02X-%02X-%02X-%02X-%02X-%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
    EnterCriticalSection(&W.cs); wcscpy_s(mac, 18, t); LeaveCriticalSection(&W.cs);
    cfg_set_text(L"mac", t);
}

static void wake(void) {
    wchar_t addr[48], m[18]; unsigned v[6]; BYTE pkt[102]; IN_ADDR a; int yes = 1;
    EnterCriticalSection(&W.cs); wcscpy_s(addr, 48, ip); wcscpy_s(m, 18, mac); LeaveCriticalSection(&W.cs);
    if (!private_ip(addr, &a) || swscanf_s(m, L"%x-%x-%x-%x-%x-%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 6) return;
    memset(pkt, 0xff, 6); for (int i = 0; i < 96; i++) pkt[6 + i] = (BYTE)v[i % 6];
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP); if (s == INVALID_SOCKET) return;
    setsockopt(s, SOL_SOCKET, SO_BROADCAST, (char *)&yes, sizeof yes);
    // Leave through the adapter that reaches the TV, not whichever VPN or VM adapter comes first.
    SOCKADDR_IN to = { .sin_family = AF_INET, .sin_port = htons(9), .sin_addr = a }, me; int ml = sizeof me;
    SOCKET probe = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (probe != INVALID_SOCKET) {
        if (!connect(probe, (SOCKADDR *)&to, sizeof to) && !getsockname(probe, (SOCKADDR *)&me, &ml)) { me.sin_port = 0; bind(s, (SOCKADDR *)&me, sizeof me); }
        closesocket(probe);
    }
    SOCKADDR_IN lan = to; lan.sin_addr.S_un.S_un_b.s_b4 = 255;
    SOCKADDR_IN all = to; all.sin_addr.S_un.S_addr = INADDR_BROADCAST;
    for (int i = 0; i < 3; i++) {
        sendto(s, (char *)pkt, sizeof pkt, 0, (SOCKADDR *)&lan, sizeof lan);
        sendto(s, (char *)pkt, sizeof pkt, 0, (SOCKADDR *)&all, sizeof all);
        Sleep(150);
    }
    closesocket(s);
}

// ---- connection ----------------------------------------------------------------------------
static void set_status(int v) { EnterCriticalSection(&W.cs); status = v; LeaveCriticalSection(&W.cs); }

static int pic_tries, asked_more;
static void watch_picture(void) { request("subscribe", "pic", "settings/getSystemSettings", "{\"category\":\"picture\",\"keys\":[\"backlight\",\"pictureMode\"]}"); }

// Copies the next {...} of a list, or returns NULL at its end.
static const char *next_object(const char *p, char *out, size_t cap) {
    int depth = 0, quoted = 0; size_t n = 0;
    for (; *p && (depth || *p != ']'); p++) {
        if (!depth && *p != '{') continue;
        if (n + 1 < cap) out[n++] = *p;
        if (quoted) { if (*p == '\\' && p[1]) { p++; if (n + 1 < cap) out[n++] = *p; } else if (*p == '"') quoted = 0; continue; }
        if (*p == '"') quoted = 1; else if (*p == '{') depth++; else if (*p == '}' && !--depth) { out[n] = 0; return p + 1; }
    }
    return NULL;
}
static void read_inputs(const char *m) {            // W.cs held
    static char o[8192]; char id[24]; const char *p = after(m, "devices"); in_n = 0;
    while (p && in_n < 6 && (p = next_object(p, o, sizeof o))) {
        if (!jstr(o, "id", id, sizeof id) || strncmp(id, "HDMI_", 5)) continue;
        In[in_n].port = atoi(id + 5); In[in_n].live = jint(o, "connected", 0); In[in_n].name[0] = 0; jstr(o, "label", In[in_n].name, sizeof In[0].name); in_n++;
    }
}
static int by_name(const void *a, const void *b) { return _stricmp((const char *)a + sizeof App[0].id, (const char *)b + sizeof App[0].id); }
static void read_apps(const char *m) {              // W.cs held
    static char o[8192]; const char *p = after(m, "launchPoints"); app_n = 0;
    while (p && app_n < MAX_APPS && (p = next_object(p, o, sizeof o)))
        if (jstr(o, "id", App[app_n].id, sizeof App[0].id) && jstr(o, "title", App[app_n].name, sizeof App[0].name) && !strstr(App[app_n].id, "com.webos.app.hdmi")) app_n++;
    qsort(App, (size_t)app_n, sizeof App[0], by_name);
}

static void on_message(const char *m) {
    char id[32] = "", type[24] = "", t[128];
    jstr(m, "id", id, sizeof id); jstr(m, "type", type, sizeof type);
    if (!strcmp(type, "error") && id[0] == '?') {    // asked only to see whether the TV allows it
        if (!strcmp(id, "?pad")) { EnterCriticalSection(&W.cs); no_pad = 1; LeaveCriticalSection(&W.cs); }
        return;
    }
    if (!strcmp(type, "error") && strcmp(id, "pic")) {
        char e[160] = ""; jstr(m, "error", e, sizeof e);
        EnterCriticalSection(&W.cs); strcpy_s(problem, sizeof problem, e); LeaveCriticalSection(&W.cs);
    }
    if (!strcmp(type, "registered")) {
        if (jstr(m, "client-key", t, sizeof t)) {
            wchar_t k[128]; MultiByteToWideChar(CP_UTF8, 0, t, -1, k, 128);
            EnterCriticalSection(&W.cs); int fresh = wcscmp(k, key) != 0; wcscpy_s(key, 128, k); LeaveCriticalSection(&W.cs);
            if (fresh) { save_key(k); wide = asked_more; cfg_set_text(L"wide", wide ? L"1" : L"0"); }
        }
        set_status(TV_READY);
        request("subscribe", "vol", "audio/getVolume", "{}");
        request("subscribe", "power", "com.webos.service.tvpower/power/getPowerState", "{}");
        pic_tries = 0; watch_picture();
        request("subscribe", "?front", "com.webos.applicationManager/getForegroundAppInfo", "{}");
        request("subscribe", "?inputs", "tv/getExternalInputList", "{}");
        request("request", "?sys", "system/getSystemInfo", "{}");
        request("request", "?apps", "com.webos.applicationManager/listLaunchPoints", "{}");
        request("request", "?pad", "com.webos.service.networkinput/getPointerInputSocket", "{}");
        return;
    }
    if (!strcmp(id, "register_0") && !strcmp(type, "error")) { set_status(TV_REFUSED); return; }
    if (!strcmp(id, "pic") && !strcmp(type, "error") && pic_tries < 3) { // right after pairing the settings service is not ready yet
        pic_tries++; Sleep(1500); watch_picture(); return;
    }
    EnterCriticalSection(&W.cs);
    if (!strcmp(id, "vol")) {
        if (P.vol < 0) vol = jint(m, "volume", vol);
        mute = jint(m, "muteStatus", jint(m, "muted", mute)); if (P.sound < 0) jstr(m, "soundOutput", sound, sizeof sound);
    } else if (!strcmp(id, "pic")) {
        backlight = jint(m, "backlight", backlight); jstr(m, "pictureMode", mode, sizeof mode);
    } else if (!strcmp(id, "?front")) { front[0] = 0; jstr(m, "appId", front, sizeof front);
    } else if (!strcmp(id, "?inputs")) { if (after(m, "devices")) read_inputs(m);
    } else if (!strcmp(id, "?sys")) { jstr(m, "modelName", model, sizeof model);
    } else if (!strcmp(id, "?apps")) { read_apps(m);
    } else if (!strcmp(id, "?pad")) {               // only the path: the address is the one already trusted
        char u[256]; const char *h; if (jstr(m, "socketPath", u, sizeof u) && !strncmp(u, "wss://", 6) && (h = strchr(u + 6, '/'))) strcpy_s(pad_path, sizeof pad_path, h);
    } else if (!strcmp(id, "power") && jstr(m, "state", t, sizeof t)) {
        screen = strcmp(t, "Screen Off") != 0;
    }
    LeaveCriticalSection(&W.cs);
}

typedef struct { HINTERNET s, c, r, sock; int result; } Link;
static void hang_up(Link *l) { HINTERNET *h[] = { &l->sock, &l->r, &l->c, &l->s }; for (int i = 0; i < 4; i++) if (*h[i]) { WinHttpCloseHandle(*h[i]); *h[i] = NULL; } }
static void dial(Link *l, const wchar_t *addr, const wchar_t *path, int pairing) {
    *l = (Link){ .result = TV_OFFLINE };
    DWORD flags = SECURITY_FLAG_IGNORE_UNKNOWN_CA | SECURITY_FLAG_IGNORE_CERT_CN_INVALID | SECURITY_FLAG_IGNORE_CERT_DATE_INVALID | SECURITY_FLAG_IGNORE_CERT_WRONG_USAGE;
    l->s = WinHttpOpen(L"AshlarDisplay", WINHTTP_ACCESS_TYPE_NO_PROXY, NULL, NULL, 0);
    if (l->s) { WinHttpSetTimeouts(l->s, 3000, 3000, 5000, 8000); l->c = WinHttpConnect(l->s, addr, 3001, 0); }
    HINTERNET r = l->r = l->c ? WinHttpOpenRequest(l->c, L"GET", path, NULL, NULL, NULL, WINHTTP_FLAG_SECURE) : NULL;
    if (!r || !WinHttpSetOption(r, WINHTTP_OPTION_SECURITY_FLAGS, &flags, sizeof flags) || !WinHttpSetOption(r, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0)
        || !WinHttpSendRequest(r, NULL, 0, NULL, 0, 0, 0) || !WinHttpReceiveResponse(r, NULL)) return;
    // TVs use a self-signed certificate, so trust the one seen while pairing and no other.
    PCCERT_CONTEXT cert = NULL; DWORD n = sizeof cert; wchar_t seen[65] = L"", known[65];
    if (WinHttpQueryOption(r, WINHTTP_OPTION_SERVER_CERT_CONTEXT, &cert, &n) && cert) {
        BYTE h[32]; DWORD hl = sizeof h;
        if (CryptHashCertificate2(L"SHA256", 0, NULL, cert->pbCertEncoded, cert->cbCertEncoded, h, &hl) && hl == 32) hex(h, 32, seen);
        CertFreeCertificateContext(cert);
    }
    EnterCriticalSection(&W.cs);
    if (pairing && seen[0]) wcscpy_s(pin, 65, seen);
    wcscpy_s(known, 65, pin);
    LeaveCriticalSection(&W.cs);
    if (!seen[0] || wcscmp(seen, known)) { l->result = TV_CERT; return; }
    if (pairing) cfg_set_text(L"pin", seen);
    l->sock = WinHttpWebSocketCompleteUpgrade(r, 0);
}

static void session(const wchar_t *addr, int pairing) {
    Link l; dial(&l, addr, L"/", pairing); HINTERNET sock = l.sock; int result = l.result;
    if (sock) {
        DWORD forever = 0; WinHttpSetOption(sock, WINHTTP_OPTION_RECEIVE_TIMEOUT, &forever, sizeof forever);
        EnterCriticalSection(&tx); ws = sock; l.sock = NULL; LeaveCriticalSection(&tx); // whoever clears `ws` closes it
        char k[256] = ""; size_t cap = sizeof TV_MANIFEST_2 + 512; int more = pairing || wide; char *reg = malloc(cap);
        if (!pairing) { EnterCriticalSection(&W.cs); WideCharToMultiByte(CP_UTF8, 0, key, -1, k, sizeof k, NULL, NULL); LeaveCriticalSection(&W.cs); }
        if (reg) {
            snprintf(reg, cap, "{\"type\":\"register\",\"id\":\"register_0\",\"payload\":{\"forcePairing\":false,\"pairingType\":\"PROMPT\"%s%s%s,\"manifest\":%s}}",
                k[0] ? ",\"client-key\":\"" : "", k, k[0] ? "\"" : "", more ? TV_MANIFEST_2 : TV_MANIFEST);
            asked_more = more;
            set_status(pairing ? TV_APPROVE : TV_CONNECTING);
            send_text(reg); SecureZeroMemory(reg, cap); free(reg);
        }
        learn_mac(addr);
        size_t len = 0, size = 65536; char *buf = malloc(size);
        while (buf && !quit) {
            DWORD got = 0; WINHTTP_WEB_SOCKET_BUFFER_TYPE bt;
            if (WinHttpWebSocketReceive(sock, buf + len, (DWORD)(size - len - 1), &got, &bt) != NO_ERROR || bt == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) break;
            len += got;
            if (bt == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE) { if (len + 1 >= size) break; continue; }
            buf[len] = 0; on_message(buf); len = 0;
        }
        free(buf);
        EnterCriticalSection(&tx); if (ws) { WinHttpCloseHandle(ws); ws = NULL; } LeaveCriticalSection(&tx);
        EnterCriticalSection(&W.cs); if (status == TV_REFUSED) result = pairing && key[0] ? TV_OFFLINE : TV_REFUSED; LeaveCriticalSection(&W.cs); // an older pairing still counts
    }
    hang_up(&l);
    EnterCriticalSection(&W.cs);
    status = result; vol = -1; backlight = -1; pad_path[0] = front[0] = mode[0] = 0; in_n = app_n = no_pad = 0;
    LeaveCriticalSection(&W.cs);
}

static DWORD WINAPI run(void *arg) {
    (void)arg;
    while (!quit) {
        wchar_t addr[48]; int pair, look, paired, st;
        EnterCriticalSection(&W.cs);
        wcscpy_s(addr, 48, ip); pair = want_pair; look = want_find; want_pair = want_find = 0; paired = key[0] != 0; st = status;
        LeaveCriticalSection(&W.cs);
        if (look) {
            wchar_t f[48] = L""; set_status(TV_SEARCHING);
            if (discover(f)) { EnterCriticalSection(&W.cs); wcscpy_s(ip, 48, f); LeaveCriticalSection(&W.cs); cfg_set_text(L"ip", f); learn_mac(f); }
            EnterCriticalSection(&W.cs); status = ip[0] ? TV_OFFLINE : TV_NONE; LeaveCriticalSection(&W.cs);
            continue;
        }
        // Reconnect by itself only to a TV that already approved this PC; pairing needs a click.
        if (addr[0] && (pair || (paired && st != TV_REFUSED && st != TV_CERT))) { set_status(TV_CONNECTING); session(addr, pair); }
        WaitForSingleObject(W.wake, 8000);
    }
    return 0;
}

static void drop(void) { EnterCriticalSection(&tx); if (ws) { WinHttpCloseHandle(ws); ws = NULL; } LeaveCriticalSection(&tx); }

// Remote buttons go over a second socket, opened with the first one pressed. Command thread only.
static Link pad;
static void press(int k) {
    char b[64]; wchar_t addr[48], path[256]; int n = snprintf(b, sizeof b, "type:button\nname:%s\n\n", KEY[k].id);
    for (int i = 0; i < 2; i++) {
        if (!pad.sock) {
            EnterCriticalSection(&W.cs); wcscpy_s(addr, 48, ip); int ok = MultiByteToWideChar(CP_UTF8, 0, pad_path, -1, path, 256) > 1; LeaveCriticalSection(&W.cs);
            if (!ok) return;
            dial(&pad, addr, path, 0); if (!pad.sock) { hang_up(&pad); return; }
        }
        if (WinHttpWebSocketSend(pad.sock, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, b, (DWORD)n) == NO_ERROR) return;
        hang_up(&pad);                              // it had gone stale: once more
    }
}
static DWORD WINAPI run_cmd(void *arg) {
    (void)arg;
    while (!quit) {
        WaitForSingleObject(cmd, INFINITE);
        for (;;) {
            char p[96];
            EnterCriticalSection(&W.cs);
            typeof(P) q = P; P = (typeof(P)){ -1, -1, -1, -1, -1, -1, -1 };
            int k[16], kn = key_n; memcpy(k, keys, sizeof k); key_n = 0; char open[96] = "";
            if (q.app >= 0) { if (app_n) { if (q.app < app_n) strcpy_s(open, 96, App[q.app].id); } else if (q.app < (int)_countof(KNOWN)) strcpy_s(open, 96, KNOWN[q.app].id); }
            LeaveCriticalSection(&W.cs);
            if (q.vol < 0 && q.mute < 0 && q.screen < 0 && q.input < 0 && q.power < 0 && q.sound < 0 && q.app < 0 && !kn) break;
            for (int i = 0; i < kn; i++) press(k[i]);
            if (q.sound >= 0) { snprintf(p, sizeof p, "{\"output\":\"%s\"}", SOUND[q.sound].id); request("request", "set", "audio/changeSoundOutput", p); }
            if (open[0] && !strpbrk(open, "\"\\")) { char o[128]; snprintf(o, sizeof o, "{\"id\":\"%s\"}", open); request("request", "set", "system.launcher/launch", o); }
            if (q.vol >= 0) { snprintf(p, sizeof p, "{\"volume\":%d}", q.vol); request("request", "set", "audio/setVolume", p); }
            if (q.mute >= 0) request("request", "set", "audio/setMute", q.mute ? "{\"mute\":true}" : "{\"mute\":false}");
            if (q.screen >= 0) request("request", "set", q.screen ? "com.webos.service.tvpower/power/turnOnScreen" : "com.webos.service.tvpower/power/turnOffScreen", "{\"standbyMode\":\"active\"}");
            if (q.input >= 1 && q.input <= 4) { snprintf(p, sizeof p, "{\"id\":\"com.webos.app.hdmi%d\"}", q.input); request("request", "set", "system.launcher/launch", p); }
            if (q.power == 0) request("request", "set", "system/turnOff", "{}");
            if (q.power == 1) { wake(); SetEvent(W.wake); }
            Sleep(60);     // a dragged slider sends its latest value, not each step
        }
    }
    hang_up(&pad); return 0;
}

// ---- the plugin's calls ----------------------------------------------------------------------
static int start(const AshHost *h) {
    WSADATA wd; host = h; if (WSAStartup(MAKEWORD(2, 2), &wd)) return 0;
    InitializeCriticalSection(&W.cs); InitializeCriticalSection(&tx);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL); cmd = CreateEventW(NULL, FALSE, FALSE, NULL);
    wchar_t f[8]; cfg_text(L"follow", f, 8); follow = f[0] == L'1'; cfg_text(L"wide", f, 8); wide = f[0] == L'1';
    cfg_text(L"ip", ip, 48); cfg_text(L"pin", pin, 65); cfg_text(L"mac", mac, 18); load_key(key, 128);
    if (!private_ip(ip, NULL)) ip[0] = 0;
    status = ip[0] ? TV_OFFLINE : TV_NONE; want_find = !ip[0];
    threads[0] = CreateThread(NULL, 0, run, NULL, 0, NULL); threads[1] = CreateThread(NULL, 0, run_cmd, NULL, 0, NULL);
    return threads[0] && threads[1];
}
static int stop(uint32_t wait_ms) {                 // a connection attempt in progress can take some seconds to end
    ULONGLONG end = GetTickCount64() + wait_ms; int done;
    InterlockedExchange(&quit, 1);
    do { drop(); SetEvent(W.wake); SetEvent(cmd); done = WaitForMultipleObjects(2, threads, TRUE, wait_ms < 250 ? wait_ms : 250) != WAIT_TIMEOUT; } while (!done && GetTickCount64() < end);
    if (!done) return 0;
    for (int i = 0; i < 2; i++) CloseHandle(threads[i]);
    CloseHandle(W.wake); CloseHandle(cmd); DeleteCriticalSection(&W.cs); DeleteCriticalSection(&tx); SecureZeroMemory(key, sizeof key); WSACleanup();
    return 1;
}

typedef struct { AshItem *at; int n, cap; } List;
static const char *tr(const char *en) {             // text without an entry, such as an app's name, stays as it is
    int l = host && host->language ? host->language(host->ctx) : 0;
    if (l == 1 || l == 2) for (size_t i = 0; i < _countof(TV_TEXT); i++) if (!strcmp(en, TV_TEXT[i][0])) return TV_TEXT[i][l];
    return en;
}
static void whole(char *out, size_t cap, const char *s) { // never ends inside a character
    size_t n = strlen(s); if (n >= cap) for (n = cap - 1; n && ((unsigned char)s[n] & 0xc0) == 0x80; n--) { }
    memcpy(out, s, n); out[n] = 0;
}
static void words(const char *s, char *out, size_t cap) { // "hdrStandard" as "HDR Standard"
    size_t n = 0; if (!strncmp(s, "hdr", 3)) { n = (size_t)snprintf(out, cap, "HDR"); s += 3; }
    for (; *s && n + 2 < cap; s++) { if (n && *s >= 'A' && *s <= 'Z') out[n++] = ' '; out[n] = n || *s < 'a' || *s > 'z' ? *s : (char)(*s - 32); n++; }
    out[n] = 0;
}
static void add(List *l, AshItem item, const char *label, const char *about) {
    if (l->n == l->cap) return;
    whole(item.label, sizeof item.label, tr(label)); whole(item.about, sizeof item.about, tr(about)); l->at[l->n++] = item;
}
#define ADD(label, about, ...) add(&l, (AshItem){ __VA_ARGS__ }, label, about)
static int items(AshItem *out, int cap) {
    static const struct { const char *text; int tone; } ST[] = { { "No TV found", ASH_QUIET }, { "Off or unreachable", ASH_QUIET }, { "Connecting", ASH_QUIET }, { "Accept the request on the TV", ASH_WARN },
        { "Connected", ASH_GOOD }, { "The TV refused the request", ASH_BAD }, { "Different TV at this address: pair again", ASH_BAD }, { "Searching", ASH_QUIET } };
    List l = { out, 0, cap }; char t[192] = "", addr[64] = "";
    EnterCriticalSection(&W.cs);
    int ready = status == TV_READY, paired = key[0] != 0, known = mac[0] != 0, lost = status == TV_OFFLINE && !paired;
    char name[48] = "LG TV"; if (model[0]) snprintf(name, sizeof name, "LG %s", model);
    if (ready && mode[0]) { char w[40], m[64]; words(mode, w, sizeof w); int hdr = !strncmp(w, "HDR ", 4); snprintf(m, sizeof m, "%s%s", hdr ? "HDR " : "", tr(w + hdr * 4)); snprintf(t, sizeof t, tr(backlight >= 0 ? "%s picture, OLED light %d" : "%s picture"), m, backlight); }
    ADD(name, t, .kind = ASH_LINE, .icon = ASH_ICON_TV);
    ADD(lost ? "Not paired" : ST[status].text, "", .kind = ASH_PILL, .value = lost ? ASH_WARN : ST[status].tone);
    if (ready || (paired && known)) ADD("TV power", "", .kind = ASH_SWITCH, .id = T_POWER, .value = ready, .flags = ASH_TRAY_HEAD | ASH_SCENE);
    if (problem[0]) { snprintf(t, 64, tr("The TV said: %s"), problem); ADD(t, "", .kind = ASH_NOTE); }
    if (ready) {
        int now = -1;
        if (vol >= 0) ADD(mute ? "Volume (muted)" : "Volume", "", .kind = ASH_SLIDER, .id = T_VOL, .icon = mute ? ASH_ICON_MUTED : ASH_ICON_SPEAKER, .value = vol, .flags = ASH_TRAY | ASH_SCENE | (mute ? ASH_FADED : 0), .partner = T_MUTE);
        ADD("Sound comes out of", "", .kind = ASH_LINE, .icon = ASH_ICON_SPEAKER);
        for (int i = 0; i < (int)_countof(SOUND); i++) if (!strcmp(SOUND[i].id, sound)) now = i;
        ADD("Another output", "", .kind = ASH_SELECT, .id = T_SOUND, .value = now, .flags = ASH_SCENE);
        for (int i = 0; i < (int)_countof(SOUND); i++) ADD(SOUND[i].name, "", .kind = ASH_OPTION, .value = i);
        ADD("Input", "", .kind = ASH_LINE, .icon = ASH_ICON_LINK);
        now = 0; sscanf_s(front, "com.webos.app.hdmi%d", &now);
        ADD("Showing an app", "", .kind = ASH_SELECT, .id = T_INPUT, .value = now ? now : -1, .flags = ASH_SCENE);
        for (int i = 0; i < (in_n ? in_n : 4); i++) {
            if (in_n) snprintf(t, sizeof t, "HDMI %d%s%s", In[i].port, In[i].name[0] ? ": " : "", In[i].name); else snprintf(t, sizeof t, "HDMI %d", i + 1);
            ADD(t, "", .kind = ASH_OPTION, .value = in_n ? In[i].port : i + 1);
        }
        ADD("Open an app", "", .kind = ASH_LINE, .icon = ASH_ICON_TV); int apps = app_n ? app_n : (int)_countof(KNOWN); now = -1;
        for (int i = 0; i < apps; i++) if (!strcmp(app_n ? App[i].id : KNOWN[i].id, front)) now = i;
        ADD("Choose", "", .kind = ASH_SELECT, .id = T_APP, .value = now);
        for (int i = 0; i < apps; i++) ADD(app_n ? App[i].name : KNOWN[i].name, "", .kind = ASH_OPTION, .value = i);
        ADD("Screen", "Turning it off keeps the sound playing.", .kind = ASH_LINE, .icon = ASH_ICON_SCREEN); ADD("TV screen", "", .kind = ASH_SWITCH, .id = T_SCREEN, .value = screen, .flags = ASH_TRAY | ASH_SCENE);
        ADD("Remote", "", .kind = ASH_GROUP);
        if (pad_path[0]) {
            static const struct { const char *label; int from, to; } ROW[] = { { "Move", 0, 5 }, { "Menus", 5, 8 }, { "Playback", 8, 12 } };
            for (int r = 0; r < 3; r++) { ADD(ROW[r].label, "", .kind = ASH_LINE, .icon = ASH_ICON_TV); for (int i = ROW[r].from; i < ROW[r].to; i++) ADD(KEY[i].name, "", .kind = ASH_BUTTON, .id = T_KEY, .value = i); }
        } else if (no_pad) {
            ADD("Add remote buttons and the TV's own app list", "Needs more permissions. The TV asks you to accept.", .kind = ASH_LINE, .icon = ASH_ICON_TV);
            ADD("Pair again", "", .kind = ASH_BUTTON, .id = T_PAIR, .value = 1);
        }
    }
    ADD("Connection", "", .kind = ASH_GROUP);
    WideCharToMultiByte(CP_UTF8, 0, ip, -1, addr, sizeof addr, NULL, NULL);
    ADD("Address", "", .kind = ASH_LINE, .icon = ASH_ICON_LINK); ADD(addr, "Enter a home network address, such as 192.168.1.20.", .kind = ASH_FIELD, .id = T_ADDRESS); ADD("Find TV", "", .kind = ASH_BUTTON, .id = T_FIND, .value = 1);
    if (ip[0] && (!paired || status == TV_REFUSED || status == TV_CERT)) { ADD("Pair with this TV", "The TV asks you to accept.", .kind = ASH_LINE, .icon = ASH_ICON_TV); ADD("Pair", "", .kind = ASH_BUTTON, .id = T_PAIR, .value = 1, .flags = ASH_MAIN); }
    if (paired) { ADD("Forget this TV", "You can pair it again later.", .kind = ASH_LINE, .icon = ASH_ICON_POWER); ADD("Forget", "", .kind = ASH_BUTTON, .id = T_FORGET, .value = 1); }
    ADD("Automatic", "", .kind = ASH_GROUP);
    ADD("Turn the TV off and on with this PC", "Follows sleep, wake and shutdown. The TV must be paired.", .kind = ASH_LINE, .icon = ASH_ICON_SYNC); ADD("Turn the TV off and on with this PC", "", .kind = ASH_SWITCH, .id = T_FOLLOW, .value = follow);
    LeaveCriticalSection(&W.cs);
    return l.n;
}
static void set(int32_t f, int32_t v) {
    int p = v < 0 ? 0 : v > 100 ? 100 : v, reconnect = 0;
    EnterCriticalSection(&W.cs);
    switch (f) {
    case T_VOL: vol = P.vol = p; break;
    case T_MUTE: mute = P.mute = v != 0; break;
    case T_SCREEN: screen = P.screen = v != 0; break;
    case T_INPUT: P.input = v; break;
    case T_SOUND: if (v >= 0 && v < (int)_countof(SOUND)) { P.sound = v; strcpy_s(sound, sizeof sound, SOUND[v].id); } break;
    case T_APP: P.app = v; break;
    case T_KEY: if (v >= 0 && v < (int)_countof(KEY) && key_n < 16) keys[key_n++] = v; break;
    case T_POWER: P.power = v != 0; break;
    case T_PAIR: want_pair = 1; reconnect = 1; break;
    case T_FIND: want_find = 1; reconnect = 1; break;
    case T_FORGET: key[0] = pin[0] = 0; reconnect = 1; break;
    case T_FOLLOW: follow = v != 0; break;
    }
    problem[0] = 0;
    LeaveCriticalSection(&W.cs);
    if (f == T_FOLLOW) { cfg_set_text(L"follow", v ? L"1" : L"0"); return; }
    if (f == T_FORGET) { save_key(L""); cfg_set_text(L"pin", L""); }
    if (reconnect) { drop(); SetEvent(W.wake); } else SetEvent(cmd);
}
static int set_text(int32_t f, const char *s) {
    wchar_t t[48];
    if (f != T_ADDRESS || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, t, 48) || !private_ip(t, NULL)) return 0;
    EnterCriticalSection(&W.cs);
    int changed = wcscmp(t, ip) != 0; wcscpy_s(ip, 48, t);
    if (changed) { mac[0] = 0; status = TV_OFFLINE; }
    LeaveCriticalSection(&W.cs);
    if (changed) { cfg_set_text(L"ip", t); cfg_set_text(L"mac", L""); drop(); }
    return 1;
}
static void event(int32_t what) {
    EnterCriticalSection(&W.cs); int go = follow, ready = status == TV_READY; LeaveCriticalSection(&W.cs);
    if (!go) return;
    if (what == ASH_EV_RESUME) set(T_POWER, 1);
    else if (ready) request("request", "set", "system/turnOff", "{}"); // sent before returning
}

__declspec(dllexport) const AshPlugin *ash_plugin(uint32_t host_abi) {
    static const AshPlugin me = { ASH_PLUGIN_ABI, "lgtv", "LG TV", ASH_ICON_TV, start, stop, items, set, set_text, event };
    return host_abi == ASH_PLUGIN_ABI ? &me : NULL;
}
