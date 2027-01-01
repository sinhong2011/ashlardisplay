// One executable, two lifetimes. The resident owns hardware, settings, tray and
// workers. The window owns Direct3D, DirectWrite, Shell artwork and Blood UI.
// A single UI thread makes synchronous snapshot calls over an inherited mapping.
// Neither a named endpoint nor a service is left behind after the window exits.
#include "ash.h"
#include <shellapi.h>
#include <stdio.h>

int32_t ash_cli(void);
void ash_start(void);
void ash_stop(void);
int32_t ash_count(int32_t kind);
uint32_t ash_id(int32_t kind, int32_t ix);
int32_t ash_get(int32_t kind, uint32_t id, int32_t f);
void ash_set(int32_t kind, uint32_t id, int32_t f, int32_t v);
int32_t ash_text(int32_t kind, uint32_t id, int32_t f, uint8_t *out, size_t cap);
int32_t ash_notes(uint8_t *out, size_t cap);
int32_t ash_picture(uint32_t app, uint8_t *out, size_t cap);
uint32_t ash_scene(uint32_t id, int32_t icon, const uint8_t *s, size_t n);
int32_t ash_scene_app(uint32_t id, const uint8_t *s, size_t n);
int32_t ash_plugin_text(uint32_t id, int32_t item, const uint8_t *s, size_t n);

enum { UI_ATTACH, UI_CLOSE, UI_HIDE, UI_COUNT, UI_ID, UI_GET, UI_SET, UI_TEXT,
       UI_ICON, UI_NOTES, UI_SCENE, UI_APP, UI_PLUGIN, UI_CHANGED, UI_RENAME };
typedef struct {
    WINDOWPLACEMENT placement;
    uint32_t page, pick, plugin, editing;
    struct { uint32_t id; int item; size_t n; uint8_t text[1024]; } draft[2];
} Session;
typedef struct {
    Session session;
    // Written by the supervisor before signalling the synchronous UI_CHANGED
    // reply. No worker writes these rows while the child is consuming them.
    struct { int kind; uint32_t id; int level, output; } meters[96];
    int meter_count;
    volatile LONG revision;
    int polling;
    int portable, language;
    HWND window;
    int op, kind, field, value, result;
    uint32_t id, length;
    DWORD pid;
    uint8_t bytes[65536];
} Exchange;

// Workers can publish while a renderer exits. Protect only the mapping lifetime,
// never hold this lock across IPC or while reading worker state.
static SRWLOCK channel_lock = SRWLOCK_INIT;
static Exchange *resident;
void ui_dirty(void) {
    scene_invalidate();
    AcquireSRWLockShared(&channel_lock);
    if (resident) InterlockedIncrement(&resident->revision);
    ReleaseSRWLockShared(&channel_lock);
    panel_dirty();
}
static Exchange *client;
static HANDLE request, answer, owner;
static int call(int op, int kind, uint32_t id, int field, int value, size_t length) {
    client->op = op; client->kind = kind; client->id = id;
    client->field = field; client->value = value; client->length = (uint32_t)length;
    HANDLE wait[] = { answer, owner };
    if (!SetEvent(request) || WaitForMultipleObjects(2, wait, FALSE, INFINITE) != WAIT_OBJECT_0)
        ExitProcess(2); // The resident stopped. This process owns no hardware state.
    return client->result;
}

void window_attached(HWND window, WINDOWPLACEMENT *placement) {
    client->window = window;
    *placement = client->session.placement;
    call(UI_ATTACH, 0, 0, 0, 0, 0);
}
int window_closing(HWND window, int explicit_hide) {
    WINDOWPLACEMENT p = { .length = sizeof p };
    if (GetWindowPlacement(window, &p)) client->session.placement = p;
    return call(UI_CLOSE, 0, 0, 0, explicit_hide, 0);
}
void ash_remember(uint32_t page, uint32_t pick, uint32_t plugin, uint32_t editing) {
    Session *s = &client->session;
    s->page = page; s->pick = pick; s->plugin = plugin; s->editing = editing;
}
uint32_t ash_recall(int32_t index) {
    Session *s = &client->session;
    if (index == 4 || index == 5) return s->draft[index - 4].id;
    if (index == 6) return s->draft[0].item > 0 ? (uint32_t)s->draft[0].item : 0;
    if (index == 7) return s->draft[0].item < 0;
    return index == 0 ? s->page : index == 1 ? s->pick : index == 2 ? s->plugin : s->editing;
}
// Scene names, application names and plugin fields are all limited to 255
// UTF-8 bytes or fewer on save. Keep additional space for an edit in progress.
void ash_stash(int32_t slot, uint32_t id, int32_t item, const uint8_t *text, size_t n) {
    Session *s = &client->session;
    if (slot < 0 || slot > 1) return;
    memset(&s->draft[slot], 0, sizeof s->draft[slot]);
    if (n > sizeof s->draft[slot].text) return;
    s->draft[slot].id = id; s->draft[slot].item = item; s->draft[slot].n = n;
    if (n) memcpy(s->draft[slot].text, text, n);
}
int32_t ash_draft(int32_t slot, uint8_t *out, size_t cap) {
    Session *s = &client->session;
    if (slot < 0 || slot > 1) return 0;
    size_t n = s->draft[slot].n;
    if (n > cap || n > sizeof s->draft[slot].text) return 0;
    if (n) memcpy(out, s->draft[slot].text, n);
    return (int32_t)n;
}
void ash_hide(void) { call(UI_HIDE, 0, 0, 0, 0, 0); }
int32_t ash_ui_count(int32_t k) { return call(UI_COUNT, k, 0, 0, 0, 0); }
uint32_t ash_ui_id(int32_t k, int32_t i) { return (uint32_t)call(UI_ID, k, 0, i, 0, 0); }
int32_t ash_ui_get(int32_t k, uint32_t id, int32_t f) {
    if (k == K_PREF && f == P_BACKDROP) return backdrop_get();
    return call(UI_GET, k, id, f, 0, 0);
}
void ash_ui_set(int32_t k, uint32_t id, int32_t f, int32_t v) {
    if (k == K_PREF && f == P_LANG) lang_preview(v);
    call(UI_SET, k, id, f, v, 0);
}
static int read_bytes(int op, int k, uint32_t id, int f, uint8_t *out, size_t cap) {
    if (cap > sizeof client->bytes) cap = sizeof client->bytes;
    int n = call(op, k, id, f, 0, cap);
    if (n <= 0 || (size_t)n > cap) return 0;
    memcpy(out, client->bytes, n);
    return n;
}
int32_t ash_ui_text(int32_t k, uint32_t id, int32_t f, uint8_t *out, size_t cap) {
    return read_bytes(UI_TEXT, k, id, f, out, cap);
}
int32_t ash_ui_notes(uint8_t *out, size_t cap) { return read_bytes(UI_NOTES, 0, 0, 0, out, cap); }
int32_t ash_ui_picture(uint32_t id, uint8_t *out, size_t cap) {
    if (cap < PIC_BYTES) return 0;
    int got = call(UI_ICON, 0, id, 0, 0, PIC_BYTES);
    if (got == 1) memcpy(out, client->bytes, PIC_BYTES);
    if (pic_package(client->pid, out, cap)) return 1;
    return got;
}
static int write_bytes(int op, uint32_t id, int field, const uint8_t *s, size_t n) {
    if (n > sizeof client->bytes) return 0;
    if (n) memcpy(client->bytes, s, n);
    return call(op, 0, id, field, 0, n);
}
uint32_t ash_ui_scene(uint32_t id, int32_t icon, const uint8_t *s, size_t n) { return write_bytes(UI_SCENE, id, icon, s, n); }
int32_t ash_ui_scene_app(uint32_t id, const uint8_t *s, size_t n) { return write_bytes(UI_APP, id, 0, s, n); }
int32_t ash_ui_rename_display(uint32_t id, const uint8_t *s, size_t n) { return write_bytes(UI_RENAME, id, 0, s, n); }
int32_t ash_ui_plugin_text(uint32_t id, int32_t item, const uint8_t *s, size_t n) { return write_bytes(UI_PLUGIN, id, item, s, n); }

// Compare cheap resident snapshots without transferring every field over IPC.
enum { PAGE_DISPLAYS, PAGE_SOUND, PAGE_SCENES, PAGE_PLUGIN, PAGE_SETTINGS, PAGE_NEWS };
static uint32_t mix(uint32_t stamp, uint32_t value) { return stamp * 16777619u ^ value; }
int32_t ash_ui_meter(int32_t kind, uint32_t id, int32_t field) {
    for (int i = 0; i < client->meter_count; i++) {
        if (client->meters[i].kind == kind && client->meters[i].id == id)
            return field == A_LEVEL ? client->meters[i].level : client->meters[i].output;
    }
    return -1;
}

static int changed(int page) {
    static uint32_t previous, previous_levels;
    uint32_t levels = 0;
    int count = 0;
    uint32_t stamp = page + 1;
    audio_watch(page == PAGE_SOUND);
    display_watch(0, page == PAGE_DISPLAYS);
    // Plugin items have no change callback. Countdown labels also depend on time.
    int remaining = display_get(0, D_REVERT);
    resident->polling = remaining > 0;
    stamp = mix(stamp, remaining);
    stamp = mix(stamp, tray_mode());
    stamp = mix(stamp, tray_bright_pref());
    stamp = mix(stamp, cfg_int(L"tray_target", 0));
    stamp = mix(stamp, update_get(P_UPDATE));
    stamp = mix(stamp, update_get(P_UPDATE_PCT));
    stamp = mix(stamp, update_get(P_NOTES));
    int plugins = plugin_count();
    for (int i = 0; i < plugins; i++) {
        uint32_t id = plugin_id(i);
        int state = plugin_get(id, PL_STATE);
        stamp = mix(mix(stamp, id), state);
        if (state == PLUG_ON && (page == PAGE_PLUGIN || (page == PAGE_SCENES && scene_uses_plugins())))
            resident->polling = 1;
        if (page == PAGE_PLUGIN) {
            AshItem list[MAX_ITEMS] = {0};
            int count = plugin_items(id, list, MAX_ITEMS);
            for (size_t j = 0; j < count * sizeof(AshItem); j++)
                stamp = mix(stamp, ((const unsigned char *)list)[j]);
        }
    }
    if (page == PAGE_SCENES) {
        int n = scene_count();
        for (int i = 0; i < n; i++) {
            uint32_t id = scene_id(i);
            stamp = mix(stamp, id);
            for (int f = SCN_ACTIVE; f <= SCN_MISSED; f++) stamp = mix(stamp, scene_get(id, f));
        }
    }
    if (page == PAGE_SETTINGS) {
        for (int i = 1; i <= shop_count(); i++) stamp = mix(stamp, shop_get(i, S_STATE));
    }
    for (int k = K_DISPLAY; k <= K_MIC; k++) {
        if (page != PAGE_DISPLAYS && page != PAGE_SOUND && page != PAGE_SETTINGS) break;
        if (k != K_DISPLAY && k != K_DEVICE && !(page == PAGE_SOUND && (k == K_APP || k == K_MIC))) continue;
        int n = ash_count(k);
        for (int i = 0; i < n; i++) {
            uint32_t id = ash_id(k, i);
            stamp = mix(stamp, id);
            if (k == K_DISPLAY) for (int field = D_DDC_UNCONFIRMED; field <= D_CONTRAST_UNCONFIRMED; field++)
                stamp = mix(stamp, display_get(id, field));
            int last = k == K_DISPLAY ? D_CURVE : page == PAGE_SOUND ? A_FORM : A_OUT;
            if (page == PAGE_SOUND && k != K_DISPLAY) {
                int level = ash_get(k, id, A_LEVEL), output = ash_get(k, id, A_ON);
                if (level > 0 || output > 0) resident->polling = 1;
                levels = mix(mix(levels, level), output);
                if (count < _countof(resident->meters)) {
                    resident->meters[count].kind = k;
                    resident->meters[count].id = id;
                    resident->meters[count].level = level;
                    resident->meters[count].output = output;
                }
                count++;
            }
            for (int f = 0; f <= last; f++) stamp = mix(stamp, ash_get(k, id, f));
        }
    }
    resident->meter_count = count <= _countof(resident->meters) ? count : 0;
    int different = stamp != previous ? 1 : levels == previous_levels ? 0 : resident->meter_count ? 2 : 1;
    previous_levels = levels;
    previous = stamp;
    return different;
}

// The host waits for input. Check state independently so a mouse move, IME
// notification or window message cannot turn into a full snapshot refresh.
int32_t ash_changes(uint32_t page) {
    static ULONGLONG next, reconcile;
    static uint32_t last_page;
    static BOOL last_motion = TRUE, watching;
    static LONG seen;
    ULONGLONG now = GetTickCount64();
    if (page == last_page && now < next) return 0;
    next = now + 500;
    int switched = page != last_page;
    last_page = page;
    if (WaitForSingleObject(owner, 0) != WAIT_TIMEOUT) ExitProcess(2);
    if (!main_visible()) {
        if (watching) call(UI_CHANGED, -1, 0, 0, 0, 0);
        watching = FALSE;
        return 0;
    }
    LONG revision = InterlockedCompareExchange(&client->revision, 0, 0);
    int changed = 0;
    if (!watching || switched || revision != seen || client->polling || now >= reconcile) {
        // Snapshot before the request so a concurrent publication is checked next time.
        seen = revision;
        watching = TRUE;
        changed = call(UI_CHANGED, (int)page, 0, 0, 0, 0);
    }
    BOOL motion = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &motion, 0);
    if (motion != last_motion || switched || now >= reconcile) changed = 1;
    last_motion = motion;
    // Always read the first snapshot in a new child, even when the resident
    // retained the same fingerprint. Reconcile untracked labels periodically.
    if (!changed) return 0;
    if (changed == 2) return motion ? 2 : -2;
    reconcile = now + 60000;
    return motion ? 1 : -1;
}

static int serve(Exchange *x, DWORD child, int *hidden) {
    int k = x->kind, f = x->field, v = x->value;
    uint32_t id = x->id, n = x->length;
    if (n > sizeof x->bytes) return 0;
    switch (x->op) {
    case UI_CHANGED: if (k < 0) { display_watch(0, 0); audio_watch(0); return 0; } return changed(k);
    case UI_ATTACH: {
        DWORD pid = 0;
        HWND h = x->window;
        if (GetWindowThreadProcessId(h, &pid) && pid == child) tray_bind(h);
        return 0;
    }
    case UI_CLOSE:
        if (!v && !cfg_int(L"close_hides", 1)) return 0;
        if (!*hidden) tray_unbind(!v);
        return *hidden = 1;
    case UI_HIDE: tray_hide_main(); return 0;
    case UI_COUNT: return ash_count(k);
    case UI_ID: return (int)ash_id(k, f);
    case UI_GET: return ash_get(k, id, f);
    case UI_SET: ash_set(k, id, f, v); return 0;
    case UI_TEXT: return ash_text(k, id, f, x->bytes, n);
    case UI_ICON: x->pid = pic_pid(id); return ash_picture(id, x->bytes, n);
    case UI_NOTES: return ash_notes(x->bytes, n);
    case UI_SCENE: return (int)ash_scene(id, f, x->bytes, n);
    case UI_APP: return ash_scene_app(id, x->bytes, n);
    case UI_RENAME: return display_rename(id, x->bytes, n);
    case UI_PLUGIN: return ash_plugin_text(id, f, x->bytes, n);
    default: return 0;
    }
}

static int window_run(Session *session) {
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE pass[4] = {
        CreateFileMappingW(INVALID_HANDLE_VALUE, &sa, PAGE_READWRITE, 0, sizeof(Exchange), NULL),
        CreateEventW(&sa, FALSE, FALSE, NULL), CreateEventW(&sa, FALSE, FALSE, NULL),
        OpenProcess(SYNCHRONIZE, TRUE, GetCurrentProcessId())
    };
    STARTUPINFOEXW si = { .StartupInfo.cb = sizeof si };
    PROCESS_INFORMATION pi = {0};
    Exchange *x = NULL;
    int again = -1, hidden = 0, initialized = 0;
    wchar_t path[1024], cmd[1200];
    DWORD len = GetModuleFileNameW(NULL, path, _countof(path));
    if (!len || len >= _countof(path)) goto done;
    for (int i = 0; i < 4; i++) if (!pass[i]) goto done;
    x = MapViewOfFile(pass[0], FILE_MAP_WRITE, 0, 0, sizeof *x);
    if (!x) goto done;
    x->session = *session;
    x->portable = portable; x->language = lang_pick();
    // Inherit only this session's channel, never worker or plugin handles.
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &bytes);
    si.lpAttributeList = malloc(bytes);
    if (!si.lpAttributeList || !InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes)) goto done;
    initialized = 1;
    if (!UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
        pass, sizeof pass, NULL, NULL)) goto done;
    swprintf_s(cmd, _countof(cmd), L"\"%s\" --ashlar-window %p %p %p %p", path, pass[0], pass[1], pass[2], pass[3]);
    if (!CreateProcessW(path, cmd, NULL, NULL, TRUE, EXTENDED_STARTUPINFO_PRESENT,
                        NULL, NULL, &si.StartupInfo, &pi)) goto done;
    AcquireSRWLockExclusive(&channel_lock);
    resident = x;
    ReleaseSRWLockExclusive(&channel_lock);
    CloseHandle(pi.hThread);
    HANDLE wait[] = { pi.hProcess, pass[1] };
    while (WaitForMultipleObjects(2, wait, FALSE, INFINITE) == WAIT_OBJECT_0 + 1) {
        x->result = serve(x, pi.dwProcessId, &hidden);
        SetEvent(pass[2]);
    }
    DWORD code = 2;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    AcquireSRWLockExclusive(&channel_lock);
    resident = NULL;
    ReleaseSRWLockExclusive(&channel_lock);
    display_watch(0, 0);
    audio_watch(0);
    if (hidden) *session = x->session;
    else tray_unbind(0);
    // A renderer crash must not take down an already running tray.
    again = hidden || code != 0;
done:
    if (initialized) DeleteProcThreadAttributeList(si.lpAttributeList);
    free(si.lpAttributeList);
    if (x) UnmapViewOfFile(x);
    for (int i = 0; i < 4; i++) if (pass[i]) CloseHandle(pass[i]);
    return again;
}

int32_t ash_entry(void) {
    int argc = 0;
    wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!args) return 2;
    if (argc == 6 && !wcscmp(args[1], L"--ashlar-window")) {
        SetThreadDescription(GetCurrentThread(), L"Ashlar.Main window");
        HANDLE map = (HANDLE)(uintptr_t)wcstoull(args[2], NULL, 16);
        request = (HANDLE)(uintptr_t)wcstoull(args[3], NULL, 16);
        answer = (HANDLE)(uintptr_t)wcstoull(args[4], NULL, 16);
        owner = (HANDLE)(uintptr_t)wcstoull(args[5], NULL, 16);
        LocalFree(args);
        client = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, sizeof *client);
        if (!client || WaitForSingleObject(owner, 0) != WAIT_TIMEOUT) return 2;
        portable = client->portable;
        // Leave the adapter unset for the compact window. Honor both existing
        // overrides: 0 selects stock D3D12, 1 selects its WARP adapter.
        int renderer = cfg_int(L"software_rendering", -1);
        if (!GetEnvironmentVariableW(L"BLOOD_UI_FORCE_WARP", NULL, 0) && renderer >= 0)
            SetEnvironmentVariableW(L"BLOOD_UI_FORCE_WARP", renderer ? L"1" : L"0");
        lang_preview(client->language);
        return -1;
    }
    LocalFree(args);
    int status = ash_cli();
    if (status >= 0) return status;
    SetThreadDescription(GetCurrentThread(), L"Ashlar.Window supervisor");
    update_begin();
    ash_start();
    Session session = {0};
    status = 0;
    while (tray_wait_main()) {
        int again = window_run(&session);
        if (again <= 0) { status = again < 0 ? 2 : 0; break; }
    }
    ash_stop();
    return status;
}
