// An isolated loopback SDK server. No OpenRGB installation or RAM hardware required.
#include <assert.h>
static unsigned short test_port;
#define RGB_PORT test_port
#include "../plugins/ram/ram.c"

static HANDLE saved;
static void get_setting(void *ctx, const wchar_t *key, wchar_t *out, uint32_t cap) {
    (void)ctx; (void)key; (void)cap;
    out[0] = 0;
}
static void put_setting(void *ctx, const wchar_t *key, const wchar_t *value) {
    (void)ctx; (void)value;
    if (!wcscmp(key, L"reverse")) SetEvent(saved);
}
static int readable(SOCKET s, int ms) {
    fd_set fds; FD_ZERO(&fds); FD_SET(s, &fds);
    struct timeval t = { ms / 1000, ms % 1000 * 1000 };
    int n = select(0, &fds, NULL, NULL, &t);
    assert(n >= 0);
    return n;
}
static uint32_t expect(SOCKET s, uint32_t type) {
    uint32_t h[4], rgb = 0; char body[256];
    assert(readable(s, 4000));
    assert(recv_all(s, h, sizeof h));
    assert(h[0] == 0x4247524fu && h[2] == type && h[3] <= sizeof body);
    assert(recv_all(s, body, (int)h[3]));
    if (type == PK_LEDS) {
        assert(h[3] == 10);
        memcpy(&rgb, body + 6, 4);
    }
    return rgb;
}
static void expect_dark(SOCKET s) {
    // A frame may already have been in flight when the lights were switched off.
    for (int i = 0; i < 10; i++) if (!expect(s, PK_LEDS)) return;
    assert(0 && "lights did not turn off");
}
static void inventory(SOCKET s, uint32_t count) {
    expect(s, PK_COUNT);
    assert(packet(s, 0, PK_COUNT, &count, sizeof count));
    if (!count) return;
    expect(s, PK_DATA);
    // Protocol 0: empty metadata, one LED and one initial colour.
    // One LED descriptor (empty name + 4 bytes) precedes the colour count.
    uint8_t data[40] = { [0] = 40, [4] = DEVICE_DRAM, [26] = 1, [34] = 1 };
    assert(packet(s, 0, PK_DATA, data, sizeof data));
}
static SOCKET connect_client(SOCKET listener) {
    assert(readable(listener, 5000));
    SOCKET s = accept(listener, NULL, NULL);
    assert(s != INVALID_SOCKET);
    DWORD ms = 4000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&ms, sizeof ms);
    expect(s, PK_NAME);
    return s;
}
int main(void) {
    WSADATA wd;
    assert(!WSAStartup(MAKEWORD(2, 2), &wd));
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    SOCKADDR_IN a = { .sin_family = AF_INET };
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    assert(bind(listener, (SOCKADDR *)&a, sizeof a) == 0);
    int len = sizeof a;
    assert(!getsockname(listener, (SOCKADDR *)&a, &len));
    test_port = ntohs(a.sin_port);
    assert(!listen(listener, 1));
    saved = CreateEventW(NULL, FALSE, FALSE, NULL);
    AshHost h = { .abi = ASH_PLUGIN_ABI, .get = get_setting, .set = put_setting };
    const AshPlugin *p = ash_plugin(ASH_PLUGIN_ABI);
    assert(p->start(&h));
    SOCKET s = connect_client(listener);
    inventory(s, 0);
    // Split a notification across two reads.
    uint32_t notice[] = { 0x4247524fu, 0, PK_LIST_CHANGED, 0 };
    assert(send_all(s, notice, 8));
    Sleep(30);
    assert(send_all(s, notice + 2, 8));
    inventory(s, 1);
    p->set(I_COLOR, 0x112233);
    expect(s, PK_CUSTOM); assert(expect(s, PK_LEDS) == 0x332211);
    assert(WaitForSingleObject(saved, 2000) == WAIT_OBJECT_0);
    assert(!readable(s, 150));
    p->set(I_ON, 0);
    expect_dark(s);
    for (int effect = 1; effect <= 4; effect++) for (int palette = 0; palette < 6; palette++) {
        p->set(I_EFFECT, effect);
        p->set(I_PALETTE, palette);
        p->set(I_ON, 1);
        uint32_t first = 0;
        for (int i = 0; i < 5 && !first; i++) first = expect(s, PK_LEDS);
        assert(first && expect(s, PK_LEDS));
        p->set(I_ON, 0);
        expect_dark(s);
    }
    assert(!readable(s, 200));
    p->event(ASH_EV_RESUME);
    inventory(s, 1);
    expect(s, PK_CUSTOM); expect_dark(s);
    closesocket(s);
    s = connect_client(listener);
    inventory(s, 1);
    expect(s, PK_CUSTOM); expect_dark(s);
    assert(!readable(s, 150));
    assert(p->stop(2000));
    closesocket(s); closesocket(listener); CloseHandle(saved); WSACleanup();
    puts("RAM lights: notices, settings, 24 lighting combinations, resume, reconnect and idle stop passed");
}
