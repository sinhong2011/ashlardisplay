// Windows settings and the native copy of the Dracula tray catalogue.
#include "ash.h"
#include <string.h>

static volatile LONG picked = -1;                   // 0 follows Windows, then English, Traditional, Simplified
int lang_pick(void) { if (picked < 0) { int v = cfg_int(L"language", 0); picked = v < 0 || v > 3 ? 0 : v; } return picked; }
void lang_set(int v) { picked = v < 0 || v > 3 ? 0 : v; cfg_set_int(L"language", picked); }
void lang_preview(int v) { picked = v < 0 || v > 3 ? 0 : v; }
int lang_now(void) {                                // 0 English, 1 Traditional Chinese, 2 Simplified Chinese
    int v = lang_pick(); if (v) return v - 1;
    LANGID w = GetUserDefaultUILanguage(); if (PRIMARYLANGID(w) != LANG_CHINESE) return 0;
    WORD s = SUBLANGID(w); return s == SUBLANG_CHINESE_TRADITIONAL || s == SUBLANG_CHINESE_HONGKONG || s == SUBLANG_CHINESE_MACAU ? 1 : 2;
}
// Blood installs this immutable copy before ash_entry starts the supervisor.
// Never keep borrowed UTF-8 pointers or call a closed renderer from a tray thread.
typedef struct { wchar_t en[128], hant[128], hans[128]; } TrayLabel;
static TrayLabel labels[64];
static size_t used;

static bool decode(wchar_t dst[128], const uint8_t *p, size_t n) {
    if (!p || !n || n > 4 * 127 || memchr(p, 0, n)) return false;
    int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)p, (int)n, dst, 127);
    dst[count] = 0;
    return count > 0;
}

// Each native format takes either no argument or one string or integer.
static int field(const wchar_t *s) {
    const wchar_t *p = wcschr(s, L'%');
    if (!p) return 0;
    if ((p[1] != L's' && p[1] != L'd') || wcschr(p + 2, L'%')) return -1;
    return p[1];
}

bool ash_tray_text(const uint8_t *en, size_t ne, const uint8_t *hant, size_t nt, const uint8_t *hans, size_t ns) {
    TrayLabel row = {0};
    if (used == _countof(labels) || !decode(row.en, en, ne) || !decode(row.hant, hant, nt) || !decode(row.hans, hans, ns)) return false;
    int arg = field(row.en);
    if (arg < 0 || arg != field(row.hant) || arg != field(row.hans)) return false;
    labels[used++] = row;
    return true;
}

const wchar_t *tr(const wchar_t *en) {
    int l = lang_now();
    if (l) for (size_t i = 0; i < used; i++) {
        if (!wcscmp(en, labels[i].en)) return l == 1 ? labels[i].hant : labels[i].hans;
    }
    return en;
}
