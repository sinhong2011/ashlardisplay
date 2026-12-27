// A command runs before Blood opens the UI. Only the resident instance owns hardware.
#include "ash.h"
#include <shellapi.h>
#include <stdio.h>

int start_hidden, portable;
enum { REQUEST = 0x41534431, RESPONSE, CAP = 4096 };
static const wchar_t help[] =
    L"AshlarDisplay [--tray] [--portable]\r\n"
    L"  tray-mode primary|all|each|ID\r\n"
    L"  list | scenes | show | hide\r\n"
    L"  brightness|sdr|contrast|volume|curve VALUE [primary|all|ID]\r\n"
    L"  input CODE [primary|ID]\r\n"
    L"  scene NAME | scene #ID\r\n"
    L"VALUE is 0..100, +N or -N. Volume controls the monitor speakers.\r\n"
    L"Commands require a running copy of this executable. Exit 0 means accepted.\r\n";
static int eq(const wchar_t *a, const wchar_t *b) { return !_wcsicmp(a, b); }
static int number(const wchar_t *s, int max) {
    if (!*s) return -1;
    unsigned v = 0;
    for (; *s; s++) {
        if (*s < L'0' || *s > L'9') return -1;
        unsigned digit = *s - L'0';
        if (v > (unsigned)max / 10 || v * 10 + digit > (unsigned)max) return -1;
        v = v * 10 + digit;
    }
    return (int)v;
}
static int command(int n, wchar_t **arg, wchar_t out[CAP]) {
    if (n < 2) return 2;
    const wchar_t *verb = arg[1];
    if (n == 2 && (eq(verb, L"list") || eq(verb, L"scenes"))) {
        int displays = eq(verb, L"list");
        int count = displays ? display_count() : scene_count();
        size_t at = 0;
        for (int i = 0; i < count && at + 240 < CAP; i++) {
            uint32_t id = displays ? display_id(i) : scene_id(i);
            if (!id) continue;
            wchar_t name[128];
            if (displays) {
                uint8_t buf[320]; int len = display_text(id, buf, sizeof buf - 1); buf[len] = 0;
                MultiByteToWideChar(CP_UTF8, 0, (const char *)buf, -1, name, 128);
                at += swprintf_s(out + at, CAP - at, L"%u\t%s\t%s\tbrightness=%d\thdr=%d\tsdr=%d\tcurve=%d\r\n",
                    id, name, display_get(id, D_ON) != 1 ? L"off" : display_get(id, D_PRIMARY) ? L"primary" : L"on",
                    display_get(id, D_LEVEL), display_get(id, D_HDR), display_get(id, D_SDR), display_get(id, D_CURVE));
            } else {
                scene_name(id, name, 128);
                at += swprintf_s(out + at, CAP - at, L"#%u\t%s\r\n", id, name);
            }
        }
        return 0;
    }
    if (n == 2 && eq(verb, L"show")) { tray_show_main(); return 0; }
    if (n == 2 && eq(verb, L"hide")) { tray_hide_main(); return 0; }
    if (n == 3 && eq(verb, L"tray-mode")) {
        int mode = eq(arg[2], L"primary") ? 0 : eq(arg[2], L"all") ? 2 : eq(arg[2], L"each") ? 3 : 1;
        int target = mode == 1 ? number(arg[2], INT_MAX) : 0;
        if (mode == 1 && (target <= 0 || display_get(target, D_ON) != 1)) return 4;
        tray_select(mode, (uint32_t)target);
        return 0;
    }
    if (n == 3 && eq(verb, L"scene")) {
        int by_id = arg[2][0] == L'#' ? number(arg[2] + 1, 8) : -1;
        uint32_t match = 0;
        for (int i = 0; i < scene_count(); i++) {
            uint32_t id = scene_id(i);
            wchar_t name[32]; scene_name(id, name, 32);
            if (by_id > 0 ? (int)id == by_id : eq(name, arg[2])) {
                if (match) return 4;
                match = id;
            }
        }
        if (!match) return 4;
        scene_set(match, SCN_APPLY, 1); return 0;
    }
    int f = eq(verb, L"brightness") ? D_LEVEL : eq(verb, L"sdr") ? D_SDR :
        eq(verb, L"contrast") ? D_CONTRAST : eq(verb, L"volume") ? D_VOL :
        eq(verb, L"curve") ? D_CURVE : eq(verb, L"input") ? D_INPUT : -1;
    if (f < 0 || (n != 3 && n != 4)) return 2;
    const wchar_t *target = n == 4 ? arg[3] : L"primary";
    int relative = *arg[2] == L'+' || *arg[2] == L'-';
    int value = number(arg[2] + relative, f == D_INPUT ? 255 : 100);
    int all = eq(target, L"all"), primary = eq(target, L"primary");
    if (value < 0 || (f == D_INPUT && (!value || relative || all))) return 2;
    if (*arg[2] == L'-') value = -value;
    int id = primary ? (int)display_primary() : all ? 0 : number(target, INT_MAX);
    if (!primary && !all && id <= 0) return 2;
    int done = 0;
    for (int i = 0; i < display_count(); i++) {
        uint32_t d = display_id(i);
        if (!d || (!all && d != (uint32_t)id) || display_get(d, D_ON) != 1) continue;
        int current = display_get(d, f);
        if (current < 0) continue;
        if (f == D_INPUT) {
            int found = 0;
            for (int k = 0; k < display_get(d, D_INPUT_N); k++) found |= display_get(d, D_INPUT_AT + k) == value;
            if (!found) continue;
        }
        // Explicit targets never spill onto other displays, even when UI sync is on.
        display_set_one(d, f, relative ? current + value : value);
        done++;
    }
    if (done) swprintf_s(out, CAP, L"Accepted for %d display(s).\r\n", done);
    return done ? 0 : 4;
}

static wchar_t exe[1024];
static int same_exe(HWND window) {
    DWORD pid = 0, size = _countof(exe); wchar_t path[_countof(exe)];
    if (!window || !GetWindowThreadProcessId(window, &pid)) return 0;
    HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!p) return 0;
    int ok = QueryFullProcessImageNameW(p, 0, path, &size) && eq(path, exe);
    CloseHandle(p); return ok;
}
static int valid(const COPYDATASTRUCT *c, ULONG_PTR type) {
    if (!c || c->dwData != type || !c->lpData || c->cbData < 2 || c->cbData > CAP * 2 || c->cbData % 2) return 0;
    return ((const wchar_t *)c->lpData)[c->cbData / 2 - 1] == 0;
}
LRESULT cli_receive(HWND tray, HWND sender, const COPYDATASTRUCT *c) {
    if (!valid(c, REQUEST) || !same_exe(sender)) return 0;
    wchar_t output[CAP] = {0};
    int n; wchar_t **args = CommandLineToArgvW(c->lpData, &n);
    if (!args) return 0;
    int result = command(n, args, output); LocalFree(args);
    if (*output) {
        COPYDATASTRUCT reply = { RESPONSE, (DWORD)((wcslen(output) + 1) * 2), output };
        if (!SendMessageTimeoutW(sender, WM_COPYDATA, (WPARAM)tray, (LPARAM)&reply, SMTO_ABORTIFHUNG, 1000, NULL)) return 0;
    }
    return result + 1;
}
static HWND server;
static wchar_t response[CAP];
static LRESULT CALLBACK receive(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_COPYDATA) {
        COPYDATASTRUCT *c = (COPYDATASTRUCT *)lp;
        if ((HWND)wp != server || !valid(c, RESPONSE)) return 0;
        memcpy(response, c->lpData, c->cbData); return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
static int output(int status, const wchar_t *s) {
    if (!*s) return status;
    HANDLE h = GetStdHandle(status ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    if (!h || h == INVALID_HANDLE_VALUE) {
        AttachConsole(ATTACH_PARENT_PROCESS);
        h = GetStdHandle(status ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    }
    DWORD mode, written;
    if (GetConsoleMode(h, &mode)) WriteConsoleW(h, s, (DWORD)wcslen(s), &written, NULL);
    else {
        char utf8[CAP * 4];
        int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, utf8, sizeof utf8, NULL, NULL);
        if (n > 0) WriteFile(h, utf8, n - 1, &written, NULL);
    }
    return status;
}
static HWND find_server(void) {
    HWND h = NULL;
    while ((h = FindWindowExW(NULL, h, L"AshlarDisplayTray", NULL))) if (same_exe(h)) return h;
    return NULL;
}
int32_t ash_cli(void) {
    GetModuleFileNameW(NULL, exe, _countof(exe));
    int n; wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &n);
    if (!args) return 2;
    if ((n == 3 || (n == 4 && eq(args[3], L"--portable"))) && eq(args[1], L"--updated")) {
        portable = n == 4; LocalFree(args); return -1;
    }
    if (n == 2 && (eq(args[1], L"--help") || eq(args[1], L"-h"))) { LocalFree(args); return output(0, help); }
    int gui = 1;
    for (int i = 1; i < n; i++) {
        if (eq(args[i], L"--tray")) start_hidden = 1;
        else if (eq(args[i], L"--portable")) portable = 1;
        else { gui = 0; break; }
    }
    LocalFree(args);
    server = find_server();
    if (gui && !server) return -1;
    if (!server) return output(3, L"Start AshlarDisplay first (use --tray to hide the window).\r\n");
    if (gui && start_hidden) return 0;
    WNDCLASSW wc = { .lpfnWndProc = receive, .hInstance = GetModuleHandleW(NULL), .lpszClassName = L"AshlarDisplayReply" };
    RegisterClassW(&wc);
    HWND client = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, wc.hInstance, NULL);
    wchar_t *line = gui ? L"app show" : GetCommandLineW();
    COPYDATASTRUCT request = { REQUEST, (DWORD)((wcslen(line) + 1) * 2), line };
    DWORD_PTR result = 0;
    if (client) {
        SendMessageTimeoutW(server, WM_COPYDATA, (WPARAM)client, (LPARAM)&request, SMTO_ABORTIFHUNG, 3000, &result);
        DestroyWindow(client);
    }
    if (!result) return output(3, L"No reply from AshlarDisplay.\r\n");
    if (result == 3) return output(2, help);
    if (result == 5) return output(4, L"Target missing, ambiguous or unsupported.\r\n");
    return output(0, response);
}
