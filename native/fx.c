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
#include "eq_dsp.h"
#ifdef ASH_EXPERIMENTAL_HOSTS
#include "eq_host.h"
#endif
#define MAX_FX 48
#define MAX_RUN 8
#define RING 2400                                   // 50 ms of scratch space, not a prefill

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
    volatile LONG ready, dead, ducked, verified;
    ULONGLONG ducked_at, born;
    SRWLOCK lock; IChannelAudioVolume *vol[8]; int vols; // its streams, for the engine to check
} Run;
static CRITICAL_SECTION cs; static HANDLE wake, keeper; static volatile LONG quit;
static volatile LONG rebind;
void fx_devices_changed(void) { InterlockedExchange(&rebind, 1); if (wake) SetEvent(wake); }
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
    LeaveCriticalSection(&cs); if (wake) SetEvent(wake);
}

static int needs_processing(const Fx *f) {
    if (!f || !f->on || f->bad >= 3) return 0;
    if (f->boost) return 1;
    for (int i = 0; i < BANDS; i++) if (f->band[i] != 50) return 1;
    return 0;
}

#ifdef ASH_EXPERIMENTAL_HOSTS
// Publish one atomic snapshot to an opted-in player or virtual render tap.
// No bridge or driver dependency in the ordinary playback path.
static int publish_inline(DWORD pid, const wchar_t *file, const wchar_t *endpoint, LONG64 value, int direct) {
    wchar_t name[64];
    eq_host_name(name, pid);
    HANDLE mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
    int edge = !_wcsicmp(file, L"msedge");
    int browser = !mapping && (edge || !_wcsicmp(file, L"chrome"));
    if (browser && !portable) {
        wchar_t route[384];
        if (eq_virtual_name(route, edge, endpoint))
            mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, route);
        if (mapping) browser = 0;
    }
    if (browser) {
        eq_browser_name(name, edge, 0);
        mapping = OpenFileMappingW(FILE_MAP_WRITE, FALSE, name);
    }
    if (!mapping) return 0;
    int requested = !browser;
    if (browser) {
        // Wait for the browser graph to be ready before retiring loopback.
        eq_browser_name(name, edge, 1);
        HANDLE playing = OpenEventW(SYNCHRONIZE, FALSE, name);
        if (playing) {
            CloseHandle(playing);
            requested = 1;
            if (direct && value) value |= EQ_BROWSER_READY;
        }
    }
    LONG64 *slot = MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, sizeof *slot);
    int handled = requested && slot != NULL;
    if (slot) {
        InterlockedExchange64(slot, value);
        UnmapViewOfFile(slot);
    }
    CloseHandle(mapping);
    return handled;
}
#endif

// ---- one program's capture and playback
// The completion callback may still be returning after it signals the event.
// Let COM keep it alive until the last release, including on timeout.
typedef struct { void **v; HANDLE done; volatile LONG refs; } Waiter;
static ULONG STDMETHODCALLTYPE wait_add(void *t) { return InterlockedIncrement(&((Waiter *)t)->refs); }
static ULONG STDMETHODCALLTYPE wait_release(void *t) {
    Waiter *w = t;
    LONG refs = InterlockedDecrement(&w->refs);
    if (!refs) { CloseHandle(w->done); free(w); }
    return refs;
}
static HRESULT STDMETHODCALLTYPE w_qi(void *t, REFIID i, void **o) { if (IsEqualGUID(i, &FX_IUnknown) || IsEqualGUID(i, &FX_IAgile) || IsEqualGUID(i, &FX_IDone)) { *o = t; wait_add(t); return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE w_ref(void *t) { (void)t; return 1; }
static HRESULT STDMETHODCALLTYPE w_done(void *t, void *op) { (void)op; SetEvent(((Waiter *)t)->done); return S_OK; }
static IAudioClient *hear(DWORD pid) {
    static void *V[] = { w_qi, wait_add, wait_release, w_done };
    Waiter *w = calloc(1, sizeof *w); IAudioClient *c = NULL; if (!w) return NULL;
    w->v = V; w->refs = 1; w->done = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!w->done) { free(w); return NULL; }
    AUDIOCLIENT_ACTIVATION_PARAMS a = { .ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK }; a.ProcessLoopbackParams.TargetProcessId = pid; a.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
    PROPVARIANT p = {0}; p.vt = VT_BLOB; p.blob.cbSize = sizeof a; p.blob.pBlobData = (BYTE *)&a;
    IActivateAudioInterfaceAsyncOperation *op = NULL; IUnknown *u = NULL; HRESULT h = E_FAIL;
    if (SUCCEEDED(ActivateAudioInterfaceAsync(VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK, &FX_IClient, &p, (IActivateAudioInterfaceCompletionHandler *)(void *)w, &op))) {
        if (WaitForSingleObject(w->done, 3000) == WAIT_OBJECT_0 &&
            SUCCEEDED(IActivateAudioInterfaceAsyncOperation_GetActivateResult(op, &h, &u)) && SUCCEEDED(h))
            c = (IAudioClient *)(void *)u;
        IActivateAudioInterfaceAsyncOperation_Release(op);
    }
    wait_release(w);
    return c;
}
// How loud a quiet sound is says nothing about whether it was turned down, so ask Windows for each packet.
static int all_low(Run *r) {
    int ok; float at; AcquireSRWLockShared(&r->lock);
    ok = r->vols > 0;
    for (int i = 0; i < r->vols; i++) if (FAILED(IChannelAudioVolume_GetChannelVolume(r->vol[i], 0, &at)) || !(at <= DUCK * 1.02f)) ok = 0;
    ReleaseSRWLockShared(&r->lock); return ok;
}
// Use a shorter shared period when the endpoint accepts our native float format.
// Re-activate on failure: an unsuccessful initialization can leave a client unusable.
static IAudioClient *render_client(IMMDevice *d, const WAVEFORMATEX *fmt) {
    static const GUID client3 = {0x7ed4ee07,0x8e67,0x4cd4,{0x8c,0x1a,0x2b,0x7a,0x59,0x87,0xad,0x42}};
    IAudioClient3 *fast = NULL;
    if (SUCCEEDED(IMMDevice_Activate(d, &client3, CLSCTX_ALL, NULL, (void **)&fast))) {
        UINT32 normal, step, min_frames, max_frames, capacity;
        if (SUCCEEDED(IAudioClient3_GetSharedModeEnginePeriod(fast, fmt, &normal, &step, &min_frames, &max_frames)) &&
            min_frames && min_frames <= normal &&
            SUCCEEDED(IAudioClient3_InitializeSharedAudioStream(fast, 0, min_frames, fmt, NULL)) &&
            // Capture wakes every 10 ms even when the render period is shorter.
            SUCCEEDED(IAudioClient3_GetBufferSize(fast, &capacity)) && capacity >= RATE / 100)
            return (IAudioClient *)fast;
        IAudioClient3_Release(fast);
    }
    IAudioClient *out = NULL;
    if (FAILED(IMMDevice_Activate(d, &FX_IClient, CLSCTX_ALL, NULL, (void **)&out))) return NULL;
    if (FAILED(IAudioClient_Initialize(out, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 200000, 0, fmt, NULL))) {
        IAudioClient_Release(out);
        return NULL;
    }
    return out;
}
static DWORD WINAPI engine(void *arg) {
    SetThreadDescription(GetCurrentThread(), L"Ashlar.EQ stream");
    Run *r = arg; const WAVEFORMATEX fmt = { WAVE_FORMAT_IEEE_FLOAT, 2, RATE, RATE * 8, 8, 32, 0 };
    IMMDeviceEnumerator *en = NULL; IMMDevice *d = NULL; IAudioClient *in = NULL, *out = NULL; IAudioCaptureClient *cap = NULL; IAudioRenderClient *ren = NULL;
    HANDLE ev = CreateEventW(NULL, FALSE, FALSE, NULL); UINT32 room = 0; DWORD task = 0; HANDLE mm = NULL;
    float *ring = malloc(RING * 8), *tmp = malloc(RING * 8); UINT32 head = 0, held = 0; LONG rev = -1;
    Shape s = { .limit = 1, .gain = 1 / DUCK }; CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (!ring || !tmp || FAILED(CoCreateInstance(&FX_Enumerator, NULL, CLSCTX_ALL, &FX_IEnumerator, (void **)&en)) || FAILED(IMMDeviceEnumerator_GetDevice(en, r->out, &d))) goto end;
    if (!(out = render_client(d, &fmt))) goto end;
    if (FAILED(IAudioClient_GetService(out, &FX_IRender, (void **)&ren)) || FAILED(IAudioClient_GetBufferSize(out, &room))) goto end;
    if (!(in = hear(r->pid)) || FAILED(IAudioClient_Initialize(in, AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM, 0, 0, &fmt, NULL))) goto end;
    if (FAILED(IAudioClient_SetEventHandle(in, ev)) || FAILED(IAudioClient_GetService(in, &FX_ICapture, (void **)&cap)) || FAILED(IAudioClient_Start(in)) || FAILED(IAudioClient_Start(out))) goto end;
    mm = AvSetMmThreadCharacteristicsW(L"Pro Audio", &task);
    if (!mm) mm = AvSetMmThreadCharacteristicsW(L"Audio", &task);
    InterlockedExchange(&r->ready, 1);
    SetEvent(wake);
    ULONGLONG shut_until = 0;
    for (HANDLE w[2] = { r->stop, ev }; WaitForMultipleObjects(2, w, FALSE, 20) != WAIT_OBJECT_0;) {
        // Never wait behind a settings write on the capture thread.
        if (TryEnterCriticalSection(&cs)) {
            Fx *f = fx_of(r->app);
            if (f && f->rev != rev) { rev = f->rev; tune(&s, f->band, f->boost, 1.0f / DUCK); }
            LeaveCriticalSection(&cs);
        }
        UINT32 n = 0, k; BYTE *b; DWORD fl; HRESULT h;
        while (SUCCEEDED(h = IAudioCaptureClient_GetNextPacketSize(cap, &n)) && n) {
            if (FAILED(h = IAudioCaptureClient_GetBuffer(cap, &b, &k, &fl, NULL, NULL))) break;
            UINT32 m = k > RING ? RING : k;
            if (fl & AUDCLNT_BUFFERFLAGS_SILENT) memset(tmp, 0, m * 8);
            else memcpy(tmp, b + (k - m) * 8, m * 8);
            if (FAILED(IAudioCaptureClient_ReleaseBuffer(cap, k))) goto end;
            float peak = 0; for (UINT32 i = 0; i < m * 2; i++) { float v = fabsf(tmp[i]); if (v > peak) peak = v; }
            ULONGLONG now = GetTickCount64(); int raw = peak > RAW || !all_low(r); if (raw) shut_until = now + 150; // not turned down, so it is heard as it is
            int open = rev >= 0 && r->ducked && r->verified == opened && now - r->ducked_at > 80 && now >= shut_until;
            if (!open) { memset(tmp, 0, m * 8); s.open = 0; if (raw) held = 0; } // also what led up to it, amplified but not played yet
            shape(&s, tmp, m, open);
            if (!open) { held = 0; continue; } // don't queue silence during the handoff
            // Let queued silence drain at speech pauses. Keep filter tails.
            if (!peak) {
                UINT32 i = 0;
                while (i < 2*m && fabsf(tmp[i]) < 1e-7f) i++;
                if (i == 2*m) continue;
            }
            if (held + m > RING) {
                head = (head + held + m - RING) % RING;
                held = RING - m;
            }
            UINT32 at = (head + held) % RING, first = m < RING-at ? m : RING-at;
            memcpy(ring + 2*at, tmp, first*8);
            if (first < m) memcpy(ring, tmp + 2*first, (m-first)*8);
            held += m;
        }
        UINT32 pad; if (FAILED(h) || FAILED(IAudioClient_GetCurrentPadding(out, &pad))) goto end;
        // Submit the first capture packet immediately. A fixed prefill adds a full
        // engine period after every underrun and can leave a short sound stranded.
        // Prefer a continuous signal to dropping samples during scheduling jitter.
        // Bound the queue at two capture blocks after a stall.
        const UINT32 target = RATE / 50;
        if (held + pad > target) {
            UINT32 cut = held + pad - target;
            if (cut > held) cut = held;
            head = (head + cut) % RING;
            held -= cut;
        }
        if (pad > room) goto end;
        UINT32 go = room - pad < held ? room - pad : held; if (!go) continue;
        if (FAILED(IAudioRenderClient_GetBuffer(ren, go, &b))) goto end;
        UINT32 first = go < RING-head ? go : RING-head;
        memcpy(b, ring + head*2, first*8);
        if (first < go) memcpy(b + first*8, ring, (go-first)*8);
        if (FAILED(IAudioRenderClient_ReleaseBuffer(ren, go, 0))) goto end;
        head = (head + go) % RING; held -= go;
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
    // Pause until rechecked, without restarting the full ducking guard on
    // unrelated sessions. A genuinely new loud channel still resets ducked.
    (void)t; (void)c; InterlockedIncrement(&opened);
    SetEvent(wake); return S_OK;
}
static void *NV[] = { n_qi, w_ref, w_ref, n_new }; static void *notify = NV;
static struct { wchar_t key[300]; IAudioSessionManager2 *m; int seen; } Dev[24]; static int DevN;
static int retry;
static void detach_devices(void) {
    while (DevN) {
        IAudioSessionManager2 *m = Dev[--DevN].m;
        IAudioSessionManager2_UnregisterSessionNotification(m, (IAudioSessionNotification *)(void *)&notify);
        IAudioSessionManager2_Release(m);
    }
}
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
    if (SUCCEEDED(IMMDeviceEnumerator_EnumAudioEndpoints(en, eRender, DEVICE_STATE_ACTIVE, &col))) {
        if (FAILED(IMMDeviceCollection_GetCount(col, &n))) retry = 1;
    } else retry = 1;
    for (UINT i = 0; i < n; i++) {
        if (FAILED(IMMDeviceCollection_Item(col, i, &d))) { retry = 1; continue; }
        if (SUCCEEDED(IMMDevice_GetId(d, &s))) {
            int k = 0; while (k < DevN && wcscmp(Dev[k].key, s)) k++;
            if (k == DevN && k < 24 && SUCCEEDED(IMMDevice_Activate(d, &FX_IManager2, CLSCTX_ALL, NULL, (void **)&Dev[k].m))) {
                wcsncpy_s(Dev[k].key, 300, s, _TRUNCATE);
                if (FAILED(IAudioSessionManager2_RegisterSessionNotification(Dev[k].m, (IAudioSessionNotification *)(void *)&notify))) retry = 1;
                DevN++;
            }
            if (k < DevN) Dev[k].seen = 1;
            else retry = 1;
            CoTaskMemFree(s);
        } else retry = 1;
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
        IAudioSessionEnumerator *e = NULL; int n = 0;
        if (FAILED(IAudioSessionManager2_GetSessionEnumerator(Dev[k].m, &e))) { retry = 1; continue; }
        if (FAILED(IAudioSessionEnumerator_GetCount(e, &n))) retry = 1;
        for (int i = 0; i < n; i++) {
            IAudioSessionControl *c = NULL; IAudioSessionControl2 *c2 = NULL; IChannelAudioVolume *v = NULL; AudioSessionState st = AudioSessionStateExpired; DWORD pid = 0; float at = 1;
            if (FAILED(IAudioSessionEnumerator_GetSession(e, i, &c))) continue;
            IAudioSessionControl_GetState(c, &st);
            if (st != AudioSessionStateExpired && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &FX_IControl2, (void **)&c2)) && SUCCEEDED(IAudioSessionControl2_GetProcessId(c2, &pid)) && pid && pid != me
                && IAudioSessionControl2_IsSystemSoundsSession(c2) != S_OK && SUCCEEDED(IAudioSessionControl_QueryInterface(c, &FX_IChannels, (void **)&v)) && SUCCEEDED(IChannelAudioVolume_GetChannelVolume(v, 0, &at))) {
                uint32_t app = audio_app(pid, file); int low = fabsf(at - DUCK) < DUCK / 100;
                EnterCriticalSection(&cs);
                Fx *f = app ? fx_of(app) : NULL;
                int on = needs_processing(f) && !stopping;
#ifdef ASH_EXPERIMENTAL_HOSTS
                LONG64 settings = !stopping && f && f->on ? eq_pack(f->boost, f->band) : 0;
#endif
                LeaveCriticalSection(&cs);
                Run *r = run_of(pid);
#ifdef ASH_EXPERIMENTAL_HOSTS
                if (publish_inline(pid, file, Dev[k].key, settings, !r && !low)) on = 0;
                // Windows keeps inactive sessions on the old output after a
                // browser moves. Those must not restart process-wide loopback.
                if (on && !portable && st == AudioSessionStateInactive &&
                    (!_wcsicmp(file, L"chrome") || !_wcsicmp(file, L"msedge"))) {
                    wchar_t target[300];
                    if (audio_route(pid, target) && _wcsicmp(target, Dev[k].key)) on = 0;
                }
#endif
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
        if (R[i].dead) { EnterCriticalSection(&cs); Fx *f = fx_of(R[i].app); if (f && GetTickCount64() - R[i].born < 5000) f->bad++; LeaveCriticalSection(&cs); ui_dirty(); halt(&R[i]); continue; }
        if (!keep || wcscmp(key, R[i].out)) { halt(&R[i]); if (keep) SetEvent(wake); continue; }
        InterlockedExchange(&R[i].verified, seen);
        if (R[i].ready && !R[i].ducked && seen == opened) { R[i].ducked_at = GetTickCount64(); MemoryBarrier(); InterlockedExchange(&R[i].ducked, 1); }
    }
    for (int j = 0; j < wn; j++) if (!run_of(want[j].pid)) for (int i = 0; i < MAX_RUN; i++) if (!R[i].used) {
        Run *r = &R[i]; *r = (Run){ .used = 1, .app = want[j].app, .pid = want[j].pid, .born = GetTickCount64() }; if (!audio_route(r->pid, r->out)) wcscpy_s(r->out, 300, def);
        r->stop = CreateEventW(NULL, TRUE, FALSE, NULL); r->thread = CreateThread(NULL, 0, engine, r, 0, NULL); if (!r->thread) { CloseHandle(r->stop); *r = (Run){0}; retry = 1; }
        break;
    }
}
static DWORD WINAPI keep(void *arg) {
    (void)arg; IMMDeviceEnumerator *en = NULL;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.EQ");
    if (FAILED(CoInitializeEx(NULL, COINIT_MULTITHREADED))) return 1;
    if (FAILED(CoCreateInstance(&FX_Enumerator, NULL, CLSCTX_ALL, &FX_IEnumerator, (void **)&en))) { CoUninitialize(); return 1; }
    while (!quit) {
        if (InterlockedExchange(&rebind, 0) || retry) detach_devices();
        retry = 0;
        pass(en, 0);
        // New sessions, device changes and EQ edits signal wake. Keep the
        // watchdog while processing or restoring channels, even with the UI hidden.
        DWORD delay = (retry || mending || LowN) ? 1000 : INFINITE;
        for (int i = 0; i < MAX_RUN; i++) if (R[i].used) {
            delay = R[i].ducked ? 1000 : 60;
            if (!R[i].ducked) break;
        }
        WaitForSingleObject(wake, delay);
    }
    pass(en, 1); raise_all(0); mend();
    detach_devices(); IMMDeviceEnumerator_Release(en); CoUninitialize(); return 0;
}
void fx_start(void) { wake = CreateEventW(NULL, FALSE, FALSE, NULL); keeper = CreateThread(NULL, 0, keep, NULL, 0, NULL); }
void fx_init(void) { InitializeCriticalSection(&cs); }
void fx_stop(void) { if (!keeper || InterlockedExchange(&quit, 1)) return; SetEvent(wake); WaitForSingleObject(keeper, 4000); } // puts every volume back
