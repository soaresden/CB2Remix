/* Tenues et planches perso (custom.c) : dossiers customcostumes/ et customboards/ à côté de l'exe. */
#ifndef CUSTOM_H
#define CUSTOM_H
#include "psx.h"
#include "menu.h"
#include <stdio.h>

/* lit dir/customcostumes/ et dir/customboards/ (dir : dossier finissant par / ou \, ou 0 : rien) ; à appeler une fois
 * la carte mémoire ouverte et le disque reconnu */
void custom_init(const char *dir);
/* cdrom.c : secteur lu sur le disque (lba absolu, raw : 2352 octets) ; remplacé par celui des tenues perso s'il y a lieu */
void custom_sector(u32 lba, u8 *raw);
/* onglet PERSO du menu (menu.c) */
int  custom_menu_lines(MenuLine *out);
int  custom_menu_input(int line, int d);
/* cb2native.ini : une ligne lue (1 si elle est à nous), puis nos lignes à l'enregistrement */
int  custom_ini(const char *line);
void custom_ini_save(FILE *f);
/* messages du chargement (fichiers lus, erreurs) recopiés dans le journal de la fenêtre */
void custom_journal(FILE *f);
/* tests : secteurs servis à la place de ceux du disque ([u32 lba ISO][2048 octets], triés) dans path, et la carte
 * mémoire vue par le jeu dans path.mcd (si une planche perso est active) */
int  custom_dump(const char *path);
#ifdef _WIN32
#include <windows.h>
/* aperçu de la ligne choisie de l'onglet PERSO (planche : dessus et dessous ; tenue : sa texture) dans (x0,y0)-(x1,y1) */
void custom_dessine(HDC dc, int x0, int y0, int x1, int y1, int line);
#endif

#endif
