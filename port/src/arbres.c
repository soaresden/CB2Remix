/* Arbres redessinés (voir arbres.h). Le générateur part des texels de la texture d'origine (lus dans la mémoire vidéo du
 * joueur) : la palette est triée en aiguilles (du sombre au clair), neige et tronc ; la silhouette est celle de la
 * texture (bord lissé en courbe, sans escalier, puis frangé d'aiguilles) ; l'intérieur est peint d'aiguilles (coups de
 * pinceau courts, qui tombent du tronc vers l'extérieur comme les branches d'un sapin), de la couleur que la texture
 * montre à cet endroit (interpolée entre texels : plus de grille), puis la neige est posée en paquets ronds là où la
 * texture en a (dessus clair, dessous gris, ombre portée sur les aiguilles au-dessous), et le tronc est écorcé de
 * stries verticales. Tout est entier et reproductible (graine) ; l'image fine (4 points par texel) est réduite en
 * 2 et 1 point par texel pour les arbres petits à l'écran (pas de scintillement). */
#include "arbres.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef unsigned short u16;
typedef unsigned char u8;

int arbres_find(unsigned sum, int w, int h) {
    for (int i = 0; i < arbres_nrecettes; i++) if (arbres_recettes[i].sum == sum && arbres_recettes[i].w == w && arbres_recettes[i].h == h) return i;
    return -1;
}
unsigned arbres_sum(const u16 *tex, int w, int h) {
    unsigned f = 2166136261u;
    for (int i = 0; i < w * h; i++) f = (f ^ tex[i]) * 16777619u;
    return f;
}

/* ---- hasard reproductible (xorshift) */
static unsigned rs;
static inline unsigned rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static inline float frnd(void) { return (rnd() >> 8) * (1.0f / 16777216.0f); }

#define R(c) ((c) & 31)
#define G(c) (((c) >> 5) & 31)
#define B(c) (((c) >> 10) & 31)
static inline int lum(u16 c) { return (R(c) * 3 + G(c) * 6 + B(c)) / 10; }
static inline u16 pack(int r, int g, int b) { u16 c = (u16)((r & 31) | (g & 31) << 5 | (b & 31) << 10); return c ? c : 0x8000; }   /* noir opaque : 0x8000 (0 = transparent) */

/* classes des couleurs de la palette : 1 aiguilles, 2 neige, 3 tronc */
static int classe(u16 c) {
    int r = R(c), g = G(c), b = B(c), mn = r < g ? (r < b ? r : b) : (g < b ? g : b), mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
    if (!c) return 0;
    if (mn >= 18 && mx - mn <= 4) return 2;
    if (r > g && g >= b && r - b >= 3) return 3;
    return 1;
}

typedef struct {
    const u16 *tex; int w, h, F, W, H;
    u16 *col; u8 *in;                 /* image fine : couleur, et 1 si dans la silhouette lissée */
    u8 *cls;                          /* classe de chaque texel */
    u16 aig[16]; int naig;            /* couleurs des aiguilles, du sombre au clair */
    u16 nei[4]; int nnei;             /* couleurs de la neige, de la plus claire à la plus grise */
    u16 trc[4]; int ntrc;             /* couleurs du tronc, du clair au sombre */
    int cx;                           /* axe du tronc (colonne, en texels) */
} Gen;

static inline int tcls0(const Gen *g, int x, int y) { return x < 0 || y < 0 || x >= g->w || y >= g->h ? 0 : g->cls[y * g->w + x]; }
static inline int tcls(const Gen *g, int x, int y) { int c = tcls0(g, x, y); return c == 4 ? 0 : c; }   /* 4 : pointe isolée, hors silhouette */
static inline u16 ttex(const Gen *g, int x, int y) { return x < 0 || y < 0 || x >= g->w || y >= g->h ? 0 : g->tex[y * g->w + x]; }

/* alpha interpolé (bilinéaire) de la silhouette au point (x, y) en texels (centres des texels à n + 0,5) */
static float alpha_at(const Gen *g, float x, float y) {
    float fx = x - 0.5f, fy = y - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - x0, ay = fy - y0;
    float a00 = tcls(g, x0, y0) != 0, a10 = tcls(g, x0 + 1, y0) != 0, a01 = tcls(g, x0, y0 + 1) != 0, a11 = tcls(g, x0 + 1, y0 + 1) != 0;
    return (a00 * (1 - ax) + a10 * ax) * (1 - ay) + (a01 * (1 - ax) + a11 * ax) * ay;
}
/* luminance des aiguilles interpolée au point (x, y) : moyenne pondérée des texels opaques voisins (neige comptée
 * comme aiguilles claires, tronc ignoré) ; -1 si aucun */
static float lum_at(const Gen *g, float x, float y) {
    float fx = x - 0.5f, fy = y - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - x0, ay = fy - y0;
    float s = 0, sw = 0;
    for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) {
        int c = tcls(g, x0 + i, y0 + j); if (c == 0 || c == 3) continue;
        float w = (i ? ax : 1 - ax) * (j ? ay : 1 - ay);
        s += w * (c == 2 ? lum(g->aig[g->naig - 1]) : lum(ttex(g, x0 + i, y0 + j))); sw += w;
    }
    return sw > 0 ? s / sw : -1;
}
/* couleur d'aiguille de luminance l : la plus proche, tirée entre les deux voisines selon la position (tramage par coup) */
static u16 aig_col(const Gen *g, float l) {
    int i = 0; while (i + 1 < g->naig && lum(g->aig[i + 1]) <= l) i++;
    if (i + 1 < g->naig) { float l0 = lum(g->aig[i]), l1 = lum(g->aig[i + 1]); if (l1 > l0 && frnd() < (l - l0) / (l1 - l0)) i++; }
    return g->aig[i];
}
static inline void put(Gen *g, int X, int Y, u16 c) { if (X >= 0 && Y >= 0 && X < g->W && Y < g->H) { g->col[Y * g->W + X] = c; g->in[Y * g->W + X] = 1; } }
static inline u16 get(const Gen *g, int X, int Y) { return X >= 0 && Y >= 0 && X < g->W && Y < g->H ? g->col[Y * g->W + X] : 0; }

/* un coup d'aiguille : segment de (x, y) en texels, longueur L points, direction (dx, dy) ; dehors (hors silhouette)
 * au plus `frange` points, et seulement en s'éloignant */
static void aiguille(Gen *g, float x, float y, float dx, float dy, float L, u16 c, int frange) {
    int F = g->F, out = 0; float px = x * F, py = y * F, n = L * 2;
    for (int k = 0; k <= (int)n; k++) {
        float X = px + dx * k / 2, Y = py + dy * k / 2;
        int iX = (int)floorf(X), iY = (int)floorf(Y);
        if (iX < 0 || iY < 0 || iX >= g->W || iY >= g->H) return;
        if (!g->in[iY * g->W + iX]) { if (++out > frange * 2) return; }
        put(g, iX, iY, c);
        if (fabsf(dx) > fabsf(dy)) put(g, iX, iY + 1, c); else put(g, iX + 1, iY, c);   /* deux points de large */
    }
}

/* ---- étapes */
static void palette(Gen *g) {
    u16 seen[256]; int n = 0;
    for (int i = 0; i < g->w * g->h; i++) {
        u16 c = g->tex[i]; int k = 0; if (!c) { g->cls[i] = 0; continue; }
        while (k < n && seen[k] != c) k++;
        if (k == n && n < 256) seen[n++] = c;
        g->cls[i] = (u8)classe(c);
    }
    g->naig = g->nnei = g->ntrc = 0;
    for (int k = 0; k < n; k++) {
        int cl = classe(seen[k]);
        if (cl == 1 && g->naig < 16) g->aig[g->naig++] = seen[k];
        else if (cl == 2 && g->nnei < 4) g->nei[g->nnei++] = seen[k];
        else if (cl == 3 && g->ntrc < 4) g->trc[g->ntrc++] = seen[k];
    }
    for (int a = 0; a < g->naig; a++) for (int b = a + 1; b < g->naig; b++) if (lum(g->aig[b]) < lum(g->aig[a])) { u16 t = g->aig[a]; g->aig[a] = g->aig[b]; g->aig[b] = t; }
    for (int a = 0; a < g->nnei; a++) for (int b = a + 1; b < g->nnei; b++) if (lum(g->nei[b]) > lum(g->nei[a])) { u16 t = g->nei[a]; g->nei[a] = g->nei[b]; g->nei[b] = t; }
    for (int a = 0; a < g->ntrc; a++) for (int b = a + 1; b < g->ntrc; b++) if (lum(g->trc[b]) > lum(g->trc[a])) { u16 t = g->trc[a]; g->trc[a] = g->trc[b]; g->trc[b] = t; }
    if (!g->naig) { g->aig[0] = g->nnei ? g->nei[g->nnei - 1] : g->ntrc ? g->trc[0] : 0x4210; g->naig = 1; }
    /* pointes isolées (texel opaque sans voisin direct opaque) : brindilles plutôt que carrés flottants */
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) {
        int i = y * g->w + x; if (g->cls[i] != 1 && g->cls[i] != 2) continue;
        if (!tcls0(g, x - 1, y) && !tcls0(g, x + 1, y) && !tcls0(g, x, y - 1) && !tcls0(g, x, y + 1)) g->cls[i] = 4;
    }
    /* axe du tronc : colonne moyenne des texels de tronc, sinon centre de gravité des texels opaques */
    long sx = 0, sn = 0;
    for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) if (g->cls[y * g->w + x] == 3) { sx += x; sn++; }
    if (!sn) for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) if (g->cls[y * g->w + x]) { sx += x; sn++; }
    g->cx = sn ? (int)(sx / sn) : g->w / 2;
}

/* silhouette lissée : bord à mi-chemin de l'alpha interpolé (courbes, plus d'escalier) ; fond : aiguilles sombres */
static void silhouette(Gen *g) {
    int F = g->F; u16 fond = g->aig[0];
    for (int Y = 0; Y < g->H; Y++) for (int X = 0; X < g->W; X++) {
        float x = (X + 0.5f) / F, y = (Y + 0.5f) / F;
        int in = alpha_at(g, x, y) >= 0.5f;
        g->in[Y * g->W + X] = (u8)in;
        if (!in) continue;
        /* fond : la couleur locale un cran plus sombre (les aiguilles du dessus donnent la vraie luminance) */
        float l = lum_at(g, x, y); u16 c = fond;
        if (l >= 0) { int i = 0; while (i + 1 < g->naig && lum(g->aig[i + 1]) <= l) i++; c = g->aig[i > 0 ? i - 1 : 0]; }
        g->col[Y * g->W + X] = c;
    }
}

/* aiguilles : coups courts tirés sur les texels opaques (aiguilles ou neige), du tronc vers l'extérieur et vers le bas */
static void aiguilles(Gen *g, const ArbreRecette *r) {
    int n = 0; for (int i = 0; i < g->w * g->h; i++) if (g->cls[i] == 1 || g->cls[i] == 2) n++;
    if (!n) return;
    int *idx = malloc(sizeof(int) * n); if (!idx) return;
    n = 0; for (int i = 0; i < g->w * g->h; i++) if (g->cls[i] == 1 || g->cls[i] == 2) idx[n++] = i;
    long coups = (long)n * r->dens; float L = r->aig * g->F / 4.0f;
    /* brindilles : des pointes isolées vers la masse la plus proche (3 coups, couleur du texel) */
    for (int ty = 0; ty < g->h; ty++) for (int tx = 0; tx < g->w; tx++) {
        if (g->cls[ty * g->w + tx] != 4) continue;
        float bx = 0, by = 0; int bn = 0;
        for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) if ((i || j) && tcls(g, tx + i, ty + j)) { float wgt = 1.f / (i * i + j * j); bx += wgt * i; by += wgt * j; bn++; }
        if (!bn) continue;
        float nrm = sqrtf(bx * bx + by * by); if (nrm < 1e-3f) continue; bx /= nrm; by /= nrm;
        u16 c = g->tex[ty * g->w + tx]; if (classe(c) == 2) c = g->nei[0];
        for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) if (i * i + j * j <= 1) put(g, tx * g->F + g->F / 2 + i, ty * g->F + g->F / 2 + j, c);   /* cœur de la pointe */
        for (int k = 0; k < 3; k++) {
            float jx = (frnd() - 0.5f) * 0.6f, jy = (frnd() - 0.5f) * 0.6f;
            aiguille(g, tx + 0.5f + jx, ty + 0.5f + jy, -bx + jx, -by + jy, 1.2f * g->F, c, 99);
            aiguille(g, tx + 0.5f + jx, ty + 0.5f + jy, bx, by, 1.2f * g->F, c, 99);
        }
    }
    for (long k = 0; k < coups; k++) {
        int i = idx[rnd() % n], tx = i % g->w, ty = i / g->w;
        float x = tx + frnd(), y = ty + frnd();
        float l = lum_at(g, x, y); if (l < 0) continue;
        u16 c = aig_col(g, l);
        float a;
        if (r->kind == 0) {               /* branche qui tombe : vers l'extérieur et le bas, pente 20°..70° */
            float side = x < g->cx ? -1.f : 1.f, t = (float)fabs(x - g->cx) / (g->w * 0.5f);
            a = 0.35f + 0.9f * frnd() + 0.3f * t; if (a > 1.5f) a = 1.5f;
            float dx = side * cosf(a), dy = sinf(a);
            aiguille(g, x, y, dx, dy, L * (0.6f + 0.8f * frnd()), c, r->frange);
        } else {                          /* haie : dans tous les sens, un peu vers le haut (pousses) */
            a = frnd() * 6.2831853f;
            aiguille(g, x, y, cosf(a), sinf(a) * 0.8f - 0.2f, L * (0.6f + 0.8f * frnd()), c, r->frange);
        }
    }
    free(idx);
}

/* alpha interpolé du masque de neige au point (x, y) en texels */
static float neige_at(const Gen *g, float x, float y) {
    float fx = x - 0.5f, fy = y - 0.5f; int x0 = (int)floorf(fx), y0 = (int)floorf(fy); float ax = fx - x0, ay = fy - y0;
    float a00 = tcls(g, x0, y0) == 2, a10 = tcls(g, x0 + 1, y0) == 2, a01 = tcls(g, x0, y0 + 1) == 2, a11 = tcls(g, x0 + 1, y0 + 1) == 2;
    return (a00 * (1 - ax) + a10 * ax) * (1 - ay) + (a01 * (1 - ax) + a11 * ax) * ay;
}
/* neige : les paquets de la texture, au bord lissé (masque interpolé) et bosselé (une bosse ronde par texel de neige,
 * centre tiré dans le texel) ; dessus clair, bas des paquets gris, ombre portée sur les aiguilles au-dessous */
static void neige(Gen *g, const ArbreRecette *r) {
    if (!g->nnei) return;
    int F = g->F, W = g->W, H = g->H; float rr = r->neige * F / 16.0f;
    u16 clair = g->nei[0], gris = g->nei[g->nnei > 1 ? 1 : 0], ombre = g->aig[0];
    u8 *sn = calloc((size_t)W * H, 1); if (!sn) return;
    for (int Y = 0; Y < H; Y++) for (int X = 0; X < W; X++) if (neige_at(g, (X + 0.5f) / F, (Y + 0.5f) / F) >= 0.5f) sn[(size_t)Y * W + X] = 1;
    for (int ty = 0; ty < g->h; ty++) for (int tx = 0; tx < g->w; tx++) {
        if (g->cls[ty * g->w + tx] != 2) continue;
        float cxp = (tx + 0.35f + 0.3f * frnd()) * F, cyp = (ty + 0.35f + 0.3f * frnd()) * F;
        float rx = rr * (1.1f + 0.4f * frnd()), ry = rr * (0.55f + 0.2f * frnd());   /* paquets couchés sur les branches */
        int X0 = (int)floorf(cxp - rx), X1 = (int)ceilf(cxp + rx), Y0 = (int)floorf(cyp - ry), Y1 = (int)ceilf(cyp + ry);
        for (int Y = Y0; Y <= Y1; Y++) for (int X = X0; X <= X1; X++) {
            if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
            float dx = (X + 0.5f - cxp) / rx, dy = (Y + 0.5f - cyp) / ry;
            if (dx * dx + dy * dy <= 1.f) sn[(size_t)Y * W + X] = 1;
        }
    }
    /* pose : dans la silhouette, ou dans la frange ; couleur selon la position dans le paquet (le bas est gris) */
    int bas = F / 2 + 1;
    for (int Y = 0; Y < H; Y++) for (int X = 0; X < W; X++) {
        size_t k = (size_t)Y * W + X; if (!sn[k]) continue;
        if (!g->in[k]) { float a = alpha_at(g, (X + 0.5f) / F, (Y + 0.5f) / F); if (a < 0.5f - 0.08f * r->frange) { sn[k] = 0; continue; } g->in[k] = 1; }
        int b = 0; for (int d = 1; d <= bas && !b; d++) if (Y + d >= H || !sn[k + (size_t)d * W]) b = 1;
        int c = 0; if (!b) for (int d = 1; d <= 1 && !c; d++) if ((X + d < W && !sn[k + d]) || (X - d >= 0 && !sn[k - d])) c = 1;
        g->col[k] = b ? gris : (c && (rnd() & 1)) ? gris : clair;
    }
    /* ombre portée : juste sous le paquet (lumière d'en haut), sur les aiguilles seulement */
    if (r->ombre) for (int Y = H - 1; Y >= 0; Y--) for (int X = 0; X < W; X++) {
        size_t k = (size_t)Y * W + X; if (sn[k] || !g->in[k]) continue;
        int under = 0; for (int d = 1; d <= r->ombre && !under; d++) if (Y - d >= 0 && sn[k - (size_t)d * W]) under = 1;
        if (under && classe(g->col[k]) == 1) g->col[k] = ombre;
    }
    free(sn);
}

/* tronc : stries verticales claires et sombres sur les texels de tronc */
static void tronc(Gen *g) {
    if (!g->ntrc) return;
    int F = g->F;
    for (int ty = 0; ty < g->h; ty++) for (int tx = 0; tx < g->w; tx++) {
        if (g->cls[ty * g->w + tx] != 3) continue;
        u16 base = g->tex[ty * g->w + tx];
        for (int b = 0; b < F; b++) for (int a = 0; a < F; a++) {
            int X = tx * F + a, Y = ty * F + b; size_t k = (size_t)Y * g->W + X;
            if (!g->in[k]) continue;
            unsigned hsh = (unsigned)(X * 2654435761u) ^ (unsigned)((Y / (2 * F)) * 40503u); hsh = (hsh ^ hsh >> 13) * 0x5bd1e995u; hsh ^= hsh >> 15;
            int s = (int)(hsh % 7);
            u16 c = base;
            if (s == 0) c = g->trc[g->ntrc - 1]; else if (s == 1) c = g->trc[0];
            g->col[k] = c;
        }
    }
}

/* réduction (2 x 2) : opaque si au moins deux points sur quatre, couleur moyenne des points opaques */
static u16 *reduire(const u16 *src, int W, int H) {
    int w = W / 2, h = H / 2; u16 *o = malloc((size_t)w * h * 2); if (!o) return 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int r = 0, g = 0, b = 0, n = 0;
        for (int j = 0; j < 2; j++) for (int i = 0; i < 2; i++) { u16 c = src[(size_t)(2 * y + j) * W + 2 * x + i]; if (!c) continue; r += R(c); g += G(c); b += B(c); n++; }
        o[(size_t)y * w + x] = n >= 2 ? pack((r + n / 2) / n, (g + n / 2) / n, (b + n / 2) / n) : 0;
    }
    return o;
}

u16 *arbres_render(const u16 *tex, int w, int h, int F, const ArbreRecette *r) {
    Gen g; memset(&g, 0, sizeof g);
    g.tex = tex; g.w = w; g.h = h; g.F = 4; g.W = w * 4; g.H = h * 4;
    g.col = calloc((size_t)g.W * g.H, 2); g.in = calloc((size_t)g.W * g.H, 1); g.cls = calloc((size_t)w * h, 1);
    if (!g.col || !g.in || !g.cls) { free(g.col); free(g.in); free(g.cls); return 0; }
    rs = 0x9e3779b9u ^ (r->seed * 2654435761u + 1);
    palette(&g); silhouette(&g); aiguilles(&g, r); neige(&g, r); tronc(&g);
    for (size_t k = 0; k < (size_t)g.W * g.H; k++) if (!g.in[k]) g.col[k] = 0; else if (!g.col[k]) g.col[k] = 0x8000;
    free(g.in); free(g.cls);
    u16 *img = g.col; int W = g.W, H = g.H;
    for (int f = 4; f > F; f /= 2) { u16 *o = reduire(img, W, H); free(img); if (!o) return 0; img = o; W /= 2; H /= 2; }
    return img;
}

/* scores : silhouette (recouvrement des masques, image réduite à 1 point par texel : opaque si la moitié des points)
 * et couleur (écart moyen des composantes des texels opaques, en 1/100 de niveau sur 31) */
void arbres_score(const u16 *tex, int w, int h, const u16 *img, int F, int *iou, int *dcol) {
    long inter = 0, uni = 0, dsum = 0, dn = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        int r = 0, g = 0, b = 0, n = 0;
        for (int j = 0; j < F; j++) for (int i = 0; i < F; i++) { u16 c = img[(size_t)(y * F + j) * w * F + x * F + i]; if (!c) continue; r += R(c); g += G(c); b += B(c); n++; }
        int a = n * 2 >= F * F, t = tex[y * w + x] != 0;
        inter += a && t; uni += a || t;
        if (a && t) { u16 c = tex[y * w + x]; dsum += abs(r / n - R(c)) + abs(g / n - G(c)) + abs(b / n - B(c)); dn += 3; }
    }
    *iou = uni ? (int)(inter * 1000 / uni) : 0; *dcol = dn ? (int)(dsum * 100 / dn) : 0;
}

/* ---- cache des images par recette et finesse (le contenu ne dépend que de la recette : empreinte des texels) */
static u16 **cache; static int ncache;
int arbres_cached(int rec, int F) {
    int lv = F == 4 ? 0 : F == 2 ? 1 : 2;
    return cache && rec >= 0 && rec < arbres_nrecettes && cache[rec * 3 + lv] != 0;
}
const u16 *arbres_image(int rec, int F, const u16 *tex) {
    if (rec < 0 || rec >= arbres_nrecettes || (F != 4 && F != 2 && F != 1)) return 0;
    if (!cache) { cache = calloc((size_t)arbres_nrecettes * 3, sizeof *cache); ncache = arbres_nrecettes; if (!cache) return 0; }
    int lv = F == 4 ? 0 : F == 2 ? 1 : 2;
    if (cache[rec * 3 + lv]) return cache[rec * 3 + lv];
    if (!tex) return 0;
    const ArbreRecette *r = &arbres_recettes[rec];
    u16 *fine = cache[rec * 3] ? cache[rec * 3] : arbres_render(tex, r->w, r->h, 4, r);
    if (!fine) return 0;
    cache[rec * 3] = fine;
    int W = r->w * 4, H = r->h * 4;
    for (int l = 1; l < 3; l++) {        /* les trois finesses d'un coup : les arbres s'éloignent et se rapprochent */
        if (!cache[rec * 3 + l]) cache[rec * 3 + l] = reduire(cache[rec * 3 + l - 1], W, H);
        W /= 2; H /= 2;
    }
    return cache[rec * 3 + lv];
}
