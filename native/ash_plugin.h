// The interface between AshlarDisplay and its plugins. A plugin is a DLL in the `plugins` folder
// beside the app. It describes its controls as a list of items; the app draws them, on a page of
// their own and, for the flagged ones, in the tray panel. A plugin runs with the app's full rights.
#pragma once
#include <stdint.h>
// Only wchar_t is needed here. Pulling in the UCRT wide I/O header also
// brings inline assembly into every source and prevents Blood object reuse.
#include <stddef.h>

#define ASH_PLUGIN_ABI 1u

// Items, in the order they are drawn. From ASH_PILL on they belong to the ASH_LINE before them.
enum {
    ASH_GROUP = 1,  // starts a new card; `label` is its heading and may be empty
    ASH_LINE,       // a row: icon, `label` and a short explanation in `about`
    ASH_SLIDER,     // a row with a slider, `value` 0 to 100
    ASH_NOTE,       // a line of warning text in `label`
    ASH_PILL,       // a small status; `value` is one of the tones below
    ASH_BUTTON,     // `label` is the caption; clicking sends `value`
    ASH_SWITCH,     // `value` is 0 or 1; clicking sends the other one
    ASH_FIELD,      // a text box with Save; `label` is the saved text, `about` says what is wrong with a refused one
    ASH_SELECT,     // a dropdown; `value` is the current choice, `label` shows when that is none of them
    ASH_OPTION,     // a choice of the ASH_SELECT before it: `label` and `value`
    ASH_COLOR,      // a round swatch: `value` is 0xRRGGBB and is what clicking sends, `label` names it, ASH_MAIN marks the one in use
};
enum { ASH_QUIET, ASH_GOOD, ASH_WARN, ASH_BAD };
enum { ASH_ICON_PLUGIN, ASH_ICON_TV, ASH_ICON_SPEAKER, ASH_ICON_MUTED, ASH_ICON_SCREEN, ASH_ICON_LINK, ASH_ICON_POWER, ASH_ICON_LIGHT, ASH_ICON_SYNC, ASH_ICON_COLOR };
enum {
    ASH_MAIN = 1, ASH_DANGER = 2,                   // how a button looks
    ASH_FADED = 4,                                  // a slider that has no effect now, such as a muted volume
    ASH_TRAY = 8,                                   // a slider, switch or colour that is also in the tray panel
    ASH_TRAY_HEAD = 16,                             // a switch that is also beside the plugin's name in the tray
    ASH_SCENE = 32,                                 // a switch, slider, select or colour that a scene remembers and sets again
};
typedef struct {
    int32_t kind, id, icon, value, flags;           // `id` comes back in `set`; choose any number but 0
    int32_t partner;                                // for a slider: the switch its tray icon turns, or 0
    char label[64], about[192];                     // UTF-8
} AshItem;

enum { ASH_EV_SUSPEND = 1, ASH_EV_RESUME, ASH_EV_SHUTDOWN }; // answer at once: Windows is waiting

// What the app offers. Settings are kept per plugin; `get` leaves `out` empty when there is none.
typedef struct {
    uint32_t abi; void *ctx;
    void (*get)(void *ctx, const wchar_t *key, wchar_t *out, uint32_t cap);
    void (*set)(void *ctx, const wchar_t *key, const wchar_t *value);
    int (*language)(void *ctx);                     // 0 English, 1 Traditional Chinese, 2 Simplified Chinese; can change at any time
} AshHost;

// Calls come from several threads, and `items`, `set` and `set_text` must not wait on hardware.
typedef struct {
    uint32_t abi;
    const char *id;                                 // names its settings: a-z, 0-9, - and _
    const char *name; int32_t icon;
    int (*start)(const AshHost *host);              // 0 when it cannot run; `host` stays valid until `stop`
    int (*stop)(uint32_t wait_ms);                  // 1 when every thread has ended, so the DLL can be unloaded
    int (*items)(AshItem *out, int cap);            // returns how many it wrote
    void (*set)(int32_t id, int32_t value);
    int (*set_text)(int32_t id, const char *text);  // 0 when the text is refused; may be NULL
    void (*event)(int32_t what);                    // may be NULL
} AshPlugin;

// The one export: `__declspec(dllexport) const AshPlugin *ash_plugin(uint32_t host_abi);`
typedef const AshPlugin *(*AshPluginEntry)(uint32_t host_abi);
