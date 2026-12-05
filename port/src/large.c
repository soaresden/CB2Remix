/* Écrans 2D recomposés en 16:9 : écran titre, menus, chargements, résultats.
 *
 * Hors des courses, le jeu dessine de vrais écrans 4:3 ; en 16:9, le portage les montrait avec des bandes noires.
 * Ici l'image affichée est refaite à la largeur de l'écran, à l'affichage seulement : le jeu ne voit rien, et rien
 * du jeu n'est stocké (tout est relu dans la mémoire vidéo du joueur au moment de l'image).
 *  - La dernière image du jeu est reprise sous forme de liste de primitives (gpu.c l'enregistre pour les images
 *    interpolées), avec la mémoire vidéo du moment ; elle est redessinée par le même rasteriseur (textes redessinés et
 *    textures HD compris) dans un tampon à part, plus large, puis convertie pour l'affichage.
 *  - Le fond est prolongé sur les côtés :
 *      . un motif répété (mur en carreaux : la même texture posée en grille sur toute la largeur) est répété plus loin,
 *        dans sa grille ;
 *      . un aplat ou un dégradé sans texture qui touche un bord est étendu jusqu'au nouveau bord (ses sommets du bord
 *        sont poussés : sa couleur du bord continue) ;
 *      . ce qui reste (image de paysage, bandeau pleine largeur, image posée directement en mémoire vidéo) est
 *        prolongé d'après ses bords : pour chaque ligne, la couleur moyenne et la pente mesurées près du bord
 *        continuent (pente amortie), avec un grain cohérent (bruit à l'échelle des pixels d'origine, d'amplitude
 *        mesurée sur le bord : rien sur un aplat), lissage entre lignes voisines de couleur proche seulement (les
 *        limites franches restent franches). Jamais un étirement ni un miroir.
 *  - Les éléments posés sur le fond (titres, cadres, listes, personnage 3D) sont regroupés par proximité ; un groupe
 *    qui occupe presque toute la largeur (tableau, bandeau) fait partie du fond. Selon large_ecart : les groupes collés
 *    à un bord suivent le nouveau bord (1, défaut : un décor contre le mur reste contre le mur), ou tout s'écarte du
 *    centre proportionnellement (2), ou rien ne bouge (0). Le centre reste au centre.
 *  - Les vidéos (24 bits) restent en 4:3 ; une image sans primitives (écran de chargement posé en mémoire vidéo) est
 *    seulement prolongée sur les côtés.
 * Coût : une image par changement d'image du jeu (l'image gardée est réutilisée tant que le jeu n'en montre pas une
 * autre) ; rendu sur tous les cœurs (gpu.c), prolongement des côtés et conversion aussi. Le fond prolongé (la partie
 * chère : carreaux ajoutés, marges) est gardé avec l'empreinte de ce qui le produit (primitives du fond, mémoire vidéo
 * hors des deux images du jeu) et repris tel quel tant qu'elle ne change pas : dans un menu, seuls les éléments
 * (curseur, textes qui clignotent) sont redessinés à chaque image. */
#include "large.h"
#include "gpu_prim.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int large_on = 1, large_ecart = 1;

#define SENT 0x7c1f                   /* pixel pas encore dessiné (magenta pur : rarissime dans le jeu, et seulement
                                       * remplacé par la continuation de ses voisins) */
#define KWIN 16                       /* largeur (pixels d'origine) de la bande du bord mesurée pour le prolongement */
#define TAU 4.0f                      /* portée (pixels d'origine) du raccord entre la couleur du bord et celle de la bande */
#define BLEND 2.0f                    /* pixels d'origine de fondu depuis le vrai bord */

static u16 *wb; static int wb_S;                     /* tampon de rendu : (1024 x 512) x S² comme gpu_hvram */
static u16 *wbg; static u64 bg_hash; static int bg_rows, bg_cols;   /* fond + marges de l'image précédente, et leur empreinte */
static Prim *wk; static int wk_cap;                  /* copie de travail des primitives (plus les carreaux ajoutés) */
static int *cls, *uf, *grp; static u64 *tk; static int meta_cap;
static u32 c15[32768];
static u32 c_flips = ~0u; static int c_key, c_valid; static const u32 *c_fb;   /* image gardée : quelle image du jeu, quels réglages, quel tampon */
static int cost10; static double ph[6];           /* mise au point : temps par phase */

void large_invalidate(void) { c_valid = 0; }
int  large_cost_ms10(void) { return cost10; }

static double now_ms(void) {
#ifdef _WIN32
    static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / f.QuadPart;
#else
    return 0;
#endif
}

/* ------------------------------------------------------------------ bruit (grain du prolongement) */
static u64 fnv(const void *p, size_t n, u64 h) {    /* empreinte d'un bloc d'octets (FNV-1a sur 64 bits, 8 octets à la fois) */
    const u8 *b = p; size_t i = 0;
    for (; i + 8 <= n; i += 8) { u64 x; memcpy(&x, b + i, 8); h = (h ^ x) * 0x100000001b3ull; }
    for (; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
    return h;
}
/* empreinte de ce qui fait l'image d'une primitive (pas les champs posés par le rendu : hd, rep, ciel, identités) */
static u64 prim_hash(const Prim *p, u64 h) {
    int a[] = { p->kind, p->gouraud, p->textured, p->raw, p->semi, p->dth, p->w, p->h, p->flipx, p->flipy, p->col };
    h = fnv(a, sizeof a, h); h = fnv(&p->st, sizeof p->st, h);
    for (int i = 0; i < 3; i++) { int b[] = { p->v[i].x, p->v[i].y, p->v[i].r, p->v[i].g, p->v[i].b, p->v[i].u, p->v[i].v, p->v[i].fx, p->v[i].fy }; h = fnv(b, sizeof b, h); }
    return h;
}
/* empreinte de la mémoire vidéo hors des deux images du jeu (dessinées à chaque image, l'une sous l'autre : celle
 * affichée en ox, oy et sa jumelle dans l'autre moitié) ; les palettes et textures rangées à côté comptent */
static u64 vram_hash(const u16 *vr, int ox, int oy, int w, int h, u64 hs) {
    int oy2 = oy ^ 256;
    for (int y = 0; y < 512; y++) {
        const u16 *r = vr + (size_t)y * 1024;
        if ((y >= oy && y < oy + h) || (y >= oy2 && y < oy2 + h)) { hs = fnv(r, (size_t)ox * 2, hs); if (ox + w < 1024) hs = fnv(r + ox + w, (size_t)(1024 - ox - w) * 2, hs); }
        else hs = fnv(r, 2048, hs);
    }
    return hs;
}
static inline u32 hsh(u32 x, u32 y) { u32 h = x * 0x8da6b343u ^ y * 0xd8163841u; h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15; return h; }
static float vnoise(float x, float y) {              /* bruit de valeurs lissé, dans [-1, 1] */
    int ix = (int)floorf(x), iy = (int)floorf(y); float fx = x - ix, fy = y - iy;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = (hsh(ix, iy) & 0xffff) / 32767.5f - 1, b = (hsh(ix + 1, iy) & 0xffff) / 32767.5f - 1;
    float c = (hsh(ix, iy + 1) & 0xffff) / 32767.5f - 1, d = (hsh(ix + 1, iy + 1) & 0xffff) / 32767.5f - 1;
    float t = a + (b - a) * fx, u = c + (d - c) * fx;
    return t + (u - t) * fy;
}
static float nz_gain;                                /* 1 / écart type du bruit à deux octaves */
static inline float grain(float x, float y) { return (0.65f * vnoise(x / 2.5f, y / 2.5f) + 0.35f * vnoise(x / 1.2f + 37, y / 1.2f + 11)) * nz_gain; }
static void noise_init(void) {
    if (nz_gain) return;
    nz_gain = 1; double s2 = 0; int n = 0;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) { float v = grain(x * 0.37f, y * 0.53f); s2 += v * v; n++; }
    nz_gain = s2 > 0 ? (float)(1 / sqrt(s2 / n)) : 1;
}

/* ------------------------------------------------------------------ prolongement des côtés (fond sans motif)
 * Mesure sur la bande du bord (KWIN pixels d'origine, S sous-lignes par ligne d'origine) de chaque côté : couleur du
 * premier pixel, moyenne, pente (moitié proche - moitié lointaine) et grain (écart type de luminance) ; lissage
 * bilatéral entre lignes ; puis chaque pixel manquant de la marge est calculé. */
typedef struct { float b[3], m[3], sl[3], sg; int ok; } RowSt;
static RowSt *rs; static int rs_cap;
static int ex_S, ex_M, ex_w, ex_h, ex_Wd, ex_side; static u16 *ex_buf;

static inline void c3(u16 c, float *o) { o[0] = (c & 31) * 8.226f; o[1] = ((c >> 5) & 31) * 8.226f; o[2] = ((c >> 10) & 31) * 8.226f; }
static inline float lum3(const float *c) { return 0.30f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }

static void measure_rows(int side) {
    int S = ex_S, st = 1024 * S, c0 = side ? (ex_M + ex_w) * S - 1 : ex_M * S, dir = side ? -1 : 1;
    static RowSt *raw; static int raw_cap;
    if (raw_cap < ex_h) { free(raw); raw = malloc(sizeof *raw * ex_h); raw_cap = ex_h; }
    for (int yy = 0; yy < ex_h; yy++) {
        RowSt *r = &raw[yy]; memset(r, 0, sizeof *r);
        /* un pixel d'origine = la moyenne de son bloc S x S (i = 0 : au bord) */
        float col[KWIN][3]; int nv[KWIN]; memset(col, 0, sizeof col); memset(nv, 0, sizeof nv);
        for (int j = 0; j < S; j++) {
            const u16 *row = ex_buf + (size_t)(yy * S + j) * st;
            for (int i = 0; i < KWIN * S; i++) {
                u16 c = row[c0 + dir * i]; if ((c & 0x7fff) == SENT) continue;
                float v[3]; c3(c, v); for (int k = 0; k < 3; k++) col[i / S][k] += v[k]; nv[i / S]++;
            }
        }
        int n = 0; float sn[3] = { 0, 0, 0 }, sf[3] = { 0, 0, 0 }; int nn = 0, nf = 0;
        for (int i = 0; i < KWIN; i++) if (nv[i]) { for (int k = 0; k < 3; k++) col[i][k] /= nv[i]; n++; if (i < KWIN / 2) { for (int k = 0; k < 3; k++) sn[k] += col[i][k]; nn++; } else { for (int k = 0; k < 3; k++) sf[k] += col[i][k]; nf++; } }
        if (!n) continue;
        r->ok = 1;
        int i0 = 0; while (!nv[i0]) i0++;
        for (int k = 0; k < 3; k++) {
            float mn = nn ? sn[k] / nn : sf[k] / nf, mf = nf ? sf[k] / nf : mn;
            r->b[k] = col[i0][k]; r->m[k] = (sn[k] + sf[k]) / n;
            r->sl[k] = nf && nn ? (mn - mf) / (KWIN / 2.0f) : 0;             /* par pixel d'origine, vers l'extérieur */
        }
        /* grain : écart des pixels à la moyenne de leurs deux voisins (le dégradé n'y entre pas) */
        float s2 = 0; int ns = 0;
        for (int i = 1; i < KWIN - 1; i++) if (nv[i - 1] && nv[i] && nv[i + 1]) { float d = lum3(col[i]) - (lum3(col[i - 1]) + lum3(col[i + 1])) / 2; s2 += d * d; ns++; }
        r->sg = ns ? sqrtf(s2 / ns / 1.5f) : 0;
    }
    /* lissage bilatéral entre lignes voisines (couleur proche seulement) */
    if (rs_cap < ex_h) { free(rs); rs = malloc(sizeof *rs * ex_h); rs_cap = ex_h; }
    static const float W5[5] = { 0.4f, 0.8f, 1, 0.8f, 0.4f };
    for (int yy = 0; yy < ex_h; yy++) {
        RowSt *o = &rs[yy]; memset(o, 0, sizeof *o);
        const RowSt *me = &raw[yy];
        if (!me->ok) {                                   /* ligne sans source : la plus proche qui en a une */
            for (int d = 1; d < ex_h; d++) { if (yy - d >= 0 && raw[yy - d].ok) { me = &raw[yy - d]; break; } if (yy + d < ex_h && raw[yy + d].ok) { me = &raw[yy + d]; break; } }
            if (!me->ok) continue;
        }
        float l0 = lum3(me->m), sw = 0;
        for (int d = -2; d <= 2; d++) {
            int y2 = yy + d; if (y2 < 0 || y2 >= ex_h || !raw[y2].ok) continue;
            float dl = (lum3(raw[y2].m) - l0) / 18.0f, w = W5[d + 2] * expf(-dl * dl);
            for (int k = 0; k < 3; k++) { o->m[k] += w * raw[y2].m[k]; o->sl[k] += w * raw[y2].sl[k]; o->b[k] += w * raw[y2].b[k]; }
            o->sg += w * raw[y2].sg; sw += w;
        }
        for (int k = 0; k < 3; k++) { o->m[k] /= sw; o->sl[k] /= sw; o->b[k] /= sw; }
        o->sg /= sw; o->ok = 1;
    }
    /* lignes très détaillées (photo : arbres, rochers) : le détail ne se prolonge pas ligne par ligne (stries) ; leur
     * couleur est moyennée sur 9 lignes, en nappes douces */
    static RowSt *tmp; static int tmp_cap;
    if (tmp_cap < ex_h) { free(tmp); tmp = malloc(sizeof *tmp * ex_h); tmp_cap = ex_h; }
    memcpy(tmp, rs, sizeof *rs * ex_h);
    for (int yy = 0; yy < ex_h; yy++) {
        if (!tmp[yy].ok || tmp[yy].sg < 5) continue;
        RowSt *o = &rs[yy]; float sw = 0; memset(o->m, 0, sizeof o->m); memset(o->b, 0, sizeof o->b); o->sg = 0;
        for (int d = -4; d <= 4; d++) {
            int y2 = yy + d; if (y2 < 0 || y2 >= ex_h || !tmp[y2].ok) continue;
            for (int k = 0; k < 3; k++) { o->m[k] += tmp[y2].m[k]; o->b[k] += tmp[y2].b[k]; }
            o->sg += tmp[y2].sg; sw++;
        }
        for (int k = 0; k < 3; k++) { o->m[k] /= sw; o->b[k] /= sw; }
        o->sg = o->sg / sw * 0.6f;
    }
    static int dbg = -1; if (dbg < 0) dbg = getenv("LARGE_DEBUG") != 0;
    if (dbg) { static int once; if (once++ < 2) for (int yy = 0; yy < ex_h; yy += 4) fprintf(stderr, "side%d y%3d ok%d m=(%.0f,%.0f,%.0f) sl=(%.1f,%.1f,%.1f) sg=%.1f b=(%.0f,%.0f,%.0f)\n", side, yy, rs[yy].ok, rs[yy].m[0], rs[yy].m[1], rs[yy].m[2], rs[yy].sl[0], rs[yy].sl[1], rs[yy].sl[2], rs[yy].sg, rs[yy].b[0], rs[yy].b[1], rs[yy].b[2]); }
}

static void extend_part(int t, int N) {
    int S = ex_S, st = 1024 * S, side = ex_side;
    int x0 = side ? (ex_M + ex_w) * S : 0, x1 = side ? ex_Wd * S : ex_M * S, c0 = side ? (ex_M + ex_w) * S - 1 : ex_M * S;
    for (int Y = t; Y < ex_h * S; Y += N) {
        const RowSt *r = &rs[Y / S]; u16 *row = ex_buf + (size_t)Y * st;
        float b0[3]; int hb = (row[c0] & 0x7fff) != SENT; if (hb) c3(row[c0], b0);
        for (int X = x0; X < x1; X++) {
            if ((row[X] & 0x7fff) != SENT) continue;
            if (!r->ok) { row[X] = 0; continue; }
            float d = (side ? X - c0 : c0 - X) / (float)S;          /* distance au vrai bord, pixels d'origine */
            float k = 1 - expf(-d / TAU), g = r->sg > 1.5f ? r->sg * grain((float)X / S, (float)Y / S) : 0;
            float a = d < BLEND ? d / BLEND : 1, c[3];
            int cut = fabsf(lum3(r->b) - lum3(r->m)) > 12;         /* premier pixel très différent de la bande : coupe de
                                                                     * l'image (bord assombri) qui ne se prolonge pas */
            for (int i = 0; i < 3; i++) {
                float s0 = cut ? r->m[i] : r->b[i];
                float v = s0 + (r->m[i] - s0) * k + g;             /* de la couleur du bord vers celle de la bande, plus le grain */
                if (hb) v = b0[i] + (v - b0[i]) * a; else if (d < BLEND) v = r->b[i] + (v - r->b[i]) * a;
                c[i] = v < 0 ? 0 : v > 255 ? 255 : v;
            }
            row[X] = (u16)(((int)(c[0] / 8.226f + 0.5f) & 31) | (((int)(c[1] / 8.226f + 0.5f) & 31) << 5) | (((int)(c[2] / 8.226f + 0.5f) & 31) << 10));
        }
    }
}
static void extend_margins(u16 *buf, int S, int M, int w, int h, int Wd) {
    noise_init();
    ex_buf = buf; ex_S = S; ex_M = M; ex_w = w; ex_h = h; ex_Wd = Wd;
    for (int side = 0; side < 2; side++) { ex_side = side; measure_rows(side); gpu_parallel(extend_part); }
}

/* ------------------------------------------------------------------ primitives : boîtes, déplacements */
typedef struct { int x0, y0, x1, y1; } Box;          /* pixels, x1 / y1 exclus */
static Box pbox(const Prim *p) {
    Box b;
    if (p->kind == 0) { b.x0 = p->minx; b.x1 = p->maxx; b.y0 = p->miny; b.y1 = p->maxy; }
    else { b.x0 = p->v[0].x; b.y0 = p->v[0].y; b.x1 = b.x0 + p->w; b.y1 = b.y0 + p->h; }
    if (b.x1 < b.x0 + 1) b.x1 = b.x0 + 1; if (b.y1 < b.y0 + 1) b.y1 = b.y0 + 1;
    return b;
}
static void clipclamp(Prim *p) {               /* la zone de dessin reste dans le tampon (jamais avant le début d'une ligne) */
    if (p->st.cx1 < 0) p->st.cx1 = 0; if (p->st.cy1 < 0) p->st.cy1 = 0; if (p->st.cx2 > 1023) p->st.cx2 = 1023; if (p->st.cy2 > 511) p->st.cy2 = 511;
}
static void shift(Prim *p, int dx, int dy) {
    for (int k = 0; k < (p->kind == 0 ? 3 : 1); k++) { p->v[k].x += dx; p->v[k].y += dy; p->v[k].fx += dx * FP; p->v[k].fy += dy * FP; }
    p->minx += dx; p->maxx += dx; p->miny += dy; p->maxy += dy;
    p->st.cx1 += dx; p->st.cx2 += dx; p->st.cy1 += dy; p->st.cy2 += dy;
}
static u64 tile_key(const Prim *p, Box b) {          /* même texture, même taille : un carreau du même motif */
    if (!p->textured || p->kind > 1) return 0;
    int u0, v0, u1, v1;
    if (p->kind == 0) { u0 = u1 = p->v[0].u; v0 = v1 = p->v[0].v; for (int k = 1; k < 3; k++) { if (p->v[k].u < u0) u0 = p->v[k].u; if (p->v[k].u > u1) u1 = p->v[k].u; if (p->v[k].v < v0) v0 = p->v[k].v; if (p->v[k].v > v1) v1 = p->v[k].v; } }
    else { u0 = p->v[0].u; v0 = p->v[0].v; u1 = u0 + (p->flipx ? -1 : 1) * (p->w - 1); v1 = v0 + (p->flipy ? -1 : 1) * (p->h - 1); }
    u64 h = 1469598103934665603ull;
    int f[] = { p->st.pg_x, p->st.pg_y, p->st.pg_depth, p->st.clut_x, p->st.clut_y, u0, v0, u1, v1, b.x1 - b.x0, b.y1 - b.y0, p->raw, p->semi, p->v[0].r, p->v[0].g, p->v[0].b, p->kind };
    for (size_t i = 0; i < sizeof f / sizeof *f; i++) h = (h ^ (u32)f[i]) * 1099511628211ull;
    return h | 1;
}
static int uf_find(int i) { while (uf[i] != i) { uf[i] = uf[uf[i]]; i = uf[i]; } return i; }
static void uf_join(int a, int b) { a = uf_find(a); b = uf_find(b); if (a != b) uf[a] = b; }

enum { C_FG, C_BG, C_DROP };

/* ------------------------------------------------------------------ l'image, à partir des primitives */
static int wide_prims(const Prim *rp, int n, int ox, int oy, int w, int h, int M, int S, const u16 *vr) {
    int Wd = w + 2 * M;
    if (meta_cap < n) { free(cls); free(uf); free(grp); free(tk); cls = malloc(sizeof *cls * n); uf = malloc(sizeof *uf * n); grp = malloc(sizeof *grp * n); tk = malloc(sizeof *tk * n); meta_cap = n; }
    if (!cls || !uf || !grp || !tk) { meta_cap = 0; return 0; }
    Box *bx = malloc(sizeof *bx * n); if (!bx) return 0;
    /* boîtes en pixels d'écran ; clés de carreau ; zone de dessin « tout l'écran » reconnue */
    for (int i = 0; i < n; i++) { bx[i] = pbox(&rp[i]); bx[i].x0 -= ox; bx[i].x1 -= ox; bx[i].y0 -= oy; bx[i].y1 -= oy; tk[i] = tile_key(&rp[i], bx[i]); cls[i] = C_FG; uf[i] = i; grp[i] = -1; }
    /* 1. familles de carreaux : même clé, au moins 4 primitives (2 quadrilatères), en grille, sur au moins la moitié
     *    de la largeur, touchant un bord : fond à répéter */
    int ng = 0;
    for (int i = 0; i < n; i++) {
        if (!tk[i] || grp[i] >= 0) continue;
        int bw = bx[i].x1 - bx[i].x0, bh = bx[i].y1 - bx[i].y0, cnt = 0, minx = bx[i].x0, maxx = bx[i].x0, miny = bx[i].y0, maxy = bx[i].y0, grid = 1, ndx = 1;
        if (bw < 8 || bh < 8) continue;
        for (int j = i; j < n; j++) if (tk[j] == tk[i]) {
            cnt++; int dx = bx[j].x0 - bx[i].x0, dy = bx[j].y0 - bx[i].y0;
            if (dx % bw || dy % bh) grid = 0;
            if (bx[j].x0 < minx) minx = bx[j].x0; if (bx[j].x0 > maxx) maxx = bx[j].x0; if (bx[j].y0 < miny) miny = bx[j].y0; if (bx[j].y0 > maxy) maxy = bx[j].y0;
        }
        if (maxx > minx) ndx = 2;
        int wide = maxx + bw - minx >= w / 2, edge = minx <= 1 || maxx + bw >= w - 1;
        if (cnt < 4 || ndx < 2 || !grid || !wide || !edge) continue;
        for (int j = i; j < n; j++) if (tk[j] == tk[i]) { grp[j] = ng; cls[j] = C_BG; }
        ng++;
    }
    /* 2. aplats et dégradés sans texture touchant un bord (fondu, bandeau de couleur) : étendus ; remplissages : fond */
    for (int i = 0; i < n; i++) {
        const Prim *p = &rp[i];
        if (p->kind == 2) { cls[i] = C_BG; continue; }
        if (p->textured || p->kind > 1) continue;
        int bw = bx[i].x1 - bx[i].x0, bh = bx[i].y1 - bx[i].y0;
        if (bw < 8 || bh < 4) continue;
        if (bx[i].x0 <= 1 || bx[i].x1 >= w - 1) cls[i] = C_BG;
    }
    /* 3. primitives cachées : dessinées avant un fond opaque qui les recouvre entièrement (restes d'une transition,
     *    carreaux sous d'autres carreaux) ; le jeu ne les montre pas, elles ne doivent pas réapparaître une fois le fond
     *    dessiné à part. Masque de ce que le fond recouvre, parcouru de la dernière primitive à la première. */
    {
        u8 *mask = calloc((size_t)w * h, 1);
        if (mask) {
            for (int i = n - 1; i >= 0; i--) {
                int x0 = bx[i].x0 < 0 ? 0 : bx[i].x0, x1 = bx[i].x1 > w ? w : bx[i].x1, y0 = bx[i].y0 < 0 ? 0 : bx[i].y0, y1 = bx[i].y1 > h ? h : bx[i].y1;
                if (x0 >= x1 || y0 >= y1) continue;
                if (cls[i] == C_BG) { if (!rp[i].semi && rp[i].kind != 2) for (int y = y0; y < y1; y++) memset(mask + (size_t)y * w + x0, 1, (size_t)(x1 - x0)); }
                else if (cls[i] == C_FG) {
                    int hid = 1;
                    for (int y = y0; y < y1 && hid; y++) for (int x = x0; x < x1; x++) if (!mask[(size_t)y * w + x]) { hid = 0; break; }
                    if (hid) cls[i] = C_DROP;
                }
            }
            free(mask);
        }
    }
    /* 4. le reste : groupes par proximité (boîtes à 1 pixel près) ; un groupe presque pleine largeur = fond */
    int nf = 0; for (int i = 0; i < n; i++) nf += cls[i] == C_FG;
    if (nf <= 3000) for (int i = 0; i < n; i++) if (cls[i] == C_FG) for (int j = i + 1; j < n; j++) if (cls[j] == C_FG && uf_find(i) != uf_find(j))
        if (bx[i].x0 <= bx[j].x1 + 1 && bx[j].x0 <= bx[i].x1 + 1 && bx[i].y0 <= bx[j].y1 + 1 && bx[j].y0 <= bx[i].y1 + 1) uf_join(i, j);
    Box *cb = malloc(sizeof *cb * n); int *cd = malloc(sizeof *cd * n);
    if (!cb || !cd) { free(bx); free(cb); free(cd); return 0; }
    for (int i = 0; i < n; i++) { cb[i].x0 = 1 << 29; cb[i].y0 = 1 << 29; cb[i].x1 = -(1 << 29); cb[i].y1 = -(1 << 29); cd[i] = 0; }
    for (int i = 0; i < n; i++) if (cls[i] == C_FG) { int r = uf_find(i); Box *c = &cb[r];
        if (bx[i].x0 < c->x0) c->x0 = bx[i].x0; if (bx[i].x1 > c->x1) c->x1 = bx[i].x1; if (bx[i].y0 < c->y0) c->y0 = bx[i].y0; if (bx[i].y1 > c->y1) c->y1 = bx[i].y1; }
    for (int i = 0; i < n; i++) if (cls[i] == C_FG && uf_find(i) == i) {
        Box *c = &cb[i]; int cw = c->x1 - c->x0;
        if (cw >= w * 9 / 10) { cd[i] = 1 << 30; continue; }                     /* pleine largeur : fond */
        int left = c->x0 <= 1, right = c->x1 >= w - 1, d = 0;
        if (large_ecart == 1) d = left && !right ? -M : right && !left ? M : 0;
        else if (large_ecart == 2) {
            double a = c->x1 < w / 2 ? c->x0 : c->x0 > w / 2 ? c->x1 : (c->x0 + c->x1) / 2.0;
            d = (int)floor((a - w / 2.0) * (2.0 * M / w) + 0.5);
        }
        cd[i] = d;
    }
    for (int i = 0; i < n; i++) if (cls[i] == C_FG && cd[uf_find(i)] == 1 << 30) cls[i] = C_BG;
    static int dbg = -1; if (dbg < 0) dbg = getenv("LARGE_DEBUG") != 0;
    if (dbg) {                                         /* mise au point : classes et déplacements */
        static int once; if (!once++) for (int i = 0; i < n; i++) fprintf(stderr, "%3d k%d tex%d semi%d box=(%d,%d)-(%d,%d) cls=%d grp=%d d=%d\n", i, rp[i].kind, rp[i].textured, rp[i].semi, bx[i].x0, bx[i].y0, bx[i].x1, bx[i].y1, cls[i], grp[i], cls[i] == C_FG ? cd[uf_find(i)] : 0);
    }
    /* 5. copie de travail : coordonnées du tampon (écran x -> M + x, y -> y), déplacements, zone de dessin ;
     *    carreaux ajoutés juste après leur original */
    int need = n + 16;
    for (int i = 0; i < n; i++) if (grp[i] >= 0) need += 2 * (M / (bx[i].x1 - bx[i].x0) + 2);
    if (wk_cap < need) { free(wk); wk = malloc(sizeof *wk * need); wk_cap = wk ? need : 0; if (!wk) { free(bx); free(cb); free(cd); return 0; } }
    int nb = 0, nfg = 0;                               /* fond d'abord (liste wk[0..nb)), puis le reste (wk[nb..)) */
    /* images du fond (pas des carreaux) coupées par un bord de l'écran : sur leurs lignes, la marge de ce côté continue
     * l'image plutôt que les carreaux qu'elle recouvre (porte sombre en haut à droite du garage, sol de neige) */
    struct { int side, y0, y1; } cut[64]; int ncut = 0;
    for (int pass = 0; pass < 2; pass++) for (int i = 0; i < n; i++) {
        if (cls[i] == C_DROP || (cls[i] == C_BG) != (pass == 0)) continue;
        Prim q = rp[i];
        int full = q.st.cx1 <= ox + 1 && q.st.cx2 >= ox + w - 2;   /* zone de dessin de toute la largeur : élargie */
        int d = cls[i] == C_FG ? cd[uf_find(i)] : 0;
        shift(&q, M - ox + d, -oy);
        if (full) { q.st.cx1 = 0; q.st.cx2 = Wd - 1; }
        clipclamp(&q);
        if (cls[i] == C_BG && q.kind == 0 && !q.textured && grp[i] < 0) {   /* aplat / dégradé : sommets du bord poussés */
            int l = bx[i].x0 <= 1, r = bx[i].x1 >= w - 1;
            for (int k = 0; k < 3; k++) {
                if (l && q.v[k].x <= M + 1) { q.v[k].x = 0; q.v[k].fx = 0; }
                if (r && q.v[k].x >= M + w - 2) { q.v[k].x = Wd; q.v[k].fx = Wd * FP; }
            }
            if (!gpu_tri_setup(&q)) continue;
        } else if (cls[i] == C_BG && q.kind == 1 && !q.textured) {
            int l = bx[i].x0 <= 1, r = bx[i].x1 >= w - 1;
            if (l) { q.w += q.v[0].x; q.v[0].x = 0; q.v[0].fx = 0; }
            if (r) q.w = Wd - q.v[0].x;
        }
        wk[pass ? nb + nfg++ : nb++] = q;
        if (cls[i] == C_BG && q.textured && !q.semi && q.kind <= 1 && grp[i] < 0 && ncut < 64) {
            if (bx[i].x0 <= 1) { cut[ncut].side = 0; cut[ncut].y0 = bx[i].y0; cut[ncut].y1 = bx[i].y1; ncut++; }
            if (bx[i].x1 >= w - 1 && ncut < 64) { cut[ncut].side = 1; cut[ncut].y0 = bx[i].y0; cut[ncut].y1 = bx[i].y1; ncut++; }
        }
        if (grp[i] >= 0) {                             /* carreau : répété vers le bord qu'il touche s'il est le dernier de sa ligne */
            int bw = bx[i].x1 - bx[i].x0, hasl = 0, hasr = 0;
            for (int j = 0; j < n; j++) if (j != i && grp[j] == grp[i] && bx[j].y0 == bx[i].y0) { if (bx[j].x0 == bx[i].x0 - bw) hasl = 1; if (bx[j].x0 == bx[i].x0 + bw) hasr = 1; }
            for (int k = 1; !hasl && bx[i].x0 - k * bw + bw > -M && nb < need; k++) { Prim c = q; shift(&c, -k * bw, 0); c.st.cx1 = 0; c.st.cx2 = Wd - 1; wk[nb++] = c; }
            for (int k = 1; !hasr && bx[i].x0 + k * bw < w + M && nb < need; k++) { Prim c = q; shift(&c, k * bw, 0); c.st.cx1 = 0; c.st.cx2 = Wd - 1; wk[nb++] = c; }
        }
    }
    free(bx); free(cb); free(cd);
    /* 6. rendu : fond, prolongement des marges restées vides, puis les éléments. Le fond prolongé est la partie chère
     * (carreaux à l'échelle, marges) et ne change presque jamais d'une image à l'autre dans un menu : il est gardé avec
     * l'empreinte de ce qui le produit (primitives du fond, découpes, mémoire vidéo) et repris tel quel tant qu'elle tient */
    int st = 1024 * S; double t0 = now_ms();
    u64 hh = 0xcbf29ce484222325ull ^ (u64)nb << 32 ^ (u64)ncut << 48 ^ (u64)(S | M << 4 | w << 14 | h << 24);
    for (int i = 0; i < nb; i++) hh = prim_hash(&wk[i], hh);
    hh = fnv(cut, sizeof *cut * ncut, hh); hh = vram_hash(vr, ox, oy, w, h, hh);
    ph[5] += now_ms() - t0; t0 = now_ms();
    size_t rowb = (size_t)Wd * S * 2;
    if (!wbg || bg_rows != h * S || bg_cols != Wd * S || hh != bg_hash) {
        for (int Y = 0; Y < h * S; Y++) { u16 *row = wb + (size_t)Y * st; for (int X = 0; X < Wd * S; X++) row[X] = SENT; }
        ph[0] += now_ms() - t0; t0 = now_ms();
        gpu_render_into(wk, nb, wb, vr);
        ph[1] += now_ms() - t0; t0 = now_ms();
        for (int c = 0; c < ncut; c++) {
            int y0 = cut[c].y0 < 0 ? 0 : cut[c].y0, y1 = cut[c].y1 > h ? h : cut[c].y1, x0 = cut[c].side ? (M + w) * S : 0, x1 = cut[c].side ? Wd * S : M * S;
            for (int Y = y0 * S; Y < y1 * S; Y++) { u16 *row = wb + (size_t)Y * st; for (int X = x0; X < x1; X++) row[X] = SENT; }
        }
        extend_margins(wb, S, M, w, h, Wd);
        if (!wbg || bg_rows * (size_t)bg_cols < (size_t)h * S * Wd * S) { free(wbg); wbg = malloc((size_t)h * S * rowb); }
        if (wbg) { for (int Y = 0; Y < h * S; Y++) memcpy(wbg + (size_t)Y * Wd * S, wb + (size_t)Y * st, rowb); bg_hash = hh; }
        bg_rows = wbg ? h * S : 0; bg_cols = Wd * S;
        ph[2] += now_ms() - t0; t0 = now_ms();
    } else {
        for (int Y = 0; Y < h * S; Y++) memcpy(wb + (size_t)Y * st, wbg + (size_t)Y * Wd * S, rowb);   /* fond repris */
        ph[0] += now_ms() - t0; t0 = now_ms();
    }
    gpu_render_into(wk + nb, nfg, wb, vr);
    ph[3] += now_ms() - t0;
    return 1;
}

/* ------------------------------------------------------------------ l'image, à partir des pixels seulement */
static void wide_pixels(const u16 *src, int Ssrc, int ox, int oy, int w, int h, int M, int S) {
    int st = 1024 * S, Wd = w + 2 * M; bg_hash = 0; bg_rows = 0;   /* le fond gardé ne vaut plus */
    for (int Y = 0; Y < h * S; Y++) {
        u16 *row = wb + (size_t)Y * st;
        for (int X = 0; X < M * S; X++) row[X] = SENT;
        for (int X = (M + w) * S; X < Wd * S; X++) row[X] = SENT;
        const u16 *s = src + (size_t)((oy * Ssrc + Y * Ssrc / S) % (512 * Ssrc)) * (1024 * Ssrc);
        for (int X = 0; X < w * S; X++) row[M * S + X] = s[(ox * Ssrc + X * Ssrc / S) % (1024 * Ssrc)];
    }
    extend_margins(wb, S, M, w, h, Wd);
}

static u32 *cv_fb; static const u16 *cv_src; static int cv_Ssrc, cv_ox, cv_oy, cv_w, cv_h, cv_M, cv_S;
static void convert_part(int t, int N) {
    int S = cv_S, M = cv_M, w = cv_w, Wd = w + 2 * M, Ssrc = cv_Ssrc, st = 1024 * S;
    for (int Y = t; Y < cv_h * S; Y += N) {
        const u16 *row = wb + (size_t)Y * st; u32 *o = cv_fb + (size_t)Y * Wd * S;
        const u16 *s = cv_src + (size_t)((cv_oy * Ssrc + Y * Ssrc / S) % (512 * Ssrc)) * (1024 * Ssrc);
        for (int X = 0; X < Wd * S; X++) {
            u16 c = row[X] & 0x7fff;
            if (c == SENT && X >= M * S && X < (M + w) * S) c = s[(cv_ox * Ssrc + (X - M * S) * Ssrc / S) % (1024 * Ssrc)] & 0x7fff;
            o[X] = c15[c];
        }
    }
}

int large_grab(u32 *fb, int *fbw, int *fbh, size_t fb_max) {
    int ox, oy, w, h, is24; gpu_display_rect(&ox, &oy, &w, &h, &is24);
    if (w <= 0 || is24) return 0;
    if (h > 576) h = 576;
    int S = gpu_scale, M = (int)((h * 16.0 / 9 - w) / 2 + 0.5);
    if (M < 8 || S < 1 || S > 4) return 0;
    int Wd = w + 2 * M;
    if ((size_t)Wd * S * h * S > fb_max || Wd * S > 1024 * S) return 0;
    int key = (int)((u32)(S | large_ecart << 3 | gpu_hd2d << 5 | gpu_hdtex << 6) * 2654435761u ^ (u32)w * 40503u ^ (u32)h * 2246822519u ^ (u32)M * 3266489917u);
    if (c_valid && c_fb == fb && c_flips == gpu_flips && c_key == key && *fbw == Wd * S && *fbh == h * S) return 1;   /* fb l'a déjà */
    double t0 = now_ms();
    if (!wb || wb_S != S) { free(wb); wb = malloc((size_t)1024 * S * 512 * S * 2); wb_S = wb ? S : 0; if (!wb) return 0; }
    if (!c15[0x7fff]) for (u32 c = 0; c < 32768; c++) c15[c] = (c & 31) << 19 | ((c >> 5) & 31) << 11 | ((c >> 10) & 31) << 3;
    const Prim *rp; int n, dx, dy; const u16 *vr;
    int prims = gpu_last_rec(&rp, &n, &vr, &dx, &dy) && dx == ox && dy == oy && n <= 16384 && wide_prims(rp, n, ox, oy, w, h, M, S, vr);
    const u16 *src = gpu_hvram ? gpu_hvram : gpu_vram; int Ssrc = gpu_hvram ? S : 1;
    if (!prims) wide_pixels(src, Ssrc, ox, oy, w, h, M, S);
    /* conversion (sur tous les cœurs) ; un pixel du centre jamais dessiné (trou) prend celui de la vraie image */
    double t1 = now_ms();
    cv_fb = fb; cv_src = src; cv_Ssrc = Ssrc; cv_ox = ox; cv_oy = oy; cv_w = w; cv_h = h; cv_M = M; cv_S = S;
    gpu_parallel(convert_part);
    ph[4] += now_ms() - t1;
    *fbw = Wd * S; *fbh = h * S;
    c_valid = prims; c_flips = gpu_flips; c_key = key; c_fb = fb;
    cost10 = (int)((now_ms() - t0) * 10 + 0.5);
    static int dbg = -1, nc; static double tc; if (dbg < 0) dbg = getenv("LARGE_DEBUG") != 0;
    if (dbg && (tc += cost10 / 10.0, ++nc % 100 == 0)) fprintf(stderr, "large : %d images recomposées, %.2f ms en moyenne (x%d, %d x %d) ; par phase : vide %.2f fond %.2f marges %.2f éléments %.2f conversion %.2f (empreinte %.2f)\n", nc, tc / nc, S, Wd, h, ph[0] / nc, ph[1] / nc, ph[2] / nc, ph[3] / nc, ph[4] / nc, ph[5] / nc);
    return 1;
}
