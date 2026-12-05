/* Textes redessinés : rendu des recettes (contours quadratiques, règle non nulle, 4 x 4 échantillons par point),
 * remplissage ligne par ligne et ombre, à F points par texel. Une image par recette, faite au premier besoin. */
#include "hd2d.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { float x0, y0, x1, y1; } Edge;

static void add_seg(Edge **e, int *n, int *cap, float x0, float y0, float x1, float y1) {
    if (y0 == y1) return;
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 1024; *e = realloc(*e, sizeof **e * *cap); }
    (*e)[(*n)++] = (Edge){ x0, y0, x1, y1 };
}

/* contours -> segments (en points de l'image, échelle F) */
static int edges(const Hd2dRecette *r, float F, Edge **out) {
    Edge *e = 0; int n = 0, cap = 0; const short *p = r->pts;
    for (int c = 0; c < r->ncont; c++) {
        int m = r->cnt[c];
        float X[1024], Y[1024]; int on[1024];
        if (m > 1024) { p += 2 * m; continue; }
        for (int i = 0; i < m; i++) { X[i] = (p[2 * i] >> 1) * F / 32.0f; Y[i] = p[2 * i + 1] * F / 32.0f; on[i] = p[2 * i] & 1; }
        p += 2 * m;
        int k0 = -1; for (int i = 0; i < m; i++) if (on[i]) { k0 = i; break; }
        float sx, sy;
        if (k0 < 0) { sx = (X[0] + X[1]) / 2; sy = (Y[0] + Y[1]) / 2; k0 = 0; }   /* rare : aucun point sur la courbe */
        else { sx = X[k0]; sy = Y[k0]; }
        float cx = sx, cy = sy, qx = 0, qy = 0; int hasq = 0;
        for (int s = 1; s <= m; s++) {
            int i = (k0 + s) % m;
            float px = X[i], py = Y[i];
            if (s == m) { px = sx; py = sy; }
            if (on[i] || s == m) {
                if (!hasq) add_seg(&e, &n, &cap, cx, cy, px, py);
                else { float lx = cx, ly = cy; for (int t = 1; t <= 8; t++) { float u = t / 8.0f, a = (1 - u) * (1 - u), b = 2 * (1 - u) * u, d = u * u, nx = a * cx + b * qx + d * px, ny = a * cy + b * qy + d * py; add_seg(&e, &n, &cap, lx, ly, nx, ny); lx = nx; ly = ny; } }
                cx = px; cy = py; hasq = 0;
            } else {
                if (hasq) {   /* deux points hors courbe : point sur la courbe implicite au milieu */
                    float mx = (qx + px) / 2, my = (qy + py) / 2, lx = cx, ly = cy;
                    for (int t = 1; t <= 8; t++) { float u = t / 8.0f, a = (1 - u) * (1 - u), b = 2 * (1 - u) * u, d = u * u, nx = a * cx + b * qx + d * mx, ny = a * cy + b * qy + d * my; add_seg(&e, &n, &cap, lx, ly, nx, ny); lx = nx; ly = ny; }
                    cx = mx; cy = my;
                }
                qx = px; qy = py; hasq = 1;
            }
        }
    }
    *out = e; return n;
}

static int fcmp(const void *a, const void *b) { float x = ((const float *)a)[0], y = ((const float *)b)[0]; return x < y ? -1 : x > y; }

/* couverture (0..16) de chaque point, image W x H */
static void cover(const Edge *e, int n, int W, int H, unsigned char *cov) {
    enum { SS = 4 };
    memset(cov, 0, (size_t)W * H);
    float *xs = malloc(sizeof(float) * 2 * (n + 1));
    for (int sy = 0; sy < H * SS; sy++) {
        float y = (sy + 0.5f) / SS; int k = 0;
        for (int i = 0; i < n; i++) {
            const Edge *g = &e[i];
            int up = g->y0 <= y && g->y1 > y, dn = g->y1 <= y && g->y0 > y;
            if (!up && !dn) continue;
            xs[2 * k] = g->x0 + (y - g->y0) / (g->y1 - g->y0) * (g->x1 - g->x0); xs[2 * k + 1] = up ? 1.0f : -1.0f; k++;
        }
        qsort(xs, k, 2 * sizeof(float), fcmp);
        int wn = 0;
        for (int j = 0; j + 1 < k; j++) {
            wn += (int)xs[2 * j + 1];
            if (!wn) continue;
            int l = (int)ceilf(xs[2 * j] * SS - 0.5f), r = (int)ceilf(xs[2 * j + 2] * SS - 0.5f);
            if (l < 0) l = 0; if (r > W * SS) r = W * SS;
            for (int x = l; x < r; x++) cov[(size_t)(sy / SS) * W + x / SS]++;
        }
    }
    free(xs);
}

static unsigned short mix(unsigned short a, unsigned short b, int t /* 0..16 : part de b */) {
    int r = ((a & 31) * (16 - t) + (b & 31) * t + 8) >> 4, g = (((a >> 5) & 31) * (16 - t) + ((b >> 5) & 31) * t + 8) >> 4,
        bl = (((a >> 10) & 31) * (16 - t) + ((b >> 10) & 31) * t + 8) >> 4;
    unsigned short c = (unsigned short)(r | g << 5 | bl << 10 | ((t >= 8 ? b : a) & 0x8000));
    return c ? c : 0x8000;
}

/* couleur de remplissage au point y : dégradé continu entre les centres des lignes de texels (le jeu montre des bandes
 * d'un texel ; redessiné, le dégradé est lisse). Une ligne sans couleur (0) prend celle de sa voisine. */
static unsigned short row_at(const Hd2dRecette *r, int y, int F) {
    float t = (y + 0.5f) / F - 0.5f; int a = (int)floorf(t), b = a + 1, k = (int)((t - a) * 16 + 0.5f);
    if (a < 0) a = 0; if (b >= r->h) b = r->h - 1; if (a >= r->h) a = r->h - 1;
    unsigned short ca = r->rows[a], cb = r->rows[b];
    if (!ca) return cb; if (!cb) return ca;
    return mix(ca, cb, k);
}

static unsigned short **imgs; static int *img_f;

int hd2d_partiels(const int **out) {
    static int *part, npart = -1;
    if (npart < 0) {
        npart = 0; part = malloc(sizeof(int) * (hd2d_nrecettes + 1));
        if (part) for (int i = 0; i < hd2d_nrecettes; i++) { const Hd2dRecette *r = &hd2d_recettes[i]; if (r->ew != r->w || r->eh != r->h || r->ox || r->oy) part[npart++] = i; }
    }
    *out = part; return part ? npart : 0;
}

int hd2d_find(unsigned sum, int w, int h) {
    for (int i = 0; i < hd2d_nrecettes; i++) if (hd2d_recettes[i].sum == sum && hd2d_recettes[i].w == w && hd2d_recettes[i].h == h) return i;
    return -1;
}

/* une recette (un calque) -> image W F x H F, 0 = transparent */
static unsigned short *render(const Hd2dRecette *r, int F) {
    int W = r->w * F, H = r->h * F;
    Edge *e; int n = edges(r, (float)F, &e);
    unsigned char *cov = malloc((size_t)W * H);
    unsigned short *o = malloc((size_t)W * H * 2);
    if (!cov || !o) { free(cov); free(o); free(e); return 0; }
    cover(e, n, W, H, cov); free(e);
    if (r->wgt) {   /* graisse : le remplissage grossi ou aminci d'un disque, puis bords adoucis (moyenne 3 x 3) */
        int G = (abs(r->wgt) * F + 8) / 16;
        unsigned char *m = malloc((size_t)W * H), *m2 = malloc((size_t)W * H);
        if (m && m2 && G > 0) {
            int grow = r->wgt > 0;
            for (size_t k = 0; k < (size_t)W * H; k++) m[k] = (cov[k] >= 8) == grow;   /* grossir l'un = amincir l'autre */
            memcpy(m2, m, (size_t)W * H);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                if (!m[(size_t)y * W + x]) continue;
                for (int j = -G; j <= G; j++) for (int k = -G; k <= G; k++) {
                    if (j * j + k * k > G * G + G) continue;
                    int yy = y + j, xx = x + k;
                    if (yy >= 0 && xx >= 0 && yy < H && xx < W) m2[(size_t)yy * W + xx] = 1;
                }
            }
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                int a = 0;
                for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) {
                    int yy = y + j < 0 ? 0 : y + j >= H ? H - 1 : y + j, xx = x + k < 0 ? 0 : x + k >= W ? W - 1 : x + k;
                    a += m2[(size_t)yy * W + xx] == grow;
                }
                cov[(size_t)y * W + x] = (unsigned char)((a * 16 + 4) / 9);
            }
        }
        free(m); free(m2);
    }
    /* contour : remplissage grossi d'un disque de rayon orad ; ombre : remplissage + contour, décalés */
    int dx = r->sdx * F, dy = r->sdy * F, R = (r->orad * F + 8) / 16;
    unsigned char *dk = calloc((size_t)W * H, 1);
    if (!dk) { free(cov); free(o); return 0; }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        if (cov[(size_t)y * W + x] < 8) continue;
        for (int j = -R; j <= R; j++) for (int k = -R; k <= R; k++) {
            if (j * j + k * k > R * R + R) continue;
            int yy = y + j, xx = x + k;
            if (yy < 0 || xx < 0 || yy >= H || xx >= W) continue;
            dk[(size_t)yy * W + xx] = 1;
        }
    }
    /* trous des lettres (boucles du 8, du 6, du A : vides que le remplissage entoure, sans passage vers le bord de
     * l'image) : le contour n'y entre que de la moitié de son épaisseur ; l'anneau sombre reste, le centre reste
     * transparent comme dans le jeu (sinon un petit trou se bouche en noir) */
    if (R >= 2) {
        unsigned char *out = malloc((size_t)W * H); int *st = malloc(sizeof(int) * (size_t)W * H);
        if (out && st) {
            int sp = 0;
            memset(out, 0, (size_t)W * H);
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
                if ((y == 0 || x == 0 || y == H - 1 || x == W - 1) && cov[(size_t)y * W + x] < 8 && !out[(size_t)y * W + x]) { out[(size_t)y * W + x] = 1; st[sp++] = y * W + x; }
            while (sp) {                                  /* dehors : vide relié au bord */
                int k = st[--sp], y = k / W, x = k % W;
                int nb[4] = { y > 0 ? k - W : -1, y < H - 1 ? k + W : -1, x > 0 ? k - 1 : -1, x < W - 1 ? k + 1 : -1 };
                for (int q = 0; q < 4; q++) if (nb[q] >= 0 && !out[nb[q]] && cov[nb[q]] < 8) { out[nb[q]] = 1; st[sp++] = nb[q]; }
            }
            int R2 = (R + 1) / 2;
            for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
                size_t k = (size_t)y * W + x;
                if (out[k] || cov[k] >= 8 || !dk[k]) continue;
                int near = 0;                                 /* trou : contour seulement près du remplissage */
                for (int j = -R2; j <= R2 && !near; j++) for (int i = -R2; i <= R2; i++) {
                    if (j * j + i * i > R2 * R2 + R2) continue;
                    int yy = y + j, xx = x + i;
                    if (yy >= 0 && xx >= 0 && yy < H && xx < W && cov[(size_t)yy * W + xx] >= 8) { near = 1; break; }
                }
                if (!near) dk[k] = 0;
            }
        }
        free(out); free(st);
    }
    if (dx || dy) for (int y = H - 1; y >= 0; y--) for (int x = W - 1; x >= 0; x--) {
        int sx = x - dx, sy = y - dy;
        if (sx >= 0 && sy >= 0 && sx < W && sy < H && (dk[(size_t)sy * W + sx] & 1)) dk[(size_t)y * W + x] |= 2;
    }
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
        int fc = cov[(size_t)y * W + x];
        unsigned short fill = row_at(r, y, F), c = 0;
        if (dk[(size_t)y * W + x]) c = mix(r->shadow, fill, fc);
        else if (fc >= 8) c = fill;
        o[(size_t)y * W + x] = c;
    }
    free(dk);
    free(cov);
    return o;
}

/* Les recettes qui suivent avec la même empreinte sont des calques de la même image (morceaux de couleurs différentes :
 * « /8 », « km/h »), posés dans l'ordre par-dessus. */
const unsigned short *hd2d_image(int i, int F) {
    if (i < 0 || i >= hd2d_nrecettes) return 0;
    if (!imgs) { imgs = calloc(hd2d_nrecettes, sizeof *imgs); img_f = calloc(hd2d_nrecettes, sizeof *img_f); if (!imgs || !img_f) return 0; }
    if (imgs[i] && img_f[i] == F) return imgs[i];
    const Hd2dRecette *r = &hd2d_recettes[i];
    unsigned short *o = render(r, F);
    if (!o) return 0;
    size_t N = (size_t)r->w * F * r->h * F;
    for (int j = i + 1; j < hd2d_nrecettes && hd2d_recettes[j].sum == r->sum && hd2d_recettes[j].w == r->w && hd2d_recettes[j].h == r->h; j++) {
        unsigned short *q = render(&hd2d_recettes[j], F);
        if (!q) break;
        for (size_t k = 0; k < N; k++) if (q[k]) o[k] = q[k];
        free(q);
    }
    free(imgs[i]); imgs[i] = o; img_f[i] = F;
    return o;
}
