#include "ash.h"
// Store servicing owns the application and bundled plugins.
void update_begin(void) {}
void update_start(void) {}
void update_stop(void) {}
int update_get(int f) { return 0; }
void update_set(int f, int v) {}
void update_text(int f, wchar_t *out, size_t cap) { if (cap) *out = 0; }
int update_notes(uint8_t *out, size_t cap) { return 0; }
int shop_count(void) { return 0; }
int shop_get(uint32_t id, int f) { return -1; }
void shop_fetch(uint32_t id) {}
void shop_name(uint32_t id, wchar_t *out, size_t cap) { if (cap) *out = 0; }
