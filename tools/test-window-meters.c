// Build like test-panel-motion.c, excluding window.c instead of panel.c.
// Exercise the shared reply from both sides without hardware or a real window.
#include "../native/ash.h"
#include <assert.h>
#define ash_get test_get
#define ash_count test_count
#define ash_id test_id
#define audio_watch(on) ((void)0)
#define display_watch(panel,on) ((void)0)
#define display_get(id,f) 0
#define tray_mode() 0
#define tray_bright_pref() 0
#define cfg_int(key,def) (def)
#define update_get(f) 0
#define plugin_count() 0
#include "../native/window.c"

static int level, output, volume = 60, apps = 1;
int32_t test_count(int32_t kind) { return kind == K_APP ? apps : kind == K_DEVICE; }
uint32_t test_id(int32_t kind, int32_t index) { return index + 10; }
int32_t test_get(int32_t kind, uint32_t id, int32_t field) {
    if (field == A_VOL) return volume;
    if (field == A_LEVEL) return kind == K_APP ? level : 0;
    if (field == A_ON) return output;
    return 0;
}
int main(void) {
    static Exchange x;
    resident = client = &x;
    assert(changed(PAGE_SOUND) == 1 && x.meter_count == 2 && !x.polling);
    assert(!changed(PAGE_SOUND));
    level = 70;
    assert(changed(PAGE_SOUND) == 2 && x.polling);
    assert(ash_ui_meter(K_APP, 10, A_LEVEL) == 70);
    assert(ash_ui_meter(K_DEVICE, 10, A_LEVEL) == 0);
    assert(ash_ui_meter(K_APP, 11, A_LEVEL) == -1);
    output = 23;
    assert(changed(PAGE_SOUND) == 2 && ash_ui_meter(K_APP, 10, A_ON) == 23);
    level = 0; output = 0;
    assert(changed(PAGE_SOUND) == 2 && !x.polling);
    volume = 42; level = 50;
    assert(changed(PAGE_SOUND) == 1);
    apps = 0;
    assert(changed(PAGE_SOUND) == 1 && ash_ui_meter(K_APP, 10, A_LEVEL) == -1);
    apps = 96;
    assert(changed(PAGE_SOUND) == 1 && !x.meter_count);
    level = 28;
    assert(changed(PAGE_SOUND) == 1);
    assert(changed(PAGE_DISPLAYS) == 1 && !x.meter_count);
    puts("Sound meter snapshots, playback, routing, volume, removal and capacity fallback passed");
}
