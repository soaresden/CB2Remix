/* Aperçu « sans / avec » dans le menu (onglet AFFICHAGE) : l'image en cours du jeu (celle qui est derrière le menu)
 * redessinée avec l'option coupée et avec l'option mise, pour montrer ce que change chaque réglage avant de le choisir.
 * Rien n'est stocké : la dernière image envoyée par le jeu (liste de primitives gardée par gpu.c, gpu_record) est
 * redessinée hors écran (gpu_rerender, dans gpu_ivram) à l'ouverture du menu et à chaque changement de ligne ou de
 * réglage, à l'échelle voulue et avec les réglages voulus, puis les deux images (ou un recadrage agrandi, pour les
 * détails : textures, sommets, neige) sont gardées en 32 bits et affichées à côté des lignes du menu. Le jeu attend
 * pendant que le menu est ouvert : le calcul (deux rendus) ne touche pas à la cadence. */
#ifdef _WIN32
#include "apercu.h"
#include "psx.h"
#include "menu.h"
#include "fx.h"
#include "ciel.h"
#include "large.h"
#include "costumes.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct { u32 *px; int w, h; size_t cap; int ok; } Img;
static Img cote[2];                            /* 0 : « sans », 1 : « avec » */
static u32 *plein; static size_t plein_cap;    /* image entière redessinée (pixels agrandis) */
static int etiq_actuel;                        /* côté qui correspond au réglage actuel (0 ou 1) */
static int disposition;                        /* 0 : deux images 4:3 (ou 16:9) ; 1 : 4:3 à gauche, 16:9 à droite ; 2 : net / doux ;
                                                * 3 : deux images 16:9, la première en 4:3 entre deux bandes */
static int sans_images;                        /* ligne sans aperçu : seulement la note */
static int bandes[2];                          /* côté : image 4:3 montrée entre deux bandes noires dans un cadre 16:9 */
static int wide_cur, course_cur;
static char etiq[2][24], note[160];
static double derniere_ms;

/* ce dont dépend l'aperçu : refait quand ça change */
extern int gpu_arbres;                     /* arbres redessinés (gpu.c / arbres.c) */
typedef struct { int ligne, flips, scale, hdtex, hd2d, arbres, ciel, snow, light, subpix, persp, interp, smooth, wide, course, large, tissus; u32 frames; } Cle;
static Cle cle = { -1 };
static int relance_n; static double relance_t;      /* panorama du ciel en calcul (fenêtre : en arrière-plan) : on refait l'aperçu un peu plus tard */

double apercu_ms(void) { return derniere_ms; }
void apercu_oublie(void) { cle.ligne = -1; }

static double maintenant(void) { LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / f.QuadPart; }

static int img_alloc(Img *o, int w, int h) {
    size_t n = (size_t)w * h;
    if (n > o->cap) { free(o->px); o->px = malloc(n * 4); o->cap = o->px ? n : 0; }
    o->w = w; o->h = h; o->ok = o->px != 0;
    return o->ok;
}

/* couleur 15 bits -> 32 bits */
static u32 c15[32768];
static void c15_init(void) { if (!c15[0x7fff]) for (u32 c = 0; c < 32768; c++) c15[c] = (c & 31) << 19 | ((c >> 5) & 31) << 11 | ((c >> 10) & 31) << 3; }

/* Redessine la dernière image à l'échelle S avec les réglages donnés (-1 : laisser le réglage actuel) et le mode RR_*,
 * puis la convertit en 32 bits dans plein (W x H pixels agrandis) avec les effets (neige, éclairage : fx_post).
 * Renvoie le résultat de gpu_rerender (0 : pas d'image). */
static int W, H;                                /* taille de plein */
static int rendre(int S, int hdtex, int hd2d, int ciel, int snow, int light, int mode, int what, double alpha, int box[4]) {
    int s_hdtex = gpu_hdtex, s_hd2d = gpu_hd2d, s_ciel = ciel_on, s_snow = fx_snow, s_light = fx_light;
    if (hdtex >= 0) gpu_hdtex = hdtex; if (hd2d >= 0) gpu_hd2d = hd2d; if (ciel >= 0) ciel_on = ciel;
    if (snow >= 0) fx_snow = snow; if (light >= 0) fx_light = light;
    int dx, dy, r = gpu_rerender(S, mode, what, alpha, &dx, &dy, box);
    if (r) {
        int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24);
        if (h > 512) h = 512;
        if (w <= 0 || is24) r = 0;
        else {
            c15_init();
            W = w * S; H = h * S;
            size_t n = (size_t)W * H;
            if (n > plein_cap) { free(plein); plein = malloc(n * 4); plein_cap = plein ? n : 0; }
            if (!plein) r = 0;
            else {
                int st = 1024 * S, X = dx * S, Y = dy * S;
                for (int j = 0; j < H; j++) {
                    const u16 *row = gpu_ivram + (size_t)((Y + j) % (512 * S)) * st;
                    u32 *o = plein + (size_t)j * W;
                    for (int i = 0; i < W; i++) o[i] = c15[row[(X + i) % st] & 0x7fff];
                }
                fx_post(plein, gpu_ivram, S, X, Y, W, H);
            }
        }
    }
    gpu_hdtex = s_hdtex; gpu_hd2d = s_hd2d; ciel_on = s_ciel; fx_snow = s_snow; fx_light = s_light;
    return r;
}

/* recadrage de plein : centre (cx, cy) et taille z en fractions de l'image ; réduit (moyenne) si plus large que 1024 */
static void recadrer(Img *o, double cx, double cy, double z) {
    if (z > 1) z = 1; if (z < 0.1) z = 0.1;
    int cw = (int)(W * z + 0.5), ch = (int)(H * z + 0.5);
    if (cw > W) cw = W; if (ch > H) ch = H; if (cw < 1) cw = 1; if (ch < 1) ch = 1;
    int x0 = (int)(cx * W - cw / 2.0 + 0.5), y0 = (int)(cy * H - ch / 2.0 + 0.5);
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x0 + cw > W) x0 = W - cw; if (y0 + ch > H) y0 = H - ch;
    int k = (cw + 1023) / 1024; if (k < 1) k = 1;
    int ow = cw / k, oh = ch / k;
    if (!img_alloc(o, ow, oh)) return;
    for (int j = 0; j < oh; j++) for (int i = 0; i < ow; i++) {
        if (k == 1) { o->px[(size_t)j * ow + i] = plein[(size_t)(y0 + j) * W + x0 + i]; continue; }
        u32 r = 0, g = 0, b = 0;
        for (int v = 0; v < k; v++) for (int u = 0; u < k; u++) { u32 c = plein[(size_t)(y0 + j * k + v) * W + x0 + i * k + u]; r += c >> 16 & 255; g += c >> 8 & 255; b += c & 255; }
        u32 d = (u32)k * k;
        o->px[(size_t)j * ow + i] = (r / d) << 16 | (g / d) << 8 | (b / d);
    }
}
static void copier(Img *d, const Img *s) { if (img_alloc(d, s->w, s->h)) memcpy(d->px, s->px, (size_t)s->w * s->h * 4); }

/* centre et taille du recadrage à partir d'une boîte (pixels d'origine, relatifs au coin) ; z borné */
static void boite_cadre(const int box[4], double zmin, double zmax, double marge, double *cx, double *cy, double *z) {
    int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24); if (w <= 0) w = 320; if (h <= 0 || h > 512) h = 240;
    *cx = (box[0] + box[2]) / 2.0 / w; *cy = (box[1] + box[3]) / 2.0 / h;
    double zx = (box[2] - box[0]) * marge / w, zy = (box[3] - box[1]) * marge / h;
    *z = zx > zy ? zx : zy;
    if (*z < zmin) *z = zmin; if (*z > zmax) *z = zmax;
}

/* l'écran 2D recomposé en 16:9 (large.c) dans cote[c] ; 0 si pas possible (vidéo 24 bits, pas d'image enregistrée) */
static int rendre_large(int c) {
    int lw = 0, lh = 0; size_t need = (size_t)(W * 16 / 9 + 8) * H;
    if (need > plein_cap) { free(plein); plein = malloc(need * 4); plein_cap = plein ? need : 0; }
    if (!plein || !large_grab(plein, &lw, &lh, plein_cap)) return 0;
    int sW = W, sH = H; W = lw; H = lh; recadrer(&cote[c], 0.5, 0.5, 1); W = sW; H = sH; large_invalidate();
    return cote[c].ok;
}

void apercu_maj(int ligne, int wide, int en_course) {
    Cle k = { ligne, (int)gpu_flips, gpu_scale, gpu_hdtex, gpu_hd2d, gpu_arbres, ciel_on, fx_snow, fx_light, gpu_subpixel, gpu_perspective, cfg.interp, cfg.smooth, wide, en_course, large_on, costumes_on, P->frames };
    if (!memcmp(&k, &cle, sizeof k)) {
        if (relance_n && maintenant() - relance_t > 700) relance_n--; else return;   /* le fond HD se calculait : on réessaie */
    } else relance_n = 0;
    cle = k;
    double t0 = maintenant();
    cote[0].ok = cote[1].ok = 0; note[0] = 0; disposition = 0; sans_images = 0; etiq_actuel = 1; bandes[0] = bandes[1] = 0;
    snprintf(etiq[0], sizeof etiq[0], "sans"); snprintf(etiq[1], sizeof etiq[1], "avec");
    wide_cur = wide; course_cur = en_course;
    int S = gpu_scale, S2 = S > 1 ? S : 2;     /* les options « x2 à x4 » : aperçu en x2 quand le jeu est en x1 */
    int box[4]; double cx = 0.5, cy = 0.6, z = 0.3; int r0 = 0, r1 = 0;
    switch (ligne) {
    case 0: sans_images = 1; snprintf(note, sizeof note, "Pas d'aperçu : la même image, sur tout l'écran."); break;
    case 13: sans_images = 1; snprintf(note, sizeof note, "Pas d'aperçu : la même image, dans une fenêtre plus grande."); break;
    case 14: sans_images = 1; snprintf(note, sizeof note, "Pas d'aperçu fixe : flocons qui fusent, poudreuse et gouttes sur l'objectif, visibles en course et en mouvement."); break;
    case 1:                                        /* format : la même image en 4:3 et en 16:9 */
        disposition = 1; snprintf(etiq[0], sizeof etiq[0], "4:3"); snprintf(etiq[1], sizeof etiq[1], "16:9");
        r0 = r1 = rendre(S, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) { recadrer(&cote[0], 0.5, 0.5, 1); copier(&cote[1], &cote[0]); }
        if (r0 && !en_course) bandes[1] = !(large_on && rendre_large(1));   /* 16:9 hors course : écran recomposé, sinon entre deux bandes */
        etiq_actuel = wide ? 1 : 0;
        snprintf(note, sizeof note, en_course ? "En course : image plus large avec WIDESCREEN 16:9 du Remix (onglet GAME), sinon étirée." : large_on ? "Hors des courses : écran 2D recomposé à la largeur de l'écran (ligne « Écrans 2D en 16:9 »)." : "Hors des courses, l'image reste en 4:3 entre deux bandes noires.");
        break;
    case 15: {                                     /* écrans 2D en 16:9 : 4:3 entre deux bandes, ou recomposé (large.c) */
        disposition = 3; snprintf(etiq[0], sizeof etiq[0], "bandes noires"); snprintf(etiq[1], sizeof etiq[1], "recomposé");
        r0 = rendre(S, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) { recadrer(&cote[0], 0.5, 0.5, 1); bandes[0] = 1; }
        if (r0 && !en_course) r1 = rendre_large(1);
        etiq_actuel = large_on ? 1 : 0;
        if (en_course) snprintf(note, sizeof note, "Sans effet en course (image 3D déjà en 16:9) : s'applique aux menus, chargements et résultats.");
        else if (!r1) snprintf(note, sizeof note, "Pas d'aperçu pour cette image (vidéo ou chargement en 24 bits : reste en 4:3).");
        else snprintf(note, sizeof note, "Fond prolongé (motif répété, aplat étendu, image continuée) à la largeur de l'écran ; le jeu ne change pas.");
        break; }
    case 2:                                        /* lissage : même image, affichée nette et douce */
        disposition = 2; snprintf(etiq[0], sizeof etiq[0], "net (pixels)"); snprintf(etiq[1], sizeof etiq[1], "doux");
        r0 = r1 = rendre(S, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) { recadrer(&cote[0], 0.5, 0.6, S == 1 ? 0.22 : 0.3); copier(&cote[1], &cote[0]); }
        etiq_actuel = cfg.smooth ? 1 : 0;
        snprintf(note, sizeof note, "Mise à l'échelle de l'image vers la fenêtre : pixels nets, ou mélangés.");
        break;
    case 3: {                                      /* résolution interne : x1 contre le réglage (ou x4 en x1) */
        int Sb = S > 1 ? S : 4;
        snprintf(etiq[0], sizeof etiq[0], "x1"); snprintf(etiq[1], sizeof etiq[1], "x%d", Sb);
        r1 = rendre(Sb, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r1) recadrer(&cote[1], 0.5, 0.6, 0.3);
        r0 = rendre(1, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], 0.5, 0.6, 0.3);
        etiq_actuel = S > 1 ? 1 : 0;
        snprintf(note, sizeof note, "Détail agrandi. Le jeu dessine en 320 x 240 ; en x2 à x4, chaque pixel est redessiné plus fin.");
        break; }
    case 4:                                        /* précision des sommets */
        r1 = rendre(S, -1, -1, -1, -1, -1, RR_PRECISE, 0, 1, 0);
        if (r1) recadrer(&cote[1], cx, cy, z);
        r0 = rendre(S, -1, -1, -1, -1, -1, RR_SNAP, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        etiq_actuel = gpu_subpixel ? 1 : 0;
        snprintf(note, sizeof note, "Détail agrandi : sommets au pixel près (d'origine) ou exacts. Le tremblement se voit en mouvement.");
        break;
    case 5:                                        /* perspective des textures */
        cy = 0.72; z = 0.4;
        r1 = rendre(S, -1, -1, -1, -1, -1, RR_PERSP, 0, 1, 0);
        if (r1) recadrer(&cote[1], cx, cy, z);
        r0 = rendre(S, -1, -1, -1, -1, -1, RR_NOPERSP, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        etiq_actuel = gpu_perspective ? 1 : 0;
        snprintf(note, sizeof note, "Détail agrandi : la console plaque les textures sans perspective (sol gondolé de près).");
        break;
    case 6:                                        /* textes redessinés */
        r1 = rendre(S2, -1, 1, -1, -1, -1, 0, RR_WHAT_HD2D, 1, box);
        if (r1 & 2) boite_cadre(box, 0.22, 0.5, 2.6, &cx, &cy, &z); else { cx = 0.5; cy = 0.5; z = 0.5; }
        if (r1) recadrer(&cote[1], cx, cy, z);
        r0 = rendre(S2, -1, 0, -1, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        etiq_actuel = gpu_hd2d ? 1 : 0;
        if (!(r1 & 2)) snprintf(note, sizeof note, "Aucun texte redessiné dans cette image (menus, chargements, compteurs des courses).");
        else snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Détail agrandi : lettres et chiffres redessinés en vectoriel.");
        break;
    case 7:                                        /* textures lissées */
        r1 = rendre(S2, 1, -1, -1, -1, -1, 0, RR_WHAT_HDTEX, 1, box);
        if (r1) recadrer(&cote[1], 0.5, 0.62, 0.28);
        r0 = rendre(S2, 0, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], 0.5, 0.62, 0.28);
        etiq_actuel = gpu_hdtex ? 1 : 0;
        snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Détail agrandi : contours des textures lissés (essai).");
        break;
    case 8:                                        /* fonds des courses */
        r1 = rendre(S2, -1, -1, 1, -1, -1, 0, RR_WHAT_CIEL, 1, box);
        if (r1 & 2) boite_cadre(box, 0.35, 0.45, 1, &cx, &cy, &z); else { cx = 0.5; cy = 0.3; z = 0.45; }
        if (r1) recadrer(&cote[1], cx, cy, z);
        r0 = rendre(S2, -1, -1, 0, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        etiq_actuel = ciel_on ? 1 : 0;
        if (!(r1 & 2)) {                           /* pas de panorama, ou panorama HD en cours de calcul (quelques secondes) : réessayer */
            if (!relance_n && !ciel_sync) { relance_n = 12; snprintf(note, sizeof note, "Fond en cours de calcul…"); } else snprintf(note, sizeof note, "Pas de fond de course dans cette image (visible en course).");
            if (relance_n) relance_t = maintenant();
        } else { relance_n = 0; snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Montagnes et ciel du fond redessinés en haute définition."); }
        break;
    case 9: {                                      /* arbres redessinés */
        int s_arb = gpu_arbres;
        gpu_arbres = 1; r1 = rendre(S2, -1, -1, -1, -1, -1, 0, RR_WHAT_ARB, 1, box);
        if (r1 & 2) boite_cadre(box, 0.25, 0.4, 1.2, &cx, &cy, &z); else { cx = 0.5; cy = 0.4; z = 0.35; }
        if (r1) recadrer(&cote[1], cx, cy, z);
        gpu_arbres = 0; r0 = rendre(S2, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        gpu_arbres = s_arb;
        etiq_actuel = s_arb ? 1 : 0;
        if (!(r1 & 2)) snprintf(note, sizeof note, "Pas d'arbre dans cette image (visible en course).");
        else snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Détail agrandi : sapins et haies redessinés (aiguilles, neige), mêmes couleurs.");
        break; }
    case 16: {                                     /* tissus HD des costumes (costumes.c) */
        int s_tis = costumes_on;
        costumes_on = 1; r1 = rendre(S2, -1, -1, -1, -1, -1, 0, RR_WHAT_TISSU, 1, box);
        if (r1 & 2) boite_cadre(box, 0.2, 0.35, 1.3, &cx, &cy, &z); else { cx = 0.5; cy = 0.5; z = 0.3; }
        if (r1) recadrer(&cote[1], cx, cy, z);
        costumes_on = 0; r0 = rendre(S2, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        costumes_on = s_tis;
        etiq_actuel = s_tis ? 1 : 0;
        if (!(r1 & 2)) snprintf(note, sizeof note, "Pas de rider reconnu dans cette image (visible à l'écran des riders et en course).");
        else snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Détail agrandi : mailles, fils de la toile, grain du nylon sur les vêtements, mêmes couleurs.");
        break; }
    case 10:                                        /* neige poudreuse */
        r1 = rendre(S2, -1, -1, -1, 1, -1, RR_SNOW, RR_WHAT_SNOW, 1, box);
        if (r1 & 2) { boite_cadre(box, 0.35, 0.35, 1, &cx, &cy, &z); if (cy < 0.5) cy = 0.5; if (cy > 0.7) cy = 0.7; } else { cx = 0.5; cy = 0.65; z = 0.35; }
        if (r1) recadrer(&cote[1], cx, cy, z);
        r0 = rendre(S2, -1, -1, -1, 0, -1, RR_NOSNOW, 0, 1, 0); if (r0) recadrer(&cote[0], cx, cy, z);
        etiq_actuel = fx_snow ? 1 : 0;
        if (!(r1 & 2)) snprintf(note, sizeof note, "Pas de neige dans cette image (visible en course).");
        else snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Détail agrandi : relief et paillettes de la neige (effet dans l'image, le jeu ne change pas).");
        break;
    case 11:                                       /* éclairage réaliste */
        r1 = rendre(S2, -1, -1, -1, -1, 1, 0, RR_WHAT_3D, 1, box);
        if (r1) recadrer(&cote[1], 0.5, 0.5, 0.7);
        r0 = rendre(S2, -1, -1, -1, -1, 0, 0, 0, 1, 0); if (r0) recadrer(&cote[0], 0.5, 0.5, 0.7);
        etiq_actuel = fx_light ? 1 : 0;
        if (!(r1 & 2)) snprintf(note, sizeof note, "Pas de décor en 3D dans cette image (visible en course).");
        else snprintf(note, sizeof note, S == 1 ? "Aperçu en x2 : sans effet en résolution x1." : "Occlusion ambiante (creux assombris) et brume au loin.");
        break;
    case 12:                                       /* images fluides : image du jeu, puis image intermédiaire */
        snprintf(etiq[0], sizeof etiq[0], "image du jeu"); snprintf(etiq[1], sizeof etiq[1], "intermédiaire");
        r0 = rendre(S, -1, -1, -1, -1, -1, 0, 0, 1, 0); if (r0) recadrer(&cote[0], 0.5, 0.6, 0.45);
        r1 = rendre(S, -1, -1, -1, -1, -1, 0, 0, 0.5, 0); if (r1) recadrer(&cote[1], 0.5, 0.6, 0.45);
        etiq_actuel = cfg.interp ? 1 : 0;
        if (!(r1 & 4)) snprintf(note, sizeof note, "Pas d'image intermédiaire ici : les deux dernières images du jeu diffèrent trop (rouvrir en pleine descente).");
        else snprintf(note, sizeof note, "Une image calculée entre deux images du jeu (sommets glissés) : le mouvement passe de 25 à 50 et plus.");
        break;
    default: sans_images = 1; break;
    }
    if (!sans_images && !(r0 && r1)) { sans_images = 1; snprintf(note, sizeof note, "Pas encore d'image du jeu à montrer."); }
    derniere_ms = maintenant() - t0;
}

static void texte(HDC dc, int x, int y, const char *u8) {
    wchar_t w[256]; int n = MultiByteToWideChar(CP_UTF8, 0, u8, -1, w, 256); if (n > 0) TextOutW(dc, x, y, w, n - 1);
}
static int texte_l(HDC dc, const char *u8) {
    wchar_t w[256]; int n = MultiByteToWideChar(CP_UTF8, 0, u8, -1, w, 256); SIZE sz = { 0, 0 };
    if (n > 0) GetTextExtentPoint32W(dc, w, n - 1, &sz); return sz.cx;
}
static void rect_plein(HDC dc, int x0, int y0, int x1, int y1, COLORREF c) { RECT r = { x0, y0, x1, y1 }; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b); }
static void cadre(HDC dc, int x0, int y0, int x1, int y1, COLORREF c) { RECT r = { x0, y0, x1, y1 }; HBRUSH b = CreateSolidBrush(c); FrameRect(dc, &r, b); DeleteObject(b); }

/* image 32 bits étirée dans le rectangle */
static void blit(HDC dc, const Img *im, int x, int y, int w, int h, int lisse) {
    if (!im->ok || w <= 0 || h <= 0) return;
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = im->w; bi.bmiHeader.biHeight = -im->h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, lisse ? HALFTONE : COLORONCOLOR); SetBrushOrgEx(dc, 0, 0, 0);
    StretchDIBits(dc, x, y, w, h, 0, 0, im->w, im->h, im->px, &bi, DIB_RGB_COLORS, SRCCOPY);
}

/* la note coupée aux espaces en NL lignes au plus (la dernière tronquée avec « … ») ; renvoie le nombre de lignes */
#define NL 3
static int note_lignes(HDC dc, int larg, char l[NL][160]) {
    const char *p = note; int n = 0;
    while (*p && n < NL) {
        snprintf(l[n], 160, "%s", p);
        if (texte_l(dc, l[n]) <= larg) { n++; p += strlen(p); break; }
        int coupe = -1;
        for (int i = 0; l[n][i]; i++) if (l[n][i] == ' ') { l[n][i] = 0; int ok = texte_l(dc, l[n]) <= larg; l[n][i] = ' '; if (ok) coupe = i; else break; }
        if (coupe <= 0) { coupe = (int)strlen(l[n]); }   /* un seul mot trop long : tel quel */
        l[n][coupe] = 0; p += coupe; while (*p == ' ') p++;
        n++;
    }
    if (*p && n == NL) { size_t k = strlen(l[NL - 1]); if (k > 3) snprintf(l[NL - 1] + k - 1, 160 - (k - 1), "…"); }
    return n;
}
static void note_dessine(HDC dc, int x0, int x1, int ybas, int fh) {
    if (!note[0]) return;
    char l[NL][160]; int n = note_lignes(dc, x1 - x0, l);
    for (int i = 0; i < n; i++) texte(dc, x0, ybas - fh * (n - i), l[i]);
}

void apercu_dessine(HDC dc, int x0, int y0, int x1, int y1, HFONT police, HFONT petite, int lisse) {
    COLORREF jaune = RGB(240, 200, 40), gris = RGB(150, 160, 190), bord = RGB(90, 96, 130), noir = RGB(0, 0, 0);
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, petite);
    TEXTMETRICW tm; GetTextMetricsW(dc, &tm); int fh = tm.tmHeight;
    int th = fh + 4;                                                   /* hauteur d'une étiquette */
    char nl[NL][160]; int nlignes = note[0] ? note_lignes(dc, x1 - x0, nl) : 0;
    int ynote = y1 - nlignes * fh, ymax = ynote - (nlignes ? fh / 2 : 0);   /* bas des images */
    SetTextColor(dc, gris);
    if (sans_images || !cote[0].ok || !cote[1].ok) { note_dessine(dc, x0, x1, (y0 + y1 + nlignes * fh) / 2, fh); return; }   /* note seule, au milieu */
    int cw = x1 - x0, chh = ymax - y0, gap = fh / 2;
    /* format des images : celui de l'image affichée (4:3, ou 16:9 étiré) ; la ligne « format » montre les deux */
    int an0 = 4, ad0 = 3, an1 = 4, ad1 = 3;
    if (disposition == 1) { an1 = 16; ad1 = 9; } else if (disposition == 3 || (wide_cur && course_cur)) { an0 = an1 = 16; ad0 = ad1 = 9; }
    /* côte à côte ou l'une sous l'autre : la disposition qui donne les plus grandes images */
    int iw_a = (cw - gap) / 2, ih_a = iw_a * ad0 / an0;
    if (ih_a + th > chh) { ih_a = chh - th; iw_a = ih_a * an0 / ad0; }
    int ih_b = (chh - 2 * th - gap) / 2, iw_b = ih_b * an0 / ad0;
    if (iw_b > cw) { iw_b = cw; ih_b = iw_b * ad0 / an0; }
    int cote_a_cote = iw_a >= iw_b;
    int iw = cote_a_cote ? iw_a : iw_b, ih = cote_a_cote ? ih_a : ih_b;
    int bloc_w = cote_a_cote ? iw * 2 + gap : iw, bloc_h = cote_a_cote ? th + ih : 2 * (th + ih) + gap;
    int bx = x0 + (cw - bloc_w) / 2, by = y0 + (chh - bloc_h) / 2;
    for (int c = 0; c < 2; c++) {
        int x = cote_a_cote ? bx + c * (iw + gap) : bx, y = cote_a_cote ? by : by + c * (th + ih + gap);
        int w = iw, h = c ? iw * ad1 / an1 : ih, yimg = y + th + (ih - h) / 2;   /* l'image 16:9 de la ligne « format » est moins haute */
        int actuel = c == etiq_actuel;
        SelectObject(dc, petite); SetTextColor(dc, actuel ? jaune : gris);
        char e[48]; snprintf(e, sizeof e, "%s%s", etiq[c], actuel ? "  (réglage actuel)" : "");
        if (texte_l(dc, e) > w) snprintf(e, sizeof e, "%s%s", etiq[c], actuel ? " *" : "");
        texte(dc, x, y, e);
        rect_plein(dc, x, yimg, x + w, yimg + h, noir);
        if (bandes[c]) {                                               /* image 4:3 entre deux bandes dans un cadre 16:9 */
            int w43 = h * 4 / 3; blit(dc, &cote[1], x + (w - w43) / 2, yimg, w43, h, lisse);
        } else blit(dc, &cote[c], x, yimg, w, h, disposition == 2 ? c : lisse);
        cadre(dc, x - 1, yimg - 1, x + w + 1, yimg + h + 1, actuel ? jaune : bord);
    }
    SelectObject(dc, petite); SetTextColor(dc, gris);
    note_dessine(dc, x0, x1, y1, fh);
    (void)police;
}
#endif
