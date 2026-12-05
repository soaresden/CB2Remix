/* Écrans 2D recomposés en 16:9 (large.c) : écran titre, menus, chargements, résultats refaits à la largeur de l'écran,
 * à l'affichage seulement (le jeu dessine toujours du 4:3). */
#ifndef LARGE_H
#define LARGE_H
#include "psx.h"
#include <stddef.h>

extern int large_on;      /* réglage : écrans 2D recomposés en 16:9 (sinon bandes noires) */
extern int large_ecart;   /* éléments posés sur le fond : 0 gardés en place ; 1 ceux collés à un bord suivent le nouveau
                           * bord ; 2 tous écartés proportionnellement du centre */
/* l'image affichée (fond prolongé, éléments replacés) dans fb, *fbw x *fbh pixels 32 bits ; 0 si l'image n'est pas
 * un écran 2D exploitable (vidéo 24 bits, image trop grande) : l'appelant garde son chemin habituel */
int  large_grab(u32 *fb, int *fbw, int *fbh, size_t fb_max);
void large_invalidate(void);   /* fb a été réécrit par un autre chemin : l'image gardée n'y est plus */
int  large_cost_ms10(void);    /* test : dixièmes de ms de la dernière image calculée */

#endif
