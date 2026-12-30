// Exercise the production tray queue without opening a window or changing a display.
#include "../native/ash.h"
#include <assert.h>
#include <dwmapi.h>
#include <shellapi.h>
static int dim_posts, icon_posts, queries, positions, writes, alpha, destroyed;
static int reject_dim, timer_id, interval, icons;
static BOOL post(UINT msg) {
    if (msg == WM_APP + 4 && reject_dim) return FALSE;
    if (msg == WM_APP + 4) ++dim_posts;
    if (msg == WM_APP + 5) ++icon_posts;
    return TRUE;
}
static BOOL bounds(DEVMODEW *mode) {
    ++queries;
    mode->dmPosition.x = -1920;
    mode->dmPelsWidth = 1920;
    mode->dmPelsHeight = 1080;
    return TRUE;
}
#define PostMessageW(h,m,w,l) post(m)
#define SetTimer(h,id,ms,cb) (timer_id = (id), interval = (ms), 1)
#define KillTimer(h,id) (timer_id = 0)
#define display_count() 0
#define display_primary() 0
#define cfg_int(key,fallback) (fallback)
#define icon_tray(px,level) NULL
#define Shell_NotifyIconW(op,data) (++icons, TRUE)
#define EnumDisplaySettingsW(g,i,m) bounds(m)
#define CreateWindowExW(...) ((HWND)(uintptr_t)1)
#define SetWindowDisplayAffinity(...) ((void)0)
#define SetWindowPos(...) (++positions)
#define SetLayeredWindowAttributes(h,c,a,f) (++writes, alpha = (a))
#define DestroyWindow(h) (++destroyed)
#include "../native/tray.c"

int main(void) {
    InitializeCriticalSection(&dim_cs);
    tray = (HWND)(uintptr_t)1;
    for (int i = 0; i < 1000; ++i) {
        dim_set(1, L"first", 1 + i % 90);
        dim_set(2, L"second", 90 - i % 90);
        tray_level_changed();
    }
    assert(dim_posts == 1 && icon_posts == 1 && writes == 0);
    proc(tray, WM_LEVEL, 0, 0);
    assert(timer_id == 6 && interval == 80 && !icons);
    tray_level_changed();
    assert(icon_posts == 1);
    proc(tray, WM_TIMER, 6, 0);
    assert(!timer_id && !level_pending && icons == 1);
    tray_level_changed();
    assert(icon_posts == 2);
    dim_apply(0);
    assert(queries == 2 && positions == 4 && writes == 4);
    assert(alpha == (100 - 81) * 255 / 100 && !dim_pending);
    dim_set(2, L"second", 81);
    dim_moved(1, L"first");
    assert(dim_posts == 1);
    for (int i = 1; i < 100; ++i) {
        dim_set(2, L"second", i);
        dim_apply(0);
        assert(alpha == (100 - i) * 255 / 100);
    }
    assert(dim_posts == 100 && queries == 2 && positions == 4 && writes == 202);
    dim_moved(1, L"third");
    dim_apply(0);
    assert(queries == 3 && positions == 6);
    dim_apply(1);
    assert(queries == 5 && positions == 10);
    reject_dim = 1;
    dim_set(1, L"third", 100);
    assert(!dim_pending);
    reject_dim = 0;
    dim_set(1, L"third", 100);
    assert(dim_pending);
    dim_set(2, L"second", 100);
    dim_apply(0);
    assert(!dimmed() && destroyed == 4);
    DeleteCriticalSection(&dim_cs);
    puts("1000 paired updates: one dim message, one icon message. Geometry, opacity and reset passed.");
    return 0;
}
