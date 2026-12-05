#ifndef MENU_H
#define MENU_H
#include "psx.h"
#include <stdio.h>

typedef struct { int fullscreen, aspect, smooth, volume, scale, res, subpix, persp, interp, hdtex, hd2d, skip_intro, jauge, music, snow, light, remix_menu, menu_cont, autoq, arbres, speed, tissus; } Settings;   /* aspect : 0 auto, 1 4:3, 2 16:9 ; scale 0..3 = fenêtre ; res 0..3 = rendu x1..x4 ; subpix : sommets précis ; persp : perspective des textures ; interp : images interpolées ; hdtex : textures lissées ; hd2d : textes redessinés ; skip_intro : démarrage à l'écran titre ; jauge : jauge de charge des figures ; music : musiques de l'autre version ; snow : neige poudreuse ; light : éclairage réaliste ; remix_menu : entrée REMIX du menu du jeu visible (0 : cachée, le menu F1 la remplace) ; menu_cont : la musique des menus reprend où elle en était au lieu de repartir du début (cdrom.c) ; autoq : qualité automatique (main.c : baisse les réglages quand l'image affichée dépasse son budget de temps, les remonte ensuite) ; arbres : arbres redessinés (arbres.c) ; speed : sensation de vitesse (neige dans la figure) ; tissus : tissus HD des costumes des riders (costumes.c) */
extern Settings cfg;
extern char cfg_music_path[700];      /* disque des musiques de l'autre version (musiques_de= dans le .ini) */
extern int menu_open, menu_tab, menu_cursor;
extern int menu_action;           /* demandé depuis le menu (onglet CONFORT) : 1 sauvegarde rapide, 2 la recharger */
extern char menu_auto_status[120];  /* réglage automatique en cours (main.c), montré en bas du menu ; vide : aucun */

typedef struct { char label[64]; char value[40]; } MenuLine;
#define MENU_NL 24           /* lignes au plus dans un onglet (AFFICHAGE en a 17) */
enum { MK_UP, MK_DOWN, MK_LEFT, MK_RIGHT, MK_OK, MK_BACK, MK_TAB_PREV, MK_TAB_NEXT };

void menu_init(int has_remix);
int  menu_ntabs(void);
int  menu_tab_perso(void);         /* onglet PERSO : tenues et planches perso (custom.c) */
const char *menu_tab_name(int t);
int  menu_lines(MenuLine *out);
int  menu_input(int key);
int  remix_widescreen(void);
void remix_hide_tick(void);       /* à chaque VBlank : l'entrée REMIX du menu des modes cachée (si cfg.remix_menu == 0) */
void settings_load(const char *dir);
void settings_save(void);


/* version du disque (version.c) */
enum { CB2_EUROPE, CB2_USA, CB2_AUTRE };
extern int cb2_version; extern u32 cb2_ovl;
void version_detect(const char *disc);
const char *version_name(int v);
const char *const *version_bios(void);
int  version_music_apply(void);
void version_set_exe_dir(const char *dir);
const char *version_music_label(void);
int  version_other_open(void);

/* contenus de l'autre version : écran titre, panneaux, musique de chargement (regions.c, onglet VERSIONS) */
void regions_apply(void);
int  regions_menu_lines(MenuLine *out);
void regions_menu_toggle(int line);
int  regions_ini(const char *k, int v);
void regions_ini_save(FILE *f);

#endif
