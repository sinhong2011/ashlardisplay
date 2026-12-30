// Exercise the worker's scheduling and callbacks without opening any audio device.
#include "../native/audio.c"
#include <assert.h>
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

int main(void) {
    InitializeCriticalSection(&W.cs);
    W.wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    volume_event = CreateEventW(NULL, FALSE, FALSE, NULL);
    assert(W.wake && volume_event);
    assert(scan_delay(0, 1, 0) == INFINITE);
    assert(scan_delay(0, 0, 0) == 4000);
    assert(scan_delay(1, 1, 1) == 4000);
    assert(scan_delay(1, 1, 0) == 60000);
    assert(meter_delay(0, 1, 1) == INFINITE);
    assert(meter_delay(1, 0, 1) == INFINITE);
    assert(meter_delay(1, 1, 0) == 500);
    assert(meter_delay(1, 1, 1) == 100);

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
    CloseHandle(volume_event);
    CloseHandle(W.wake);
    DeleteCriticalSection(&W.cs);
    puts("Audio idle, independent viewers, event wakeups and meter decay passed");
    return 0;
}
