/* Écrans 2D recomposés en 16:9 : écran titre, menus, chargements, résultats.
 *
 * Hors des courses, le jeu dessine de vrais écrans 4:3 ; en 16:9, le portage les montrait avec des bandes noires.
 * Ici l'image affichée est refaite à la largeur de l'écran, à l'affichage seulement : le jeu ne voit rien, et rien
 * du jeu n'est stocké (tout est relu dans la mémoire vidéo du joueur au moment de l'image).
 *  - La dernière image du jeu est reprise sous forme de liste de primitives (gpu.c l'enregistre pour les images
 *    interpolées), avec la mémoire vidéo du moment ; elle est redessinée par le même rasteriseur (textes redessinés et
 *    textures HD compris) dans un tampon à part, plus large, puis convertie pour l'affichage. Une primitive d'origine
 *    ne dessine jamais dans les marges : elle reste coupée à la zone 4:3 (le jeu y dessine parfois des restes
 *    invisibles) ; seules les extensions calculées ici y dessinent.
 *  - Le fond est prolongé sur les côtés :
 *      . un motif répété (mur en carreaux : la même texture posée en grille sur toute la largeur) est répété plus loin,
 *        dans sa grille ;
 *      . un aplat ou un dégradé sans texture qui touche un bord est étendu jusqu'au nouveau bord (ses sommets du bord
 *        sont poussés : sa couleur du bord continue) ;
 *      . ce qui reste (image de paysage, bande de neige, image posée directement en mémoire vidéo) est prolongé par
 *        synthèse de texture par pavés (« image quilting ») : la marge est remplie de pavés copiés tels quels dans la
 *        bande de l'image proche du bord, aux mêmes hauteurs, chacun choisi pour raccorder avec ce qui est déjà posé
 *        (bord réel, pavés voisins), la couture entre deux pavés suivant le chemin de moindre différence. Le grain, le
 *        contraste et les couleurs sont ceux de l'original ; jamais un étirement, un flou ni un miroir.
 *  - Les éléments posés sur le fond (titres, cadres, listes, personnage 3D) sont regroupés par proximité ; un groupe
 *    qui occupe presque toute la largeur (tableau, bandeau) est dessiné avec le fond mais sans entrer dans la
 *    synthèse des marges. Selon large_ecart : les groupes collés à un bord suivent le nouveau bord (1, défaut : un décor
 *    contre le mur reste contre le mur), ou tout s'écarte du centre proportionnellement (2), ou rien ne bouge (0).
 *  - Les vidéos (24 bits) restent en 4:3 ; une image sans primitives (écran de chargement posé en mémoire vidéo) est
 *    seulement prolongée sur les côtés.
 * Coût : une image par changement d'image du jeu (l'image gardée est réutilisée tant que le jeu n'en montre pas une
 * autre) ; rendu sur tous les cœurs (gpu.c), synthèse des marges (par bandes) et conversion aussi. Le fond de base
 * prolongé (carreaux ajoutés, marges synthétisées : la partie chère) est gardé avec l'empreinte de ce qui le produit
 * (primitives du fond de base, mémoire vidéo hors des deux images du jeu) et repris tel quel tant qu'elle ne change
 * pas : dans un menu, seuls les éléments (TV animée, personnage qui tourne, curseur, textes qui clignotent) sont
 * redessinés à chaque image. */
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

int large_on = 0, large_ecart = 1;   /* coupé par défaut tant que les pavés se voient sur certains fonds */

#define SENT 0x7c1f                   /* pixel pas encore dessiné (magenta pur : rarissime dans le jeu, et seulement
                                       * remplacé par la synthèse ou par son voisin) */
#define KB 40                         /* largeur (pixels d'origine) de la bande de l'image, au bord, où sont pris les pavés */
#define QB 16                         /* côté d'un pavé (pixels d'origine) */
#define QR 4                          /* un pavé est pris à au plus QR lignes de la hauteur où il est posé */

static u16 *wb; static int wb_S;                     /* tampon de rendu : (1024 x 512) x S² comme gpu_hvram */
static u16 *wbg; static u64 bg_hash; static int bg_rows, bg_cols;   /* fond de base + marges de l'image précédente, et leur empreinte */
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

/* ------------------------------------------------------------------ empreintes */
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
/* empreinte de la mémoire vidéo là où les primitives données lisent leurs textures et palettes (pages de 64 x 256
 * mots, lignes de palette) : le reste (images du jeu, textures des éléments animés) ne change pas le fond de base */
static u64 vram_hash(const u16 *vr, const Prim *l, int n, u64 hs) {
    u8 pg[32] = { 0 }, cl[512] = { 0 };
    for (int i = 0; i < n; i++) {
        const RState *s = &l[i].st; if (!l[i].textured || l[i].kind > 1) continue;
        int px = (s->pg_x >> 6) & 15, py = (s->pg_y >> 8) & 1, np = s->pg_depth >= 2 ? 4 : s->pg_depth == 1 ? 2 : 1;   /* 256 texels = 1, 2 ou 4 pages */
        for (int k = 0; k < np && px + k < 16; k++) pg[py * 16 + px + k] = 1;
        if (s->pg_depth < 2) cl[s->clut_y & 511] = 1;
    }
    for (int p = 0; p < 32; p++) if (pg[p]) { int x0 = (p & 15) * 64, y0 = (p >> 4) * 256; for (int y = y0; y < y0 + 256; y++) hs = fnv(vr + (size_t)y * 1024 + x0, 128, hs); }
    for (int y = 0; y < 512; y++) if (cl[y]) hs = fnv(vr + (size_t)y * 1024, 2048, hs);
    return hs;
}
static inline u32 hsh(u32 x, u32 y) { u32 h = x * 0x8da6b343u ^ y * 0xd8163841u; h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12; h *= 0x297a2d39u; h ^= h >> 15; return h; }

/* ------------------------------------------------------------------ synthèse des marges par pavés (image quilting)
 * Tout se passe dans wb, à l'échelle S. Pour choisir les pavés, une image réduite à l'échelle 1 (lo : couleur moyenne
 * du bloc S x S de chaque pixel d'origine) suffit ; la pose et les coutures se font à l'échelle S, pixel par pixel.
 * own : ce qu'est chaque pixel d'origine de l'image large : 0 réel ou déjà posé par le rendu (jamais réécrit),
 * 1 synthétisé (une couture peut le remplacer), 255 vide (SENT). */
static u8 *lo, *own; static size_t lo_cap; static int lo_W, lo_H, lo_S, q_M, q_w, q_KB = KB;   /* q_KB : largeur de la bande source */
static inline void rgb8(u16 c, int *o) { o[0] = (c & 31) << 3; o[1] = ((c >> 5) & 31) << 3; o[2] = ((c >> 10) & 31) << 3; }

static void lo_cell(int x, int y) {                  /* recalcule lo / own du pixel d'origine (x, y) depuis wb */
    int S = lo_S, st = 1024 * S, r = 0, g = 0, b = 0, n = 0;
    for (int j = 0; j < S; j++) { const u16 *row = wb + (size_t)(y * S + j) * st + (size_t)x * S; for (int i = 0; i < S; i++) { u16 c = row[i] & 0x7fff; if (c == SENT) continue; r += c & 31; g += (c >> 5) & 31; b += (c >> 10) & 31; n++; } }
    u8 *o = lo + ((size_t)y * lo_W + x) * 3; size_t k = (size_t)y * lo_W + x;
    if (!n) { o[0] = o[1] = o[2] = 0; own[k] = 255; return; }
    o[0] = (u8)(r * 8 / n); o[1] = (u8)(g * 8 / n); o[2] = (u8)(b * 8 / n);
    if (own[k] == 255) own[k] = 0;
}

/* lignes trop basses pour des pavés : le pixel du bord répété (rare : filets de quelques lignes) */
static void flat_rows(int side, int ya, int yb) {
    int S = lo_S, st = 1024 * S, M = q_M, w = q_w;
    for (int Y = ya * S; Y < yb * S; Y++) {
        u16 *row = wb + (size_t)Y * st; u16 c = row[side ? (M + w) * S - 1 : M * S];
        if ((c & 0x7fff) == SENT) c = 0;
        if (side) { for (int X = (M + w) * S; X < lo_W * S; X++) if ((row[X] & 0x7fff) == SENT) row[X] = c; }
        else for (int X = 0; X < M * S; X++) if ((row[X] & 0x7fff) == SENT) row[X] = c;
    }
    for (int y = ya; y < yb; y++) for (int x = side ? M + w : 0; x < (side ? lo_W : M); x++) { lo_cell(x, y); if (own[(size_t)y * lo_W + x] == 0) own[(size_t)y * lo_W + x] = 1; }
}

/* couture de moindre différence dans un recouvrement : diff[j * nx + i] (j le long du chemin, nx travers) ; seam[j] */
static void seam_cut(const int *diff, int nj, int nx, int *seam, int *E) {
    for (int i = 0; i < nx; i++) E[i] = diff[i];
    for (int j = 1; j < nj; j++) for (int i = 0; i < nx; i++) {
        int m = E[(j - 1) * nx + i];
        if (i > 0 && E[(j - 1) * nx + i - 1] < m) m = E[(j - 1) * nx + i - 1];
        if (i + 1 < nx && E[(j - 1) * nx + i + 1] < m) m = E[(j - 1) * nx + i + 1];
        E[j * nx + i] = diff[j * nx + i] + m;
    }
    int best = 0; for (int i = 1; i < nx; i++) if (E[(nj - 1) * nx + i] < E[(nj - 1) * nx + best]) best = i;
    seam[nj - 1] = best;
    for (int j = nj - 1; j > 0; j--) {
        int i = seam[j], m = i;
        if (i > 0 && E[(j - 1) * nx + i - 1] < E[(j - 1) * nx + m]) m = i - 1;
        if (i + 1 < nx && E[(j - 1) * nx + i + 1] < E[(j - 1) * nx + m]) m = i + 1;
        seam[j - 1] = m;
    }
}

/* un pavé : choix dans la bande source, pose avec coutures. side 0 : marge gauche (le pavé est posé de la droite vers
 * la gauche, son recouvrement connu est à droite) ; 1 : marge droite. (tx0, ty0) coin du pavé posé (pixels d'origine
 * de l'image large, tx0 peut déborder du tampon), bw x bh sa taille, o le recouvrement ; sx0.. la bande source. */
static void quilt_block(int side, int tx0, int ty0, int bw, int bh, int o, int sxa, int sxb, int sya, int syb, int top_known, int seed, int *tmp) {
    int S = lo_S, W = lo_W, st = 1024 * S;
    /* 1. choix : différence quadratique moyenne sur les pixels connus du pavé cible (échelle 1), plus une préférence
     *    pour les pavés proches du bord et de la même hauteur ; au hasard parmi les presque meilleurs (pas de répétition) */
    int nbest = 0, cap = (sxb - sxa + 1) * (syb - sya + 1); if (cap < 1) return;
    int *cand = tmp; double *cost = (double *)(tmp + cap * 2); double cmin = 1e30;
    for (int sy = sya; sy <= syb; sy++) for (int sx = sxa; sx <= sxb; sx += 2) {   /* une colonne sur deux : assez de choix, deux fois moins cher */
        double s2 = 0, pen = 1.5 * (side ? sxb - sx : sx - sxa) + 2.0 * abs(sy - ty0), lim = (cmin * 1.15 + 1 - pen) * bw * bh; int n = 0;
        if (lim < 0) { cand[nbest * 2] = sx; cand[nbest * 2 + 1] = sy; cost[nbest++] = 1e30; continue; }   /* la préférence seule le disqualifie */
        for (int j = 0; j < bh && s2 <= lim; j++) {                    /* abandon dès que la différence dépasse les meilleurs */
            int ty = ty0 + j; if (ty < 0 || ty >= lo_H) continue;
            for (int i = 0; i < bw; i++) {
                int tx = tx0 + i; if (tx < 0 || tx >= W) continue;
                size_t kt = (size_t)ty * W + tx, ks = (size_t)(sy + j) * W + sx + i;
                if (own[kt] == 255 || own[ks] == 255) continue;
                int d0 = lo[kt * 3] - lo[ks * 3], d1 = lo[kt * 3 + 1] - lo[ks * 3 + 1], d2 = lo[kt * 3 + 2] - lo[ks * 3 + 2];
                s2 += d0 * d0 + d1 * d1 + d2 * d2; n++;
            }
        }
        double c = s2 > lim ? 1e30 : (n ? s2 / n : 0) + pen;
        cand[nbest * 2] = sx; cand[nbest * 2 + 1] = sy; cost[nbest] = c; nbest++;
        if (c < cmin) cmin = c;
    }
    int nok = 0; for (int k = 0; k < nbest; k++) if (cost[k] <= cmin * 1.15 + 1) nok++;
    int pick = (int)(hsh((u32)seed, (u32)(tx0 * 977 + ty0)) % (u32)nok), sx = 0, sy = 0;
    for (int k = 0; k < nbest; k++) if (cost[k] <= cmin * 1.15 + 1 && pick-- == 0) { sx = cand[k * 2]; sy = cand[k * 2 + 1]; break; }
    /* 2. coutures (échelle S) : à travers le recouvrement latéral (colonnes connues du côté de l'image) et le
     *    recouvrement du haut, chemin de moindre différence entre ce qui est là et le pavé ; les pixels réels (own 0)
     *    ne sont jamais remplacés */
    int BW = bw * S, BH = bh * S, O = o * S;
    int *diff = tmp, *E = tmp + BW * BH, *seamv = E + BW * BH, *seamh = seamv + BH;   /* tmp : assez grand (voir l'appelant) */
    int lat = 0;                                      /* recouvrement latéral : colonnes [lx0, lx0 + O) du pavé */
    int lx0 = side ? 0 : BW - O;
    if (o > 0) {
        int kn = 1;                                   /* connu et synthétisé (couture possible) ? sinon pas de pose là */
        for (int j = 0; j < bh && kn; j++) { int ty = ty0 + j; if (ty < 0 || ty >= lo_H) continue; for (int i = 0; i < o; i++) { int tx = tx0 + lx0 / S + i; if (tx < 0 || tx >= W || own[(size_t)ty * W + tx] != 1) { kn = 0; break; } } }
        lat = kn;
    }
    if (lat) {
        for (int J = 0; J < BH; J++) for (int I = 0; I < O; I++) {
            int TY = ty0 * S + J, TX = (tx0 * S + lx0 + I);
            int a[3], b[3]; rgb8(wb[(size_t)TY * st + TX], a); rgb8(wb[(size_t)(sy * S + J) * st + sx * S + lx0 + I], b);
            diff[J * O + I] = (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
        }
        seam_cut(diff, BH, O, seamv, E);
    }
    int topc = 0;                                     /* recouvrement du haut : lignes [0, O) du pavé */
    if (top_known && o > 0) {
        int kn = 1;
        for (int i = 0; i < bw && kn; i++) { int tx = tx0 + i; if (tx < 0 || tx >= W) continue; for (int j = 0; j < o; j++) { int ty = ty0 + j; if (ty < 0 || ty >= lo_H || own[(size_t)ty * W + tx] != 1) { kn = 0; break; } } }
        topc = kn;
        if (topc) {
            for (int I = 0; I < BW; I++) for (int J = 0; J < O; J++) {
                int TY = ty0 * S + J, TX = tx0 * S + I;
                if (TX < 0 || TX >= W * S) { diff[I * O + J] = 0; continue; }
                int a[3], b[3]; rgb8(wb[(size_t)TY * st + TX], a); rgb8(wb[(size_t)(sy * S + J) * st + sx * S + I], b);
                diff[I * O + J] = (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]);
            }
            seam_cut(diff, BW, O, seamh, E);
        }
    }
    /* 3. pose */
    for (int J = 0; J < BH; J++) {
        int TY = ty0 * S + J; if (TY < 0 || TY >= lo_H * S) continue;
        u16 *trow = wb + (size_t)TY * st; const u16 *srow = wb + (size_t)(sy * S + J) * st + sx * S;
        for (int I = 0; I < BW; I++) {
            int TX = tx0 * S + I; if (TX < 0 || TX >= W * S) continue;
            u8 ow = own[(size_t)(TY / S) * W + TX / S];
            if (ow == 0) continue;                                        /* réel : jamais touché */
            if (ow == 1) {                                                /* déjà synthétisé : seulement du bon côté des coutures */
                int keep = 0;
                if (lat && I >= lx0 && I < lx0 + O) { int i = I - lx0; if (side ? i <= seamv[J] : i >= seamv[J]) keep = 1; }
                if (topc && J < O && J <= seamh[I]) keep = 1;
                if (!lat && I >= lx0 && I < lx0 + O && o > 0) keep = 1;  /* recouvrement non couturable : on ne repasse pas dessus */
                if (keep) continue;
            }
            u16 c = srow[I]; if ((c & 0x7fff) == SENT) continue;
            trow[TX] = c;
        }
    }
    for (int j = 0; j < bh; j++) { int ty = ty0 + j; if (ty < 0 || ty >= lo_H) continue; for (int i = 0; i < bw; i++) { int tx = tx0 + i; if (tx < 0 || tx >= W) continue; size_t k = (size_t)ty * W + tx; if (own[k] == 0) continue; lo_cell(tx, ty); if (own[k] != 255) own[k] = 1; } }
}

/* une bande de lignes [ya, yb) dont la marge d'un côté est vide : remplie de pavés, de l'image vers l'extérieur */
static void quilt_run(int side, int ya, int yb, int *tmp) {
    int M = q_M, w = q_w, W = lo_W, Hs = yb - ya;
    int b = Hs < QB ? Hs : QB, o = b / 2 < 2 ? 2 : b / 2;   /* grand recouvrement : raccords mieux choisis, coutures cachées */
    if (b < 6) { flat_rows(side, ya, yb); return; }
    int KBw = q_KB < w ? q_KB : w; if (b > KBw) { b = KBw; o = b / 2 < 2 ? 2 : b / 2; }
    if (b < 6) { flat_rows(side, ya, yb); return; }
    int s = b - o, bx0 = side ? M + w - KBw : M;
    int ncol = (M + s - 1) / s, nrow = Hs <= b ? 1 : (Hs - b + s - 1) / s + 1;
    for (int r = 0; r < nrow; r++) {
        int ty = ya + r * s; if (ty + b > yb) ty = yb - b;
        int up = r == 0 && ya >= o ? o : 0;          /* première rangée : le pavé englobe o lignes connues au-dessus (raccord) */
        int ty0 = ty - up, bh = b + up;
        int sya = ya - up, syb = yb - bh; if (syb < sya) syb = sya;
        if (ty0 - QR > sya) sya = ty0 - QR; if (ty0 + QR < syb) syb = ty0 + QR;
        if (sya < 0) sya = 0; if (syb + bh > lo_H) syb = lo_H - bh; if (syb < sya) syb = sya;
        for (int c = 0; c < ncol; c++) {
            int tx0 = side ? M + w - o + c * s : M + o - c * s - b;
            quilt_block(side, tx0, ty0, b, bh, o, bx0, bx0 + KBw - b, sya, syb, r > 0 || up > 0, side * 7919 + r * 131 + c, tmp);
        }
    }
    (void)W;
}

/* toutes les bandes vides des deux marges, en parallèle (bandes indépendantes) */
static struct { int side, ya, yb; } runs[256]; static int nruns;
static void quilt_part(int t, int N) {
    size_t need = (size_t)(QB + QB / 2) * (QB + QB / 2) * lo_S * lo_S * 2 + 2 * (QB + QB) * lo_S + 8 + (size_t)(KB + 1) * (2 * QR + 1) * 4;
    int *tmp = malloc(need * sizeof(int)); if (!tmp) return;
    for (int k = t; k < nruns; k += N) quilt_run(runs[k].side, runs[k].ya, runs[k].yb, tmp);
    free(tmp);
}
static void synth_margins(int S, int M, int w, int h, int Wd, int kb) {
    lo_S = S; lo_W = Wd; lo_H = h; q_M = M; q_w = w; q_KB = kb;
    size_t n = (size_t)Wd * h;
    if (n > lo_cap) { free(lo); free(own); lo = malloc(n * 3); own = malloc(n); lo_cap = lo && own ? n : 0; if (!lo_cap) return; }
    memset(own, 255, n);
    for (int y = 0; y < h; y++) for (int x = 0; x < Wd; x++) lo_cell(x, y);
    nruns = 0;
    int st = 1024 * S;
    /* sur une ligne à prolonger, la colonne de l'image collée au bord est parfois le texel de bordure du sprite coupé
     * (filet noir invisible sur un téléviseur) : si elle tranche avec les deux colonnes suivantes, elle est refaite aussi */
    for (int side = 0; side < 2; side++) {
        int X = side ? (M + w) * S : M * S - 1, x0 = side ? M + w - 1 : M, d = side ? -1 : 1, y = 0;
        while (y < h) {                                /* bande à prolonger [ya, yb) : décision à la majorité de ses lignes */
            while (y < h && (wb[(size_t)(y * S) * st + X] & 0x7fff) != SENT) y++;
            int ya = y, nt = 0, nv = 0; while (y < h && (wb[(size_t)(y * S) * st + X] & 0x7fff) == SENT) y++;
            for (int yy = ya; yy < y; yy++) {
                size_t k0 = (size_t)yy * Wd + x0, k1 = k0 + d, k2 = k1 + d;
                if (own[k0] == 255 || own[k1] == 255 || own[k2] == 255) continue;
                int l0 = lo[k0 * 3] * 3 + lo[k0 * 3 + 1] * 6 + lo[k0 * 3 + 2], l1 = lo[k1 * 3] * 3 + lo[k1 * 3 + 1] * 6 + lo[k1 * 3 + 2], l2 = lo[k2 * 3] * 3 + lo[k2 * 3 + 1] * 6 + lo[k2 * 3 + 2];
                nv++; nt += abs(l0 - l1) > 30 * 10 && abs(l1 - l2) < 15 * 10;
            }
            if (nv && nt * 3 >= nv) for (int yy = ya; yy < y; yy++) {
                for (int j = 0; j < S; j++) for (int i = 0; i < S; i++) wb[(size_t)(yy * S + j) * st + (size_t)x0 * S + i] = SENT;
                own[(size_t)yy * Wd + x0] = 255;
            }
        }
    }
    for (int side = 0; side < 2; side++) {
        int X = side ? (M + w) * S : M * S - 1, y = 0;
        while (y < h) {
            while (y < h && (wb[(size_t)(y * S) * st + X] & 0x7fff) != SENT) y++;
            int ya = y; while (y < h && (wb[(size_t)(y * S) * st + X] & 0x7fff) == SENT) y++;
            if (y > ya && nruns < 256) { runs[nruns].side = side; runs[nruns].ya = ya; runs[nruns].yb = y; nruns++; }
        }
    }
    if (nruns) gpu_parallel(quilt_part);
    /* filet de sécurité : un pixel de marge resté vide prend son voisin du côté de l'image (noir si la ligne est vide) */
    for (int Y = 0; Y < h * S; Y++) {
        u16 *row = wb + (size_t)Y * st;
        for (int X = M * S - 1; X >= 0; X--) if ((row[X] & 0x7fff) == SENT) row[X] = X + 1 < M * S ? row[X + 1] : (row[M * S] & 0x7fff) == SENT ? 0 : row[M * S];
        for (int X = (M + w) * S; X < Wd * S; X++) if ((row[X] & 0x7fff) == SENT) row[X] = X > (M + w) * S ? row[X - 1] : (row[X - 1] & 0x7fff) == SENT ? 0 : row[X - 1];
    }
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

enum { C_FG, C_BG, C_DROP, C_MID };   /* élément ; fond de base (produit les marges) ; invisible ; fond sans effet sur les marges */

/* ------------------------------------------------------------------ l'image, à partir des primitives */
static int wide_prims(const Prim *rp, int n, int ox, int oy, int w, int h, int M, int S, const u16 *vr) {
    int Wd = w + 2 * M;
    if (meta_cap < n) { free(cls); free(uf); free(grp); free(tk); cls = malloc(sizeof *cls * n); uf = malloc(sizeof *uf * n); grp = malloc(sizeof *grp * n); tk = malloc(sizeof *tk * n); meta_cap = n; }
    if (!cls || !uf || !grp || !tk) { meta_cap = 0; return 0; }
    Box *bx = malloc(sizeof *bx * n); if (!bx) return 0;
    /* boîtes en pixels d'écran ; clés de carreau ; hors de l'écran 4:3 = invisible dans le jeu : jamais montré */
    for (int i = 0; i < n; i++) {
        bx[i] = pbox(&rp[i]); bx[i].x0 -= ox; bx[i].x1 -= ox; bx[i].y0 -= oy; bx[i].y1 -= oy; tk[i] = tile_key(&rp[i], bx[i]); cls[i] = C_FG; uf[i] = i; grp[i] = -1;
        if (bx[i].x1 <= 0 || bx[i].x0 >= w || bx[i].y1 <= 0 || bx[i].y0 >= h) cls[i] = C_DROP;
    }
    /* 1. familles de carreaux : même clé, au moins 4 primitives (2 quadrilatères), en grille, sur au moins la moitié
     *    de la largeur, touchant un bord : fond à répéter */
    int ng = 0;
    for (int i = 0; i < n; i++) {
        if (!tk[i] || grp[i] >= 0 || cls[i] == C_DROP) continue;
        int bw = bx[i].x1 - bx[i].x0, bh = bx[i].y1 - bx[i].y0, cnt = 0, minx = bx[i].x0, maxx = bx[i].x0, miny = bx[i].y0, maxy = bx[i].y0, grid = 1, ndx = 1;
        if (bw < 8 || bh < 8) continue;
        for (int j = i; j < n; j++) if (tk[j] == tk[i] && cls[j] != C_DROP) {
            cnt++; int dx = bx[j].x0 - bx[i].x0, dy = bx[j].y0 - bx[i].y0;
            if (dx % bw || dy % bh) grid = 0;
            if (bx[j].x0 < minx) minx = bx[j].x0; if (bx[j].x0 > maxx) maxx = bx[j].x0; if (bx[j].y0 < miny) miny = bx[j].y0; if (bx[j].y0 > maxy) maxy = bx[j].y0;
        }
        if (maxx > minx) ndx = 2;
        int wide = maxx + bw - minx >= w / 2, edge = minx <= 1 || maxx + bw >= w - 1;
        if (cnt < 4 || ndx < 2 || !grid || !wide || !edge) continue;
        for (int j = i; j < n; j++) if (tk[j] == tk[i] && cls[j] != C_DROP) { grp[j] = ng; cls[j] = C_BG; }
        ng++;
    }
    /* 2. aplats et dégradés sans texture touchant un bord (fondu, bandeau de couleur) : étendus ; remplissages : fond */
    for (int i = 0; i < n; i++) {
        const Prim *p = &rp[i];
        if (cls[i] == C_DROP) continue;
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
    /* 4. le reste : groupes par proximité (boîtes à 1 pixel près) ; un groupe presque pleine largeur fait partie du
     *    fond : ses membres qui touchent un bord sont du fond de base (prolongés), les autres (TV, panneaux, titres,
     *    personnage) sont dessinés après les marges et n'y entrent pas */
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
    for (int i = 0; i < n; i++) if (cls[i] == C_FG && cd[uf_find(i)] == 1 << 30) cls[i] = bx[i].x0 <= 1 || bx[i].x1 >= w - 1 ? C_BG : C_MID;
    static int dbg = -1; if (dbg < 0) dbg = getenv("LARGE_DEBUG") != 0;
    if (dbg) {                                         /* mise au point : classes et déplacements */
        static int once; if (!once++) for (int i = 0; i < n; i++) fprintf(stderr, "%3d k%d tex%d semi%d box=(%d,%d)-(%d,%d) cls=%d grp=%d d=%d\n", i, rp[i].kind, rp[i].textured, rp[i].semi, bx[i].x0, bx[i].y0, bx[i].x1, bx[i].y1, cls[i], grp[i], cls[i] == C_FG ? cd[uf_find(i)] : 0);
    }
    /* 5. copie de travail : coordonnées du tampon (écran x -> M + x, y -> y), déplacements, zone de dessin coupée à
     *    l'écran 4:3 (sauf les extensions) ; carreaux ajoutés juste après leur original. Trois listes : fond de base
     *    wk[0..nb), fond sans effet sur les marges wk[nb..nb+nm), éléments wk[nb+nm..) */
    int need = n + 16;
    for (int i = 0; i < n; i++) if (grp[i] >= 0) need += 2 * (M / (bx[i].x1 - bx[i].x0) + 2);
    if (wk_cap < need) { free(wk); wk = malloc(sizeof *wk * need); wk_cap = wk ? need : 0; if (!wk) { free(bx); free(cb); free(cd); return 0; } }
    int nb = 0, nm = 0, nfg = 0;
    /* images du fond (pas des carreaux) coupées par un bord de l'écran : sur leurs lignes, la marge de ce côté continue
     * l'image plutôt que les carreaux qu'elle recouvre (porte sombre en haut à droite du garage, sol de neige) */
    struct { int side, y0, y1; } cut[64]; int ncut = 0;
    for (int pass = 0; pass < 3; pass++) for (int i = 0; i < n; i++) {
        int want = pass == 0 ? C_BG : pass == 1 ? C_MID : C_FG;
        if (cls[i] != want) continue;
        Prim q = rp[i];
        int d = cls[i] == C_FG ? cd[uf_find(i)] : 0;
        shift(&q, M - ox + d, -oy);
        /* zone de dessin : l'écran 4:3 (déplacé de d pour un élément déplacé), sauf une primitive qui chevauche
         * l'ancien bord de plus d'un pixel : sa partie cachée (le reste d'un sprite coupé par l'écran) est montrée */
        int crossl = bx[i].x0 < -1 && bx[i].x1 > 1, crossr = bx[i].x1 > w + 1 && bx[i].x0 < w - 1;
        if (!crossl && q.st.cx1 < M + d) q.st.cx1 = M + d; if (!crossr && q.st.cx2 > M + w - 1 + d) q.st.cx2 = M + w - 1 + d;
        if (crossl) q.st.cx1 = 0; if (crossr) q.st.cx2 = Wd - 1;
        if (q.st.cy1 < 0) q.st.cy1 = 0; if (q.st.cy2 > h - 1) q.st.cy2 = h - 1;
        if (cls[i] == C_BG && q.kind == 0 && !q.textured && grp[i] < 0) {   /* aplat / dégradé : sommets du bord poussés */
            int l = bx[i].x0 <= 1, r = bx[i].x1 >= w - 1;
            for (int k = 0; k < 3; k++) {
                if (l && q.v[k].x <= M + 1) { q.v[k].x = 0; q.v[k].fx = 0; }
                if (r && q.v[k].x >= M + w - 2) { q.v[k].x = Wd; q.v[k].fx = Wd * FP; }
            }
            if (!gpu_tri_setup(&q)) continue;
            if (l) q.st.cx1 = 0; if (r) q.st.cx2 = Wd - 1;
        } else if (cls[i] == C_BG && q.kind == 1 && !q.textured) {
            int l = bx[i].x0 <= 1, r = bx[i].x1 >= w - 1;
            if (l) { q.w += q.v[0].x; q.v[0].x = 0; q.v[0].fx = 0; q.st.cx1 = 0; }
            if (r) { q.w = Wd - q.v[0].x; q.st.cx2 = Wd - 1; }
        } else if (cls[i] == C_BG && q.kind == 2) { q.st.cx1 = 0; q.st.cx2 = Wd - 1; }   /* remplissage : la marge reste vide (il ne couvre que l'écran) */
        clipclamp(&q);
        wk[pass == 0 ? nb++ : pass == 1 ? nb + nm++ : nb + nm + nfg++] = q;
        if (cls[i] == C_BG && q.textured && !q.semi && q.kind <= 1 && grp[i] < 0 && ncut < 64) {
            if (bx[i].x0 <= 1 && !crossl) { cut[ncut].side = 0; cut[ncut].y0 = bx[i].y0; cut[ncut].y1 = bx[i].y1; ncut++; }
            if (bx[i].x1 >= w - 1 && !crossr && ncut < 64) { cut[ncut].side = 1; cut[ncut].y0 = bx[i].y0; cut[ncut].y1 = bx[i].y1; ncut++; }
        }
        if (grp[i] >= 0) {                             /* carreau : répété vers le bord qu'il touche s'il est le dernier de sa ligne */
            int bw = bx[i].x1 - bx[i].x0, hasl = 0, hasr = 0;
            for (int j = 0; j < n; j++) if (j != i && grp[j] == grp[i] && bx[j].y0 == bx[i].y0) { if (bx[j].x0 == bx[i].x0 - bw) hasl = 1; if (bx[j].x0 == bx[i].x0 + bw) hasr = 1; }
            for (int k = 1; !hasl && bx[i].x0 - k * bw + bw > -M && nb < need; k++) { Prim c = q; shift(&c, -k * bw, 0); c.st.cx1 = 0; c.st.cx2 = Wd - 1; clipclamp(&c); wk[nb++] = c; }
            for (int k = 1; !hasr && bx[i].x0 + k * bw < w + M && nb < need; k++) { Prim c = q; shift(&c, k * bw, 0); c.st.cx1 = 0; c.st.cx2 = Wd - 1; clipclamp(&c); wk[nb++] = c; }
        }
    }
    free(bx); free(cb); free(cd);
    /* 6. rendu : fond de base, marges (carreaux déjà posés, le reste synthétisé), puis le fond sans effet sur les marges
     * et les éléments. Le fond de base prolongé est la partie chère et ne change presque jamais d'une image à l'autre
     * dans un menu : il est gardé avec l'empreinte de ce qui le produit et repris tel quel tant qu'elle tient */
    int st = 1024 * S; double t0 = now_ms();
    u64 hh = 0xcbf29ce484222325ull ^ (u64)nb << 32 ^ (u64)ncut << 48 ^ (u64)(S | M << 4 | w << 14 | h << 24);
    for (int i = 0; i < nb; i++) hh = prim_hash(&wk[i], hh);
    hh = fnv(cut, sizeof *cut * ncut, hh); hh = vram_hash(vr, wk, nb, hh);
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
        synth_margins(S, M, w, h, Wd, KB);
        if (!wbg || bg_rows * (size_t)bg_cols < (size_t)h * S * Wd * S) { free(wbg); wbg = malloc((size_t)h * S * rowb); }
        if (wbg) { for (int Y = 0; Y < h * S; Y++) memcpy(wbg + (size_t)Y * Wd * S, wb + (size_t)Y * st, rowb); bg_hash = hh; }
        bg_rows = wbg ? h * S : 0; bg_cols = Wd * S;
        ph[2] += now_ms() - t0; t0 = now_ms();
    } else {
        for (int Y = 0; Y < h * S; Y++) memcpy(wb + (size_t)Y * st, wbg + (size_t)Y * Wd * S, rowb);   /* fond repris */
        ph[0] += now_ms() - t0; t0 = now_ms();
    }
    gpu_render_into(wk + nb, nm + nfg, wb, vr);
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
    synth_margins(S, M, w, h, Wd, 12);   /* sans primitives on ignore ce qui est fond ou élément : bande étroite, au ras du bord */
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
