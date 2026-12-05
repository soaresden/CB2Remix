/* Enregistrement d'une séquence (mode test) : --record F-G:dossier[:LxH]
 * Des images F à G (VBlank du test, comme --shot et --press), écrit dans le dossier :
 *   video.rgb   images rgb24 brutes à 60 i/s sur une toile fixe (1920 x 1080 par défaut) : l'image affichée, agrandie
 *               en 4:3 au milieu (bandes noires), ou étirée sur toute la toile quand la scène est en 16:9 (comme la
 *               fenêtre) ; avec --interp, images intermédiaires interpolées (la PAL donne 50 VBlank/s : 6 images
 *               pour 5 VBlank, à l'instant exact de chaque image de sortie, un VBlank de retard comme la fenêtre)
 *   audio.wav   le mixage final (SPU + CD, 44 100 Hz stéréo 16 bits) sur la même durée
 *   info.txt    « largeur hauteur ips images » pour le montage (port/tools/promo.py) :
 *               ffmpeg -f rawvideo -pix_fmt rgb24 -s LxH -r 60 -i video.rgb -i audio.wav …
 * Rien ici ne touche la machine émulée : --hash est identique avec ou sans --record. */
#include "record.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int rec_from = -1, rec_to = -1, rec_W = 1920, rec_H = 1080;
static char rec_dir[260];
static FILE *rec_v, *rec_a; static u32 rec_wav_n, rec_frames; static long rec_k;   /* rec_k : prochaine image de sortie */
static u8 *rec_canvas;

int record_parse(const char *arg) {
    char *c = strchr(arg, ':'), *d = strchr(arg, '-'); if (!c || !d || d > c) return 0;
    rec_from = atoi(arg); rec_to = atoi(d + 1);
    snprintf(rec_dir, sizeof rec_dir, "%s", c + 1);
    char *e = strrchr(rec_dir, ':');                /* taille de la toile ; « C:/… » a aussi un deux-points : il faut un x */
    if (e && e > rec_dir + 2 && strchr(e, 'x')) { *e = 0; int w, h; if (sscanf(e + 1, "%dx%d", &w, &h) == 2 && w >= 320 && h >= 240) { rec_W = w; rec_H = h; } }
    return rec_to > rec_from;
}

int record_wants(int f) { return rec_dir[0] && f > rec_from && f <= rec_to; }

static void wav_header(FILE *f, u32 n) {
    u8 h[44]; u32 v; u16 t;
    memcpy(h, "RIFF", 4); v = 36 + n * 4; memcpy(h + 4, &v, 4); memcpy(h + 8, "WAVEfmt ", 8);
    v = 16; memcpy(h + 16, &v, 4); t = 1; memcpy(h + 20, &t, 2); t = 2; memcpy(h + 22, &t, 2);
    v = 44100; memcpy(h + 24, &v, 4); v = 44100 * 4; memcpy(h + 28, &v, 4); t = 4; memcpy(h + 32, &t, 2); t = 16; memcpy(h + 34, &t, 2);
    memcpy(h + 36, "data", 4); v = n * 4; memcpy(h + 40, &v, 4);
    fseek(f, 0, SEEK_SET); fwrite(h, 1, 44, f);
}

static int rec_open(void) {
    char p[300];
    snprintf(p, sizeof p, "%s/video.rgb", rec_dir); rec_v = fopen(p, "wb");
    snprintf(p, sizeof p, "%s/audio.wav", rec_dir); rec_a = fopen(p, "wb");
    if (!rec_v || !rec_a) { fprintf(stderr, "--record : dossier illisible : %s\n", rec_dir); rec_dir[0] = 0; return 0; }
    wav_header(rec_a, 0);
    rec_canvas = malloc((size_t)rec_W * rec_H * 3);
    return 1;
}

/* image src (w x h, 0x00RRGGBB) étirée dans le rectangle (x0, y0, dw, dh) de la toile : bilinéaire, ou pixels entiers
 * (plus proche voisin) quand l'image est au moins 3 fois plus petite que sa place (rendu x1 : les pixels de la console
 * restent nets, comme sur l'écran d'une comparaison) */
static void blit(const u32 *src, int w, int h, int x0, int y0, int dw, int dh) {
    if (dw >= 3 * w) {
        for (int j = 0; j < dh; j++) {
            const u32 *r = src + (size_t)(j * h / dh) * w; u8 *o = rec_canvas + ((size_t)(y0 + j) * rec_W + x0) * 3;
            for (int i = 0; i < dw; i++) { u32 c = r[i * w / dw]; *o++ = (u8)(c >> 16); *o++ = (u8)(c >> 8); *o++ = (u8)c; }
        }
        return;
    }
    for (int j = 0; j < dh; j++) {
        double sy = ((j + 0.5) * h / dh) - 0.5; if (sy < 0) sy = 0; int y = (int)sy; double fy = sy - y; int y1 = y + 1 < h ? y + 1 : y;
        const u32 *r0 = src + (size_t)y * w, *r1 = src + (size_t)y1 * w;
        u8 *o = rec_canvas + ((size_t)(y0 + j) * rec_W + x0) * 3;
        for (int i = 0; i < dw; i++) {
            double sx = ((i + 0.5) * w / dw) - 0.5; if (sx < 0) sx = 0; int x = (int)sx; double fx = sx - x; int x1 = x + 1 < w ? x + 1 : x;
            u32 a = r0[x], b = r0[x1], c = r1[x], d = r1[x1];
            for (int k = 16; k >= 0; k -= 8) {
                double top = ((a >> k) & 255) * (1 - fx) + ((b >> k) & 255) * fx, bot = ((c >> k) & 255) * (1 - fx) + ((d >> k) & 255) * fx;
                *o++ = (u8)(top * (1 - fy) + bot * fy + 0.5);
            }
        }
    }
}

static void rec_frame(RecGrab grab, double t, int wide) {
    int w, h; const u32 *img = grab(t, &w, &h);
    memset(rec_canvas, 0, (size_t)rec_W * rec_H * 3);
    if (w > 0 && h > 0) {
        int dw = wide ? rec_W : rec_H * 4 / 3, dh = rec_H;
        if (dw > rec_W) { dw = rec_W; dh = rec_W * 3 / 4; }
        blit(img, w, h, (rec_W - dw) / 2, (rec_H - dh) / 2, dw, dh);
    }
    fwrite(rec_canvas, 3, (size_t)rec_W * rec_H, rec_v); rec_frames++;
}

void record_vblank(int f, int wide, RecGrab grab, const s16 *snd, int n) {
    if (!record_wants(f)) return;
    if (!rec_v && !rec_open()) return;
    if (n > 0) { fwrite(snd, 4, (size_t)n, rec_a); rec_wav_n += (u32)n; }
    /* images de sortie k à l'instant k * hz / 60 (en VBlank depuis le début) ; celles de [n - 1, n) sortent au VBlank n */
    int nv = f - rec_from; double step = hw_hz / 60.0;
    for (;; rec_k++) {
        double tk = rec_k * step; if (tk >= nv) break;
        rec_frame(grab, (double)P->frames - 1 + (tk - (nv - 1)), wide);
    }
    if (f == rec_to) record_close();
}

void record_close(void) {
    if (!rec_v) return;
    fclose(rec_v); rec_v = 0;
    wav_header(rec_a, rec_wav_n); fclose(rec_a); rec_a = 0;
    char p[300]; snprintf(p, sizeof p, "%s/info.txt", rec_dir); FILE *i = fopen(p, "w");
    if (i) { fprintf(i, "%d %d 60 %u\n", rec_W, rec_H, rec_frames); fclose(i); }
    fprintf(stderr, "--record : %u images (%d x %d, 60 i/s), %.2f s de son dans %s\n", rec_frames, rec_W, rec_H, rec_wav_n / 44100.0, rec_dir);
    free(rec_canvas); rec_canvas = 0; rec_dir[0] = 0;
}
