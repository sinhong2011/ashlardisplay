// From a Visual Studio developer PowerShell at the repository root:
// New-Item -ItemType Directory -Force .blood | Out-Null
// $sources = (Get-ChildItem native/*.c | Where-Object Name -ne 'panel.c').FullName
// clang -std=c23 -DNOMINMAX -DUNICODE -D_UNICODE -DCOBJMACROS -D_CRT_SECURE_NO_WARNINGS tools/test-panel-motion.c @sources -o .blood/test-panel-motion.exe -luser32 -lgdi32 -lshell32 -lole32 -ldxva2 -lws2_32 -ladvapi32 -lgdiplus -ldwmapi -ld2d1 -lruntimeobject -lshlwapi -lversion -lmmdevapi -lavrt -lwinhttp -lbcrypt
// if ($LASTEXITCODE -eq 0) { ./.blood/test-panel-motion.exe }
// Exercise the actual panel easing and timer code. Do not create a window.
#include "../native/ash.h"
#include <stdio.h>

static int visible = 1, arms, stops, reject;
#define IsWindowVisible(h) visible
#define SetTimer(h,id,dt,cb) (++arms, !reject)
#define KillTimer(h,id) (++stops)
#include "../native/panel.c"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d failed: %s\n", __LINE__, #x); return 1; } } while (0)

// Same UTF-8 spans as the Blood service. Preview never writes the real preference.
extern bool ash_tray_text(const uint8_t *, size_t, const uint8_t *, size_t, const uint8_t *, size_t);
#define LABEL(s) (const uint8_t *)(s), sizeof(s) - 1

int main(void) {
    wchar_t input[32];
    CHECK(ash_tray_text(LABEL("Input %d"), LABEL("輸入 %d"), LABEL("输入 %d")));
    CHECK(ash_tray_text(LABEL("Sound"), LABEL("聲音"), LABEL("声音")));
    CHECK(!ash_tray_text(LABEL("Bad"), LABEL("A\0B"), LABEL("C")));
    CHECK(!ash_tray_text(LABEL("Bad %d"), LABEL("A %d %s"), LABEL("C %d")));
    const wchar_t *expected[] = { L"Input 38", L"輸入 38", L"输入 38" };
    const wchar_t *sounds[] = { L"Sound", L"聲音", L"声音" };
    for (int lang = 0; lang < 3; lang++) {
        lang_preview(lang + 1);
        value_name(D_INPUT, 38, input);
        CHECK(!wcscmp(input, expected[lang]));
        CHECK(!wcscmp(tr(L"Sound"), sounds[lang]));
        // A user-created scene called "Sound" must stay literal.
        said_n = 0;
        text(F_BODY, C_TEXT, 0, 0, 100, 30, 0, L"Sound");
        CHECK(said_n == 1 && !wcscmp(said[0].s, L"Sound"));
    }
    printf("ok: English, Traditional and Simplified Chinese tray labels, literal scene names\n");
    // Idle and dry passes are stable. A wheel or keyboard update starts a timer.
    pace = 0.25f;
    CHECK(ease(1, 0.3f) == 0.3f && !moving);
    dry = 1;
    CHECK(ease(1, 0.6f) == 0.3f && !moving);
    dry = 0;
    float v = ease(1, 0.6f);
    CHECK(v > 0.3f && v < 0.6f && moving);
    frame_done(NULL); frame_done(NULL);
    CHECK(arms == 1 && animating);
    for (int n = 0; n < 60 && moving; n++) {
        moving = 0;
        float next = ease(1, 0.6f);
        CHECK(next > v && next <= 0.6f);
        v = next; frame_done(NULL);
    }
    CHECK(v == 0.6f && !moving && !animating && arms == 1 && stops == 1);
    // Hover reversals start from the current value, independent of the slider cache.
    hot = hn = 3;
    dry = 1;
    CHECK(hover() == 0 && !moving);
    dry = 0;
    v = hover();
    CHECK(v > 0 && v < 1 && moving);
    hot = -1;
    float reversed = hover();
    CHECK(reversed > 0 && reversed < v);
    clear_hover();
    CHECK(hover() == 0 && hot == -1 && eased_n == 1);
    // Timer creation failures must allow retries without starving idle refresh.
    reject = 1; frame_done(NULL); CHECK(!animating && arms == 2);
    reject = 0; frame_done(NULL); CHECK(animating && arms == 3);
    visible = 0; frame_done(NULL); CHECK(!animating && stops == 2);
    frame_done(NULL); CHECK(!animating && arms == 3);
    visible = 1; moving = 0; opened = 0.5f;
    frame_done(NULL); CHECK(animating && arms == 4);
    // Reduce Motion interrupts an open transition and snaps all values.
    still = 1; frame_done(NULL); CHECK(stops == 3 && !animating);
    hot = hn; CHECK(hover() == 1 && !moving);
    hot = -1; CHECK(hover() == 0 && !moving);
    CHECK(ease(1, 0.1f) == 0.1f && !moving);
    printf("ok: idle, dry pass, slider frames, hover reversal, menu reset, timers, hidden window, reduced motion\n");
    return 0;
}
