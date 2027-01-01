// clang -std=c23 tools/test-scenes.c -o .blood/test-scenes.exe -luser32 -lshell32
// Foreground rules and CLI commands with no running workers or real settings.
#include "../native/scene.c"
#include "../native/cli.c"
#include <assert.h>

void ui_dirty(void) {}
volatile LONG g_stop;
int cfg_int(const wchar_t *k, int def) { return def; }
int audio_count(int k) { return 0; }
uint32_t audio_id(int k, int i) { abort(); }
int audio_get(int k, uint32_t id, int f) { abort(); }
void audio_set(int k, uint32_t id, int f, int v) { abort(); }
int plugin_count(void) { return 0; }
uint32_t plugin_id(int i) { abort(); }
int plugin_items(uint32_t id, AshItem *items, int n) { abort(); }
void plugin_set(uint32_t id, int f, int v) { abort(); }
void tray_hide_main(void) { abort(); }
void tray_show_main(void) { abort(); }
static int selected_mode;
static uint32_t selected_target;
void tray_select(int mode, uint32_t id) { selected_mode = mode; selected_target = id; }
static volatile LONG values[2] = { 40, 80 };
int display_count(void) { return 2; }
uint32_t display_primary(void) { return 7; }
uint32_t display_id(int i) { return i + 7; }
int display_text(uint32_t id, uint8_t *out, size_t cap) { return 0; }
int display_get(uint32_t id, int f) { return f == D_ON ? (id == 7 || id == 8) : f == D_LEVEL ? values[id-7] : -1; }
void display_set_one(uint32_t id, int f, int v) { assert(f == D_LEVEL); values[id-7] = v; }
static int execute(const wchar_t *cmd) {
    int n; wchar_t **argv = CommandLineToArgvW(cmd, &n);
    wchar_t text[CAP] = {0}; int result = command(n, argv, text);
    LocalFree(argv); return result;
}
static wchar_t stored[512], setting[8];
void cfg_set_text_in(const wchar_t *section, const wchar_t *key, const wchar_t *text) {
    if (key && !wcscmp(key, L"restore")) wcscpy_s(setting, 8, text);
    if (key && !wcscmp(key, L"app")) wcscpy_s(stored, 512, text);
}
void cfg_text_in(const wchar_t *section, const wchar_t *key, wchar_t *out, DWORD cap) {
    wcscpy_s(out, cap, !wcscmp(key, L"restore") ? setting : !wcscmp(key, L"app") ? stored : !wcscmp(key, L"name") ? L"0041" : L"");
}
void tray_prefs_changed(void) {}
static int bind_app(int id, const char *s) { return ash_scene_app(id, (const uint8_t *)s, strlen(s)); }

static void expect_level(int value) {
    for (int n = 0; n < 300 && values[0] != value; n++) Sleep(10);
    assert(values[0] == value);
}
// Manual-reset events have the same wait semantics as the process handles
// owned by the worker. No foreground windows, monitors or files are used.
static void test_temporary(void) {
    pending_ev = 0; want = -1;
    S[0] = (Scene){ .used = 1 };
    S[1] = (Scene){ .used = 1 };
    assert(bind_app(1, "game.exe"));
    scene_set(1, SCN_RESTORE, 1);
    S[0] = (Scene){0};
    load(0);
    assert(scene_get(1, SCN_RESTORE) == 1);
    assert(bind_app(2, "movie.exe"));
    scene_set(2, SCN_RESTORE, 1);
    add(&S[0], K_DISPLAY, 7, D_LEVEL, 75);
    add(&S[1], K_DISPLAY, 7, D_LEVEL, 20);
    values[0] = 50;
    HANDLE game = CreateEventW(NULL, TRUE, FALSE, NULL);
    HANDLE movie = CreateEventW(NULL, TRUE, FALSE, NULL);
    wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    thread = CreateThread(NULL, 0, run, NULL, 0, NULL);
    assert(thread && wake && game && movie);
    focus_app(L"game.exe", game);
    expect_level(75);
    focus_app(L"other.exe", NULL);
    focus_app(L"movie.exe", movie);
    expect_level(20);
    SetEvent(movie);
    expect_level(75);
    SetEvent(game);
    expect_level(50);

    // A manual choice takes precedence over the process exit.
    ResetEvent(game);
    focus_app(L"game.exe", game);
    expect_level(75);
    scene_set(2, SCN_APPLY, 1);
    expect_level(20);
    SetEvent(game);
    for (int n = 0; n < 300 && scene_get(2, SCN_BUSY); n++) Sleep(10);
    Sleep(100);
    assert(values[0] == 20 && !scene_get(2, SCN_BUSY));
    assert(bind_app(1, "") && !scene_get(1, SCN_RESTORE));
    InterlockedExchange(&g_stop, 1);
    scene_stop();
    assert(WaitForSingleObject(thread, 1000) == WAIT_OBJECT_0);
    CloseHandle(thread); CloseHandle(wake);
    CloseHandle(game); CloseHandle(movie);
}

int main(void) {
    assert(!execute(L"app tray-mode each") && selected_mode == 3);
    assert(!execute(L"app tray-mode 8") && selected_mode == 1 && selected_target == 8);
    assert(execute(L"app tray-mode 9") == 4 && selected_target == 8);
    assert(!execute(L"app tray-mode all") && selected_mode == 2);
    assert(!execute(L"app tray-mode primary") && selected_mode == 0);
    S[0].used = S[1].used = 1;
    assert(!scene_has_apps());
    assert(!bind_app(3, "player.exe") && !bind_app(1, "player") && !bind_app(1, "C:\\player.exe"));
    assert(bind_app(1, "Player.exe") && scene_has_apps());
    assert(!bind_app(2, "PLAYER.EXE"));
    S[0] = (Scene){0};
    load(0);
    assert(!wcscmp(S[0].app, L"Player.exe"));
    assert(bind_app(2, "editor.exe"));
    focus_app(L"player.EXE", NULL); assert(want == 0);
    want = -1;
    focus_app(L"PLAYER.exe", NULL); assert(want == -1);
    focus_app(L"other.exe", NULL); assert(want == -1);
    focus_app(L"player.exe", NULL); assert(want == 0);
    want = -1;
    focus_app(L"editor.exe", NULL); assert(want == 1);
    want = -1;
    assert(bind_app(1, ""));
    focus_app(L"player.exe", NULL); assert(want == -1);
    assert(bind_app(2, "") && !scene_has_apps());
    assert(!execute(L"app scene A") && want == 0);
    assert(!execute(L"app scene #2") && want == 1);
    assert(execute(L"app scene missing") == 4);
    assert(!execute(L"app brightness +10") && values[0] == 50 && values[1] == 80);
    assert(!execute(L"app brightness -5 8") && values[0] == 50 && values[1] == 75);
    assert(!execute(L"app brightness 30 all") && values[0] == 30 && values[1] == 30);
    assert(execute(L"app brightness 101") == 2 && execute(L"app brightness +") == 2);
    assert(execute(L"app brightness 20 4294967297") == 2 && execute(L"app sdr 10") == 4);
    assert(execute(L"app input 17 all") == 2 && execute(L"app brightness 20 9") == 4);
    pending_ev = 0;
    SYSTEMTIME clock_sample = { .wSecond = 59, .wMilliseconds = 650 };
    assert(schedule_delay(clock_sample) == INFINITE);
    S[0].sched = 1;
    assert(schedule_delay(clock_sample) == 350);
    scene_event(SCN_EV_WAKE);
    assert(schedule_delay(clock_sample) <= 1500);
    test_temporary();
    puts("Foreground rules, temporary scenes and CLI tests passed");
}
