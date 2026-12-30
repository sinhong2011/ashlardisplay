// Interactive HDR test. Run in a clean directory. Uses Explorer's actual icon,
// production hover, hook, scroll handler and HDR overlay. No generated input.
#include "../native/tray.c"

static FILE *report;
static uint32_t primary;
static int state, initial, quiet;
static ULONGLONG deadline;
static const wchar_t *result = L"Incomplete. No complete down/up/leave sequence was observed.";

static void note(const char *event, int value) {
    fprintf(report, "%llu %s %d\n", GetTickCount64(), event, value);
    fflush(report);
}

static int at_icon(void) {
    NOTIFYICONIDENTIFIER ni = { .cbSize = sizeof ni, .hWnd = tray, .uID = nid.uID };
    RECT r;
    POINT p;
    return Shell_NotifyIconGetRect(&ni, &r) == S_OK && GetCursorPos(&p) && PtInRect(&r, p);
}

static int alpha(void) {
    BYTE a = 0;
    DWORD flags = 0;
    EnterCriticalSection(&dim_cs);
    for (int i = 0; i < dim_n; i++) if (dims[i].id == primary && dims[i].h[0])
        GetLayeredWindowAttributes(dims[i].h[0], NULL, &a, &flags);
    LeaveCriticalSection(&dim_cs);
    return a;
}

static int valid_target(void) {
    return primary && display_primary() == primary && display_get(primary, D_HDR) == 1;
}

static LRESULT CALLBACK observe(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_CLOSE || msg == WM_DISPLAYCHANGE || (msg == WM_TRAY && lp == WM_RBUTTONUP)) {
        PostQuitMessage(1);
        return 0;
    }
    if (msg == WM_TIMER && wp == 10) {
        if (GetTickCount64() >= deadline || !valid_target()) PostQuitMessage(1);
        return 0;
    }
    // Only forward the events needed for this test. Don't open the panel or
    // register hotkeys. All hook and wheel handling stays in the shipping code.
    if (msg == WM_TRAY && lp == WM_MOUSEMOVE) {
        int armed = wheel_hook != NULL;
        proc(h, msg, wp, lp);
        if (!armed && wheel_hook && at_icon()) {
            note("Explorer-hover", slots[0].value);
            if (!state && slots[0].value == 98) state = 1;
        }
        return 0;
    }
    if (msg == WM_SCROLL_ICON) {
        if (!valid_target()) { PostQuitMessage(1); return 0; }
        int before = display_get(primary, D_LEVEL);
        proc(h, msg, wp, lp);
        int after = display_get(primary, D_LEVEL);
        note("wheel-delta", (int)wp);
        note("brightness", after);
        if (after < 96 || after > 99) { PostQuitMessage(1); return 0; }
        if (state == 1 && (int)wp < 0 && before == 98 && after == 97) state = 2;
        else if (state == 3 && (int)wp > 0 && before == 97 && after == 98) state = 4;
        else if (before != after) state = after == 98 && wheel_hook ? 1 : 0;
        return 0;
    }
    if (msg == WM_DIM || msg == WM_LEVEL || (msg == WM_TIMER && (wp == 1 || wp == 4 || wp == 6))) {
        proc(h, msg, wp, lp);
        if ((state == 2 || state == 4) && slots[0].value == (state == 2 ? 97 : 98)
            && alpha() == (100 - slots[0].value) * 255 / 100) {
            note("icon", slots[0].value);
            note("overlay-alpha", alpha());
            state++;
        }
        if (state == 5 && msg == WM_TIMER && wp == 4 && !wheel_hook && !at_icon()) {
            state = 6;
            note("hook-after-leave", 0);
            PostQuitMessage(0);
        }
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int main(int argc, char **argv) {
    quiet = argc == 2 && !strcmp(argv[1], "--quiet");
    portable = 1;
    wchar_t path[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, path, MAX_PATH);
    if (!len || len >= MAX_PATH || !wcsrchr(path, L'\\')) return 2;
    wchar_t *name = wcsrchr(path, L'\\') + 1;
    size_t room = MAX_PATH - (name - path);
    if (room < 40) return 2;
    wcscpy_s(name, room, L"settings.ini");
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return 2;
    swprintf_s(name, room, L"wheel-%lu.log", GetCurrentProcessId());
    report = _wfopen(path, L"wx");
    if (!report) return 2;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    tray_init();
    display_start();
    for (int i = 0; i < 100 && !(primary = display_primary()); i++) Sleep(50);
    if (!valid_target() || (initial = display_get(primary, D_LEVEL)) != 100) {
        result = L"Requires a primary HDR display starting at 100%.";
        goto done;
    }
    WNDCLASSW wc = { .lpfnWndProc = observe, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"AshlarWheelProbe" };
    WNDCLASSW dc = { .lpfnWndProc = DefWindowProcW, .hInstance = wc.hInstance, .lpszClassName = L"AshlarDisplayDim", .hbrBackground = GetStockObject(BLACK_BRUSH) };
    RegisterClassW(&wc); RegisterClassW(&dc);
    tray = CreateWindowExW(WS_EX_TOOLWINDOW, wc.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, NULL, NULL, wc.hInstance, NULL);
    if (!tray) goto done;
    nid = (NOTIFYICONDATAW){ .cbSize = sizeof nid, .hWnd = tray, .uID = 1, .uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP, .uCallbackMessage = WM_TRAY };
    if (!quiet) MessageBoxW(NULL, L"After OK, hover over 98 in the Windows notification area (check hidden icons). Scroll down once to 97, pause one second, scroll up to 98 and move away. Right-click to cancel. Timeout 3 minutes.", L"AshlarDisplay wheel check", MB_OK);
    if (!valid_target() || !SetTimer(tray, 10, 250, NULL)) goto done;
    deadline = GetTickCount64() + 180000;
    display_set_one(primary, D_LEVEL, 98);
    set_icon(1);
    note("initial-icon", slots[0].value);
    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) DispatchMessageW(&m);
    stop_wheel();
    Shell_NotifyIconW(NIM_DELETE, &nid);
    if (nid.hIcon) DestroyIcon(nid.hIcon);
    if (valid_target()) display_set_one(primary, D_LEVEL, initial);
    dim_apply(0);
    note("final-overlay-alpha", alpha());
    if (state == 6 && valid_target() && display_get(primary, D_LEVEL) == initial && !alpha()) {
        result = L"PASS. Explorer hover, 98 to 97 to 98, overlay, hook removal and brightness restoration verified.";
        state = 7;
    }
done:
    InterlockedExchange(&g_stop, 1);
    display_stop();
    if (tray) DestroyWindow(tray);
    note("pass", state == 7);
    fclose(report);
    if (!quiet) MessageBoxW(NULL, result, L"AshlarDisplay wheel check", MB_OK);
    return state == 7 ? 0 : 1;
}
