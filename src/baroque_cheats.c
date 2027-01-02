/* Cheats, switched in the in-game settings panel (F1, "Cheats") or on the
 * game's page in RecompLauncher. Both use cheats.ini beside settings.toml:
 *
 *   [Cheats]
 *   InfiniteHP=0
 *
 * They can be switched in the Outer World only, not in the tower.
 * Those that are on keep working inside. The launcher's switches are read once,
 * at the start of the game.
 *
 * The player block sits at 0x800BFE74 in the main EXE's data (checked against
 * the game's own status screen and HUD code at 0x8003fca4):
 *   +0x00 u8  level           +0x04 u32 EXP
 *   +0x0C u16 HP now/max      +0x10 u16 Vitality now/max
 *   +0x14 u16 Attack x2       +0x1A u16 Defence x2   (third value of each is
 *                                                     the total with equipment,
 *                                                     which the game recomputes)
 * The location is at 0x800BF698: high byte region, low byte floor from 0. Region
 * 0 is the Outer World, 1 the tower (0x0100 is its 1F), 2 another dungeon.
 * Nothing is written until a game is loaded (max HP 1-999), so the title screen
 * and the intro are left alone. Using any cheat makes later achievement unlocks
 * Casual. */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include "mod_plugins.h"

#define BQ_LOCATION    0x800BF698u
#define BQ_PLAYER_HP   0x800BFE80u
#define BQ_PLAYER_VT   0x800BFE84u
#define BQ_PLAYER_ATK  0x800BFE88u
#define BQ_PLAYER_DEF  0x800BFE8Eu

enum { CHEAT_HP, CHEAT_VT, CHEAT_STATS, CHEAT_COUNT };
static const char* const kKeys[CHEAT_COUNT] = {
    "InfiniteHP", "InfiniteVitality", "MaxStats"
};

static int s_on[CHEAT_COUNT];
static int s_read;      /* cheats.ini has been looked at */
static int s_cheated;   /* a cheat has changed something in this run */

int baroque_cheated(void) { return s_cheated; }

static int in_game(void) {
    uint16_t max_hp;
    if (!psx_mod_game_started()) return 0;
    max_hp = psx_mod_read_half(BQ_PLAYER_HP + 2);
    return max_hp > 0 && max_hp <= 999;
}

static int outside_tower(void) {
    return in_game() && (psx_mod_read_half(BQ_LOCATION) >> 8) == 0;
}

static int ini_path(char* out, size_t size, const char* suffix) {
    char folder[1024];
    int n;
    if (!psx_mod_settings_folder(folder, sizeof(folder))) return 0;
    n = snprintf(out, size, "%s/cheats.ini%s", folder, suffix);
    return n > 0 && (size_t)n < size;
}

/* The path is UTF-8; fopen on Windows would read it as the system's own code page. */
static FILE* open_utf8(const char* path, const char* mode) {
#if defined(_WIN32)
    wchar_t wide[1100], wide_mode[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1100) ||
        !MultiByteToWideChar(CP_UTF8, 0, mode, -1, wide_mode, 8))
        return NULL;
    return _wfopen(wide, wide_mode);
#else
    return fopen(path, mode);
#endif
}

static int replace_utf8(const char* from, const char* to) {
#if defined(_WIN32)
    wchar_t a[1100], b[1100];
    return MultiByteToWideChar(CP_UTF8, 0, from, -1, a, 1100) &&
           MultiByteToWideChar(CP_UTF8, 0, to, -1, b, 1100) &&
           MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING);
#else
    return rename(from, to) == 0;
#endif
}

static void read_ini(void) {
    char path[1100], line[256];
    FILE* f;
    int i;
    if (s_read || !ini_path(path, sizeof(path), "")) return;
    s_read = 1;
    f = open_utf8(path, "rb");
    if (!f) return;
    while (fgets(line, sizeof(line), f)) {
        char key[64], value[64];
        if (sscanf(line, " %63[A-Za-z] = %63s", key, value) != 2) continue;
        for (i = 0; i < CHEAT_COUNT; i++)
            if (strcmp(key, kKeys[i]) == 0)
                s_on[i] = strcmp(value, "1") == 0 || strcmp(value, "\"1\"") == 0;
    }
    fclose(f);
    for (i = 0; i < CHEAT_COUNT; i++)
        if (s_on[i]) fprintf(stderr, "[cheats] %s on\n", kKeys[i]);
}

/* Written to a second file first, so the launcher never reads half of it. */
static int write_ini(void) {
    char path[1100], fresh[1100];
    FILE* f;
    int i, ok;
    if (!ini_path(path, sizeof(path), "") || !ini_path(fresh, sizeof(fresh), ".new"))
        return 0;
    f = open_utf8(fresh, "wb");
    if (!f) return 0;
    ok = fputs("[Cheats]\n", f) >= 0;
    for (i = 0; i < CHEAT_COUNT; i++)
        ok = fprintf(f, "%s=%d\n", kKeys[i], s_on[i]) > 0 && ok;
    ok = fclose(f) == 0 && ok;
    return ok && replace_utf8(fresh, path);
}

/* The switch counts even when it could not be saved; it is then off again at the next start. */
static int set_cheat(int cheat, int on) {
    read_ini();
    s_on[cheat] = on ? 1 : 0;
    fprintf(stderr, "[cheats] %s %s\n", kKeys[cheat], on ? "on" : "off");
    if (!write_ini()) fprintf(stderr, "[cheats] cheats.ini was not written\n");
    return 1;
}

/* Keeps "now" at "max" for a now/max pair. */
static void fill(uint32_t addr) {
    uint16_t now = psx_mod_read_half(addr), max = psx_mod_read_half(addr + 2);
    if (max == 0 || max > 999 || now >= max) return;
    psx_mod_write_half(addr, max);
    s_cheated = 1;
}

static void put_99(uint32_t addr) {
    if (psx_mod_read_half(addr) == 99) return;
    psx_mod_write_half(addr, 99);
    s_cheated = 1;
}

static void apply_cheats(void) {
    read_ini();
    if (!in_game()) return;
    if (s_on[CHEAT_HP]) fill(BQ_PLAYER_HP);
    if (s_on[CHEAT_VT]) fill(BQ_PLAYER_VT);
    if (s_on[CHEAT_STATS]) {
        put_99(BQ_PLAYER_ATK);
        put_99(BQ_PLAYER_ATK + 2);
        put_99(BQ_PLAYER_DEF);
        put_99(BQ_PLAYER_DEF + 2);
    }
}

static int get_hp(void) { return s_on[CHEAT_HP]; }
static int set_hp(int on) { return set_cheat(CHEAT_HP, on); }
static int get_vt(void) { return s_on[CHEAT_VT]; }
static int set_vt(int on) { return set_cheat(CHEAT_VT, on); }
static int get_stats(void) { return s_on[CHEAT_STATS]; }
static int set_stats(int on) { return set_cheat(CHEAT_STATS, on); }

PSX_MOD_CONSTRUCTOR(baroque_register_cheats) {
    /* the panel shows about 38 characters of a description */
    static const PSXModMenuSwitch items[CHEAT_COUNT] = {
        { "baroque.cheat.hp", "Cheats", "Infinite HP",
          "HP stays full. Set outside the tower.",
          get_hp, set_hp, outside_tower },
        { "baroque.cheat.vitality", "Cheats", "Infinite Vitality",
          "Vitality full. Set outside the tower.",
          get_vt, set_vt, outside_tower },
        { "baroque.cheat.stats", "Cheats", "Attack and Defence 99",
          "Kept in saves. Set outside the tower.",
          get_stats, set_stats, outside_tower },
    };
    int i;
    for (i = 0; i < CHEAT_COUNT; i++) psx_mod_register_menu_switch(&items[i]);
    psx_mod_register_game_vblank(apply_cheats);
}
