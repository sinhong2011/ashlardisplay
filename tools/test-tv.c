// Loopback test client. Run with tools/test-tv.py, never contacts a real TV.
#include <assert.h>
#include "../plugins/lgtv/lgtv.c"

static DWORD WINAPI reader(void *arg) {
    char data[65536];
    return tv_receive(arg, data, sizeof data) && strlen(data) == 32770 &&
           !strncmp(data, "ok", 2) && data[32769] == 'x';
}

int main(int argc, char **argv) {
    assert(argc == 3);
    WSADATA wd;
    assert(!WSAStartup(MAKEWORD(2, 2), &wd));
    InitializeCriticalSection(&tx);
    USHORT port = (USHORT)atoi(argv[1]);
    InitializeCriticalSection(&W.cs);
    wcscpy_s(ip, 48, L"127.0.0.1");
    int result = TV_OFFLINE;
    wcscpy_s(pin, 65, L"mismatch");
    assert(!dial_port(ip, port, "/remote", 0, &result) && result == TV_CERT);
    assert(strlen(argv[2]) == 64);
    for (int i = 0; i < 64; i++) pin[i] = argv[2][i];
    assert(!tv_upgrade(NULL, ip, port, "/remote\r\nInjected: 1"));
    TvSocket *s = dial_port(ip, port, "/remote", 0, &result);
    assert(s);
    HANDLE t = CreateThread(NULL, 0, reader, s, 0, NULL);
    assert(t);
    Sleep(100);
    EnterCriticalSection(&tx);
    assert(tv_send(s, "test"));
    LeaveCriticalSection(&tx);
    DWORD code;
    assert(WaitForSingleObject(t, 5000) == WAIT_OBJECT_0 && GetExitCodeThread(t, &code) && code == 1);
    CloseHandle(t);
    t = CreateThread(NULL, 0, reader, s, 0, NULL);
    Sleep(100);
    EnterCriticalSection(&tx);
    tv_interrupt(s);
    LeaveCriticalSection(&tx);
    assert(WaitForSingleObject(t, 1000) == WAIT_OBJECT_0 && GetExitCodeThread(t, &code) && code == 0);
    CloseHandle(t);
    tv_close(s);
    DeleteCriticalSection(&W.cs);
    DeleteCriticalSection(&tx);
    WSACleanup();
    puts("LG TV transport OK");
    return 0;
}
