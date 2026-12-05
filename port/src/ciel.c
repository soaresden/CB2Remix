/* Fonds réalistes : le panorama du ciel des courses redessiné en haute définition.
 *
 * Le fond des courses (montagnes, nuages, ciel) est un dôme autour de la caméra (bp_draw_sky et ses copies dans
 * SBC1, SBC2, FREE, BP, HP, OMT : src/game, fichiers _g3) : 16 colonnes de quadrilatères texturés qui lisent un panorama de
 * 768 x 256 texels en 256 couleurs, rangé dans la mémoire vidéo à (640, 0) (pages 10 à 15), palette à (768, 511).
 * Dans le jeu, un texel couvre 2 à 3 pixels d'origine : en x4, la montagne devient de gros pavés.
 *
 * Rien n'est stocké : le panorama est lu dans la mémoire vidéo (donc sur le disque du joueur) quand il apparaît, et
 * une version F fois plus fine est calculée ici (F = 8), une fois par panorama (empreinte des texels et de la
 * palette). But : des montagnes vues de très loin, comme en vrai : silhouettes nettes, détail qui s'efface dans l'air,
 * jamais de pixel, de marche ni de grain. Méthode (pas de lissage générique, rien de plus fin que le texel inventé) :
 *  - fond : agrandissement bicubique (couleurs, dégradé du ciel, brume : les basses fréquences de l'original) ; le
 *    ciel (rempli depuis le haut, toute teinte) est débarrassé de son tramage (damiers, bandes du couchant) ;
 *  - autour de chaque texel, deux couleurs mesurées dans l'original : la claire (neige, nuage) et la sombre (roche,
 *    ciel derrière le nuage), et leur écart (contraste local) ;
 *  - chaque point fin se place entre la claire et la sombre d'après le dégradé bicubique : transition franche mais
 *    antialiasée sur un pixel et demi (largeur calculée d'après la pente du dégradé) sur les contours étendus de
 *    l'original (crête contre le ciel, grande limite de roche), tons continus ailleurs ; un bruit à grande échelle
 *    (cellules de 2 et 3 texels, étiré dans le sens de la pente) ondule les limites ; un texel sombre isolé devient
 *    une bande de roche dans la pente (cible moyennée le long des traînées), pas une tache ronde ;
 *  - roche gris-bleu désaturée, relief éclairé à grande échelle (volumes lissés) ; rien dans le ciel ;
 *  - village (toits chauds, sans traînées orientées) : l'agrandissement bicubique seul, comme une ville au loin ;
 *  - perspective atmosphérique, calculée par texel avant les points fins : voile de la couleur du ciel à l'horizon,
 *    plus épais vers le pied des montagnes et sur les plans lointains (limites plus douces, relief plus plat, bruit
 *    plus faible là où le voile est épais), ciel plus clair à l'horizon, halo et reflet du côté du soleil ; nappes de
 *    brume des vallées et devant les villages, qui dérivent lentement (au dessin) ;
 *  - au dessin, lecture bilinéaire et tramage fin (pas de marches dans le dégradé du ciel en 15 bits).
 * Essai d'un vrai relief 3D (CB2_CIEL_3D=1, coupé par défaut) : crête de l'original -> champ de hauteur (cônes sous
 * la crête + érosion fractale), rendu en balayant chaque colonne depuis la caméra, soleil déduit de l'original,
 * ombres portées. Il ne vaut pas encore le rendu 2D (grain inventé, plaques de neige perdues).
 * Ne touche que l'affichage (mémoire agrandie x2 à x4) : le jeu voit toujours la mémoire vidéo d'origine. */
#include "ciel.h"
#include "psx.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int ciel_on = 1, ciel_sync, ciel_cfg = 1;

#ifndef SK0
#ifndef TCO
#define TCO 0.60f                          /* village : cohérence des traînées au-dessous de laquelle */
#endif
#define SK0 0.05f
#define SK1 0.15f
#endif
#ifndef RKH
#define RKH 0.08f
#endif
#ifndef CIEL_WQ0
#define CIEL_WQ0 0.42f                     /* demi-largeur de la transition neige / roche dans un dégradé doux */
#define CIEL_WQM 0.80f                     /* au plus */
#define CIEL_NA 1.0f                       /* amplitude du bruit (part) */
#define CIEL_FIX 0.7f                      /* part de l'écart à l'original rendue à chaque texel (1 : moyenne exacte) */
#endif
#define PW 768                     /* panorama : texels */
#define PH 256
#ifndef CIEL_F
#define CIEL_F 8                   /* finesse du panorama HD (points par texel) */
#endif

/* ------------------------------------------------------------------ bruit */
static inline uint32_t hsh(uint32_t x, uint32_t y, uint32_t s) {
    uint32_t h = x * 0x8da6b343u ^ y * 0xd8163841u ^ s * 0xcb1ab31fu;
    h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15;
    return h;
}
static const float GX[16] = { 1, .9239f, .7071f, .3827f, 0, -.3827f, -.7071f, -.9239f, -1, -.9239f, -.7071f, -.3827f, 0, .3827f, .7071f, .9239f };
static const float GY[16] = { 0, .3827f, .7071f, .9239f, 1, .9239f, .7071f, .3827f, 0, -.3827f, -.7071f, -.9239f, -1, -.9239f, -.7071f, -.3827f };
/* bruit de gradient (Perlin), périodique en x (per cellules), environ dans [-0,7 ; 0,7] */
static float gnoise(float x, float y, int per, uint32_t seed) {
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    int x0 = ((ix % per) + per) % per, x1 = (x0 + 1) % per;
    float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), v = fy * fy * fy * (fy * (fy * 6 - 15) + 10);
    uint32_t h00 = hsh(x0, iy, seed) & 15, h10 = hsh(x1, iy, seed) & 15, h01 = hsh(x0, iy + 1, seed) & 15, h11 = hsh(x1, iy + 1, seed) & 15;
    float n00 = GX[h00] * fx + GY[h00] * fy, n10 = GX[h10] * (fx - 1) + GY[h10] * fy;
    float n01 = GX[h01] * fx + GY[h01] * (fy - 1), n11 = GX[h11] * (fx - 1) + GY[h11] * (fy - 1);
    float a = n00 + (n10 - n00) * u, b = n01 + (n11 - n01) * u;
    return a + (b - a) * v;
}

/* ------------------------------------------------------------------ calcul du panorama HD */
typedef struct { float r, g, b; } V3;
static inline float lum(V3 c) { return 0.30f * c.r + 0.59f * c.g + 0.11f * c.b; }

typedef struct {
    int w, h, F;
    const V3 *src;                 /* original (w x h) */
    V3 *sd;                        /* original sans le tramage de la palette */
    V3 *lit, *drk;                 /* couleurs claire / sombre autour de chaque texel */
    float *gx, *gy;                /* gradient de la luminance */
    float *ten;                    /* tenseur de structure lissé : (a - c, 2b, a + c) par texel */
    float *ly;                     /* luminance (sans tramage) */
    float *rk;                     /* part de roche de chaque texel (0 neige / ciel, 1 roche), selon le contraste local */
    float *sk;                     /* netteté à donner autour du texel (contraste local et netteté du contour d'origine) */
    float *sky;                    /* 1 : ciel (rempli depuis le haut de l'image) */
    float *nsk;                    /* 1 : ciel à moins de 2 texels (crêtes : pas de bruit, silhouette franche) */
    float *twn;                    /* 1 : village (couleurs chaudes, toits) : pas de seuil neige / roche */
    float *ht, *tmp;               /* hauteur du relief (volumes des montagnes et arêtes rocheuses) */
    float *hgx, *hgy;              /* sa pente */
    float *bias;                   /* décalage du seuil roche / neige de chaque texel (ajusté pour retomber sur l'original) */
    V3 *tmp3;
    V3 *err;                       /* écart entre l'original et la moyenne des points fins de chaque texel */
    int pass;
    float *crest;                  /* relief 3D : élévation de la crête de chaque colonne de texels */
    int sun_right;                 /* soleil venant de la droite */
    float *grid;                   /* hauteur du terrain (azimut x distance) */
    int *top3;                     /* rangée (point fin) la plus haute du relief rendu, par colonne */
    uint32_t *g3;                  /* rendu du relief par point fin : soleil, occlusion, pente, touché */
    uint32_t *out;
    /* perspective atmosphérique */
    V3 fog;                        /* couleur de la brume : ciel de l'original juste au-dessus des montagnes, éclairci */
    float *vs;                     /* haut du relief (rangée, lissé) par colonne */
    float *hz, *bl;                /* voile de chaque texel ; reflet du soleil sur la neige (bloom) */
    float *skw;                    /* ciel ou nuage (au-dessus du relief), lissé */
    float *lys;                    /* luminance de la cible (sds) */
    V3 *sds;                       /* cible : original moyenné le long des traînées (sens de la pente, ±2 texels) là où
                                    * il a de la structure (pas le ciel, pas la crête) : un texel sombre isolé devient une
                                    * bande, pas une tache ronde ; ph_err y ramène les points fins, pas à chaque texel */
    int xs;                        /* colonne du soleil (ciel le plus clair près de l'horizon) */
} Gen;

static inline int wrapx(int x, int w) { return ((x % w) + w) % w; }
static inline int clampy(int y, int h) { return y < 0 ? 0 : y >= h ? h - 1 : y; }
#define AT(A, x, y) (A)[clampy(y, g->h) * g->w + wrapx(x, g->w)]
static inline float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline float sstep(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0 ? 0 : t > 1 ? 1 : t; return t * t * (3 - 2 * t); }

/* phase 0 : l'image de 256 couleurs est tramée (damier dans les dégradés du ciel) ; moyenne 3 x 3 des voisins de
 * couleur proche seulement (les vrais contours restent) */
static void ph_dedither(Gen *g, int y0, int y1) {
    static const float W3[3] = { 0.5f, 1, 0.5f };
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        V3 me = AT(g->src, x, y), s = { 0, 0, 0 }; float sw = 0, l0 = lum(me);
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
            V3 c = AT(g->src, x + i, y + j); float d = (lum(c) - l0) / 0.07f;
            float w = W3[j + 1] * W3[i + 1] * expf(-d * d);
            s.r += w * c.r; s.g += w * c.g; s.b += w * c.b; sw += w;
        }
        s.r /= sw; s.g /= sw; s.b /= sw; g->sd[y * g->w + x] = s; g->ly[y * g->w + x] = lum(s);
    }
}
/* phase 1 : gradient (Sobel) */
static void ph_grad(Gen *g, int y0, int y1) {
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
#define LL(i, j) AT(g->ly, x + (i), y + (j))
        g->gx[y * g->w + x] = (LL(1, -1) + 2 * LL(1, 0) + LL(1, 1) - LL(-1, -1) - 2 * LL(-1, 0) - LL(-1, 1)) / 8;
        g->gy[y * g->w + x] = (LL(-1, 1) + 2 * LL(0, 1) + LL(1, 1) - LL(-1, -1) - 2 * LL(0, -1) - LL(1, -1)) / 8;
#undef LL
    }
}
/* ciel (après le remplissage) : le tramage y fait des damiers et des bandes verticales jusqu'à 4 texels (autour du
 * soleil couchant) ; moyenne gaussienne (11 x 5, le dégradé du ciel est surtout vertical) des seuls texels du ciel */
static void ph_skysmooth(Gen *g, int y0, int y1) {
    static const float W5[5] = { 0.3f, 0.75f, 1.0f, 0.75f, 0.3f };
    static const float W11[11] = { 0.14f, 0.28f, 0.47f, 0.70f, 0.90f, 1.0f, 0.90f, 0.70f, 0.47f, 0.28f, 0.14f };
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        int k = y * g->w + x;
        if (g->sky[k] < 0.5f) { g->tmp3[k] = g->sd[k]; continue; }
        V3 s = { 0, 0, 0 }; float sw = 0;
        for (int j = -2; j <= 2; j++) for (int i = -5; i <= 5; i++) {
            if (AT(g->sky, x + i, y + j) < 0.5f) continue;
            float w = W5[j + 2] * W11[i + 5]; V3 c = AT(g->sd, x + i, y + j); s.r += w * c.r; s.g += w * c.g; s.b += w * c.b; sw += w;
        }
        s.r /= sw; s.g /= sw; s.b /= sw; g->tmp3[k] = s;
    }
}
static void ph_skycopy(Gen *g, int y0, int y1) {
    for (int k = y0 * g->w; k < y1 * g->w; k++) { g->sd[k] = g->tmp3[k]; g->ly[k] = lum(g->sd[k]); }
}

/* phase 2 : couleurs claire et sombre autour de chaque texel (fenêtre 5 x 5, poids gaussiens), tenseur de structure
 * (sens des traînées de roche et de neige), part de roche, netteté : un contour franc dans l'original (crête, roche
 * sur neige) devient net ; un contour déjà doux (nuage, brume) reste doux */
static void ph_stats(Gen *g, int y0, int y1) {
    static const float W5[5] = { 0.14f, 0.61f, 1.0f, 0.61f, 0.14f };
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        float sw = 0, sy = 0, ta = 0, tb = 0, tc = 0, gm = 0;
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) {
            float w = W5[j + 2] * W5[i + 2]; float l = AT(g->ly, x + i, y + j);
            float u = AT(g->gx, x + i, y + j), v = AT(g->gy, x + i, y + j);
            sw += w; sy += w * l; ta += w * u * u; tb += w * u * v; tc += w * v * v;
            if (i >= -1 && i <= 1 && j >= -1 && j <= 1) { float q = sqrtf(u * u + v * v); if (q > gm) gm = q; }
        }
        float mu = sy / sw;
        V3 L = { 0, 0, 0 }, D = { 0, 0, 0 }; float wl = 0, wd = 0;
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) {
            float w = W5[j + 2] * W5[i + 2]; V3 c = AT(g->sd, x + i, y + j);
            if (i < -1 || i > 1 || j < -1 || j > 1) w *= 0.15f;   /* couronne extérieure : peu (sinon une 3e couleur s'invite) */
            if (g->sky[y * g->w + x] < 0.5f && AT(g->sky, x + i, y + j) > 0.5f) continue;   /* relief : sans le ciel voisin */
            if (lum(c) > mu) { L.r += w * c.r; L.g += w * c.g; L.b += w * c.b; wl += w; }
            else { D.r += w * c.r; D.g += w * c.g; D.b += w * c.b; wd += w; }
        }
        V3 me = g->sd[y * g->w + x];
        if (wl > 0) { L.r /= wl; L.g /= wl; L.b /= wl; } else L = me;
        if (wd > 0) { D.r /= wd; D.g /= wd; D.b /= wd; } else D = me;
        int k = y * g->w + x;
        g->lit[k] = L; g->drk[k] = D;
        float *t = g->ten + 3 * k; t[0] = (ta - tc) / sw; t[1] = 2 * tb / sw; t[2] = (ta + tc) / sw;
        float c = lum(L) - lum(D), m = c > 1e-3f ? clamp01((lum(me) - lum(D)) / c) : 0.5f;
        float sharp = c > 1e-3f ? gm / c : 0;          /* marche d'un texel : environ 0,5 ; contour flou : 0,2 */
        g->sk[k] = sstep(0.02f, 0.08f, c) * sstep(SK0, SK1, sharp);
        g->rk[k] = (1 - m) * sstep(0.03f, 0.12f, c);
        /* village : beaucoup de texels chauds (toits, murs) dans un paysage gris-bleu */
        float nw = 0, nb = 0;   /* (pas la roche brune entre des plaques de neige : trop clair autour) */
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) { V3 q = AT(g->sd, x + i, y + j); nw += q.r > q.b - 0.03f && lum(q) < 0.75f; nb += lum(q); }
        float coh = t[2] > 1e-6f ? sqrtf(t[0] * t[0] + t[1] * t[1]) / t[2] : 0;   /* traînées orientées : de la roche */
        g->twn[k] = sstep(6, 12, nw) * sstep(0.62f, 0.52f, nb / 25) * sstep(TCO + 0.2f, TCO, coh);
    }
}
/* village : la marque brute (texel par texel) est éparse ; moyenne sur 9 x 9 : seul un vrai village reste */
static void ph_twn(Gen *g, int y0, int y1) {
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        float m = 0;
        for (int j = -4; j <= 4; j++) for (int i = -4; i <= 4; i++) m += AT(g->twn, x + i, y + j);
        g->tmp[y * g->w + x] = sstep(0.15f, 0.35f, m / 81);
    }
}
static void ph_twncopy(Gen *g, int y0, int y1) { memcpy(g->twn + y0 * g->w, g->tmp + y0 * g->w, sizeof(float) * g->w * (y1 - y0)); }
/* ciel : rempli depuis la rangée du haut, par les texels sans contour (les nuages et le relief l'arrêtent) qui ne
 * sont pas de la neige (blanc neutre), sauf sous un texel de ciel (le disque du soleil) ; toute teinte (bleu, ou le
 * mauve et l'orangé du soleil couchant) */
static void fill_sky(Gen *g) {
    int w = g->w, h = g->h, *st = malloc(sizeof *st * w * h), n = 0;
    if (!st) return;
    for (int i = 0; i < w * h; i++) g->sky[i] = 0;
#define NEIGE(k) (lum(g->sd[k]) > 0.80f && fabsf(g->sd[k].r - g->sd[k].b) < 0.05f && fabsf(g->sd[k].r - g->sd[k].g) < 0.04f)
#define SKYOK(k) (sqrtf(g->gx[k] * g->gx[k] + g->gy[k] * g->gy[k]) < 0.035f && (!NEIGE(k) || ((k) >= w && g->sky[(k) - w] > 0.5f)))
#define CDIF(p, q) (fabsf(g->sd[p].r - g->sd[q].r) + fabsf(g->sd[p].g - g->sd[q].g) + fabsf(g->sd[p].b - g->sd[q].b))
    for (int x = 0; x < w; x++) if (SKYOK(x)) { g->sky[x] = 1; st[n++] = x; }
    while (n) {
        int k = st[--n], x = k % w, y = k / w;
        int nb[4] = { y * w + (x + 1) % w, y * w + (x + w - 1) % w, y > 0 ? k - w : -1, y < h - 1 ? k + w : -1 };
        /* sur 3 rangées, la couleur du ciel change peu (dégradé) : une montagne voilée bleutée l'arrête */
        for (int i = 0; i < 4; i++) if (nb[i] >= 0 && !g->sky[nb[i]] && SKYOK(nb[i]) && (nb[i] < 3 * w || CDIF(nb[i] - 3 * w, nb[i]) < 0.15f)) { g->sky[nb[i]] = 1; st[n++] = nb[i]; }
    }
    /* trous isolés (un texel du tramage) : rebouchés */
    for (int k = 0; k < w * h; k++) if (!g->sky[k] && SKYOK(k)) {
        int x = k % w, y = k / w, c = g->sky[y * w + (x + 1) % w] + g->sky[y * w + (x + w - 1) % w];
        c += y > 0 ? g->sky[k - w] : 1; c += y < h - 1 ? g->sky[k + w] : 0;
        if (c >= 3) g->sky[k] = 1;
    }
#undef SKYOK
#undef NEIGE
#undef CDIF
    free(st);
}
/* phase 3 : hauteur avant lissage : masse du relief (tout sauf le ciel) et arêtes rocheuses */
static void ph_h0(Gen *g, int y0, int y1) {
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        int k = y * g->w + x; float n = 0;
        g->ht[k] = (1 - g->sky[k]) + 0.5f * g->rk[k];
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) if (AT(g->sky, x + i, y + j) > n) n = AT(g->sky, x + i, y + j);
        g->nsk[k] = n;
    }
}
/* phases 4 et 5 : lissage gaussien (écart type 3 texels), horizontal puis vertical */
#define HR 9
static float hk[HR + 1];
static void ph_blurx(Gen *g, int y0, int y1) {
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        float s = hk[0] * AT(g->ht, x, y); for (int i = 1; i <= HR; i++) s += hk[i] * (AT(g->ht, x - i, y) + AT(g->ht, x + i, y));
        g->tmp[y * g->w + x] = s;
    }
}
static void ph_blury(Gen *g, int y0, int y1) {
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        float s = hk[0] * AT(g->tmp, x, y); for (int i = 1; i <= HR; i++) s += hk[i] * (AT(g->tmp, x, y - i) + AT(g->tmp, x, y + i));
        /* arêtes : la roche ajoute son relief propre, plus fin */
        g->ht[y * g->w + x] = s;
    }
}
/* phase 6 : pente du relief (la hauteur lissée + les arêtes rocheuses d'un texel) */
static void ph_hgrad(Gen *g, int y0, int y1) {
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        int k = y * g->w + x;
        g->hgx[k] = (AT(g->ht, x + 1, y) - AT(g->ht, x - 1, y)) * 0.5f + RKH * (AT(g->rk, x + 1, y) - AT(g->rk, x - 1, y));
        g->hgy[k] = (AT(g->ht, x, y + 1) - AT(g->ht, x, y - 1)) * 0.5f + RKH * (AT(g->rk, x, y + 1) - AT(g->rk, x, y - 1));
    }
}

/* cible des points fins : l'original moyenné le long des traînées. Au texel (x, y), la direction du tenseur de
 * structure (en travers du gradient : le sens des bandes de roche et des couloirs de neige), 9 points espacés d'un
 * demi-texel, pondérés (écart type 1,2 texel), mêlés à l'original selon la cohérence ; pas dans le ciel, ni sur la
 * crête (silhouette), ni dans un village. Un texel sombre isolé devient une bande de roche dans le sens de la pente,
 * pas une tache ronde (le « pavé » agrandi) ; la moyenne sur quelques texels reste celle de l'original */
static inline V3 bilin3(const Gen *g, const V3 *A, float fx, float fy) {
    int ix = (int)floorf(fx), iy = (int)floorf(fy); float a = fx - ix, b = fy - iy;
    V3 p00 = AT(A, ix, iy), p10 = AT(A, ix + 1, iy), p01 = AT(A, ix, iy + 1), p11 = AT(A, ix + 1, iy + 1), r;
    r.r = (p00.r * (1 - a) + p10.r * a) * (1 - b) + (p01.r * (1 - a) + p11.r * a) * b;
    r.g = (p00.g * (1 - a) + p10.g * a) * (1 - b) + (p01.g * (1 - a) + p11.g * a) * b;
    r.b = (p00.b * (1 - a) + p10.b * a) * (1 - b) + (p01.b * (1 - a) + p11.b * a) * b;
    return r;
}
static void ph_lys(Gen *g, int y0, int y1) {
    static const float W9[9] = { 0.14f, 0.33f, 0.61f, 0.88f, 1.0f, 0.88f, 0.61f, 0.33f, 0.14f };   /* écart type 1,2 texel */
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        int k0 = y * g->w + x; const float *t = g->ten + 3 * k0;
        float an = sqrtf(t[0] * t[0] + t[1] * t[1]), coh = t[2] > 1e-6f ? an / t[2] : 0;
        float phi = 0.5f * atan2f(t[1], t[0]), ux = -sinf(phi), uy = cosf(phi), sw = 0; V3 s = { 0, 0, 0 };
        for (int k = -4; k <= 4; k++) { float wk = W9[k + 4]; V3 c = bilin3(g, g->sd, x + k * 0.5f * ux, y + k * 0.5f * uy); s.r += wk * c.r; s.g += wk * c.g; s.b += wk * c.b; sw += wk; }
        float kl = (0.45f + 0.30f * coh) * (1 - g->sky[k0]) * (1 - g->nsk[k0]) * (1 - g->twn[k0]);
        V3 me = g->sd[k0], o = { me.r + (s.r / sw - me.r) * kl, me.g + (s.g / sw - me.g) * kl, me.b + (s.b / sw - me.b) * kl };
        g->sds[k0] = o; g->lys[k0] = lum(o);
    }
}

/* Catmull-Rom */
static inline void cr_w(float t, float w[4]) {
    float t2 = t * t, t3 = t2 * t;
    w[0] = -0.5f * t3 + t2 - 0.5f * t; w[1] = 1.5f * t3 - 2.5f * t2 + 1; w[2] = -1.5f * t3 + 2 * t2 + 0.5f * t; w[3] = 0.5f * t3 - 0.5f * t2;
}

/* bruit étiré le long des traînées (tx, ty : direction, en points fins) : moyenne de 4 points sur un segment */
static float anoise(float X, float Y, float tx, float ty, int cell, int per, uint32_t seed) {
    float s = 0;
    for (int k = 0; k < 4; k++) { float o = (k - 1.5f) * 0.8f * cell; s += gnoise((X + o * tx) / cell, (Y + o * ty) / cell, per, seed); }
    return s * 0.5f;
}
/* champ scalaire A (w x h) en bicubique au point fin (X, Y) */
static float bicub(const Gen *g, const float *A, float X, float Y) {
    int F = g->F, w = g->w, h = g->h;
    float sx = (X + 0.5f) / F - 0.5f, sy = (Y + 0.5f) / F - 0.5f; int ix = (int)floorf(sx), iy = (int)floorf(sy);
    float wx[4], wy[4]; cr_w(sx - ix, wx); cr_w(sy - iy, wy);
    float v = 0;
    for (int j = 0; j < 4; j++) { const float *row = A + clampy(iy - 1 + j, h) * w; float r = 0;
        for (int i = 0; i < 4; i++) r += wx[i] * row[wrapx(ix - 1 + i, w)];
        v += wy[j] * r; }
    return v;
}

/* ------------------------------------------------------------------ relief 3D
 * Le panorama est une vue depuis la caméra : chaque colonne est un azimut, chaque rangée une élévation (géométrie du
 * dôme : bp_dome_init, anneaux de texture entre les élévations 47,8° (v = 0), 33,75° (v = 72) puis 11,25° tous les
 * 36,4 texels ; horizon vers v = 181). Un vrai terrain est reconstruit autour de la caméra : pour chaque azimut, la
 * ligne de crête de l'original (premier texel du relief sous le ciel) donne la hauteur du sommet à la distance 1 ;
 * devant, une face qui descend vers la caméra (pente de 42°), derrière une pente plus douce ; dessus, de l'érosion
 * (bruit fractal « en crêtes » sur 6 octaves, en coordonnées du monde) et les arêtes rocheuses de l'original en
 * relief. Ce terrain est rendu depuis la caméra (balayage de chaque colonne de la plus proche à la plus lointaine
 * distance, comme un lancer de rayons sur un champ de hauteur) avec un soleil (de côté, un peu derrière la caméra,
 * du côté mesuré sur l'original), ombres portées (marche vers le soleil), occlusion ambiante et pente : la neige
 * tient sur ce qui est plat, la roche sort sur ce qui est raide. Le panorama HD reprend les couleurs de l'original
 * et ce rendu (lumière, ombres, place de la neige). */
#define RN 1536                            /* distances par azimut */
#define RD0 0.30f
#define RD1 1.80f
#define RHC 0.03f                          /* hauteur de la caméra (sommets à la distance 1) */
#define RTANA 0.90f                        /* pente de la face avant */
#define RTANB 0.50f                        /* pente de l'arrière */

static float elev_v(float v) {             /* rangée de texel -> élévation (radians) */
    float phi = v < 72 ? 3552 + 160 * v / 72 : 3712 + 128 * (v - 72) / (255.0f / 7);
    return (4096 - phi) * (6.2831853f / 4096);
}
static float v_elev(float e) {             /* élévation -> rangée de texel */
    float phi = 4096 - e * (4096 / 6.2831853f);
    return phi < 3712 ? (phi - 3552) * 72 / 160 : 72 + (phi - 3712) * (255.0f / 7) / 128;
}
static inline float rdist(int i) { return RD0 + (RD1 - RD0) * i / (RN - 1); }

/* crête de chaque colonne de texels : élévation du haut du relief (premier texel qui n'est pas du ciel et qui a du
 * contraste juste dessous : un nuage doux posé sur le sommet ne compte pas) */
static void relief_crest(Gen *g) {
    int w = g->w, h = g->h;
    float *ec = malloc(sizeof *ec * w);
    for (int x = 0; x < w; x++) {
        int vc = h;
        for (int y = 0; y < h; y++) {
            if (g->sky[y * w + x] > 0.5f) continue;
            float best = 0; for (int j = 0; j < 4 && y + j < h; j++) if (g->sk[(y + j) * w + x] > best) best = g->sk[(y + j) * w + x];
            /* montagne voilée : couleur nettement autre que le ciel juste au-dessus, sans être plus claire (nuage) */
            V3 a = g->sd[(y >= 3 ? y - 3 : 0) * w + x], c = g->sd[y * w + x];
            float dc = fabsf(a.r - c.r) + fabsf(a.g - c.g) + fabsf(a.b - c.b);
            if (best > 0.3f || g->rk[y * w + x] > 0.15f || (dc > 0.15f && lum(c) < lum(a) + 0.03f)) { vc = y; break; }
        }
        ec[x] = elev_v((float)vc);
    }
    for (int x = 0; x < w; x++) g->crest[x] = (ec[wrapx(x - 1, w)] + 2 * ec[x] + ec[wrapx(x + 1, w)]) / 4;
    free(ec);
    /* côté du soleil : les faces tournées vers la droite (crête qui descend vers la droite) sont-elles plus claires ? */
    double cor = 0;
    for (int x = 0; x < w; x++) {
        float sl = g->crest[wrapx(x + 2, w)] - g->crest[wrapx(x - 2, w)];
        int v = (int)v_elev(g->crest[x]) + 3; if (v < 0 || v >= h) continue;
        float l = 0; for (int j = 0; j < 6 && v + j < h; j++) l += g->ly[(v + j) * w + x];
        cor += -sl * (l / 6 - 0.6f);
    }
    g->sun_right = cor > 0;
}
static inline float rcrest(const Gen *g, float X) {  /* crête au point fin X (interpolée) */
    float u = X / g->F - 0.5f; int a = (int)floorf(u); float t = u - a;
    return g->crest[wrapx(a, g->w)] * (1 - t) + g->crest[wrapx(a + 1, g->w)] * t;
}
static float rbase(const Gen *g, float X, float d) {  /* forme de base : face avant, sommet à la distance 1, arrière */
    float hc = tanf(rcrest(g, X)) + RHC;
    float H = d < 1 ? hc - (1 - d) * RTANA : hc - (d - 1) * RTANB;
    return H > 0 ? H : 0;
}
/* hauteur du terrain : grille azimut (une colonne par point fin) x distance. Forme de base : enveloppe des cônes
 * posés sur chaque point de la crête (distance 1) : sous un sommet descend un éperon vers la caméra, sous un col un
 * vallon ; pente plus raide en travers (RTANT) que vers la caméra (RTANA). Bornée par la crête de l'original vue de
 * la caméra (la silhouette ne dépasse jamais). Puis érosion (bruit fractal en arêtes) et bosses de la roche. */
#define RTANT 1.40f
#ifndef RAO
#define RAO 15.0f                          /* gain de l'occlusion */
#endif
#ifndef RNA
#define RNA 0.040f                         /* amplitude du bruit du relief */
#endif
#ifndef RL0
#define RL0 8.0f                           /* taille du plus gros octave */
#endif
#ifndef RNR
#define RNR 0.35f                          /* rapport d'un octave au suivant (spectre) */
#endif
#ifndef RLS
#define RLS 8                              /* pas de la pente à grande échelle (points de grille) */
#endif
#ifndef RLW
#define RLW 0.7f                           /* part de la pente à grande échelle */
#endif
#ifndef RSL
#define RSL 0.6f                           /* poids de la pente dans la part de neige */
#endif
#define RWIN 40                            /* demi-fenêtre des cônes (texels) */
static void ph_grid(Gen *g, int X0, int X1) {
    const int WH = g->w * g->F, w = g->w;
    float *ch = malloc(sizeof(float) * w);
    for (int x = 0; x < w; x++) ch[x] = tanf(g->crest[x]) + RHC;
    for (int X = X0; X < X1; X++) {
        float th = 6.2831853f * (X + 0.5f) / WH, tc = tanf(rcrest(g, (float)X)), hc = tc + RHC;
        int cx = (int)floorf((X + 0.5f) / g->F);
        for (int i = 0; i < RN; i++) {
            float d = rdist(i), dr = d - 1, sr = dr < 0 ? RTANA : RTANB, H0 = 0;
            for (int k = -RWIN; k <= RWIN; k++) {
                int x = wrapx(cx + k, w);
                float dt = (th - 6.2831853f * (cx + k + 0.5f) / w) * (d + 1) * 0.5f;
                float e = ch[x] - sqrtf(dr * dr * sr * sr + dt * dt * RTANT * RTANT);
                if (e > H0) H0 = e;
            }
            float lim = RHC + d * tc; if (H0 > lim) H0 = lim;   /* silhouette de l'original */
            float H = H0;
            if (H0 > 0) {
                /* repère local : en travers (tangente) et vers la caméra (rayon) ; ravines allongées dans la pente */
                float a = th * (d + 1) * 0.5f * 40, b = d * 40, n = 0, lam = RL0, amp = RNA;
                for (int o = 0; o < 6; o++, lam *= 0.5f, amp *= RNR) {
                    float r = 1 - fabsf(gnoise(a / lam + 31 * o, b / (lam * 2.5f), 1 << 30, 101 + o) * 1.6f); r = r < 0 ? 0 : r;
                    n += amp * (r * r - 0.45f);
                }
                float kc = (hc - H0) / 0.03f; kc = kc < 0.3f ? 0.3f : kc > 1 ? 1 : kc;   /* moins près de la crête */
                float vb = v_elev(atanf((H0 - RHC) / d));
                float rkp = (vb >= 0 && vb < g->h) ? bicub(g, g->rk, (float)X, vb * g->F) : 0;
                /* la neige (clair dans l'original) adoucit le relief */
                float lyp = (vb >= 0 && vb < g->h) ? bicub(g, g->ly, (float)X, vb * g->F) : 0.5f;
                float ks = 1 - 0.6f * sstep(0.70f, 0.90f, lyp);
                H = H0 + kc * ks * n + 0.006f * rkp;
                if (H > lim) H = lim;
                if (H < 0) H = 0;
            }
            g->grid[(size_t)X * RN + i] = H;
        }
    }
    free(ch);
}
static inline float rgrid(const Gen *g, int X, int i) {
    int WH = g->w * g->F; X = ((X % WH) + WH) % WH; i = i < 0 ? 0 : i >= RN ? RN - 1 : i;
    return g->grid[(size_t)X * RN + i];
}
static float rterrain(const Gen *g, float wx, float wz) {    /* hauteur au point du monde (bilinéaire) */
    int WH = g->w * g->F;
    float th = atan2f(wz, wx); if (th < 0) th += 6.2831853f;
    float d = sqrtf(wx * wx + wz * wz);
    float fx = th * WH / 6.2831853f - 0.5f, fi = (d - RD0) / (RD1 - RD0) * (RN - 1);
    if (fi < 0 || fi > RN - 1) return 0;
    int X = (int)floorf(fx), i = (int)floorf(fi); float a = fx - X, b = fi - i;
    return (rgrid(g, X, i) * (1 - a) + rgrid(g, X + 1, i) * a) * (1 - b) + (rgrid(g, X, i + 1) * (1 - a) + rgrid(g, X + 1, i + 1) * a) * b;
}
/* rendu : chaque colonne balayée de la caméra vers le lointain ; un échantillon plus haut (en élévation) que tout ce
 * qui précède remplit les rangées qu'il découvre. Par point fin : lumière du soleil (ombrée), occlusion, pente. */
static void ph_render(Gen *g, int X0, int X1) {
    const int F = g->F, WH = g->w * F, HH = g->h * F;
    const float dth = 6.2831853f / WH, dd = (RD1 - RD0) / (RN - 1);
    float Lr = -0.40f, Lt = g->sun_right ? 0.62f : -0.62f, Ly = 0.68f;
    for (int X = X0; X < X1; X++) {
        float th = 6.2831853f * (X + 0.5f) / WH, cs = cosf(th), sn = sinf(th);
        uint32_t *col = g->g3 + X;
        for (int Y = 0; Y < HH; Y++) col[(size_t)Y * WH] = 0;
        float lastY = (float)HH;                     /* rangée la plus haute déjà couverte */
        g->top3[X] = HH;
        for (int i = 1; i < RN - 1; i++) {
            float H = rgrid(g, X, i), d = rdist(i);
            float Yi = v_elev(atan2f(H - RHC, d)) * F - 0.5f;
            if (Yi >= lastY) continue;
            int y0 = (int)ceilf(Yi), y1 = (int)ceilf(lastY) - 1; if (y0 < 0) y0 = 0; if (y1 > HH - 1) y1 = HH - 1;
            lastY = Yi;
            if (H <= 1e-4f || y0 > y1) continue;    /* sol plat (devant les montagnes) : rendu 2D */
            /* normale (repère : r vers le lointain, t vers la droite, y vers le haut) */
            /* pente : surtout à grande échelle (grands aplats éclairés / à l'ombre), un peu de détail fin */
            float drf = (rgrid(g, X, i + 1) - rgrid(g, X, i - 1)) / (2 * dd), dtf = (rgrid(g, X + 1, i) - rgrid(g, X - 1, i)) / (2 * d * dth);
            float drl = (rgrid(g, X, i + RLS) - rgrid(g, X, i - RLS)) / (2 * RLS * dd), dtl = (rgrid(g, X + RLS, i) - rgrid(g, X - RLS, i)) / (2 * RLS * d * dth);
            float dr = RLW * drl + (1 - RLW) * drf, dt = RLW * dtl + (1 - RLW) * dtf;
            /* falaise latérale (crête qui saute d'un plan à l'autre) : pente bornée, sinon une ligne sur toute la face */
            dr = dr < -2.5f ? -2.5f : dr > 2.5f ? 2.5f : dr; dt = dt < -2.0f ? -2.0f : dt > 2.0f ? 2.0f : dt;
            float nr = -dr, nt = -dt, ny = 1, nl = 1 / sqrtf(nr * nr + nt * nt + ny * ny); nr *= nl; nt *= nl; ny *= nl;
            float Ll = 1 / sqrtf(Lr * Lr + Lt * Lt + Ly * Ly), lr = Lr * Ll, lt = Lt * Ll, ly = Ly * Ll;
            float lam = nr * lr + nt * lt + ny * ly; lam = lam < 0 ? 0 : lam;
            /* ombre portée : marche vers le soleil dans le monde */
            float px = d * cs, pz = d * sn, wx = lr * cs - lt * sn, wz = lr * sn + lt * cs, sh = 1;
            if (lam > 0) for (float t = 0.003f; t < 0.4f; t *= 1.25f) {
                float qy = H + 0.0015f + t * ly, ter = rterrain(g, px + t * wx, pz + t * wz);
                float k = (qy - ter) / t * 12; if (k < sh) sh = k; if (sh <= 0) { sh = 0; break; }
            }
            /* occlusion : creux par rapport aux voisins */
            float nb = (rgrid(g, X - 6, i) + rgrid(g, X + 6, i) + rgrid(g, X, i - 6) + rgrid(g, X, i + 6)) * 0.25f;
            float ao = 1 + (H - nb) * RAO; ao = ao < 0.55f ? 0.55f : ao > 1.15f ? 1.15f : ao;
            int s8 = (int)(lam * sh * 255), a8 = (int)(ao * 200), f8 = (int)(ny * 255);
            int w8 = 1 + (int)(254 * sstep(0.008f, 0.04f, H));       /* poids : le pied du relief rejoint le rendu 2D */
            uint32_t v = (uint32_t)s8 | (uint32_t)a8 << 8 | (uint32_t)f8 << 16 | (uint32_t)w8 << 24;
            for (int y = y0; y <= y1; y++) col[(size_t)y * WH] = v;
            if (y0 < g->top3[X]) g->top3[X] = y0;
        }
    }
}

/* phase 7 : les points fins.
 * Des montagnes vues de très loin : les grandes formes de l'original (agrandissement bicubique) ; les limites neige /
 * roche et crête / ciel sont franches mais antialiasées sur un pixel et demi d'écran (la largeur de la transition est
 * calculée d'après la pente du dégradé : ni marche ni grain), et ondulées par un bruit à grande échelle seulement
 * (cellules d'un et de deux texels, étiré dans le sens de la pente : éperons et couloirs, jamais de pointillé) ; un
 * relief éclairé à grande échelle (volumes lissés) ; et tout ce détail s'efface avec la distance (voile de
 * l'atmosphère, calculé avant par texel : plus bas et plus loin, limites plus douces, relief plus plat). Nuages :
 * formes douces, sans seuil franc. Là où l'original n'a pas de contour (ciel, brume), le bicubique tel quel. */
static void ph_rows(Gen *g, int Y0, int Y1) {
    const int F = g->F, w = g->w, h = g->h, WH = w * F;
    for (int Y = Y0; Y < Y1; Y++) {
        float sy = (Y + 0.5f) / F - 0.5f; int iy = (int)floorf(sy); float ty = sy - iy, wy[4]; cr_w(ty, wy);
        for (int X = 0; X < WH; X++) {
            float sx = (X + 0.5f) / F - 0.5f; int ix = (int)floorf(sx); float tx = sx - ix, wx[4]; cr_w(tx, wx);
            V3 b = { 0, 0, 0 };
            for (int j = 0; j < 4; j++) {
                const V3 *row = g->sd + clampy(iy - 1 + j, h) * w;
                for (int i = 0; i < 4; i++) { V3 c = row[wrapx(ix - 1 + i, w)]; float k = wx[i] * wy[j]; b.r += k * c.r; b.g += k * c.g; b.b += k * c.b; }
            }
            int xa = wrapx(ix, w), xb = wrapx(ix + 1, w), ya = clampy(iy, h), yb = clampy(iy + 1, h);
            float k00 = (1 - tx) * (1 - ty), k10 = tx * (1 - ty), k01 = (1 - tx) * ty, k11 = tx * ty;
            int i00 = ya * w + xa, i10 = ya * w + xb, i01 = yb * w + xa, i11 = yb * w + xb;
            V3 L, D;
#define BIL(A, f) (A[i00].f * k00 + A[i10].f * k10 + A[i01].f * k01 + A[i11].f * k11)
#define BILS(A) (A[i00] * k00 + A[i10] * k10 + A[i01] * k01 + A[i11] * k11)
            L.r = BIL(g->lit, r); L.g = BIL(g->lit, g); L.b = BIL(g->lit, b);
            D.r = BIL(g->drk, r); D.g = BIL(g->drk, g); D.b = BIL(g->drk, b);
            float bi = BILS(g->bias);
            float tw = BILS(g->twn), s = BILS(g->sk), hx = BILS(g->hgx), hy = BILS(g->hgy), skyk = BILS(g->sky), nsk = BILS(g->nsk);
            float gxx = BILS(g->gx), gyy = BILS(g->gy), lys = BILS(g->lys);
            float voil = g->hz ? BILS(g->hz) : 0;                       /* voile de l'atmosphère : 0 aux sommets */
            float cld = g->hz ? BILS(g->skw) * (1 - skyk) : 0;          /* nuage : au-dessus des crêtes sans être du ciel */
            float T[3];
            for (int c = 0; c < 3; c++) T[c] = g->ten[3 * i00 + c] * k00 + g->ten[3 * i10 + c] * k10 + g->ten[3 * i01 + c] * k01 + g->ten[3 * i11 + c] * k11;
#undef BIL
#undef BILS
            float an = sqrtf(T[0] * T[0] + T[1] * T[1]), coh = T[2] > 1e-6f ? an / T[2] : 0;
            float phi = 0.5f * atan2f(T[1], T[0]);                  /* sens du gradient ; les traînées vont en travers */
            float ux = -sinf(phi), uy = cosf(phi);
            if (uy < 0) { ux = -ux; uy = -uy; }
            /* sens des traînées : celui des structures de l'original quand elles sont nettes, sinon la ligne de plus
             * grande pente du relief lissé (les couloirs descendent), sinon la verticale */
            { float gl = sqrtf(hx * hx + hy * hy), kf = sstep(0.004f, 0.02f, gl) * (1 - coh);
              float fx = gl > 1e-6f ? hx / gl : 0, fy = gl > 1e-6f ? hy / gl : 1; if (fy < 0) { fx = -fx; fy = -fy; }
              ux += (fx - ux) * kf; uy += (fy - uy) * kf; ux += (0 - ux) * (1 - coh) * (1 - kf) * 0.7f; uy += (1 - uy) * (1 - coh) * (1 - kf) * 0.7f;
              float ul = sqrtf(ux * ux + uy * uy); if (ul > 1e-6f) { ux /= ul; uy /= ul; } else { ux = 0; uy = 1; } }
            float st = 1.5f + 2.5f * coh;
            float dx = ux * st, dy = uy * st;
            float yl = lum(L), yd = lum(D), c = yl - yd, yb_ = lum(b);
            float m = c > 1e-3f ? clamp01((yb_ - yd) / c) : 0.5f;
            V3 o = b;
            uint32_t gv = g->g3 ? g->g3[(size_t)Y * WH + X] : 0;
            int hit = gv >> 24;                                       /* relief 3D rendu ici (poids sur 255) */
            float w3 = hit / 255.0f;
            if (!hit && g->g3 && Y < g->top3[X]) {
                /* au-dessus du relief rendu, jusqu'à 3 texels au-dessus de la crête de l'original : le ciel de juste
                 * au-dessus de la crête (sinon le bord flou de la montagne d'origine resterait visible) */
                float vco = v_elev(rcrest(g, (float)X)), vy = (Y + 0.5f) / F;
                if (vy >= vco - 3.0f) {
                    {
                        float ys = (vco - 3.5f) * F; V3 c2 = { 0, 0, 0 };
                        float sy2 = (ys + 0.5f) / F - 0.5f; int iy2 = (int)floorf(sy2); float w2[4]; cr_w(sy2 - iy2, w2);
                        for (int j = 0; j < 4; j++) { const V3 *row = g->sd + clampy(iy2 - 1 + j, h) * w;
                            for (int i = 0; i < 4; i++) { V3 c = row[wrapx(ix - 1 + i, w)]; float k = wx[i] * w2[j]; c2.r += k * c.r; c2.g += k * c.g; c2.b += k * c.b; } }
                        o = c2; s = 0;
                    }
                }
            }
            if (s > 0.002f || hit) {
                /* bruit à grande échelle seulement (rien de plus fin que le texel) : cellules de trois texels
                 * (isotrope) et de deux texels, étiré dans le sens des traînées (bandes de roche et couloirs de neige
                 * allongés dans la pente : du détail cohérent, jamais de grain) */
                float n2 = gnoise((float)X / (3 * F), (float)Y / (3 * F), WH / (3 * F), 12);
                float n1 = anoise((float)X, (float)Y, dx, dy, 2 * F, WH / (2 * F), 21);
                /* pente du dégradé : variation de la part de neige par point fin (d'après le gradient de l'original) */
                float slope = c > 1e-3f ? sqrtf(gxx * gxx + gyy * gyy) / (c * F) : 0;
                /* contour franc et étendu dans l'original (une crête, une limite de roche) ; un texel isolé n'en est
                 * pas un (cohérence faible) : il devient une bande dans le sens de la pente (cible sds) */
                float edge = sstep(0.05f, 0.14f, slope * F) * sstep(0.30f, 0.65f, coh);
                float ml = c > 1e-3f ? clamp01((lys - yd) / c) : m;
                float me = m + (ml - m) * (1 - skyk) * (1 - nsk);
                /* le bruit déplace la limite d'au plus un demi-texel environ ; moins sur une arête nette (elle reste
                 * lisse), moins au loin, presque pas sur la crête (silhouette) */
                float na = CIEL_NA * (0.6f - 0.3f * edge) * (1 - 0.6f * voil) * (1 - 0.9f * nsk);
                float q = me + bi + na * (0.3f * n2 + 0.5f * n1) + 0.05f * nsk * n1;
                float sun = (gv & 255) / 255.0f, ao = ((gv >> 8) & 255) / 200.0f, fl = ((gv >> 16) & 255) / 255.0f;
                /* relief 3D : la neige tient sur ce qui est plat, la roche sort sur ce qui est raide (là où l'original
                 * mélange les deux) */
                if (hit) q += w3 * (me + bi + (RSL * (fl - 0.80f) + 0.15f * n2) * sstep(0.02f, 0.10f, c) + 0.03f * n1 - q);
                /* largeur de la transition : sur un contour franc, un pixel et demi d'écran (antialiasing), élargie
                 * par la distance (le voile adoucit) ; dans un dégradé doux, pas de seuil : des tons continus (un
                 * peu plus contrastés que le bicubique), jamais de taches ; nuages : toujours doux */
                float wq = 1.5f * slope * (1 + 2.5f * voil); if (wq < 0.06f) wq = 0.06f;
                wq += CIEL_WQ0 * (1 - edge) + 0.30f * cld + 0.20f * voil;
                if (wq > CIEL_WQM) wq = CIEL_WQM;
                float mp = sstep(0.5f - wq, 0.5f + wq, q);
                /* relief 3D : limite franche seulement entre neige et roche ; roche claire / roche sombre en continu
                 * (le seuil en ferait des taches de camouflage), le relief éclairé donne le détail */
                if (hit) { float sn = sstep(0.70f, 0.82f, yl); mp += w3 * (1 - sn) * (clamp01(q) - mp); }
                /* roche gris-bleu : moins saturée, un peu plus sombre ; grandes nuances de ton, sans strates fines.
                 * Seulement si la couleur sombre est assez sombre (pas le ciel derrière un nuage) */
                float dl = lum(D), isr = sstep(0.62f, 0.45f, dl) * sstep(0.24f, 0.14f, D.b - D.r) * (1 - nsk * (1 - w3));
                float rock = (1 - mp) * isr;
                V3 Dg = { D.r + (dl * 0.93f - D.r) * 0.45f * isr, D.g + (dl * 0.98f - D.g) * 0.45f * isr, D.b + (dl * 1.10f - D.b) * 0.45f * isr };
                float sl = 1 + isr * (1 - voil) * (0.12f * n1 + 0.06f * n2);
                Dg.r *= sl; Dg.g *= sl; Dg.b *= sl;
                V3 al = { Dg.r + (L.r - Dg.r) * mp, Dg.g + (L.g - Dg.g) * mp, Dg.b + (L.b - Dg.b) * mp };
                /* relief éclairé à grande échelle : n = (-dh/dx, -dh/dy, 1), lumière (-0,5 ; -0,6 ; 0,6) ; s'aplatit
                 * avec la distance */
                float lit = (0.5f * hx + 0.6f * hy) * 2.2f * F / 8.0f * (1 - skyk) * (1 - 0.6f * voil);
                float sh = lit + 0.03f * n2 * (1 - voil);
                if (hit) sh += w3 * (ao * (0.30f + 1.15f * sun) - 1 - sh);   /* soleil, ombres portées, occlusion */
                sh = sh < -0.7f ? -0.7f : sh > 0.5f ? 0.5f : sh;
                V3 f;
                if (sh >= 0) { f.r = 1 + 0.10f * sh; f.g = 1 + 0.07f * sh; f.b = 1 + 0.02f * sh; }        /* soleil : blanc chaud */
                else { f.r = 1 + 0.42f * sh; f.g = 1 + 0.34f * sh; f.b = 1 + 0.16f * sh; }               /* ombre : bleu-gris */
                if (rock > 0) { float k = rock * 0.6f; f.r += (1 + 0.8f * sh - f.r) * k; f.g += (1 + 0.8f * sh - f.g) * k; f.b += (1 + 0.8f * sh - f.b) * k; }
                V3 r = { al.r * f.r, al.g * f.g, al.b * f.b };
                if (hit) s += w3 * (1 - s);
                o.r = b.r + (r.r - b.r) * s; o.g = b.g + (r.g - b.g) * s; o.b = b.b + (r.b - b.b) * s;
            }
            /* village : l'agrandissement bicubique (pas de taches) */
            if (tw > 0) { o.r += (b.r - o.r) * tw; o.g += (b.g - o.g) * tw; o.b += (b.b - o.b) * tw; }
#ifdef TWN_DBG
            o.r += (1 - o.r) * tw * 0.7f;
#endif
#ifdef CIEL_DBG
            if (hit) { float sun = (gv & 255) / 255.0f, ao = ((gv >> 8) & 255) / 200.0f; o.r = o.g = o.b = ao * (0.3f + 0.7f * sun); }
            else { o.r *= 0.5f; o.g *= 0.5f; }
#endif
            int R = (int)(o.r * 255 + 0.5f), G = (int)(o.g * 255 + 0.5f), B = (int)(o.b * 255 + 0.5f);
            R = R < 0 ? 0 : R > 255 ? 255 : R; G = G < 0 ? 0 : G > 255 ? 255 : G; B = B < 0 ? 0 : B > 255 ? 255 : B;
            g->out[(size_t)Y * WH + X] = (uint32_t)R | (uint32_t)G << 8 | (uint32_t)B << 16;
        }
    }
}

/* phase 8 : moyenne des points fins de chaque texel, comparée à l'original (sans tramage) */
static void ph_err(Gen *g, int y0, int y1) {
    const int F = g->F, WH = g->w * F;
    for (int y = y0; y < y1; y++) for (int x = 0; x < g->w; x++) {
        float r = 0, gg = 0, b = 0;
        for (int j = 0; j < F; j++) { const uint32_t *o = g->out + (size_t)(y * F + j) * WH + x * F;
            for (int i = 0; i < F; i++) { r += o[i] & 255; gg += (o[i] >> 8) & 255; b += (o[i] >> 16) & 255; } }
        float k = 1.0f / (255.0f * F * F); V3 me = g->sds[y * g->w + x];
        V3 e = { me.r - r * k, me.g - gg * k, me.b - b * k };
        /* luminance rendue en entier (l'image réduite retombe sur l'original), teinte en partie (la roche reste
         * gris-bleu, l'ombre de la neige bleutée) */
        if (g->g3) {          /* relief rendu : ses ombres et lumières sont gardées (on ne retombe qu'en partie sur l'original) */
            int nh = 0;
            for (int j = 0; j < F; j += 2) for (int i = 0; i < F; i += 2) nh += g->g3[(size_t)(y * F + j) * WH + x * F + i] >> 24;
            float k3 = 1 - 0.7f * nh / (255.0f * (F / 2) * (F / 2)); e.r *= k3; e.g *= k3; e.b *= k3;
        }
        float el = lum(e);
        if (g->pass == 0) {   /* 1er passage : la part de neige et de roche est ajustée (le seuil), les limites restent franches */
            float c = lum(g->lit[y * g->w + x]) - lum(g->drk[y * g->w + x]); c = c < 0.05f ? 0.05f : c;
            float b = g->bias[y * g->w + x] + el / c; g->bias[y * g->w + x] = b < -0.5f ? -0.5f : b > 0.5f ? 0.5f : b;
        }
        e.r = el + 0.35f * (e.r - el); e.g = el + 0.35f * (e.g - el); e.b = el + 0.35f * (e.b - el);
        g->err[y * g->w + x] = e;
    }
}
/* phase 9 : l'écart est réparti (bilinéaire) */
static void ph_fix(Gen *g, int Y0, int Y1) {
    const int F = g->F, w = g->w, h = g->h, WH = w * F;
    for (int Y = Y0; Y < Y1; Y++) {
        float sy = (Y + 0.5f) / F - 0.5f; int iy = (int)floorf(sy); float ty = sy - iy;
        int ya = clampy(iy, h), yb = clampy(iy + 1, h);
        for (int X = 0; X < WH; X++) {
            float sx = (X + 0.5f) / F - 0.5f; int ix = (int)floorf(sx); float tx = sx - ix;
            int xa = wrapx(ix, w), xb = wrapx(ix + 1, w);
            const V3 *e00 = &g->err[ya * w + xa], *e10 = &g->err[ya * w + xb], *e01 = &g->err[yb * w + xa], *e11 = &g->err[yb * w + xb];
            float k00 = (1 - tx) * (1 - ty), k10 = tx * (1 - ty), k01 = (1 - tx) * ty, k11 = tx * ty;
            uint32_t *o = &g->out[(size_t)Y * WH + X];
            float d[3] = { e00->r * k00 + e10->r * k10 + e01->r * k01 + e11->r * k11, e00->g * k00 + e10->g * k10 + e01->g * k01 + e11->g * k11,
                           e00->b * k00 + e10->b * k10 + e01->b * k01 + e11->b * k11 };
            /* en partie seulement : la moyenne exacte de chaque texel redessinerait la grille des texels (pavés) */
            d[0] *= CIEL_FIX; d[1] *= CIEL_FIX; d[2] *= CIEL_FIX;
            uint32_t v = 0;
            for (int c = 0; c < 3; c++) { int q = (int)((*o >> (8 * c)) & 255) + (int)(d[c] * 255 + (d[c] >= 0 ? 0.5f : -0.5f)); q = q < 0 ? 0 : q > 255 ? 255 : q; v |= (uint32_t)q << (8 * c); }
            *o = v;
        }
    }
}

/* travail réparti sur plusieurs cœurs */
/* ------------------------------------------------------------------ perspective atmosphérique
 * Comme en montagne : un voile de la couleur du ciel près de l'horizon, de plus en plus épais vers le pied des
 * montagnes (air plus dense et plus épais dans les vallées) et sur les plans lointains (peu de contraste dans
 * l'original) ; les sommets restent nets. Ciel plus lumineux près de l'horizon, halo du côté du soleil, reflet du
 * soleil sur la neige éclairée. Nappes de brume des vallées (devant les villages) : au dessin, animées (ciel_tex). */
#define AT_YB 20           /* bas des montagnes : h - 20 (plus bas, le fondu blanc de l'original) */
#define AT_HM 0.62f        /* voile au pied des montagnes */
#define AT_HF 0.30f        /* voile des plans lointains (peu contrastés) */
#define AT_HB 0.30f        /* ciel éclairci près de l'horizon */
#define AT_HR 18.0f        /* sur combien de texels au-dessus du relief */
#define AT_SG 0.20f        /* halo du soleil */
#define AT_BL 0.22f        /* reflet du soleil sur la neige */
#define AT_MD 0.50f        /* nappes de brume : densité maximale */
typedef struct { float mc[PW], mth[PW], mist[3]; int ok; } Atmo;

static float *box_blur(const float *a, int w, int h, int r) {      /* moyenne (2r+1)^2, colonnes bouclées */
    float *t = malloc(sizeof(float) * w * h), *o = malloc(sizeof(float) * w * h);
    if (!t || !o) { free(t); free(o); return 0; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float m = 0; for (int i = -r; i <= r; i++) m += a[y * w + wrapx(x + i, w)]; t[y * w + x] = m / (2 * r + 1); }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float m = 0; for (int j = -r; j <= r; j++) m += t[clampy(y + j, h) * w + x]; o[y * w + x] = m / (2 * r + 1); }
    free(t); return o;
}
static void atmo_bake(Gen *g, Atmo *at) {
    int w = g->w, h = g->h;
    if (w > PW) return;
    int *vc = malloc(sizeof(int) * w); float *vm = malloc(sizeof(float) * w), *sl = malloc(sizeof(float) * w);
    float *ct = malloc(sizeof(float) * w * h), *br = malloc(sizeof(float) * w * h);
    g->vs = malloc(sizeof(float) * w);
    if (!vc || !vm || !sl || !ct || !br || !g->vs) goto fin;
    /* haut du relief : premier texel qui n'est pas du ciel et qui a un contour net juste dessous (un nuage doux posé
     * sur les sommets reste du ciel : il n'est pas voilé) */
    for (int x = 0; x < w; x++) {
        vc[x] = h;
        for (int y = 0; y < h; y++) {
            if (g->sky[y * w + x] > 0.5f) continue;
            float best = 0; for (int j = 0; j < 4 && y + j < h; j++) if (g->sk[(y + j) * w + x] > best) best = g->sk[(y + j) * w + x];
            if (best > 0.3f || g->rk[y * w + x] > 0.15f) { vc[x] = y; break; }
        }
    }
    /* haut du relief : le plus haut sur ±10 colonnes, puis moyenne sur ±12 (la masse des montagnes, pas chaque pic) */
    for (int x = 0; x < w; x++) { int m = h; for (int k = -10; k <= 10; k++) if (vc[wrapx(x + k, w)] < m) m = vc[wrapx(x + k, w)]; vm[x] = (float)m; }
    for (int x = 0; x < w; x++) { float m = 0; for (int k = -12; k <= 12; k++) m += vm[wrapx(x + k, w)]; g->vs[x] = m / 25; }
    /* couleur de la brume : le ciel juste au-dessus des montagnes, éclairci d'un quart vers le blanc (même règle que la
     * brume du lointain de la piste, fx.c : elles se raccordent) */
    V3 fg = { 0, 0, 0 }; int nf = 0;
    for (int x = 0; x < w; x++) for (int y = vc[x] - 6; y < vc[x]; y++) if (y >= 0 && g->sky[y * w + x] > 0.5f) { V3 c = g->sd[y * w + x]; fg.r += c.r; fg.g += c.g; fg.b += c.b; nf++; }
    if (nf) { fg.r /= nf; fg.g /= nf; fg.b /= nf; } else { fg.r = 0.6f; fg.g = 0.7f; fg.b = 0.85f; }
    fg.r += (1 - fg.r) * 0.25f; fg.g += (1 - fg.g) * 0.25f; fg.b += (1 - fg.b) * 0.25f;
    g->fog = fg;
    /* soleil : là où le ciel près de l'horizon est le plus clair */
    for (int x = 0; x < w; x++) { float a = 0; int c = 0; for (int y = vc[x] - 14; y < vc[x] - 1; y++) if (y >= 0 && g->sky[y * w + x] > 0.5f) { a += g->ly[y * w + x]; c++; } sl[x] = c ? a / c : 0; }
    { float best = -1; for (int x = 0; x < w; x++) { float m = 0; for (int k = -40; k <= 40; k++) m += sl[wrapx(x + k, w)]; if (m > best) { best = m; g->xs = x; } } }
    /* contraste local (lissé) : un plan lointain est peu contrasté ; neige claire (reflet du soleil) */
    for (int k = 0; k < w * h; k++) { ct[k] = lum(g->lit[k]) - lum(g->drk[k]); br[k] = g->sky[k] > 0.5f ? 0 : clamp01((g->ly[k] - 0.80f) / 0.2f); }
    float *cb = box_blur(ct, w, h, 3), *bb = box_blur(br, w, h, 3);
    if (!cb || !bb) { free(cb); free(bb); goto fin; }
    float *b2 = box_blur(bb, w, h, 3); free(bb); bb = b2;
    if (!bb) { free(cb); goto fin; }
    g->hz = g->ht; g->bl = g->tmp;          /* (libres à ce stade) */
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) br[y * w + x] = (g->sky[y * w + x] > 0.5f || y < vc[x]) ? 1.0f : 0.0f;
    { float *m = box_blur(br, w, h, 1); if (!m) { free(cb); free(bb); goto fin; } memcpy(g->skw, m, sizeof(float) * w * h); free(m); }
    float yb = (float)(h - AT_YB);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int k = y * w + x;
        float d = (float)(x - g->xs); if (d > w / 2) d -= w; if (d < -w / 2) d += w;
        float sun = 0.5f + 0.5f * cosf(d * 6.2831853f / w);
        float t = clamp01((y - g->vs[x]) / fmaxf(yb - g->vs[x], 8));
        float a = AT_HM * powf(t, 1.4f), fr = sstep(0.18f, 0.05f, cb[k]) * (1 - 0.5f * t);
        /* plus bas que le pied des montagnes : le fondu blanc de l'original (le sol près de la piste) reste blanc */
        g->hz[k] = (1 - (1 - a) * (1 - AT_HF * fr)) * sstep((float)h - 3, yb, (float)y) * (1 - g->skw[k]);
        g->bl[k] = bb[k] * sun * sun;
    }
    free(cb); free(bb);
    /* nappes de brume : une bande par colonne aux deux tiers de la descente vers le pied, remontée devant un village */
    for (int x = 0; x < w; x++) {
        float top = g->vs[x], mc = top + 0.70f * (yb - top), th = fmaxf(4, 0.13f * (yb - top));
        float ty = 0; int nt = 0; for (int y = 0; y < h; y++) if (g->twn[y * w + x] > 0.3f) { ty += y; nt++; }
        if (nt > 2) mc += (ty / nt - 2 - mc) * 0.8f;
        vm[x] = mc; sl[x] = th;
    }
    for (int x = 0; x < w; x++) { float a = 0, b = 0; for (int k = -6; k <= 6; k++) { a += vm[wrapx(x + k, w)]; b += sl[wrapx(x + k, w)]; } at->mc[x] = a / 13; at->mth[x] = b / 13; }
    at->mist[0] = fg.r + (1 - fg.r) * 0.4f; at->mist[1] = fg.g + (1 - fg.g) * 0.4f; at->mist[2] = fg.b + (1 - fg.b) * 0.4f;
    at->ok = 1;
fin:
    free(vc); free(vm); free(sl); free(ct); free(br);
    if (!at->ok) { free(g->vs); g->vs = 0; g->hz = g->bl = 0; }
    else {      /* voile et nuages : lissés sur un texel de plus (ph_rows en fait varier la finesse : pas de marche) */
        float *m = box_blur(g->hz, w, h, 1); if (m) { memcpy(g->hz, m, sizeof(float) * w * h); free(m); }
    }
}
/* le voile, le ciel près de l'horizon, le halo et le reflet du soleil, point par point */
static void ph_atmo(Gen *g, int Y0, int Y1) {
    const int F = g->F, w = g->w, h = g->h, WH = w * F;
    for (int Y = Y0; Y < Y1; Y++) {
        float sy = (Y + 0.5f) / F - 0.5f; int iy = (int)floorf(sy); float ty = sy - iy;
        int ya = clampy(iy, h), yb = clampy(iy + 1, h);
        float vy = (Y + 0.5f) / F;
        for (int X = 0; X < WH; X++) {
            float sx = (X + 0.5f) / F - 0.5f; int ix = (int)floorf(sx); float tx = sx - ix;
            int xa = wrapx(ix, w), xb = wrapx(ix + 1, w);
            float k00 = (1 - tx) * (1 - ty), k10 = tx * (1 - ty), k01 = (1 - tx) * ty, k11 = tx * ty;
            int i00 = ya * w + xa, i10 = ya * w + xb, i01 = yb * w + xa, i11 = yb * w + xb;
#define BL4(A) (A[i00] * k00 + A[i10] * k10 + A[i01] * k01 + A[i11] * k11)
            float hz = BL4(g->hz), bl = BL4(g->bl), sk = BL4(g->skw);
#undef BL4
            float vs = g->vs[xa] * (1 - tx) + g->vs[xb] * tx, up = fmaxf(vs - vy, 0);
            float d = sx - g->xs; if (d > w / 2) d -= w; if (d < -w / 2) d += w;
            float sun = 0.5f + 0.5f * cosf(d * 6.2831853f / w), s3 = sun * sun * sun;
            uint32_t *o = &g->out[(size_t)Y * WH + X];
            float c[3] = { (*o & 255) / 255.f, ((*o >> 8) & 255) / 255.f, ((*o >> 16) & 255) / 255.f }, fg[3] = { g->fog.r, g->fog.g, g->fog.b };
            static const float WARM[3] = { 1.0f, 0.97f, 0.90f };
            float kh = hz * (1 - sk), kb = AT_HB * expf(-up / AT_HR) * sk, kg = AT_SG * s3 * s3 * expf(-up / (AT_HR * 2.5f)) * sk;
            for (int i = 0; i < 3; i++) {
                float v = c[i];
                /* voile ; ciel plus clair près de l'horizon. L'air éclaire surtout : ce qui est plus clair que la brume
                 * (neige au soleil) n'en est que peu assombri */
                float k = kh + kb; if (fg[i] < v) k *= 0.5f;
                v += (fg[i] - v) * k;
                v += (WARM[i] - v) * kg;                         /* halo du soleil */
                v += WARM[i] * AT_BL * bl * (1 - sk);            /* reflet du soleil sur la neige */
                int q = (int)(v * 255 + 0.5f); c[i] = (float)(q < 0 ? 0 : q > 255 ? 255 : q);
            }
            *o = (uint32_t)c[0] | (uint32_t)c[1] << 8 | (uint32_t)c[2] << 16;
        }
    }
}

typedef void (*PhFn)(Gen *, int, int);
typedef struct { Gen *g; int part, n, rows; PhFn fn; } Job;
static void job_run(Job *j) { j->fn(j->g, j->rows * j->part / j->n, j->rows * (j->part + 1) / j->n); }
#ifdef _WIN32
static DWORD WINAPI job_thread(LPVOID p) { job_run((Job *)p); return 0; }
#endif
static void par(Gen *g, PhFn fn, int rows) {
    enum { NT = 16 };
    Job jobs[NT]; int n = 1;
#ifdef _WIN32
    SYSTEM_INFO si; GetSystemInfo(&si); n = (int)si.dwNumberOfProcessors - 1; if (n < 1) n = 1; if (n > NT) n = NT;
    HANDLE th[NT]; int nt = 0;
    for (int i = 0; i < n; i++) {
        jobs[i].g = g; jobs[i].part = i; jobs[i].n = n; jobs[i].rows = rows; jobs[i].fn = fn;
        if (i > 0 && (th[nt] = CreateThread(0, 0, job_thread, &jobs[i], 0, 0))) nt++;
        else if (i > 0) job_run(&jobs[i]);
    }
    job_run(&jobs[0]);
    if (nt) WaitForMultipleObjects(nt, th, TRUE, INFINITE);
    for (int i = 0; i < nt; i++) CloseHandle(th[i]);
#else
    jobs[0].g = g; jobs[0].part = 0; jobs[0].n = 1; jobs[0].rows = rows; jobs[0].fn = fn; job_run(&jobs[0]);
#endif
}


/* nappes de brume (au dessin) : bruit périodique (256 x 256), deux couches qui dérivent lentement en sens contraires */
static float MN[256][256];
static void mist_init(void) {
    static volatile long done; if (done) return;
    for (int y = 0; y < 256; y++) for (int x = 0; x < 256; x++) {
        float n = 0, a = 0.55f;
        for (int o = 0, per = 8; o < 4; o++, per *= 2, a *= 0.5f) n += a * gnoise(x * per / 256.0f, y * per / 256.0f * 2, per, 300 + o);
        MN[y][x] = 0.5f + 0.5f * n;
    }
    done = 1;
}
static inline float mn_at(float x, float y) {
    int xi = (int)floorf(x), yi = (int)floorf(y); float a = x - xi, b = y - yi;
    int x0 = xi & 255, x1 = (xi + 1) & 255, y0 = yi & 255, y1 = (yi + 1) & 255;
    return (MN[y0][x0] * (1 - a) + MN[y0][x1] * a) * (1 - b) + (MN[y1][x0] * (1 - a) + MN[y1][x1] * a) * b;
}
/* densité de la brume au texel (u, v) (colonne, rangée de l'original), à l'instant t (secondes) */
static float mist_dens(const Atmo *at, float u, float v, float t) {
    int xi = wrapx((int)floorf(u), PW); float z = (v - at->mc[xi]) / at->mth[xi];
    if (z * z > 6) return 0;
    float n = 0.6f * mn_at(u * (256.0f / PW) + t * 0.35f, v * 0.5f) + 0.4f * mn_at(u * (512.0f / PW) - t * 0.25f + 91, v * 0.8f + 13);
    return AT_MD * expf(-z * z) * sstep(0.38f, 0.72f, n);
}
static void brume(const Atmo *at, int w, int h, int F, uint32_t *out, float t) {
    mist_init();
    for (int Y = 0; Y < h * F; Y++) for (int X = 0; X < w * F; X++) {
        float d = mist_dens(at, (X + 0.5f) / F, (Y + 0.5f) / F, t); if (d <= 0) continue;
        uint32_t *o = &out[(size_t)Y * w * F + X]; uint32_t r = 0;
        for (int i = 0; i < 3; i++) { float c = (*o >> (8 * i)) & 255; c += (at->mist[i] * 255 - c) * d; r |= (uint32_t)(c + 0.5f) << (8 * i); }
        *o = r;
    }
}
static void genere(const uint32_t *src, int w, int h, int F, uint32_t *out, Atmo *at);
void ciel_genere(const uint32_t *src, int w, int h, int F, uint32_t *out) {
    static Atmo at; memset(&at, 0, sizeof at);
    genere(src, w, h, F, out, &at);
    const char *e = getenv("CB2_CIEL_BRUME");   /* outil : nappes de brume à l'instant donné (secondes) dans l'image */
    if (e && at.ok) brume(&at, w, h, F, out, (float)atof(e));
}
static void genere(const uint32_t *src, int w, int h, int F, uint32_t *out, Atmo *at) {
    Gen g; memset(&g, 0, sizeof g); g.w = w; g.h = h; g.F = F; g.out = out;
    size_t n = (size_t)w * h;
    V3 *s = malloc(sizeof *s * n);
    g.sd = malloc(sizeof *s * n); g.lit = malloc(sizeof *s * n); g.drk = malloc(sizeof *s * n); g.err = malloc(sizeof *s * n); g.sds = malloc(sizeof *s * n);
    float *fl = calloc(n * 18, 4);
    if (s && g.sd && g.lit && g.drk && g.err && g.sds && fl) {
        g.gx = fl; g.gy = fl + n; g.ten = fl + 2 * n; g.ly = fl + 5 * n; g.rk = fl + 6 * n; g.sk = fl + 7 * n; g.sky = fl + 8 * n;
        g.ht = fl + 9 * n; g.tmp = fl + 10 * n; g.hgx = fl + 11 * n; g.hgy = fl + 12 * n; g.bias = fl + 13 * n; g.nsk = fl + 14 * n; g.twn = fl + 15 * n;
        g.skw = fl + 16 * n; g.lys = fl + 17 * n;
        if (!hk[0]) { float t = 0; for (int i = 0; i <= HR; i++) { hk[i] = expf(-i * i / (2 * 3.0f * 3.0f)); t += i ? 2 * hk[i] : hk[i]; } for (int i = 0; i <= HR; i++) hk[i] /= t; }
        for (size_t i = 0; i < n; i++) { s[i].r = (src[i] & 255) / 255.f; s[i].g = ((src[i] >> 8) & 255) / 255.f; s[i].b = ((src[i] >> 16) & 255) / 255.f; }
        g.src = s;
        par(&g, ph_dedither, h);
        par(&g, ph_grad, h);
        fill_sky(&g);
        { const char *e = getenv("CB2_CIEL_DUMP_CIEL");   /* outil : masque du ciel en .pgm */
          FILE *f = e ? fopen(e, "wb") : 0; if (f) { fprintf(f, "P5\n%d %d\n255\n", w, h); for (size_t i = 0; i < n; i++) fputc(g.sky[i] > 0.5f ? 255 : 0, f); fclose(f); } }
        g.tmp3 = g.err;                           /* tampon de passage (err ne sert qu'à la fin) */
        par(&g, ph_skysmooth, h);
        par(&g, ph_skycopy, h);
        par(&g, ph_stats, h);
        par(&g, ph_twn, h);
        par(&g, ph_twncopy, h);
        par(&g, ph_h0, h);
        par(&g, ph_blurx, h);
        par(&g, ph_blury, h);
        par(&g, ph_hgrad, h);
        par(&g, ph_lys, h);
        /* voile de l'atmosphère (par texel) : calculé avant les points fins, qui en font dépendre leur finesse */
        atmo_bake(&g, at);
        /* relief 3D : essai, coupé par défaut (CB2_CIEL_3D=1 pour le voir) : le grain du relief inventé ne vaut pas
         * encore le rendu 2D guidé par l'original */
        if (getenv("CB2_CIEL_3D")) {
            g.crest = malloc(sizeof(float) * w); g.grid = malloc(sizeof(float) * (size_t)w * F * RN); g.g3 = malloc(4 * n * F * F); g.top3 = malloc(sizeof(int) * w * F);
        }
        if (g.crest && g.grid && g.g3 && g.top3) {
            relief_crest(&g);
            par(&g, ph_grid, w * F);
            par(&g, ph_render, w * F);
        } else { free(g.g3); g.g3 = 0; }
        free(g.grid); g.grid = 0;
        par(&g, ph_rows, h * F);
        par(&g, ph_err, h);                       /* seuil ajusté, puis nouveau calcul */
        g.pass = 1;
        par(&g, ph_rows, h * F);
#ifndef NOFIX
        par(&g, ph_err, h);
        par(&g, ph_fix, h * F);
#endif
        if (at->ok && !getenv("CB2_CIEL_SANS_BRUME")) par(&g, ph_atmo, h * F);   /* (outil : CB2_CIEL_SANS_BRUME pour comparer) */
    } else memset(out, 0, n * F * F * 4);
    free(g.vs);
    free(g.crest); free(g.g3); free(g.top3); free(s); free(g.sd); free(g.lit); free(g.drk); free(g.err); free(g.sds); free(fl);
}


/* ------------------------------------------------------------------ panoramas en mémoire (par empreinte) */
#define NC 2                       /* panoramas gardés (50 Mo chacun en x8) */
typedef struct {
    uint64_t key; uint32_t used;
    uint32_t *px;                  /* PW F x PH F, prêt quand ready */
    Atmo at;                       /* nappes de brume (au dessin) */
    volatile long ready;           /* 1 : calculé ; -1 : en cours */
    uint32_t src[PW * PH];
} Pano;
static Pano *cache[NC];
static Pano *cur;                  /* panorama du lot en cours (NULL : pas prêt) */
static uint32_t tick;

static uint64_t pano_key(const uint16_t *vr) {
    uint64_t h = 1469598103934665603ull;
    for (int y = 0; y < PH; y++) { const uint16_t *r = vr + y * 1024 + 640; for (int x = 0; x < PW / 2; x++) h = (h ^ r[x]) * 1099511628211ull; }
    const uint16_t *cl = vr + 511 * 1024 + 768;
    for (int i = 0; i < 256; i++) h = (h ^ cl[i]) * 1099511628211ull;
    return h;
}
static void pano_decode(const uint16_t *vr, uint32_t *dst) {
    const uint16_t *cl = vr + 511 * 1024 + 768;
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
        uint16_t wd = vr[y * 1024 + 640 + (x >> 1)]; uint16_t c = cl[(wd >> ((x & 1) * 8)) & 255];
        int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
        dst[y * PW + x] = (uint32_t)(r << 3 | r >> 2) | (uint32_t)(g << 3 | g >> 2) << 8 | (uint32_t)(b << 3 | b >> 2) << 16;
    }
}
static void pano_dump(const Pano *p) {      /* outil : CB2_CIEL_DUMP=dossier : chaque nouveau panorama en .ppm */
    const char *d = getenv("CB2_CIEL_DUMP"); if (!d) return;
    char path[600]; snprintf(path, sizeof path, "%s/ciel_%016llx.ppm", d, (unsigned long long)p->key);
    FILE *f = fopen(path, "wb"); if (!f) return;
    fprintf(f, "P6\n%d %d\n255\n", PW, PH);
    for (int i = 0; i < PW * PH; i++) { unsigned char c[3] = { (unsigned char)p->src[i], (unsigned char)(p->src[i] >> 8), (unsigned char)(p->src[i] >> 16) }; fwrite(c, 1, 3, f); }
    fclose(f);
}
static void pano_build(Pano *p) {
    memset(&p->at, 0, sizeof p->at);
    genere(p->src, PW, PH, CIEL_F, p->px, &p->at);
#ifdef _WIN32
    InterlockedExchange(&p->ready, 1);
#else
    p->ready = 1;
#endif
}
#ifdef _WIN32
static DWORD WINAPI pano_thread(LPVOID a) { pano_build((Pano *)a); return 0; }
#endif

int ciel_prepare(const uint16_t *vram) {
    cur = 0;
    mist_init();
    if (!ciel_on) return 0;
    uint64_t k = pano_key(vram);
    tick++;
    for (int i = 0; i < NC; i++) if (cache[i] && cache[i]->key == k) {
        cache[i]->used = tick;
        if (cache[i]->ready == 1) cur = cache[i];
        return cur != 0;
    }
    /* nouveau panorama : une place libre, ou le plus ancien qui n'est pas en calcul */
    int slot = -1;
    for (int i = 0; i < NC; i++) if (!cache[i]) { slot = i; break; }
    if (slot < 0) for (int i = 0; i < NC; i++) if (cache[i]->ready == 1 && (slot < 0 || cache[i]->used < cache[slot]->used)) slot = i;
    if (slot < 0) return 0;
    for (int i = 0; i < NC; i++) if (cache[i] && cache[i]->ready == -1) return 0;   /* un calcul à la fois */
    Pano *p = cache[slot];
    if (!p) { p = calloc(1, sizeof *p); if (!p) return 0; cache[slot] = p; }
    if (!p->px) p->px = malloc((size_t)PW * CIEL_F * PH * CIEL_F * 4);
    if (!p->px) return 0;
    p->key = k; p->used = tick; p->ready = -1;
    pano_decode(vram, p->src);
    pano_dump(p);
#ifdef _WIN32
    if (!ciel_sync) {
        HANDLE t = CreateThread(0, 0, pano_thread, p, 0, 0);
        if (t) { CloseHandle(t); return 0; }
    }
#endif
    pano_build(p);
    cur = p;
    return 1;
}

/* tramage ordonné 4 x 4 (en 1/16 de pas de 15 bits) */
static const int BAY[4][4] = { { 0, 8, 2, 10 }, { 12, 4, 14, 6 }, { 3, 11, 1, 9 }, { 15, 7, 13, 5 } };

int ciel_tex(int pg_x, double fu, double fv, int X, int Y, uint16_t *t) {
    const Pano *p = cur; if (!p) return 0;
    const int F = CIEL_F, WH = PW * F, HH = PH * F;
    double gx = ((pg_x - 640) * 2 + fu) * F - 0.5, gy = fv * F - 0.5;
    int x0 = (int)floor(gx), y0 = (int)floor(gy);
    int ax = (int)((gx - x0) * 256), ay = (int)((gy - y0) * 256);
    int x1 = x0 + 1, y1 = y0 + 1;
    x0 = ((x0 % WH) + WH) % WH; x1 = ((x1 % WH) + WH) % WH;
    y0 = y0 < 0 ? 0 : y0 >= HH ? HH - 1 : y0; y1 = y1 < 0 ? 0 : y1 >= HH ? HH - 1 : y1;
    uint32_t c00 = p->px[(size_t)y0 * WH + x0], c10 = p->px[(size_t)y0 * WH + x1], c01 = p->px[(size_t)y1 * WH + x0], c11 = p->px[(size_t)y1 * WH + x1];
    int d = (2 * BAY[Y & 3][X & 3] + 1) << 14;   /* seuil dans le pas de 15 bits (2^19) */
    /* nappes de brume : dérive lente au fil des images du jeu (50 par seconde) */
    float md = p->at.ok ? mist_dens(&p->at, (float)((gx + 0.5) / F), (float)((gy + 0.5) / F), (P ? P->frames : 0) * 0.02f) : 0;
    uint16_t out = 0;
    for (int s = 0; s < 3; s++) {
        int a = (c00 >> (8 * s)) & 255, b = (c10 >> (8 * s)) & 255, c = (c01 >> (8 * s)) & 255, e = (c11 >> (8 * s)) & 255;
        int top = a * (256 - ax) + b * ax, bot = c * (256 - ax) + e * ax;
        int v = top * (256 - ay) + bot * ay;            /* 8 bits x 65536 */
        if (md > 0) v += (int)((p->at.mist[s] * (255 << 16) - v) * md);
        int q = (v + d) >> 19;                          /* 5 bits, tramé */
        if (q > 31) q = 31;
        out |= (uint16_t)(q << (5 * s));
    }
    *t = out ? out : 0x0421;
    return 1;
}
