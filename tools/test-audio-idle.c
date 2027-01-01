// Exercise the worker's scheduling and callbacks without opening any audio device.
#include "../native/audio.c"
#include <assert.h>
void ui_dirty(void) {}
volatile LONG g_stop;
int fx_get(uint32_t id, int f) { return 0; }
void fx_set(uint32_t id, int f, int v) { abort(); }
void fx_devices_changed(void) { abort(); }
void pic_want(uint32_t id, DWORD pid) { abort(); }
uint32_t ash_hash(const wchar_t *text) { abort(); }
int ash_utf8(const wchar_t *s, uint8_t *out, size_t capacity) { abort(); }

static int signalled(HANDLE event) { return WaitForSingleObject(event, 0) == WAIT_OBJECT_0; }
static float peak;
static HRESULT STDMETHODCALLTYPE meter_peak(IAudioMeterInformation *p, float *value) {
    *value = peak;
    return S_OK;
}

// Exercise worker writes with two sessions belonging to the same application.
static int writes, replace, fail_write;
static float actual;
static HRESULT STDMETHODCALLTYPE set_level(ISimpleAudioVolume *p, float value, LPCGUID source) {
    assert(IsEqualGUID(source, &own_change));
    if (fail_write) return E_FAIL;
    writes++;
    actual = value;
    if (replace) { replace = 0; audio_set(K_APP, 7, A_VOL, 83); }
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE get_level(ISimpleAudioVolume *p, float *value) {
    *value = actual;
    return S_OK;
}
static HRESULT STDMETHODCALLTYPE get_mute(ISimpleAudioVolume *p, BOOL *value) {
    *value = FALSE;
    return S_OK;
}
static void test_writes(void) {
    ISimpleAudioVolumeVtbl vt = { .SetMasterVolume = set_level, .GetMasterVolume = get_level, .GetMute = get_mute };
    ISimpleAudioVolume first = { &vt }, second = { &vt };
    Ap[0] = (Item){ .id = 7 };
    AN = 1;
    targets[0] = (Target){ K_APP, 7, NULL, &first };
    targets[1] = (Target){ K_APP, 7, NULL, &second };
    target_n = 2;
    write_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    audio_set(K_APP, 7, A_VOL, 22);
    audio_set(K_APP, 7, A_VOL, 45);
    assert(signalled(write_event) && !signalled(W.wake));
    replace = 1;
    assert(write_volume() && writes == 2 && to_pct(actual) == 45);
    assert(QN == 1 && Q[0].vol == 83 && signalled(write_event));
    assert(write_volume() && writes == 4 && !QN && Ap[0].vol == 83);
    fail_write = 1;
    audio_set(K_APP, 7, A_VOL, 16);
    assert(!write_volume() && QN && Q[0].vol == 16);
    fail_write = 0;
    audio_set(K_APP, 7, A_OUT, 2);
    assert(!write_volume() && QN && Q[0].out == 2 && writes == 4);
    QN = AN = target_n = 0;
    CloseHandle(write_event);
    write_event = NULL;
}

int main(void) {
    InitializeCriticalSection(&W.cs);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    volume_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    assert(W.wake && volume_event);
    assert(scan_delay(0, 1, 0) == INFINITE);
    assert(scan_delay(0, 0, 0) == 4000);
    assert(scan_delay(1, 1, 1) == 4000);
    assert(scan_delay(1, 1, 0) == 180000);
    assert(meter_delay(0, 1, 1) == INFINITE);
    assert(meter_delay(1, 0, 1) == INFINITE);
    assert(meter_delay(1, 1, PAUSE_MS) == 500);
    assert(meter_delay(1, 1, 1) == 100);

    assert(meter_delay(1, 1, 5000) == 1000);
    assert(meter_delay(1, 1, 30000) == 2000);
    audio_panel_watch(1);
    assert(signalled(W.wake));
    audio_panel_watch(1);
    assert(!signalled(W.wake));
    audio_watch(1);
    audio_panel_watch(0);
    assert(watch && !panel_watch && signalled(W.wake));
    audio_watch(0);
    assert(!watch && !panel_watch && signalled(W.wake));

    IAudioSessionNotification_OnSessionCreated(&created_sink, NULL);
    assert(signalled(W.wake));
    IAudioSessionEvents_OnStateChanged(&session_sink, AudioSessionStateActive);
    assert(signalled(W.wake));
    IAudioSessionEvents_OnSimpleVolumeChanged(&session_sink, .3f, FALSE, &own_change);
    assert(!signalled(W.wake));
    IAudioSessionEvents_OnSimpleVolumeChanged(&session_sink, .5f, FALSE, NULL);
    assert(signalled(W.wake));
    IAudioEndpointVolumeCallback_OnNotify(&volume_sink, NULL);
    assert(signalled(volume_event) && !signalled(W.wake));
    IAudioEndpointVolumeCallback_OnNotify(&extra_volume_sink, NULL);
    assert(signalled(W.wake) && !signalled(volume_event));

    IAudioMeterInformationVtbl v = {.GetPeakValue = meter_peak};
    IAudioMeterInformation m = {&v};
    meter_add(&m, K_DEVICE, 4, 5);
    assert(!meters_read() && !heard(K_DEVICE, 4, 0));
    peak = .25f;
    assert(meters_read() && heard(K_DEVICE, 4, 0) > 0);
    peak = 0;
    assert(!meters_read() && heard(K_DEVICE, 4, 0) > 0);
    Hd[0].at -= PAUSE_MS;
    assert(!heard(K_DEVICE, 4, 0));
    test_writes();
    CloseHandle(volume_event);
    CloseHandle(W.wake);
    DeleteCriticalSection(&W.cs);
    puts("Audio idle, independent viewers, event wakeups and meter decay passed");
    return 0;
}
