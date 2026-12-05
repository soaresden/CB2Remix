/* Outil des arbres redessinés (compilé par tools/arbres.py avec src/arbres.c) :
 *   arbres_tool vidage.bin px py dp cx cy u0 v0 w h sortie.ppm [kind seed aig dens neige frange ombre] [F]
 * décode le rectangle de texels dans le vidage (--dump-3d), rend l'image fine avec ces paramètres et écrit un PPM
 * (transparent en magenta) ; affiche l'empreinte du rectangle et les scores (iou, dcol) contre l'original. */
#include "arbres.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
typedef unsigned short u16;
static u16 *vr;
static u16 TX(int x, int y) { return vr[(y & 511) * 1024 + (x & 1023)]; }
static u16 texel(int px, int py, int dp, int cx, int cy, int u, int v) {
    u &= 255; v &= 255;
    if (dp == 0) { u16 w = TX(px + (u >> 2), py + v); return TX(cx + ((w >> ((u & 3) * 4)) & 15), cy); }
    if (dp == 1) { u16 w = TX(px + (u >> 1), py + v); return TX(cx + ((w >> ((u & 1) * 8)) & 255), cy); }
    return TX(px + u, py + v);
}
int main(int argc, char **argv) {
    if (argc < 12) { fprintf(stderr, "usage\n"); return 1; }
    FILE *f = fopen(argv[1], "rb"); if (!f) return 1;
    int n; fread(&n, 4, 1, f); fseek(f, 4 + n * 19 * 4, SEEK_SET);
    vr = malloc(1024 * 512 * 2); fread(vr, 2, 1024 * 512, f); fclose(f);
    int px = atoi(argv[2]), py = atoi(argv[3]), dp = atoi(argv[4]), cx = atoi(argv[5]), cy = atoi(argv[6]), u0 = atoi(argv[7]), v0 = atoi(argv[8]), w = atoi(argv[9]), h = atoi(argv[10]);
    u16 *tex = malloc(w * h * 2);
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) tex[j * w + i] = texel(px, py, dp, cx, cy, u0 + i, v0 + j);
    ArbreRecette r = { 0, (short)w, (short)h, 0, 1, 5, 3, 10, 2, 1 };
    if (argc >= 19) { r.kind = atoi(argv[12]); r.seed = atoi(argv[13]); r.aig = atoi(argv[14]); r.dens = atoi(argv[15]); r.neige = atoi(argv[16]); r.frange = atoi(argv[17]); r.ombre = atoi(argv[18]); }
    int F = argc >= 20 ? atoi(argv[19]) : 4;
    r.sum = arbres_sum(tex, w, h);
#ifdef _WIN32
    LARGE_INTEGER fq, t0, t1; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
#endif
    u16 *img = arbres_render(tex, w, h, F, &r);
#ifdef _WIN32
    QueryPerformanceCounter(&t1); fprintf(stderr, "rendu : %.2f ms\n", (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart);
#endif
    if (!img) return 2;
    int iou, dcol; arbres_score(tex, w, h, img, F, &iou, &dcol);
    printf("sum %08x w %d h %d iou %d dcol %d\n", r.sum, w, h, iou, dcol);
    int W = w * F, H = h * F;
    f = fopen(argv[11], "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int k = 0; k < W * H; k++) {
        u16 c = img[k]; unsigned char p[3];
        if (!c) { p[0] = 255; p[1] = 0; p[2] = 255; } else { p[0] = (c & 31) * 255 / 31; p[1] = ((c >> 5) & 31) * 255 / 31; p[2] = ((c >> 10) & 31) * 255 / 31; }
        fwrite(p, 1, 3, f);
    }
    fclose(f);
    return 0;
}
