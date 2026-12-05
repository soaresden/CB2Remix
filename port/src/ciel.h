/* Fonds réalistes : le panorama du ciel des courses (montagnes, nuages) redessiné en haute définition. */
#ifndef CIEL_H
#define CIEL_H
#include <stdint.h>

extern int ciel_on;                /* réglage « Fonds réalistes » (menu AFFICHAGE), coupé en graphismes d'origine (F2) */
extern int ciel_sync;              /* 1 : calcul du panorama HD fait tout de suite (tests sans fenêtre) */
extern int ciel_cfg;               /* réglage gardé dans cb2native.ini (fonds_realistes) */

/* la primitive texturée (page, profondeur des couleurs, palette) lit-elle le panorama du ciel ? */
static inline int ciel_reconnait(int pg_x, int pg_y, int depth, int clut_x, int clut_y) {
    return depth == 1 && pg_y == 0 && pg_x >= 640 && clut_x == 768 && clut_y == 511;
}
/* avant un lot de primitives : le panorama de la mémoire vidéo vram (1024 x 512) est-il prêt en HD ? (lance son
 * calcul s'il est nouveau) */
int ciel_prepare(const uint16_t *vram);
/* couleur 15 bits du panorama HD au point (fu, fv) de la page pg_x ; X, Y : pixel de la cible (tramage) */
int ciel_tex(int pg_x, double fu, double fv, int X, int Y, uint16_t *t);

/* outil : panorama HD (w F x h F, 0x00BBGGRR) calculé depuis l'image d'origine src (w x h, 0x00BBGGRR) */
void ciel_genere(const uint32_t *src, int w, int h, int F, uint32_t *out);

#endif
