/* Matières des costumes (réglage « Matières des costumes », x2 à x4).
 *
 * Les vêtements des riders sont des aplats dans les textures du jeu : le pull rose de Yaggi, les pantalons, les
 * vestes. Ici, la texture d'un rider est reconnue à l'empreinte de ses texels (indices de palette, lus dans la mémoire
 * vidéo au moment du dessin : tout vient du disque du joueur, rien n'est stocké), et une image F fois plus fine est
 * calculée : les texels d'origine agrandis proprement (regroupement par couleurs proches : pas de bavure entre le pull
 * et la peau, bords nets, dégradés lisses) puis un détail procédural selon la matière de chaque zone de la texture
 * (tableau d'entiers ci-dessous : rectangles en texels, établis en regardant chaque rider). Le détail suit les
 * coordonnées de texture (pas l'écran) : il ne nage pas quand le personnage bouge, et l'ombrage Gouraud du jeu
 * s'applique par-dessus comme d'habitude. Les tenues recolorées du Remix ont les mêmes texels avec une autre palette :
 * l'empreinte ignore la palette, elles sont reconnues aussi. Une image est refaite quand texels ou palette changent. */
#include "costumes.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
int costumes_on;

/* ---- matières */
enum { M_NONE, M_MAILLE, M_JERSEY, M_TOILE, M_DENIM, M_NYLON, M_LAINE, M_CUIR, M_FIN };
typedef struct { short u0, v0, u1, v1, mat; } Zone;              /* zone de la texture (texels de la page, bords inclus) ; mat < 0 : fin */
typedef struct { u32 sum; short depth, u0, v0, w, h, z0; } Recette;   /* empreinte FNV-1 des mots du rectangle, premier indice dans ZONES */
#define FIN { 0, 0, 0, 0, -1 }

/* Zones (en texels de la page, bords inclus) par moitié de texture ; chaque rider jouable : 3 vestes (haut, lignes
 * 0..143, empreinte indépendante du pantalon) et 3 pantalons x 3 vestes (bas, 144..255 : le bas de la veste y figure).
 * Les quatre riders ont la même disposition : colonne de 128 texels, palette du haut, palette du bas ; les recolorations
 * du Remix gardent les mêmes indices donc les mêmes empreintes. Les rectangles ont été relevés texture par texture
 * (corps, manches, bonnet, gants, chaussures, bas de veste, pantalon) ; peau, visage, cheveux, lunettes et sangles
 * de fixation (0,144)-(95,159) restent tels quels. Boss et Snowman (Remix) : une palette pour toute la colonne.
 * Tableau produit par un petit script à partir des empreintes relevées ; rien que des entiers. */
static const Zone ZONES[] = {
    /* 0 : yaggi, veste 0 (maille) */
    { 0, 0, 95, 47, M_MAILLE }, { 64, 48, 127, 63, M_MAILLE }, { 32, 80, 63, 111, M_LAINE }, { 0, 112, 31, 143, M_LAINE }, { 32, 112, 63, 143, M_CUIR }, { 64, 112, 95, 143, M_CUIR }, FIN,
    /* 7 : yaggi, veste 1 (nylon) */
    { 0, 0, 95, 47, M_NYLON }, { 64, 48, 127, 111, M_NYLON }, { 32, 80, 63, 111, M_LAINE }, { 0, 112, 31, 143, M_LAINE }, { 32, 112, 63, 143, M_CUIR }, { 64, 112, 95, 143, M_CUIR }, FIN,
    /* 14 : yaggi, veste 2 (nylon) */
    { 0, 0, 95, 47, M_NYLON }, { 64, 48, 127, 111, M_NYLON }, { 32, 80, 63, 111, M_LAINE }, { 0, 112, 31, 143, M_LAINE }, { 32, 112, 63, 143, M_CUIR }, { 64, 112, 95, 143, M_CUIR }, FIN,
    /* 21 : yaggi, pantalon 0 (toile) avec veste 0 */
    { 0, 160, 95, 167, M_MAILLE }, { 0, 168, 127, 255, M_TOILE }, FIN,
    /* 24 : yaggi, pantalon 1 (toile) avec veste 0 */
    { 0, 160, 95, 167, M_MAILLE }, { 0, 168, 127, 255, M_TOILE }, FIN,
    /* 27 : yaggi, pantalon 2 (nylon) avec veste 0 */
    { 0, 160, 95, 167, M_MAILLE }, { 0, 168, 127, 255, M_NYLON }, FIN,
    /* 30 : yaggi, pantalon 0 (toile) avec veste 1 */
    { 0, 160, 95, 167, M_NYLON }, { 0, 168, 127, 255, M_TOILE }, FIN,
    /* 33 : yaggi, pantalon 1 (toile) avec veste 1 */
    { 0, 160, 95, 167, M_NYLON }, { 0, 168, 127, 255, M_TOILE }, FIN,
    /* 36 : yaggi, pantalon 2 (nylon) avec veste 1 */
    { 0, 160, 95, 167, M_NYLON }, { 0, 168, 127, 255, M_NYLON }, FIN,
    /* 39 : yaggi, pantalon 0 (toile) avec veste 2 */
    { 0, 160, 95, 167, M_NYLON }, { 0, 168, 127, 255, M_TOILE }, FIN,
    /* 42 : yaggi, pantalon 1 (toile) avec veste 2 */
    { 0, 160, 95, 167, M_NYLON }, { 0, 168, 127, 255, M_TOILE }, FIN,
    /* 45 : yaggi, pantalon 2 (nylon) avec veste 2 */
    { 0, 160, 95, 167, M_NYLON }, { 0, 168, 127, 255, M_NYLON }, FIN,

    /* 48 : jin, veste 0 (nylon) */
    { 0, 0, 95, 47, M_NYLON }, { 64, 48, 127, 111, M_NYLON }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 52 : jin, veste 1 (maille) */
    { 0, 0, 95, 47, M_MAILLE }, { 64, 48, 127, 111, M_NYLON }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 56 : jin, veste 2 (toile) */
    { 0, 0, 95, 47, M_TOILE }, { 64, 48, 127, 111, M_TOILE }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 60 : jin, pantalon 0 (toile) avec veste 0 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 63 : jin, pantalon 1 (toile) avec veste 0 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 66 : jin, pantalon 2 (toile) avec veste 0 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 69 : jin, pantalon 0 (toile) avec veste 1 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 72 : jin, pantalon 1 (toile) avec veste 1 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 75 : jin, pantalon 2 (toile) avec veste 1 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 78 : jin, pantalon 0 (toile) avec veste 2 */
    { 0, 160, 95, 191, M_TOILE }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 81 : jin, pantalon 1 (toile) avec veste 2 */
    { 0, 160, 95, 191, M_TOILE }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 84 : jin, pantalon 2 (toile) avec veste 2 */
    { 0, 160, 95, 191, M_TOILE }, { 96, 192, 127, 255, M_TOILE }, FIN,

    /* 87 : cindy, veste 0 (jersey) */
    { 0, 0, 95, 47, M_JERSEY }, { 64, 48, 127, 103, M_JERSEY }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 91 : cindy, veste 1 (nylon) */
    { 0, 0, 95, 47, M_NYLON }, { 64, 48, 127, 103, M_NYLON }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 95 : cindy, veste 2 (maille) */
    { 0, 0, 15, 47, M_MAILLE }, { 16, 0, 47, 47, M_JERSEY }, { 48, 0, 95, 47, M_MAILLE }, { 64, 48, 127, 103, M_MAILLE }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 101 : cindy, pantalon 0 (toile) avec veste 0 */
    { 0, 160, 95, 255, M_TOILE }, { 96, 192, 127, 239, M_TOILE }, FIN,
    /* 104 : cindy, pantalon 1 (nylon) avec veste 0 */
    { 0, 160, 95, 255, M_NYLON }, { 96, 192, 127, 239, M_NYLON }, FIN,
    /* 107 : cindy, pantalon 2 (denim) avec veste 0 */
    { 0, 160, 95, 255, M_DENIM }, { 96, 192, 127, 239, M_DENIM }, FIN,
    /* 110 : cindy, pantalon 1 (nylon) avec veste 1 */
    { 0, 160, 95, 255, M_NYLON }, { 96, 192, 127, 239, M_NYLON }, FIN,
    /* 113 : cindy, pantalon 1 (nylon) avec veste 2 */
    { 0, 160, 95, 255, M_NYLON }, { 96, 192, 127, 239, M_NYLON }, FIN,

    /* 116 : irin, veste 0 (maille) */
    { 0, 0, 95, 47, M_MAILLE }, { 64, 48, 127, 111, M_MAILLE }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 120 : irin, veste 1 (nylon) */
    { 0, 0, 95, 47, M_NYLON }, { 64, 48, 127, 111, M_NYLON }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 124 : irin, veste 2 (nylon) */
    { 0, 0, 15, 47, M_MAILLE }, { 16, 0, 47, 47, M_NYLON }, { 48, 0, 95, 47, M_MAILLE }, { 64, 48, 127, 111, M_NYLON }, { 32, 112, 63, 143, M_CUIR }, FIN,
    /* 130 : irin, pantalon 0 (toile) avec veste 0 */
    { 0, 160, 95, 191, M_MAILLE }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 133 : irin, pantalon 1 (nylon) avec veste 0 */
    { 0, 160, 95, 191, M_MAILLE }, { 96, 192, 127, 255, M_NYLON }, FIN,
    /* 136 : irin, pantalon 2 (toile) avec veste 0 */
    { 0, 160, 95, 191, M_MAILLE }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 139 : irin, pantalon 0 (toile) avec veste 1 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 142 : irin, pantalon 1 (nylon) avec veste 1 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_NYLON }, FIN,
    /* 145 : irin, pantalon 2 (toile) avec veste 1 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 148 : irin, pantalon 0 (toile) avec veste 2 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 151 : irin, pantalon 1 (nylon) avec veste 2 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_NYLON }, FIN,
    /* 154 : irin, pantalon 2 (toile) avec veste 2 */
    { 0, 160, 95, 191, M_NYLON }, { 96, 192, 127, 255, M_TOILE }, FIN,

    /* 157 : boss */
    { 32, 112, 63, 143, M_CUIR }, { 0, 160, 95, 191, M_TOILE }, { 96, 192, 127, 255, M_TOILE }, FIN,
    /* 161 : snowman */
    { 64, 0, 127, 63, M_TOILE }, { 0, 64, 63, 127, M_LAINE }, { 0, 160, 63, 191, M_MAILLE }, FIN,
};
static const Recette RECETTES[] = {
    { 0x37ff479b, 1, 0, 0, 128, 144, 0 },   /* yaggi veste 0 */
    { 0xf5ef69f0, 1, 0, 0, 128, 144, 7 },   /* yaggi veste 1 */
    { 0xc04681a7, 1, 0, 0, 128, 144, 14 },   /* yaggi veste 2 */
    { 0xdba23533, 1, 0, 144, 128, 112, 21 },   /* yaggi pantalon 0, veste 0 */
    { 0xa4895e67, 1, 0, 144, 128, 112, 24 },   /* yaggi pantalon 1, veste 0 */
    { 0x7d7bbbe1, 1, 0, 144, 128, 112, 27 },   /* yaggi pantalon 2, veste 0 */
    { 0x690427f7, 1, 0, 144, 128, 112, 30 },   /* yaggi pantalon 0, veste 1 */
    { 0x9ce0c437, 1, 0, 144, 128, 112, 33 },   /* yaggi pantalon 1, veste 1 */
    { 0xccbe34a5, 1, 0, 144, 128, 112, 36 },   /* yaggi pantalon 2, veste 1 */
    { 0x282e16eb, 1, 0, 144, 128, 112, 39 },   /* yaggi pantalon 0, veste 2 */
    { 0xf211266f, 1, 0, 144, 128, 112, 42 },   /* yaggi pantalon 1, veste 2 */
    { 0x2099b579, 1, 0, 144, 128, 112, 45 },   /* yaggi pantalon 2, veste 2 */
    { 0xb910b087, 1, 0, 0, 128, 144, 48 },   /* jin veste 0 */
    { 0x46d6c29d, 1, 0, 0, 128, 144, 52 },   /* jin veste 1 */
    { 0x2bd65901, 1, 0, 0, 128, 144, 56 },   /* jin veste 2 */
    { 0x002f69a5, 1, 0, 144, 128, 112, 60 },   /* jin pantalon 0, veste 0 */
    { 0x264338be, 1, 0, 144, 128, 112, 63 },   /* jin pantalon 1, veste 0 */
    { 0xace61ee5, 1, 0, 144, 128, 112, 66 },   /* jin pantalon 2, veste 0 */
    { 0xbd782335, 1, 0, 144, 128, 112, 69 },   /* jin pantalon 0, veste 1 */
    { 0xca5ce99a, 1, 0, 144, 128, 112, 72 },   /* jin pantalon 1, veste 1 */
    { 0x94b8f9e9, 1, 0, 144, 128, 112, 75 },   /* jin pantalon 2, veste 1 */
    { 0xc5c52e25, 1, 0, 144, 128, 112, 78 },   /* jin pantalon 0, veste 2 */
    { 0x5994be92, 1, 0, 144, 128, 112, 81 },   /* jin pantalon 1, veste 2 */
    { 0x75c35ffd, 1, 0, 144, 128, 112, 84 },   /* jin pantalon 2, veste 2 */
    { 0xda0a4127, 1, 0, 0, 128, 144, 87 },   /* cindy veste 0 */
    { 0x0c9a2758, 1, 0, 0, 128, 144, 91 },   /* cindy veste 1 */
    { 0x2efe713e, 1, 0, 0, 128, 144, 95 },   /* cindy veste 2 */
    { 0x01507f71, 1, 0, 144, 128, 112, 101 },   /* cindy pantalon 0, veste 0 */
    { 0x8688742a, 1, 0, 144, 128, 112, 104 },   /* cindy pantalon 1, veste 0 */
    { 0x605de441, 1, 0, 144, 128, 112, 107 },   /* cindy pantalon 2, veste 0 */
    { 0x96b29cda, 1, 0, 144, 128, 112, 110 },   /* cindy pantalon 1, veste 1 */
    { 0x4034b3f6, 1, 0, 144, 128, 112, 113 },   /* cindy pantalon 1, veste 2 */
    { 0x59215f86, 1, 0, 0, 128, 144, 116 },   /* irin veste 0 */
    { 0x9aa984a3, 1, 0, 0, 128, 144, 120 },   /* irin veste 1 */
    { 0xc651ac57, 1, 0, 0, 128, 144, 124 },   /* irin veste 2 */
    { 0x74ec6651, 1, 0, 144, 128, 112, 130 },   /* irin pantalon 0, veste 0 */
    { 0x6d2d3632, 1, 0, 144, 128, 112, 133 },   /* irin pantalon 1, veste 0 */
    { 0x8073b814, 1, 0, 144, 128, 112, 136 },   /* irin pantalon 2, veste 0 */
    { 0x49aeb639, 1, 0, 144, 128, 112, 139 },   /* irin pantalon 0, veste 1 */
    { 0xb7b5b932, 1, 0, 144, 128, 112, 142 },   /* irin pantalon 1, veste 1 */
    { 0x231198cc, 1, 0, 144, 128, 112, 145 },   /* irin pantalon 2, veste 1 */
    { 0xa0c2aa99, 1, 0, 144, 128, 112, 148 },   /* irin pantalon 0, veste 2 */
    { 0x833058de, 1, 0, 144, 128, 112, 151 },   /* irin pantalon 1, veste 2 */
    { 0x2af482dc, 1, 0, 144, 128, 112, 154 },   /* irin pantalon 2, veste 2 */
    { 0x2b23841d, 1, 0, 0, 128, 256, 157 },   /* boss */
    { 0x731906f4, 1, 0, 0, 128, 256, 161 },   /* snowman */
};
#define NREC ((int)(sizeof RECETTES / sizeof *RECETTES))

/* ---- cache par endroit de la mémoire vidéo (page, profondeur, palette) */
typedef struct { int pg_x, pg_y, depth, cx, cy; u32 used, chk; u64 raw; int rec; u16 *px; int F; } Entry;   /* used : dernier lot ; chk : dernière reconnaissance */
#define NE 256
static Entry ent[NE]; static int ne;
static u32 pass;
static const u16 *vr;
static Entry *bq[NE]; static int nbq;

#define TX(x, y) vr[((y) & 511) * 1024 + ((x) & 1023)]

static inline u16 texel(int px, int py, int dp, int cx, int cy, int u, int v) {
    switch (dp) {
    case 0: { u16 w = TX(px + (u >> 2), py + v); return TX(cx + ((w >> ((u & 3) * 4)) & 15), cy); }
    case 1: { u16 w = TX(px + (u >> 1), py + v); return TX(cx + ((w >> ((u & 1) * 8)) & 255), cy); }
    default: return TX(px + u, py + v);
    }
}
/* empreinte des mots du rectangle (sans la palette) */
static u32 fnv_rect(int px, int py, int dp, int u0, int v0, int w, int h) {
    int sh = dp == 0 ? 2 : dp == 1 ? 1 : 0;
    u32 f = 2166136261u;
    for (int v = v0; v < v0 + h; v++) for (int x = u0 >> sh; x <= (u0 + w - 1) >> sh; x++) f = (f ^ TX(px + x, py + v)) * 16777619u;
    return f;
}
/* empreinte des mots du rectangle et de la palette (change -> image à refaire) */
static u64 raw_rect(int px, int py, int dp, int cx, int cy, int u0, int v0, int w, int h) {
    int sh = dp == 0 ? 2 : dp == 1 ? 1 : 0;
    u64 f = 1469598103934665603ull;
    for (int v = v0; v < v0 + h; v++) for (int x = u0 >> sh; x <= (u0 + w - 1) >> sh; x++) f = (f ^ TX(px + x, py + v)) * 1099511628211ull;
    if (dp < 2) for (int i = 0; i < (dp ? 256 : 16); i++) f = (f ^ TX(cx + i, cy)) * 1099511628211ull;
    return f;
}

/* ---- outil : CB2_COSTUMES_TRACE=dossier : chaque texture 3D vue (page, palette, empreinte de la colonne u 0..127) est
 * écrite à la sortie dans dossier/pPX_PY_dD_cCX_CY_fEMPREINTE.bin (256 x 256 couleurs 15 bits puis 256 x 256 indices
 * sur 16 bits), avec la palette vue le plus souvent (le jeu charge palette et texels d'une tenue à des moments
 * différents), et dossier/liste.txt (clé, empreinte, boîte UV vue) */
static const char *trace_dir;
typedef struct { u32 h, n; u16 clut[256]; } TPal;
typedef struct { int px, py, dp, cx, cy, u0, v0, u1, v1, n; u32 fnv, seen; u16 *idx; TPal pal[6]; int npal; } TraceE;
static TraceE tr[512]; static int ntr;
static void trace_dump(void) {
    char p[600]; snprintf(p, sizeof p, "%s/liste.txt", trace_dir);
    FILE *f = fopen(p, "a"); if (!f) return;
    for (int i = 0; i < ntr; i++) {
        TraceE *e = &tr[i]; int best = 0;
        for (int k = 1; k < e->npal; k++) if (e->pal[k].n > e->pal[best].n) best = k;
        fprintf(f, "page %d,%d depth %d clut %d,%d fnv %08x uv %d..%d x %d..%d prims %d palettes %d\n", e->px, e->py, e->dp, e->cx, e->cy, e->fnv, e->u0, e->u1, e->v0, e->v1, e->n, e->npal);
        snprintf(p, sizeof p, "%s/p%d_%d_d%d_c%d_%d_f%08x.bin", trace_dir, e->px, e->py, e->dp, e->cx, e->cy, e->fnv);
        FILE *g = fopen(p, "wb");
        if (g && e->idx) {
            static u16 buf[256 * 256];
            for (int k = 0; k < 256 * 256; k++) buf[k] = e->pal[best].clut[e->idx[k] & 255];
            fwrite(buf, 2, 256 * 256, g); fwrite(e->idx, 2, 256 * 256, g);
        }
        if (g) fclose(g);
    }
    fclose(f);
}
static void trace_add(int px, int py, int dp, int cx, int cy, int u0, int v0, int u1, int v1) {
    static u32 lp; static int lpx, lpy, ldp; static u32 lf;   /* empreinte calculée une fois par lot et par page */
    if (lp != pass || lpx != px || lpy != py || ldp != dp) { lp = pass; lpx = px; lpy = py; ldp = dp; lf = fnv_rect(px, py, dp, 0, 0, 128, 256); }
    int i; for (i = 0; i < ntr; i++) if (tr[i].px == px && tr[i].py == py && tr[i].dp == dp && tr[i].cx == cx && tr[i].cy == cy && tr[i].fnv == lf) break;
    if (i == ntr) {
        if (ntr == 512) return;
        tr[ntr++] = (TraceE){ px, py, dp, cx, cy, u0, v0, u1, v1, 0, lf, 0, 0 };
        tr[i].idx = malloc(256 * 256 * 2);
        if (tr[i].idx) for (int v = 0; v < 256; v++) for (int u = 0; u < 256; u++) {
            u16 w = dp == 0 ? TX(px + (u >> 2), py + v) : dp == 1 ? TX(px + (u >> 1), py + v) : 0;
            tr[i].idx[v * 256 + u] = dp == 0 ? (w >> ((u & 3) * 4)) & 15 : dp == 1 ? (w >> ((u & 1) * 8)) & 255 : 0;
        }
    }
    TraceE *e = &tr[i]; e->n++;
    if (u0 < e->u0) e->u0 = u0; if (v0 < e->v0) e->v0 = v0; if (u1 > e->u1) e->u1 = u1; if (v1 > e->v1) e->v1 = v1;
    if (e->seen == pass) return;
    e->seen = pass;
    u32 pal = 2166136261u; for (int k = 0; k < (dp ? 256 : 16); k++) pal = (pal ^ TX(cx + k, cy)) * 16777619u;
    int k; for (k = 0; k < e->npal; k++) if (e->pal[k].h == pal) break;
    if (k == e->npal) { if (k == 6) return; e->npal++; e->pal[k].h = pal; e->pal[k].n = 0; for (int j = 0; j < 256; j++) e->pal[k].clut[j] = j < (dp ? 256 : 16) ? TX(cx + j, cy) : 0; }
    e->pal[k].n++;
}
void costumes_trace(const u16 *vram, int pg_x, int pg_y, int depth, int clut_x, int clut_y, int u0, int v0, int u1, int v1) {
    static int init; if (!init) { init = 1; trace_dir = getenv("CB2_COSTUMES_TRACE"); if (trace_dir) atexit(trace_dump); }
    if (!trace_dir || depth >= 2) return;
    vr = vram; trace_add(pg_x, pg_y, depth, clut_x, clut_y, u0, v0, u1, v1);
}

/* ---- image fine d'une recette */
#define NEAR 5
static inline int near_(u16 a, u16 b) {
    if (a == b) return 1;
    if (!a || !b) return 0;
    int dr = (a & 31) - (b & 31), dg = ((a >> 5) & 31) - ((b >> 5) & 31), db = ((a >> 10) & 31) - ((b >> 10) & 31);
    return abs(dr) <= NEAR && abs(dg) <= NEAR && abs(db) <= NEAR;
}

/* ---- bruits déterministes en coordonnées de texture */
static inline u32 hsh(int x, int y, int k) { u32 h = (u32)x * 374761393u + (u32)y * 668265263u + (u32)k * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
static inline float hf(int x, int y, int k) { return (hsh(x, y, k) & 0xffffff) / 16777216.0f; }
/* bruit de valeur lissé (0..1), période p en texels */
static float vnoise(float u, float v, float p, int k) {
    float x = u / p, y = v / p; int ix = (int)floorf(x), iy = (int)floorf(y); float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = hf(ix, iy, k), b = hf(ix + 1, iy, k), c = hf(ix, iy + 1, k), d = hf(ix + 1, iy + 1, k);
    float t = a + (b - a) * fx, w = c + (d - c) * fx; return t + (w - t) * fy;
}
#define TAU 6.2831853f
/* détail d'une matière au point (u, v) de la texture (texels, continu), (X, Y) point fin, L luminance du fond (0..1) :
 * *m facteur multiplicatif autour de 0 (relief, grain), *sp blanc ajouté (reflet) */
static void matiere(int mat, float u, float v, int X, int Y, float L, float *m, float *sp) {
    float d = 0, s = 0;
    switch (mat) {
    case M_MAILLE: {                  /* tricot : côtes ondulées (période 2 texels), rangs (1,5), relief léger, duvet */
        float ph = TAU * (u / 2.0f + 0.18f * sinf(TAU * v / 1.5f));
        d = 0.085f * cosf(ph) + 0.035f * cosf(2 * ph + 0.8f) + 0.05f * (vnoise(u, v, 0.9f, 1) - 0.5f) + 0.03f * (vnoise(u, v, 3.0f, 2) - 0.5f);
        break; }
    case M_JERSEY:                    /* maille fine (tee-shirt) */
        d = 0.045f * cosf(TAU * u / 1.2f) + 0.03f * cosf(TAU * v / 1.0f) + 0.04f * (vnoise(u, v, 0.6f, 1) - 0.5f); break;
    case M_TOILE:                     /* toile de coton : armure fine, irrégularités du tissu, grain */
        d = 0.05f * cosf(TAU * u / 1.5f) * cosf(TAU * v / 1.5f) + 0.06f * (vnoise(u, v, 2.5f, 3) - 0.5f) + 0.035f * (hf(X, Y, 4) - 0.5f); break;
    case M_DENIM:                     /* sergé diagonal, fils blancs */
        d = 0.06f * cosf(TAU * (u + v) / 1.6f) + 0.05f * (vnoise(u, v, 2.0f, 5) - 0.5f) + 0.03f * (hf(X, Y, 6) - 0.5f);
        if (hf(X, Y, 7) > 0.992f) s = 0.12f;
        break;
    case M_NYLON: {                   /* nylon : grain fin, grille ripstop très légère, reflet sur les clairs */
        d = 0.03f * (vnoise(u, v, 0.5f, 8) - 0.5f) + 0.02f * (hf(X, Y, 9) - 0.5f) + 0.10f * (L - 0.5f);
        float gu = u - 4.0f * floorf(u / 4.0f), gv = v - 4.0f * floorf(v / 4.0f);
        if (gu < 0.25f || gv < 0.25f) d -= 0.025f;
        s = 0.18f * fmaxf(0, L - 0.6f);
        break; }
    case M_LAINE:                     /* laine : duvet, poils courts (bruit étiré), grain */
        d = 0.09f * (vnoise(u, v, 0.8f, 10) - 0.5f) + 0.07f * (vnoise(u * 2.0f, v * 0.6f, 1.0f, 11) - 0.5f) + 0.04f * (hf(X, Y, 12) - 0.5f); break;
    case M_CUIR:                      /* cuir, plastique : lisse, léger grain, reflet */
        d = 0.04f * (vnoise(u, v, 1.6f, 13) - 0.5f) + 0.02f * (hf(X, Y, 14) - 0.5f) + 0.12f * (L - 0.5f);
        s = 0.2f * fmaxf(0, L - 0.55f);
        break;
    }
    *m = d; *sp = s;
}

static void build(Entry *e) {
    const Recette *r = &RECETTES[e->rec]; int F = e->F, W = r->w * F, H = r->h * F;
    u16 *src = malloc((size_t)(r->w + 2) * (r->h + 2) * 2); if (!src) return;
    for (int v = 0; v < r->h + 2; v++) for (int u = 0; u < r->w + 2; u++) {
        int uu = r->u0 + u - 1, vv = r->v0 + v - 1;
        uu = uu < 0 ? 0 : uu > 255 ? 255 : uu; vv = vv < 0 ? 0 : vv > 255 ? 255 : vv;
        src[v * (r->w + 2) + u] = texel(e->pg_x, e->pg_y, e->depth, e->cx, e->cy, uu, vv);
    }
    float g[8][3], o[8];
    for (int a = 0; a < F; a++) { o[a] = (a + 0.5f) / F - 0.5f; for (int d = -1; d <= 1; d++) g[a][d + 1] = expf(-(d - o[a]) * (d - o[a]) / 0.72f); }
    for (int ty = 0; ty < r->h; ty++) for (int tx = 0; tx < r->w; tx++) {
        u16 c[9]; int cl[9], rep[9], nc = 0;
        for (int k = 0; k < 9; k++) {
            c[k] = src[(ty + k / 3) * (r->w + 2) + tx + k % 3];
            int q = 0; while (q < nc && !near_(c[k], c[rep[q]])) q++;
            if (q == nc) rep[nc++] = k;
            cl[k] = q;
        }
        u16 *out = e->px + (size_t)ty * F * W + tx * F;
        if (nc == 1 && !c[4]) { for (int b = 0; b < F; b++) memset(out + b * W, 0, F * 2); continue; }
        for (int b = 0; b < F; b++) for (int a = 0; a < F; a++) {
            float tot[9] = { 0 };
            for (int k = 0; k < 9; k++) tot[cl[k]] += g[b][k / 3] * g[a][k % 3];
            int win = cl[4]; for (int q = 0; q < nc; q++) if (tot[q] > tot[win] + 1e-6f) win = q;
            u16 res;
            if (!c[rep[win]]) res = 0;
            else {
                float ax = fabsf(o[a]), ay = fabsf(o[b]); int nx = o[a] < 0 ? 0 : 2, ny = o[b] < 0 ? 0 : 6;
                int kk[4] = { 4, 3 + nx, ny + 1, ny + nx }; float ww[4] = { (1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay };
                float sr = 0, sg = 0, sb = 0, sw = 0; int best = -1; float bw = -1;
                for (int i = 0; i < 4; i++) if (cl[kk[i]] == win) {
                    u16 t = c[kk[i]]; sr += ww[i] * (t & 31); sg += ww[i] * ((t >> 5) & 31); sb += ww[i] * ((t >> 10) & 31); sw += ww[i];
                    if (ww[i] > bw) { bw = ww[i]; best = kk[i]; }
                }
                if (sw < 1e-4f) {
                    for (int k = 0; k < 9; k++) if (cl[k] == win) { float w = g[b][k / 3] * g[a][k % 3]; if (w > bw) { bw = w; best = k; } }
                    res = c[best];
                } else {
                    int rr = (int)(sr / sw + 0.5f), gg = (int)(sg / sw + 0.5f), bb = (int)(sb / sw + 0.5f);
                    res = (u16)(rr | gg << 5 | bb << 10 | (c[best] & 0x8000));
                    if (!res) res = c[best];
                }
            }
            out[b * W + a] = res;
        }
    }
    free(src);
    /* ---- détail procédural selon la matière de chaque zone (coordonnées de texture : le motif ne nage pas) */
    unsigned char *mp = malloc((size_t)r->w * r->h); if (!mp) return;
    memset(mp, M_NONE, (size_t)r->w * r->h);
    for (const Zone *z = &ZONES[r->z0]; z->mat >= 0; z++)
        for (int v = z->v0; v <= z->v1; v++) for (int u = z->u0; u <= z->u1; u++) {
            int x = u - r->u0, y = v - r->v0;
            if (x >= 0 && y >= 0 && x < r->w && y < r->h) mp[y * r->w + x] = (unsigned char)z->mat;
        }
    for (int Y = 0; Y < H; Y++) for (int X = 0; X < W; X++) {
        int mat = mp[(Y / F) * r->w + X / F]; if (mat == M_NONE) continue;
        u16 *q = &e->px[(size_t)Y * W + X], c = *q; if (!c) continue;
        float fr = (c & 31) / 31.0f, fg = ((c >> 5) & 31) / 31.0f, fb = ((c >> 10) & 31) / 31.0f, L = 0.299f * fr + 0.587f * fg + 0.114f * fb, m, sp;
        matiere(mat, (X + 0.5f) / F + r->u0, (Y + 0.5f) / F + r->v0, X, Y, L, &m, &sp);
        fr = fr * (1 + m) + sp; fg = fg * (1 + m) + sp; fb = fb * (1 + m) + sp;
        int ir = (int)(fr * 31 + 0.5f), ig = (int)(fg * 31 + 0.5f), ib = (int)(fb * 31 + 0.5f);
        ir = ir < 0 ? 0 : ir > 31 ? 31 : ir; ig = ig < 0 ? 0 : ig > 31 ? 31 : ig; ib = ib < 0 ? 0 : ib > 31 ? 31 : ib;
        u16 o = (u16)(ir | ig << 5 | ib << 10 | (c & 0x8000));
        *q = o ? o : (u16)(c & 0x8000 ? 0x8000 : 1);
    }
    free(mp);
}

void costumes_pass(void) { pass++; nbq = 0; }
int costumes_pending(void) { return nbq; }
void costumes_build_part(int t, int N) { for (int i = t; i < nbq; i += N) { build(bq[i]); } }

const u16 *costumes_find(const u16 *vram, int pg_x, int pg_y, int depth, int clut_x, int clut_y, int F, int *ru0, int *rv0, int *rw, int *rh) {
    if (depth >= 2 || F < 2 || F > 8) return 0;
    vr = vram;
    Entry *e = 0, *old = 0;
    for (int i = 0; i < ne; i++) {
        Entry *q = &ent[i];
        if (q->pg_x == pg_x && q->pg_y == pg_y && q->depth == depth && q->cx == clut_x && q->cy == clut_y) { e = q; break; }
        if (!old || q->used < old->used) old = q;
    }
    if (!e) {
        if (ne < NE) e = &ent[ne++]; else { e = old; if (e->used == pass) return 0; }   /* plein : le moins récent */
        free(e->px); memset(e, 0, sizeof *e);
        e->pg_x = pg_x; e->pg_y = pg_y; e->depth = depth; e->cx = clut_x; e->cy = clut_y; e->rec = -1; e->chk = pass - 8;
    }
    if (e->used != pass) {
        e->used = pass;
        /* reconnaissance : empreinte des texels de chaque rectangle de recette (profondeur égale) ; une texture non
         * reconnue est revue tous les 8 lots (elle peut être remplacée au même endroit), une reconnue à chaque lot */
        int rec = e->rec;
        if (rec >= 0 || pass - e->chk >= 8) {
            e->chk = pass; rec = -1; u32 last_sum = 0; int lu0 = -1, lv0 = -1, lw = 0, lh = 0;
            for (int i = 0; i < NREC && rec < 0; i++) {
                const Recette *r = &RECETTES[i];
                if (r->depth != depth || !r->w) continue;
                if (!(r->u0 == lu0 && r->v0 == lv0 && r->w == lw && r->h == lh)) { last_sum = fnv_rect(pg_x, pg_y, depth, r->u0, r->v0, r->w, r->h); lu0 = r->u0; lv0 = r->v0; lw = r->w; lh = r->h; }
                if (last_sum == r->sum) rec = i;
            }
        }
        if (rec != e->rec) { e->rec = rec; e->raw = 0; }
        if (rec >= 0) {
            const Recette *r = &RECETTES[rec];
            u64 raw = raw_rect(pg_x, pg_y, depth, clut_x, clut_y, r->u0, r->v0, r->w, r->h);
            if (raw != e->raw || !e->px || e->F != F) {
                size_t n = (size_t)r->w * F * r->h * F;
                if (!e->px || e->F != F) { free(e->px); e->px = malloc(n * 2); }
                e->raw = raw; e->F = F;
                if (e->px && nbq < NE) bq[nbq++] = e; else e->raw = 0;
            }
        }
    }
    if (e->rec < 0 || !e->px) return 0;
    const Recette *r = &RECETTES[e->rec];
    *ru0 = r->u0; *rv0 = r->v0; *rw = r->w; *rh = r->h;
    return e->px;
}
