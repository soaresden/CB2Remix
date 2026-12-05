/* Effets de rendu dans l'image agrandie (x2 à x4) : neige poudreuse et éclairage plus réaliste (fx.c).
 * Rien ne touche la mémoire vidéo d'origine ni l'état du jeu : les effets lisent un tampon d'informations par pixel
 * (profondeur, matière, ombrage de la neige) rempli en même temps que l'image agrandie, puis retouchent l'image
 * affichée (couleurs 24 bits). */
#ifndef FX_H
#define FX_H
#include "psx.h"

extern int fx_snow, fx_light;          /* réglages du menu (0 : coupé) */
extern int fx_speed;                   /* sensation de vitesse (vitesse.c) : demande aussi le tampon d'informations */

/* ce que le GTE sait d'un sommet de polygone (position exacte) */
typedef struct { float vx, vy, vz, m[3]; int ok; } FxV;   /* vx, vy, vz : position dans l'espace de la caméra
                                                                 * (gardée telle quelle par les images interpolées) ;
                                                                 * m : coordonnées dans le modèle ; ok : connu */

/* polygone tel que le jeu l'envoie, pour le classer (neige ou pas) */
typedef struct {
    int textured, raw, semi, gouraud, pg_x, pg_y, pg_depth, clut_x, clut_y, tw;
    int u[3], v[3], r[3], g[3], b[3];
    int has3d;                         /* tous les sommets ont une profondeur et des coordonnées dans le modèle */
} FxPoly;
int fx_classify(const FxPoly *p);      /* 1 : neige, 0 : autre */
/* triangle de neige (sommets connus), dans l'ordre où le jeu les envoie ; tag : image du jeu. Un triangle cohérent
 * (même repère du modèle pour ses trois sommets) note le passage caméra -> modèle de son morceau de décor ; un triangle
 * à cheval sur deux morceaux voit ses coordonnées du modèle refaites dans le repère de l'un d'eux. */
void fx_fix(FxV *v0, FxV *v1, FxV *v2, u32 tag);

/* tampon d'informations d'une cible agrandie, un élément par pixel */
typedef struct { float *w; u32 *info; int S; u32 gen; } FxG;   /* gen : change à chaque dessin */
#define FX_3D   0x80000000u            /* profondeur connue (w = 1/z) */
#define FX_SNOW 0x40000000u            /* neige : octet 0 = ombrage (128 = 1), octet 1 = paillette */
#define FX_OBJ  0x10000000u            /* objet à petite échelle (rider, planche) : pas d'occlusion sur lui */
#define FX_SKY  0x08000000u            /* ciel (dôme autour de la caméra) : à l'infini, w = 0 */
extern FxG *fx_cur;                    /* cible du lot en cours (NULL : pas d'effet) */
void fx_begin(const u16 *buf, int S);  /* avant de dessiner un lot dans buf ; fx_cur = son tampon ou NULL */
void fx_end(void);
void fx_clear_rect(const u16 *buf, int S, int x, int y, int w, int h);   /* pixels d'origine posés tels quels */

/* triangle : préparé une fois, puis un appel par pixel dessiné. (dx, dy) : pixel relatif au coin (X1, Y1) ;
 * w, A, B, inv : fonctions d'arêtes du rasteriseur de gpu.c en ce coin (aire = 1 / inv). */
typedef struct {
    int mode;                          /* 0 : effacer (2D), 1 : profondeur (info), 2 : neige, 3 : ciel */
    u32 info;
    double q0, qx, qy;                 /* 1/z */
    double m0[3], mx[3], my[3];        /* m/z */
    float n[3], c[3], L[3], ta[3], tb[3];   /* normale, caméra, soleil, axes du plan de bruit (dans le modèle) */
    int ia, ib;
    float k;                           /* échelle modèle -> caméra (le bruit est réglé en unités de la caméra) */
    float fpk;                         /* unités de la caméra par pixel agrandi, par unité de profondeur */
    int X1, Y1;                        /* coin du triangle (neige différée) */
} FxTri;
void fx_tri_begin(FxTri *t, const float z[3], const FxV *v[3], int mat, const s64 w[3], const s64 A[3], const s64 B[3], double inv, int S);
u32 fx_snow_px(const FxTri *t, double q, int dx, int dy);
/* neige différée : le triangle est rangé (cœur t) et ses pixels ne notent que son numéro ; fx_resolve calcule à la fin
 * du lot les seuls pixels restés visibles (le décor se recouvre beaucoup) */
#define FX_DEF 0x20000000u
void fx_defer(FxTri *f, int t, int X1, int Y1, int X2, int Y2);
void fx_resolve(int t, int N);

static inline void fx_px(FxG *G, const FxTri *t, size_t i, int dx, int dy, int semi) {
    if (semi) return;                  /* transparences (ombres, éclaboussures) : on garde ce qui est dessous */
    if (!t->mode) { G->w[i] = 0; G->info[i] = 0; return; }
    if (t->mode == 3) { G->w[i] = 0; G->info[i] = FX_SKY; return; }
    double q = t->q0 + t->qx * dx + t->qy * dy;
    G->w[i] = (float)q;
    G->info[i] = t->mode == 2 ? fx_snow_px(t, q, dx, dy) : t->info;
}
static inline void fx_clr(FxG *G, size_t i, int n) { for (int k = 0; k < n; k++) { G->w[i + k] = 0; G->info[i + k] = 0; } }

/* image affichée (couleurs 0xRRGGBB, W x H) tirée de buf à l'échelle S depuis le pixel agrandi (X, Y) */
void fx_post(u32 *fb, const u16 *buf, int S, int X, int Y, int W, int H);
/* tampon d'informations de l'image tirée de buf (vitesse.c), NULL s'il n'est pas tenu à jour */
const FxG *fx_info(const u16 *buf, int S);

void gpu_parallel(void (*f)(int t, int N));   /* gpu.c : fait f sur tous les cœurs */
#endif
