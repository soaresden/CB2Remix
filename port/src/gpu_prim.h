/* Primitives du GPU logiciel (gpu.c), partagées avec la recomposition 16:9 des écrans 2D (large.c). */
#ifndef GPU_PRIM_H
#define GPU_PRIM_H
#include "psx.h"
#include "fx.h"

/* ------------------------------------------------------------------ état de dessin d'une primitive
 * Copié avec chaque primitive : la mémoire agrandie est dessinée plus tard (par lots, sur plusieurs cœurs). */
typedef struct {
    int pg_x, pg_y, pg_depth, clut_x, clut_y;
    int twmx, twox, twmy, twoy;       /* fenêtre de texture : u = (u & ~twm) | two */
    int semi_mode, set_mask, check_mask;
    int cx1, cy1, cx2, cy2;           /* zone de dessin (coordonnées d'origine, incluses) */
} RState;

#define FP 256                        /* sommets des polygones en 1/256 de pixel */
typedef struct { int x, y, r, g, b, u, v; int fx, fy; int pfx, pfy; float z; u32 id; FxV fe; } Vtx;   /* x, y entiers ; fx, fy en 1/FP ; pfx, pfy : position exacte du GTE si connue (pour l'aperçu du menu) ; z profondeur (0 : inconnue) ; id : identité du sommet (0 : aucune) ; fe : pour les effets (fx.c) */
typedef struct {
    int kind;                         /* 0 triangle, 1 rectangle, 2 remplissage */
    RState st;
    Vtx v[3]; int bias[3];            /* triangle : sens direct, règle haut-gauche */
    int gouraud, textured, raw, semi, dth, persp;   /* persp : textures corrigées en perspective */
    int minx, miny, maxx, maxy;
    int w, h, flipx, flipy, col;      /* rectangle : v[0] = coin, couleur, UV ; remplissage : col */
    int hd, htu0, htv0, hntu, hntv;   /* textures HD : hd_ptr[hd - 1 ...] = tuiles agrandies (0 : aucune) */
    const u16 *rep; int ru0, rv0, rw, rh, rf;   /* élément redessiné (textes, arbres) : image rf fois plus fine du rectangle de texture (ru0, rv0, rw x rh) */
    int tissu;                        /* rep : tissu HD d'un costume (costumes.c), pour l'aperçu du menu */
    int ciel;                         /* panorama du ciel redessiné (ciel.c) */
    int mat;                          /* matière pour les effets (fx.c) : 1 neige */
} Prim;

/* pour large.c : dernière image enregistrée (liste de primitives, mémoire vidéo du moment, coin de l'image) ;
 * rendu d'une liste dans un tampon au format de gpu_hvram (1024 x 512 fois gpu_scale) avec les textures de vr ;
 * orientation, boîte et règle haut-gauche d'un triangle dont les sommets ont bougé (0 si plat) */
int  gpu_last_rec(const Prim **p, int *n, const u16 **vr, int *dx, int *dy);
void gpu_render_into(Prim *list, int n, u16 *buf, const u16 *vr);
int  gpu_tri_setup(Prim *p);
void gpu_parallel(void (*f)(int, int));
#endif
