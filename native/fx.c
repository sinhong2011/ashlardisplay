// Boost and equaliser for chosen apps, without a driver. Windows can hand over one program's sound, but
// only after its volume. So the program's channels are turned down to DUCK, its sound is captured,
// brought back up, shaped and played by this app. Windows remembers channel volumes per program, so they
// are put back when the effect or the app ends, and at the next start if the app was killed.
#ifndef COBJMACROS
#define COBJMACROS
#endif
#include "ash.h"
#include <initguid.h>
#include <objbase.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <audiopolicy.h>
#include <avrt.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef DUCK
#define DUCK 0.0010173f                             // -60 dB, far below the processed copy; an odd number, to know it again
#endif
#define RAW (DUCK * 2.5f)                           // louder than two full streams turned down: this sound was not
#define BANDS 5
#define RATE 48000
#define MAX_FX 48
#define MAX_RUN 8
#define RING 9600                                   // frames, 200 ms

DEFINE_GUID(FX_Enumerator, 0xbcde0395, 0xe52f, 0x467c, 0x8e, 0x3d, 0xc4, 0x57, 0x92, 0x91, 0x69, 0x2e);
DEFINE_GUID(FX_IEnumerator, 0xa95664d2, 0x9614, 0x4f35, 0xa7, 0x46, 0xde, 0x8d, 0xb6, 0x36, 0x17, 0xe6);
DEFINE_GUID(FX_IManager2, 0x77aa99a0, 0x1bd6, 0x484f, 0x8b, 0xc7, 0x2c, 0x65, 0x4c, 0x9a, 0x9b, 0x6f);
DEFINE_GUID(FX_IControl2, 0xbfb7ff88, 0x7239, 0x4fc9, 0x8f, 0xa2, 0x07, 0xc9, 0x50, 0xbe, 0x9c, 0x6d);
DEFINE_GUID(FX_IChannels, 0x1c158861, 0xb533, 0x4b30, 0xb1, 0xcf, 0xe8, 0x53, 0xe5, 0x1c, 0x59, 0xb8);
DEFINE_GUID(FX_IClient, 0x1cb9ad4c, 0xdbfa, 0x4c32, 0xb1, 0x78, 0xc2, 0xf5, 0x68, 0xa7, 0x03, 0xb2);
DEFINE_GUID(FX_IRender, 0xf294acfc, 0x3146, 0x4483, 0xa7, 0xbf, 0xad, 0xdc, 0xa7, 0xc2, 0x60, 0xe2);
DEFINE_GUID(FX_ICapture, 0xc8adbd64, 0xe71e, 0x48a0, 0xa4, 0xde, 0x18, 0x5c, 0x39, 0x5c, 0xd3, 0x17);
DEFINE_GUID(FX_IAgile, 0x94ea2b94, 0xe9cc, 0x49e0, 0xc0, 0xff, 0xee, 0x64, 0xca, 0x8f, 0x5b, 0x90);
DEFINE_GUID(FX_IDone, 0x41d949ab, 0x9862, 0x444a, 0x80, 0xf6, 0xc2, 0x61, 0x33, 0x4d, 0xa5, 0xeb);
DEFINE_GUID(FX_INotify, 0x641dd20b, 0x4d41, 0x49cc, 0xab, 0xa3, 0x17, 0x4b, 0x94, 0x77, 0xbb, 0x08);
DEFINE_GUID(FX_IUnknown, 0x00000000, 0x0000, 0x0000, 0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46);

typedef struct { uint32_t app; int on, boost, band[BANDS], bad; volatile LONG rev; } Fx;
typedef struct {
    int used; uint32_t app; DWORD pid; wchar_t out[300]; HANDLE thread, stop;
    volatile LONG ready, dead, ducked;              // capturing; ended by itself; every stream of the program is turned down
    ULONGLONG ducked_at, born;
    SRWLOCK lock; IChannelAudioVolume *vol[8]; int vols; // its streams, for the engine to check
} Run;
static CRITICAL_SECTION cs; static HANDLE wake, keeper; static volatile LONG quit;
static Fx F[MAX_FX]; static int FN;                 // under cs
static volatile LONG opened;                         // counts new streams
static Run R[MAX_RUN];                              // keeper thread; an engine thread only touches its own flags

// ---- settings, one line per program
static Fx *fx_of(uint32_t app) {                    // cs held
    for (int i = 0; i < FN; i++) if (F[i].app == app) return &F[i];
    if (FN == MAX_FX) return NULL;
    Fx *f = &F[FN++]; *f = (Fx){ .app = app, .band = { 50, 50, 50, 50, 50 } };
    wchar_t k[24], v[64]; swprintf_s(k, 24, L"fx_%08x", app); cfg_text(k, v, 64);
    int a[7]; if (swscanf_s(v, L"%d,%d,%d,%d,%d,%d,%d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6]) == 7) {
        f->on = a[0] == 1; f->boost = a[1] < 0 ? 0 : a[1] > 100 ? 100 : a[1]; for (int i = 0; i < BANDS; i++) f->band[i] = a[2 + i] < 0 ? 0 : a[2 + i] > 100 ? 100 : a[2 + i];
    }
    return f;
}
static void save(const Fx *f) {
    wchar_t k[24], v[64]; swprintf_s(k, 24, L"fx_%08x", f->app); swprintf_s(v, 64, L"%d,%d,%d,%d,%d,%d,%d", f->on, f->boost, f->band[0], f->band[1], f->band[2], f->band[3], f->band[4]); cfg_set_text(k, v);
}
static const int PRESET[][BANDS] = { { 50, 50, 50, 50, 50 }, { 78, 66, 50, 50, 50 }, { 34, 44, 62, 70, 54 }, { 50, 46, 50, 64, 74 } }; // flat, bass, voice, bright; also in main.blood
int fx_get(uint32_t app, int f) {
    EnterCriticalSection(&cs); Fx *x = fx_of(app);
    int v = !x ? -1 : f == A_FX ? x->on : f == A_BOOST ? x->boost : f >= A_EQ && f < A_EQ + BANDS ? x->band[f - A_EQ] : f == A_FXBAD ? x->bad >= 3 : -1;
    LeaveCriticalSection(&cs); return v;
}
void fx_set(uint32_t app, int f, int v) {
    EnterCriticalSection(&cs); Fx *x = fx_of(app); int p = v < 0 ? 0 : v > 100 ? 100 : v;
    if (x) {
        if (f == A_FX) { x->on = v != 0; x->bad = 0; } else if (f == A_BOOST) x->boost = p; else if (f >= A_EQ && f < A_EQ + BANDS) x->band[f - A_EQ] = p;
        else if (f == A_PRESET && v >= 0 && v < (int)_countof(PRESET)) memcpy(x->band, PRESET[v], sizeof x->band);
        InterlockedIncrement(&x->rev); save(x);
    }
    LeaveCriticalSection(&cs); if (f == A_FX && wake) SetEvent(wake);
}

// ---- sound shaping
typedef struct { float b0, b1, b2, a1, a2, x1[2], x2[2], y1[2], y2[2]; int flat; } Band;
typedef struct { Band b[BANDS]; float gain, gain_to, open, limit; } Shape;
static const float HZ[BANDS] = { 60, 230, 910, 3600, 14000 };
static void tune(Shape *s, const Fx *f) {           // peaking filters, up to 12 dB either way
    for (int i = 0; i < BANDS; i++) {
        Band *b = &s->b[i]; float A = powf(10, (f->band[i] - 50) * 0.24f / 40), w = 6.2831853f * HZ[i] / RATE, al = sinf(w) / 1.8f, a0 = 1 + al / A;
        b->flat = f->band[i] == 50; b->b0 = (1 + al * A) / a0; b->b1 = b->a1 = -2 * cosf(w) / a0; b->b2 = (1 - al * A) / a0; b->a2 = (1 - al / A) / a0;
    }
    s->gain_to = (1 + f->boost * 0.02f) / DUCK;
}
static void shape(Shape *s, float *x, UINT32 frames, int open) {
    for (UINT32 i = 0; i < frames; i++, x += 2) {
        s->gain += (s->gain_to - s->gain) * 0.002f; s->open += ((open ? 1.0f : 0.0f) - s->open) * (open ? 0.002f : 0.05f);
        float peak = 0;
        for (int c = 0; c < 2; c++) {
            float v = x[c] * s->gain;
            for (int k = 0; k < BANDS; k++) {
                Band *b = &s->b[k]; float y = b->b0 * v + b->b1 * b->x1[c] + b->b2 * b->x2[c] - b->a1 * b->y1[c] - b->a2 * b->y2[c];
                if (!(y > -1e4f && y < 1e4f)) y = 0;
                b->x2[c] = b->x1[c]; b->x1[c] = v; b->y2[c] = b->y1[c]; b->y1[c] = y; if (!b->flat) v = y;
            }
            x[c] = v; v = fabsf(v); if (v > peak) peak = v;
        }
        s->limit += (1 - s->limit) * 0.0002f; if (peak * s->limit > 0.97f) s->limit = 0.97f / peak; // no louder than full scale
        x[0] *= s->limit * s->open; x[1] *= s->limit * s->open;
    }
}

// ---- one program's capture and playback
typedef struct { void **v; HANDLE done; } Waiter;
static HRESULT STDMETHODCALLTYPE w_qi(void *t, REFIID i, void **o) { if (IsEqualGUID(i, &FX_IUnknown) || IsEqualGUID(i, &FX_IAgile) || IsEqualGUID(i, &FX_IDone)) { *o = t; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE w_ref(void *t) { (void)t; return 1; }
static HRESULT STDMETHODCALLTYPE w_done(void *t, void *op) { (void)op; SetEvent(((Waiter *)t)->done); return S_OK; }
static IAudioClient *hear(DWORD pid) {
    static void *V[] = { w_qi, w_ref, w_ref, w_done };
    Waiter *w = calloc(1, sizeof *w); IAudioClient *c = NULL; if (!w) return NULL;
    w->v = V; w->done = CreateEventW(NULL, TRUE, FALSE, NULL);
    AUDIOCLIENT_ACTIVATION_PARAMS a = { .ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK }; a.ProcessLoopbackParams.TargetProcessId = pid; a.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT p = {0}; p.vt = VT_BLOB; p.blob.cbSize = sizeof a; p.blob.pBlobData = (BYTE *)&a;
    IActivateAudioInterfaceAsyncOperation *op = NULL; IUnknown *u = NULL; HRESULT h = E_FAIL;
    if (FAILED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, &FX_IClient, &p, (IActivateAudioInterfaceCompletionHandler *)(void *)w, &op))) { CloseHandle(w->done); free(w); return NULL; }
    if (WaitForSingleObject(w->done, 3000) != WAIT_OBJECT_0) return NULL; // still pending: `w` has to stay
    if (SUCCEEDED(IActivateAudioInterfaceAsyncOperation_GetActivateResult(op, &h, &u)) && SUCCEEDED(h)) c = (IAudioClient *)(void *)u;
    IActivateAudioInterfaceAsyncOperation_Release(op); CloseHandle(w->done); free(w); return c;
}
// How loud a quiet sound is says nothing about whether it was turned down, so ask Windows for each packet.
static int all_low(Run *r) {
    int ok = 1; float at; AcquireSRWLockShared(&r->lock);
    for (int i = 0; i < r->vols; i++) if (SUCCEEDED(IChannelAudioVolume_GetChannelVolume(r->vol[i], 0, &at)) && at > DUCK * 1.02f) ok = 0;
    ReleaseSRWLockShared(&r->lock); return ok;
}
static DWORD WINAPI engine(void *arg) {
    Run *r = arg; const WAVEFORMATEX fmt = { WAVE_FORMAT_IEEE_FLOAT, 2, RATE, RATE * 8, 8, 32, 0 };
    IMMDeviceEnumerator *en = NULL; IMMDevice *d = NULL; IAudioClient *in = NULL, *out = NULL; IAudioCaptureClient *cap = NULL; IAudioRenderClient *ren = NULL;
    HANDLE ev = CreateEventW(NULL, FALSE, FALSE, NULL); UINT32 room = 0; DWORD task = 0; HANDLE mm = NULL;
    float *ring = malloc(RING * 8), *tmp = malloc(RING * 8); UINT32 head = 0, held = 0; LONG rev = -1;
    Shape s = { .limit = 1, .gain = 1 / DUCK }; CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (!ring || !tmp || FAILED(CoCreateInstance(&FX_Enumerator, NULL, CLSCTX_ALL, &FX_IEnumerator, (void **)&en)) || FAILED(IMMDeviceEnumerator_GetDevice(en, r->out, &d))) goto end;
    if (FAILED(IMMDevice_Activate(d, &FX_IClient, CLSCTX_ALL, NULL, (void **)&out)) || FAILED(IAudioClient_Initialize(out, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 600000, 0, &fmt, NULL))) goto end;
    if (FAILED(IAudioClient_GetService(out, &FX_IRender, (void **)&ren)) || FAILED(IAudioClient_GetBufferSize(out, &room))) goto end;
    if (!(in = hear(r->pid)) || FAILED(IAudioClient_Initialize(in, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, 200000, 0, &fmt, NULL))) goto end;
    if (FAILED(IAudioClient_SetEventHandle(in, ev)) || FAILED(IAudioClient_GetService(in, &FX_ICapture, (void **)&cap)) || FAILED(IAudioClient_Start(in)) || FAILED(IAudioClient_Start(out))) goto end;
    mm = AvSetMmThreadCharacteristicsW(L"Audio", &task); InterlockedExchange(&r->ready, 1);
    ULONGLONG shut_until = 0;
    for (HANDLE w[2] = { r->stop, ev }; WaitForMultipleObjects(2, w, FALSE, 20) != WAIT_OBJECT_0;) {
        EnterCriticalSection(&cs); Fx *f = fx_of(r->app); if (f && f->rev != rev) { rev = f->rev; tune(&s, f); } LeaveCriticalSection(&cs);
        UINT32 n = 0, k; BYTE *b; DWORD fl; HRESULT h;
        while (SUCCEEDED(h = IAudioCaptureClient_GetNextPacketSize(cap, &n)) && n) {
            if (FAILED(h = IAudioCaptureClient_GetBuffer(cap, &b, &k, &fl, NULL, NULL))) break;
            UINT32 m = k > RING ? RING : k; if (fl & AUDCLNT_BUFFERFLAGS_SILENT) memset(tmp, 0, m * 8); else memcpy(tmp, b, m * 8);
            IAudioCaptureClient_ReleaseBuffer(cap, k);
            float peak = 0; for (UINT32 i = 0; i < m * 2; i++) { float v = fabsf(tmp[i]); if (v > peak) peak = v; }
            ULONGLONG now = GetTickCount64(); int raw = peak > RAW || !all_low(r); if (raw) shut_until = now + 150; // not turned down, so it is heard as it is
            int open = r->ducked && now - r->ducked_at > 80 && now >= shut_until;
            if (!open) { memset(tmp, 0, m * 8); s.open = 0; if (raw) held = 0; } // also what led up to it, amplified but not played yet
            shape(&s, tmp, m, open);
            if (held + m > RING) held = 0;
            for (UINT32 i = 0; i < m; i++) { UINT32 at = (head + held + i) % RING; ring[at * 2] = tmp[i * 2]; ring[at * 2 + 1] = tmp[i * 2 + 1]; }
            held += m;
        }
        UINT32 pad; if (FAILED(h) || FAILED(IAudioClient_GetCurrentPadding(out, &pad))) goto end;
        // The two clocks drift apart by a few samples a second; one frame here and there keeps them together.
        if (held + pad > RATE * 45 / 1000) { UINT32 cut = held + pad > RATE * 90 / 1000 ? held + pad - RATE * 25 / 1000 : 1; if (cut > held) cut = held; head = (head + cut) % RING; held -= cut; }
        if (!pad && held < RATE * 12 / 1000) continue; // starting or caught short: gather a little first
        UINT32 go = room - pad < held ? room - pad : held; if (!go) continue;
        if (FAILED(IAudioRenderClient_GetBuffer(ren, go, &b))) goto end;
        for (UINT32 i = 0; i < go; i++) { UINT32 at = (head + i) % RING; ((float *)b)[i * 2] = ring[at * 2]; ((float *)b)[i * 2 + 1] = ring[at * 2 + 1]; }
        IAudioRenderClient_ReleaseBuffer(ren, go, 0); head = (head + go) % RING; held -= go;
    }
end:
    if (in) { IAudioClient_Stop(in); IAudioClient_Release(in); } if (out) { IAudioClient_Stop(out); IAudioClient_Release(out); }
    if (cap) IAudioCaptureClient_Release(cap); if (ren) IAudioRenderClient_Release(ren); if (d) IMMDevice_Release(d); if (en) IMMDeviceEnumerator_Release(en);
    if (mm) AvRevertMmThreadCharacteristics(mm);
    free(ring); free(tmp); CloseHandle(ev); CoUninitialize(); InterlockedExchange(&r->dead, 1); return 0;
}

// ---- the keeper: decides which programs are processed and holds their own volume down
static HRESULT STDMETHODCALLTYPE n_qi(void *t, REFIID i, void **o) { if (IsEqualGUID(i, &FX_IUnknown) || IsEqualGUID(i, &FX_INotify)) { *o = t; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static HRESULT STDMETHODCALLTYPE n_new(void *t, void *c) {
    (void)t; (void)c; InterlockedIncrement(&opened); for (int i = 0; i < MAX_RUN; i++) InterlockedExchange(&R[i].ducked, 0); // silent until the new stream is turned down too
    SetEvent(wake); return S_OK;
}
static void *NV[] = { n_qi, w_ref, w_ref, n_new }; static void *notify = NV;
static struct { wchar_t key[300]; IAudioSessionManager2 *m; int seen; } Dev[24]; static int DevN;
static struct { DWORD pid; HANDLE proc; IChannelAudioVolume *v; } Low[64]; static int LowN; // what was turned down
static void level(IChannelAudioVolume *v, float to) { UINT32 n = 0; IChannelAudioVolume_GetChannelCount(v, &n); for (UINT32 i = 0; i < n; i++) IChannelAudioVolume_SetChannelVolume(v, i, to, NULL); }
static void lowered(Run *r, IChannelAudioVolume *v) {
    DWORD pid = r->pid; level(v, DUCK);
    AcquireSRWLockExclusive(&r->lock); if (r->vols < 8) { IChannelAudioVolume_AddRef(v); r->vol[r->vols++] = v; } ReleaseSRWLockExclusive(&r->lock); if (LowN == 64) return;
    IChannelAudioVolume_AddRef(v); Low[LowN].pid = pid; Low[LowN].v = v; Low[LowN++].proc = OpenProcess(SYNCHRONIZE, FALSE, pid);
}
static void raise_all(DWORD pid) {                  // 0 for everything
    for (int i = LowN - 1; i >= 0; i--) if (!pid || Low[i].pid == pid) { level(Low[i].v, 1); IChannelAudioVolume_Release(Low[i].v); if (Low[i].proc) CloseHandle(Low[i].proc); Low[i] = Low[--LowN]; }
}
// A program that closed while turned down would open that quiet next time. Its saved volume can only be
// reached in the registry; nothing but channels holding exactly DUCK is changed.
static void mend(void) {
    static const wchar_t *ROOT = L"Software\\Microsoft\\Internet Explorer\\LowRegistry\\Audio\\PolicyConfig\\PropertyStore";
    HKEY root, one; if (RegOpenKeyExW(HKEY_CURRENT_USER, ROOT, 0, KEY_READ, &root)) return;
    wchar_t name[128], path[200]; DWORD n = 128;
    for (DWORD i = 0; !RegEnumKeyExW(root, i, name, &n, NULL, NULL, NULL, NULL); i++, n = 128) {
        swprintf_s(path, 200, L"%s\\{219ED5A0-9CBF-4F3A-B927-37C9E5C5F14F}", name);
        if (RegOpenKeyExW(root, path, 0, KEY_READ | KEY_SET_VALUE, &one)) continue;
        BYTE b[24 + 4 * 16]; DWORD type, size = sizeof b; int hit = 0; const float duck = DUCK, full = 1;
        if (!RegQueryValueExW(one, L"4", NULL, &type, b, &size) && type == REG_BINARY)
            for (DWORD at = 24; at + 4 <= size; at += 4) if (!memcmp(b + at, &duck, 4)) { memcpy(b + at, &full, 4); hit = 1; }
        if (hit) RegSetValueExW(one, L"4", 0, type, b, size);
        RegCloseKey(one);
    }
    RegCloseKey(root);
}
static int mending = 3;                             // passes left; Windows may save a little after a program ended
static void halt(Run *r) { SetEvent(r->stop); WaitForSingleObject(r->thread, 5000); CloseHandle(r->thread); CloseHandle(r->stop); raise_all(r->pid); for (int i = 0; i < r->vols; i++) IChannelAudioVolume_Release(r->vol[i]); *r = (Run){0}; }
static void devices(IMMDeviceEnumerator *en, wchar_t *def) {
    IMMDevice *d = NULL; IMMDeviceCollection *col = NULL; UINT n = 0; LPWSTR s; def[0] = 0;
    if (SUCCEEDED(IMMDeviceEnumerator_GetDefaultAudioEndpoint(en, eRender, eMultimedia, &d))) { if (SUCCEEDED(IMMDevice_GetId(d, &s))) { wcsncpy_s(def, 300, s, _TRUNCATE); CoTaskMemFree(s); } IMMDevice_Release(d); }
    for (int i = 0; i < DevN; i++) Dev[i].seen = 0;
    if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(en, eRender, DEVICE_STATE_ACTIVE, &col))) IMMDeviceCollection_GetCount(col, &n);
    for (UINT i = 0; i < n; i++) {
        if (FAILED(IMMDeviceCollection_Item(col, i, &d))) continue;
        if (SUCCEEDED(IMMDevice_GetId(d, &s))) {
            int k = 0; while (k < DevN && wcscmp(Dev[k].key, s)) k++;
            if (k == DevN && k < 24 && SUCCEEDED(IMMDevice_Activate(d, &FX_IManager2, CLSCTX_ALL, NULL, (void **)&Dev[k].m))) { wcsncpy_s(Dev[k].key, 300, s, _TRUNCATE); IAudioSessionManager2_RegisterSessionNotification(Dev[k].m, (IAudioSessionNotification *)(void *)&notify); DevN++; }
            if (k < DevN) Dev[k].seen = 1;
            CoTaskMemFree(s);
        }
        IMMDevice_Release(d);
    }
    if (col) IMMDeviceCollection_Release(col);
    for (int i = DevN - 1; i >= 0; i--) if (!Dev[i].seen) { IAudioSessionManager2_UnregisterSessionNotification(Dev[i].m, (IAudioSessionNotification *)(void *)&notify); IAudioSessionManager2_Release(Dev[i].m); Dev[i] = Dev[--DevN]; }
}
static Run *run_of(DWORD pid) { for (int i = 0; i < MAX_RUN; i++) if (R[i].used && R[i].pid == pid) return &R[i]; return NULL; }
static void pass(IMMDeviceEnumerator *en, int stopping) {
    static struct { DWORD pid; uint32_t app; } want[32]; int wn = 0; wchar_t def[300], file[128]; DWORD me = GetCurrentProcessId(); LONG seen = opened;
    for (int i = LowN - 1; i >= 0; i--) if (Low[i].proc && WaitForSingleObject(Low[i].proc, 0) == WAIT_OBJECT_0) { raise_all(Low[i].pid); i = LowN; mending = 5; } // the program ended
    if (mending > 0) { mending--; mend(); }
    devices(en, def);
    for (int k = 0; k < DevN; k++) {
        IAudioSessionEnumerator *e = NULL; int n = 0; if (FAILED(IAudioSessionManager2_GetSessionEnumerator(Dev[k].m, &e))) continue;
        IAudioSessionEnumerator_GetCount(e, &n);
        for (int i = 0; i < n; i++) {
            IAudioSessionControl *c = NULL; IAudioSessionControl2 *c2 = NULL; IChannelAudioVolume *v = NULL; AudioSessionState st = AudioSessionStateExpired; DWORD pid = 0; float at = 1;
            if (FAILED(IAudioSessionEnumerator_GetSession(e, i, &c))) continue;
            IAudioSessionControl_GetState(c, &st);
            if (st != AudioSessionStateExpired && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &FX_IControl2, (void **)&c2)) && SUCCEEDED(IAudioSessionControl2_GetProcessId(c2, &pid)) && pid && pid != me
                && IAudioSessionControl2_IsSystemSoundsSession(c2) != S_OK && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &FX_IChannels, (void **)&v)) && SUCCEEDED(IChannelAudioVolume_GetChannelVolume(v, 0, &at))) {
                uint32_t app = audio_app(pid, file); int low = fabsf(at - DUCK) < DUCK / 100;
                EnterCriticalSection(&cs); Fx *f = app ? fx_of(app) : NULL; int on = f && f->on && f->bad < 3 && !stopping; LeaveCriticalSection(&cs);
                Run *r = run_of(pid);
                if (!on) { if (low && !r) level(v, 1); } // left over from an app that was killed
                else {
                    int had = 0; for (int j = 0; j < wn; j++) had |= want[j].pid == pid;
                    if (!had && wn < 32) { want[wn].pid = pid; want[wn++].app = app; }
                    if (r && r->ready && !r->dead) {
                        int held = 0; for (int j = 0; j < LowN; j++) { IUnknown *a = NULL, *b = NULL; if (Low[j].pid != pid) continue; IChannelAudioVolume_QueryInterface(Low[j].v, &FX_IUnknown, (void **)&a); IChannelAudioVolume_QueryInterface(v, &FX_IUnknown, (void **)&b); held |= a == b; if (a) IUnknown_Release(a); if (b) IUnknown_Release(b); }
                        if (!low) { InterlockedExchange(&r->ducked, 0); if (held) level(v, DUCK); }
                        if (!held) lowered(r, v);
                    } else if (low && !r) level(v, 1);
                }
            }
            if (v) IChannelAudioVolume_Release(v); if (c2) IAudioSessionControl2_Release(c2); IAudioSessionControl_Release(c);
        }
        IAudioSessionEnumerator_Release(e);
    }
    for (int i = 0; i < MAX_RUN; i++) if (R[i].used) {
        int keep = 0; wchar_t key[300]; for (int j = 0; j < wn; j++) keep |= want[j].pid == R[i].pid;
        if (keep && !audio_route(R[i].pid, key)) wcscpy_s(key, 300, def);
        if (R[i].dead) { EnterCriticalSection(&cs); Fx *f = fx_of(R[i].app); if (f && GetTickCount64() - R[i].born < 5000) f->bad++; LeaveCriticalSection(&cs); halt(&R[i]); continue; }
        if (!keep || wcscmp(key, R[i].out)) { halt(&R[i]); if (keep) SetEvent(wake); continue; }
        if (R[i].ready && !R[i].ducked && seen == opened) { R[i].ducked_at = GetTickCount64(); MemoryBarrier(); InterlockedExchange(&R[i].ducked, 1); }
    }
    for (int j = 0; j < wn; j++) if (!run_of(want[j].pid)) for (int i = 0; i < MAX_RUN; i++) if (!R[i].used) {
        Run *r = &R[i]; *r = (Run){ .used = 1, .app = want[j].app, .pid = want[j].pid, .born = GetTickCount64() }; if (!audio_route(r->pid, r->out)) wcscpy_s(r->out, 300, def);
        r->stop = CreateEventW(NULL, TRUE, FALSE, NULL); r->thread = CreateThread(NULL, 0, engine, r, 0, NULL); if (!r->thread) { CloseHandle(r->stop); *r = (Run){0}; }
        break;
    }
}
static DWORD WINAPI keep(void *arg) {
    (void)arg; IMMDeviceEnumerator *en = NULL; CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(&FX_Enumerator, NULL, CLSCTX_ALL, &FX_IEnumerator, (void **)&en))) return 1;
    while (!quit) { pass(en, 0); int fresh = 0; for (int i = 0; i < MAX_RUN; i++) fresh |= R[i].used && !R[i].ducked; WaitForSingleObject(wake, fresh ? 60 : 1000); }
    pass(en, 1); raise_all(0); mend();
    for (int i = 0; i < DevN; i++) { IAudioSessionManager2_UnregisterSessionNotification(Dev[i].m, (IAudioSessionNotification *)(void *)&notify); IAudioSessionManager2_Release(Dev[i].m); }
    DevN = 0; IMMDeviceEnumerator_Release(en); return 0;
}
void fx_start(void) { wake = CreateEventW(NULL, FALSE, FALSE, NULL); keeper = CreateThread(NULL, 0, keep, NULL, 0, NULL); }
void fx_init(void) { InitializeCriticalSection(&cs); }
void fx_stop(void) { if (!keeper || InterlockedExchange(&quit, 1)) return; SetEvent(wake); WaitForSingleObject(keeper, 4000); } // puts every volume back
