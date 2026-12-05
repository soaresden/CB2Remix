/* Version du disque : Cool Boarders 2 européen (SCES-00992, PAL 50 Hz) ou américain (SCUS-94358, NTSC 60 Hz), et
 * option « musiques de l'autre version » (les pistes audio de l'autre disque du joueur, lues directement dans son
 * .chd, .bin/.cue (un ou plusieurs .bin) ou .bin seul, à la place de celles du jeu ; un .iso n'a pas de pistes audio).
 *
 * Version américaine : le code recompilé (build/gen) est pris bloc par bloc seulement si ses mots sont exactement ceux
 * en mémoire, il ne sert donc qu'aux blocs notés en jouant à cette version ; les fonctions lisibles (src/game) sont
 * écrites pour les adresses européennes (variables globales, appels) : coupées. Le menu du Remix (adresses
 * européennes) n'est proposé que sur le disque européen.
 *
 * Correspondance des musiques (appels de musique des deux versions, comme cb2disc.compose_soundtrack de la branche
 * remix) : pistes 2 à 12 identiques (menus 2 et 3, liste des courses 4..12) ; Europe 13..20 = USA 14..21. La piste 13
 * américaine (BGML) n'a pas d'équivalent européen (aucun appel ne la lance avec un numéro fixe, elle n'est pas dans la
 * liste des courses) : elle prend la 13 européenne. Aucune donnée du jeu ici. */
#include "psx.h"
#include "menu.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int cb2_version = CB2_EUROPE;
u32 cb2_ovl = 0x8005AEA8;                 /* adresse de chargement des overlays */
static char boot_exe[64], disc_path[700], exe_dir[700], music_ver[16];
static int music_disc_ver = -1;           /* version du disque de musiques ouvert */

static int version_of(const char *exe) {
    if (!strcmp(exe, "SCES_009.92")) return CB2_EUROPE;
    if (!strcmp(exe, "SCUS_943.58")) return CB2_USA;
    return CB2_AUTRE;
}
const char *version_name(int v) { return v == CB2_EUROPE ? "européenne" : v == CB2_USA ? "américaine" : "inconnue"; }

/* après cd_open : version, région, cadence */
void version_detect(const char *path) {
    snprintf(disc_path, sizeof disc_path, "%s", path);
    cd_image_boot(0, boot_exe, sizeof boot_exe);
    cb2_version = version_of(boot_exe);
    /* région d'après le nom de l'exe : SCUS/SLUS Amérique, SCPS/SLPS/SLPM Japon (NTSC), sinon Europe (PAL) */
    int us = !strncmp(boot_exe, "SCUS", 4) || !strncmp(boot_exe, "SLUS", 4);
    int jp = !strncmp(boot_exe, "SCPS", 4) || !strncmp(boot_exe, "SLPS", 4) || !strncmp(boot_exe, "SLPM", 4);
    cd_licence = us ? 'A' : jp ? 'I' : 'E';
    hw_set_ntsc(us || jp);
    if (cb2_version == CB2_USA) {
        extern int game_on;
        cb2_ovl = 0x8005AB68;
        game_on = 0;
    }
}

/* BIOS à essayer, dans l'ordre : ceux de la région du disque d'abord */
const char *const *version_bios(void) {
    static const char *const pal[] = { "scph5502.bin", "scph7502.bin", "scph1002.bin", "scph7002.bin", "scph5552.bin",
                                       "scph1001.bin", "scph5501.bin", "scph7001.bin", "scph101.bin", 0 };
    static const char *const ntsc[] = { "scph1001.bin", "scph5501.bin", "scph7001.bin", "scph7501.bin", "scph101.bin",
                                        "scph5502.bin", "scph7502.bin", "scph1002.bin", 0 };
    return hw_hz == 60 ? ntsc : pal;
}

/* ------------------------------------------------------------------ musiques de l'autre version */
static int music_ok(void) { return cd_music_ready() && music_disc_ver >= 0 && music_disc_ver != cb2_version; }

static int try_music(const char *path) {
    char exe[64];
    if (!path || !path[0] || !strcmp(path, disc_path) || !cd_image_boot(path, exe, sizeof exe)) return 0;
    int v = version_of(exe);
    if (v == CB2_AUTRE || v == cb2_version || !cd_music_open(path)) return 0;
    music_disc_ver = v;
    snprintf(music_ver, sizeof music_ver, "%s", v == CB2_USA ? "US" : "PAL");
    u8 map[100]; memset(map, 0, sizeof map);
    for (int t = 2; t <= 21; t++) {
        if (cb2_version == CB2_EUROPE && t <= 20) map[t] = (u8)(t <= 12 ? t : t + 1);
        if (cb2_version == CB2_USA) map[t] = (u8)(t <= 13 ? t : t - 1);
    }
    cd_music_map(map);
    snprintf(cfg_music_path, sizeof cfg_music_path, "%s", path);
    return 1;
}

#ifdef _WIN32
static int name_match(const char *n) {
    char l[300]; int k = 0; for (; n[k] && k < 299; k++) l[k] = (char)tolower((unsigned char)n[k]); l[k] = 0;
    return strstr(l, "boarders 2") || strstr(l, "boarders2") || strstr(l, "943.58") || strstr(l, "94358")
        || strstr(l, "009.92") || strstr(l, "00992");
}
static int search_dir(const char *dir) {
    static const char *pat[] = { "*.chd", "*.cue", "*.bin" };   /* pas de .iso : il n'a pas les pistes audio */
    for (int p = 0; p < 3; p++) {
        char q[800]; snprintf(q, sizeof q, "%s%s", dir, pat[p]);
        WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(q, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        int found = 0;
        do {
            if (!name_match(fd.cFileName)) continue;
            char f[800]; snprintf(f, sizeof f, "%s%s", dir, fd.cFileName);
            if (try_music(f)) { found = 1; break; }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
        if (found) return 1;
    }
    return 0;
}
#endif

/* cherche et ouvre l'autre disque s'il ne l'est pas (chemin donné, sinon dossiers du disque et de l'exe) ; sert
 * aussi à regions.c ; renvoie sa version, -1 s'il est introuvable */
int version_other_open(void) {
    if (!music_ok() && (cb2_version == CB2_EUROPE || cb2_version == CB2_USA)) {
        if (!try_music(cfg_music_path)) {
#ifdef _WIN32
            char d[700]; snprintf(d, sizeof d, "%s", disc_path);
            char *a = strrchr(d, '/'), *b = strrchr(d, '\\'); if (b > a) a = b;
            if (a) a[1] = 0; else snprintf(d, sizeof d, ".\\");
            if (!search_dir(d) && exe_dir[0]) search_dir(exe_dir);
#endif
        }
    }
    return music_ok() ? music_disc_ver : -1;
}
/* applique cfg.music ; 1 si les musiques de l'autre version jouent */
int version_music_apply(void) {
    if (cfg.music) version_other_open();
    int on = cfg.music && music_ok();
    cd_music_enable(on);
    return on;
}
void version_set_exe_dir(const char *dir) { snprintf(exe_dir, sizeof exe_dir, "%s", dir); }

/* ligne du menu (onglet SON) */
const char *version_music_label(void) {
    static char s[64];
    if (cb2_version == CB2_AUTRE) return "de ce disque";
    if (!cfg.music) return "de ce disque";
    if (!music_ok()) return "autre version introuvable";
    snprintf(s, sizeof s, "de la version %s", music_ver);
    return s;
}
