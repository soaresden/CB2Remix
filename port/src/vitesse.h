/* Sensation de vitesse dans l'image agrandie (x2 à x4) : flocons et poudreuse qui filent vers la caméra, projections
 * de la planche, bouffées de poudreuse à la réception, flocons sur l'objectif (vitesse.c).
 * Rien ne touche le jeu : le mouvement de la caméra est déduit des matrices que le jeu donne au GTE, l'effet est peint
 * sur l'image affichée seulement. */
#ifndef VITESSE_H
#define VITESSE_H
#include "psx.h"

extern int fx_speed;                   /* réglage du menu (0 : coupé) */
extern int vit_course;                 /* posé par main.c : un overlay de course est chargé */

/* GTE (gte.c) : vit_gte_on vaut 1 si l'effet veut les projections ; vit_gte_dirty : matrice ou translation changée */
extern int vit_gte_on, vit_gte_dirty;
void vit_gte_group(const s16 m[3][3], const s32 tr[3], s32 ofx, s32 ofy, u16 h);   /* nouveau groupe de sommets */
void vit_gte_vertex(double x, double y, double z, int sx, int sy);   /* un sommet (espace de la caméra, écran) */

/* image affichée (couleurs 0xRRGGBB, W x H, tirée de buf à l'échelle S depuis le pixel agrandi (X, Y)) : effet peint
 * par-dessus */
void vit_post(u32 *fb, const u16 *buf, int S, int X, int Y, int W, int H);   /* comme fx_post */
extern float vit_alpha;                /* instant affiché entre les deux dernières images du jeu (1 : la dernière) */
#endif
