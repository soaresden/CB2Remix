/* Fonds réalistes : le panorama du ciel des courses redessiné en haute définition.
 *
 * Le fond des courses (montagnes, nuages, ciel) est un dôme autour de la caméra (bp_draw_sky et ses copies dans
 * SBC1, SBC2, FREE, BP, HP, OMT : src/game, fichiers _g3) : 16 colonnes de quadrilatères texturés qui lisent un panorama de
 * 768 x 256 texels en 256 couleurs, rangé dans la mémoire vidéo à (640, 0) (pages 10 à 15), palette à (768, 511).
 * Dans le jeu, un texel couvre 2 à 3 pixels d'origine : en x4, la montagne devient de gros pavés.
 *
 * Rien n'est stocké : le panorama est lu dans la mémoire vidéo (donc sur le disque du joueur) quand il apparaît, et
 * une version F fois plus fine est calculée ici (F = 8), une fois par panorama (empreinte des texels et de la
 * palette). Méthode (pas de lissage générique) :
 *  - fond : agrandissement bicubique (couleurs, dégradé du ciel, brume : les basses fréquences de l'original) ;
 *  - autour de chaque texel, deux couleurs mesurées dans l'original : la claire (neige, nuage) et la sombre (roche,
 *    ciel derrière le nuage), et leur écart (contraste local) ;
 *  - chaque point fin choisit entre la claire et la sombre selon sa place dans le dégradé bicubique, décalée par un
 *    bruit fractal : les limites neige / roche, crête / ciel, nuage / ciel deviennent nettes et découpées comme dans un
 *    vrai paysage (couloirs de neige, affleurements, petits rochers isolés), à la place des pavés ou du flou ; là où
 *    l'original est uni (ciel), rien ne change ;
 *  - roche : relief calculé (bruit « en crêtes » éclairé de côté, strates dans le sens de la pente), neige : ombres
 *    douces bleutées ; les deux selon le contraste local, donc rien dans le ciel ;
 *  - au dessin, lecture bilinéaire et tramage fin (pas de marches dans le dégradé du ciel en 15 bits).
 * Ne touche que l'affichage (mémoire agrandie x2 à x4) : le jeu voit toujours la mémoire vidéo d'origine. */
#include "ciel.h"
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
#define SK0 0.05f
#define SK1 0.15f
#endif
#ifndef RKH
#define RKH 0.08f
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
    float *ht, *tmp;               /* hauteur du relief (volumes des montagnes et arêtes rocheuses) */
    float *hgx, *hgy;              /* sa pente */
    float *bias;                   /* décalage du seuil roche / neige de chaque texel (ajusté pour retomber sur l'original) */
    V3 *err;                       /* écart entre l'original et la moyenne des points fins de chaque texel */
    int pass;
    uint32_t *out;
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
    }
}
/* ciel : rempli depuis la rangée du haut, par les texels bleus sans contour (les nuages et le relief l'arrêtent) */
static void fill_sky(Gen *g) {
    int w = g->w, h = g->h, *st = malloc(sizeof *st * w * h), n = 0;
    if (!st) return;
    for (int i = 0; i < w * h; i++) g->sky[i] = 0;
#define SKYOK(k) (g->sd[k].b > g->sd[k].r + 0.06f && sqrtf(g->gx[k] * g->gx[k] + g->gy[k] * g->gy[k]) < 0.035f)
    for (int x = 0; x < w; x++) if (SKYOK(x)) { g->sky[x] = 1; st[n++] = x; }
    while (n) {
        int k = st[--n], x = k % w, y = k / w;
        int nb[4] = { y * w + (x + 1) % w, y * w + (x + w - 1) % w, y > 0 ? k - w : -1, y < h - 1 ? k + w : -1 };
        for (int i = 0; i < 4; i++) if (nb[i] >= 0 && !g->sky[nb[i]] && SKYOK(nb[i])) { g->sky[nb[i]] = 1; st[n++] = nb[i]; }
    }
#undef SKYOK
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
/* octaves fines (cellules d'un texel et d'un demi), étirées */
static float hinoise(const Gen *g, float X, float Y, float tx, float ty) {
    float n = 0, amp = 1; int WH = g->w * g->F;
    for (int cell = g->F, o = 0; cell >= 4; cell /= 2, o++, amp *= 0.6f) n += amp * anoise(X, Y, tx, ty, cell, WH / cell, 21 + o);
    return n;
}
/* ravines : bruit « en crêtes » étiré dans le sens des traînées (réseau de lignes fines et ramifiées, comme les
 * couloirs d'une face rocheuse), cellules de 2 texels à un demi */
static float gully(const Gen *g, float X, float Y, float tx, float ty) {
    float n = 0, amp = 1, tot = 0; int WH = g->w * g->F;
    for (int cell = 2 * g->F, o = 0; cell >= 4; cell /= 2, o++, amp *= 0.55f) {
        float r = 1 - fabsf(anoise(X, Y, tx, ty, cell, WH / cell, 51 + o) * 2.5f); r = r < 0 ? 0 : r;
        n += amp * r * r; tot += amp;
    }
    return n / tot;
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

/* phase 7 : les points fins.
 * Albédo : la couleur claire (neige, nuage) ou la sombre (roche, ciel) de l'original, choisie point par point d'après
 * le dégradé bicubique, pris en moyenne le long des traînées (formes allongées dans le sens de la pente) et découpé
 * par un réseau de ravines (couloirs de neige dans la roche) : limites franches, antialiasées sur un point fin.
 * Roche : gris-bleu plus sombre et moins saturée, quelques strates claires. Relief : hauteur = masse du relief
 * lissée (volumes des montagnes) + arêtes rocheuses + facettes, éclairée d'en haut à gauche : neige au soleil blanc
 * chaud, à l'ombre bleu-gris ; roche à facettes. Là où l'original n'a pas de contour franc (ciel, nuages, brume), le
 * bicubique tel quel. */
static void ph_rows(Gen *g, int Y0, int Y1) {
    const int F = g->F, w = g->w, h = g->h, WH = w * F;
    const float LX = -0.6f * 2.0f, LY = -0.8f * 2.0f;          /* lumière : en haut à gauche, décalage de 2 points */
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
            float s = BILS(g->sk), hx = BILS(g->hgx), hy = BILS(g->hgy), skyk = BILS(g->sky), nsk = BILS(g->nsk);
            float T[3];
            for (int c = 0; c < 3; c++) T[c] = g->ten[3 * i00 + c] * k00 + g->ten[3 * i10 + c] * k10 + g->ten[3 * i01 + c] * k01 + g->ten[3 * i11 + c] * k11;
#undef BIL
#undef BILS
            float an = sqrtf(T[0] * T[0] + T[1] * T[1]), coh = T[2] > 1e-6f ? an / T[2] : 0;
            float phi = 0.5f * atan2f(T[1], T[0]);                  /* sens du gradient ; les traînées vont en travers */
            float ux = -sinf(phi), uy = cosf(phi), st = 0.8f + 3.0f * coh;
            float dx = ux * st, dy = uy * st;
            float yl = lum(L), yd = lum(D), c = yl - yd, yb_ = lum(b);
            float m = c > 1e-3f ? clamp01((yb_ - yd) / c) : 0.5f;
            V3 o = b;
            if (s > 0.002f) {
                float ml = 0;
                if (c > 1e-3f) { for (int k = -4; k <= 4; k++) ml += clamp01((bicub(g, g->ly, X + k * 0.6f * F * ux, Y + k * 0.6f * F * uy) - yd) / c); ml /= 9; }
                else ml = m;
                float kl = (0.45f + 0.4f * coh) * (1 - skyk);
                float me = m * (1 - kl) + ml * kl;
                float nlo = gnoise((float)X / (2 * F), (float)Y / (2 * F), WH / (2 * F), 12);
                float nh = hinoise(g, (float)X, (float)Y, dx, dy), nh2 = hinoise(g, X + LX, Y + LY, dx, dy);
                float gu = gully(g, (float)X, (float)Y, dx * 1.5f, dy * 1.5f);
                /* le bruit déplace la limite d'au plus un texel environ : là où le dégradé est en pente douce, il est réduit
                 * (sinon la limite s'émiette en points) */
                float gmx = c > 1e-3f ? F * hypotf(bicub(g, g->ly, X + 1.0f, (float)Y) - yb_, bicub(g, g->ly, (float)X, Y + 1.0f) - yb_) / c : 0;
                float na = sstep(0.05f, 0.45f, gmx) * 0.85f + 0.15f;
                float q = me + bi + (2.0f * (gu - 0.3f) + 0.08f * nlo + 0.1f * nh) * na * (1 - 0.9f * nsk) + 0.04f * nsk * nh;
                float mp = sstep(0.5f - 0.03f, 0.5f + 0.03f, q);    /* limite franche (un point fin d'antialiasing) */
                /* roche gris-bleu : moins saturée, un peu plus sombre ; strates claires fines. Seulement si la couleur
                 * sombre est assez sombre (pas le ciel derrière un nuage) */
                float dl = lum(D), isr = sstep(0.62f, 0.45f, dl) * (1 - nsk);
                float rock = (1 - mp) * isr;
                V3 Dg = { D.r + (dl * 0.93f - D.r) * 0.45f * isr, D.g + (dl * 0.98f - D.g) * 0.45f * isr, D.b + (dl * 1.10f - D.b) * 0.45f * isr };
                float stria = gnoise((X * ux + Y * uy) / 2.5f + 2.0f * nh, (Y * ux - X * uy) / 18.0f, 1 << 30, 77);
                float sl = 1 + isr * (-0.12f + 0.30f * sstep(0.25f, 0.45f, stria) + 0.10f * nh);
                Dg.r *= sl; Dg.g *= sl; Dg.b *= sl;
                V3 al = { Dg.r + (L.r - Dg.r) * mp, Dg.g + (L.g - Dg.g) * mp, Dg.b + (L.b - Dg.b) * mp };
                /* relief éclairé : n = (-dh/dx, -dh/dy, 1), lumière (-0,5 ; -0,6 ; 0,6) */
                float fine = (fabsf(nh2) - fabsf(nh)) * 1.4f;
                float lit = (0.5f * hx + 0.6f * hy) * 2.2f * F / 8.0f * (1 - skyk);
                float sh = lit + rock * fine + 0.03f * nlo;
                sh = sh < -0.7f ? -0.7f : sh > 0.5f ? 0.5f : sh;
                V3 f;
                if (sh >= 0) { f.r = 1 + 0.10f * sh; f.g = 1 + 0.07f * sh; f.b = 1 + 0.02f * sh; }        /* soleil : blanc chaud */
                else { f.r = 1 + 0.42f * sh; f.g = 1 + 0.34f * sh; f.b = 1 + 0.16f * sh; }               /* ombre : bleu-gris */
                if (rock > 0) { float k = rock * 0.6f; f.r += (1 + 0.8f * sh - f.r) * k; f.g += (1 + 0.8f * sh - f.g) * k; f.b += (1 + 0.8f * sh - f.b) * k; }
                V3 r = { al.r * f.r, al.g * f.g, al.b * f.b };
                o.r = b.r + (r.r - b.r) * s; o.g = b.g + (r.g - b.g) * s; o.b = b.b + (r.b - b.b) * s;
            }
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
        float k = 1.0f / (255.0f * F * F); V3 me = g->sd[y * g->w + x];
        V3 e = { me.r - r * k, me.g - gg * k, me.b - b * k };
        /* luminance rendue en entier (l'image réduite retombe sur l'original), teinte en partie (la roche reste
         * gris-bleu, l'ombre de la neige bleutée) */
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
            uint32_t v = 0;
            for (int c = 0; c < 3; c++) { int q = (int)((*o >> (8 * c)) & 255) + (int)(d[c] * 255 + (d[c] >= 0 ? 0.5f : -0.5f)); q = q < 0 ? 0 : q > 255 ? 255 : q; v |= (uint32_t)q << (8 * c); }
            *o = v;
        }
    }
}

/* travail réparti sur plusieurs cœurs */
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

void ciel_genere(const uint32_t *src, int w, int h, int F, uint32_t *out) {
    Gen g; memset(&g, 0, sizeof g); g.w = w; g.h = h; g.F = F; g.out = out;
    size_t n = (size_t)w * h;
    V3 *s = malloc(sizeof *s * n);
    g.sd = malloc(sizeof *s * n); g.lit = malloc(sizeof *s * n); g.drk = malloc(sizeof *s * n); g.err = malloc(sizeof *s * n);
    float *fl = calloc(n * 15, 4);
    if (s && g.sd && g.lit && g.drk && g.err && fl) {
        g.gx = fl; g.gy = fl + n; g.ten = fl + 2 * n; g.ly = fl + 5 * n; g.rk = fl + 6 * n; g.sk = fl + 7 * n; g.sky = fl + 8 * n;
        g.ht = fl + 9 * n; g.tmp = fl + 10 * n; g.hgx = fl + 11 * n; g.hgy = fl + 12 * n; g.bias = fl + 13 * n; g.nsk = fl + 14 * n;
        if (!hk[0]) { float t = 0; for (int i = 0; i <= HR; i++) { hk[i] = expf(-i * i / (2 * 3.0f * 3.0f)); t += i ? 2 * hk[i] : hk[i]; } for (int i = 0; i <= HR; i++) hk[i] /= t; }
        for (size_t i = 0; i < n; i++) { s[i].r = (src[i] & 255) / 255.f; s[i].g = ((src[i] >> 8) & 255) / 255.f; s[i].b = ((src[i] >> 16) & 255) / 255.f; }
        g.src = s;
        par(&g, ph_dedither, h);
        par(&g, ph_grad, h);
        par(&g, ph_stats, h);
        fill_sky(&g);
        par(&g, ph_h0, h);
        par(&g, ph_blurx, h);
        par(&g, ph_blury, h);
        par(&g, ph_hgrad, h);
        par(&g, ph_rows, h * F);
        par(&g, ph_err, h);                       /* seuil ajusté, puis nouveau calcul */
        g.pass = 1;
        par(&g, ph_rows, h * F);
#ifndef NOFIX
        par(&g, ph_err, h);
        par(&g, ph_fix, h * F);
#endif
    } else memset(out, 0, n * F * F * 4);
    free(s); free(g.sd); free(g.lit); free(g.drk); free(g.err); free(fl);
}

/* ------------------------------------------------------------------ panoramas en mémoire (par empreinte) */
#define NC 2                       /* panoramas gardés (50 Mo chacun en x8) */
typedef struct {
    uint64_t key; uint32_t used;
    uint32_t *px;                  /* PW F x PH F, prêt quand ready */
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
    ciel_genere(p->src, PW, PH, CIEL_F, p->px);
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
    uint16_t out = 0;
    for (int s = 0; s < 3; s++) {
        int a = (c00 >> (8 * s)) & 255, b = (c10 >> (8 * s)) & 255, c = (c01 >> (8 * s)) & 255, e = (c11 >> (8 * s)) & 255;
        int top = a * (256 - ax) + b * ax, bot = c * (256 - ax) + e * ax;
        int v = top * (256 - ay) + bot * ay;            /* 8 bits x 65536 */
        int q = (v + d) >> 19;                          /* 5 bits, tramé */
        if (q > 31) q = 31;
        out |= (uint16_t)(q << (5 * s));
    }
    *t = out ? out : 0x0421;
    return 1;
}
