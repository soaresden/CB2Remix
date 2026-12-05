/* Matières des costumes : les vêtements des riders (pull, pantalon, veste, gants, bonnet…) rendus avec de la matière
 * (maille, toile, nylon, laine, cuir) en x2 à x4, à partir des texels d'origine lus dans la mémoire vidéo. */
#ifndef COSTUMES_H
#define COSTUMES_H
#include <stdint.h>

extern int costumes_on;            /* réglage « Matières des costumes » (menu AFFICHAGE), coupé en graphismes d'origine (F2) */

/* Avant un lot de primitives : la texture (page, profondeur, palette) de ce triangle est-elle un costume reconnu ?
 * Renvoie l'image F fois plus fine de la zone reconnue (u16 15 bits, 0 = transparent ; *ru0, *rv0, *rw, *rh : la zone
 * en texels de la page), ou NULL. vram : mémoire vidéo (1024 x 512) où lire texels et palette. L'image peut être en
 * cours de calcul : costumes_build_part doit tourner (sur tous les cœurs) avant le dessin du lot. */
const uint16_t *costumes_find(const uint16_t *vram, int pg_x, int pg_y, int depth, int clut_x, int clut_y, int u0, int v0, int u1, int v1, int F, int *ru0, int *rv0, int *rw, int *rh);
void costumes_trace(const uint16_t *vram, int pg_x, int pg_y, int depth, int clut_x, int clut_y, int u0, int v0, int u1, int v1);   /* outil (CB2_COSTUMES_TRACE) */
void costumes_pass(void);          /* début d'un lot */
int  costumes_pending(void);       /* images à calculer pour ce lot ? */
void costumes_build_part(int t, int N);   /* calcule la part t / N des images en attente */

#endif
