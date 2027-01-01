// Output devices, microphones and the per-app mixer through Core Audio.
#ifndef COBJMACROS
#define COBJMACROS
#endif
#include "ash.h"
#include <shlwapi.h>
#include <initguid.h>
#include <objbase.h>
#include <propidl.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>
#include <audiopolicy.h>
#include <functiondiscoverykeys_devpkey.h>
#include <math.h>
#include <roapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <winver.h>
#include <winstring.h>

#define MAX_DEV 24
#define MAX_APP 48

static const PROPERTYKEY FORM_FACTOR = { { 0x1da5d803, 0xd492, 0x4edd, { 0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e } }, 0 };
typedef struct { uint32_t id; wchar_t key[300]; wchar_t name[128]; int vol, mute, def, out, form; } Item;
typedef struct { int kind; uint32_t id; int vol, mute, def, out; } Want;

static Worker W;
static HANDLE worker, volume_event, write_event;
static const GUID own_change = {0x8295d7ee,0xd68e,0x4989,{0x90,0xfa,0x04,0x43,0xc8,0x7c,0x15,0xd9}};
static Item Dv[MAX_DEV], Ap[MAX_APP], Mi[MAX_DEV]; static int DN, AN, MN;
static Item *list(int kind, int *n) { *n = kind == K_DEVICE ? DN : kind == K_MIC ? MN : AN; return kind == K_DEVICE ? Dv : kind == K_MIC ? Mi : Ap; }
static Want Q[32]; static int QN;

// The SDK declares these Core Audio ids for C but ships no library that defines them.
DEFINE_GUID(CLSID_MMDeviceEnumerator, 0xbcde0395, 0xe52f, 0x467c, 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e);
DEFINE_GUID(IID_IMMDeviceEnumerator, 0xa95664d2, 0x9614, 0x4f35, 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6);
DEFINE_GUID(IID_IAudioSessionManager2, 0x77aa99a0, 0x1bd6, 0x484f, 0x8b, 0xc7, 0x2c, 0x65, 0x4c, 0x9a, 0x9b, 0x6f);
DEFINE_GUID(IID_IAudioSessionControl2, 0xbfb7ff88, 0x7239, 0x4fc9, 0x8f, 0xa2, 0x07, 0xc9, 0x50, 0xbe, 0x9c, 0x6d);
DEFINE_GUID(IID_ISimpleAudioVolume, 0x87ce5498, 0x68d6, 0x44e5, 0x92, 0x15, 0x6d, 0xa4, 0x7e, 0xf8, 0x83, 0xd8);
DEFINE_GUID(IID_IAudioEndpointVolume, 0x5cdf2c82, 0x841e, 0x4546, 0x97, 0x22, 0x0c, 0xf7, 0x40, 0x78, 0x22, 0x9a);
DEFINE_GUID(IID_IAudioMeterInformation, 0xc02216f6, 0x8c67, 0x4b5b, 0x9d, 0x00, 0xd0, 0x08, 0xe7, 0x3e, 0x00, 0x64);
DEFINE_GUID(CLSID_PolicyConfig, 0x870af99c, 0x171d, 0x4f9e, 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9);
DEFINE_GUID(IID_PolicyConfig, 0xf8679f50, 0x850a, 0x41cf, 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8);
// Windows has no public call to change the default device. This undocumented interface is the one
// the Sound settings use; only slot 13 (SetDefaultEndpoint) is called.
typedef struct PolicyConfig PolicyConfig;
typedef struct {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(PolicyConfig *, REFIID, void **);
    ULONG (STDMETHODCALLTYPE *AddRef)(PolicyConfig *);
    ULONG (STDMETHODCALLTYPE *Release)(PolicyConfig *);
    void *unused[10];
    HRESULT (STDMETHODCALLTYPE *SetDefaultEndpoint)(PolicyConfig *, PCWSTR, ERole);
} PolicyConfigVtbl;
struct PolicyConfig { const PolicyConfigVtbl *v; };

// Which output each app uses is also private to Windows' own Settings. Slots 25 and 26 of this factory
// write and read it by process; Windows remembers it for the program. A NULL name means the default.
DEFINE_GUID(IID_AudioPolicyConfig, 0xab3d4648, 0xe242, 0x459f, 0xb0, 0x2f, 0x54, 0x1c, 0x70, 0x30, 0x63, 0x24);
static void *routes;
static void routes_open(void) {
    static const wchar_t n[] = L"Windows.Media.Internal.AudioPolicyConfig"; HSTRING s = NULL;
    if (SUCCEEDED(WindowsCreateString(n, (UINT32)wcslen(n), &s)) && FAILED(RoGetActivationFactory(s, &IID_AudioPolicyConfig, &routes))) routes = NULL;
    WindowsDeleteString(s);
}
static void route_set(DWORD pid, const wchar_t *key) {
    wchar_t p[400]; HSTRING s = NULL; if (!routes) return;
    if (key) { swprintf_s(p, 400, L"\\\\?\\SWD#MMDEVAPI#%s#{e6327cad-dcec-4949-ae8a-991e976a79d2}", key); if (FAILED(WindowsCreateString(p, (UINT32)wcslen(p), &s))) return; }
    for (int role = eConsole; role <= eMultimedia; role++) ((HRESULT (STDMETHODCALLTYPE *)(void *, UINT32, int, int, HSTRING))(*(void ***)routes)[25])(routes, pid, eRender, role, s);
    WindowsDeleteString(s);
}
static int tag_of(uint32_t id) { int t = (int)(id & 0x7fffffff); return t ? t : 1; }
static int route_get(DWORD pid, const Item *dv, int dn) {
    HSTRING s = NULL; int tag = 0; if (!routes) return 0;
    if (SUCCEEDED(((HRESULT (STDMETHODCALLTYPE *)(void *, UINT32, int, int, HSTRING *))(*(void ***)routes)[26])(routes, pid, eRender, eMultimedia, &s)) && s) {
        const wchar_t *p = WindowsGetStringRawBuffer(s, NULL);
        for (int i = 0; i < dn && !tag; i++) { const wchar_t *g = wcsrchr(dv[i].key, L'{'); if (g && StrStrIW(p, g)) tag = tag_of(dv[i].id); }
    }
    WindowsDeleteString(s); return tag;
}

// What is playing. The worker reads the loudness of every output and stream ten times a second while
// someone is looking. A short pause between two words or songs does not count as silence.
#define PAUSE_MS 1500
static struct { IAudioMeterInformation *m; int kind, tag; uint32_t id; } Mt[96]; static int MtN; // worker only
static struct { int kind, level, tag; uint32_t id; ULONGLONG at; } Hd[96]; static int HN;       // under W.cs
static int collect_peaks; // audio worker only
static void meters_drop(void) { for (int i = 0; i < MtN; i++) IAudioMeterInformation_Release(Mt[i].m); MtN = 0; }
static void meter_add(IAudioMeterInformation *m, int kind, uint32_t id, int tag) {
    if (MtN == 96) { IAudioMeterInformation_Release(m); return; }
    Mt[MtN].m = m; Mt[MtN].kind = kind; Mt[MtN].id = id; Mt[MtN++].tag = tag;
}
static int meters_read(void) {
    float peak[96]; int n = MtN, audible = 0;
    for (int i = 0; i < n; i++) {
        if (FAILED(IAudioMeterInformation_GetPeakValue(Mt[i].m, &peak[i]))) peak[i] = 0;
        if (Mt[i].kind == K_APP && fx_get(Mt[i].id, A_FX) == 1) peak[i] = peak[i] > 0.001f ? 1 : peak[i] * 1000; // fx.c turned this stream down and plays a copy
    }
    ULONGLONG now = GetTickCount64(); EnterCriticalSection(&W.cs);
    for (int i = 0; i < HN; i++) Hd[i].level = Hd[i].level * 6 / 10;
    for (int i = 0; i < n; i++) {
        if (peak[i] < 0.0001f) continue;            // -80 dB
        audible = 1;
        int k = 0, v = 1 + (int)(sqrtf(peak[i] > 1 ? 1 : peak[i]) * 99);
        while (k < HN && !(Hd[k].kind == Mt[i].kind && Hd[k].id == Mt[i].id)) k++;
        if (k == HN) { for (k = 0; k < HN && now - Hd[k].at < PAUSE_MS; k++) { } if (k == 96) continue; if (k == HN) HN++; Hd[k].kind = Mt[i].kind; Hd[k].id = Mt[i].id; Hd[k].level = 0; }
        if (v > Hd[k].level) { Hd[k].level = v; Hd[k].tag = Mt[i].tag; }
        Hd[k].at = now;
    }
    LeaveCriticalSection(&W.cs);
    return audible;
}
static int heard(int kind, uint32_t id, int where) { // W.cs held
    for (int i = 0; i < HN; i++) if (Hd[i].kind == kind && Hd[i].id == id && GetTickCount64() - Hd[i].at < PAUSE_MS) return where ? Hd[i].tag : Hd[i].level < 1 ? 1 : Hd[i].level;
    return 0;
}

static int same_or_new(Item *a, int n, uint32_t id) { for (int i = 0; i < n; i++) if (a[i].id == id) return i; return -1; }
static int to_pct(float f) { return (int)lroundf((f < 0 ? 0 : f > 1 ? 1 : f) * 100.0f); }

// The program's own name for itself, such as "Microsoft Edge" for msedge.exe.
static void described(const wchar_t *path, wchar_t *out, size_t cap) {
    DWORD n = GetFileVersionInfoSizeW(path, NULL); void *b = n ? malloc(n) : NULL; struct { WORD lang, page; } *t; UINT len; wchar_t q[64], *s;
    if (b && GetFileVersionInfoW(path, 0, n, b) && VerQueryValueW(b, L"\\VarFileInfo\\Translation", (void **)&t, &len) && len >= 4) {
        swprintf_s(q, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", t->lang, t->page);
        if (VerQueryValueW(b, q, (void **)&s, &len) && len > 1 && s[0] > L' ') wcsncpy_s(out, cap, s, _TRUNCATE);
    }
    free(b);
}
// `file` gets the program's file name, which identifies it, and `out` the name to show.
static void app_name(DWORD pid, wchar_t *file, wchar_t *out, size_t cap) {
    wchar_t path[MAX_PATH]; DWORD n = MAX_PATH;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (p && QueryFullProcessImageNameW(p, 0, path, &n)) {
        wchar_t full[MAX_PATH]; wcscpy_s(full, MAX_PATH, path);
        wchar_t *b = wcsrchr(path, L'\\'); b = b ? b + 1 : path;
        wchar_t *dot = wcsrchr(b, L'.'); if (dot) *dot = 0;
        wcsncpy_s(out, cap, b, _TRUNCATE);
        if (out[0] >= L'a' && out[0] <= L'z') out[0] = (wchar_t)(out[0] - 32);
        wcscpy_s(file, 128, out); described(full, out, cap);
    }
    if (p) CloseHandle(p);
}

uint32_t audio_app(DWORD pid, wchar_t file[128]) { wchar_t name[128]; file[0] = 0; app_name(pid, file, name, 128); return file[0] ? ash_hash(file) : 0; }
// The full id of the output a program was sent to; 0 when it follows the default one.
int audio_route(DWORD pid, wchar_t key[300]) {
    static Item dv[MAX_DEV]; int n;                 // one caller, the effects thread
    EnterCriticalSection(&W.cs); n = DN; memcpy(dv, Dv, sizeof dv); LeaveCriticalSection(&W.cs);
    int tag = route_get(pid, dv, n); if (tag <= 0) return 0;
    for (int i = 0; i < n; i++) if (tag_of(dv[i].id) == tag) { wcscpy_s(key, 300, dv[i].key); return 1; }
    return 0;
}

static const Want *want_for(const Want *q, int n, int kind, uint32_t id) { for (int i = 0; i < n; i++) if (q[i].kind == kind && q[i].id == id) return &q[i]; return NULL; }

// Only the mixer views need session lifetimes and non-default volume
// changes. The callbacks signal the worker and never call back into COM.
static const GUID unknown_iid = {0,0,0,{0xc0,0,0,0,0,0,0,0x46}};
static const GUID created_iid = {0x641dd20b,0x4d41,0x49cc,{0xab,0xa3,0x17,0x4b,0x94,0x77,0xbb,0x08}};
static const GUID events_iid = {0x24918acc,0x64b3,0x37c1,{0x8c,0xa9,0x74,0xa6,0x6e,0x99,0x57,0xa8}};
static ULONG STDMETHODCALLTYPE created_ref(IAudioSessionNotification *p) { return 1; }
static HRESULT STDMETHODCALLTYPE created_query(IAudioSessionNotification *p, REFIID iid, void **out) {
    *out = IsEqualGUID(iid, &unknown_iid) || IsEqualGUID(iid, &created_iid) ? p : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE created(IAudioSessionNotification *p, IAudioSessionControl *c) {
    audio_look(); return S_OK;
}
static IAudioSessionNotificationVtbl created_vt = { created_query, created_ref, created_ref, created };
static IAudioSessionNotification created_sink = { &created_vt };
static ULONG STDMETHODCALLTYPE session_ref(IAudioSessionEvents *p) { return 1; }
static HRESULT STDMETHODCALLTYPE session_query(IAudioSessionEvents *p, REFIID iid, void **out) {
    *out = IsEqualGUID(iid, &unknown_iid) || IsEqualGUID(iid, &events_iid) ? p : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE session_label(IAudioSessionEvents *p, LPCWSTR label, LPCGUID context) { return S_OK; }
static HRESULT STDMETHODCALLTYPE session_volume(IAudioSessionEvents *p, float volume, BOOL mute, LPCGUID context) {
    if (!context || !IsEqualGUID(context, &own_change)) audio_look();
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE session_channels(IAudioSessionEvents *p, DWORD n, float *v, DWORD index, LPCGUID context) { return S_OK; }
static HRESULT STDMETHODCALLTYPE session_group(IAudioSessionEvents *p, LPCGUID group, LPCGUID context) { return S_OK; }
static HRESULT STDMETHODCALLTYPE session_state(IAudioSessionEvents *p, AudioSessionState state) { audio_look(); return S_OK; }
static HRESULT STDMETHODCALLTYPE session_end(IAudioSessionEvents *p, AudioSessionDisconnectReason why) { audio_look(); return S_OK; }
static IAudioSessionEventsVtbl session_vt = {
    session_query, session_ref, session_ref, session_label, session_label, session_volume,
    session_channels, session_group, session_state, session_end
};
static IAudioSessionEvents session_sink = { &session_vt };
static IAudioEndpointVolumeCallback extra_volume_sink;
static IAudioSessionManager2 *managers[MAX_DEV];
static IAudioSessionControl *sessions[96];
static IAudioEndpointVolume *volumes[MAX_DEV * 2];
static int manager_n, session_n, volume_n, streams, retry_scan;
// Worker-owned references, invalidated with the subscriptions on every scan.
// Multiple sessions can share one app row. A write must reach all of them.
typedef struct { int kind; uint32_t id; IAudioEndpointVolume *endpoint; ISimpleAudioVolume *app; } Target;
static Target targets[2 * MAX_DEV + 96];
static int target_n, incomplete;
static void cache_target(Target target) {
    if (target_n == _countof(targets)) { incomplete = 1; return; }
    if (target.app) ISimpleAudioVolume_AddRef(target.app);
    else IAudioEndpointVolume_AddRef(target.endpoint);
    targets[target_n++] = target;
}
static void drop_watches(void) {
    while (target_n) {
        Target *t = &targets[--target_n];
        if (t->app) ISimpleAudioVolume_Release(t->app);
        else IAudioEndpointVolume_Release(t->endpoint);
    }
    incomplete = 0;
    while (session_n) {
        IAudioSessionControl *c = sessions[--session_n];
        IAudioSessionControl_UnregisterAudioSessionNotification(c, &session_sink);
        IAudioSessionControl_Release(c);
    }
    while (manager_n) {
        IAudioSessionManager2 *m = managers[--manager_n];
        IAudioSessionManager2_UnregisterSessionNotification(m, &created_sink);
        IAudioSessionManager2_Release(m);
    }
    while (volume_n) {
        IAudioEndpointVolume *v = volumes[--volume_n];
        IAudioEndpointVolume_UnregisterControlChangeNotify(v, &extra_volume_sink);
        IAudioEndpointVolume_Release(v);
    }
    retry_scan = streams = 0;
}

// Adds the apps that have a stream on `dev`. The default output comes first; on another one an app
// counts while it plays, or when it was sent there.
static int scan_apps(IMMDevice *dev, const Item *on, const Item *dv, int dn, Item *ap, int n, const Want *q, int qn) {
    int cnt = 0;
    IAudioSessionManager2 *mgr = NULL; IAudioSessionEnumerator *en = NULL;
    if (FAILED(IMMDevice_Activate(dev, &IID_IAudioSessionManager2, CLSCTX_ALL, NULL, (void **)&mgr))) { retry_scan = 1; return n; }
    if (collect_peaks) {
        if (SUCCEEDED(IAudioSessionManager2_RegisterSessionNotification(mgr, &created_sink))) {
            IAudioSessionManager2_AddRef(mgr);
            managers[manager_n++] = mgr;
        } else retry_scan = 1;
    }
    if (FAILED(IAudioSessionManager2_GetSessionEnumerator(mgr, &en)) ||
        FAILED(IAudioSessionEnumerator_GetCount(en, &cnt))) retry_scan = 1;
    for (int i = 0; i < cnt; i++) {
        IAudioSessionControl *c = NULL; IAudioSessionControl2 *c2 = NULL; ISimpleAudioVolume *sv = NULL;
        if (FAILED(IAudioSessionEnumerator_GetSession(en, i, &c))) continue;
        AudioSessionState st = AudioSessionStateExpired; DWORD pid = 0;
        if (collect_peaks) {
            if (session_n < _countof(sessions) && SUCCEEDED(IAudioSessionControl_RegisterAudioSessionNotification(c, &session_sink))) {
                IAudioSessionControl_AddRef(c);
                sessions[session_n++] = c;
            } else retry_scan = 1;
        }
        IAudioSessionControl_GetState(c, &st);
        if (st == AudioSessionStateActive) streams++;
        if (st != AudioSessionStateExpired
            && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &IID_IAudioSessionControl2, (void **)&c2))
            && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &IID_ISimpleAudioVolume, (void **)&sv))) {
            Item it = {0}; float vol = 0; BOOL mute = FALSE; wchar_t file[128] = L"System sounds";
            if (IAudioSessionControl2_IsSystemSoundsSession(c2) == S_OK) wcscpy_s(it.name, 128, L"System sounds");
            else { IAudioSessionControl2_GetProcessId(c2, &pid); app_name(pid, file, it.name, 128); }
            if (it.name[0] && pid != GetCurrentProcessId()) { // this app plays only what fx.c processed
                it.id = ash_hash(file);          // one row per program, however many streams it has
                if (collect_peaks) cache_target((Target){ K_APP, it.id, NULL, sv });
                pic_want(it.id, pid);
                IAudioMeterInformation *m = NULL;
                if (collect_peaks && st == AudioSessionStateActive && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &IID_IAudioMeterInformation, (void **)&m))) meter_add(m, K_APP, it.id, tag_of(on->id));
                const Want *w = want_for(q, qn, K_APP, it.id);
                if (w && w->vol >= 0) ISimpleAudioVolume_SetMasterVolume(sv, (float)w->vol / 100.0f, &own_change);
                if (w && w->mute >= 0) ISimpleAudioVolume_SetMute(sv, w->mute, &own_change);
                ISimpleAudioVolume_GetMasterVolume(sv, &vol); ISimpleAudioVolume_GetMute(sv, &mute);
                it.vol = to_pct(vol); it.mute = mute != 0;
                if (w && w->out >= 0 && pid) {
                    const wchar_t *key = NULL; for (int k = 0; k < dn; k++) if (tag_of(dv[k].id) == w->out) key = dv[k].key;
                    if (key || !w->out) route_set(pid, key);
                }
                if (n < MAX_APP && same_or_new(ap, n, it.id) < 0) {
                    it.out = pid ? route_get(pid, dv, dn) : -1; // Windows' own sounds always use the default
                    if (on->def || st == AudioSessionStateActive || it.out == tag_of(on->id)) ap[n++] = it;
                }
            }
        }
        if (sv) ISimpleAudioVolume_Release(sv);
        if (c2) IAudioSessionControl2_Release(c2);
        IAudioSessionControl_Release(c);
    }
    if (en) IAudioSessionEnumerator_Release(en);
    IAudioSessionManager2_Release(mgr);
    return n;
}

static void make_default(const wchar_t *key) {
    PolicyConfig *p = NULL;
    if (FAILED(CoCreateInstance(&CLSID_PolicyConfig, NULL, CLSCTX_ALL, &IID_PolicyConfig, (void **)&p))) return;
    for (int r = eConsole; r <= eCommunications; r++) p->v->SetDefaultEndpoint(p, key, (ERole)r);
    p->v->Release(p);
}

static int scan_devices(IMMDeviceEnumerator *en, EDataFlow flow, Item *dv, const Want *q, int qn) {
    int dn = 0, kind = flow == eRender ? K_DEVICE : K_MIC; UINT cnt = 0; wchar_t def[300] = L"";
    IMMDevice *dd = NULL; IMMDeviceCollection *col = NULL;
    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, flow, eMultimedia, &dd))) {
        LPWSTR s = NULL; if (SUCCEEDED(IMMDevice_GetId(dd, &s))) { wcsncpy_s(def, 300, s, _TRUNCATE); CoTaskMemFree(s); }
        IMMDevice_Release(dd);
    }
    if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(en, flow, DEVICE_STATE_ACTIVE, &col))) IMMDeviceCollection_GetCount(col, &cnt);
    for (UINT i = 0; i < cnt && dn < MAX_DEV; i++) {
        IMMDevice *d = NULL; IPropertyStore *ps = NULL; IAudioEndpointVolume *ev = NULL; LPWSTR s = NULL;
        if (FAILED(IMMDeviceCollection_Item(col, i, &d))) continue;
        Item it = {0}; float vol = 0; BOOL mute = FALSE;
        if (SUCCEEDED(IMMDevice_GetId(d, &s))) { wcsncpy_s(it.key, 300, s, _TRUNCATE); CoTaskMemFree(s); }
        it.id = ash_hash(it.key); it.def = !wcscmp(it.key, def); it.vol = -1;
        if (SUCCEEDED(IMMDevice_OpenPropertyStore(d, STGM_READ, &ps))) {
            PROPVARIANT pv; PropVariantInit(&pv);
            if (SUCCEEDED(IPropertyStore_GetValue(ps, &PKEY_Device_FriendlyName, &pv)) && pv.vt == VT_LPWSTR) wcsncpy_s(it.name, 128, pv.pwszVal, _TRUNCATE);
            PropVariantClear(&pv); PropVariantInit(&pv); it.form = 10; // unknown
            if (SUCCEEDED(IPropertyStore_GetValue(ps, &FORM_FACTOR, &pv)) && pv.vt == VT_UI4) it.form = (int)pv.ulVal;
            PropVariantClear(&pv); IPropertyStore_Release(ps);
        }
        if (SUCCEEDED(IMMDevice_Activate(d, &IID_IAudioEndpointVolume, CLSCTX_ALL, NULL, (void **)&ev))) {
            if (collect_peaks && it.key[0] && (kind == K_MIC || !it.def)) {
                if (SUCCEEDED(IAudioEndpointVolume_RegisterControlChangeNotify(ev, &extra_volume_sink))) {
                    IAudioEndpointVolume_AddRef(ev);
                    volumes[volume_n++] = ev;
                } else retry_scan = 1;
            }
            cache_target((Target){ kind, it.id, ev, NULL });
            const Want *w = want_for(q, qn, kind, it.id);
            if (w && w->vol >= 0) IAudioEndpointVolume_SetMasterVolumeLevelScalar(ev, (float)w->vol / 100.0f, &own_change);
            if (w && w->mute >= 0) IAudioEndpointVolume_SetMute(ev, w->mute, &own_change);
            if (SUCCEEDED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(ev, &vol))) it.vol = to_pct(vol);
            IAudioEndpointVolume_GetMute(ev, &mute); it.mute = mute != 0;
            IAudioEndpointVolume_Release(ev);
        }
        IAudioMeterInformation *m = NULL;
        if (collect_peaks && it.key[0] && kind == K_DEVICE && SUCCEEDED(IMMDevice_Activate(d, &IID_IAudioMeterInformation, CLSCTX_ALL, NULL, (void **)&m))) meter_add(m, K_DEVICE, it.id, tag_of(it.id));
        if (it.key[0]) dv[dn++] = it;
        IMMDevice_Release(d);
    }
    if (col) IMMDeviceCollection_Release(col);
    return dn;
}

// Keep COM callbacks nonblocking. Both sinks have process lifetime. Rebind
// the volume subscription on the worker whenever the default device changes.
static const GUID device_iid = {0x7991eec9,0x7e89,0x4d85,{0x83,0x90,0x6c,0x70,0x3c,0xec,0x60,0xc0}};
static const GUID volume_iid = {0x657804fa,0xd6ad,0x4496,{0x8a,0x60,0x35,0x27,0x52,0xaf,0x4f,0x89}};
static volatile LONG devices_dirty;
void audio_devices_changed(void) {
    InterlockedExchange(&devices_dirty, 1);
    audio_look();
    fx_devices_changed();
}
static ULONG STDMETHODCALLTYPE dev_ref(IMMNotificationClient *p) { (void)p; return 1; }
static HRESULT STDMETHODCALLTYPE dev_query(IMMNotificationClient *p, REFIID iid, void **out) {
    *out = IsEqualGUID(iid, &unknown_iid) || IsEqualGUID(iid, &device_iid) ? p : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE dev_change(IMMNotificationClient *p, LPCWSTR id) {
    (void)p; (void)id; audio_devices_changed(); return S_OK;
}
static HRESULT STDMETHODCALLTYPE dev_state(IMMNotificationClient *p, LPCWSTR id, DWORD state) {
    (void)state; return dev_change(p,id);
}
static HRESULT STDMETHODCALLTYPE dev_default(IMMNotificationClient *p, EDataFlow flow, ERole role, LPCWSTR id) {
    (void)flow; return role == eMultimedia ? dev_change(p,id) : S_OK;
}
static HRESULT STDMETHODCALLTYPE dev_property(IMMNotificationClient *p, LPCWSTR id, const PROPERTYKEY key) {
    (void)p; (void)id;
    if ((key.pid == PKEY_Device_FriendlyName.pid && IsEqualGUID(&key.fmtid, &PKEY_Device_FriendlyName.fmtid)) ||
        (key.pid == FORM_FACTOR.pid && IsEqualGUID(&key.fmtid, &FORM_FACTOR.fmtid))) audio_look();
    return S_OK;
}
static IMMNotificationClientVtbl device_vt = { dev_query, dev_ref, dev_ref, dev_state, dev_change, dev_change, dev_default, dev_property };
static IMMNotificationClient device_sink = { &device_vt };
static ULONG STDMETHODCALLTYPE vol_ref(IAudioEndpointVolumeCallback *p) { (void)p; return 1; }
static HRESULT STDMETHODCALLTYPE vol_query(IAudioEndpointVolumeCallback *p, REFIID iid, void **out) {
    *out = IsEqualGUID(iid, &unknown_iid) || IsEqualGUID(iid, &volume_iid) ? p : NULL;
    return *out ? S_OK : E_NOINTERFACE;
}
static HRESULT STDMETHODCALLTYPE vol_changed(IAudioEndpointVolumeCallback *p, PAUDIO_VOLUME_NOTIFICATION_DATA data) {
    if (!data || !IsEqualGUID(&data->guidEventContext, &own_change)) {
        if (p == &extra_volume_sink) audio_look();
        else SetEvent(volume_event);
    }
    return S_OK;
}
static IAudioEndpointVolumeCallbackVtbl volume_vt = { vol_query, vol_ref, vol_ref, vol_changed };
static IAudioEndpointVolumeCallback volume_sink = { &volume_vt };
static IAudioEndpointVolumeCallback extra_volume_sink = { &volume_vt };
static void unsubscribe(IAudioEndpointVolume **endpoint) {
    if (!*endpoint) return;
    IAudioEndpointVolume_UnregisterControlChangeNotify(*endpoint, &volume_sink);
    IAudioEndpointVolume_Release(*endpoint);
    *endpoint = NULL;
}
static int subscribe(IMMDeviceEnumerator *en, IAudioEndpointVolume **endpoint) {
    IMMDevice *d = NULL;
    unsubscribe(endpoint);
    if (!volume_event) return 0;
    HRESULT hr = IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eMultimedia, &d);
    if (FAILED(hr)) return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    hr = IMMDevice_Activate(d, &IID_IAudioEndpointVolume, CLSCTX_ALL, NULL, (void **)endpoint);
    IMMDevice_Release(d);
    if (FAILED(hr)) return 0;
    if (SUCCEEDED(IAudioEndpointVolume_RegisterControlChangeNotify(*endpoint, &volume_sink))) return 1;
    IAudioEndpointVolume_Release(*endpoint); *endpoint = NULL; return 0;
}

// External volume keys only affect the default endpoint. Read it on the
// worker, without opening every microphone or enumerating all app sessions.
static int refresh_master(IAudioEndpointVolume *endpoint) {
    float vol; BOOL mute;
    if (!endpoint || FAILED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(endpoint, &vol)) ||
        FAILED(IAudioEndpointVolume_GetMute(endpoint, &mute))) return 0;
    EnterCriticalSection(&W.cs);
    if (!devices_dirty) for (int i = 0; i < DN; i++) if (Dv[i].def && !want_for(Q, QN, K_DEVICE, Dv[i].id)) {
        Dv[i].vol = to_pct(vol);
        Dv[i].mute = mute != 0;
    }
    LeaveCriticalSection(&W.cs);
    ui_dirty();
    return 1;
}

// Leave the request queued until COM confirms it. A failed write can then
// fall back to the ordinary scan, and newer slider positions always win.
static int write_volume(void) {
    Want w;
    EnterCriticalSection(&W.cs);
    int n = QN;
    if (n == 1) w = Q[0];
    LeaveCriticalSection(&W.cs);
    if (!n) return 1;
    if (n != 1 || incomplete || devices_dirty || w.def >= 0 || w.out >= 0) return 0;
    int found = 0;
    float level = 0;
    BOOL mute = FALSE;
    for (int i = 0; i < target_n; i++) {
        Target t = targets[i];
        if (t.kind != w.kind || t.id != w.id) continue;
        float v = w.vol / 100.0f;
        if (t.app) {
            if (w.vol >= 0 && FAILED(ISimpleAudioVolume_SetMasterVolume(t.app, v, &own_change))) return 0;
            if (w.mute >= 0 && FAILED(ISimpleAudioVolume_SetMute(t.app, w.mute, &own_change))) return 0;
            if (!found && (FAILED(ISimpleAudioVolume_GetMasterVolume(t.app, &level)) ||
                           FAILED(ISimpleAudioVolume_GetMute(t.app, &mute)))) return 0;
        } else {
            if (w.vol >= 0 && FAILED(IAudioEndpointVolume_SetMasterVolumeLevelScalar(t.endpoint, v, &own_change))) return 0;
            if (w.mute >= 0 && FAILED(IAudioEndpointVolume_SetMute(t.endpoint, w.mute, &own_change))) return 0;
            if (FAILED(IAudioEndpointVolume_GetMasterVolumeLevelScalar(t.endpoint, &level)) ||
                FAILED(IAudioEndpointVolume_GetMute(t.endpoint, &mute))) return 0;
        }
        found = 1;
    }
    if (!found) return 0;
    EnterCriticalSection(&W.cs);
    if (QN == 1 && Q[0].vol == w.vol && Q[0].mute == w.mute && Q[0].def < 0 && Q[0].out < 0) {
        int count;
        Item *a = list(w.kind, &count);
        for (int i = 0; i < count; i++) if (a[i].id == w.id) {
            a[i].vol = to_pct(level);
            a[i].mute = !!mute;
        }
        QN = 0;
    }
    LeaveCriticalSection(&W.cs);
    ui_dirty();
    return 1;
}

static volatile LONG watch, panel_watch;
void audio_watch(int enabled) {
    if (InterlockedExchange(&watch, enabled) != enabled) audio_look();
}
void audio_panel_watch(int enabled) {
    if (InterlockedExchange(&panel_watch, enabled) != enabled) audio_look();
}
// A session may be running but emitting silence. Keep its meter, not a
// repeated device scan. An inactive session wakes us through its callback.
static DWORD meter_delay(int watching, int active, ULONGLONG quiet_ms) {
    if (!watching || !active) return INFINITE;
    if (quiet_ms < PAUSE_MS) return 100;
    if (quiet_ms < 5000) return 500;
    return quiet_ms < 30000 ? 1000 : 2000;
}
static DWORD scan_delay(int watching, int notifications, int retry) {
    if (!notifications || (watching && retry)) return 4000;
    return watching ? 180000 : INFINITE;
}
static DWORD WINAPI run(void *arg) {
    (void)arg;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Audio");
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return 1;
    IMMDeviceEnumerator *en = NULL;
    if (FAILED(CoCreateInstance(&CLSID_MMDeviceEnumerator, NULL, CLSCTX_ALL, &IID_IMMDeviceEnumerator, (void **)&en))) { CoUninitialize(); return 1; }
    static Item dv[MAX_DEV], ap[MAX_APP], mi[MAX_DEV]; routes_open();
    IAudioEndpointVolume *endpoint = NULL;
    int listening = 0, subscribed = 0;
    while (!g_stop) {
        if (!listening) {
            listening = SUCCEEDED(IMMDeviceEnumerator_RegisterEndpointNotificationCallback(en, &device_sink));
            if (!listening) fx_devices_changed();
        }
        if (InterlockedExchange(&devices_dirty, 0) || !subscribed || !listening)
            subscribed = subscribe(en, &endpoint);
        Want q[32]; int qn;
        EnterCriticalSection(&W.cs); qn = QN; memcpy(q, Q, sizeof q); QN = 0; LeaveCriticalSection(&W.cs);
        for (int i = 0; i < qn; i++) if (q[i].kind != K_APP && q[i].def > 0) {
            wchar_t key[300] = L"";
            EnterCriticalSection(&W.cs); int n; Item *a = list(q[i].kind, &n); int k = same_or_new(a, n, q[i].id); if (k >= 0) wcscpy_s(key, 300, a[k].key); LeaveCriticalSection(&W.cs);
            if (key[0]) make_default(key);
        }
        meters_drop();
        drop_watches();
        collect_peaks = watch || panel_watch;
        int dn = scan_devices(en, eRender, dv, q, qn), mn = scan_devices(en, eCapture, mi, q, qn), an = 0;
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < dn; i++) {
            if (dv[i].def == pass) continue;
            IMMDevice *d = NULL;
            if (FAILED(IMMDeviceEnumerator_GetDevice(en, dv[i].key, &d))) { retry_scan = 1; continue; }
            an = scan_apps(d, &dv[i], dv, dn, ap, an, q, qn); IMMDevice_Release(d);
        }
        EnterCriticalSection(&W.cs);
        memcpy(Dv, dv, sizeof(Item) * (size_t)dn); DN = dn;
        memcpy(Ap, ap, sizeof(Item) * (size_t)an); AN = an;
        memcpy(Mi, mi, sizeof(Item) * (size_t)mn); MN = mn;
        for (int i = 0; i < QN; i++) { // values queued while we were scanning win over what was read
            int n; Item *a = list(Q[i].kind, &n); int k = same_or_new(a, n, Q[i].id);
            if (k < 0) continue;
            if (Q[i].vol >= 0) a[k].vol = Q[i].vol;
            if (Q[i].mute >= 0) a[k].mute = Q[i].mute;
            if (Q[i].out >= 0) a[k].out = Q[i].out;
        }
        int more = QN;
        LeaveCriticalSection(&W.cs);
        ui_dirty();
        if (more) continue;
        HANDLE events[] = { W.wake, volume_event, write_event };
        ULONGLONG last_sound = 0, start = GetTickCount64();
        // Recover from missing notifications. Check infrequent changes such
        // as app routing only while the corresponding controls are visible.
        DWORD interval = scan_delay(collect_peaks, listening && subscribed, retry_scan);
        while (!g_stop) {
            if (collect_peaks && streams && MtN && meters_read()) {
                if (!last_sound || GetTickCount64() - last_sound >= PAUSE_MS) ui_dirty();
                last_sound = GetTickCount64();
            }
            ULONGLONG now = GetTickCount64();
            ULONGLONG quiet = last_sound ? now - last_sound : now - start + PAUSE_MS;
            DWORD delay = meter_delay(collect_peaks, streams && MtN, quiet);
            if (interval != INFINITE) {
                if (now - start >= interval) break;
                DWORD left = interval - (DWORD)(now - start);
                if (delay > left) delay = left;
            }
            DWORD event = WaitForMultipleObjects(write_event ? 3 : volume_event ? 2 : 1, events, FALSE, delay);
            if (event == WAIT_OBJECT_0 + 1) {
                if (!refresh_master(endpoint)) { subscribed = 0; break; }
            } else if (event == WAIT_OBJECT_0 + 2) {
                if (!write_volume()) break;
            } else if (event != WAIT_TIMEOUT) break;
        }
    }
    meters_drop();
    drop_watches();
    unsubscribe(&endpoint);
    if (listening) IMMDeviceEnumerator_UnregisterEndpointNotificationCallback(en, &device_sink);
    IMMDeviceEnumerator_Release(en);
    CoUninitialize();
    return 0;
}

void audio_start(void) {
    InitializeCriticalSection(&W.cs);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    volume_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (volume_event) write_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    worker = CreateThread(NULL, 0, run, NULL, 0, NULL);
}
void audio_stop(void) { audio_look(); if (worker) WaitForSingleObject(worker, 1500); }
void audio_look(void) { if (W.wake) SetEvent(W.wake); } // someone opened the panel: do not wait for the next round
static Item *item(int kind, uint32_t id) { int n; Item *a = list(kind, &n); int k = same_or_new(a, n, id); return k < 0 ? NULL : &a[k]; }
int audio_count(int kind) { EnterCriticalSection(&W.cs); int n; list(kind, &n); LeaveCriticalSection(&W.cs); return n; }
uint32_t audio_id(int kind, int ix) {
    EnterCriticalSection(&W.cs);
    int n; Item *a = list(kind, &n); uint32_t v = ix >= 0 && ix < n ? a[ix].id : 0;
    LeaveCriticalSection(&W.cs); return v;
}
int audio_get(int kind, uint32_t id, int f) {
    if (kind == K_APP && f >= A_FX && f < A_LEVEL) return fx_get(id, f);
    EnterCriticalSection(&W.cs); Item *i = item(kind, id);
    int v = !i ? -1 : f == A_VOL ? i->vol : f == A_MUTE ? i->mute : f == A_DEFAULT ? i->def : f == A_TAG ? tag_of(id) : f == A_OUT ? i->out : f == A_FORM ? i->form : f == A_LEVEL ? i->mute ? 0 : heard(kind, id, 0) : f == A_ON ? heard(kind, id, 1) : -1;
    LeaveCriticalSection(&W.cs); return v;
}
void audio_set(int kind, uint32_t id, int f, int v) {
    if (kind == K_APP && f >= A_FX) { fx_set(id, f, v); return; }
    EnterCriticalSection(&W.cs);
    Item *i = item(kind, id); Want *q = NULL;
    for (int k = 0; k < QN; k++) if (Q[k].kind == kind && Q[k].id == id) q = &Q[k];
    if (i && !q && QN < 32) { q = &Q[QN++]; *q = (Want){ kind, id, -1, -1, -1, -1 }; }
    if (i && q) {
        if (f == A_VOL) i->vol = q->vol = v < 0 ? 0 : v > 100 ? 100 : v;
        else if (f == A_MUTE) i->mute = q->mute = v != 0;
        else if (f == A_DEFAULT) q->def = 1;
        else if (f == A_OUT && kind == K_APP) i->out = q->out = v < 0 ? 0 : v;
    }
    LeaveCriticalSection(&W.cs); SetEvent(write_event ? write_event : W.wake);
}
void audio_toggle_mute(void) {
    uint32_t id = 0; int m = 0;
    EnterCriticalSection(&W.cs); for (int i = 0; i < DN; i++) if (Dv[i].def) { id = Dv[i].id; m = Dv[i].mute; } LeaveCriticalSection(&W.cs);
    if (id) audio_set(K_DEVICE, id, A_MUTE, !m);
}
void audio_volume(int delta) {
    uint32_t id = 0; int v = 0;
    EnterCriticalSection(&W.cs); for (int i = 0; i < DN; i++) if (Dv[i].def) { id = Dv[i].id; v = Dv[i].vol; } LeaveCriticalSection(&W.cs);
    if (id) audio_set(K_DEVICE, id, A_VOL, v + delta);
}
int audio_text(int kind, uint32_t id, uint8_t *out, size_t cap) {
    wchar_t b[128] = L"";
    EnterCriticalSection(&W.cs); Item *i = item(kind, id); if (i) wcscpy_s(b, 128, i->name); LeaveCriticalSection(&W.cs);
    return ash_utf8(b, out, cap);
}
