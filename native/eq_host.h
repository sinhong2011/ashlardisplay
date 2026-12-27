#pragma once
#include <stdio.h>
#define EQ_BROWSER_READY (1LL << 43)
// Per-browser, per-render-endpoint settings for the optional virtual bridge.
// The name includes the full MMDevice ID so an unrelated output never claims it.
static inline int eq_virtual_name(wchar_t name[384], int edge, const wchar_t *id) {
    if (!id || !*id || wcslen(id) >= 300 || wcschr(id, L'\\')) return 0;
    return swprintf_s(name, 384, L"Local\\AshlarDisplay.VirtualEq.v1.%s.%s",
                      edge ? L"Edge" : L"Chrome", id) > 0;
}
// V1: boost + five bands, 7 bits each. Zero is unconditional bypass.
static inline void eq_host_name(wchar_t name[64], DWORD pid) {
    swprintf_s(name, 64, L"Local\\AshlarDisplay.InlineEq.v1.%lu", pid);
}
static inline void eq_browser_name(wchar_t name[64], int edge, int active) {
    swprintf_s(name, 64, L"Local\\AshlarDisplay.BrowserEq.v1.%s.%s",
               edge ? L"Edge" : L"Chrome", active ? L"active" : L"settings");
}
static inline LONG64 eq_pack(int boost, const int *bands) {
    LONG64 value = boost;
    for (int i = 0; i < 5; ++i) value |= (LONG64)bands[i] << (7 + 7 * i);
    return value | (1LL << 42);
}
