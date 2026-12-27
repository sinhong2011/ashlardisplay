// Chinese text in the font that suits the language: Microsoft JhengHei UI for Traditional, Microsoft
// YaHei UI for Simplified. Letters and digits stay with the caller's font, Segoe UI. DirectWrite asks a
// "font fallback" for characters a font lacks; this is one that follows the language in use.
#include "ash.h"

#define SLOT(o, i) ((*(void ***)(o))[i])           // DirectWrite's headers are C++ only, so calls go by position
typedef HRESULT (STDMETHODCALLTYPE *Map)(void *, void *, UINT32, UINT32, void *, const wchar_t *, int, int, int, UINT32 *, void **, float *);
typedef HRESULT (STDMETHODCALLTYPE *GetFallback)(void *, void **);
static void *by_lang[3];                            // English uses what Windows would
static const GUID UNKNOWN = { 0, 0, 0, { 0xc0, 0, 0, 0, 0, 0, 0, 0x46 } }, FALLBACK = { 0xefa008f9, 0xf7a1, 0x48bf, { 0xb0, 0x5c, 0xf2, 0x24, 0x71, 0x3c, 0xc0, 0xff } },
    FACTORY3 = { 0x9a1b41c3, 0xd3bb, 0x466a, { 0x87, 0xfc, 0xfe, 0x67, 0x55, 0x6a, 0x3b, 0x65 } };
static HRESULT STDMETHODCALLTYPE f_qi(void *t, REFIID i, void **o) { if (IsEqualGUID(i, &UNKNOWN) || IsEqualGUID(i, &FALLBACK)) { *o = t; return S_OK; } *o = NULL; return E_NOINTERFACE; }
static ULONG STDMETHODCALLTYPE f_ref(void *t) { (void)t; return 1; } // lives as long as the app
static HRESULT STDMETHODCALLTYPE f_map(void *t, void *src, UINT32 at, UINT32 n, void *col, const wchar_t *family, int weight, int style, int stretch, UINT32 *len, void **font, float *scale) {
    (void)t; void *f = by_lang[lang_now()]; return ((Map)SLOT(f, 3))(f, src, at, n, col, family, weight, style, stretch, len, font, scale);
}
static void *V[] = { f_qi, f_ref, f_ref, f_map }; static struct { void **v; } own = { V };

static void *build(void *factory, void *base, const wchar_t *family) {
    static const UINT32 CJK[][2] = { { 0x2e80, 0x2fdf }, { 0x3000, 0x303f }, { 0x3100, 0x312f }, { 0x31a0, 0x31ef }, { 0x3400, 0x4dbf }, { 0x4e00, 0x9fff }, { 0xf900, 0xfaff }, { 0xfe30, 0xfe4f }, { 0xff00, 0xffef }, { 0x20000, 0x2fa1f } };
    void *b = NULL, *f = NULL; if (FAILED(((GetFallback)SLOT(factory, 27))(factory, &b))) return NULL;
    HRESULT h = ((HRESULT (STDMETHODCALLTYPE *)(void *, const void *, UINT32, const wchar_t *const *, UINT32, void *, const wchar_t *, const wchar_t *, float))SLOT(b, 3))(b, CJK, _countof(CJK), &family, 1, NULL, NULL, NULL, 1);
    if (SUCCEEDED(h)) h = ((HRESULT (STDMETHODCALLTYPE *)(void *, void *))SLOT(b, 4))(b, base); // everything else as Windows does it
    if (SUCCEEDED(h)) h = ((GetFallback)SLOT(b, 5))(b, &f);
    ((ULONG (STDMETHODCALLTYPE *)(void *))SLOT(b, 2))(b); return SUCCEEDED(h) ? f : NULL;
}

// The window's toolkit has no setting for this: it asks the process-wide factory for Windows' fallback,
// once, while the window opens. That one question gets our answer, then the factory is put back.
static void **asked; static void *before;
static int put(void *f) { DWORD was; if (!VirtualProtect(asked, sizeof *asked, PAGE_READWRITE, &was)) return 0; *asked = f; VirtualProtect(asked, sizeof *asked, was, &was); return 1; }
static HRESULT STDMETHODCALLTYPE answer(void *t, void **out) { (void)t; put(before); *out = &own; return S_OK; }
static void prepare_fonts(int window) {
    if (by_lang[0]) return;
    void *d = NULL, *sys = NULL; HMODULE m = LoadLibraryExW(L"dwrite.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HRESULT (WINAPI *make)(int, const GUID *, void **) = m ? (HRESULT (WINAPI *)(int, const GUID *, void **))(void *)GetProcAddress(m, "DWriteCreateFactory") : NULL;
    if (!make || FAILED(make(0, &FACTORY3, &d)) || FAILED(((GetFallback)SLOT(d, 26))(d, &sys))) return;
    void *hant = build(d, sys, L"Microsoft JhengHei UI"), *hans = build(d, sys, L"Microsoft YaHei UI");
    by_lang[1] = hant ? hant : sys; by_lang[2] = hans ? hans : sys; by_lang[0] = sys;
    if (window) { asked = &SLOT(d, 26); before = *asked; put((void *)answer); }
}
void ash_fonts(void) { prepare_fonts(1); }
void *font_fallback(void) { prepare_fonts(0); return by_lang[0] ? &own : NULL; }
int font_asked(void) { return asked && *asked == before; } // the window took it
