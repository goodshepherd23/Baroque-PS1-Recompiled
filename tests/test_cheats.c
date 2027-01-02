/* The cheats module against a stand-in for the game's memory.
 *   cc -Ipsxrecomp/runtime/include tests/test_cheats.c src/baroque_cheats.c -o test_cheats
 *   ./test_cheats <an empty folder>
 * With -DWITH_PANEL and recomp-ui's two runtime C files it also draws the panel (panel.ppm). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mod_plugins.h"

int baroque_cheated(void);

static uint8_t ram[0x200000];
static int started, fails, checks;
static const char* folder;
static PSXModMenuSwitch sw[16];
static int sw_count;
static PSXModVBlankCallback tick;

int psx_mod_game_started(void) { return started; }
uint16_t psx_mod_read_half(uint32_t a) { a &= 0x1FFFFF; return (uint16_t)(ram[a] | ram[a + 1] << 8); }
void psx_mod_write_half(uint32_t a, uint16_t v) { a &= 0x1FFFFF; ram[a] = (uint8_t)v; ram[a + 1] = (uint8_t)(v >> 8); }
int psx_mod_register_menu_switch(const PSXModMenuSwitch* s) { sw[sw_count++] = *s; return 1; }
int psx_mod_register_game_vblank(PSXModVBlankCallback c) { tick = c; return 1; }
int psx_mod_settings_folder(char* out, uint32_t n) { snprintf(out, n, "%s", folder); return folder[0] != 0; }

static void check(int ok, const char* what) { checks++; if (!ok) { fails++; printf("FAIL %s\n", what); } }
static void put(uint32_t a, uint16_t v) { psx_mod_write_half(a, v); }
static uint16_t at(uint32_t a) { return psx_mod_read_half(a); }
static char* ini(void) {
    static char text[256]; char path[600]; FILE* f; size_t n = 0;
    snprintf(path, sizeof path, "%s/cheats.ini", folder);
    f = fopen(path, "rb"); if (f) { n = fread(text, 1, 255, f); fclose(f); } text[n] = 0; return text;
}

#if defined(WITH_PANEL)
#include "recomp_runtime_ui.h"
static int g_get(void* c, const RecompRuntimeUiItem* i, int* v) { int n; (void)c; for (n = 0; n < sw_count; n++) if (!strcmp(i->key, sw[n].key)) { *v = sw[n].get(); return 1; } *v = 0; return 1; }
static int g_set(void* c, const RecompRuntimeUiItem* i, int v) { int n; (void)c; for (n = 0; n < sw_count; n++) if (!strcmp(i->key, sw[n].key)) return sw[n].enabled() && sw[n].set(v); return 0; }
static int g_on(void* c, const RecompRuntimeUiItem* i) { int n; (void)c; for (n = 0; n < sw_count; n++) if (!strcmp(i->key, sw[n].key)) return sw[n].enabled(); return 1; }
static void draw(RecompRuntimeUi* ui, const char* name) {
    static uint32_t px[640 * 480]; char path[600]; FILE* f; int i;
    for (i = 0; i < 640 * 480; i++) px[i] = 0xFF304050u;
    recomp_runtime_ui_render_argb8888(ui, px, 640, 480, 640 * 4);
    snprintf(path, sizeof path, "%s/%s.ppm", folder, name); f = fopen(path, "wb"); fprintf(f, "P6\n640 480\n255\n");
    for (i = 0; i < 640 * 480; i++) { fputc(px[i] >> 16 & 255, f); fputc(px[i] >> 8 & 255, f); fputc(px[i] & 255, f); } fclose(f);
}
static void panel(void) {
    RecompRuntimeUiItem items[16]; RecompRuntimeUiStandardConfig c; RecompRuntimeUi* ui; int i, before;
    memset(items, 0, sizeof items); memset(&c, 0, sizeof c);
    for (i = 0; i < sw_count; i++) { items[i].key = sw[i].key; items[i].section = sw[i].section; items[i].label = sw[i].label; items[i].description = sw[i].description; items[i].type = RECOMP_RUNTIME_UI_BOOL; items[i].maximum = 1; items[i].step = 1; }
    c.menu.title = "Runtime settings"; c.menu.subtitle = "Paused - live settings and session tools"; c.menu.theme = "psx"; c.menu.accept_label = "Enter / Cross"; c.menu.back_label = "Esc / Circle";
    c.menu.callbacks.get_value = g_get; c.menu.callbacks.set_value = g_set; c.menu.callbacks.is_enabled = g_on;
    c.features = RECOMP_RUNTIME_UI_STANDARD_FULLSCREEN | RECOMP_RUNTIME_UI_STANDARD_LINEAR_FILTER | RECOMP_RUNTIME_UI_STANDARD_VOLUME | RECOMP_RUNTIME_UI_STANDARD_RESUME;
    c.window_scale_max = 4; c.extra_items = items; c.extra_item_count = (size_t)sw_count;
    ui = recomp_runtime_ui_create_standard(&c); check(ui != NULL, "the panel is made"); if (!ui) return;
    recomp_runtime_ui_open(ui);
    for (i = 0; i < 4; i++) recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_DOWN, 1, 0);
    draw(ui, "sections");
    recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_ACCEPT, 1, 0);
    before = sw[0].get(); recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_ACCEPT, 1, 0);
    check(sw[0].get() != before, "the panel's row flips the cheat outside the tower"); draw(ui, "panel");
    put(0x800BF698u, 0x0105); before = sw[0].get(); recomp_runtime_ui_handle_input(ui, RECOMP_RUNTIME_UI_INPUT_ACCEPT, 1, 0);
    check(sw[0].get() == before, "the panel's row is locked in the tower"); draw(ui, "locked");
    put(0x800BF698u, 0x0200); if (sw[0].get()) sw[0].set(0);
}
#endif

int main(int argc, char** argv) {
    int i; const uint32_t hp = 0x800BFE80u, vt = 0x800BFE84u, at_ = 0x800BFE88u, df = 0x800BFE8Eu, loc = 0x800BF698u;
    folder = argc > 1 ? argv[1] : ".";
    check(sw_count == 3 && tick != NULL, "three switches and the frame call are registered");
    if (sw_count != 3 || !tick) return 1;
    if (argc > 2) {   /* second run: what a launcher wrote */
        tick(); check(sw[0].get() && !sw[1].get() && sw[2].get(), "the launcher's file is read"); started = 1;
        put(hp, 5); put(hp + 2, 40); tick(); check(at(hp) == 40, "the launcher's cheat works from the start");
        printf("%d checks, %d failed\n", checks, fails); return fails != 0;
    }
    for (i = 0; i < 3; i++) { check(!sw[i].get(), "off at first"); check(!sw[i].enabled(), "locked before a game is loaded"); }
    tick(); check(ini()[0] == 0, "no file is written without a switch");
    started = 1; put(loc, 0x0000); put(hp, 12); put(hp + 2, 48); put(vt, 3); put(vt + 2, 60); put(at_, 7); put(at_ + 2, 7); put(at_ + 4, 11); put(df, 5); put(df + 2, 5); put(df + 4, 9);
    for (i = 0; i < 5; i++) tick();
    check(at(hp) == 12 && at(vt) == 3 && at(at_) == 7 && at(df) == 5 && !baroque_cheated(), "nothing changes while all are off");
    check(sw[0].enabled(), "usable in the Outer World");
    put(loc, 0x0203); check(!sw[0].enabled(), "locked in the other dungeon");
    put(loc, 0x0100); check(!sw[0].enabled(), "locked on 1F");
    put(loc, 0x0101); check(!sw[0].enabled(), "locked on 2F"); put(loc, 0x0118); check(!sw[2].enabled(), "locked on 25F"); put(loc, 0x0000);
    check(sw[0].set(1), "HP on"); check(!strcmp(ini(), "[Cheats]\nInfiniteHP=1\nInfiniteVitality=0\nMaxStats=0\n"), "the file holds it");
    tick(); check(at(hp) == 48 && at(hp + 2) == 48 && at(vt) == 3 && baroque_cheated(), "only HP is filled");
    put(loc, 0x0103); put(hp, 1); tick(); check(at(hp) == 48, "it keeps working in the tower"); put(loc, 0x0000);
    sw[0].set(0); put(hp, 9); tick(); check(at(hp) == 9, "off again");
    sw[1].set(1); tick(); check(at(vt) == 60 && at(hp) == 9, "vitality"); sw[1].set(0);
    sw[2].set(1); tick(); check(at(at_) == 99 && at(at_ + 2) == 99 && at(df) == 99 && at(df + 2) == 99, "stats"); check(at(at_ + 4) == 11 && at(df + 4) == 9, "the totals are the game's own"); sw[2].set(0);
    sw[0].set(1); put(hp, 0); put(hp + 2, 0); tick(); check(at(hp) == 0, "nothing on the title screen"); check(!sw[0].enabled(), "locked on the title screen"); put(hp + 2, 5000); tick(); check(at(hp) == 0, "nothing with an impossible maximum");
    put(hp, 9); put(hp + 2, 48); sw[0].set(0);
#if defined(WITH_PANEL)
    panel();
#endif
    printf("%d checks, %d failed\n", checks, fails); return fails != 0;
}
