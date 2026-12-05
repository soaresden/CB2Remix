/* GPU : file de commandes GP0/GP1 et rendu logiciel.
 * Deux mémoires vidéo : celle d'origine (1024 x 512, 16 bits), exacte, que le jeu relit (textures, palettes, copies
 * vers le processeur), et une copie agrandie gpu_scale fois (x2 à x4), qui sert seulement à l'affichage. Chaque
 * primitive est dessinée dans les deux ; les textures et palettes sont toujours lues dans celle d'origine. */
#include "psx.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>
#include "hd2d.h"
#include "arbres.h"
#include "ciel.h"
#include "fx.h"
#include "costumes.h"

static u16 vram_buf[1024 * 512];
u16 *gpu_vram = vram_buf;
u16 *gpu_hvram;                   /* NULL en x1 */
int gpu_scale = 1;

static u32 stat_;                 /* bits de GPUSTAT gardés */
static int tex_x, tex_y, tex_depth, semi_mode, dither, draw_display, tex_disable, flip_x, flip_y;
static u32 tw_mask_x, tw_mask_y, tw_off_x, tw_off_y;
static int da_x1, da_y1, da_x2, da_y2, off_x, off_y;
static int set_mask, check_mask;
static int disp_x, disp_y, h1, h2, v1, v2, disp_mode, disp_off, dma_dir, irq;

static u32 cmd[16]; static int ncmd, need;
static int poly_line;             /* polyligne en cours */
/* transferts mémoire vidéo */
static int load_active, load_x, load_y, load_w, load_h, load_i;
static int store_active, store_x, store_y, store_w, store_h, store_i;
static u32 read_latch;

static const u16 *tex_src = vram_buf;  /* textures : la mémoire vidéo, ou la copie gardée avec une image enregistrée */
#define VR(x, y) vram_buf[((y) & 511) * 1024 + ((x) & 1023)]
#define TX(x, y) tex_src[((y) & 511) * 1024 + ((x) & 1023)]
/* coin haut-gauche du bloc S x S du pixel d'origine (x, y) dans la mémoire agrandie */
#define HSTRIDE (1024 * gpu_scale)
#define HP(x, y) (gpu_hvram + (size_t)(((y) & 511) * gpu_scale) * HSTRIDE + ((x) & 1023) * gpu_scale)

void gpu_flush(void);
static void threads_start(void);
void gpu_set_scale(int s) {
    gpu_flush();
    if (s < 1) s = 1; if (s > 4) s = 4;
    if (s == gpu_scale && (s == 1) == (gpu_hvram == NULL)) return;
    free(gpu_hvram); gpu_hvram = NULL; gpu_scale = s;
    if (s == 1) return;
    gpu_hvram = malloc((size_t)1024 * s * 512 * s * 2);
    if (!gpu_hvram) { gpu_scale = 1; return; }
    threads_start();
    for (int y = 0; y < 512; y++)                 /* reprend l'image actuelle, agrandie */
        for (int x = 0; x < 1024; x++) {
            u16 c = vram_buf[y * 1024 + x], *p = HP(x, y);
            for (int j = 0; j < s; j++) for (int i = 0; i < s; i++) p[j * HSTRIDE + i] = c;
        }
}

void gpu_reset(void) {
    gpu_flush();
    memset(vram_buf, 0, sizeof vram_buf);
    if (gpu_hvram) memset(gpu_hvram, 0, (size_t)1024 * gpu_scale * 512 * gpu_scale * 2);
    stat_ = 0x14802000; tex_x = tex_y = tex_depth = semi_mode = dither = draw_display = tex_disable = 0;
    tw_mask_x = tw_mask_y = tw_off_x = tw_off_y = 0; da_x1 = da_y1 = 0; da_x2 = da_y2 = 0; off_x = off_y = 0;
    set_mask = check_mask = 0; disp_x = disp_y = 0; h1 = 0x200; h2 = 0xc00; v1 = 0x10; v2 = 0x100; disp_mode = 0; disp_off = 1;
    dma_dir = 0; irq = 0; ncmd = need = 0; poly_line = 0; load_active = store_active = 0;
}

static void texpage(u32 v) {
    tex_x = (v & 15) * 64; tex_y = ((v >> 4) & 1) * 256; semi_mode = (v >> 5) & 3; tex_depth = (v >> 7) & 3;
}

u32 gpu_stat(void) {
    u32 s = (u32)(tex_x / 64) | ((u32)(tex_y / 256) << 4) | ((u32)semi_mode << 5) | ((u32)tex_depth << 7) | ((u32)dither << 9)
          | ((u32)draw_display << 10) | ((u32)set_mask << 11) | ((u32)check_mask << 12) | ((u32)tex_disable << 15);
    s |= (u32)((disp_mode >> 6) & 1) << 16 | (u32)(disp_mode & 3) << 17 | (u32)((disp_mode >> 2) & 1) << 19 | (u32)((disp_mode >> 3) & 1) << 20
       | (u32)((disp_mode >> 4) & 1) << 21 | (u32)((disp_mode >> 5) & 1) << 22 | (u32)disp_off << 23 | (u32)irq << 24;
    s |= 0x1c000000u;                                   /* prêt à recevoir commandes, envoyer la mémoire, recevoir DMA */
    s |= (u32)dma_dir << 29;
    if (dma_dir == 1 || dma_dir == 2) s |= 1u << 25; else if (dma_dir == 3) s |= 1u << 25;
    int odd = (disp_mode & 0x20) ? (P->frames & 1) : (P->line & 1);
    if (P->line < hw_vbl_line) s |= (u32)odd << 31;
    if ((disp_mode & 0x20) && (P->frames & 1)) s |= 1u << 13;
    return s;
}

#include "gpu_prim.h"

static int pg_x, pg_y, pg_depth, clut_x, clut_y;   /* page et palette de la primitive en cours */

static void rstate(RState *s) {
    s->pg_x = pg_x; s->pg_y = pg_y; s->pg_depth = pg_depth; s->clut_x = clut_x; s->clut_y = clut_y;
    s->twmx = (int)tw_mask_x * 8; s->twox = (int)(tw_off_x & tw_mask_x) * 8;
    s->twmy = (int)tw_mask_y * 8; s->twoy = (int)(tw_off_y & tw_mask_y) * 8;
    s->semi_mode = semi_mode; s->set_mask = set_mask; s->check_mask = check_mask;
    s->cx1 = da_x1; s->cy1 = da_y1; s->cx2 = da_x2 > 1023 ? 1023 : da_x2; s->cy2 = da_y2 > 511 ? 511 : da_y2;
}

/* ------------------------------------------------------------------ dessin d'un pixel */
static inline void plot(const RState *s, u16 *d, u16 c, int semi) {
    if (s->check_mask && (*d & 0x8000)) return;
    if (semi) {
        int br = *d & 31, bg = (*d >> 5) & 31, bb = (*d >> 10) & 31;
        int fr = c & 31, fg = (c >> 5) & 31, fb = (c >> 10) & 31, r, g, b;
        switch (s->semi_mode) {
        case 0: r = (br + fr) >> 1; g = (bg + fg) >> 1; b = (bb + fb) >> 1; break;
        case 1: r = br + fr; g = bg + fg; b = bb + fb; break;
        case 2: r = br - fr; g = bg - fg; b = bb - fb; break;
        default: r = br + (fr >> 2); g = bg + (fg >> 2); b = bb + (fb >> 2); break;
        }
        r = r < 0 ? 0 : r > 31 ? 31 : r; g = g < 0 ? 0 : g > 31 ? 31 : g; b = b < 0 ? 0 : b > 31 ? 31 : b;
        c = (u16)(r | (g << 5) | (b << 10) | (c & 0x8000));
    }
    *d = c | (s->set_mask ? 0x8000 : 0);
}

static const int dith[4][4] = { { -4, 0, -3, 1 }, { 2, -2, 3, -1 }, { -3, 1, -4, 0 }, { 3, -1, 2, -2 } };

/* texel (0 = transparent), lu dans la mémoire d'origine */
static inline u16 texel(const RState *s, int u, int v) {
    u = (u & 255 & ~s->twmx) | s->twox; v = (v & 255 & ~s->twmy) | s->twoy;
    switch (s->pg_depth) {
    case 0: { u16 w = TX(s->pg_x + (u >> 2), s->pg_y + v); int i = (w >> ((u & 3) * 4)) & 15; return TX(s->clut_x + i, s->clut_y); }
    case 1: { u16 w = TX(s->pg_x + (u >> 1), s->pg_y + v); int i = (w >> ((u & 1) * 8)) & 255; return TX(s->clut_x + i, s->clut_y); }
    default: return TX(s->pg_x + u, s->pg_y + v);
    }
}

/* couleur d'un point ; (dx, dy) = coordonnées d'origine pour le tramage ; t = texel. Renvoie 0 si le texel est transparent. */
static inline int shade_t(const RState *s, int dx, int dy, int r, int g, int b, u16 t, int textured, int raw, int semi, int dth, u16 *out, int *osemi) {
    if (textured) {
        if (!t) return 0;
        u16 c;
        if (raw) c = t;
        else {
            int tr, tg, tb;
            if (dth) {
                int d = dith[dy & 3][dx & 3];
                tr = ((t & 31) * 8 * r / 128 + d) >> 3; tg = (((t >> 5) & 31) * 8 * g / 128 + d) >> 3; tb = (((t >> 10) & 31) * 8 * b / 128 + d) >> 3;
                if (tr < 0) tr = 0; if (tg < 0) tg = 0; if (tb < 0) tb = 0;
            } else { tr = (t & 31) * r >> 7; tg = ((t >> 5) & 31) * g >> 7; tb = ((t >> 10) & 31) * b >> 7; }
            c = (u16)((tr > 31 ? 31 : tr) | ((tg > 31 ? 31 : tg) << 5) | ((tb > 31 ? 31 : tb) << 10));
        }
        *out = c | (t & 0x8000); *osemi = semi && (t & 0x8000);
        return 1;
    }
    if (dth) { int d = dith[dy & 3][dx & 3]; r += d; g += d; b += d; }
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    *out = (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)); *osemi = semi;
    return 1;
}
static inline int shade(const RState *s, int dx, int dy, int r, int g, int b, int u, int v, int textured, int raw, int semi, int dth, u16 *out, int *osemi) {
    return shade_t(s, dx, dy, r, g, b, textured ? texel(s, u, v) : 0, textured, raw, semi, dth, out, osemi);
}

/* ------------------------------------------------------------------ primitives (triangles et rectangles) */
int gpu_subpixel = 1, gpu_perspective = 1;
u32 gpu_flips;                    /* changements de l'image affichée (images réellement dessinées par le jeu) */


/* ------------------------------------------------------------------ textures HD (contours « vectorisés »)
 * Dans la mémoire agrandie (x2 à x4), les textures sont lues dans une version HF fois plus fine, calculée ici depuis
 * la mémoire vidéo d'origine (rien n'est stocké : tout vient du disque du joueur ; le jeu, lui, voit toujours la
 * mémoire d'origine). Calcul par tuiles de HT x HT texels (une page de texture, une palette). Pour chaque point fin,
 * les 3 x 3 texels voisins sont groupés par couleurs proches (le transparent à part) ; le groupe qui pèse le plus
 * (poids gaussiens selon la distance au point) l'emporte, et la couleur est mélangée (bilinéaire) entre les texels de
 * ce groupe seulement. Les contours entre couleurs différentes deviennent des courbes nettes, comme une image
 * vectorisée (lettres, chiffres, logos, silhouettes), et les dégradés deviennent lisses. Une tuile est refaite quand
 * ses texels ou sa palette changent (empreinte vérifiée à chaque lot). */
int gpu_hdtex = 0;
#define HT 32
#define HF 4
#define HW (HT * HF)
#define HD_MAX 3072
#define HD_SLOTS 8192
#ifndef HD_NEAR
#define HD_NEAR 5                         /* couleurs proches : écart de 5 au plus (sur 31) sur chaque composante */
#endif
#ifndef HD_S2
#define HD_S2 0.72f                       /* 2 sigma² des poids gaussiens (écart type 0,6 texel) */
#endif
typedef struct { u32 key, used; u64 sum; u16 *px; } HTile;
typedef struct { u32 key; u16 *px; } HJob;
static HTile hd_t[HD_MAX]; static int hd_n;
static int hd_slot[HD_SLOTS];             /* indice + 1 dans hd_t, 0 : vide */
static u32 hd_pass;
static u16 **hd_ptr; static int hd_np, hd_cap;
static HJob hd_bq[HD_MAX]; static int hd_nb;
static float hd_g[HF][3], hd_o[HF];       /* poids gaussiens des voisins -1, 0, 1 ; décalage du point dans le texel */

static inline int hd_tex(const Prim *p, double fu, double fv, u16 *t) {
    int U = (int)(fu + 1024.0) - 1024, V = (int)(fv + 1024.0) - 1024;
    if (p->nrep) {
        int rf = p->rf, su = (int)((fu - U) * rf), sv = (int)((fv - V) * rf);
        if (su > rf - 1) su = rf - 1; if (sv > rf - 1) sv = rf - 1;
        for (int k = 0; k < p->nrep; k++) {
            unsigned x = (unsigned)((U & 255) - p->ru0[k]), y = (unsigned)((V & 255) - p->rv0[k]);
            if (x >= (unsigned)p->rw[k] || y >= (unsigned)p->rh[k]) continue;
            *t = p->rep[k][((size_t)y * rf + sv) * p->rw[k] * rf + x * rf + su];
            if (*t || !p->rbg[k]) return 1;
            *t = p->rbg[k][(size_t)y * p->rw[k] + x];              /* entre les lettres d'une recette partielle : le fond */
            return 1;                                                /* (0 : rien dessous, l'image y est transparente) */
        }
        if (!p->rpart) return 0;                                     /* hors des recettes entières : rien */
    }
    int su = (int)((fu - U) * HF), sv = (int)((fv - V) * HF);
    if (su > HF - 1) su = HF - 1; if (sv > HF - 1) sv = HF - 1;
    if (!p->hd) return 0;
    U &= 255; V &= 255;
    unsigned tx = (unsigned)((U >> 5) - p->htu0), ty = (unsigned)((V >> 5) - p->htv0);
    if (tx >= (unsigned)p->hntu || ty >= (unsigned)p->hntv) return 0;
    const u16 *px = hd_ptr[p->hd - 1 + ty * p->hntu + tx];
    if (!px) return 0;
    *t = px[((V & (HT - 1)) * HF + sv) * HW + (U & (HT - 1)) * HF + su];
    return 1;
}

static void hd_key(u32 k, int *tu, int *tv, int *px, int *py, int *dp, int *cx, int *cy) {
    *tu = k & 7; *tv = (k >> 3) & 7; *px = ((k >> 6) & 15) * 64; *py = ((k >> 10) & 1) * 256; *dp = (k >> 11) & 3;
    *cx = ((k >> 13) & 63) * 16; *cy = (k >> 19) & 511;
}
static inline u16 hd_texel(int px, int py, int dp, int cx, int cy, int u, int v) {
    u = u < 0 ? 0 : u > 255 ? 255 : u; v = v < 0 ? 0 : v > 255 ? 255 : v;
    switch (dp) {
    case 0: { u16 w = TX(px + (u >> 2), py + v); return TX(cx + ((w >> ((u & 3) * 4)) & 15), cy); }
    case 1: { u16 w = TX(px + (u >> 1), py + v); return TX(cx + ((w >> ((u & 1) * 8)) & 255), cy); }
    default: return TX(px + u, py + v);
    }
}
static inline int hd_near(u16 a, u16 b) {
    if (a == b) return 1;
    if (!a || !b || ((a ^ b) & 0x8000)) return 0;
    int dr = (a & 31) - (b & 31), dg = ((a >> 5) & 31) - ((b >> 5) & 31), db = ((a >> 10) & 31) - ((b >> 10) & 31);
    return abs(dr) <= HD_NEAR && abs(dg) <= HD_NEAR && abs(db) <= HD_NEAR;
}

/* Image « photo » (portrait d'un rider, peau, mur du menu) : plus de HD_PHOTO couleurs distinctes dans la palette
 * (8 bits) ou dans la tuile (15 bits). Les contours vectorisés y étalent les visages en taches (le groupe de couleurs
 * le plus lourd l'emporte sur chaque point) : ces tuiles gardent leurs texels tels quels, comme sans l'option. Les
 * textures à 16 couleurs (4 bits : lettres, logos, tenues des riders en course) sont toujours vectorisées. */
#ifndef HD_PHOTO
#define HD_PHOTO 64
#endif
static int hd_photo(int dp, int cx, int cy, u16 src[HT + 2][HT + 2]) {
    if (dp == 0) return 0;
    u32 seen[32768 / 32]; memset(seen, 0, sizeof seen);
    int n = 0;
    if (dp == 1) { for (int i = 0; i < 256; i++) { u16 c = TX(cx + i, cy) & 0x7fff; if (c && !(seen[c >> 5] & (1u << (c & 31)))) { seen[c >> 5] |= 1u << (c & 31); n++; } } }
    else for (int y = 0; y < HT + 2; y++) for (int x = 0; x < HT + 2; x++) { u16 c = src[y][x] & 0x7fff; if (c && !(seen[c >> 5] & (1u << (c & 31)))) { seen[c >> 5] |= 1u << (c & 31); n++; } }
    return n > HD_PHOTO;
}

static void hd_build(const HJob *j) {
    int tu, tv, px, py, dp, cx, cy; hd_key(j->key, &tu, &tv, &px, &py, &dp, &cx, &cy);
    static __thread u16 src[HT + 2][HT + 2];
    for (int y = 0; y < HT + 2; y++) for (int x = 0; x < HT + 2; x++) src[y][x] = hd_texel(px, py, dp, cx, cy, tu * HT + x - 1, tv * HT + y - 1);
    if (hd_photo(dp, cx, cy, src)) {         /* texels d'origine, chacun en bloc HF x HF */
        for (int ty = 0; ty < HT; ty++) for (int tx = 0; tx < HT; tx++) {
            u16 c = src[ty + 1][tx + 1], *o = j->px + (size_t)ty * HF * HW + tx * HF;
            for (int b = 0; b < HF; b++) for (int a = 0; a < HF; a++) o[b * HW + a] = c;
        }
        return;
    }
    for (int ty = 0; ty < HT; ty++) for (int tx = 0; tx < HT; tx++) {
        u16 c[9]; int cl[9], rep[9], nc = 0;
        for (int k = 0; k < 9; k++) {
            c[k] = src[ty + k / 3][tx + k % 3];
            int g = 0; while (g < nc && !hd_near(c[k], c[rep[g]])) g++;
            if (g == nc) rep[nc++] = k;
            cl[k] = g;
        }
        u16 *o = j->px + (size_t)ty * HF * HW + tx * HF;
        if (nc == 1 && !c[4]) { for (int b = 0; b < HF; b++) memset(o + b * HW, 0, HF * 2); continue; }
        for (int b = 0; b < HF; b++) for (int a = 0; a < HF; a++) {
            float tot[9] = { 0 };
            for (int k = 0; k < 9; k++) tot[cl[k]] += hd_g[b][k / 3] * hd_g[a][k % 3];
            int win = cl[4]; for (int g = 0; g < nc; g++) if (tot[g] > tot[win] + 1e-6f) win = g;
            u16 out;
            if (!c[rep[win]]) out = 0;
            else {
                /* bilinéaire entre les 4 texels les plus proches, ceux du groupe gagnant seulement */
                float ax = fabsf(hd_o[a]), ay = fabsf(hd_o[b]); int nx = hd_o[a] < 0 ? 0 : 2, ny = hd_o[b] < 0 ? 0 : 6;
                int kk[4] = { 4, 3 + nx, ny + 1, ny + nx }; float ww[4] = { (1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay };
                float sr = 0, sg = 0, sb = 0, sw = 0; int best = -1; float bw = -1;
                for (int i = 0; i < 4; i++) if (cl[kk[i]] == win) {
                    u16 t = c[kk[i]]; sr += ww[i] * (t & 31); sg += ww[i] * ((t >> 5) & 31); sb += ww[i] * ((t >> 10) & 31); sw += ww[i];
                    if (ww[i] > bw) { bw = ww[i]; best = kk[i]; }
                }
                if (sw < 1e-4f) {
                    for (int k = 0; k < 9; k++) if (cl[k] == win) { float w = hd_g[b][k / 3] * hd_g[a][k % 3]; if (w > bw) { bw = w; best = k; } }
                    out = c[best];
                } else {
                    int r = (int)(sr / sw + 0.5f), g = (int)(sg / sw + 0.5f), bl = (int)(sb / sw + 0.5f);
                    out = (u16)(r | g << 5 | bl << 10 | (c[best] & 0x8000));
                    if (!out) out = c[best];
                }
            }
            o[b * HW + a] = out;
        }
    }
}

/* empreinte des texels (bord compris) et de la palette d'une tuile */
static u64 hd_sum(u32 k) {
    int tu, tv, px, py, dp, cx, cy; hd_key(k, &tu, &tv, &px, &py, &dp, &cx, &cy);
    int u0 = tu * HT - 1, u1 = tu * HT + HT, v0 = tv * HT - 1, v1 = tv * HT + HT;
    if (u0 < 0) u0 = 0; if (v0 < 0) v0 = 0; if (u1 > 255) u1 = 255; if (v1 > 255) v1 = 255;
    int sh = dp == 0 ? 2 : dp == 1 ? 1 : 0;
    u64 h = 1469598103934665603ull;
    for (int v = v0; v <= v1; v++) for (int x = u0 >> sh; x <= u1 >> sh; x++) h = (h ^ TX(px + x, py + v)) * 1099511628211ull;
    if (dp < 2) for (int i = 0; i < (dp ? 256 : 16); i++) h = (h ^ TX(cx + i, cy)) * 1099511628211ull;
    return h;
}

static inline u32 hd_hash(u32 k) { return (k * 2654435761u) >> 19; }
static void hd_reslot(void) {
    memset(hd_slot, 0, sizeof hd_slot);
    for (int i = 0; i < hd_n; i++) { u32 h = hd_hash(hd_t[i].key); while (hd_slot[h]) h = (h + 1) & (HD_SLOTS - 1); hd_slot[h] = i + 1; }
}
static HTile *hd_get(u32 k) {
    for (u32 h = hd_hash(k);; h = (h + 1) & (HD_SLOTS - 1)) { int i = hd_slot[h]; if (!i) return 0; if (hd_t[i - 1].key == k) return &hd_t[i - 1]; }
}
static HTile *hd_add(u32 k) {
    if (hd_n == HD_MAX) {                 /* plein : on oublie les tuiles pas utilisées dans ce lot */
        int m = 0;
        for (int i = 0; i < hd_n; i++) if (hd_t[i].used == hd_pass) hd_t[m++] = hd_t[i]; else free(hd_t[i].px);
        hd_n = m; hd_reslot();
        if (hd_n == HD_MAX) return 0;
    }
    HTile *e = &hd_t[hd_n++]; e->key = k; e->px = 0; e->used = 0;
    u32 h = hd_hash(k); while (hd_slot[h]) h = (h + 1) & (HD_SLOTS - 1); hd_slot[h] = hd_n;
    return e;
}
static u16 *hd_tile(const RState *s, int tu, int tv) {
    int cx = s->pg_depth >= 2 ? 0 : s->clut_x, cy = s->pg_depth >= 2 ? 0 : s->clut_y;
    u32 k = 0x80000000u | (u32)tu | (u32)tv << 3 | (u32)(s->pg_x >> 6) << 6 | (u32)(s->pg_y >> 8) << 10 | (u32)(s->pg_depth & 3) << 11
          | (u32)((cx >> 4) & 63) << 13 | (u32)(cy & 511) << 19;
    HTile *e = hd_get(k);
    if (e && e->used == hd_pass) return e->px;
    u64 sum = hd_sum(k);
    if (!e) { if (!(e = hd_add(k))) return 0; e->sum = ~sum; }
    e->used = hd_pass;
    if (e->sum != sum || !e->px) {
        if (!e->px && !(e->px = malloc((size_t)HW * HW * 2))) return 0;
        e->sum = sum; hd_bq[hd_nb].key = k; hd_bq[hd_nb].px = e->px; hd_nb++;
    }
    return e->px;
}

/* ---- éléments redessinés : reconnus à l'empreinte de leurs couleurs (cache par endroit de la mémoire vidéo) */
int gpu_hd2d = 1;
typedef struct { u32 key[3]; u32 used; u64 raw; int n, rec[4]; u16 *bg[4]; } RepE;
#define REP_N 2048
static RepE rep_c[REP_N];
static inline int rep_near(u16 a, u16 b) {
    int dr = (a & 31) - (b & 31), dg = ((a >> 5) & 31) - ((b >> 5) & 31), db = ((a >> 10) & 31) - ((b >> 10) & 31);
    return abs(dr) <= 5 && abs(dg) <= 5 && abs(db) <= 5;
}
static inline int rep_lum(u16 t) { int r = t & 31, g = (t >> 5) & 31, b = (t >> 10) & 31; return r > g ? (r > b ? r : b) : (g > b ? g : b); }
static inline int rep_gris(u16 t) {                          /* gris : canaux à 2 près */
    int r = t & 31, g = (t >> 5) & 31, b = (t >> 10) & 31, lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
    return rep_lum(t) - lo <= 2;
}
/* fond d'une zone de recette partielle : les texels du texte d'origine (couleurs du remplissage ou de l'ombre de la
 * recette, et leur frange d'un texel) sont remplacés par le texel de fond le plus proche sur la même ligne (sinon la même
 * colonne). Le texte vectoriel se pose ensuite dessus sans que les lettres d'origine ne paraissent au travers. */
static u16 *rep_fond(const RState *s, int cx, int cy, int u0, int v0, const Hd2dRecette *r) {
    int w = r->w, h = r->h; size_t N = (size_t)w * h;
    u16 *bg = malloc(N * 2), *src = malloc(N * 2); unsigned char *m = calloc(N, 1), *m2 = calloc(N, 1);
    if (!bg || !src || !m || !m2) { free(bg); free(src); free(m); free(m2); return 0; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int ex = r->ox + x, ey = r->oy + y; u16 t = 0;
        if (ex >= 0 && ey >= 0 && ex < r->ew && ey < r->eh) t = hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, (u0 + ex) & 255, (v0 + ey) & 255);
        src[y * w + x] = t;
        if (!t) continue;
        int txt = rep_near(t, r->shadow);
        for (int j = 0; j < h && !txt; j++) if (r->rows[j] && rep_near(t, r->rows[j])) txt = 1;
        m[y * w + x] = (unsigned char)txt;
    }
    /* texte gris sur fond noir (ligne © du titre, « Now Loading ») : les gris de lissage entre le fond et les lettres sont
     * aussi du texte ; sinon ils resteraient en fantôme sous le texte vectoriel */
    {
        int gris = rep_gris(r->shadow), nb = 0, lum = 0;
        for (int j = 0; j < h && gris; j++) if (r->rows[j] && !rep_gris(r->rows[j])) gris = 0;
        for (size_t k = 0; k < N && gris; k++) if (!m[k]) { nb++; lum += src[k] ? rep_lum(src[k]) : 0; }   /* transparent = noir */
        if (gris && nb && lum <= 4 * nb)
            for (size_t k = 0; k < N; k++) if (src[k] && !m[k] && rep_gris(src[k]) && rep_lum(src[k]) > 4) m[k] = 1;
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int a = 0;
        for (int j = -1; j <= 1 && !a; j++) for (int i = -1; i <= 1; i++) { int yy = y + j, xx = x + i; if (yy >= 0 && xx >= 0 && yy < h && xx < w && m[yy * w + xx]) { a = 1; break; } }
        m2[y * w + x] = (unsigned char)(a && src[y * w + x]);
    }
    for (int y = 0; y < h; y++) {
        /* couleur dominante du fond de la ligne (médiane par canal des texels hors texte) : départage gauche / droite */
        int rr[32] = { 0 }, gg[32] = { 0 }, bb[32] = { 0 }, nb = 0; u16 med = 0;
        for (int x = 0; x < w; x++) if (!m2[y * w + x] && src[y * w + x]) { u16 t = src[y * w + x]; rr[t & 31]++; gg[(t >> 5) & 31]++; bb[(t >> 10) & 31]++; nb++; }
        if (nb) { int c[3] = { 0, 0, 0 }, *hs[3] = { rr, gg, bb }; for (int k = 0; k < 3; k++) { int a = 0; while (a < 31 && (c[k] += hs[k][a]) * 2 < nb) a++; c[k] = a; } med = (u16)(c[0] | c[1] << 5 | c[2] << 10); }
        for (int x = 0; x < w; x++) {
            u16 t = src[y * w + x];
            if (m2[y * w + x]) {
                int xl = x - 1, xr = x + 1;
                while (xl >= 0 && (m2[y * w + xl] || !src[y * w + xl])) xl--;
                while (xr < w && (m2[y * w + xr] || !src[y * w + xr])) xr++;
                if (xl < 0 && xr >= w) {
                    int best = -1, bd = 1 << 30;
                    for (int yy = 0; yy < h; yy++) if (!m2[yy * w + x] && src[yy * w + x] && abs(yy - y) < bd) { bd = abs(yy - y); best = yy * w + x; }
                    t = best >= 0 ? src[best] : 0;
                } else if (xl < 0) t = src[y * w + xr];
                else if (xr >= w) t = src[y * w + xl];
                else {
                    u16 a = src[y * w + xl], b = src[y * w + xr];
                    int da = abs((a & 31) - (med & 31)) + abs(((a >> 5) & 31) - ((med >> 5) & 31)) + abs(((a >> 10) & 31) - ((med >> 10) & 31));
                    int db = abs((b & 31) - (med & 31)) + abs(((b >> 5) & 31) - ((med >> 5) & 31)) + abs(((b >> 10) & 31) - ((med >> 10) & 31));
                    t = da < db || (da == db && x - xl <= xr - x) ? a : b;
                }
            }
            bg[y * w + x] = t;
        }
    }
    free(src); free(m); free(m2);
    return bg;
}
static u64 rep_raw(int px, int py, int dp, int cx, int cy, int u0, int v0, int w, int h) {
    int sh = dp == 0 ? 2 : dp == 1 ? 1 : 0;
    u64 hs = 1469598103934665603ull;
    for (int v = v0; v < v0 + h; v++) for (int x = u0 >> sh; x <= (u0 + w - 1) >> sh; x++) hs = (hs ^ TX(px + x, py + v)) * 1099511628211ull;
    if (dp < 2) for (int i = 0; i < (dp ? 256 : 16); i++) hs = (hs ^ TX(cx + i, cy)) * 1099511628211ull;
    return hs;
}
static RepE *rep_find(const RState *s, int u0, int v0, int w, int h) {
    int cx = s->pg_depth >= 2 ? 0 : s->clut_x, cy = s->pg_depth >= 2 ? 0 : s->clut_y;
    u32 k0 = (u32)s->pg_x | (u32)s->pg_y << 10 | (u32)(s->pg_depth & 3) << 20 | 1u << 31, k1 = (u32)cx | (u32)cy << 10, k2 = (u32)u0 | (u32)v0 << 8 | (u32)w << 16 | (u32)h << 24;
    u32 hh = ((k0 * 2654435761u) ^ (k1 * 2246822519u) ^ (k2 * 3266489917u)) % REP_N;
    RepE *e = 0;
    for (int j = 0; j < 16; j++) {
        RepE *q = &rep_c[(hh + j) % REP_N];
        if (q->key[0] == k0 && q->key[1] == k1 && q->key[2] == k2) { e = q; break; }
        if (!q->key[0] || q->used + 64 < hd_pass) { if (!e) e = q; if (!q->key[0]) break; }
    }
    if (!e) return 0;
    if (e->key[0] == k0 && e->key[1] == k1 && e->key[2] == k2 && e->used == hd_pass) return e;
    u64 raw = rep_raw(s->pg_x, s->pg_y, s->pg_depth, cx, cy, u0, v0, w, h);
    if (!(e->key[0] == k0 && e->key[1] == k1 && e->key[2] == k2 && e->raw == raw)) {
        for (int k = 0; k < e->n; k++) { free(e->bg[k]); e->bg[k] = 0; }
        u32 f = 2166136261u;
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) f = (f ^ hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, (u0 + i) & 255, (v0 + j) & 255)) * 16777619u;
        e->key[0] = k0; e->key[1] = k1; e->key[2] = k2; e->raw = raw; e->n = 0;
        int r = hd2d_find(f, w, h);
        if (r >= 0) { e->rec[0] = r; e->n = 1; }
        else {                                    /* recettes partielles : zones de cet élément (même taille) */
            const int *part; int np = hd2d_partiels(&part);
            for (int q = 0; q < np && e->n < 4; q++) {
                const Hd2dRecette *R = &hd2d_recettes[part[q]];
                if (R->ew != w || R->eh != h) continue;
                int x0 = R->ox < 0 ? 0 : R->ox, y0 = R->oy < 0 ? 0 : R->oy, x1 = R->ox + R->w > w ? w : R->ox + R->w, y1 = R->oy + R->h > h ? h : R->oy + R->h;
                if (x1 <= x0 || y1 <= y0) continue;
                int same = -1;                    /* même zone qu'une recette déjà essayée : empreinte connue */
                for (int p2 = 0; p2 < q; p2++) { const Hd2dRecette *P = &hd2d_recettes[part[p2]]; if (P->ew == w && P->eh == h && P->ox == R->ox && P->oy == R->oy && P->w == R->w && P->h == R->h) { same = p2; break; } }
                static u32 fz[4096];
                if (same >= 0) f = fz[same];
                else {
                    f = 2166136261u;
                    for (int j = y0; j < y1; j++) for (int i = x0; i < x1; i++) f = (f ^ hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, (u0 + i) & 255, (v0 + j) & 255)) * 16777619u;
                }
                if (q < 4096) fz[q] = f;
                if (R->sum != f) continue;
                e->rec[e->n] = part[q]; e->bg[e->n] = rep_fond(s, cx, cy, u0, v0, R); e->n++;
            }
        }
    }
    e->used = hd_pass;
    return e;
}

/* ---- arbres redessinés (arbres.c) : triangles du décor 3D dont le rectangle de texture est dans celui d'une texture
 * d'arbre reconnue à l'empreinte de ses texels (le jeu dessine un arbre en un quadrilatère entier, ou en quarts et en
 * seizièmes quand il est proche : on cherche le rectangle de la recette, aligné sur ces fractions, qui contient celui
 * du triangle). Cache par rectangle de texture (négatifs compris, revérifiés de temps en temps). */
int gpu_arbres = 0;
typedef struct { u32 key[3]; u32 used, chk; u64 raw; short rec, ru0, rv0; } ArbE;
#define ARB_N 16384
static ArbE arb_c[ARB_N];
static struct { u32 k0, k1; short ou, ov, rec; } arb_pl[32]; static int arb_npl;   /* emplacements d'arbres déjà reconnus (page, palette, origine) */
static int arb_try(const RState *s, int cx, int cy, int rec, int ou, int ov) {
    const ArbreRecette *r = &arbres_recettes[rec];
    if (ou < 0 || ov < 0 || ou + r->w > 256 || ov + r->h > 256) return 0;
    /* tri rapide : coins du haut transparents (ciel), centre opaque */
    if (hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, ou, ov) || hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, ou + r->w - 1, ov)
        || !hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, ou + r->w / 2, ov + r->h / 2)) return 0;
    u32 f = 2166136261u;
    for (int j = 0; j < r->h; j++) for (int i = 0; i < r->w; i++) f = (f ^ hd_texel(s->pg_x, s->pg_y, s->pg_depth, cx, cy, ou + i, ov + j)) * 16777619u;
    return f == r->sum;
}
static int arb_find(const RState *s, int u0, int v0, int u1, int v1, int *ru0, int *rv0) {
    int w = u1 - u0 + 1, h = v1 - v0 + 1;
    if (s->pg_depth != 0 || w < 14 || h < 14 || u1 > 255 || v1 > 255) return -1;   /* arbres : textures 4 bits, pas minuscules (un seizième au moins) */
    int cx = s->clut_x, cy = s->clut_y;
    u32 k0 = (u32)s->pg_x | (u32)s->pg_y << 10 | 1u << 31, k1 = (u32)cx | (u32)cy << 10, k2 = (u32)u0 | (u32)v0 << 8 | (u32)w << 16 | (u32)h << 24;
    u32 hh = ((k0 * 2654435761u) ^ (k1 * 2246822519u) ^ (k2 * 3266489917u)) % ARB_N;
    ArbE *e = 0;
    for (int j = 0; j < 16; j++) {
        ArbE *q = &arb_c[(hh + j) % ARB_N];
        if (q->key[0] == k0 && q->key[1] == k1 && q->key[2] == k2) { e = q; break; }
        if (!q->key[0] || q->used + 64 < hd_pass) { if (!e) e = q; if (!q->key[0]) break; }
    }
    if (!e) return -1;
    int same = e->key[0] == k0 && e->key[1] == k1 && e->key[2] == k2;
    if (same && e->used == hd_pass) { *ru0 = e->ru0; *rv0 = e->rv0; return e->rec; }
    /* un négatif n'est recherché à nouveau que tous les 64 lots (nouveau parcours chargé) ; un arbre reconnu est
     * revérifié à chaque lot sur l'empreinte brute de ses texels (pas chère : quelques rectangles) */
    if (same && e->rec < 0 && hd_pass - e->chk < 64) { e->used = hd_pass; return -1; }
    if (same && e->rec >= 0 && e->raw == rep_raw(s->pg_x, s->pg_y, s->pg_depth, cx, cy, u0, v0, w, h)) { e->used = hd_pass; *ru0 = e->ru0; *rv0 = e->rv0; return e->rec; }
    int rec = -1, ou = 0, ov = 0;
    /* d'abord les emplacements déjà reconnus (les morceaux d'un arbre proche, découpés n'importe comment) */
    for (int i = 0; i < arb_npl && rec < 0; i++) {
        const ArbreRecette *r = &arbres_recettes[arb_pl[i].rec];
        if (arb_pl[i].k0 == k0 && arb_pl[i].k1 == k1 && arb_pl[i].ou <= u0 && arb_pl[i].ov <= v0 && arb_pl[i].ou + r->w - 1 >= u1 && arb_pl[i].ov + r->h - 1 >= v1
            && arb_try(s, cx, cy, arb_pl[i].rec, arb_pl[i].ou, arb_pl[i].ov)) { rec = arb_pl[i].rec; ou = arb_pl[i].ou; ov = arb_pl[i].ov; }
    }
    /* sinon, pour un rectangle d'au moins un quart de recette (arbre entier ou quartiers d'un arbre proche) : le
     * rectangle de la recette aligné sur ces fractions qui le contient (les seizièmes passent par les emplacements) */
    for (int i = 0; i < arbres_nrecettes && rec < 0; i++) {
        const ArbreRecette *r = &arbres_recettes[i];
        if (w > r->w + 1 || h > r->h + 1 || w < r->w / 2 - 1 || h < r->h / 2 - 1) continue;
        int cu[4] = { u0, u0 - r->w / 2, u0 - r->w / 4, u1 - r->w + 1 }, cv[4] = { v0, v0 - r->h / 2, v0 - r->h / 4, v1 - r->h + 1 };
        for (int a = 0; a < 4 && rec < 0; a++) for (int b = 0; b < 4 && rec < 0; b++)
            for (int da = -1; da <= 1 && rec < 0; da++) for (int db = -1; db <= 1 && rec < 0; db++) {   /* quartiers décalés d'un texel */
                int tu = cu[a] + da, tv = cv[b] + db;
                if (tu > u0 || tv > v0 || tu + r->w - 1 < u1 || tv + r->h - 1 < v1) continue;
                if (arb_try(s, cx, cy, i, tu, tv)) { rec = i; ou = tu; ov = tv; }
            }
    }
    e->key[0] = k0; e->key[1] = k1; e->key[2] = k2; e->rec = (short)rec; e->ru0 = (short)ou; e->rv0 = (short)ov;
    e->raw = rec >= 0 ? rep_raw(s->pg_x, s->pg_y, s->pg_depth, cx, cy, u0, v0, w, h) : 0;
    if (rec >= 0) {
        int i = 0; while (i < arb_npl && !(arb_pl[i].k0 == k0 && arb_pl[i].k1 == k1 && arb_pl[i].ou == ou && arb_pl[i].ov == ov)) i++;
        if (i == arb_npl) { if (arb_npl == 32) { memmove(arb_pl, arb_pl + 1, sizeof arb_pl - sizeof *arb_pl); arb_npl--; } arb_pl[arb_npl].k0 = k0; arb_pl[arb_npl].k1 = k1; arb_pl[arb_npl].ou = (short)ou; arb_pl[arb_npl].ov = (short)ov; arb_pl[arb_npl].rec = (short)rec; arb_npl++; }
    }
    e->used = hd_pass; e->chk = hd_pass;
    *ru0 = ou; *rv0 = ov;
    return rec;
}
/* l'image de l'arbre, à la finesse qui va à sa taille à l'écran (faite à la première rencontre depuis les texels) */
static const u16 *arb_image(const RState *s, int rec, int ru0, int rv0, int F) {
    if (!arbres_cached(rec, F)) {
        const ArbreRecette *r = &arbres_recettes[rec];
        u16 *tex = malloc((size_t)r->w * r->h * 2); if (!tex) return 0;
        for (int j = 0; j < r->h; j++) for (int i = 0; i < r->w; i++) tex[j * r->w + i] = hd_texel(s->pg_x, s->pg_y, s->pg_depth, s->clut_x, s->clut_y, ru0 + i, rv0 + j);
        const u16 *img = arbres_image(rec, F, tex); free(tex); return img;
    }
    return arbres_image(rec, F, 0);
}

/* avant chaque lot : tuiles de chaque primitive texturée (calculées ou refaites si besoin) */
static void hd_prepass(Prim *list, int n) {
    if (!hd_g[0][1]) for (int a = 0; a < HF; a++) {
        hd_o[a] = (a + 0.5f) / HF - 0.5f;
        for (int d = -1; d <= 1; d++) hd_g[a][d + 1] = expf(-(d - hd_o[a]) * (d - hd_o[a]) / HD_S2);
    }
    hd_pass++; hd_np = 0; hd_nb = 0;
    struct { int x, y, c; } anc[16]; int nanc = 0;   /* étiquettes ancres des colonnes du HUD (hd2d_colonnes) */
    for (int i = 0; i < n; i++) {
        Prim *p = &list[i]; p->hd = 0; p->nrep = 0; p->rpart = 0; p->tissu = 0;
        if (!p->textured || p->kind > 1) continue;
        const RState *s = &p->st;
        if (s->twmx || s->twmy) continue;
        int u0, u1, v0, v1;
        if (p->kind == 0) {
            u0 = u1 = p->v[0].u; v0 = v1 = p->v[0].v;
            for (int k = 1; k < 3; k++) { if (p->v[k].u < u0) u0 = p->v[k].u; if (p->v[k].u > u1) u1 = p->v[k].u; if (p->v[k].v < v0) v0 = p->v[k].v; if (p->v[k].v > v1) v1 = p->v[k].v; }
            if (p->v[0].z > 0 || p->v[1].z > 0 || p->v[2].z > 0) {   /* décor 3D : pas un élément 2D ; arbres redessinés */
                if (gpu_arbres && arbres_nrecettes) {
                    int ru0, rv0, r = arb_find(s, u0, v0, u1, v1, &ru0, &rv0);
                    if (r >= 0) {
                        int sw = p->maxx - p->minx, sh = p->maxy - p->miny, tw = u1 - u0 + 1, th = v1 - v0 + 1;
                        int ratio = ((sw > sh ? sw : sh) * gpu_scale * 2 + 1) / (tw > th ? tw : th);   /* points d'écran par texel, x2 */
                        int F = ratio >= 6 ? 4 : ratio >= 3 ? 2 : 1;
                        if ((p->rep[0] = arb_image(s, r, ru0, rv0, F))) { p->rbg[0] = 0; p->ru0[0] = (short)ru0; p->rv0[0] = (short)rv0; p->rw[0] = arbres_recettes[r].w; p->rh[0] = arbres_recettes[r].h; p->rf = F; p->nrep = 1; continue; }
                    }
                }
                goto tiles;
            }
        } else {
            u0 = p->flipx ? p->v[0].u - (p->w - 1) : p->v[0].u; u1 = u0 + p->w - 1;
            v0 = p->flipy ? p->v[0].v - (p->h - 1) : p->v[0].v; v1 = v0 + p->h - 1;
            if (u0 < 0 || v0 < 0 || u1 > 255 || v1 > 255) continue;
        }
        if (gpu_hd2d && hd2d_nrecettes) {
            RepE *e = rep_find(s, u0, v0, u1 - u0 + 1, v1 - v0 + 1);
            for (int k = 0; e && k < e->n && p->nrep < 4; k++) {
                const Hd2dRecette *R = &hd2d_recettes[e->rec[k]]; const u16 *im = hd2d_image(e->rec[k], HF);
                if (!im) continue;
                int q = p->nrep++; p->rep[q] = im; p->rbg[q] = e->bg[k]; p->ru0[q] = (short)(u0 + R->ox); p->rv0[q] = (short)(v0 + R->oy); p->rw[q] = R->w; p->rh[q] = R->h; p->rf = HF;
                if (e->bg[k]) p->rpart = 1;
                if (p->kind == 1 && nanc < 16) for (int c = 0; c < hd2d_ncolonnes; c++)
                    if (hd2d_colonnes[c].sum == R->sum && hd2d_colonnes[c].w == R->w && hd2d_colonnes[c].h == R->h) { anc[nanc].x = p->v[0].x; anc[nanc].y = p->v[0].y; anc[nanc].c = c; nanc++; break; }
            }
            if (p->nrep && !p->rpart) continue;
        }
    tiles:
        /* tissus HD (costumes.c : vêtements des riders) : image HF fois plus fine de la zone de texture reconnue,
         * lue comme un élément redessiné (p->rep) ; sinon les tuiles lissées ci-dessous */
        if (p->kind == 0 && costumes_on) {
            int ru0, rv0, rw, rh, sw = p->maxx - p->minx, sh = p->maxy - p->miny, tw = u1 - u0 + 1, th = v1 - v0 + 1;
            int ratio = ((sw > sh ? sw : sh) * gpu_scale * 2 + 1) / (tw > th ? tw : th);   /* points d'écran par texel, x2 */
            int F = ratio >= 5 ? 4 : ratio >= 2 ? 2 : 0;   /* de loin : texture d'origine (pas de scintillement) */
            costumes_trace(tex_src, s->pg_x, s->pg_y, s->pg_depth, s->clut_x, s->clut_y, u0, v0, u1, v1);
            if (F && (p->rep[0] = costumes_find(tex_src, s->pg_x, s->pg_y, s->pg_depth, s->clut_x, s->clut_y, u0, v0, u1, v1, F, &ru0, &rv0, &rw, &rh))) { p->rbg[0] = 0; p->ru0[0] = (short)ru0; p->rv0[0] = (short)rv0; p->rw[0] = (short)rw; p->rh[0] = (short)rh; p->rf = F; p->nrep = 1; p->tissu = 1; continue; }
        }
        if (!gpu_hdtex) continue;
        int tu0 = u0 >> 5, tu1 = u1 >> 5, tv0 = v0 >> 5, tv1 = v1 >> 5, nt = (tu1 - tu0 + 1) * (tv1 - tv0 + 1);
        if (hd_np + nt > hd_cap) {
            int nc = hd_cap ? hd_cap * 2 : 16384; while (nc < hd_np + nt) nc *= 2;
            u16 **np = realloc(hd_ptr, sizeof *np * nc); if (!np) continue;
            hd_ptr = np; hd_cap = nc;
        }
        p->hd = hd_np + 1; p->htu0 = tu0; p->htv0 = tv0; p->hntu = tu1 - tu0 + 1; p->hntv = tv1 - tv0 + 1;
        for (int tv = tv0; tv <= tv1; tv++) for (int tu = tu0; tu <= tu1; tu++) hd_ptr[hd_np++] = hd_tile(s, tu, tv);
    }
    /* colonnes du HUD (affichage seul) : les cases de la ligne d'une étiquette ancre sont décalées (valeurs SECT1-3 au x de TIME) */
    for (int a = 0; a < nanc; a++) {
        const Hd2dColonne *c = &hd2d_colonnes[anc[a].c];
        for (int i = 0; i < n; i++) {
            Prim *p = &list[i];
            if (p->kind != 1 || !p->textured || p->w != c->cw || p->h != c->ch || p->v[0].y != anc[a].y) continue;
            int k = p->v[0].x - anc[a].x - c->dx;
            if (k < 0 || k % c->pas || k / c->pas >= c->n) continue;
            p->v[0].x += c->decal;
        }
    }
}
static void hd_build_part(int t, int N) { for (int i = t; i < hd_nb; i += N) hd_build(&hd_bq[i]); }

/* la ligne Y de la cible appartient-elle à ce cœur ? (bandes de 8 lignes entrelacées) */
#define OWN(Y) (N == 1 || (((Y) >> 3) % N) == t)

static inline s64 fdiv(s64 a, s64 b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }   /* b > 0, arrondi vers le bas */
static inline s64 cdiv(s64 a, s64 b) { return -fdiv(-a, b); }

/* Triangle dans une cible à l'échelle S. Le pixel X de la cible est échantillonné au point (2X + 1 - S) / 2S en
 * coordonnées d'origine (en x1 : X) ; les sommets (en 1/FP de pixel) sont donc pris en unités 1/(2S FP). Pour chaque ligne, l'intervalle des
 * pixels intérieurs est calculé exactement sur les trois arêtes. Couleurs et UV : équations de plan. */
static void tri_target(u16 *buf, int stride, int S, const Prim *p, int t, int N) {
    const RState *s = &p->st;
    const Vtx *p0 = &p->v[0], *p1 = &p->v[1], *p2 = &p->v[2];
    int K = 2 * S, gouraud = p->gouraud, textured = p->textured, raw = p->raw, semi = p->semi, dth = p->dth && !(S > 1 && (gpu_hdtex || p->ciel || p->nrep));   /* tramage : grille visible une fois agrandi */
    s64 x0 = (s64)p0->fx * K, y0 = (s64)p0->fy * K, x1 = (s64)p1->fx * K, y1 = (s64)p1->fy * K, x2 = (s64)p2->fx * K, y2 = (s64)p2->fy * K;
    int X1 = p->minx * S - S, X2 = p->maxx * S + S, Y1 = p->miny * S - S, Y2 = p->maxy * S + S;
    int cx1 = s->cx1 * S, cy1 = s->cy1 * S, cx2 = s->cx2 * S + S - 1, cy2 = s->cy2 * S + S - 1;
    if (X1 < cx1) X1 = cx1; if (Y1 < cy1) Y1 = cy1; if (X2 > cx2) X2 = cx2; if (Y2 > cy2) Y2 = cy2;
    if (X1 > X2 || Y1 > Y2) return;
    /* w0 = arête p1->p2, w1 = p2->p0, w2 = p0->p1 ; w(px,py) = (bx-ax)(py-ay) - (by-ay)(px-ax) */
    s64 A[3] = { -(y2 - y1) * 2 * FP, -(y0 - y2) * 2 * FP, -(y1 - y0) * 2 * FP };   /* par pixel en X */
    s64 B[3] = { (x2 - x1) * 2 * FP, (x0 - x2) * 2 * FP, (x1 - x0) * 2 * FP };      /* par pixel en Y */
    s64 px = (2 * (s64)X1 + 1 - S) * FP, py = (2 * (s64)Y1 + 1 - S) * FP;
    s64 w[3] = { (x2 - x1) * (py - y1) - (y2 - y1) * (px - x1),
                 (x0 - x2) * (py - y2) - (y0 - y2) * (px - x2),
                 (x1 - x0) * (py - y0) - (y1 - y0) * (px - x0) };
    double inv = 1.0 / (double)(w[0] + w[1] + w[2]);   /* = aire (constante) */
    FxG *G = S > 1 ? fx_cur : 0; FxTri ft; int fxi = 0;   /* effets : tampon d'informations de la cible (fx.c), */
    const s64 w0[3] = { w[0], w[1], w[2] };              /* préparé au premier pixel de ce cœur */
    /* Sommets précis (x2..x4) : les parties d'un modèle (torse, bras…) sont projetées chacune avec sa matrice ; leurs
     * sommets communs, confondus une fois arrondis au pixel comme sur la console, diffèrent d'une fraction de pixel au
     * sous-pixel, et une fente laisse voir le fond entre deux triangles voisins (traits blancs sur les riders). Chaque
     * arête d'un triangle 3D opaque est donc poussée d'un demi-pixel de la cible : les fentes de moins d'un pixel de
     * la cible sont comblées, la silhouette grossit d'un demi-pixel de la cible au plus. En x1, rien ne change. */
    s64 ex[3] = { 0, 0, 0 };
    int expand = S > 1 && (gpu_subpixel || gpu_interp) && !semi && p0->z > 0 && p1->z > 0 && p2->z > 0;
    if (expand) {                                        /* distance à l'arête = w / |arête| ; un demi-pixel de la cible = FP unités */
        ex[0] = (s64)(FP * sqrt((double)(x2 - x1) * (x2 - x1) + (double)(y2 - y1) * (y2 - y1)));
        ex[1] = (s64)(FP * sqrt((double)(x0 - x2) * (x0 - x2) + (double)(y0 - y2) * (y0 - y2)));
        ex[2] = (s64)(FP * sqrt((double)(x1 - x0) * (x1 - x0) + (double)(y1 - y0) * (y1 - y0)));
    }
    double at[6][3]; int na = 0;
    if (gouraud) for (int k = 0; k < 3; k++) {
        double a0 = k == 0 ? p0->r : k == 1 ? p0->g : p0->b, a1 = k == 0 ? p1->r : k == 1 ? p1->g : p1->b, a2 = k == 0 ? p2->r : k == 1 ? p2->g : p2->b;
        at[na][0] = (w[0] * a0 + w[1] * a1 + w[2] * a2) * inv; at[na][1] = (A[0] * a0 + A[1] * a1 + A[2] * a2) * inv; at[na][2] = (B[0] * a0 + B[1] * a1 + B[2] * a2) * inv; na++;
    }
    int ia_u = na, persp = textured && p->persp;
    double umin = 0, umax = 0, vmin = 0, vmax = 0;
    if (persp) {
        /* perspective : on interpole 1/z, u/z et v/z (linéaires à l'écran), puis u = (u/z) / (1/z) à chaque pixel */
        double q[3] = { 1.0 / p0->z, 1.0 / p1->z, 1.0 / p2->z };
        for (int k = 0; k < 3; k++) {
            double a0 = q[0], a1 = q[1], a2 = q[2];
            if (k == 1) { a0 *= p0->u; a1 *= p1->u; a2 *= p2->u; } else if (k == 2) { a0 *= p0->v; a1 *= p1->v; a2 *= p2->v; }
            at[na][0] = (w[0] * a0 + w[1] * a1 + w[2] * a2) * inv; at[na][1] = (A[0] * a0 + A[1] * a1 + A[2] * a2) * inv; at[na][2] = (B[0] * a0 + B[1] * a1 + B[2] * a2) * inv; na++;
        }
        /* les UV restent dans ceux du triangle (pas de débord sur les textures voisines de la page) */
        umin = umax = p0->u; vmin = vmax = p0->v;
        for (int i = 1; i < 3; i++) { const Vtx *q2 = &p->v[i]; if (q2->u < umin) umin = q2->u; if (q2->u > umax) umax = q2->u; if (q2->v < vmin) vmin = q2->v; if (q2->v > vmax) vmax = q2->v; }
    } else if (textured) {
        for (int k = 0; k < 2; k++) {
            double a0 = k ? p0->v : p0->u, a1 = k ? p1->v : p1->u, a2 = k ? p2->v : p2->u;
            at[na][0] = (w[0] * a0 + w[1] * a1 + w[2] * a2) * inv + 0.0001; at[na][1] = (A[0] * a0 + A[1] * a1 + A[2] * a2) * inv; at[na][2] = (B[0] * a0 + B[1] * a1 + B[2] * a2) * inv; na++;
        }
        if (expand) {                                    /* les points ajoutés hors du triangle gardent ses UV */
            umin = umax = p0->u; vmin = vmax = p0->v;
            for (int i = 1; i < 3; i++) { const Vtx *q2 = &p->v[i]; if (q2->u < umin) umin = q2->u; if (q2->u > umax) umax = q2->u; if (q2->v < vmin) vmin = q2->v; if (q2->v > vmax) vmax = q2->v; }
        }
    }
    int fr = p0->r, fg = p0->g, fb = p0->b, hd = S > 1 && (p->hd || p->nrep || p->ciel);
    if (hd) { umax += 0.999; vmax += 0.999; }
    int clampuv = textured && !persp && expand;
    for (int Y = Y1; Y <= Y2; Y++) {
        if (OWN(Y)) {
            int xl = X1, xr = X2, empty = 0;
            for (int e = 0; e < 3; e++) {
                s64 c = w[e] + p->bias[e] + ex[e];
                if (A[e] > 0) { s64 d = cdiv(-c, A[e]); if (X1 + d > xl) xl = (int)(X1 + d > X2 + 1 ? X2 + 1 : X1 + d); }
                else if (A[e] < 0) { s64 d = fdiv(c, -A[e]); if (X1 + d < xr) xr = (int)(X1 + d < X1 - 1 ? X1 - 1 : X1 + d); }
                else if (c < 0) empty = 1;
            }
            if (!empty && xl <= xr) {
                double val[6], dx = xl - X1;
                for (int k = 0; k < na; k++) val[k] = at[k][0] + at[k][1] * dx;
                u16 *d = buf + (size_t)Y * stride + xl;
                int ny = Y / S, nx = xl / S, sub = xl % S;
                for (int X = xl; X <= xr; X++, d++) {
                    int r = fr, g = fg, b = fb, u = 0, v = 0, got = 0; u16 tx = 0;
                    if (gouraud) {
                        r = (int)val[0]; g = (int)val[1]; b = (int)val[2];
                        if (expand) { r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b; }   /* points hors du triangle */
                    }
                    if (persp) {
                        double iq = 1.0 / val[ia_u], fu = val[ia_u + 1] * iq + 0.0001, fv = val[ia_u + 2] * iq + 0.0001;
                        fu = fu < umin ? umin : fu > umax ? umax : fu; fv = fv < vmin ? vmin : fv > vmax ? vmax : fv;
                        u = (int)fu; v = (int)fv;
                        if (hd) got = p->ciel ? ciel_tex(s->pg_x, fu, fv, X, Y, &tx) : hd_tex(p, fu, fv, &tx);
                    } else if (textured) {
                        double fu = val[ia_u], fv = val[ia_u + 1];
                        if (clampuv) { fu = fu < umin ? umin : fu > umax ? umax : fu; fv = fv < vmin ? vmin : fv > vmax ? vmax : fv; }
                        u = (int)fu; v = (int)fv;
                        if (hd) got = p->ciel ? ciel_tex(s->pg_x, fu, fv, X, Y, &tx) : hd_tex(p, fu, fv, &tx);
                    }
                    if (textured && !got) tx = texel(s, u, v);
                    u16 c; int sm;
                    if (shade_t(s, p->mat ? X : nx, p->mat ? Y : ny, r, g, b, tx, textured, raw, semi, dth, &c, &sm)) {
                        plot(s, d, c, sm);
                        if (G) {
                            if (!fxi) { const float zz[3] = { p0->z, p1->z, p2->z }; const FxV *fe[3] = { &p0->fe, &p1->fe, &p2->fe }; fx_tri_begin(&ft, zz, fe, p->mat, w0, A, B, inv, S); fx_defer(&ft, t, X1, Y1, X2, Y2); fxi = 1; }
                            fx_px(G, &ft, (size_t)Y * stride + X, X - X1, Y - Y1, sm);
                        }
                    }
                    for (int k = 0; k < na; k++) val[k] += at[k][1];
                    if (++sub == S) { sub = 0; nx++; }
                }
            }
        }
        for (int e = 0; e < 3; e++) w[e] += B[e];
        for (int k = 0; k < na; k++) at[k][0] += at[k][2];
    }
}

/* Rectangle (sprite) : chaque pixel d'origine devient un bloc S x S (même texel). */
static void rect_target(u16 *buf, int stride, int S, const Prim *p, int t, int N) {
    const RState *s = &p->st; const Vtx *o = &p->v[0]; FxG *G = S > 1 ? fx_cur : 0;
    int nx1 = o->x, nx2 = o->x + p->w - 1, ny1 = o->y, ny2 = o->y + p->h - 1;
    if (nx1 < s->cx1) nx1 = s->cx1; if (nx2 > s->cx2) nx2 = s->cx2; if (ny1 < s->cy1) ny1 = s->cy1; if (ny2 > s->cy2) ny2 = s->cy2;
    if (nx1 > nx2 || ny1 > ny2) return;
    if (S > 1 && (p->hd || p->nrep)) {     /* textures HD : chaque point de la cible lit la texture fine */
        for (int Y = ny1 * S; Y < (ny2 + 1) * S; Y++) {
            if (!OWN(Y)) continue;
            int ny = Y / S, b = Y - ny * S, dy = ny - o->y, vv = p->flipy ? o->v - dy : o->v + dy;
            double fv = p->flipy ? vv + 1 - (b + 0.5) / S : vv + (b + 0.5) / S;
            u16 *d = buf + (size_t)Y * stride + nx1 * S;
            for (int nx = nx1; nx <= nx2; nx++) {
                int dx = nx - o->x, uu = p->flipx ? o->u - dx : o->u + dx;
                for (int a = 0; a < S; a++, d++) {
                    double fu = p->flipx ? uu + 1 - (a + 0.5) / S : uu + (a + 0.5) / S;
                    u16 tx, c; int sm;
                    if (!hd_tex(p, fu, fv, &tx)) tx = texel(s, uu, vv);
                    if (shade_t(s, nx, ny, o->r, o->g, o->b, tx, 1, p->raw, p->semi, 0, &c, &sm)) { plot(s, d, c, sm); if (G && !sm) fx_clr(G, d - buf, 1); }
                }
            }
        }
        return;
    }
    for (int Y = ny1 * S; Y < (ny2 + 1) * S; Y++) {
        if (!OWN(Y)) continue;
        int ny = Y / S, dy = ny - o->y, vv = p->flipy ? o->v - dy : o->v + dy;
        u16 *d = buf + (size_t)Y * stride + nx1 * S;
        for (int nx = nx1; nx <= nx2; nx++, d += S) {
            int dx = nx - o->x, uu = p->flipx ? o->u - dx : o->u + dx;
            u16 c; int sm;
            if (!shade(s, nx, ny, o->r, o->g, o->b, uu, vv, p->textured, p->raw, p->semi, p->dth, &c, &sm)) continue;
            for (int i = 0; i < S; i++) plot(s, d + i, c, sm);
            if (G && !sm) fx_clr(G, d - buf, S);
        }
    }
}

/* Remplissage (commande 02h) : ignore zone de dessin et masque ; coordonnées repliées sur la mémoire vidéo. */
static void fill_target(u16 *buf, int stride, int S, const Prim *p, int t, int N) {
    int x = p->v[0].x, y = p->v[0].y; u16 col = (u16)p->col; FxG *G = S > 1 ? fx_cur : 0;
    for (int j = 0; j < p->h; j++) {
        int ny = (y + j) & 511;
        for (int b = 0; b < S; b++) {
            int Y = ny * S + b; if (!OWN(Y)) continue;
            u16 *row = buf + (size_t)Y * stride;
            for (int i = 0; i < p->w; i++) { int nx = (x + i) & 1023; for (int a = 0; a < S; a++) row[nx * S + a] = col; if (G) fx_clr(G, (size_t)Y * stride + nx * S, S); }
        }
    }
}

static void draw_prim(u16 *buf, int stride, int S, const Prim *p, int t, int N) {
    switch (p->kind) {
    case 0: tri_target(buf, stride, S, p, t, N); break;
    case 1: rect_target(buf, stride, S, p, t, N); break;
    default: fill_target(buf, stride, S, p, t, N); break;
    }
}

/* ------------------------------------------------------------------ rendu d'une liste de primitives sur plusieurs cœurs */
static Prim *batch; static int nbatch, batch_cap;
static int hv_stale;                  /* image agrandie pas dessinée depuis la dernière image du jeu (voir rec_flip) */
static int nthreads = 1;
static const Prim *run_list; static int run_n; static u16 *run_buf;

static void run_part(int t, int N) { for (int i = 0; i < run_n; i++) draw_prim(run_buf, HSTRIDE, gpu_scale, &run_list[i], t, N); if (fx_cur) fx_resolve(t, N); }
static void (*volatile job)(int t, int N) = run_part;

#ifdef _WIN32
#include <windows.h>
static HANDLE wk_go[16], wk_done[16];   /* au plus 15 cœurs : le principal + 14 aides */
static DWORD WINAPI worker(LPVOID arg) {
    int t = (int)(intptr_t)arg;
    for (;;) { WaitForSingleObject(wk_go[t], INFINITE); job(t, nthreads); SetEvent(wk_done[t]); }
    return 0;
}
static void threads_start(void) {
    static int started; if (started) return; started = 1;
    SYSTEM_INFO si; GetSystemInfo(&si);
    int n = (int)si.dwNumberOfProcessors - 1;           /* un cœur reste au processeur émulé */
    if (n > 15) n = 15; if (n < 1) n = 1;
    for (int i = 1; i < n; i++) {
        wk_go[i] = CreateEvent(0, FALSE, FALSE, 0); wk_done[i] = CreateEvent(0, FALSE, FALSE, 0);
        if (!CreateThread(0, 0, worker, (LPVOID)(intptr_t)i, 0, 0)) { n = i; break; }
    }
    nthreads = n;
}
#else
static void threads_start(void) {}
#endif

/* fait job sur tous les cœurs */
static void run_job(void (*f)(int, int)) {
    job = f;
#ifdef _WIN32
    if (nthreads > 1) {
        for (int i = 1; i < nthreads; i++) SetEvent(wk_go[i]);
        f(0, nthreads);
        WaitForMultipleObjects(nthreads - 1, wk_done + 1, TRUE, INFINITE);
        return;
    }
#endif
    f(0, 1);
}

/* mesure (PERF=1, main.c) : ms cumulées par étape ; 0-1 image du jeu agrandie (textures HD, dessin), 2 interpolation :
 * préparation, 3 fond, 4-5 image interpolée (textures HD, dessin) */
double gpu_perf[8]; int gpu_perf_on;
#ifdef _WIN32
static double gp_now(void) { static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / (double)f.QuadPart; }
#else
static double gp_now(void) { return 0; }
#endif
/* dessine la liste dans une mémoire à l'échelle gpu_scale (le processeur émulé attend : aucune course) */
static void render_list(Prim *list, int n, u16 *buf) {
    if (!n || !buf) return;
    double t0 = gpu_perf_on ? gp_now() : 0; int k = buf == gpu_hvram ? 0 : 4;
    if ((gpu_hdtex || gpu_hd2d || gpu_arbres || costumes_on) && gpu_scale > 1) { costumes_pass(); hd_prepass(list, n); if (hd_nb) run_job(hd_build_part); if (costumes_pending()) run_job(costumes_build_part); }   /* costumes_* : tissus HD (costumes.c) */
    else for (int i = 0; i < n; i++) { list[i].hd = 0; list[i].nrep = 0; list[i].rpart = 0; list[i].tissu = 0; }
    if (gpu_perf_on) { double t1 = gp_now(); gpu_perf[k] += t1 - t0; t0 = t1; }
    /* fond des courses redessiné (ciel.c) : les quadrilatères du dôme qui lisent le panorama */
    int nc = 0;
    for (int i = 0; i < n; i++) { Prim *p = &list[i]; const RState *s = &p->st;
        p->ciel = gpu_scale > 1 && ciel_on && p->kind == 0 && p->textured && ciel_reconnait(s->pg_x, s->pg_y, s->pg_depth, s->clut_x, s->clut_y); nc += p->ciel; }
    if (nc && !ciel_prepare(tex_src)) for (int i = 0; i < n; i++) list[i].ciel = 0;
    run_list = list; run_n = n; run_buf = buf;
    fx_begin(buf, gpu_scale);
    run_job(run_part);
    fx_end();
    if (gpu_perf_on) gpu_perf[k + 1] += gp_now() - t0;
}
void gpu_parallel(void (*f)(int, int)) { threads_start(); run_job(f); }

/* dessine le lot en attente dans la mémoire agrandie */
void gpu_flush(void) {
    if (!nbatch) return;
    if (hv_stale) { nbatch = 0; return; }       /* image agrandie périmée : refaite entière par gpu_hv_refresh avant d'être lue */
    if (gpu_hvram) render_list(batch, nbatch, gpu_hvram);
    nbatch = 0;
}

/* ------------------------------------------------------------------ images enregistrées, pour l'interpolation
 * Chaque image du jeu (de l'apparition d'une image à la suivante) est gardée sous forme de liste de primitives, avec
 * l'identité de chaque sommet venu du GTE. L'affichage redessine la dernière image en faisant glisser chaque sommet
 * depuis sa position dans l'image précédente : alpha = 0 donne l'image précédente, 1 la dernière. */
int gpu_interp;                       /* 1 : enregistrer les images du jeu */
int gpu_record;                       /* 1 : les enregistrer aussi sans interpolation (aperçu « sans / avec » du menu, apercu.c) */
#define REC_ON (gpu_interp || gpu_record)
int gpu_interp_display;               /* 1 : l'affichage redessine les images (inutile de les dessiner deux fois) */
static void hv_rebuild_part(int t, int N) {   /* mémoire vidéo d'origine agrandie telle quelle, par bandes de lignes */
    int S = gpu_scale;
    for (int y = t; y < 512; y += N) {
        u16 *o = gpu_hvram + (size_t)y * S * HSTRIDE; const u16 *src = vram_buf + y * 1024;
        for (int x = 0; x < 1024; x++) { u16 c = src[x]; for (int i = 0; i < S; i++) o[x * S + i] = c; }
        for (int j = 1; j < S; j++) memcpy(o + (size_t)j * HSTRIDE, o, (size_t)HSTRIDE * 2);
    }
}
/* avant de lire l'image agrandie (affichage sans interpolation) : la refaire si elle est périmée */
void gpu_hv_refresh(void) {
    if (!hv_stale || !gpu_hvram) return;
    hv_stale = 0; gpu_interp_display = 0;
    run_job(hv_rebuild_part);
    fx_clear_rect(gpu_hvram, gpu_scale, 0, 0, 1024, 512);
    gpu_flush();
}
typedef struct { u32 id, gen; int fx, fy; float z; } PosE;
#define PM_SIZE (1 << 15)
typedef struct {
    Prim *p; int n, cap;
    int ok;                           /* 0 : transferts dans la zone de dessin pendant l'image, pas d'interpolation */
    int dx, dy;                       /* coin de l'image affichée */
    u32 shown;                        /* VBlank où elle est devenue visible */
    PosE *pm; u32 gen;                /* position de chaque sommet identifié */
    u16 *vr;                          /* mémoire vidéo d'origine à l'apparition de l'image (fond et textures) */
} Rec;
static Rec recs[3];
static int r_cur, r_last = -1, r_prev = -1;
u16 *gpu_ivram; static int iv_scale;
static Prim *ilist; static int icap, ilist_n;
static int rr_mode; static u32 rr_tag, rr_n; static double ir_back;   /* aperçu du menu (gpu_rerender) ; glissement du dernier rendu */
static int rr_apply(Prim *q);

static void rec_add(const Prim *p) {
    Rec *r = &recs[r_cur];
    if (r->n == r->cap) {
        int nc = r->cap ? r->cap * 2 : 8192; Prim *np = realloc(r->p, sizeof *np * nc);
        if (!np) { r->ok = 0; return; }
        r->p = np; r->cap = nc;
    }
    r->p[r->n++] = *p;
}

static PosE *pm_find(Rec *r, u32 id) {
    if (!r->pm) return 0;
    for (u32 h = (id * 2654435761u) >> 17, j = 0; j < 64; j++, h = (h + 1) & (PM_SIZE - 1)) {
        PosE *e = &r->pm[h];
        if (e->gen != r->gen) return 0;
        if (e->id == id) return e;
    }
    return 0;
}
/* positions gardées relativement au coin de l'image (les deux images du double tampon sont à des endroits différents) */
static void pm_put(Rec *r, const Vtx *v) {
    for (u32 h = (v->id * 2654435761u) >> 17, j = 0; j < 64; j++, h = (h + 1) & (PM_SIZE - 1)) {
        PosE *e = &r->pm[h];
        if (e->gen != r->gen) { e->gen = r->gen; e->id = v->id; e->fx = v->fx - r->dx * FP; e->fy = v->fy - r->dy * FP; e->z = v->z; return; }
        if (e->id == v->id) return;
    }
}

/* nouvelle image visible (GP1(05) a changé) : l'image en cours d'enregistrement est complète */
static void rec_flip(int dx, int dy) {
    if (!REC_ON) return;
    Rec *r = &recs[r_cur];
    r->dx = dx; r->dy = dy; r->shown = P->frames;
    if (!r->pm) r->pm = calloc(PM_SIZE, sizeof *r->pm);
    /* l'image redessinée plus tard doit voir la mémoire vidéo de ce moment-là : le jeu peut charger d'autres textures
     * (ou une image entière, écran de chargement) avant le prochain affichage */
    if (!r->vr) r->vr = malloc(sizeof vram_buf);
    if (r->vr) memcpy(r->vr, vram_buf, sizeof vram_buf); else r->ok = 0;
    if (r->pm) {
        r->gen++;
        for (int i = 0; i < r->n; i++) if (r->p[i].kind == 0) for (int k = 0; k < 3; k++) if (r->p[i].v[k].id) pm_put(r, &r->p[i].v[k]);
    }
    /* L'image agrandie n'est dessinée que si l'affichage s'en sert : quand il redessine l'image enregistrée (mode fluide,
     * gpu_interp_display), la dessiner aussi doublait le travail (5 à 6 ms par VBlank en x4). Elle est alors marquée
     * périmée et le lot oublié ; si l'affichage y revient (interpolation impossible : transfert dans l'image affichée,
     * image sans primitives), gpu_hv_refresh la refait d'abord depuis la mémoire vidéo d'origine, agrandie telle quelle
     * (contenu exact du moment), puis les primitives en attente la raffinent. */
    if (gpu_interp_display && gpu_hvram) { hv_stale = 1; nbatch = 0; } else gpu_flush();
    r_prev = r_last; r_last = r_cur;
    for (int i = 0; i < 3; i++) if (i != r_last && i != r_prev) { r_cur = i; break; }
    recs[r_cur].n = 0; recs[r_cur].ok = 1;
}

/* transfert qui touche la zone de dessin : l'image en cours ne pourra pas être redessinée telle quelle */
static void rec_vram_write(int x, int y, int w, int h) {
    if (!REC_ON) return;
    if (x <= da_x2 && x + w - 1 >= da_x1 && y <= da_y2 && y + h - 1 >= da_y1) recs[r_cur].ok = 0;
    /* transfert dans l'image affichée (écran de chargement posé tel quel) : la dernière image enregistrée n'est plus
     * ce qu'on voit, l'affichage reprend la vraie image */
    if (r_last >= 0) {
        int dx, dy, dw, dh, d24; gpu_display_rect(&dx, &dy, &dw, &dh, &d24);
        if (dw > 0 && x <= dx + dw - 1 && x + w - 1 >= dx && y <= dy + dh - 1 && y + h - 1 >= dy) recs[r_last].ok = 0;
    }
}

/* 1 si les deux dernières images permettent l'interpolation (*shown = VBlank d'apparition de la dernière,
 * *dt = écart avec la précédente), 2 si seule la dernière peut être redessinée telle quelle, 0 sinon */
int gpu_interp_info(u32 *shown, u32 *dt) {
    if (!gpu_interp || r_last < 0) return 0;
    Rec *L = &recs[r_last];
    if (!L->ok || !L->n || !L->pm || !L->vr) return 0;
    *shown = L->shown; *dt = 1;
    if (r_prev < 0 || !recs[r_prev].pm) return 2;
    u32 d = L->shown - recs[r_prev].shown;
    if (d < 1 || d > 4) return 2;
    *dt = d;
    return 1;
}

static int tri_setup(Prim *p);

/* Glissement de chaque position d'écran : deux sommets au même endroit dans l'image (bords communs de deux morceaux
 * du décor, projetés séparément, donc d'identités différentes) doivent glisser de la même façon, sinon une fente
 * s'ouvre entre les deux et on voit le fond à travers. */
#define DM_SIZE (1 << 16)
typedef struct { int fx, fy; u32 gen; double d[3]; } DispE;
static DispE *dmap; static u32 dgen;
static DispE *dm_slot(int fx, int fy, int add) {
    u32 h = ((u32)fx * 2654435761u ^ (u32)fy * 2246822519u) >> 16;
    for (int j = 0; j < 64; j++, h = (h + 1) & (DM_SIZE - 1)) {
        DispE *e = &dmap[h];
        if (e->gen != dgen) { if (!add) return 0; e->gen = dgen; e->fx = fx; e->fy = fy; return e; }
        if (e->fx == fx && e->fy == fy) return add ? 0 : e;
    }
    return 0;
}

/* fond de l'image interpolée : l'image d'origine du moment (L->vr), agrandie telle quelle, par bandes de lignes */
static struct { const Rec *L; int w, h, S; } bg;
static void bg_part(int t, int N) {
    const Rec *L = bg.L; int S = bg.S, st = 1024 * S, W = bg.w * S, X0 = (L->dx * S) % st;
    for (int ny = t; ny < bg.h; ny += N) {
        const u16 *src = L->vr + (size_t)((L->dy + ny) & 511) * 1024;
        u16 *o = gpu_ivram + (size_t)(((L->dy + ny) * S) % (512 * S)) * st;
        int X = X0;
        for (int k = 0; k < bg.w; k++) { u16 c = src[(L->dx + k) & 1023]; for (int a = 0; a < S; a++) { o[X] = c; if (++X == st) X = 0; } }
        for (int j = 1; j < S; j++) {               /* les S - 1 lignes suivantes : copie de la première (avec repli) */
            u16 *d = gpu_ivram + (size_t)(((L->dy + ny) * S + j) % (512 * S)) * st;
            if (X0 + W <= st) memcpy(d + X0, o + X0, (size_t)W * 2);
            else { memcpy(d + X0, o + X0, (size_t)(st - X0) * 2); memcpy(d, o, (size_t)(X0 + W - st) * 2); }
        }
    }
}
/* redessine la dernière image à l'instant alpha (0 : image précédente, 1 : dernière) dans gpu_ivram ;
 * *dx, *dy : coin de l'image affichée */
int gpu_interp_render(double alpha, int *dx, int *dy) {
    if (r_last < 0) return 0;
    double pt0 = gpu_perf_on ? gp_now() : 0;
    Rec *L = &recs[r_last], *Pv = r_prev >= 0 ? &recs[r_prev] : 0;
    int S = gpu_scale;
    if (!gpu_ivram || iv_scale != S) {
        free(gpu_ivram); gpu_ivram = calloc((size_t)1024 * S * 512 * S, 2); iv_scale = S;
        if (!gpu_ivram) return 0;
        threads_start();
    }
    if (icap < L->n) { Prim *np = realloc(ilist, sizeof *np * L->n); if (!np) return 0; ilist = np; icap = L->n; }
    if (alpha < 0) alpha = 0; if (alpha > 1) alpha = 1;
    /* changement de plan : la plupart des sommets sautent loin, on ne fait pas glisser */
    int matched = 0, nfar = 0, n3d = 0, ox = L->dx * FP, oy = L->dy * FP;
    if (Pv) for (int i = 0; i < L->n; i++) if (L->p[i].kind == 0) for (int k = 0; k < 3; k++) {
        const Vtx *v = &L->p[i].v[k]; PosE *e;
        if (v->id) n3d++;
        if (v->id && (e = pm_find(Pv, v->id))) { matched++; if (abs(v->fx - ox - e->fx) > 48 * FP || abs(v->fy - oy - e->fy) > 48 * FP) nfar++; }
    }
    /* pas de glissement (image telle quelle) au changement de plan, et quand trop de sommets 3D ne sont pas retrouvés
     * (virage brusque de la caméra, décor qui change) : le fond se tordait */
    double back = (matched && nfar * 10 < matched * 4 && matched * 10 >= n3d * 9) ? 1 - alpha : 0;   /* part du chemin à remonter */
    ir_back = back;
    /* glissement de chaque position d'écran retrouvée dans l'image précédente (le premier sommet trouvé fait foi) */
    if (!dmap) dmap = calloc(DM_SIZE, sizeof *dmap);
    if (!dmap) back = 0;
    if (back > 0) {
        if (++dgen == 0) { memset(dmap, 0, sizeof *dmap * DM_SIZE); dgen = 1; }
        for (int i = 0; i < L->n; i++) if (L->p[i].kind == 0) for (int k = 0; k < 3; k++) {
            const Vtx *v = &L->p[i].v[k]; PosE *e = v->id ? pm_find(Pv, v->id) : 0;
            if (!e || abs(v->fx - ox - e->fx) >= 256 * FP || abs(v->fy - oy - e->fy) >= 256 * FP) continue;
            DispE *m = dm_slot(v->fx, v->fy, 1);
            if (m) { m->d[0] = v->fx - ox - e->fx; m->d[1] = v->fy - oy - e->fy; m->d[2] = (v->z > 0 && e->z > 0) ? v->z - e->z : 0; }
        }
    }
    /* Champ de glissement lisse (grille GF x GF sur l'image) pour les sommets 3D pas retrouvés dans l'image précédente :
     * le jeu redécoupe le sol près de la caméra, et ces nouveaux sommets tombent au milieu d'arêtes de triangles voisins ;
     * glisser comme le champ (et non comme la moyenne de leur triangle) évite les fentes entre triangles. */
    enum { GF = 24 };
    static double gd[GF][GF][3]; static int gn[GF][GF];
    int fw, fh; { int a1, a2, a3; gpu_display_rect(&a1, &a2, &fw, &fh, &a3); if (fw <= 0) fw = 320; if (fh <= 0 || fh > 512) fh = 240; }
    int gok = 0;
    if (back > 0) {
        memset(gd, 0, sizeof gd); memset(gn, 0, sizeof gn);
        for (int i = 0; i < L->n; i++) if (L->p[i].kind == 0) for (int k = 0; k < 3; k++) {
            const Vtx *v = &L->p[i].v[k]; if (!v->id) continue;
            DispE *m = dm_slot(v->fx, v->fy, 0); if (!m) continue;
            int cx = (int)((double)(v->fx - ox) / FP * GF / fw), cy = (int)((double)(v->fy - oy) / FP * GF / fh);
            if (cx < 0 || cy < 0 || cx >= GF || cy >= GF) continue;
            gd[cy][cx][0] += m->d[0]; gd[cy][cx][1] += m->d[1]; gd[cy][cx][2] += m->d[2]; gn[cy][cx]++; gok = 1;
        }
        if (gok) {
            for (int y = 0; y < GF; y++) for (int x = 0; x < GF; x++) if (gn[y][x]) { for (int c = 0; c < 3; c++) gd[y][x][c] /= gn[y][x]; gn[y][x] = 1; }
            for (int pass = 0; pass < 2 * GF; pass++) {                /* cases vides : moyenne des voisines remplies */
                int left = 0;
                for (int y = 0; y < GF; y++) for (int x = 0; x < GF; x++) if (!gn[y][x]) {
                    double t[3] = { 0, 0, 0 }; int c = 0;
                    for (int j = -1; j <= 1; j++) for (int i2 = -1; i2 <= 1; i2++) {
                        int yy = y + j, xx = x + i2; if (yy < 0 || xx < 0 || yy >= GF || xx >= GF || gn[yy][xx] != 1) continue;
                        for (int k = 0; k < 3; k++) t[k] += gd[yy][xx][k]; c++;
                    }
                    if (c) { for (int k = 0; k < 3; k++) gd[y][x][k] = t[k] / c; gn[y][x] = 2; } else left = 1;
                }
                for (int y = 0; y < GF; y++) for (int x = 0; x < GF; x++) if (gn[y][x] == 2) gn[y][x] = 1;
                if (!left) break;
            }
        }
    }
    /* triangles sans sommet 3D reconnu (sol découpé tout près de la caméra par le processeur) : s'ils sont dessinés
     * avant le dernier triangle 3D, ils font partie du décor et suivent le champ ; après, c'est l'interface (fixe) */
    int last3d = -1;
    if (back > 0 && gok) for (int i = L->n - 1; i >= 0 && last3d < 0; i--)
        if (L->p[i].kind == 0 && (L->p[i].v[0].id || L->p[i].v[1].id || L->p[i].v[2].id)) last3d = i;
    int n = 0;
    for (int i = 0; i < L->n; i++) {
        Prim q = L->p[i];
        if (rr_mode && !rr_apply(&q)) continue;   /* aperçu du menu : réglage simulé sur la primitive */
        /* effacement de toute l'image : sauté quand on fait glisser, les trous laissés par le glissement (bords de
         * l'écran, sol tout près de la caméra) montrent alors l'image d'origine plutôt que la couleur d'effacement */
        if (q.kind == 2 && back > 0 && q.v[0].x <= L->dx && q.v[0].y <= L->dy && q.v[0].x + q.w >= L->dx + fw && q.v[0].y + q.h >= L->dy + fh) continue;
        if (q.kind == 0 && back > 0) {
            double d[3][3]; int ok[3], nok = 0; double sx = 0, sy = 0, sz = 0; int nz = 0;
            for (int k = 0; k < 3; k++) {
                const Vtx *v = &q.v[k]; DispE *m = dm_slot(v->fx, v->fy, 0);
                ok[k] = 0;
                if (m) {
                    d[k][0] = m->d[0]; d[k][1] = m->d[1]; d[k][2] = m->d[2];
                    ok[k] = 1; nok++; sx += d[k][0]; sy += d[k][1]; if (d[k][2] != 0) { sz += d[k][2]; nz++; }
                }
            }
            int nid = 0; for (int k = 0; k < 3; k++) if (q.v[k].id) nid++;
            int scene = i < last3d;
            if (nok || (gok && (nid || scene))) {
                for (int k = 0; k < 3; k++) {
                    if (!ok[k]) {   /* position pas retrouvée : champ lisse (sommet 3D) ou moyenne du triangle */
                        if (gok && (q.v[k].id || scene)) {
                            double gx = (double)(q.v[k].fx - ox) / FP * GF / fw - 0.5, gy = (double)(q.v[k].fy - oy) / FP * GF / fh - 0.5;
                            if (gx < 0) gx = 0; if (gy < 0) gy = 0; if (gx > GF - 1) gx = GF - 1; if (gy > GF - 1) gy = GF - 1;
                            int x0 = (int)gx, y0 = (int)gy, x1 = x0 + 1 < GF ? x0 + 1 : x0, y1 = y0 + 1 < GF ? y0 + 1 : y0;
                            double ax = gx - x0, ay = gy - y0;
                            for (int c = 0; c < 3; c++)
                                d[k][c] = (gd[y0][x0][c] * (1 - ax) + gd[y0][x1][c] * ax) * (1 - ay) + (gd[y1][x0][c] * (1 - ax) + gd[y1][x1][c] * ax) * ay;
                        } else if (nok) { d[k][0] = sx / nok; d[k][1] = sy / nok; d[k][2] = nz ? sz / nz : 0; }
                        else { d[k][0] = d[k][1] = d[k][2] = 0; }
                        DispE *m = dm_slot(q.v[k].fx, q.v[k].fy, 1); if (m) { m->d[0] = d[k][0]; m->d[1] = d[k][1]; m->d[2] = d[k][2]; }
                    }
                    Vtx *v = &q.v[k];
                    v->fx = (int)(v->fx - back * d[k][0] + 0.5); v->fy = (int)(v->fy - back * d[k][1] + 0.5);
                    if (v->z > 0) { float z = (float)(v->z - back * d[k][2]); v->z = z >= 1 ? z : v->z; }
                }
                if (!tri_setup(&q)) continue;
            }
        }
        ilist[n++] = q;
    }
    if (gpu_perf_on) { double t1 = gp_now(); gpu_perf[2] += t1 - pt0; pt0 = t1; }
    /* fond : l'image d'origine (taille réelle, agrandie) de ce moment-là, pour ce que les primitives ne recouvrent pas
     * (image posée directement en mémoire vidéo, écran de chargement) ; puis les primitives, textures de ce moment-là */
    {
        int x0, y0, w, h, is24; gpu_display_rect(&x0, &y0, &w, &h, &is24);
        if (h > 512) h = 512;
        bg.L = L; bg.w = w; bg.h = h; bg.S = S;
        run_job(bg_part);
    }
    if (gpu_perf_on) { gpu_perf[3] += gp_now() - pt0; gpu_perf[6] += n; }
    tex_src = L->vr;
    render_list(ilist, n, gpu_ivram);
    tex_src = vram_buf;
    ilist_n = n;
    *dx = L->dx; *dy = L->dy;
    return 1;
}

/* ---- recomposition 16:9 des écrans 2D (large.c) : la dernière image enregistrée telle quelle (pas de glissement), et
 * le rendu d'une liste de primitives (déjà déplacées par large.c) dans un tampon à part, avec la mémoire vidéo du
 * moment de l'image. L'image doit être entière (pas de transfert dans la zone de dessin pendant l'image). */
int gpu_last_rec(const Prim **p, int *n, const u16 **vr, int *dx, int *dy) {
    if (!gpu_interp || r_last < 0) return 0;
    Rec *L = &recs[r_last];
    if (!L->ok || !L->n || !L->vr) return 0;
    *p = L->p; *n = L->n; *vr = L->vr; *dx = L->dx; *dy = L->dy;
    return 1;
}
void gpu_render_into(Prim *list, int n, u16 *buf, const u16 *vr) {
    threads_start();
    tex_src = vr;
    render_list(list, n, buf);
    tex_src = vram_buf;
}
int gpu_tri_setup(Prim *p) { return tri_setup(p); }


/* ------------------------------------------------------------------ aperçu « sans / avec » du menu (apercu.c)
 * La dernière image enregistrée est redessinée (alpha = 1 : telle quelle ; 0,5 : à mi-chemin de la précédente, comme
 * les images fluides) dans gpu_ivram, à l'échelle S, avec les
 * réglages globaux du moment (gpu_hdtex, gpu_hd2d, ciel_on, fx_snow, fx_light) ; mode simule ce qui est figé dans les
 * primitives au moment où le jeu les envoie : sommets (RR_SNAP / RR_PRECISE), perspective (RR_NOPERSP / RR_PERSP),
 * neige (RR_NOSNOW / RR_SNOW : classement refait). */
static int rr_apply(Prim *q) {
    if (q->kind != 0) return 1;
    if (rr_mode & (RR_SNAP | RR_PRECISE)) {
        for (int k = 0; k < 3; k++) { Vtx *v = &q->v[k]; if (rr_mode & RR_SNAP) { v->fx = v->x * FP; v->fy = v->y * FP; } else { v->fx = v->pfx; v->fy = v->pfy; } }
        if (!tri_setup(q)) return 0;
    }
    if (rr_mode & RR_NOPERSP) q->persp = 0;
    if (rr_mode & RR_PERSP) q->persp = q->textured && q->v[0].z > 0 && q->v[1].z > 0 && q->v[2].z > 0;
    if (rr_mode & RR_NOSNOW) q->mat = 0;
    if ((rr_mode & RR_SNOW) && !q->mat) {
        const RState *s = &q->st;
        FxPoly f = { q->textured, q->raw, q->semi, q->gouraud, s->pg_x, s->pg_y, s->pg_depth, s->clut_x, s->clut_y, s->twmx | s->twmy };
        f.has3d = 1;
        for (int i = 0; i < 3; i++) { const Vtx *v = &q->v[i]; f.u[i] = v->u; f.v[i] = v->v; f.r[i] = v->r; f.g[i] = v->g; f.b[i] = v->b; if (!(v->z > 0 && v->fe.ok)) f.has3d = 0; }
        q->mat = fx_classify(&f);
        if (q->mat) fx_fix(&q->v[0].fe, &q->v[1].fe, &q->v[2].fe, rr_tag);
    }
    return 1;
}
int gpu_rerender(int S, int mode, int what, double alpha, int *dx, int *dy, int box[4]) {
    if (r_last < 0 || !recs[r_last].vr) return 0;
    if (S < 1) S = 1; if (S > 4) S = 4;
    int save_scale = gpu_scale; gpu_scale = S;
    rr_mode = mode; rr_tag = 0x40000000u + ++rr_n;
    int ok = gpu_interp_render(alpha, dx, dy);
    rr_mode = 0; gpu_scale = save_scale;
    if (!ok) return 0;
    /* boîte (pixels d'origine, relatifs au coin de l'image) des primitives touchées par le réglage what */
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    for (int i = 0; what && i < ilist_n; i++) {
        const Prim *p = &ilist[i];
        int arb = p->nrep && p->kind == 0 && p->v[0].z > 0 && !p->tissu;   /* image redessinée posée sur le décor 3D : un arbre (arbres.c) */
        int hit = what == RR_WHAT_HDTEX ? p->hd != 0 : what == RR_WHAT_HD2D ? (p->nrep && !arb && !p->tissu) : what == RR_WHAT_ARB ? arb : what == RR_WHAT_TISSU ? p->tissu : what == RR_WHAT_CIEL ? p->ciel
                : what == RR_WHAT_SNOW ? p->mat == 1 : what == RR_WHAT_3D ? (p->kind == 0 && p->v[0].z > 0) : 0;
        if (!hit) continue;
        int ax, ay, bx, by;
        if (p->kind == 0) { ax = p->minx; ay = p->miny; bx = p->maxx; by = p->maxy; } else { ax = p->v[0].x; ay = p->v[0].y; bx = ax + p->w; by = ay + p->h; }
        ax -= *dx; bx -= *dx; ay -= *dy; by -= *dy;
        if (what == RR_WHAT_HD2D) {               /* textes : le plus grand élément redessiné, pas la boîte de tous */
            if ((bx - ax) * (by - ay) > (x1 - x0) * (y1 - y0) || x1 < 0) { x0 = ax; y0 = ay; x1 = bx; y1 = by; }
            continue;
        }
        if (ax < x0) x0 = ax; if (ay < y0) y0 = ay; if (bx > x1) x1 = bx; if (by > y1) y1 = by;
    }
    if (box) { box[0] = x0; box[1] = y0; box[2] = x1; box[3] = y1; }
    return 1 | (x1 >= 0 ? 2 : 0) | (ir_back > 0 ? 4 : 0);
}

/* outil : liste des éléments 2D texturés de la dernière image (--dump-2d F:fichier) ; avec --dump-3d (gpu_d2on = 2),
 * les triangles du décor 3D aussi (kind 3 ; pour tools/arbres.py) */
typedef struct { int x, y, w, h, px, py, dp, cx, cy, u0, v0, u1, v1, kind, semi, raw, r, g, b; } D2;
#define D2_MAX 16384
static D2 d2[2][D2_MAX]; static int d2n[2], d2c; int gpu_d2on;
static void d2_add(const Prim *p) {
    if (d2n[d2c] >= D2_MAX) return;
    int d3 = p->kind == 0 && (p->v[0].z > 0 || p->v[1].z > 0 || p->v[2].z > 0);
    if (d3 && (gpu_d2on < 2 || !p->textured)) return;
    D2 *e = &d2[d2c][d2n[d2c]++]; const RState *s = &p->st;
    e->px = s->pg_x; e->py = s->pg_y; e->dp = s->pg_depth; e->cx = s->clut_x; e->cy = s->clut_y; e->kind = d3 ? 3 : p->kind; e->semi = p->semi; e->raw = p->raw;
    e->r = p->v[0].r; e->g = p->v[0].g; e->b = p->v[0].b;
    if (p->kind == 2) { e->px = -2; e->dp = 3; e->x = p->v[0].x; e->y = p->v[0].y; e->w = p->w; e->h = p->h; e->u0 = e->v0 = e->u1 = e->v1 = 0; e->r = p->col; return; }
    if (!p->textured) { e->px = -1; e->dp = 3; }   /* sans texture : notée aussi (inventaire des écrans), jamais reconnue par hd2d.py */
    if (p->kind == 1) { e->x = p->v[0].x; e->y = p->v[0].y; e->w = p->w; e->h = p->h; e->u0 = p->v[0].u; e->v0 = p->v[0].v; e->u1 = p->v[0].u + (p->flipx ? -1 : 1) * (p->w - 1); e->v1 = p->v[0].v + (p->flipy ? -1 : 1) * (p->h - 1); }
    else { e->x = p->minx; e->y = p->miny; e->w = p->maxx - p->minx; e->h = p->maxy - p->miny;
        e->u0 = e->u1 = p->v[0].u; e->v0 = e->v1 = p->v[0].v;
        for (int k = 1; k < 3; k++) { if (p->v[k].u < e->u0) e->u0 = p->v[k].u; if (p->v[k].u > e->u1) e->u1 = p->v[k].u; if (p->v[k].v < e->v0) e->v0 = p->v[k].v; if (p->v[k].v > e->v1) e->v1 = p->v[k].v; } }
}
void gpu_dump2d(const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    int L = d2c ^ 1; fwrite(&d2n[L], 4, 1, f); fwrite(d2[L], sizeof(D2), d2n[L], f); fwrite(vram_buf, 2, 1024 * 512, f); fclose(f);
}

/* dessine tout de suite à l'origine, met en attente pour la mémoire agrandie, et enregistre pour l'interpolation */
static void submit(Prim *p) {
    if (gpu_d2on) d2_add(p);
    draw_prim(vram_buf, 1024, 1, p, 0, 1);
    if (REC_ON) {
        rec_add(p);
        /* dessin direct dans l'image affichée (écran de chargement dessiné sans changer d'image) : la dernière image
         * enregistrée n'est plus ce qu'on voit, l'affichage reprend la vraie image */
        if (r_last >= 0 && recs[r_last].ok) {
            int dx, dy, dw, dh, d24; gpu_display_rect(&dx, &dy, &dw, &dh, &d24);
            if (dw > 0 && da_x1 <= dx + dw - 1 && da_x2 >= dx && da_y1 <= dy + dh - 1 && da_y2 >= dy) recs[r_last].ok = 0;
        }
    }
    if (!gpu_hvram) return;
    if (nbatch == batch_cap) {
        gpu_flush();
        if (!batch_cap) { batch_cap = 8192; batch = malloc(sizeof *batch * batch_cap); if (!batch) { batch_cap = 0; return; } }
    }
    batch[nbatch++] = *p;
}

static inline int clip_ok(int x, int y) { return x >= da_x1 && x <= da_x2 && y >= da_y1 && y <= da_y2; }

/* orientation, boîte et règle haut-gauche d'un triangle (sommets fx, fy) ; 0 si plat */
static int tri_setup(Prim *p) {
    Vtx *v0 = &p->v[0], *v1 = &p->v[1], *v2 = &p->v[2];
    s64 area = (s64)(v1->fx - v0->fx) * (v2->fy - v0->fy) - (s64)(v1->fy - v0->fy) * (v2->fx - v0->fx);
    if (area == 0) return 0;
    if (area < 0) { Vtx t = *v1; *v1 = *v2; *v2 = t; }
    int fx1 = v0->fx, fx2 = v0->fx, fy1 = v0->fy, fy2 = v0->fy;
    for (int i = 1; i < 3; i++) { const Vtx *q = &p->v[i]; if (q->fx < fx1) fx1 = q->fx; if (q->fx > fx2) fx2 = q->fx; if (q->fy < fy1) fy1 = q->fy; if (q->fy > fy2) fy2 = q->fy; }
    p->minx = fx1 >> 8; p->maxx = (fx2 + FP - 1) >> 8; p->miny = fy1 >> 8; p->maxy = (fy2 + FP - 1) >> 8;
    /* règle haut-gauche : les points sur les arêtes droites / basses sont exclus (pas de double tracé) */
    p->bias[0] = ((v2->fy < v1->fy) || (v2->fy == v1->fy && v2->fx > v1->fx)) ? 0 : -1;     /* arête v1->v2 */
    p->bias[1] = ((v0->fy < v2->fy) || (v0->fy == v2->fy && v0->fx > v2->fx)) ? 0 : -1;     /* arête v2->v0 */
    p->bias[2] = ((v1->fy < v0->fy) || (v1->fy == v0->fy && v1->fx > v0->fx)) ? 0 : -1;     /* arête v0->v1 */
    return 1;
}

static void tri(Vtx v0, Vtx v1, Vtx v2, int gouraud, int textured, int raw, int semi) {
    /* le matériel rejette les triangles trop grands (sur les coordonnées entières) */
    int ix1 = v0.x, ix2 = v0.x, iy1 = v0.y, iy2 = v0.y;
    const Vtx *vs[3] = { &v0, &v1, &v2 };
    for (int i = 1; i < 3; i++) { if (vs[i]->x < ix1) ix1 = vs[i]->x; if (vs[i]->x > ix2) ix2 = vs[i]->x; if (vs[i]->y < iy1) iy1 = vs[i]->y; if (vs[i]->y > iy2) iy2 = vs[i]->y; }
    if (ix2 - ix1 >= 1024 || iy2 - iy1 >= 512) return;
    Prim p; p.kind = 0;
    p.v[0] = v0; p.v[1] = v1; p.v[2] = v2;
    if (!tri_setup(&p)) return;
    p.gouraud = gouraud; p.textured = textured; p.raw = raw; p.semi = semi;
    p.dth = dither && (gouraud || (textured && !raw));
    p.persp = textured && gpu_perspective && v0.z > 0 && v1.z > 0 && v2.z > 0;
    rstate(&p.st);
    p.mat = 0;
    if (fx_snow && gpu_scale > 1) {                   /* effets : la neige est reconnue à ses texels et ses couleurs */
        FxPoly f = { textured, raw, semi, gouraud, pg_x, pg_y, pg_depth, clut_x, clut_y, (int)(tw_mask_x | tw_mask_y) };
        f.has3d = 1;
        for (int i = 0; i < 3; i++) { const Vtx *q = &p.v[i]; f.u[i] = q->u; f.v[i] = q->v; f.r[i] = q->r; f.g[i] = q->g; f.b[i] = q->b; if (!(q->z > 0 && q->fe.ok)) f.has3d = 0; }
        p.mat = fx_classify(&f);
        if (p.mat) fx_fix(&p.v[0].fe, &p.v[1].fe, &p.v[2].fe, gpu_flips);
    }
    submit(&p);
}

static inline int sx11(u32 v) { return ((s32)(v << 21)) >> 21; }
static void vtx_xy(Vtx *v, u32 w) { v->x = sx11(w) + off_x; v->y = sx11(w >> 16) + off_y; v->fx = v->pfx = v->x * FP; v->fy = v->pfy = v->y * FP; v->z = 0; v->id = 0; v->fe.ok = 0; }
/* sommet de polygone : position exacte, profondeur et identité s'il vient d'une projection du GTE */
static void vtx_poly(Vtx *v, u32 w) {
    vtx_xy(v, w);
    float x, y, z; u32 id;
    if ((gpu_subpixel || gpu_perspective || REC_ON) && gte_precise(w, &x, &y, &z, &id)) {
        v->pfx = (int)((x + off_x) * FP + (x + off_x >= 0 ? 0.5f : -0.5f));
        v->pfy = (int)((y + off_y) * FP + (y + off_y >= 0 ? 0.5f : -0.5f));
        if (gpu_subpixel || gpu_interp) { v->fx = v->pfx; v->fy = v->pfy; }
        v->z = z >= 1 ? z : 0;
        v->id = gpu_interp ? id : 0;
    }
}

/* Sommets du polygone : parmi les candidats de chaque pixel (plusieurs sommets projetés au même endroit), ceux dont la
 * profondeur s'accorde le mieux avec les autres sommets (écart en rapport de profondeurs) ; un polygone dont les
 * profondeurs restent incohérentes (rapport > 8) n'est pas corrigé en perspective. */
static void poly_pick(Vtx *v, const u32 *words, int n) {
    if (!(gpu_subpixel || gpu_perspective || REC_ON)) return;
    GteCand c[4][8]; int nc[4], best[4], any = 0;
    for (int i = 0; i < n; i++) { nc[i] = gte_precise_all(words[i], c[i]); best[i] = 0; if (nc[i] > 1) any = 1; }
    if (any) for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) if (nc[i] > 1) {
        double ref = 0; int m = 0;                     /* profondeur moyenne (log) des autres sommets */
        for (int j = 0; j < n; j++) if (j != i && nc[j] && c[j][best[j]].z >= 1) { ref += log(c[j][best[j]].z); m++; }
        if (!m) continue;
        ref /= m; double bd = 1e30;
        for (int k = 0; k < nc[i]; k++) { if (c[i][k].z < 1) continue; double d = fabs(log(c[i][k].z) - ref); if (d < bd) { bd = d; best[i] = k; } }
    }
    for (int i = 0; i < n; i++) {
        if (!nc[i]) continue;
        const GteCand *e = &c[i][best[i]];
        v[i].pfx = (int)((e->x + off_x) * FP + (e->x + off_x >= 0 ? 0.5f : -0.5f));
        v[i].pfy = (int)((e->y + off_y) * FP + (e->y + off_y >= 0 ? 0.5f : -0.5f));
        if (gpu_subpixel || gpu_interp) { v[i].fx = v[i].pfx; v[i].fy = v[i].pfy; }
        v[i].z = e->z >= 1 ? e->z : 0;
        v[i].id = gpu_interp ? e->id : 0;
        v[i].fe.vx = e->vx; v[i].fe.vy = e->vy; v[i].fe.vz = e->z; v[i].fe.m[0] = e->m[0]; v[i].fe.m[1] = e->m[1]; v[i].fe.m[2] = e->m[2]; v[i].fe.ok = 1;
    }
    float zmin = 0, zmax = 0;
    for (int i = 0; i < n; i++) { if (v[i].z <= 0) { zmin = 0; break; } if (!i || v[i].z < zmin) zmin = v[i].z; if (v[i].z > zmax) zmax = v[i].z; }
    /* rapport > 8, ou > 2,5 quand un sommet avait plusieurs candidats (choix douteux) : placage d'origine */
    if (zmin > 0 && (zmax > zmin * 8 || (any && zmax > zmin * 2.5f))) for (int i = 0; i < n; i++) v[i].z = 0;
}

static void poly(void) {
    u32 c0 = cmd[0];
    int gour = (c0 >> 28) & 1, quad = (c0 >> 27) & 1, tex = (c0 >> 26) & 1, semi = (c0 >> 25) & 1, raw = (c0 >> 24) & 1;
    int n = quad ? 4 : 3;
    Vtx v[4]; int k = 1; u32 words[4];
    u32 col = c0;
    for (int i = 0; i < n; i++) {
        if (i > 0 && gour) col = cmd[k++];
        v[i].r = col & 0xff; v[i].g = (col >> 8) & 0xff; v[i].b = (col >> 16) & 0xff;
        words[i] = cmd[k]; vtx_xy(&v[i], cmd[k++]);
        if (tex) {
            u32 t = cmd[k++]; v[i].u = t & 0xff; v[i].v = (t >> 8) & 0xff;
            if (i == 0) { clut_x = ((t >> 16) & 0x3f) * 16; clut_y = (t >> 22) & 0x1ff; }
            if (i == 1) { u32 pgw = t >> 16; texpage(pgw); tex_disable = (pgw >> 11) & 1; }
        } else v[i].u = v[i].v = 0;
    }
    if (tex) { pg_x = tex_x; pg_y = tex_y; pg_depth = tex_depth; }
    if (tex && raw) { for (int i = 0; i < n; i++) v[i].r = v[i].g = v[i].b = 128; }
    poly_pick(v, words, n);
    /* perspective : tout le quadrilatère ou rien (sinon la texture casse le long de la diagonale) */
    for (int i = 0; i < n; i++) if (v[i].z <= 0) { for (int j = 0; j < n; j++) v[j].z = 0; break; }
    tri(v[0], v[1], v[2], gour, tex, raw, semi);
    if (quad) tri(v[1], v[2], v[3], gour, tex, raw, semi);
}

/* ligne : chaque point devient un rectangle 1 x 1 (même chemin que les sprites, ordre de dessin gardé) */
static void line_seg(Vtx a, Vtx b, int gour, int semi) {
    int dx = b.x - a.x, dy = b.y - a.y;
    if (abs(dx) >= 1024 || abs(dy) >= 512) return;
    Prim p; memset(&p, 0, sizeof p);
    p.kind = 1; p.w = p.h = 1; p.raw = 1; p.semi = semi; p.dth = dither && gour;
    rstate(&p.st);
    int n = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    for (int i = 0; i <= n; i++) {
        int x = n ? a.x + dx * i / n : a.x, y = n ? a.y + dy * i / n : a.y;
        if (!clip_ok(x, y)) continue;
        int r = a.r, g = a.g, bl = a.b;
        if (gour && n) { r = a.r + (b.r - a.r) * i / n; g = a.g + (b.g - a.g) * i / n; bl = a.b + (b.b - a.b) * i / n; }
        p.v[0].x = x; p.v[0].y = y; p.v[0].r = r; p.v[0].g = g; p.v[0].b = bl;
        submit(&p);
    }
}

static void rect(void) {
    u32 c0 = cmd[0];
    int size = (c0 >> 27) & 3, tex = (c0 >> 26) & 1, semi = (c0 >> 25) & 1, raw = (c0 >> 24) & 1;
    Prim p; memset(&p, 0, sizeof p); p.kind = 1;
    int k = 1; vtx_xy(&p.v[0], cmd[k++]);
    p.v[0].u = p.v[0].v = 0;
    if (tex) { u32 t = cmd[k++]; p.v[0].u = t & 0xff; p.v[0].v = (t >> 8) & 0xff; clut_x = ((t >> 16) & 0x3f) * 16; clut_y = (t >> 22) & 0x1ff; pg_x = tex_x; pg_y = tex_y; pg_depth = tex_depth; }
    switch (size) { case 0: p.w = cmd[k] & 0x3ff; p.h = (cmd[k] >> 16) & 0x1ff; break; case 1: p.w = p.h = 1; break; case 2: p.w = p.h = 8; break; default: p.w = p.h = 16; break; }
    p.v[0].r = c0 & 0xff; p.v[0].g = (c0 >> 8) & 0xff; p.v[0].b = (c0 >> 16) & 0xff;
    if (raw) p.v[0].r = p.v[0].g = p.v[0].b = 128;
    p.textured = tex; p.raw = raw || !tex; p.semi = semi; p.gouraud = 0; p.dth = 0;
    p.flipx = flip_x; p.flipy = flip_y;
    rstate(&p.st);
    submit(&p);
}

static void fill(void) {
    u32 c = cmd[0];
    Prim p; memset(&p, 0, sizeof p); p.kind = 2;
    p.col = (u16)(((c & 0xff) >> 3) | (((c >> 8) & 0xff) >> 3 << 5) | (((c >> 16) & 0xff) >> 3 << 10));
    p.v[0].x = cmd[1] & 0x3f0; p.v[0].y = (cmd[1] >> 16) & 0x1ff; p.w = ((cmd[2] & 0x3ff) + 15) & ~15; p.h = (cmd[2] >> 16) & 0x1ff;
    submit(&p);
}

static void copy_vram(void) {
    int sx = cmd[1] & 0x3ff, sy = (cmd[1] >> 16) & 0x1ff, dx = cmd[2] & 0x3ff, dy = (cmd[2] >> 16) & 0x1ff;
    int w = ((cmd[3] - 1) & 0x3ff) + 1, h = (((cmd[3] >> 16) - 1) & 0x1ff) + 1;
    rec_vram_write(dx, dy, w, h);
    if (gpu_hvram) { gpu_flush(); fx_clear_rect(gpu_hvram, gpu_scale, dx, dy, w, h); }
    static u16 *tmp; static size_t tmp_n;
    int S = gpu_scale;
    size_t need_n = (size_t)w * h * (gpu_hvram ? S * S : 1);
    if (need_n > tmp_n) { free(tmp); tmp = malloc(need_n * 2); tmp_n = tmp ? need_n : 0; if (!tmp) return; }
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) tmp[j * w + i] = VR(sx + i, sy + j);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        u16 *d = &VR(dx + i, dy + j);
        if (check_mask && (*d & 0x8000)) continue;
        *d = tmp[j * w + i] | (set_mask ? 0x8000 : 0);
    }
    if (gpu_hvram) {
        gpu_flush();
        int st = HSTRIDE, tw = w * S;
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
            const u16 *p = HP(sx + i, sy + j);
            for (int b = 0; b < S; b++) for (int a = 0; a < S; a++) tmp[(size_t)(j * S + b) * tw + i * S + a] = p[b * st + a];
        }
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
            u16 *p = HP(dx + i, dy + j);
            for (int b = 0; b < S; b++) for (int a = 0; a < S; a++) {
                u16 *d = p + b * st + a;
                if (check_mask && (*d & 0x8000)) continue;
                *d = tmp[(size_t)(j * S + b) * tw + i * S + a] | (set_mask ? 0x8000 : 0);
            }
        }
    }
}

static int cmd_len(u32 c) {
    u8 op = c >> 24;
    if (op >= 0x20 && op < 0x40) { int n = (op & 8) ? 4 : 3; int per = 1 + ((op & 4) ? 1 : 0) + ((op & 0x10) ? 1 : 0); return 1 + n * per - ((op & 0x10) ? 1 : 0); }
    if (op >= 0x40 && op < 0x60) { if (op & 8) return -1; return (op & 0x10) ? 4 : 3; }
    if (op >= 0x60 && op < 0x80) { int n = 2 + ((op & 4) ? 1 : 0) + (((op >> 3) & 3) == 0 ? 1 : 0); return n; }
    if (op >= 0x80 && op < 0xa0) return 4;
    if (op >= 0xa0 && op < 0xc0) return 3;
    if (op >= 0xc0 && op < 0xe0) return 3;
    if (op == 0x02) return 3;
    return 1;
}

static void exec(void) {
    u8 op = cmd[0] >> 24;
    if (op == 0x02) fill();
    else if (op == 0x1f) irq = 1;
    else if (op >= 0x20 && op < 0x40) poly();
    else if (op >= 0x40 && op < 0x60) { Vtx a, b; int gour = (op >> 4) & 1;
        a.r = cmd[0] & 0xff; a.g = (cmd[0] >> 8) & 0xff; a.b = (cmd[0] >> 16) & 0xff; vtx_xy(&a, cmd[1]);
        if (gour) { b.r = cmd[2] & 0xff; b.g = (cmd[2] >> 8) & 0xff; b.b = (cmd[2] >> 16) & 0xff; vtx_xy(&b, cmd[3]); } else { b = a; vtx_xy(&b, cmd[2]); }
        line_seg(a, b, gour, (op >> 1) & 1); }
    else if (op >= 0x60 && op < 0x80) rect();
    else if (op >= 0x80 && op < 0xa0) copy_vram();
    else if (op >= 0xa0 && op < 0xc0) {
        gpu_flush();
        load_x = cmd[1] & 0x3ff; load_y = (cmd[1] >> 16) & 0x1ff;
        load_w = ((cmd[2] - 1) & 0x3ff) + 1; load_h = (((cmd[2] >> 16) - 1) & 0x1ff) + 1; load_i = 0; load_active = 1;
        rec_vram_write(load_x, load_y, load_w, load_h);
        if (gpu_hvram) fx_clear_rect(gpu_hvram, gpu_scale, load_x, load_y, load_w, load_h);
    }
    else if (op >= 0xc0 && op < 0xe0) {
        store_x = cmd[1] & 0x3ff; store_y = (cmd[1] >> 16) & 0x1ff;
        store_w = ((cmd[2] - 1) & 0x3ff) + 1; store_h = (((cmd[2] >> 16) - 1) & 0x1ff) + 1; store_i = 0; store_active = 1;
    }
    else switch (op) {
    case 0xe1: texpage(cmd[0]); dither = (cmd[0] >> 9) & 1; draw_display = (cmd[0] >> 10) & 1; tex_disable = (cmd[0] >> 11) & 1; flip_x = (cmd[0] >> 12) & 1; flip_y = (cmd[0] >> 13) & 1; break;
    case 0xe2: tw_mask_x = cmd[0] & 31; tw_mask_y = (cmd[0] >> 5) & 31; tw_off_x = (cmd[0] >> 10) & 31; tw_off_y = (cmd[0] >> 15) & 31; break;
    case 0xe3: da_x1 = cmd[0] & 0x3ff; da_y1 = (cmd[0] >> 10) & 0x3ff; break;
    case 0xe4: da_x2 = cmd[0] & 0x3ff; da_y2 = (cmd[0] >> 10) & 0x3ff; break;
    case 0xe5: off_x = sx11(cmd[0]); off_y = sx11(cmd[0] >> 11); break;
    case 0xe6: set_mask = cmd[0] & 1; check_mask = (cmd[0] >> 1) & 1; break;
    default: break;
    }
}

void gpu_gp0(u32 v) {
    if (load_active) {
        for (int h = 0; h < 2; h++) {
            int x = load_x + load_i % load_w, y = load_y + load_i / load_w;
            u16 *d = &VR(x, y), c = (u16)(v >> (h * 16)) | (set_mask ? 0x8000 : 0);
            if (!(check_mask && (*d & 0x8000))) *d = c;
            if (gpu_hvram) {
                int S = gpu_scale, st = HSTRIDE; u16 *p = HP(x, y);
                for (int b = 0; b < S; b++, p += st) for (int a = 0; a < S; a++) if (!(check_mask && (p[a] & 0x8000))) p[a] = c;
            }
            if (++load_i >= load_w * load_h) { load_active = 0; break; }
        }
        return;
    }
    if (poly_line) {
        if ((v & 0xf000f000) == 0x50005000 && ncmd >= 3) { poly_line = 0; ncmd = 0; return; }
        cmd[ncmd++] = v;
        int gour = (cmd[0] >> 28) & 1;
        int per = gour ? 2 : 1;
        if (ncmd >= 1 + 2 * per - (gour ? 1 : 0) && ((ncmd - 1 + (gour ? 1 : 0)) % per) == 0) {
            /* segment entre les deux derniers sommets */
            Vtx a, b; int semi = (cmd[0] >> 25) & 1;
            if (gour) {
                u32 ca = ncmd >= 5 ? cmd[ncmd - 4] : cmd[0], pa = cmd[ncmd - 3], cb = cmd[ncmd - 2], pb = cmd[ncmd - 1];
                a.r = ca & 0xff; a.g = (ca >> 8) & 0xff; a.b = (ca >> 16) & 0xff; vtx_xy(&a, pa);
                b.r = cb & 0xff; b.g = (cb >> 8) & 0xff; b.b = (cb >> 16) & 0xff; vtx_xy(&b, pb);
            } else {
                a.r = b.r = cmd[0] & 0xff; a.g = b.g = (cmd[0] >> 8) & 0xff; a.b = b.b = (cmd[0] >> 16) & 0xff;
                vtx_xy(&a, cmd[ncmd - 2]); vtx_xy(&b, cmd[ncmd - 1]);
            }
            line_seg(a, b, gour, semi);
            if (ncmd >= 14) { /* garde seulement le dernier sommet */
                if (gour) { cmd[1] = cmd[ncmd - 2]; cmd[2] = cmd[ncmd - 1]; cmd[0] = (cmd[0] & 0xff000000) | (cmd[1] & 0xffffff); ncmd = 3; cmd[1] = cmd[2]; ncmd = 2; }
                else { cmd[1] = cmd[ncmd - 1]; ncmd = 2; }
            }
        }
        return;
    }
    if (ncmd == 0) {
        need = cmd_len(v);
        if (need < 0) { poly_line = 1; cmd[0] = v; ncmd = 1; return; }
    }
    cmd[ncmd++] = v;
    if (ncmd >= need) { exec(); ncmd = 0; }
}

void gpu_gp1(u32 v) {
    switch (v >> 24) {
    case 0x00: {                  /* remise à zéro de l'état : la mémoire vidéo reste */
        u16 *hv = gpu_hvram; gpu_hvram = NULL;
        static u16 save[1024 * 512]; memcpy(save, vram_buf, sizeof save); gpu_reset(); memcpy(vram_buf, save, sizeof save);
        gpu_hvram = hv; break; }
    case 0x01: ncmd = 0; poly_line = 0; load_active = 0; break;
    case 0x02: irq = 0; break;
    case 0x03: disp_off = v & 1; break;
    case 0x04: dma_dir = v & 3; break;
    case 0x05: if ((v & 0x7fffe) != (u32)(disp_x | disp_y << 10)) { gpu_flips++; if (gpu_d2on) { d2c ^= 1; d2n[d2c] = 0; } rec_flip(v & 0x3fe, (v >> 10) & 0x1ff); } disp_x = v & 0x3fe; disp_y = (v >> 10) & 0x1ff; break;
    case 0x06: h1 = v & 0xfff; h2 = (v >> 12) & 0xfff; break;
    case 0x07: v1 = v & 0x3ff; v2 = (v >> 10) & 0x3ff; break;
    case 0x08: disp_mode = v & 0x7f; break;
    case 0x10: switch (v & 7) {
        case 2: read_latch = tw_mask_x | (tw_mask_y << 5) | (tw_off_x << 10) | (tw_off_y << 15); break;
        case 3: read_latch = (u32)da_x1 | ((u32)da_y1 << 10); break;
        case 4: read_latch = (u32)da_x2 | ((u32)da_y2 << 10); break;
        case 5: read_latch = ((u32)off_x & 0x7ff) | (((u32)off_y & 0x7ff) << 11); break;
        case 7: read_latch = 2; break;
        } break;
    }
}

u32 gpu_read(void) {
    if (store_active) {
        u32 r = 0;
        for (int h = 0; h < 2; h++) {
            int x = store_x + store_i % store_w, y = store_y + store_i / store_w;
            r |= (u32)VR(x, y) << (h * 16);
            if (++store_i >= store_w * store_h) { store_active = 0; break; }
        }
        read_latch = r;
    }
    return read_latch;
}

void gpu_dma(u32 madr, u32 bcr, u32 chcr) {
    int mode = (chcr >> 9) & 3;
    if (mode == 2) {
        u32 a = madr & 0x1ffffc; int guard = 0;
        for (;;) {
            u32 hdr = *(u32 *)(P->ram + a);
            u32 n = hdr >> 24;
            for (u32 i = 1; i <= n; i++) gpu_gp0(*(u32 *)(P->ram + ((a + i * 4) & 0x1ffffc)));
            if ((hdr & 0x800000) || ++guard > 200000) break;
            a = hdr & 0x1ffffc;
        }
        return;
    }
    u32 n = (bcr & 0xffff) * ((bcr >> 16) ? (bcr >> 16) : 1);
    if (mode == 0) n = (bcr & 0xffff) ? (bcr & 0xffff) : 0x10000;
    if (chcr & 1) for (u32 i = 0; i < n; i++) gpu_gp0(*(u32 *)(P->ram + ((madr + i * 4) & 0x1ffffc)));
    else for (u32 i = 0; i < n; i++) dma_w32(madr + i * 4, gpu_read());
}

void gpu_draw_offset(int *x, int *y) { *x = off_x; *y = off_y; }   /* décalage du dessin (vitesse.c) */
void gpu_display_rect(int *x, int *y, int *w, int *h, int *is24) {
    static const int hres[4] = { 256, 320, 512, 640 };
    *w = (disp_mode & 0x40) ? 368 : hres[disp_mode & 3];
    int lines = v2 - v1; if (lines <= 0 || lines > 300) lines = 256;
    if (disp_mode & 0x20) lines *= 2;
    *h = lines; *x = disp_x; *y = disp_y; *is24 = (disp_mode >> 4) & 1;
    if (disp_off) *w = 0;
}

void gpu_vblank(void) {}

/* sauvegarde rapide (etat.c) : mémoire vidéo d'origine et registres du GPU. Au chargement, la copie agrandie est refaite
 * à partir de la mémoire vidéo (comme un changement de résolution) et les images enregistrées pour l'interpolation sont
 * oubliées (affichage seulement : le jeu redessine tout à l'image suivante). */
void gpu_state(StIo io, int load) {
    gpu_flush();
    io(vram_buf, sizeof vram_buf); io(&stat_, sizeof stat_);
    int *iv[] = { &tex_x, &tex_y, &tex_depth, &semi_mode, &dither, &draw_display, &tex_disable, &flip_x, &flip_y, &da_x1, &da_y1,
                  &da_x2, &da_y2, &off_x, &off_y, &set_mask, &check_mask, &disp_x, &disp_y, &h1, &h2, &v1, &v2, &disp_mode,
                  &disp_off, &dma_dir, &irq, &ncmd, &need, &poly_line, &load_active, &load_x, &load_y, &load_w, &load_h, &load_i,
                  &store_active, &store_x, &store_y, &store_w, &store_h, &store_i, &pg_x, &pg_y, &pg_depth, &clut_x, &clut_y };
    for (size_t i = 0; i < sizeof iv / sizeof *iv; i++) io(iv[i], sizeof(int));
    io(&tw_mask_x, 4); io(&tw_mask_y, 4); io(&tw_off_x, 4); io(&tw_off_y, 4); io(cmd, sizeof cmd); io(&read_latch, 4);
    if (!load) return;
    if (ncmd < 0 || ncmd > 16) ncmd = need = 0;
    tex_src = vram_buf;
    if (gpu_hvram) { int s = gpu_scale; gpu_scale = 0; gpu_set_scale(s); }
    r_last = r_prev = -1; for (int i = 0; i < 3; i++) recs[i].n = 0;
}
