/* GPU : file de commandes GP0/GP1 et rendu logiciel dans la mémoire vidéo (1024 x 512, 16 bits).
 * Première version : résolution d'origine. Le rendu haute résolution viendra par-dessus. */
#include "psx.h"
#include <string.h>
#include <stdlib.h>

static u16 vram_buf[1024 * 512];
u16 *gpu_vram = vram_buf;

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

#define VR(x, y) vram_buf[((y) & 511) * 1024 + ((x) & 1023)]

void gpu_reset(void) {
    memset(vram_buf, 0, sizeof vram_buf);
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
    if (P->line < 288) s |= (u32)odd << 31;
    if ((disp_mode & 0x20) && (P->frames & 1)) s |= 1u << 13;
    return s;
}

/* ------------------------------------------------------------------ dessin d'un pixel */
static inline void plot(int x, int y, u16 c, int semi) {
    u16 *d = &VR(x, y);
    if (check_mask && (*d & 0x8000)) return;
    if (semi) {
        int br = *d & 31, bg = (*d >> 5) & 31, bb = (*d >> 10) & 31;
        int fr = c & 31, fg = (c >> 5) & 31, fb = (c >> 10) & 31, r, g, b;
        switch (semi_mode) {
        case 0: r = (br + fr) >> 1; g = (bg + fg) >> 1; b = (bb + fb) >> 1; break;
        case 1: r = br + fr; g = bg + fg; b = bb + fb; break;
        case 2: r = br - fr; g = bg - fg; b = bb - fb; break;
        default: r = br + (fr >> 2); g = bg + (fg >> 2); b = bb + (fb >> 2); break;
        }
        r = r < 0 ? 0 : r > 31 ? 31 : r; g = g < 0 ? 0 : g > 31 ? 31 : g; b = b < 0 ? 0 : b > 31 ? 31 : b;
        c = (u16)(r | (g << 5) | (b << 10) | (c & 0x8000));
    }
    *d = c | (set_mask ? 0x8000 : 0);
}

static const int dith[4][4] = { { -4, 0, -3, 1 }, { 2, -2, 3, -1 }, { -3, 1, -4, 0 }, { 3, -1, 2, -2 } };

static inline u16 rgb24to15(int r, int g, int b, int x, int y, int dth) {
    if (dth) { int d = dith[y & 3][x & 3]; r += d; g += d; b += d; }
    r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
    return (u16)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

/* texel (0 = transparent) ; page et palette de la primitive */
static int pg_x, pg_y, pg_depth, clut_x, clut_y;
static inline u16 texel(int u, int v) {
    u &= 255; v &= 255;
    u = (u & ~(int)(tw_mask_x * 8)) | (int)((tw_off_x & tw_mask_x) * 8);
    v = (v & ~(int)(tw_mask_y * 8)) | (int)((tw_off_y & tw_mask_y) * 8);
    switch (pg_depth) {
    case 0: { u16 w = VR(pg_x + (u >> 2), pg_y + v); int i = (w >> ((u & 3) * 4)) & 15; return VR(clut_x + i, clut_y); }
    case 1: { u16 w = VR(pg_x + (u >> 1), pg_y + v); int i = (w >> ((u & 1) * 8)) & 255; return VR(clut_x + i, clut_y); }
    default: return VR(pg_x + u, pg_y + v);
    }
}

static inline void shade_plot(int x, int y, int r, int g, int b, int u, int v, int textured, int raw, int semi, int dth) {
    if (x < da_x1 || x > da_x2 || y < da_y1 || y > da_y2) return;
    if (textured) {
        u16 t = texel(u, v);
        if (!t) return;
        u16 c;
        if (raw) c = t;
        else {
            int tr = (t & 31) * r >> 7, tg = ((t >> 5) & 31) * g >> 7, tb = ((t >> 10) & 31) * b >> 7;
            if (dth) { int d = dith[y & 3][x & 3]; tr = ((t & 31) * 8 * r / 128 + d) >> 3; tg = (((t >> 5) & 31) * 8 * g / 128 + d) >> 3; tb = (((t >> 10) & 31) * 8 * b / 128 + d) >> 3; if (tr < 0) tr = 0; if (tg < 0) tg = 0; if (tb < 0) tb = 0; }
            c = (u16)((tr > 31 ? 31 : tr) | ((tg > 31 ? 31 : tg) << 5) | ((tb > 31 ? 31 : tb) << 10));
        }
        plot(x, y, c | (t & 0x8000), semi && (t & 0x8000));
    } else plot(x, y, rgb24to15(r, g, b, x, y, dth), semi);
}

/* ------------------------------------------------------------------ triangles */
typedef struct { int x, y, r, g, b, u, v; } Vtx;

static inline s64 edge(const Vtx *a, const Vtx *b, int px, int py) { return (s64)(b->x - a->x) * (py - a->y) - (s64)(b->y - a->y) * (px - a->x); }

static void tri(Vtx v0, Vtx v1, Vtx v2, int gouraud, int textured, int raw, int semi) {
    s64 area = edge(&v0, &v1, v2.x, v2.y);
    if (area == 0) return;
    if (area < 0) { Vtx t = v1; v1 = v2; v2 = t; area = -area; }
    int minx = v0.x, maxx = v0.x, miny = v0.y, maxy = v0.y;
    const Vtx *vs[3] = { &v0, &v1, &v2 };
    for (int i = 1; i < 3; i++) { if (vs[i]->x < minx) minx = vs[i]->x; if (vs[i]->x > maxx) maxx = vs[i]->x; if (vs[i]->y < miny) miny = vs[i]->y; if (vs[i]->y > maxy) maxy = vs[i]->y; }
    if (maxx - minx >= 1024 || maxy - miny >= 512) return;
    if (minx < da_x1) minx = da_x1; if (miny < da_y1) miny = da_y1; if (maxx > da_x2) maxx = da_x2; if (maxy > da_y2) maxy = da_y2;
    if (minx > maxx || miny > maxy) return;
    /* règle haut-gauche : les arêtes du bas et de droite sont exclues */
    int bias0 = ((v2.y > v1.y) || (v2.y == v1.y && v2.x < v1.x)) ? 0 : -1;   /* arête v1->v2 */
    int bias1 = ((v0.y > v2.y) || (v0.y == v2.y && v0.x < v2.x)) ? 0 : -1;   /* arête v2->v0 */
    int bias2 = ((v1.y > v0.y) || (v1.y == v0.y && v1.x < v0.x)) ? 0 : -1;   /* arête v0->v1 */
    (void)bias0; (void)bias1; (void)bias2;
    int dth = dither && (gouraud || (textured && !raw));
    double inv = 1.0 / (double)area;
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            s64 w0 = edge(&v1, &v2, x, y), w1 = edge(&v2, &v0, x, y), w2 = edge(&v0, &v1, x, y);
            if (w0 < 0 || w1 < 0 || w2 < 0) continue;
            /* pixels sur les arêtes droites / basses : exclus (évite les doubles tracés) */
            if (w0 == 0 && !((v2.y < v1.y) || (v2.y == v1.y && v2.x > v1.x))) continue;
            if (w1 == 0 && !((v0.y < v2.y) || (v0.y == v2.y && v0.x > v2.x))) continue;
            if (w2 == 0 && !((v1.y < v0.y) || (v1.y == v0.y && v1.x > v0.x))) continue;
            double a = w0 * inv, b = w1 * inv, c = w2 * inv;
            int r = v0.r, g = v0.g, bb = v0.b, u = 0, v = 0;
            if (gouraud) { r = (int)(a * v0.r + b * v1.r + c * v2.r); g = (int)(a * v0.g + b * v1.g + c * v2.g); bb = (int)(a * v0.b + b * v1.b + c * v2.b); }
            if (textured) { u = (int)(a * v0.u + b * v1.u + c * v2.u + 0.0001); v = (int)(a * v0.v + b * v1.v + c * v2.v + 0.0001); }
            shade_plot(x, y, r, g, bb, u, v, textured, raw, semi, dth);
        }
    }
}

static inline int sx11(u32 v) { return ((s32)(v << 21)) >> 21; }
static void vtx_xy(Vtx *v, u32 w) { v->x = sx11(w) + off_x; v->y = sx11(w >> 16) + off_y; }

static void poly(void) {
    u32 c0 = cmd[0];
    int gour = (c0 >> 28) & 1, quad = (c0 >> 27) & 1, tex = (c0 >> 26) & 1, semi = (c0 >> 25) & 1, raw = (c0 >> 24) & 1;
    int n = quad ? 4 : 3;
    Vtx v[4]; int k = 1;
    u32 col = c0;
    for (int i = 0; i < n; i++) {
        if (i > 0 && gour) col = cmd[k++];
        v[i].r = col & 0xff; v[i].g = (col >> 8) & 0xff; v[i].b = (col >> 16) & 0xff;
        vtx_xy(&v[i], cmd[k++]);
        if (tex) {
            u32 t = cmd[k++]; v[i].u = t & 0xff; v[i].v = (t >> 8) & 0xff;
            if (i == 0) { clut_x = ((t >> 16) & 0x3f) * 16; clut_y = (t >> 22) & 0x1ff; }
            if (i == 1) { u32 pgw = t >> 16; texpage(pgw); tex_disable = (pgw >> 11) & 1; }
        } else v[i].u = v[i].v = 0;
    }
    if (tex) { pg_x = tex_x; pg_y = tex_y; pg_depth = tex_depth; }
    if (tex && raw) { for (int i = 0; i < n; i++) v[i].r = v[i].g = v[i].b = 128; }
    tri(v[0], v[1], v[2], gour, tex, raw, semi);
    if (quad) tri(v[1], v[2], v[3], gour, tex, raw, semi);
}

static void line_seg(Vtx a, Vtx b, int gour, int semi) {
    int dx = b.x - a.x, dy = b.y - a.y;
    if (abs(dx) >= 1024 || abs(dy) >= 512) return;
    int n = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    for (int i = 0; i <= n; i++) {
        int x = n ? a.x + dx * i / n : a.x, y = n ? a.y + dy * i / n : a.y;
        int r = a.r, g = a.g, bl = a.b;
        if (gour && n) { r = a.r + (b.r - a.r) * i / n; g = a.g + (b.g - a.g) * i / n; bl = a.b + (b.b - a.b) * i / n; }
        shade_plot(x, y, r, g, bl, 0, 0, 0, 0, semi, dither && gour);
    }
}

static void rect(void) {
    u32 c0 = cmd[0];
    int size = (c0 >> 27) & 3, tex = (c0 >> 26) & 1, semi = (c0 >> 25) & 1, raw = (c0 >> 24) & 1;
    int k = 1; Vtx v; vtx_xy(&v, cmd[k++]);
    int u0 = 0, v0 = 0;
    if (tex) { u32 t = cmd[k++]; u0 = t & 0xff; v0 = (t >> 8) & 0xff; clut_x = ((t >> 16) & 0x3f) * 16; clut_y = (t >> 22) & 0x1ff; pg_x = tex_x; pg_y = tex_y; pg_depth = tex_depth; }
    int w, h;
    switch (size) { case 0: w = cmd[k] & 0x3ff; h = (cmd[k] >> 16) & 0x1ff; break; case 1: w = h = 1; break; case 2: w = h = 8; break; default: w = h = 16; break; }
    int r = c0 & 0xff, g = (c0 >> 8) & 0xff, b = (c0 >> 16) & 0xff;
    if (raw) r = g = b = 128;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int uu = flip_x ? u0 - x : u0 + x, vv = flip_y ? v0 - y : v0 + y;
            shade_plot(v.x + x, v.y + y, r, g, b, uu, vv, tex, raw || !tex, semi, 0);
        }
}

static void fill(void) {
    u32 c = cmd[0];
    u16 col = (u16)(((c & 0xff) >> 3) | (((c >> 8) & 0xff) >> 3 << 5) | (((c >> 16) & 0xff) >> 3 << 10));
    int x = cmd[1] & 0x3f0, y = (cmd[1] >> 16) & 0x1ff, w = ((cmd[2] & 0x3ff) + 15) & ~15, h = (cmd[2] >> 16) & 0x1ff;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) VR(x + i, y + j) = col;
}

static void copy_vram(void) {
    int sx = cmd[1] & 0x3ff, sy = (cmd[1] >> 16) & 0x1ff, dx = cmd[2] & 0x3ff, dy = (cmd[2] >> 16) & 0x1ff;
    int w = ((cmd[3] - 1) & 0x3ff) + 1, h = (((cmd[3] >> 16) - 1) & 0x1ff) + 1;
    static u16 tmp[1024 * 512];
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) tmp[j * w + i] = VR(sx + i, sy + j);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        u16 *d = &VR(dx + i, dy + j);
        if (check_mask && (*d & 0x8000)) continue;
        *d = tmp[j * w + i] | (set_mask ? 0x8000 : 0);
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
        load_x = cmd[1] & 0x3ff; load_y = (cmd[1] >> 16) & 0x1ff;
        load_w = ((cmd[2] - 1) & 0x3ff) + 1; load_h = (((cmd[2] >> 16) - 1) & 0x1ff) + 1; load_i = 0; load_active = 1;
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
            u16 *d = &VR(x, y);
            if (!(check_mask && (*d & 0x8000))) *d = (u16)(v >> (h * 16)) | (set_mask ? 0x8000 : 0);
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
    case 0x00: { u16 keep[1]; (void)keep; static u16 save[1024 * 512]; memcpy(save, vram_buf, sizeof save); gpu_reset(); memcpy(vram_buf, save, sizeof save); break; }
    case 0x01: ncmd = 0; poly_line = 0; load_active = 0; break;
    case 0x02: irq = 0; break;
    case 0x03: disp_off = v & 1; break;
    case 0x04: dma_dir = v & 3; break;
    case 0x05: disp_x = v & 0x3fe; disp_y = (v >> 10) & 0x1ff; break;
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
    else for (u32 i = 0; i < n; i++) *(u32 *)(P->ram + ((madr + i * 4) & 0x1ffffc)) = gpu_read();
}

void gpu_display_rect(int *x, int *y, int *w, int *h, int *is24) {
    static const int hres[4] = { 256, 320, 512, 640 };
    *w = (disp_mode & 0x40) ? 368 : hres[disp_mode & 3];
    int lines = v2 - v1; if (lines <= 0 || lines > 300) lines = 256;
    if (disp_mode & 0x20) lines *= 2;
    *h = lines; *x = disp_x; *y = disp_y; *is24 = (disp_mode >> 4) & 1;
    if (disp_off) *w = 0;
}

void gpu_vblank(void) {}
