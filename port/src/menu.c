/* Menu intégré (F1, ou L3+R3 à la manette) : interrupteurs du Remix en direct et réglages de l'affichage et du son.
 * Les interrupteurs sont ceux de l'écran REMIX du jeu (remix/options.py, v85) : bits du mot 0x80057438 (bit à 1 =
 * coupé, sauf les lignes INV), ligne 32 = bit 15 de 0x80057440. Comme l'écran du jeu (`oap`), les mots du jeu liés à
 * KNOCK RIDERS DOWN et WIDESCREEN 16:9 sont réécrits tout de suite ; les autres mods suivent à la scène suivante
 * (`tap` du Remix à chaque chargement d'overlay). */
#include "menu.h"
#include "ciel.h"
#include "costumes.h"
#include "large.h"
#include "custom.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

Settings cfg = { 0, 0, 0, 10, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 1, 1, 0, 1 };
int menu_open, menu_tab, menu_cursor, menu_action;
char menu_auto_status[120];
char cfg_music_path[700];
static int remix;

#define FLAGS 0x57438
#define SIGNW 0x57440
#define INV ((1u << 5) | (1u << 18))

static const char *LINES[33] = {
    "BIG AIR MASTER JUMP AT MAX", "LIVE HALF-PIPE MARKS", "NOTICE WITH UNLOCK SCREEN", "AIR CONTROL", "KNOCK RIDERS DOWN",
    "WIDESCREEN 16:9", "RACE RADAR LINE", "RACE RANKING", "SPECIAL BOARDS ALWAYS", "NEW HARD+MIRROR CUP",
    "BOSS GRAY SNOWMAN IN COMP", "HIDDEN OUTFITS FOR GIRLS", "CAN MAX RIDERS AND BOARD", "BIG AIR MASTER KEYS SHOWN",
    "PROGRESS PAGE (MENU)", "SKIP QUALIFYING (SELECT)", "JICCHI NICK KELLY PARK ICONS", "FALLS AS A NUMBER",
    "UNLOCK EVERYTHING", "SSX STYLE BOOST", "RETRY ROUND (3 PER CUP)", "SSX STYLE BOOST", "REAR VIEW (O)", "REAR VIEW (O)",
    "REAR VIEW (O)", "REAR VIEW (O)", "REAR VIEW (O)", "AIR CONTROL", "AIR CONTROL", "AIR CONTROL", "AIR CONTROL", "-",
    "SIGNATURE ON TITLE SCREEN" };
/* onglets de l'écran REMIX (UNLOCK EVERYTHING, irréversible, reste dans le jeu) */
static const struct { const char *name; int n; int bits[12]; } TABS[] = {
    { "COMP", 11, { 22, 19, 3, 7, 6, 17, 4, 20, 15, 9, 10 } },
    { "FREE", 4, { 23, 21, 17, 27 } },
    { "AIR", 4, { 13, 0, 24, 28 } },
    { "PIPE", 3, { 1, 25, 29 } },
    { "PARK", 3, { 16, 26, 30 } },
    { "GAME", 7, { 11, 12, 8, 14, 2, 5, 32 } } };
#define NREMIX 6
/* mots du jeu réécrits tout de suite (adresse, mot si ON, mot si OFF, bit) */
static const struct { u32 a, on, off; int bit; } PATCH[] = {
    { 0x80028BF4, 0x27BDFFE0, 0x0801CDC5 /* j 0x80073714 (réponse au choc, overlay SBC2) */, 4 },
    { 0x80028BF8, 0xAFBF001C, 0x00000000, 4 },
    { 0x80059288, 0x00001000, 0x00000C00, 5 } };

static u32 rd32(u32 a) { return *(u32 *)(P->ram + (a & 0x1ffffc)); }
static void wr32(u32 a, u32 v) { *(u32 *)(P->ram + (a & 0x1ffffc)) = v; }

int remix_bit_on(int bit) {
    if (bit == 32) return !(*(u16 *)(P->ram + SIGNW) & 0x8000);
    int set = (rd32(0x80000000 | FLAGS) >> bit) & 1;
    return (INV >> bit & 1) ? set : !set;
}
int remix_widescreen(void) { return remix && remix_bit_on(5); }

/* L'entrée REMIX du menu des modes (mod options du Remix : sous OPTIONS, Bas puis X) fait double emploi avec ce menu :
 * cachée par défaut. Son code (remix/options.py) revient en mémoire avec l'overlay MODE_SEL : à chaque VBlank, ses
 * deux instructions sont retrouvées dans les zones où le Remix met son code (motifs uniques) et neutralisées :
 * « alive = 2 » devient « alive = 0 » (la routine des touches laisse alors tout au jeu : plus d'entrée, plus d'écran)
 * et le dessin de l'étiquette REMIX (jal dlogo) devient le saut vers la sortie (j out) qui le suit. Rien sur le disque. */
void remix_hide_tick(void) {
    if (!remix || cfg.remix_menu) return;
    static const u32 Z[][2] = { { 0x800654A8, 0x8006562C }, { 0x8006F680, 0x8006F71C }, { 0x8006F7C4, 0x8006F83C },   /* MODE_SEL */
                                { 0x8003BD98, 0x8003BE10 }, { 0x80040AA4, 0x80040B0C }, { 0x8003EAC4, 0x8003EB30 },   /* exe */
                                { 0x800123C8, 0x80012448 }, { 0x80083844, 0x80083C00 }, { 0x8005C8B0, 0x8005C968 },
                                { 0x800846A8, 0x80085EA8 } };                                                         /* secteurs 84.. de MODE_SEL */
    for (size_t z = 0; z < sizeof Z / sizeof *Z; z++)
        for (u32 a = Z[z][0]; a + 28 <= Z[z][1]; a += 4) {
            u32 w = rd32(a);
            if (w == 0x24080002 && (rd32(a + 4) >> 16) == 0x3C01 && (rd32(a + 8) >> 16) == 0xAC28) wr32(a, 0x24080000);   /* addiu t0, zero, 2 ; lui at ; sw t0, alive(at) */
            else if (w == 0x240C004C && rd32(a + 4) == 0x240D004C && (rd32(a + 8) >> 26) == 3 && (rd32(a + 24) >> 26) == 2)
                wr32(a + 8, rd32(a + 24));                                                                              /* addiu t4/t5, zero, 76 ; jal dlogo ... j out */
        }
}

static void apply_patches(void) {
    u32 fx = rd32(0x80000000 | FLAGS);
    for (size_t i = 0; i < sizeof PATCH / sizeof *PATCH; i++) {
        u32 want = (fx >> PATCH[i].bit & 1) ? PATCH[i].off : PATCH[i].on, cur = rd32(PATCH[i].a);
        if (cur != want && (cur == PATCH[i].on || cur == PATCH[i].off)) wr32(PATCH[i].a, want);
    }
    /* le processeur relit la mémoire à chaque instruction : pas de cache à vider ici */
}

static void remix_toggle(int bit) {
    if (bit == 32) { *(u16 *)(P->ram + SIGNW) ^= 0x8000; return; }
    wr32(0x80000000 | FLAGS, rd32(0x80000000 | FLAGS) ^ (1u << bit));
    if (bit == 4 || bit == 5) apply_patches();
}

void menu_init(int has_remix) { remix = has_remix; menu_tab = remix ? 0 : NREMIX; }

int menu_ntabs(void) { return NREMIX + 5; }
int menu_tab_perso(void) { return NREMIX + 4; }   /* tenues et planches perso (custom.c) */
const char *menu_tab_name(int t) {
    if (t < NREMIX) return TABS[t].name;
    return t == NREMIX ? "AFFICHAGE" : t == NREMIX + 1 ? "SON" : t == NREMIX + 2 ? "CONFORT" : t == NREMIX + 4 ? "PERSO" : "VERSIONS";
}
static int tab_ok(int t) { return t >= NREMIX || remix; }

static const char *ASPECT[3] = { "auto (16:9 si l'option du Remix)", "4:3", "16:9" };
static const char *RES[4] = { "x1 (d'origine)", "x2", "x3", "x4" };
static const char *SCALE[4] = { "640 x 480", "960 x 720", "1280 x 960", "1600 x 1200" };

int menu_lines(MenuLine *out) {
    int n = 0;
    if (menu_tab < NREMIX) {
        for (int i = 0; i < TABS[menu_tab].n; i++) {
            int b = TABS[menu_tab].bits[i];
            snprintf(out[n].label, sizeof out[n].label, "%s", LINES[b]);
            snprintf(out[n].value, sizeof out[n].value, "%s", remix_bit_on(b) ? "ON" : "OFF");
            n++;
        }
    } else if (menu_tab == NREMIX) {
        snprintf(out[n].label, 64, "Plein écran"); snprintf(out[n++].value, 40, "%s", cfg.fullscreen ? "oui" : "non");
        snprintf(out[n].label, 64, "Format de l'image"); snprintf(out[n++].value, 40, "%s", ASPECT[cfg.aspect]);
        snprintf(out[n].label, 64, "Lissage de l'image"); snprintf(out[n++].value, 40, "%s", cfg.smooth ? "doux" : "net (pixels)");
        snprintf(out[n].label, 64, "Résolution interne"); snprintf(out[n++].value, 40, "%s", RES[cfg.res]);
        snprintf(out[n].label, 64, "Précision des sommets"); snprintf(out[n++].value, 40, "%s", cfg.subpix ? "fine (sans tremblement)" : "d'origine (tremblement)");
        snprintf(out[n].label, 64, "Perspective des textures"); snprintf(out[n++].value, 40, "%s", cfg.persp ? "corrigée" : "d'origine (gondole)");
        snprintf(out[n].label, 64, "Textes redessinés (x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.hd2d ? "oui (vectoriels)" : "non (pixels)");
        snprintf(out[n].label, 64, "Textures (en x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.hdtex ? "lissées (essai)" : "d'origine (pixels)");
        snprintf(out[n].label, 64, "Fonds des courses (x2 à x4)"); snprintf(out[n++].value, 40, "%s", ciel_cfg ? "réalistes" : "d'origine (pixels)");
        snprintf(out[n].label, 64, "Arbres redessinés (x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.arbres ? "oui (sapins, haies)" : "non (pixels)");
        snprintf(out[n].label, 64, "Neige poudreuse (x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.snow ? "oui" : "non (texture d'origine)");
        snprintf(out[n].label, 64, "Éclairage réaliste (x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.light ? "oui (occlusion, brume)" : "non");
        snprintf(out[n].label, 64, "Images par seconde"); snprintf(out[n++].value, 40, "%s", cfg.interp ? "fluides (interpolées)" : "d'origine (25 en course)");
        snprintf(out[n].label, 64, "Taille de la fenêtre"); snprintf(out[n++].value, 40, "%s", SCALE[cfg.scale]);
        snprintf(out[n].label, 64, "Sensation de vitesse (x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.speed ? "oui (neige au visage)" : "non");
        snprintf(out[n].label, 64, "Écrans 2D en 16:9 (menus, résultats)"); snprintf(out[n++].value, 40, "%s", large_on ? "recomposés" : "bandes noires");
        snprintf(out[n].label, 64, "Tissus HD des costumes (x2 à x4)"); snprintf(out[n++].value, 40, "%s", cfg.tissus ? "oui (mailles, fils visibles)" : "non (aplats d'origine)");
    } else if (menu_tab == NREMIX + 1) {
        snprintf(out[n].label, 64, "Volume"); snprintf(out[n++].value, 40, "%d %%", cfg.volume * 10);
        if (cb2_version != CB2_AUTRE) { snprintf(out[n].label, 64, "Musiques"); snprintf(out[n++].value, 40, "%s", version_music_label()); }
    } else if (menu_tab == NREMIX + 3) {
        n = regions_menu_lines(out);               /* écran titre, panneaux, musique de chargement (regions.c) */
    } else if (menu_tab == NREMIX + 4) {
        n = custom_menu_lines(out);                /* tenues et planches perso (custom.c) */
    } else {
        snprintf(out[n].label, 64, "Passer l'intro (au prochain lancement)"); snprintf(out[n++].value, 40, "%s", cfg.skip_intro ? "oui" : "non");
        snprintf(out[n].label, 64, "Jauge de charge des figures"); snprintf(out[n++].value, 40, "%s", cfg.jauge ? "oui" : "non");
        snprintf(out[n].label, 64, "Sauvegarde rapide (Entrée : maintenant)"); snprintf(out[n++].value, 40, "F5");
        snprintf(out[n].label, 64, "La recharger (Entrée : maintenant)"); snprintf(out[n++].value, 40, "Maj+F5, F9");
        if (remix) { snprintf(out[n].label, 64, "Entrée REMIX du menu du jeu"); snprintf(out[n++].value, 40, "%s", cfg.remix_menu ? "visible" : "cachée (ce menu la remplace)"); }
        snprintf(out[n].label, 64, "Musique des menus continue"); snprintf(out[n++].value, 40, "%s", cfg.menu_cont ? "oui (reprend où elle en était)" : "non (repart du début)");
        snprintf(out[n].label, 64, "Qualité automatique (si l'image saccade)"); snprintf(out[n++].value, 40, "%s", cfg.autoq ? "oui" : "non");
    }
    return n;
}

int menu_input(int k) {           /* renvoie 1 si un réglage d'affichage a changé */
    MenuLine tmp[MENU_NL]; int n = menu_lines(tmp), changed = 0;
    switch (k) {
    case MK_UP: if (n) menu_cursor = (menu_cursor + n - 1) % n; break;
    case MK_DOWN: if (n) menu_cursor = (menu_cursor + 1) % n; break;
    case MK_TAB_PREV: do menu_tab = (menu_tab + menu_ntabs() - 1) % menu_ntabs(); while (!tab_ok(menu_tab)); menu_cursor = 0; break;
    case MK_TAB_NEXT: do menu_tab = (menu_tab + 1) % menu_ntabs(); while (!tab_ok(menu_tab)); menu_cursor = 0; break;
    case MK_BACK: menu_open = 0; settings_save(); break;
    case MK_LEFT: case MK_RIGHT: case MK_OK: {
        int d = k == MK_LEFT ? -1 : 1;
        if (menu_tab < NREMIX) { if (menu_cursor < TABS[menu_tab].n) remix_toggle(TABS[menu_tab].bits[menu_cursor]); }
        else if (menu_tab == NREMIX) {
            switch (menu_cursor) {
            case 0: cfg.fullscreen ^= 1; break;
            case 1: cfg.aspect = (cfg.aspect + 3 + d) % 3; break;
            case 2: cfg.smooth ^= 1; break;
            case 3: cfg.res = (cfg.res + 4 + d) % 4; break;
            case 4: cfg.subpix ^= 1; break;
            case 5: cfg.persp ^= 1; break;
            case 6: cfg.hd2d ^= 1; break;
            case 7: cfg.hdtex ^= 1; break;
            case 8: ciel_cfg ^= 1; break;
            case 9: cfg.arbres ^= 1; break;
            case 10: cfg.snow ^= 1; break;
            case 11: cfg.light ^= 1; break;
            case 12: cfg.interp ^= 1; break;
            case 13: cfg.scale = (cfg.scale + 4 + d) % 4; break;
            case 14: cfg.speed ^= 1; break;
            case 15: large_on ^= 1; break;
            case 16: cfg.tissus ^= 1; break;
            }
            changed = 1;
        } else if (menu_tab == NREMIX + 1) {
            if (menu_cursor == 1) { cfg.music ^= 1; version_music_apply(); }
            else { cfg.volume += d; if (cfg.volume < 0) cfg.volume = 0; if (cfg.volume > 10) cfg.volume = 10; }
        } else if (menu_tab == NREMIX + 3) regions_menu_toggle(menu_cursor);
        else if (menu_tab == NREMIX + 4) custom_menu_input(menu_cursor, d);
        else switch (menu_cursor + (!remix && menu_cursor >= 4)) {   /* sans Remix, la ligne REMIX (4) n'existe pas */
            case 0: cfg.skip_intro ^= 1; break;
            case 1: cfg.jauge ^= 1; break;
            case 2: case 3: if (k == MK_OK) { menu_action = menu_cursor - 1; menu_open = 0; settings_save(); } break;
            case 4: cfg.remix_menu ^= 1; break;
            case 5: cfg.menu_cont ^= 1; break;
            case 6: cfg.autoq ^= 1; changed = 1; break;
        }
        break;
    }
    }
    return changed;
}

/* ------------------------------------------------------------------ réglages : cb2native.ini à côté de l'exe */
static char ini_path[700];
void settings_load(const char *dir) {
    snprintf(ini_path, sizeof ini_path, "%scb2native.ini", dir);
    FILE *f = fopen(ini_path, "r"); if (!f) return;
    char l[800];
    while (fgets(l, sizeof l, f)) {
        int v; char k[64];
        if (custom_ini(l)) continue;
        if (!strncmp(l, "musiques_de=", 12)) { snprintf(cfg_music_path, sizeof cfg_music_path, "%s", l + 12); cfg_music_path[strcspn(cfg_music_path, "\r\n")] = 0; continue; }
        if (sscanf(l, "%63[^=]=%d", k, &v) != 2) continue;
        if (regions_ini(k, v)) continue;
        if (!strcmp(k, "plein_ecran")) cfg.fullscreen = !!v;
        else if (!strcmp(k, "format")) cfg.aspect = v >= 0 && v < 3 ? v : 0;
        else if (!strcmp(k, "lissage")) cfg.smooth = !!v;
        else if (!strcmp(k, "volume")) cfg.volume = v >= 0 && v <= 10 ? v : 10;
        else if (!strcmp(k, "taille")) cfg.scale = v >= 0 && v < 4 ? v : 0;
        else if (!strcmp(k, "sous_pixel")) cfg.subpix = !!v;
        else if (!strcmp(k, "perspective")) cfg.persp = !!v;
        else if (!strcmp(k, "interpolation")) cfg.interp = !!v;
        else if (!strcmp(k, "textures_hd")) cfg.hdtex = !!v;
        else if (!strcmp(k, "textes_redessines")) cfg.hd2d = !!v;
        else if (!strcmp(k, "musiques_autre_version")) cfg.music = !!v;
        else if (!strcmp(k, "neige_poudreuse")) cfg.snow = !!v;
        else if (!strcmp(k, "eclairage_realiste")) cfg.light = !!v;
        else if (!strcmp(k, "sensation_vitesse")) cfg.speed = !!v;
        else if (!strcmp(k, "resolution")) cfg.res = v >= 1 && v <= 4 ? v - 1 : 1;
        else if (!strcmp(k, "passer_intro")) cfg.skip_intro = !!v;
        else if (!strcmp(k, "jauge_figures")) cfg.jauge = !!v;
        else if (!strcmp(k, "fonds_realistes")) ciel_cfg = !!v;
        else if (!strcmp(k, "entree_remix_jeu")) cfg.remix_menu = !!v;
        else if (!strcmp(k, "musique_menus_continue")) cfg.menu_cont = !!v;
        else if (!strcmp(k, "qualite_auto")) cfg.autoq = !!v;
        else if (!strcmp(k, "arbres")) cfg.arbres = !!v;
        else if (!strcmp(k, "ecrans_2d_16_9")) large_on = !!v;
        else if (!strcmp(k, "tissus_hd")) cfg.tissus = !!v;
    }
    fclose(f);
}
void settings_save(void) {
    if (!ini_path[0]) return;
    FILE *f = fopen(ini_path, "w"); if (!f) return;
    fprintf(f, "plein_ecran=%d\nformat=%d\nlissage=%d\nvolume=%d\ntaille=%d\nresolution=%d\nsous_pixel=%d\nperspective=%d\ninterpolation=%d\ntextures_hd=%d\ntextes_redessines=%d\npasser_intro=%d\njauge_figures=%d\n", cfg.fullscreen, cfg.aspect, cfg.smooth, cfg.volume, cfg.scale, cfg.res + 1, cfg.subpix, cfg.persp, cfg.interp, cfg.hdtex, cfg.hd2d, cfg.skip_intro, cfg.jauge);
    fprintf(f, "musiques_autre_version=%d\nmusiques_de=%s\n", cfg.music, cfg_music_path);
    fprintf(f, "fonds_realistes=%d\n", ciel_cfg);
    fprintf(f, "ecrans_2d_16_9=%d\n", large_on);
    fprintf(f, "neige_poudreuse=%d\neclairage_realiste=%d\n", cfg.snow, cfg.light);
    fprintf(f, "entree_remix_jeu=%d\n", cfg.remix_menu);
    fprintf(f, "musique_menus_continue=%d\nqualite_auto=%d\n", cfg.menu_cont, cfg.autoq);
    fprintf(f, "arbres=%d\n", cfg.arbres);
    fprintf(f, "sensation_vitesse=%d\n", cfg.speed);
    fprintf(f, "tissus_hd=%d\n", cfg.tissus);
    regions_ini_save(f);
    custom_ini_save(f);
    fclose(f);
}
