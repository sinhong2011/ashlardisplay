// Blood's Linux renderer resolves a named face rather than walking the
// system fallback list for each missing glyph. Query that list at launch.
#include <fontconfig/fontconfig.h>
#include <stdint.h>
#include <string.h>

// Font collections often report identical coverage for several regional
// variants. Keep Fontconfig's family order, then prefer the requested
// language within a group such as "<family> JP", "<family> SC", etc.
static size_t region_prefix(const FcChar8 *name) {
    size_t len = strlen((const char *)name);
    if (len < 4 || (name[len - 3] != ' ' && name[len - 3] != '-')) return 0;
    static const char *const tags[] = {"JP", "KR", "SC", "TC", "HK", "TW", "CN"};
    for (size_t i = 0; i < sizeof tags / sizeof tags[0]; ++i) {
        if (!FcStrCmpIgnoreCase(name + len - 2, (const FcChar8 *)tags[i])) return len - 2;
    }
    return 0;
}

static const FcChar8 *select_family(FcFontSet *fonts, FcCharSet *needed, uint32_t lang) {
    const FcChar8 *best = NULL;
    size_t prefix = 0;
    for (int i = 0; i < fonts->nfont; ++i) {
        FcPattern *font = fonts->fonts[i];
        FcCharSet *coverage;
        FcChar8 *name;
        if (FcPatternGetCharSet(font, FC_CHARSET, 0, &coverage) != FcResultMatch ||
            !FcCharSetIsSubset(needed, coverage) ||
            FcPatternGetString(font, FC_FAMILY, 0, &name) != FcResultMatch || !name[0]) continue;
        if (!best) {
            best = name;
            prefix = region_prefix(name);
            if (!prefix) break;
        } else if (region_prefix(name) != prefix || memcmp(name, best, prefix)) continue;
        const FcChar8 *suffix = name + prefix;
        if (!FcStrCmpIgnoreCase(suffix, (const FcChar8 *)(lang == 1 ? "TC" : "SC"))) return name;
        if (!FcStrCmpIgnoreCase(suffix, (const FcChar8 *)(lang == 1 ? "TW" : "CN"))) best = name;
    }
    return best;
}

uint32_t dracula_linux_font(uint32_t lang, uint8_t *out, size_t cap) {
    if ((lang != 1 && lang != 2) || !out || !cap) return 0;
    // 中文, 計數器 / 计数器, 體 / 体
    static const FcChar32 sample[2][6] = {
        {0x4e2d, 0x6587, 0x8a08, 0x6578, 0x5668, 0x9ad4},
        {0x4e2d, 0x6587, 0x8ba1, 0x6570, 0x5668, 0x4f53},
    };
    uint32_t length = 0;
    FcFontSet *fonts = NULL;
    FcPattern *query = FcPatternCreate();
    FcCharSet *needed = FcCharSetCreate();
    FcLangSet *languages = FcLangSetCreate();
    if (!query || !needed || !languages) goto done;
    for (size_t i = 0; i < 6; ++i)
        if (!FcCharSetAddChar(needed, sample[lang - 1][i])) goto done;
    if (!FcLangSetAdd(languages, (const FcChar8 *)(lang == 1 ? "zh-tw" : "zh-cn")) ||
        !FcPatternAddLangSet(query, FC_LANG, languages) ||
        !FcPatternAddCharSet(query, FC_CHARSET, needed) ||
        !FcPatternAddString(query, FC_FAMILY, (const FcChar8 *)"sans-serif") ||
        !FcConfigSubstitute(NULL, query, FcMatchPattern)) goto done;
    FcDefaultSubstitute(query);
    // No trimming. Trimming removes localized faces with identical glyphs.
    FcResult result;
    fonts = FcFontSort(NULL, query, FcFalse, NULL, &result);
    if (!fonts || result != FcResultMatch) goto done;
    const FcChar8 *family = select_family(fonts, needed, lang);
    if (family) {
        size_t n = strlen((const char *)family);
        int chars, width;
        if (n <= cap && n <= INT32_MAX && FcUtf8Len(family, (int)n, &chars, &width)) {
            memcpy(out, family, n);
            length = (uint32_t)n;
        }
    }
done:
    if (fonts) FcFontSetDestroy(fonts);
    if (languages) FcLangSetDestroy(languages);
    if (needed) FcCharSetDestroy(needed);
    if (query) FcPatternDestroy(query);
    return length;
}
