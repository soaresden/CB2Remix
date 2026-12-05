/* Cool Boarders 2 natif : fenêtre Windows, manette, cadence 50 Hz (60 Hz : disque américain), démarrage rapide.
 * Usage : cb2native.exe [options] disque.chd|disque.cue|disque.bin|disque.iso
 *   (BIN/CUE à un ou plusieurs .bin, .bin seul, .iso : voir cdrom.c ; un .iso n'a ni musique ni son des films)
 *   --bios fichier       BIOS PlayStation du joueur (défaut : scph5502.bin à côté de l'exe ou dans emu/sys ; disque
 *                        américain : scph1001.bin, scph5501.bin…)
 *   --musiques-de disque l'autre version du jeu (Europe <-> USA) : ses musiques à la place de celles du disque
 *   --logo               démarrage complet par le BIOS (logo PlayStation) au lieu du démarrage rapide
 *   --toc                format de l'image et table des pistes (début, prégap, audio présent ou non), puis sortie
 *   --headless N         sans fenêtre : N images puis sortie (tests)
 *   --cpu N              cycles comptés par instruction (2 ; 1 = processeur émulé deux fois plus rapide)
 *   --exec MODE          interp (instruction par instruction), blocs (interpréteur par blocs), recomp (code traduit en C
 *                        quand il existe, défaut)
 *   --collect fichier    note les blocs exécutés (ajoutés au fichier) ; en fenêtre : cb2native_blocs.bin à côté de l'exe
 *   --gen-c dossier      traduit en C les blocs notés (avec --collect ; sans disque : rien d'autre)
 *   --profile fichier    instructions exécutées par bloc traduit (adresse, nombre)
 *   --couverture L R     appels de chaque fonction de la liste L (tools/fonctions.py tout) avec son code d'origine -> R
 *   --verifier           compare chaque fonction lisible (src/game) au code d'origine, appel par appel
 *   --verifier-seulement a,b   même chose pour ces fonctions seulement (les autres : version lisible)
 *   --sans-lisible       code d'origine traduit partout (pas de fonctions lisibles)
 *   --hash fichier       empreinte de la RAM et des registres à chaque image (comparaison des modes)
 *   --vbench F           test de vitesse : VBlank par seconde (jeu, dessin et image affichée) à partir de l'image F
 *   --ibench F           test de vitesse : 2 images interpolées par VBlank, temps moyen à partir de l'image F
 *   --interp             enregistre les images pour l'interpolation ; --ishot F:alpha:img.png capture l'image
 *                        interpolée (alpha 0 : image précédente du jeu, 1 : dernière) à l'image F ; --tshot F:r:img.png
 *                        capture ce que montrerait la fenêtre r VBlank avant la fin de l'image F
 *   --no-perspective     textures plaquées sans perspective, comme la console
 *   --hdtex / --no-hdtex textures lissées en x2..x4 (essai) / d'origine
 *   --arbres / --no-arbres arbres redessinés en x2..x4 (sapins, haies ; en test : coupés sauf --arbres)
 *   --no-textes          textes du jeu d'origine (sinon redessinés en vectoriel en x2..x4)
 *   --no-ciel            fond des courses d'origine (sinon panorama redessiné en x2..x4, ciel.c)
 *   --dump-2d F:fichier  outil : éléments 2D texturés de l'image F et mémoire vidéo (pour tools/hd2d.py)
 *   --dump-3d F:fichier  outil : pareil, triangles du décor 3D compris (kind 3 ; pour tools/arbres.py)
 *   --tissus-hd / --no-tissus-hd tissus HD des costumes des riders en x2..x4 (costumes.c ; en test : coupés sauf --tissus-hd)
 *   --no-subpixel        sommets entiers comme la console (sinon positions exactes du GTE)
 *   --poke F:ADR:VAL     écrit le mot de 16 bits VAL (hexadécimal) à l'adresse ADR de la RAM à l'image F (essais :
 *                        parcours débloqués…)
 *   --neige / --eclairage   effets en x2..x4 : neige poudreuse, éclairage réaliste (sinon cb2native.ini ; coupés en test)
 *   --vitesse            effet en x2..x4 : sensation de vitesse (neige au visage, vitesse.c ; sinon cb2native.ini)
 *   --scale N            résolution interne x1..x4 (sinon cb2native.ini ; x1 en test)
 *   --shot F:fichier     capture PNG à l'image F (répétable, mode headless)
 *   --menu-shot T img    à la fin : la fenêtre (960 x 720) avec le menu ouvert sur l'onglet T ; --menu-ligne N : ligne
 *                        choisie (aperçu « sans / avec » de l'onglet AFFICHAGE), --menu-taille LxH : taille de la fenêtre,
 *                        --format N : format de l'image (1 : 4:3, 2 : 16:9)
 *   --press F-G:BOUTONS  boutons tenus des images F à G (ex. 300-310:START ; noms : CROSS CIRCLE SQUARE TRIANGLE
 *                        START SELECT UP DOWN LEFT RIGHT L1 R1 L2 R2, séparés par +)
 *   --fenetre-test N:dossier:pas   en fenêtre : boutons de --press/--hasard, image affichée enregistrée toutes les
 *                        « pas » images (dossier/f_IMAGE.png), sortie à l'image N
 *   --hasard F-G:GRAINE  de F à G, un bouton tiré au hasard (graine donnée) toutes les 8 images, tenu 3 images : pour
 *                        parcourir menus et modes au hasard (tests de --verifier)
 *   --savestate F:fichier  sauvegarde rapide (état complet de la machine) prise juste après l'image F (etat.c)
 *   --loadstate fichier  la partie part de cette sauvegarde rapide (même disque) et reprend à son image
 *   --passer-intro       démarrage à l'écran titre (sans avertissement, présentation ni film d'ouverture)
 *   --jauge              jauge de charge des figures ; --trace-jauge : état du saut et charges du rider à chaque image
 *   --ecran F:fichier    capture de ce que montre la fenêtre (960 x 720 : jauge, bandeau) à l'image F
 *   --16-9               format 16:9 forcé (comme le menu AFFICHAGE) ; --no-large : écrans 2D en 4:3 à bandes noires
 *                        (sinon recomposés à la largeur de l'écran, large.c) ; --ecart N : éléments 0 en place,
 *                        1 collés aux bords suivis (défaut), 2 écartés proportionnellement
 *   --client LxH         en fenêtre : taille imposée de la zone d'affichage (mesures) ; PERF=1 (environnement) : temps
 *                        par étape du fil principal et du présentateur sur la sortie d'erreur toutes les 250 images
 *   --record F-G:dossier[:LxH]  enregistre les images F à G : video.rgb (rgb24, 60 i/s, toile 1920 x 1080 par défaut,
 *                        4:3 au milieu ou 16:9 plein cadre selon la scène, images interpolées avec --interp) + audio.wav
 *                        (mixage final) + info.txt ; montage : tools/promo.py (record.c)
 *   --perso dossier      tenues et planches perso de dossier/customcostumes et dossier/customboards (en fenêtre : ceux
 *                        d'à côté de l'exe ; en test, seulement avec cette option) ; --perso-dump F : secteurs servis
 *                        à la place de ceux du disque, et carte vue par le jeu (F.mcd), pour les comparer au site (custom.c)
 */
#include <setjmp.h>
#include "psx.h"
#include "menu.h"
#include "ciel.h"
#include "fx.h"
#include "costumes.h"
#include "large.h"
#include "apercu.h"
#include "record.h"
#include "vitesse.h"
#include "custom.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <mmsystem.h>
#endif

static Psx machine;
extern u32 n_irq;
extern int rc_mode, rc_collecting; extern u64 rc_hits, rc_misses;
void rc_collect_load(const char *path); int rc_collect_save(const char *path); int rc_generate(const char *dir);

/* ------------------------------------------------------------------ boutons */
enum { B_SELECT = 1 << 0, B_START = 1 << 3, B_UP = 1 << 4, B_RIGHT = 1 << 5, B_DOWN = 1 << 6, B_LEFT = 1 << 7,
       B_L2 = 1 << 8, B_R2 = 1 << 9, B_L1 = 1 << 10, B_R1 = 1 << 11, B_TRIANGLE = 1 << 12, B_CIRCLE = 1 << 13,
       B_CROSS = 1 << 14, B_SQUARE = 1 << 15 };
static const struct { const char *n; u16 b; } bnames[] = {
    { "CROSS", B_CROSS }, { "CIRCLE", B_CIRCLE }, { "SQUARE", B_SQUARE }, { "TRIANGLE", B_TRIANGLE }, { "START", B_START },
    { "SELECT", B_SELECT }, { "UP", B_UP }, { "DOWN", B_DOWN }, { "LEFT", B_LEFT }, { "RIGHT", B_RIGHT },
    { "L1", B_L1 }, { "R1", B_R1 }, { "L2", B_L2 }, { "R2", B_R2 } };

static u16 parse_buttons(const char *s) {
    u16 b = 0; char tmp[256]; strncpy(tmp, s, 255); tmp[255] = 0;
    for (char *t = strtok(tmp, "+,"); t; t = strtok(0, "+,"))
        for (size_t i = 0; i < sizeof bnames / sizeof *bnames; i++) if (!strcmp(t, bnames[i].n)) b |= bnames[i].b;
    return b;
}

/* ------------------------------------------------------------------ fichiers */
static int load_file(const char *path, void *dst, size_t n) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    size_t r = fread(dst, 1, n, f); fclose(f); return r == n;
}

/* appelé à chaque VBlank pris pendant un appel fait depuis le C lisible (game.c) */
extern void (*game_vblank_hook)(void);

static int fastboot = 1, booted, remix_present;

/* Sauvegarde rapide en attente : elle se fait quand la boucle principale a la main (aucune fonction lisible en cours,
 * rien sur la pile du C). Dans certains écrans, une fonction lisible (fin d'image qui attend la VSync) tient toutes
 * les images : après 2 images d'attente, plus aucune fonction lisible n'est lancée (le code d'origine traduit fait le
 * même calcul) jusqu'à ce que la sauvegarde soit faite. */
extern int game_on;
static int etat_wait, etat_game_on = -1;
static int st_save_f = -1, st_saved; static char st_save_path[260]; static const char *st_load_path;   /* --savestate, --loadstate */
static void etat_pending_tick(int pending) {           /* une fois par VBlank */
    if (pending && ++etat_wait > 2 && etat_game_on < 0) { etat_game_on = game_on; game_on = 0; }
}
static void etat_pending_done(void) { if (etat_game_on >= 0) game_on = etat_game_on; etat_game_on = -1; etat_wait = 0; }

static u32 ram32(u32 a) { return *(u32 *)(P->ram + (a & 0x1ffffc)); }
static s32 ram_s32(u32 a) { return (s32)ram32(a); }
static s16 ram_s16(u32 a) { return *(s16 *)(P->ram + (a & 0x1ffffe)); }

/* Passer l'intro (option du menu, coupée par défaut) : au premier démarrage, INIT montre l'écran d'avertissement
 * (carte mémoire absente, copie illégale : 0x8005AF54) puis la présentation (« Sony Computer Entertainment Europe
 * presents », logo UEP : 0x8005BA0C) ; MODE_SEL joue ensuite le film d'ouverture (0x800687B0, film 0) avant l'écran
 * titre. Chacun de ces trois appels est reconnu au moment où le processeur arrive dans la fonction appelée : adresse
 * de retour = l'appel attendu, et le mot de cet appel (jal) est bien celui de l'overlay chargé (INIT et MODE_SEL ont
 * le même 0x8005AF0C). La fonction rend la main tout de suite, comme si elle était finie (aucune ne rend de valeur
 * utilisée) : le reste du démarrage se fait comme d'habitude (lecture de la carte mémoire, table des fichiers, réglages,
 * écran titre). Pas de retouche de la mémoire du jeu. */
static int skip_intro;
/* Les fichiers mis en file par INIT se lisent au rythme du lecteur (double vitesse) pendant la présentation et le
 * film : sans eux, environ 6 secondes d'écran noir avant l'écran titre. En fenêtre, ce temps passe en accéléré (comme
 * Tab tenu : même calcul, sans attendre la cadence de 50 images/s) jusqu'au film sauté, au plus 3 000 images. */
static int intro_ff;
static void intro_skip(void) {
    static const struct { u32 fn, call, jal; } S[] = {
        { 0x8005AF54, 0x8005AF0C, 0x0C016BD5 },        /* INIT : écran d'avertissement */
        { 0x8005BA0C, 0x8005AF24, 0x0C016E83 },        /* INIT : présentation */
        { 0x800687B0, 0x8005AF0C, 0x0C01A1EC } };      /* MODE_SEL : film d'ouverture */
    Cpu *c = &P->cpu;
    for (int i = 0; i < 3; i++)
        if (c->pc == S[i].fn && c->r[31] == S[i].call + 8 && ram32(S[i].call) == S[i].jal) {
            c->pc = c->r[31]; c->next_pc = c->pc + 4;
            if (i == 2) intro_ff = 0;
            return;
        }
}

/* une image : le processeur tourne jusqu'au VBlank */
static void run_frame(void) {
    P->frame_done = 0;
    while (!P->frame_done) {
        if (fastboot && !booted && P->cpu.pc == 0x80030000) {   /* shell du BIOS (logo) : retour immédiat, le BIOS lance le disque */
            booted = 1;
            P->cpu.pc = P->cpu.r[31]; P->cpu.next_pc = P->cpu.pc + 4;
        }
        if (skip_intro && P->cpu.pc >= 0x8005AF54 && P->cpu.pc <= 0x800687B0) intro_skip();
        if (rc_mode) cpu_block(); else cpu_step();
        hw_tick();
    }
}

/* Overlay de course chargé : le 16:9 n'y vaut que là (le menu BOARDER, rider en 3D, n'utilise pas la matrice élargie),
 * la sensation de vitesse aussi. Overlay reconnu à ses 32 premiers octets en mémoire (0x8005AEA8), lus sur le disque au
 * premier besoin. */
enum { OVL_SBC1, OVL_SBC2, OVL_FREE, OVL_BP, OVL_HP, OVL_OMT, OVL_TM, OVL_VS, OVL_COMB, OVL_N };
static u8 race_sig[OVL_N][32]; static int race_have[OVL_N], race_init;
static int race_ovl(void) {                   /* overlay de course chargé (OVL_…), -1 si aucun */
    if (!race_init) {
        static const char *nm[OVL_N] = { "SBC1.BIN", "SBC2.BIN", "FREE.BIN", "BP.BIN", "HP.BIN", "OMT.BIN", "TM.BIN", "VS.BIN", "COMB.BIN" };
        race_init = 1;
        for (int i = 0; i < OVL_N; i++) { u32 l, sz; u8 b[2048]; if (iso_find(nm[i], &l, &sz) && sz >= 32 && cd_read_sector_user(l, b)) { memcpy(race_sig[i], b, 32); race_have[i] = 1; } }
    }
    for (int i = 0; i < OVL_N; i++) if (race_have[i] && !memcmp(P->ram + (cb2_ovl & 0x1fffff), race_sig[i], 32)) return i;
    return -1;
}
static int race_now(void) { return race_ovl() >= 0; }

/* ------------------------------------------------------------------ image affichée -> pixels 32 bits */
#define FB_MAX (2560 * 2304)          /* 640 x 576 en x4 */
static u32 fb_bufs[2][FB_MAX]; static u32 *fb = fb_bufs[0]; static int fb_w, fb_h;   /* deux images : l'une se remplit pendant que l'autre est montrée (présentateur) */
static int fb_wide;                   /* fb est un écran 2D recomposé en 16:9 (large.c) */
static int classic;                   /* graphismes d'origine (F2) */
#ifdef _WIN32
static int want_wide(void), scene_wide(void);
/* écran 2D à recomposer en 16:9 : format 16:9 voulu, nouveaux graphismes, et pas une image 3D de course */
static int large_want(void) { return large_on && !classic && want_wide() && !scene_wide(); }
#endif

/* image 15 bits d'une mémoire vidéo à l'échelle S (coin x, y et taille w, h en pixels d'origine) */
static u32 c15[32768];                /* couleur 15 bits -> 32 bits */
/* mesure (PERF=1, fenêtre) : ms cumulées par étape, résumé sur la sortie d'erreur toutes les 250 images */
static int perf_on; static double pf[12]; static int pf_n, pf_shown; static double pf_out, pf_t0;
extern double gpu_perf[8]; extern int gpu_perf_on;
#ifdef _WIN32
static double now_ms(void) { static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / (double)f.QuadPart; }
#else
static double now_ms(void) { return 0; }
#endif
static struct { const u16 *buf; int st, S, X, Y, W, H; } cv;   /* conversion 15 -> 32 bits, par bandes de lignes sur tous les cœurs */
static void conv_part(int t, int N) {
    for (int j = t; j < cv.H; j += N) {
        const u16 *row = cv.buf + (size_t)((cv.Y + j) % (512 * cv.S)) * cv.st;
        u32 *o = fb + (size_t)j * cv.W;
        if (cv.X + cv.W <= cv.st) { const u16 *r = row + cv.X; for (int i = 0; i < cv.W; i++) o[i] = c15[r[i] & 0x7fff]; }
        else for (int i = 0; i < cv.W; i++) o[i] = c15[row[(cv.X + i) % cv.st] & 0x7fff];
    }
}
static void grab_from(const u16 *buf, int S, int x, int y, int w, int h) {
    if (!c15[0x7fff]) for (u32 c = 0; c < 32768; c++) c15[c] = (c & 31) << 19 | ((c >> 5) & 31) << 11 | ((c >> 10) & 31) << 3;
    int st = 1024 * S, W = w * S, H = h * S, X = x * S, Y = y * S;
    double t0 = perf_on ? now_ms() : 0;
    fb_w = W; fb_h = H;
    cv.buf = buf; cv.st = st; cv.S = S; cv.X = X; cv.Y = Y; cv.W = W; cv.H = H;
    gpu_parallel(conv_part);
    if (perf_on) { double t1 = now_ms(); pf[2] += t1 - t0; t0 = t1; }
    fx_post(fb, buf, S, X, Y, W, H);                   /* neige poudreuse, éclairage (fx.c) */
    if (fx_speed && S > 1) { vit_course = race_now(); vit_post(fb, buf, S, X, Y, W, H); }   /* sensation de vitesse (vitesse.c) */
    if (perf_on) pf[3] += now_ms() - t0;
}

static void grab(void) {
    int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24);
    if (w <= 0) { fb_w = 320; fb_h = 240; memset(fb, 0, sizeof(u32) * fb_w * fb_h); return; }
    if (h > 576) h = 576;
    gpu_hv_refresh(); gpu_flush();              /* mode fluide : l'image agrandie n'est dessinée qu'au besoin (gpu.c, rec_flip) */
#ifdef _WIN32
    if (large_want() && large_grab(fb, &fb_w, &fb_h, FB_MAX)) { fb_wide = 1; return; }   /* écran 2D recomposé en 16:9 */
#endif
    fb_wide = 0; large_invalidate();
    if (gpu_hvram && !is24) { grab_from(gpu_hvram, gpu_scale, x, y, w, h); return; }   /* image agrandie (les films en 24 bits restent à la taille d'origine) */
    fb_w = w; fb_h = h;
    for (int j = 0; j < h; j++) {
        const u16 *row = gpu_vram + ((y + j) & 511) * 1024;
        u32 *o = fb + j * w;
        if (is24) {
            const u8 *b = (const u8 *)row;
            for (int i = 0; i < w; i++) { int k = (x * 2 + i * 3) & 2047; o[i] = (u32)b[k] << 16 | (u32)b[(k + 1) & 2047] << 8 | b[(k + 2) & 2047]; }
        } else for (int i = 0; i < w; i++) {
            u16 c = row[(x + i) & 1023];
            u32 r = (c & 31) << 3, g = ((c >> 5) & 31) << 3, bl = ((c >> 10) & 31) << 3;
            o[i] = r << 16 | g << 8 | bl;
        }
    }
}

/* capture PNG (compression « stockée » : pas besoin de zlib) */
static u32 crc_tab[256];
static u32 crc32_(u32 c, const u8 *p, size_t n) {
    if (!crc_tab[1]) for (u32 i = 0; i < 256; i++) { u32 k = i; for (int j = 0; j < 8; j++) k = (k & 1) ? 0xedb88320u ^ (k >> 1) : k >> 1; crc_tab[i] = k; }
    c = ~c; while (n--) c = crc_tab[(c ^ *p++) & 255] ^ (c >> 8); return ~c;
}
static void be32(u8 *p, u32 v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (u8)v; }
static void chunk(FILE *f, const char *t, const u8 *d, u32 n) {
    u8 h[8]; be32(h, n); memcpy(h + 4, t, 4); fwrite(h, 1, 8, f); if (n) fwrite(d, 1, n, f);
    u32 c = crc32_(0, (const u8 *)t, 4); c = crc32_(c, d, n); u8 e[4]; be32(e, c); fwrite(e, 1, 4, f);
}
int spu_out_pull(s16 *dst, int n);
static void save_png_buf(const char *path, const u32 *img, int w, int h) {
    FILE *f = fopen(path, "wb"); if (!f) return; size_t rl = (size_t)w * 3 + 1, raw_n = rl * h;
    u8 *raw = malloc(raw_n);
    for (int j = 0; j < h; j++) { u8 *o = raw + j * rl; *o++ = 0; for (int i = 0; i < w; i++) { u32 c = img[j * w + i]; *o++ = c >> 16; *o++ = c >> 8; *o++ = (u8)c; } }
    size_t nb = (raw_n + 65534) / 65535; u8 *z = malloc(2 + raw_n + nb * 5 + 4); size_t k = 0;
    z[k++] = 0x78; z[k++] = 0x01;
    for (size_t o = 0; o < raw_n; o += 65535) {
        u32 n = (u32)(raw_n - o < 65535 ? raw_n - o : 65535);
        z[k++] = o + n >= raw_n; z[k++] = (u8)n; z[k++] = n >> 8; z[k++] = (u8)~n; z[k++] = (u8)(~n >> 8);
        memcpy(z + k, raw + o, n); k += n;
    }
    u32 a = 1, b = 0; for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    be32(z + k, b << 16 | a); k += 4;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    u8 ih[13]; be32(ih, w); be32(ih + 4, h); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
    chunk(f, "IHDR", ih, 13); chunk(f, "IDAT", z, (u32)k); chunk(f, "IEND", 0, 0);
    fclose(f); free(raw); free(z);
}
/* image interpolée à l'instant t (en VBlank émulés, fractionnaire) ; l'image réelle si l'interpolation n'est pas possible */
static void grab_at(double t, double force_alpha) {
    int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24);
    u32 shown, dt;
#ifdef _WIN32
    if (w > 0 && !is24 && large_want()) { gpu_flush(); if (large_grab(fb, &fb_w, &fb_h, FB_MAX)) { fb_wide = 1; return; } }   /* écran 2D recomposé en 16:9 (image fixe : rien à interpoler) */
#endif
    int st = w > 0 && !is24 ? gpu_interp_info(&shown, &dt) : 0;
    if (st) {
        double a = st == 2 ? 1 : force_alpha >= 0 ? force_alpha : (t - shown) / dt;
        int dx, dy;
        if (h > 576) h = 576;
        double t0 = perf_on ? now_ms() : 0;
        int ok = gpu_interp_render(a, &dx, &dy);
        if (perf_on) pf[1] += now_ms() - t0;
        if (ok) { fb_wide = 0; large_invalidate(); vit_alpha = (float)a; grab_from(gpu_ivram, gpu_scale, dx, dy, w, h); vit_alpha = 1; return; }
    }
    grab();
}
static void save_png(const char *path) { save_png_buf(path, fb, fb_w, fb_h); }
static const u32 *rec_grab(double t, int *w, int *h) { grab_at(t, -1); *w = fb_w; *h = fb_h; return fb; }   /* --record */

/* ------------------------------------------------------------------ fenêtre */
#ifdef _WIN32
static HWND wnd; static volatile int running = 1;
static u16 key_buttons;
static int turbo;

static const struct { int vk; u16 b; } keymap[] = {
    { VK_UP, B_UP }, { VK_DOWN, B_DOWN }, { VK_LEFT, B_LEFT }, { VK_RIGHT, B_RIGHT },
    { 'X', B_CROSS }, { 'C', B_CIRCLE }, { 'S', B_SQUARE }, { 'D', B_TRIANGLE },
    { VK_RETURN, B_START }, { VK_BACK, B_SELECT }, { VK_RSHIFT, B_SELECT },
    { 'Q', B_L1 }, { 'E', B_R1 }, { 'A', B_L2 }, { 'Z', B_R2 } };

/* ------------------------------------------------------------------ fenêtre : taille, plein écran */
static WINDOWPLACEMENT wp_saved = { sizeof(WINDOWPLACEMENT) };
static int is_full, win_wide, cli_w, cli_h;   /* --client WxH (test) : taille imposée de la zone d'affichage */
/* image 16:9 : format choisi dans le menu, ou option WIDESCREEN du Remix (mode auto) */
static int want_wide(void) { return cfg.aspect == 2 || (cfg.aspect == 0 && remix_widescreen()); }
/* Seules les images 3D sont rendues en 16:9 par le jeu (matrice de vue) : les écrans 2D (chargements, vidéos, écran
 * titre, menus) restent en 4:3, montrés avec des bandes noires sur les côtés. Image 3D : le GTE a projeté des sommets
 * depuis moins de 12 VBlank (le jeu dessine une image toutes les 2 ou 3 VBlank). */
static u32 w3_seen; static u64 w3_n, w3_last;
static int w3_race;
static void scene_tick(void) { w3_n++; if (gte_rtp_total != w3_seen) { w3_seen = gte_rtp_total; w3_last = w3_n; } if (want_wide()) w3_race = race_now(); }
static int scene_wide(void) { return want_wide() && w3_race && w3_n - w3_last < 12; }
static void apply_window(void) {
    if (cfg.fullscreen && !is_full) {
        GetWindowPlacement(wnd, &wp_saved);
        MONITORINFO mi = { sizeof mi }; GetMonitorInfo(MonitorFromWindow(wnd, MONITOR_DEFAULTTOPRIMARY), &mi);
        SetWindowLong(wnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED);
        is_full = 1;
    } else if (!cfg.fullscreen && is_full) {
        SetWindowLong(wnd, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        SetWindowPlacement(wnd, &wp_saved);
        SetWindowPos(wnd, 0, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        is_full = 0;
    }
    win_wide = want_wide();
    if (!is_full) {   /* fenêtre au format de l'image : 4:3, ou 16:9 (même hauteur, plus large) */
        int h = 480 + cfg.scale * 240, w = win_wide ? h * 16 / 9 : h * 4 / 3;
        if (cli_w > 0 && cli_h > 0) { w = cli_w; h = cli_h; }
        RECT r = { 0, 0, w, h }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        RECT cur; GetClientRect(wnd, &cur);
        if (cur.right != w || cur.bottom != h) SetWindowPos(wnd, 0, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    }
}

static void aq_reset(void);
static void menu_key(int k) { if (menu_input(k)) { apply_window(); aq_reset(); } }

static void classic_toggle(void);
static int etat_req;                          /* sauvegarde rapide demandée : 1 sauver, 2 recharger (faite par etat_do) */
static char etat_path[700];                   /* cb2native_rapide.etat à côté de l'exe */
static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: running = 0; return 0;
    case WM_SYSKEYDOWN:
        if (w == VK_RETURN) { cfg.fullscreen ^= 1; apply_window(); settings_save(); return 0; }   /* Alt+Entrée */
        break;
    case WM_KEYDOWN: case WM_KEYUP: {
        int down = m == WM_KEYDOWN, vk = (int)w;
        if (vk == VK_SHIFT) vk = MapVirtualKey((l >> 16) & 0xff, MAPVK_VSC_TO_VK_EX);
        if (vk == VK_TAB) { turbo = down; return 0; }
        if (vk == VK_F2 && down) { classic_toggle(); return 0; }
        if ((vk == VK_F5 || vk == VK_F9) && down) {          /* sauvegarde rapide : F5 ; la recharger : Maj+F5 ou F9 */
            if (!(l & (1 << 30))) etat_req = vk == VK_F9 || GetKeyState(VK_SHIFT) < 0 ? 2 : 1;
            return 0;
        }
        if (vk == VK_F11 && down) { cfg.fullscreen ^= 1; apply_window(); settings_save(); return 0; }
        if ((vk == VK_F1 || vk == VK_ESCAPE) && down) {
            if (menu_open) menu_key(MK_BACK); else { menu_open = 1; key_buttons = 0; }
            return 0;
        }
        if (menu_open) {
            if (!down) return 0;
            switch (vk) {
            case VK_UP: menu_key(MK_UP); break;
            case VK_DOWN: menu_key(MK_DOWN); break;
            case VK_LEFT: menu_key(MK_LEFT); break;
            case VK_RIGHT: menu_key(MK_RIGHT); break;
            case VK_RETURN: case 'X': case VK_SPACE: menu_key(MK_OK); break;
            case VK_BACK: case 'C': menu_key(MK_BACK); break;
            case 'Q': case VK_PRIOR: menu_key(MK_TAB_PREV); break;
            case 'E': case VK_NEXT: menu_key(MK_TAB_NEXT); break;
            }
            return 0;
        }
        for (size_t i = 0; i < sizeof keymap / sizeof *keymap; i++)
            if (keymap[i].vk == vk) { if (down) key_buttons |= keymap[i].b; else key_buttons &= ~keymap[i].b; }
        return 0;
    }
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProc(h, m, w, l);
}

/* ------------------------------------------------------------------ manette XInput */
typedef DWORD (WINAPI *XInputGetStateFn)(DWORD, XINPUT_STATE *);
static XInputGetStateFn xget;
static WORD xprev;

static u16 pad_xinput(void) {
    if (!xget) return 0;
    XINPUT_STATE s; if (xget(0, &s) != ERROR_SUCCESS) { xprev = 0; return 0; }
    WORD b = s.Gamepad.wButtons; u16 r = 0;
    int lx = s.Gamepad.sThumbLX, ly = s.Gamepad.sThumbLY;
    if (lx < -16000) b |= XINPUT_GAMEPAD_DPAD_LEFT; if (lx > 16000) b |= XINPUT_GAMEPAD_DPAD_RIGHT;
    if (ly > 16000) b |= XINPUT_GAMEPAD_DPAD_UP; if (ly < -16000) b |= XINPUT_GAMEPAD_DPAD_DOWN;
    WORD press = b & ~xprev; xprev = b;
    /* L3 + R3 : menu */
    WORD both = XINPUT_GAMEPAD_LEFT_THUMB | XINPUT_GAMEPAD_RIGHT_THUMB;
    static int r3_alone;   /* clic du stick droit seul (relâché sans L3) : graphismes d'origine <-> nouveaux */
    if (press & XINPUT_GAMEPAD_RIGHT_THUMB) r3_alone = 1;
    if (b & XINPUT_GAMEPAD_LEFT_THUMB) r3_alone = 0;
    /* stick droit enfoncé (sans L3) + LB : sauvegarde rapide ; + RB : la recharger. Le stick droit ne sert pas au jeu :
     * pendant qu'il est enfoncé, LB et RB ne vont pas au jeu, et son relâchement ne bascule plus les graphismes. */
    if ((b & XINPUT_GAMEPAD_RIGHT_THUMB) && !(b & XINPUT_GAMEPAD_LEFT_THUMB)) {
        if (!menu_open && (press & XINPUT_GAMEPAD_LEFT_SHOULDER)) { etat_req = 1; r3_alone = 0; }
        if (!menu_open && (press & XINPUT_GAMEPAD_RIGHT_SHOULDER)) { etat_req = 2; r3_alone = 0; }
        if (b & (XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER)) r3_alone = 0;
        b &= ~(WORD)(XINPUT_GAMEPAD_LEFT_SHOULDER | XINPUT_GAMEPAD_RIGHT_SHOULDER);
    }
    if (!(b & XINPUT_GAMEPAD_RIGHT_THUMB) && r3_alone) { r3_alone = 0; if (!menu_open) classic_toggle(); }
    if ((b & both) == both && (press & both)) { if (menu_open) menu_key(MK_BACK); else menu_open = 1; return 0; }
    if (menu_open) {
        if (press & XINPUT_GAMEPAD_DPAD_UP) menu_key(MK_UP);
        if (press & XINPUT_GAMEPAD_DPAD_DOWN) menu_key(MK_DOWN);
        if (press & XINPUT_GAMEPAD_DPAD_LEFT) menu_key(MK_LEFT);
        if (press & XINPUT_GAMEPAD_DPAD_RIGHT) menu_key(MK_RIGHT);
        if (press & XINPUT_GAMEPAD_A) menu_key(MK_OK);
        if (press & (XINPUT_GAMEPAD_B | XINPUT_GAMEPAD_START)) menu_key(MK_BACK);
        if (press & XINPUT_GAMEPAD_LEFT_SHOULDER) menu_key(MK_TAB_PREV);
        if (press & XINPUT_GAMEPAD_RIGHT_SHOULDER) menu_key(MK_TAB_NEXT);
        return 0;
    }
    if (b & XINPUT_GAMEPAD_DPAD_UP) r |= B_UP; if (b & XINPUT_GAMEPAD_DPAD_DOWN) r |= B_DOWN;
    if (b & XINPUT_GAMEPAD_DPAD_LEFT) r |= B_LEFT; if (b & XINPUT_GAMEPAD_DPAD_RIGHT) r |= B_RIGHT;
    if (b & XINPUT_GAMEPAD_A) r |= B_CROSS; if (b & XINPUT_GAMEPAD_B) r |= B_CIRCLE;
    if (b & XINPUT_GAMEPAD_X) r |= B_SQUARE; if (b & XINPUT_GAMEPAD_Y) r |= B_TRIANGLE;
    if (b & XINPUT_GAMEPAD_START) r |= B_START; if (b & XINPUT_GAMEPAD_BACK) r |= B_SELECT;
    if (b & XINPUT_GAMEPAD_LEFT_SHOULDER) r |= B_L1; if (b & XINPUT_GAMEPAD_RIGHT_SHOULDER) r |= B_R1;
    if (s.Gamepad.bLeftTrigger > 100) r |= B_L2; if (s.Gamepad.bRightTrigger > 100) r |= B_R2;
    return r;
}

/* ------------------------------------------------------------------ son : waveOut, une trame (882 échantillons stéréo) par image */
int spu_out_pull(s16 *dst, int n); u32 spu_out_avail(void);
#define NBUF 12
static HWAVEOUT wo; static WAVEHDR wh[NBUF]; static s16 wbuf[NBUF][2048 * 2]; static int wnext;
static void audio_open(void) {
    WAVEFORMATEX f; memset(&f, 0, sizeof f);
    f.wFormatTag = WAVE_FORMAT_PCM; f.nChannels = 2; f.nSamplesPerSec = 44100; f.wBitsPerSample = 16;
    f.nBlockAlign = 4; f.nAvgBytesPerSec = 44100 * 4;
    if (waveOutOpen(&wo, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { wo = 0; return; }
    for (int i = 0; i < NBUF; i++) { memset(&wh[i], 0, sizeof wh[i]); wh[i].dwFlags = WHDR_DONE; }
}
static void audio_feed(void) {
    s16 tmp[2048 * 2];
    int n = spu_out_pull(tmp, 2048);
    if (!wo || !n) return;
    int queued = 0; for (int i = 0; i < NBUF; i++) if (!(wh[i].dwFlags & WHDR_DONE)) queued++;
    if (queued >= NBUF - 2) return;                         /* trop d'avance (turbo) : on lâche cette trame */
    WAVEHDR *h = &wh[wnext];
    if (!(h->dwFlags & WHDR_DONE)) return;
    if (h->dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(wo, h, sizeof *h);
    for (int i = 0; i < n * 2; i++) wbuf[wnext][i] = (s16)(tmp[i] * cfg.volume / 10);
    memset(h, 0, sizeof *h); h->lpData = (LPSTR)wbuf[wnext]; h->dwBufferLength = (DWORD)n * 4;
    waveOutPrepareHeader(wo, h, sizeof *h); waveOutWrite(wo, h, sizeof *h);
    wnext = (wnext + 1) % NBUF;
}

/* ------------------------------------------------------------------ image + menu, dessinés dans un tampon puis copiés */
static HDC bdc; static HBITMAP bbm; static int bw, bh;
static HFONT font_big, font_txt, font_small;
static u32 dim[FB_MAX];

static void txt(HDC dc, int x, int y, const char *u8) {
    wchar_t w[256]; int n = MultiByteToWideChar(CP_UTF8, 0, u8, -1, w, 256); if (n > 0) TextOutW(dc, x, y, w, n - 1);
}
static int txt_w(HDC dc, const char *u8) {
    wchar_t w[256]; int n = MultiByteToWideChar(CP_UTF8, 0, u8, -1, w, 256); SIZE sz = { 0, 0 };
    if (n > 0) GetTextExtentPoint32W(dc, w, n - 1, &sz); return sz.cx;
}

/* F2 (manette : clic du stick droit seul) : graphismes d'origine <-> nouveaux, à la volée, comme les remasters.
 * D'origine : rendu x1, sommets et placage de la console, textes d'origine ; la cadence et le format ne changent pas. */
/* bandeau en haut à gauche pendant 2 secondes : F2, sauvegarde rapide */
static char notice_txt[200]; static DWORD notice_t, notice_ms = 2000;
static void notice(const char *t) { snprintf(notice_txt, sizeof notice_txt, "%s", t); notice_t = GetTickCount(); notice_ms = 2000; }
static void classic_toggle(void) { classic ^= 1; notice(classic ? "Graphismes d'origine   (F2)" : "Nouveaux graphismes   (F2)"); }
static void draw_notice(HDC dc, int cw, int ch) {
    if (!notice_t || GetTickCount() - notice_t > notice_ms) return;
    const char *t = notice_txt;
    SelectObject(dc, font_txt); SetBkMode(dc, TRANSPARENT);
    int x = ch / 30, y = ch / 30, w = txt_w(dc, t);
    RECT r = { x - 10, y - 6, x + w + 10, y + ch / 30 + 8 }; HBRUSH b = CreateSolidBrush(RGB(16, 18, 30)); FillRect(dc, &r, b); DeleteObject(b);
    HBRUSH e = CreateSolidBrush(RGB(240, 200, 40)); FrameRect(dc, &r, e); DeleteObject(e);
    SetTextColor(dc, RGB(240, 200, 40)); txt(dc, x, y, t);
}

/* ------------------------------------------------------------------ jauge de charge des figures
 * Pendant l'élan d'un saut (rider accroupi, bouton du saut tenu), le jeu accumule les rotations demandées dans le bloc
 * du rider du joueur, avec la même disposition dans SBC1, SBC2, FREE, BP et OMT (air_jump_state et air_spin_keys de
 * src/game/sbc1_g2.c, « trig » = rider + 1844) :
 *   +26   s16  état du saut : 2 élan (accroupi), 3 départ au lâcher, 4 petit saut ;
 *   +1860 s32  rotation avant / arrière demandée : +1 par image du jeu avec haut tenu, -1 avec bas (remise à 0 quand
 *              la direction est lâchée) ;
 *   +1864 s32  rotation de côté demandée : droite +1, gauche -1 ;
 *   +1876 u32  images du jeu où le saut est tenu.
 * Au décollage d'une rotation, la charge est portée à 25 au moins (spin_count) et compte les tours par 10.
 * Mêmes places que dans la version US (0x1A, 0x744, 0x748, 0x754). Le Half Pipe (HP) n'a pas cette charge.
 * L'exe lit ces champs une fois par VBlank et dessine la jauge par-dessus l'image : rien n'est écrit dans le jeu. */
static const u32 RIDERS_OF[OVL_N] = { 0x80090DF0, 0x8009B9A8, 0x800A3DA0, 0x8009FE24, 0, 0x8009C128, 0, 0, 0 };   /* u32[] : riders (le 1er : joueur) */
typedef struct { int st; s32 salto, vrille; u32 tenu; } Charge;
static int charge_read(Charge *c) {
    if (cb2_version != CB2_EUROPE) return 0;   /* adresses européennes */
    int o = race_ovl(); if (o < 0 || !RIDERS_OF[o]) return 0;
    u32 r = ram32(RIDERS_OF[o]);
    if (r < 0x80010000 || r >= 0x801F0000) return 0;
    c->st = ram_s16(r + 26); c->salto = ram_s32(r + 1860); c->vrille = ram_s32(r + 1864); c->tenu = ram32(r + 1876);
    return 1;
}
#define JG_MAX 50                             /* charge qui remplit une branche (5 tours) */
static Charge jg; static u32 jg_until; static int jg_trace, jg_live;
static void jauge_tick(void) {                /* une fois par VBlank */
    if (!cfg.jauge && !jg_trace) return;
    Charge c; int ok = charge_read(&c);
    if (jg_trace && ok) fprintf(stderr, "jauge %u état %d salto %d vrille %d tenu %u\n", P->frames, c.st, c.salto, c.vrille, c.tenu);
    jg_live = ok && c.st == 2 && c.tenu;
    if (jg_live) { jg = c; jg_until = P->frames + 20; }   /* restée 0,4 s après le départ du saut */
    else if (!ok) jg_until = 0;
}
static void fill_rgb(HDC dc, int x0, int y0, int x1, int y1, COLORREF c) {
    RECT r = { x0, y0, x1, y1 }; HBRUSH b = CreateSolidBrush(c); FillRect(dc, &r, b); DeleteObject(b);
}
/* croix dans le coin bas-gauche de l'image : haut / bas = rotation avant / arrière, gauche / droite = de côté ;
 * graduation tous les 10 (un tour), branche pleine à JG_MAX, rouge orangé au-delà ; centre jaune pendant l'élan */
static void draw_jauge(HDC dc, int dx, int dy, int dw, int dh) {
    (void)dw;
    if (!cfg.jauge || !jg_until || P->frames > jg_until) return;
    int L = dh / 13, W = (dh / 64) | 1, m = dh / 240 + 1, g = dh / 24;   /* branche (55 x 11 pour 720 lignes), bord, marge */
    int cx = dx + g + L + W / 2, cy = dy + dh - g - L - W / 2;
    int h = W / 2;
    COLORREF dark = RGB(16, 18, 30), edge = RGB(90, 96, 130), on = RGB(240, 200, 40), over = RGB(255, 110, 50);
    fill_rgb(dc, cx - h - m, cy - L - h - m, cx + h + m + 1, cy + L + h + m + 1, dark);   /* fond en croix */
    fill_rgb(dc, cx - L - h - m, cy - h - m, cx + L + h + m + 1, cy + h + m + 1, dark);
    s32 v[4] = { jg.salto, -jg.salto, jg.vrille, -jg.vrille };   /* haut, bas, droite, gauche */
    for (int k = 0; k < 4; k++) {
        int n = v[k] > 0 ? v[k] : 0, len = (n >= JG_MAX ? L : n * L / JG_MAX);
        int ax0, ay0, ax1, ay1, fx0, fy0, fx1, fy1;          /* branche entière, partie remplie */
        switch (k) {
        case 0: ax0 = cx - h; ax1 = cx + h + 1; ay0 = cy - h - L; ay1 = cy - h; fx0 = ax0; fx1 = ax1; fy1 = ay1; fy0 = ay1 - len; break;
        case 1: ax0 = cx - h; ax1 = cx + h + 1; ay0 = cy + h + 1; ay1 = cy + h + 1 + L; fx0 = ax0; fx1 = ax1; fy0 = ay0; fy1 = ay0 + len; break;
        case 2: ay0 = cy - h; ay1 = cy + h + 1; ax0 = cx + h + 1; ax1 = cx + h + 1 + L; fy0 = ay0; fy1 = ay1; fx0 = ax0; fx1 = ax0 + len; break;
        default: ay0 = cy - h; ay1 = cy + h + 1; ax0 = cx - h - L; ax1 = cx - h; fy0 = ay0; fy1 = ay1; fx1 = ax1; fx0 = ax1 - len; break;
        }
        fill_rgb(dc, ax0, ay0, ax1, ay1, RGB(36, 40, 60));
        if (len) fill_rgb(dc, fx0, fy0, fx1, fy1, n > JG_MAX ? over : on);
        for (int t = 10; t < JG_MAX; t += 10) {                /* graduations */
            int p = t * L / JG_MAX;
            if (k < 2) { int y = k == 0 ? ay1 - p : ay0 + p; fill_rgb(dc, ax0, y, ax1, y + 1, edge); }
            else { int x = k == 2 ? ax0 + p : ax1 - p; fill_rgb(dc, x, ay0, x + 1, ay1, edge); }
        }
        RECT r = { ax0, ay0, ax1, ay1 }; HBRUSH b = CreateSolidBrush(edge); FrameRect(dc, &r, b); DeleteObject(b);
    }
    fill_rgb(dc, cx - h, cy - h, cx + h + 1, cy + h + 1, jg_live ? on : edge);
}

static void draw_menu(HDC dc, int cw, int ch) {
    int pw = cw * 86 / 100, ph = ch * 82 / 100, px = (cw - pw) / 2, py = (ch - ph) / 2;
    HBRUSH bg = CreateSolidBrush(RGB(16, 18, 30)); RECT pr = { px, py, px + pw, py + ph }; FillRect(dc, &pr, bg); DeleteObject(bg);
    HBRUSH edge = CreateSolidBrush(RGB(240, 200, 40)); FrameRect(dc, &pr, edge); DeleteObject(edge);
    SetBkMode(dc, TRANSPARENT);
    int lh = ph / 18;
    SelectObject(dc, font_big); SetTextColor(dc, RGB(240, 200, 40));
    txt(dc, px + lh, py + lh / 2, remix_present ? "COOL BOARDERS 2 REMIX" : "COOL BOARDERS 2");
    /* onglets */
    SelectObject(dc, font_txt);
    int x = px + lh, y = py + lh * 2 + lh / 4;
    for (int t = 0; t < menu_ntabs(); t++) {
        const char *n = menu_tab_name(t);
        if (t < 6 && !remix_present) continue;
        SIZE sz = { txt_w(dc, n), ch / 30 };
        if (t == menu_tab) { RECT r = { x - 6, y - 2, x + sz.cx + 6, y + sz.cy + 4 }; HBRUSH b = CreateSolidBrush(RGB(240, 200, 40)); FillRect(dc, &r, b); DeleteObject(b); SetTextColor(dc, RGB(16, 18, 30)); }
        else SetTextColor(dc, RGB(150, 160, 190));
        txt(dc, x, y, n);
        x += sz.cx + lh;
    }
    MenuLine L[MENU_NL]; int n = menu_lines(L);
    int fh = lh * 3 / 5;                                /* police du pied */
    /* onglet AFFICHAGE : aperçu « sans / avec » de la ligne choisie (apercu.c), dans la place laissée à droite des lignes */
    int perso = menu_tab == menu_tab_perso();      /* onglet PERSO : aperçu de la planche ou de la tenue (custom.c) */
    int vx = px + pw - lh, apercu = menu_tab == 6 || perso, ax0 = 0, ax1 = 0;
    if (apercu) {
        int maxw = 0; for (int i = 0; i < n; i++) { int w = txt_w(dc, L[i].label) + txt_w(dc, L[i].value); if (w > maxw) maxw = w; }
        int colw = pw - 2 * lh - maxw - lh; if (colw > pw / 2) colw = pw / 2;
        if (colw < pw / 5) apercu = 0; else { ax1 = px + pw - lh; ax0 = ax1 - colw; vx = ax0 - lh / 2; }
    }
    y = py + lh * 3 + lh / 3;
    int ytop = y;
    int ybas = py + ph - lh / 3 - fh * 2 - fh / 2 - lh / 3 - (menu_auto_status[0] ? fh * 2 : 0);   /* haut du pied du menu */
    int ls = n > 0 && (ybas - ytop) / n < lh ? (ybas - ytop) / n : lh;    /* interligne : les lignes tiennent toujours au-dessus du pied */
    for (int i = 0; i < n; i++, y += ls) {
        int sel = i == menu_cursor;
        if (sel) { RECT r = { px + lh / 2, y - 2, vx + lh / 2, y + ls - 4 }; HBRUSH b = CreateSolidBrush(RGB(50, 56, 90)); FillRect(dc, &r, b); DeleteObject(b); }
        SetTextColor(dc, sel ? RGB(255, 255, 255) : RGB(200, 205, 220));
        txt(dc, px + lh, y, L[i].label);
        int on = !strcmp(L[i].value, "ON");
        SetTextColor(dc, on ? RGB(90, 230, 120) : !strcmp(L[i].value, "OFF") ? RGB(240, 90, 80) : RGB(240, 200, 40));
        txt(dc, vx - txt_w(dc, L[i].value), y, L[i].value);
    }
    if (apercu && perso) custom_dessine(dc, ax0, ytop, ax1, ybas, menu_cursor);
    else if (apercu) {
        apercu_maj(menu_cursor, want_wide(), race_now());
        apercu_dessine(dc, ax0, ytop, ax1, py + ph - lh / 3 - fh * 2 - fh / 2 - lh / 2 - (menu_auto_status[0] ? fh * 2 : 0), font_txt, font_small, cfg.smooth);   /* au-dessus de la ligne de la qualité automatique */
    }
    SelectObject(dc, font_small); SetTextColor(dc, RGB(130, 140, 170));
    const char *h1 = menu_tab < 6 ? "Effet à la scène suivante (16:9 et chocs : tout de suite). Sauvé avec la carte mémoire."
                   : perso ? "Tenues : effet à la scène suivante. Planche : carte vue par le jeu (le fichier .mcd n'est pas modifié)."
                   : menu_tab == 8 ? "F5 (R3 + LB) : sauvegarde rapide    Maj+F5, F9 (R3 + RB) : la recharger    (carte mémoire non comprise)"
                                  : "F2 (stick droit) : graphismes d'origine / nouveaux    Alt+Entrée, F11 : plein écran    Tab : accéléré";
    const char *h2 = "Haut/Bas : choisir    Gauche/Droite, Entrée (A) : changer    Q/E (LB/RB) : onglet    Échap, F1 (L3+R3) : fermer";
    if (menu_auto_status[0]) {                    /* qualité automatique : ce qui est baissé en ce moment */
        char a[200]; snprintf(a, sizeof a, "Réglage automatique en cours : %s   (CONFORT : Qualité automatique)", menu_auto_status);
        SetTextColor(dc, RGB(240, 200, 40)); txt(dc, px + lh, py + ph - lh / 3 - fh * 4, a); SetTextColor(dc, RGB(130, 140, 170));
    }
    txt(dc, px + lh, py + ph - lh / 3 - fh * 2 - fh / 2, h1);
    txt(dc, px + lh, py + ph - lh / 3 - fh, h2);
}

static void render(HDC dc, int cw, int ch, const u32 *img, int iw, int ih) {
    if (!bdc || bw != cw || bh != ch) {
        if (bdc) { DeleteObject(bbm); DeleteDC(bdc); }
        bdc = CreateCompatibleDC(dc); bbm = CreateCompatibleBitmap(dc, cw, ch); SelectObject(bdc, bbm); bw = cw; bh = ch;
        if (font_big) { DeleteObject(font_big); DeleteObject(font_txt); DeleteObject(font_small); }
        int fh = ch / 30 < 12 ? 12 : ch / 30;
        font_big = CreateFontA(fh * 2, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        font_txt = CreateFontA(fh, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
        font_small = CreateFontA(fh * 3 / 4, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    }
    PatBlt(bdc, 0, 0, cw, ch, BLACKNESS);
    /* format : 4:3, ou 16:9 (le Remix rend alors une image 16:9 compressée en largeur) */
    int wide = fb_wide || scene_wide();          /* course en 16:9, ou écran 2D recomposé (large.c) */
    int an = wide ? 16 : 4, ad = wide ? 9 : 3;
    int dw = cw, dh = cw * ad / an; if (dh > ch) { dh = ch; dw = ch * an / ad; }
    int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
    const u32 *src = img;
    if (menu_open) { for (int i = 0; i < iw * ih; i++) dim[i] = (img[i] >> 2) & 0x3f3f3f; src = dim; }
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = iw; bi.bmiHeader.biHeight = -ih;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(bdc, cfg.smooth ? HALFTONE : COLORONCOLOR); SetBrushOrgEx(bdc, 0, 0, 0);
    StretchDIBits(bdc, dx, dy, dw, dh, 0, 0, iw, ih, src, &bi, DIB_RGB_COLORS, SRCCOPY);
    if (menu_open) draw_menu(bdc, cw, ch);
    else { draw_jauge(bdc, dx, dy, dw, dh); draw_notice(bdc, cw, ch); }
}

/* ------------------------------------------------------------------ présentation sur un fil à part
 * Étirement, copie dans la fenêtre et attente du rafraîchissement (DwmFlush) prenaient 5 à 6 ms par image au fil
 * principal, qui fait aussi l'émulation et le dessin. Deux images : le fil principal remplit l'une (fb) pendant que le
 * présentateur montre l'autre ; present() attend seulement que l'image précédente soit montrée (rythme de l'écran). */
typedef HRESULT (WINAPI *DwmFlushFn)(void);
static DwmFlushFn w_dwm_flush;                /* attente du prochain rafraîchissement de l'écran (composition de Windows) */
static HANDLE pr_ready, pr_idle; static int pr_on;
static FILE *wlog; static int w_smooth;      /* journal (wl_open) ; mode fluide en cours (win_poll) */
static struct { const u32 *img; int w, h; } pr_job;
static double aq_wait;                        /* qualité automatique : ms d'attente (pas de travail) du fil principal */
static void present_now(const u32 *img, int w, int h) {
    RECT rc; GetClientRect(wnd, &rc);
    int cw = rc.right, ch = rc.bottom; if (cw <= 0 || ch <= 0) return;
    double t0 = perf_on ? now_ms() : 0;
    HDC dc = GetDC(wnd);
    render(dc, cw, ch, img, w, h);
    if (perf_on) { double t1 = now_ms(); pf[4] += t1 - t0; t0 = t1; }
    BitBlt(dc, 0, 0, cw, ch, bdc, 0, 0, SRCCOPY);
    ReleaseDC(wnd, dc);
    if (perf_on) { double t1 = now_ms(); pf[5] += t1 - t0; t0 = t1; }
    if (w_dwm_flush && FAILED(w_dwm_flush())) Sleep(4);   /* pas plus vite que l'écran */
    if (perf_on) pf[9] += now_ms() - t0;
}
static DWORD WINAPI presenter(LPVOID a) {
    (void)a;
    for (;;) { WaitForSingleObject(pr_ready, INFINITE); present_now(pr_job.img, pr_job.w, pr_job.h); SetEvent(pr_idle); }
    return 0;
}
static void present(void) {
    if (!pr_on) { present_now(fb, fb_w, fb_h); return; }
    double t0 = now_ms();
    WaitForSingleObject(pr_idle, INFINITE);   /* l'image précédente est montrée (une image d'avance au plus) */
    double t1 = now_ms(); aq_wait += t1 - t0; if (perf_on) pf[6] += t1 - t0;
    pr_job.img = fb; pr_job.w = fb_w; pr_job.h = fb_h;
    fb = fb == fb_bufs[0] ? fb_bufs[1] : fb_bufs[0];   /* le fil principal remplit l'autre image */
    SetEvent(pr_ready);
}
/* ------------------------------------------------------------------ qualité automatique (CONFORT, qualite_auto=1)
 * Budget du fil principal : 16,7 ms par image affichée (émulation comprise) en mode fluide, 90 % d'un VBlank (18 ms en
 * PAL) sinon. Au-dessus pendant 2 s : un cran de moins, dans l'ordre images intermédiaires, éclairage, neige, rendu
 * x4 -> x3 (seuls les réglages activés comptent). Nettement en dessous (moitié du budget) pendant 5 s : un cran de
 * plus, après un délai de 10 s qui double à chaque rechute (au plus 5 min) et revient à 10 s quand un cran rétabli
 * tient 30 s. Chaque changement est noté dans le journal et montré en bas du menu F1. Les réglages du joueur (menu,
 * .ini) ne sont pas modifiés. */
enum { AQ_INTERP = 1, AQ_LIGHT = 2, AQ_SNOW = 4, AQ_RES = 8 };
static int aq_mask;                           /* crans appliqués */
static double aq_t0, aq_bad, aq_good, aq_up_t, aq_cool = 10000, aq_cool_until; static int aq_units;
static const char *aq_name(int b) { return b == AQ_INTERP ? "images intermédiaires coupées" : b == AQ_LIGHT ? "éclairage coupé" : b == AQ_SNOW ? "neige coupée" : "rendu x3"; }
static int aq_next(int down) {                /* cran suivant à appliquer (down) ou le dernier appliqué, 0 si aucun */
    static const int order[4] = { AQ_INTERP, AQ_LIGHT, AQ_SNOW, AQ_RES };
    int avail = (cfg.interp ? AQ_INTERP : 0) | (cfg.light ? AQ_LIGHT : 0) | (cfg.snow ? AQ_SNOW : 0) | (cfg.res == 3 ? AQ_RES : 0);
    if (down) { for (int i = 0; i < 4; i++) if ((avail & order[i]) && !(aq_mask & order[i])) return order[i]; }
    else for (int i = 3; i >= 0; i--) if (aq_mask & order[i]) return order[i];
    return 0;
}
static void aq_status(void) {
    menu_auto_status[0] = 0;
    for (int b = 1; b <= 8; b <<= 1) if (aq_mask & b) { size_t l = strlen(menu_auto_status); snprintf(menu_auto_status + l, sizeof menu_auto_status - l, "%s%s", l ? ", " : "", aq_name(b)); }
}
static void aq_reset(void) { aq_mask = 0; aq_wait = 0; aq_units = 0; aq_t0 = 0; aq_bad = aq_good = aq_up_t = 0; aq_cool = 10000; aq_cool_until = 0; aq_status(); }
static void aq_change(int b, int down, double busy, double budget) {
    if (down) aq_mask |= b; else aq_mask &= ~b;
    aq_status();
    if (wlog) { fprintf(wlog, "image %u : réglage automatique : %s%s (%.1f ms de travail par image, budget %.1f ms)\n", P->frames, aq_name(b), down ? "" : " -> rétabli", busy, budget); fflush(wlog); }
    if (perf_on) fprintf(stderr, "perf image %u : réglage automatique : %s%s (%.1f ms, budget %.1f)\n", P->frames, aq_name(b), down ? "" : " -> rétabli", busy, budget);
}
static void aq_tick(void) {                   /* une fois par image affichée (fluide) ou par VBlank (sinon) */
    double now = now_ms();
    if (!aq_t0) { aq_t0 = now; aq_wait = 0; aq_units = 0; return; }
    aq_units++;
    if (now - aq_t0 < 1000) return;           /* bilan chaque seconde */
    double busy = (now - aq_t0 - aq_wait) / aq_units, budget = w_smooth ? 16.7 : 900.0 / hw_hz;
    aq_t0 = now; aq_wait = 0; aq_units = 0;
    if (!cfg.autoq || classic) { aq_bad = aq_good = 0; return; }
    if (aq_up_t && now - aq_up_t > 30000) { aq_cool = 10000; aq_up_t = 0; }
    if (busy > budget) {
        aq_good = 0; if (!aq_bad) aq_bad = now;
        if (now - aq_bad >= 2000) {
            int b = aq_next(1);
            if (b) { aq_change(b, 1, busy, budget); if (aq_up_t && now - aq_up_t < 10000) aq_cool = aq_cool < 300000 ? aq_cool * 2 : 300000; aq_cool_until = now + aq_cool; aq_up_t = 0; }
            aq_bad = 0;
        }
    } else {
        aq_bad = 0;
        if (busy < budget * 0.5 && aq_mask) {
            if (!aq_good) aq_good = now;
            if (now - aq_good >= 5000 && now >= aq_cool_until) { aq_change(aq_next(0), 0, busy, budget); aq_up_t = now; aq_good = 0; }
        } else aq_good = 0;
    }
}
/* PERF=1 : résumé des temps (ms) par VBlank et par image affichée depuis le dernier résumé */
static void perf_report(void) {
    if (!perf_on || !pf_n) return;
    double n = pf_n, m = pf_shown ? pf_shown : 1;
    double el = now_ms() - pf_t0; pf_t0 += el;
    fprintf(stderr, "perf image %u : %d VBlank, %d affichées en %.0f ms (%.1f/s) | fil principal, par VBlank : émulation %.2f (dont image agrandie : hd %.2f, dessin %.2f) "
            "| par image affichée : interp prép %.2f, fond %.2f, hd %.2f, dessin %.2f (%.0f prim.), conversion %.2f, fx %.2f, grab %.2f, attente %.2f = travail %.2f ms "
            "| présentateur : étirement %.2f, blit %.2f, vsync %.2f%s%s\n", P->frames, pf_n, pf_shown, el, pf_shown * 1000.0 / (el > 0 ? el : 1),
            pf[0] / n, gpu_perf[0] / n, gpu_perf[1] / n, gpu_perf[2] / m, gpu_perf[3] / m, gpu_perf[4] / m, gpu_perf[5] / m, gpu_perf[6] / m,
            pf[2] / m, pf[3] / m, pf[7] / m, pf[6] / m, (pf[1] + pf[2] + pf[3] + pf[7]) / m,
            pf[4] / m, pf[5] / m, pf[9] / m, menu_auto_status[0] ? " | auto : " : "", menu_auto_status);
    fflush(stderr);
    memset(pf, 0, sizeof pf); memset(gpu_perf, 0, sizeof gpu_perf); pf_n = pf_shown = 0;
}

/* test : ce que montrerait la fenêtre (960 x 720, ou --menu-taille), avec le menu ouvert sur l'onglet tab, ligne
 * ms_ligne (tab < 0 : sans menu, jauge et bandeau compris), en PNG */
static int ms_ligne = 1, ms_w = 960, ms_h = 720;
static void menu_shot(const char *path, int tab) {
    HDC sc = GetDC(0);
    if (tab >= 0) { menu_open = 1; menu_tab = tab; menu_cursor = ms_ligne; }
    render(sc, ms_w, ms_h, fb, fb_w, fb_h);
    if (tab >= 0 && menu_tab == 6 && getenv("APERCU_BENCH")) {   /* coût de l'aperçu une fois les caches chauds (2e calcul) */
        fprintf(stderr, "aperçu du menu (1er calcul) : %.1f ms\n", apercu_ms()); apercu_oublie(); render(sc, ms_w, ms_h, fb, fb_w, fb_h);
    }
    u32 *px = malloc((size_t)ms_w * ms_h * 4);
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = ms_w; bi.bmiHeader.biHeight = -ms_h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    if (px) GetDIBits(bdc, bbm, 0, ms_h, px, &bi, DIB_RGB_COLORS);
    ReleaseDC(0, sc);
    if (px) save_png_buf(path, px, ms_w, ms_h);
    free(px);
    if (tab >= 0 && menu_tab == 6) fprintf(stderr, "aperçu du menu : %.1f ms\n", apercu_ms());
    menu_open = 0;
}

/* Fenêtre, une image (un VBlank) : win_vblank() est appelé après chaque VBlank du jeu, par la boucle de run_window()
 * ou, quand une fonction lisible appelle du code d'origine qui attend un VBlank, depuis cet appel (game_vblank_hook) :
 * le son, l'affichage, la manette et la cadence suivent les VBlank du jeu, même au milieu d'une fonction lisible. */
static LARGE_INTEGER w_freq, w_t0;
static u64 w_frame;                           /* VBlank émulés depuis w_t0 */
/* test en fenêtre (--fenetre-test N:dossier:pas) : boutons programmés (--press, --hasard), image affichée enregistrée
 * toutes les « pas » images dans dossier/f_IMAGE.png, sortie à l'image N (réglages : cb2native.ini à côté de l'exe) */
static int wt_n, wt_step = 25, wt_f, wt_saved; static char wt_dir[260]; static u16 wt_pad;
static u16 script_pad(int f);
static void save_png(const char *path);
static void win_poll(void) {                  /* messages, manette, réglages du menu */
    MSG m; while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
    u16 xb = pad_xinput();
    pad_buttons = menu_open ? 0 : (key_buttons | xb | wt_pad);
    int res = classic ? 1 : cfg.res + 1; if ((aq_mask & AQ_RES) && res == 4) res = 3;   /* qualité automatique : x4 -> x3 */
    if (gpu_scale != res) { gpu_set_scale(res); grab(); }   /* changé dans le menu, par F2 ou la qualité automatique */
    int interp = cfg.interp && !(aq_mask & AQ_INTERP);
    gpu_subpixel = cfg.subpix && !classic; gpu_perspective = cfg.persp && !classic;
    /* images enregistrées : pour les images fluides, et pour recomposer les écrans 2D en 16:9 (hors course, large.c) */
    gpu_interp = interp || (large_on && !classic && want_wide() && !w3_race);
    gpu_hdtex = cfg.hdtex && !classic; gpu_hd2d = cfg.hd2d && !classic; ciel_on = ciel_cfg && !classic;
    fx_snow = cfg.snow && !classic && !(aq_mask & AQ_SNOW); fx_light = cfg.light && !classic && !(aq_mask & AQ_LIGHT);
    { extern int gpu_arbres; gpu_arbres = cfg.arbres && !classic; }
    fx_speed = cfg.speed && !classic; vit_gte_on = fx_speed && gpu_scale > 1;
    costumes_on = cfg.tissus && !classic;   /* tissus HD des costumes (costumes.c) */
    if (want_wide() != win_wide) apply_window();   /* option 16:9 changée (menu ou écran REMIX du jeu) : la fenêtre suit */
    /* images fluides : l'émulation garde sa cadence (50 VBlank par seconde), l'affichage suit l'écran
     * (60 Hz ou plus) et redessine la dernière image du jeu à l'instant voulu, sommets interpolés */
    if (intro_ff && P->frames > 3000) intro_ff = 0;
    int smooth = interp && !turbo && !intro_ff && !menu_open && w_dwm_flush;
    if (smooth != w_smooth) { QueryPerformanceCounter(&w_t0); w_frame = 0; w_smooth = smooth; }
    if (!smooth) gpu_interp_display = 0;
}
static void wt_dump(void) {
    if (!wt_dir[0] || wt_f % wt_step || wt_saved == wt_f) return;
    char path[400]; snprintf(path, sizeof path, "%s/f_%d.png", wt_dir, wt_f); save_png(path); wt_saved = wt_f;
    snprintf(path, sizeof path, "%s/info.txt", wt_dir); FILE *f = fopen(path, "a");
    if (f) { int x, y, w, h, is24; u32 sh = 0, dt = 0; gpu_display_rect(&x, &y, &w, &h, &is24); int st = gpu_interp_info(&sh, &dt);
             fprintf(f, "%d emu=%u aff=%d,%d %dx%d 24=%d interp=%d vue=%u dt=%u fluide=%d large=%d\n", wt_f, P->frames, x, y, w, h, is24, st, sh, dt, w_smooth, scene_wide()); fclose(f); }
}
/* Journal de la fenêtre (cb2native.log à côté de l'exe, refait à chaque lancement) : cadence toutes les 5 s, saccades
 * (plus de 100 ms entre deux images du jeu), et blocages vus par une surveillance à part (plus de 2 s sans image :
 * adresse du processeur émulé, fonction lisible en cours). */
static volatile LONG64 wl_last;               /* instant de la dernière image (compteur de performance) */
static double wl_show; static int wl_n, wl_shown; static double wl_worst; static u32 wl_worst_f; static LONG64 wl_t5;
extern const char *volatile game_cur;
static double wl_ms(LONG64 a, LONG64 b) { return (double)(b - a) * 1000.0 / w_freq.QuadPart; }
static void wl_note(void) {                           /* une image du jeu vient de finir */
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    LONG64 last = wl_last; wl_last = now.QuadPart;
    if (!wlog || !last) { wl_t5 = now.QuadPart; return; }
    double d = wl_ms(last, now.QuadPart);
    wl_n++; if (d > wl_worst) { wl_worst = d; wl_worst_f = P->frames; }
    extern unsigned chd_hunks; static unsigned hk0; static u64 mi0; static double sh0;
    if (d > 100 && !menu_open)
        fprintf(wlog, "saccade : image %u, %.0f ms depuis la précédente (fonction lisible : %s, pc %08x ; pendant ce temps : "
                "%llu blocs interprétés, %u blocs du disque décodés, %.0f ms d'affichage)\n", P->frames, d, game_cur ? game_cur : "aucune",
                P->cpu.pc, (unsigned long long)(rc_misses - mi0), chd_hunks - hk0, wl_show - sh0);
    hk0 = chd_hunks; mi0 = rc_misses; sh0 = wl_show;
    double el = wl_ms(wl_t5, now.QuadPart);
    if (el >= 5000) {
        int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24);
        RECT cr; GetClientRect(wnd, &cr);
        fprintf(wlog, "image %u : %.1f images du jeu/s (%d voulues), %.1f affichées/s, pire écart %.0f ms (image %u), "
                "affichage %.1f ms/image, écran %dx%d%s, %s, fenêtre %ldx%ld%s\n", P->frames, wl_n * 1000.0 / el, hw_hz, wl_shown * 1000.0 / el,
                wl_worst, wl_worst_f, wl_shown ? wl_show / wl_shown : 0.0, w, h, is24 ? " 24 bits" : "", w_smooth ? "fluide" : "normal",
                cr.right, cr.bottom, win_wide ? " (16:9)" : "");
        fflush(wlog);
        wl_t5 = now.QuadPart; wl_n = wl_shown = 0; wl_worst = 0; wl_show = 0; sh0 = 0;
    }
}
static DWORD WINAPI wl_watch(LPVOID arg) {            /* surveillance : le jeu ne rend plus la main */
    (void)arg; double said = 0;
    for (;;) {
        Sleep(500);
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        LONG64 last = wl_last; if (!last || menu_open) { said = 0; continue; }
        double d = wl_ms(last, now.QuadPart);
        if (d < 2000) { if (said) { fprintf(wlog, "reprise après %.1f s\n", said / 1000); fflush(wlog); } said = 0; continue; }
        if (d - said >= 5000 || !said) {
            fprintf(wlog, "BLOQUÉ depuis %.1f s : image %u, pc %08x, ra %08x, fonction lisible : %s\n", d / 1000, P->frames,
                    P->cpu.pc, P->cpu.r[31], game_cur ? game_cur : "aucune");
            fflush(wlog); said = d;
        }
    }
    return 0;
}
static void wl_open(const char *dir, const char *disc) {
    char p[700]; snprintf(p, sizeof p, "%scb2native.log", dir);
    wlog = fopen(p, "w"); if (!wlog) return;
    time_t t = time(0); char ts[64]; strftime(ts, sizeof ts, "%Y-%m-%d %H:%M:%S", localtime(&t));
    SYSTEM_INFO si; GetSystemInfo(&si);
    fprintf(wlog, "cb2native (compilé le %s %s), lancé le %s, %u cœurs\ndisque : %s\nréglages : résolution x%d, fluide %d, "
            "sous-pixel %d, perspective %d, format %d, plein écran %d, neige %d, éclairage %d\n", __DATE__, __TIME__, ts, (unsigned)si.dwNumberOfProcessors,
            disc, cfg.res + 1, cfg.interp, cfg.subpix, cfg.persp, cfg.aspect, cfg.fullscreen, cfg.snow, cfg.light);
    fprintf(wlog, "format du disque : %s\n", cd_disc_kind());
    custom_journal(wlog);                              /* tenues et planches perso : fichiers lus, erreurs */
    if (cd_disc_info()[0]) fprintf(wlog, "attention : %s%s\n", cd_disc_info(), cd_music_ready() ? " ; musiques de l'autre version jouées"
                                   : " ; pour avoir de la musique, mettre l'autre version du jeu (.chd ou .bin/.cue) à côté (onglet SON)");
    fflush(wlog);
    CreateThread(0, 0, wl_watch, 0, 0, 0);
}

/* quitter (croix de la fenêtre, Alt+F4) : tout de suite, d'où qu'on soit. La boucle de main() ne reprend pas la main
 * tant qu'une fonction lisible du jeu tourne dans sa propre boucle d'attente (game_vblank_hook) : attendre son retour
 * pouvait durer toujours (écran titre, menus) et la fenêtre ne se fermait pas. */
static void quit_now(void) {
    settings_save();
    if (wo) { waveOutReset(wo); waveOutClose(wo); }
    timeEndPeriod(1);
    ExitProcess(0);
}
static void win_vblank(void) {
    remix_hide_tick();
    LARGE_INTEGER now;
    if (perf_on) { double t = now_ms(); if (!pf_t0) pf_t0 = t; if (pf_out) pf[0] += t - pf_out; pf_n++; if (pf_n >= 250) perf_report(); }
    wl_note(); scene_tick(); jauge_tick(); etat_pending_tick(etat_req || menu_action);
    audio_feed();
    w_frame++;
    if (wt_n) {
        wt_f++; wt_pad = script_pad(wt_f); if (wt_f > wt_n) { perf_report(); ExitProcess(0); }
        /* test en fenêtre : --savestate F:fichier comme F5 à l'image F, --loadstate fichier comme F9 à l'image 2 */
        if (wt_f == st_save_f) { snprintf(etat_path, sizeof etat_path, "%s", st_save_path); etat_req = 1; }
        if (wt_f == 2 && st_load_path) { snprintf(etat_path, sizeof etat_path, "%s", st_load_path); etat_req = 2; }
    }
    for (;;) {
        win_poll();
        if (!running) quit_now();
        if (menu_open) {                          /* menu ouvert : le jeu attend ; l'image réelle (réglages changés) sous le menu */
            grab(); present();
            Sleep(20);
            QueryPerformanceCounter(&w_t0); w_frame = 0; aq_t0 = 0;
            continue;
        }
        if (w_smooth) {
            QueryPerformanceCounter(&now);
            double want = (double)(now.QuadPart - w_t0.QuadPart) / w_freq.QuadPart * hw_hz;   /* VBlank voulus depuis t0 */
            if (want - w_frame > 12) { w_t0 = now; w_frame = 0; want = 0; }                 /* trop de retard : on repart */
            if ((double)w_frame < want) { if (perf_on) pf_out = now_ms(); return; }           /* en retard : émuler encore */
            grab_at(P->frames - ((double)w_frame - want), -1);
            wt_dump(); present();                 /* le présentateur montre l'image au prochain rafraîchissement */
            { LARGE_INTEGER t2; QueryPerformanceCounter(&t2); wl_show += wl_ms(now.QuadPart, t2.QuadPart); wl_shown++; }
            if (perf_on) pf_shown++;
            gpu_interp_display = 1;
            aq_tick();
            continue;
        }
        { LARGE_INTEGER t1, t2; QueryPerformanceCounter(&t1); double tg = perf_on ? now_ms() : 0; grab(); if (perf_on) { pf[7] += now_ms() - tg; pf_shown++; } wt_dump(); present(); QueryPerformanceCounter(&t2);
          wl_show += wl_ms(t1.QuadPart, t2.QuadPart); wl_shown++; }
        if (turbo || intro_ff) { QueryPerformanceCounter(&w_t0); w_frame = 0; aq_t0 = 0; if (perf_on) pf_out = now_ms(); return; }
        /* cadence : 50 images par seconde (PAL), 60 (NTSC) */
        double tw = now_ms();
        for (;;) {
            QueryPerformanceCounter(&now);
            double el = (double)(now.QuadPart - w_t0.QuadPart) / w_freq.QuadPart, want = w_frame / (double)hw_hz;
            if (el >= want) { if (el - want > 0.25) { w_t0 = now; w_frame = 0; } break; }
            if (want - el > 0.002) Sleep(1);
        }
        { double t = now_ms(); aq_wait += t - tw; if (perf_on) { pf[6] += t - tw; pf_out = t; } }
        aq_tick();
        return;
    }
}

/* Sauvegarde rapide demandée (F5, Maj+F5 / F9, R3 + LB / RB, ou le menu) : faite entre deux images, quand la boucle
 * de run_window a la main (aucune fonction lisible en cours : rien sur la pile du C). Pendant les chargements, où une
 * fonction lisible peut durer plusieurs images, elle attend la fin de celle-ci. */
static void etat_do(void) {
    if (menu_action) { etat_req = menu_action; menu_action = 0; }
    int r = etat_req; if (!r) return;
    etat_req = 0; etat_pending_done();
    char msg[220];
    if (r == 1) {
        if (etat_sauver(etat_path, P->frames)) snprintf(msg, sizeof msg, "Sauvegarde rapide faite   (F5)");
        else snprintf(msg, sizeof msg, "Sauvegarde rapide impossible : %s", etat_erreur);
    } else {
        u32 meta;
        if (etat_charger(etat_path, &meta)) {
            booted = 1; jg_until = 0;
            QueryPerformanceCounter(&w_t0); w_frame = 0;
            snprintf(msg, sizeof msg, "Sauvegarde rapide rechargée   (Maj+F5, F9)");
        } else snprintf(msg, sizeof msg, "Pas de chargement : %s", etat_erreur);
    }
    notice(msg);
    if (wlog) { fprintf(wlog, "image %u : %s\n", P->frames, msg); fflush(wlog); }
}

static int run_window(void) {
    HINSTANCE hi = GetModuleHandle(0);
    { /* pixels réels de l'écran (sans ce réglage, Windows dessine la fenêtre en petit et l'agrandit lui-même, flou,
         quand l'écran est réglé à 125 % ou plus) */
        HMODULE u = GetModuleHandleA("user32.dll"); BOOL (WINAPI *dpi)(void) = u ? (BOOL (WINAPI *)(void))(void *)GetProcAddress(u, "SetProcessDPIAware") : 0;
        if (dpi) dpi();
    }
    WNDCLASS wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc; wc.hInstance = hi; wc.lpszClassName = "CB2Native"; wc.hCursor = LoadCursor(0, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);
    RECT r = { 0, 0, 640 + cfg.scale * 320, 480 + cfg.scale * 240 }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    wnd = CreateWindow("CB2Native", "Cool Boarders 2 Remix - natif  (F1 : menu)", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                       CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, 0, 0, hi, 0);
    apply_window();
    HMODULE xi = LoadLibraryA("xinput1_4.dll"); if (!xi) xi = LoadLibraryA("xinput9_1_0.dll");
    if (xi) xget = (XInputGetStateFn)(void *)GetProcAddress(xi, "XInputGetState");
    timeBeginPeriod(1);
    audio_open();
    QueryPerformanceFrequency(&w_freq); QueryPerformanceCounter(&w_t0);
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    w_dwm_flush = dwm ? (DwmFlushFn)(void *)GetProcAddress(dwm, "DwmFlush") : 0;
    pr_ready = CreateEvent(0, FALSE, FALSE, 0); pr_idle = CreateEvent(0, FALSE, TRUE, 0);
    pr_on = pr_ready && pr_idle && CreateThread(0, 0, presenter, 0, 0, 0) != 0;
    aq_status();
    win_poll();
    game_vblank_hook = win_vblank;
    while (running) { run_frame(); win_vblank(); etat_do(); }
    quit_now();
    return 0;
}
#endif

/* ------------------------------------------------------------------ programme */
typedef struct { int from, to; u16 b; } Press;
typedef struct { int frame; char path[260]; } Shot;

/* options du mode test (--headless) */
static const char *hashf, *wav, *music_cli, *perso_dir, *perso_dump; static int headless = -1, ibench, toc, vbench;
static struct { int f, t; double a; char path[260]; } ishots[256]; static int nishots;   /* test : --ishot F:alpha:img.png, --tshot F:retard:img.png */
static Press press[256]; static int npress, hz_from, hz_to = -1; static u32 hz_seed = 1; static Shot shots[256]; static int nshots; static Shot d2f[64]; static int nd2;
static int mk_f[16], mk_t[16], mk_c[16], nmk;           /* test : --menu-key F:onglet:ligne (comme Entrée dans le menu) */
static Shot eshots[64]; static int neshots;              /* test : --ecran F:img.png (fenêtre entière : jauge, bandeau) */
static struct { int f; u32 a, v; } pokes[32]; static int npoke;   /* test : --poke F:ADRESSE:VALEUR (16 bits en RAM) */

/* Mode test, une image (un VBlank) : hl_vblank() est appelé après chaque VBlank du jeu, par la boucle de main() ou,
 * quand une fonction lisible appelle du code d'origine qui attend un VBlank, depuis cet appel (game_vblank_hook) :
 * le compteur d'images, les boutons programmés et les captures suivent donc les VBlank, comme avec le code d'origine. */
static int hl_f; static FILE *hl_hf, *hl_wf; static u32 hl_wav_n;
static u16 script_pad(int f) {                                /* boutons programmés de l'image f */
    u16 b = 0; for (int i = 0; i < npress; i++) if (f >= press[i].from && f <= press[i].to) b |= press[i].b;
    if (f >= hz_from && f <= hz_to) {                         /* --hasard : bouton tiré toutes les 8 images */
        static const char *hz_b[] = { "UP", "DOWN", "LEFT", "RIGHT", "CROSS", "CROSS", "CROSS", "START", "CIRCLE",
                                      "TRIANGLE", "SQUARE", "L1", "R1", "LEFT+CROSS", "RIGHT+CROSS", "UP+CROSS" };
        static u16 hz_cur; static u32 hz_x;
        if ((f - hz_from) % 8 == 0) {
            if (!hz_x) hz_x = hz_seed * 2654435761u + 12345;
            hz_x ^= hz_x << 13; hz_x ^= hz_x >> 17; hz_x ^= hz_x << 5;
            hz_cur = parse_buttons(hz_b[hz_x % (sizeof hz_b / sizeof *hz_b)]);
        }
        if ((f - hz_from) % 8 < 3) b |= hz_cur;
    }
    return b;
}
static void hl_pad(int f) {                                   /* boutons de l'image f */
    pad_buttons = script_pad(f);
    for (int i = 0; i < nmk; i++) if (mk_f[i] == f) { menu_tab = mk_t[i]; menu_cursor = mk_c[i]; menu_input(MK_OK); }
}
/* Fin du test : une fonction lisible qui dure plusieurs images (écran qui attend une touche) fait passer les images
 * par game_vblank_hook sans rendre la main à la boucle ; à la dernière image, on en sort par longjmp. */
static jmp_buf hl_jb; static int hl_jb_on;
static void hl_vblank(void) {
    remix_hide_tick();
    int f = hl_f;
    if (f > headless) return;
    { s16 tmp[4096 * 2]; int n = spu_out_pull(tmp, 4096); if (hl_wf && n) { fwrite(tmp, 4, (size_t)n, hl_wf); hl_wav_n += (u32)n; }
#ifdef _WIN32
      if (record_wants(f)) { scene_tick(); record_vblank(f, scene_wide(), rec_grab, tmp, n); }   /* --record : image + son, 16:9 comme la fenêtre */
#endif
    }
    for (int i = 0; i < npoke; i++) if (pokes[i].f == f) *(u16 *)(P->ram + (pokes[i].a & 0x1ffffe)) = (u16)pokes[i].v;
#ifdef _WIN32
    if (cfg.aspect == 2) scene_tick();                        /* --16-9 : course (image 3D) ou écran 2D */
#endif
    for (int i = 0; i < nshots; i++) if (shots[i].frame == f) { grab(); save_png(shots[i].path); }
    etat_pending_tick(st_save_f >= 0 && !st_saved && f >= st_save_f);
#ifdef _WIN32
    jauge_tick(); scene_tick();
    for (int i = 0; i < neshots; i++) if (eshots[i].frame == f) { grab(); menu_shot(eshots[i].path, -1); }
#endif
    for (int i = 0; i < nd2; i++) if (d2f[i].frame == f) { void gpu_dump2d(const char *); gpu_dump2d(d2f[i].path); }
    if (vbench && f >= vbench) {             /* jeu entier (émulation + dessin + image affichée) par VBlank */
#ifdef _WIN32
        static LARGE_INTEGER fq, t0; LARGE_INTEGER t1;
        if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
        grab();
        QueryPerformanceCounter(&t1);
        if (f == vbench) t0 = t1;
        else if (f == headless) { double ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart / (f - vbench); fprintf(stderr, "vbench : %d VBlank, %.2f ms par VBlank (%.0f VBlank/s)\n", f - vbench, ms, 1000 / ms); }
#endif
    }
    if (ibench && f >= ibench) {
#ifdef _WIN32
        static LARGE_INTEGER fq, t0, t1; static double tot, mx; static int n;
        if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
        QueryPerformanceCounter(&t0);
#endif
        grab_at(P->frames - 0.5, -1); grab_at(P->frames, -1);
#ifdef _WIN32
        QueryPerformanceCounter(&t1);
        double ms = (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart / 2;
        if (f >= ibench) { tot += ms; n++; if (ms > mx) mx = ms; }
        if (f == headless && n) fprintf(stderr, "ibench : %d images, %.2f ms par image interpolée (%.0f images/s), pire %.2f ms\n", n, tot / n, 1000 / (tot / n), mx);
#endif
    }
    for (int i = 0; i < nishots; i++) if (ishots[i].f == f) {
        if (ishots[i].t) grab_at(P->frames - ishots[i].a, -1); else grab_at(0, ishots[i].a);   /* --tshot : instant d'affichage, comme la fenêtre */
        save_png(ishots[i].path);
    }
    if (f % 100 == 0 || (P->trace && f < 30))
        fprintf(stderr, "image %d pc=%08x istat=%03x imask=%03x sr=%08x irqs=%u vs=%u t=%ld msflips %u rtp %u/%u\n", f, P->cpu.pc, P->i_stat, P->i_mask, P->cpu.cop0[C0_SR], n_irq, *(u32 *)(P->ram + 0x4f6c4), (long)(clock() * 1000 / CLOCKS_PER_SEC), gpu_flips, gte_rtp_known, gte_rtp_total);
    if (f % 100 == 0) { if (rc_mode) fprintf(stderr, "  blocs : %llu traduits, %llu interprétés\n", (unsigned long long)rc_hits, (unsigned long long)rc_misses); n_irq = 0; }
    if (hl_hf) {
        u64 h = 1469598103934665603ull;
        for (u32 k = 0; k < RAM_SIZE / 8; k++) { h ^= ((u64 *)P->ram)[k]; h *= 1099511628211ull; }
        for (int k = 0; k < 32; k++) { h ^= P->cpu.r[k]; h *= 1099511628211ull; }
        h ^= P->cpu.pc; h *= 1099511628211ull; h ^= P->cpu.cycles; h *= 1099511628211ull;
        fprintf(hl_hf, "%d %016llx %08x %llu\n", f, (unsigned long long)h, P->cpu.pc, (unsigned long long)P->cpu.cycles);
    }
    if (P->trace && f % 500 == 0) { void spu_debug(void); spu_debug(); }
    hl_f = ++f;
    if (f <= headless) hl_pad(f);
    else if (hl_jb_on) { hl_jb_on = 0; longjmp(hl_jb, 1); }
}

int main(int argc, char **argv) {
    P = &machine;
    const char *collectf = 0, *gendir = 0, *proff = 0, *coverf = 0;
    const char *bios = 0, *cue = 0, *cardf = 0, *mshot = 0; int mtab = 0, scale_opt = 0, fx_on = 0, nosub = 0, nopersp = 0, interp_opt = 0, nohd = 0, nohd2d = 0, arbres_opt = 0, tissus_opt = 0;
    int skip_opt = 0, jauge_opt = 0, format_opt = -1, wide_opt = 0; (void)jauge_opt;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(argv[i], "--logo")) fastboot = 0;
        else if (!strcmp(argv[i], "--toc")) toc = 1;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--card") && i + 1 < argc) cardf = argv[++i];
        else if (!strcmp(argv[i], "--perso") && i + 1 < argc) perso_dir = argv[++i];
        else if (!strcmp(argv[i], "--perso-dump") && i + 1 < argc) perso_dump = argv[++i];
        else if (!strcmp(argv[i], "--musiques-de") && i + 1 < argc) music_cli = argv[++i];
        else if (!strcmp(argv[i], "--menu-shot") && i + 2 < argc) { mtab = atoi(argv[++i]); mshot = argv[++i]; }
#ifdef _WIN32
        else if (!strcmp(argv[i], "--menu-ligne") && i + 1 < argc) ms_ligne = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--menu-taille") && i + 1 < argc) { if (sscanf(argv[++i], "%dx%d", &ms_w, &ms_h) != 2 || ms_w < 320 || ms_h < 240) { ms_w = 960; ms_h = 720; } }
#endif
        else if (!strcmp(argv[i], "--format") && i + 1 < argc) { int v = atoi(argv[++i]); format_opt = v >= 0 && v < 3 ? v : 0; }
        else if (!strcmp(argv[i], "--menu-key") && i + 1 < argc && nmk < 16) { if (sscanf(argv[++i], "%d:%d:%d", &mk_f[nmk], &mk_t[nmk], &mk_c[nmk]) == 3) nmk++; }
        else if (!strcmp(argv[i], "--no-cd-audio")) { extern int spu_no_cd; spu_no_cd = 1; }
        else if (!strcmp(argv[i], "--savestate") && i + 1 < argc) { char *s = argv[++i], *c = strchr(s, ':'); if (c) { st_save_f = atoi(s); snprintf(st_save_path, sizeof st_save_path, "%s", c + 1); } }
        else if (!strcmp(argv[i], "--loadstate") && i + 1 < argc) st_load_path = argv[++i];
        else if (!strcmp(argv[i], "--passer-intro")) skip_opt = 1;
        else if (!strcmp(argv[i], "--16-9")) wide_opt = 1;
        else if (!strcmp(argv[i], "--no-large")) large_on = 0;
        else if (!strcmp(argv[i], "--ecart") && i + 1 < argc) large_ecart = atoi(argv[++i]);
#ifdef _WIN32
        else if (!strcmp(argv[i], "--jauge")) jauge_opt = 1;
        else if (!strcmp(argv[i], "--trace-jauge")) jg_trace = 1;
        else if (!strcmp(argv[i], "--ecran") && i + 1 < argc && neshots < 64) {
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            eshots[neshots].frame = atoi(s); snprintf(eshots[neshots].path, 260, "%s", c + 1); neshots++;
        }
#endif
        else if (!strcmp(argv[i], "--headless") && i + 1 < argc) headless = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--record") && i + 1 < argc) { if (!record_parse(argv[++i])) fprintf(stderr, "--record : attendu F-G:dossier[:LxH]\n"); }
#ifdef _WIN32
        else if (!strcmp(argv[i], "--client") && i + 1 < argc) { if (sscanf(argv[++i], "%dx%d", &cli_w, &cli_h) != 2) cli_w = cli_h = 0; }   /* test : zone d'affichage imposée */
        else if (!strcmp(argv[i], "--fenetre-test") && i + 1 < argc) { char *t = argv[++i], *c = strchr(t, ':'); wt_n = atoi(t);
            if (c) { snprintf(wt_dir, sizeof wt_dir, "%s", c + 1); char *e = strrchr(wt_dir, ':'); if (e && e > wt_dir + 2) { *e = 0; wt_step = atoi(e + 1); } } }
#endif
        else if (!strcmp(argv[i], "--trace")) P->trace++;
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale_opt = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--no-subpixel")) nosub = 1;
        else if (!strcmp(argv[i], "--no-perspective")) nopersp = 1;
        else if (!strcmp(argv[i], "--no-hdtex")) nohd = 1;
        else if (!strcmp(argv[i], "--hdtex")) cfg.hdtex = 1;
        else if (!strcmp(argv[i], "--arbres")) arbres_opt = 1;
        else if (!strcmp(argv[i], "--no-arbres")) arbres_opt = -1;
        else if (!strcmp(argv[i], "--no-textes")) nohd2d = 1;
        else if (!strcmp(argv[i], "--tissus-hd")) tissus_opt = 1;
        else if (!strcmp(argv[i], "--no-tissus-hd")) tissus_opt = -1;
        else if (!strcmp(argv[i], "--no-ciel")) ciel_sync = -1;
        else if (!strcmp(argv[i], "--poke") && i + 1 < argc && npoke < 32) {
            char *e; pokes[npoke].f = (int)strtol(argv[++i], &e, 10);
            if (*e == ':') { pokes[npoke].a = (u32)strtoul(e + 1, &e, 16); if (*e == ':') { pokes[npoke].v = (u32)strtoul(e + 1, 0, 16); npoke++; } }
        }
        else if (!strcmp(argv[i], "--neige")) fx_on |= 1;
        else if (!strcmp(argv[i], "--eclairage")) fx_on |= 2;
        else if (!strcmp(argv[i], "--vitesse")) fx_on |= 4;
        else if (!strcmp(argv[i], "--interp")) interp_opt = 1;
        else if (!strcmp(argv[i], "--vbench") && i + 1 < argc) vbench = atoi(argv[++i]);     /* test : VBlank par seconde à partir de l'image F */
        else if (!strcmp(argv[i], "--ibench") && i + 1 < argc) { interp_opt = gpu_interp_display = 1; ibench = atoi(argv[++i]); if (ibench < 1) ibench = 1; }     /* test : 2 images interpolées par VBlank */
        else if ((!strcmp(argv[i], "--ishot") || !strcmp(argv[i], "--tshot")) && i + 1 < argc && nishots < 256) {
            int tm = argv[i][2] == 't';
            char *s = argv[++i], *c1 = strchr(s, ':'), *c2 = c1 ? strchr(c1 + 1, ':') : 0; if (!c2) continue;
            ishots[nishots].f = atoi(s); ishots[nishots].t = tm; ishots[nishots].a = atof(c1 + 1); snprintf(ishots[nishots].path, 260, "%s", c2 + 1); nishots++; interp_opt = 1;
        }
        else if (!strcmp(argv[i], "--cpu") && i + 1 < argc) cpu_cyc = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--exec") && i + 1 < argc) { const char *m = argv[++i]; rc_mode = !strcmp(m, "interp") ? 0 : !strcmp(m, "blocs") ? 1 : 2; }
        else if (!strcmp(argv[i], "--collect") && i + 1 < argc) collectf = argv[++i];
        else if (!strcmp(argv[i], "--gen-c") && i + 1 < argc) gendir = argv[++i];
        else if (!strcmp(argv[i], "--hash") && i + 1 < argc) hashf = argv[++i];
        else if (!strcmp(argv[i], "--couverture") && i + 2 < argc) { void game_cover_load(const char *); game_cover_load(argv[++i]); coverf = argv[++i]; }
        else if (!strcmp(argv[i], "--verifier")) { extern int game_verify; game_verify = 1; }
        else if (!strcmp(argv[i], "--verifier-seulement") && i + 1 < argc) { extern int game_verify; extern const char *game_verify_only; game_verify = 1; game_verify_only = argv[++i]; }
        else if (!strcmp(argv[i], "--sans-lisible")) { extern int game_on; game_on = 0; }
        else if (!strcmp(argv[i], "--profile") && i + 1 < argc) { extern int rc_profiling; rc_profiling = 1; proff = argv[++i]; }
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc && nshots < 256) {
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            shots[nshots].frame = atoi(s); snprintf(shots[nshots].path, 260, "%s", c + 1); nshots++;
        } else if ((!strcmp(argv[i], "--dump-2d") || !strcmp(argv[i], "--dump-3d")) && i + 1 < argc && nd2 < 64) {      /* outil : éléments 2D texturés (+ 3D) + mémoire vidéo */
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            extern int gpu_d2on; if (gpu_d2on < 1 + (argv[i - 1][7] == '3')) gpu_d2on = 1 + (argv[i - 1][7] == '3'); d2f[nd2].frame = atoi(s); snprintf(d2f[nd2].path, 260, "%s", c + 1); nd2++;
        } else if (!strcmp(argv[i], "--hasard") && i + 1 < argc) {
            char *s = argv[++i], *c = strchr(s, ':'), *d = strchr(s, '-');
            hz_from = atoi(s); hz_to = d ? atoi(d + 1) : hz_from; if (c) hz_seed = (u32)strtoul(c + 1, 0, 10);
        } else if (!strcmp(argv[i], "--press") && i + 1 < argc && npress < 256) {
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            int a = atoi(s), b = a; char *d = strchr(s, '-'); if (d && d < c) b = atoi(d + 1);
            press[npress].from = a; press[npress].to = b; press[npress].b = parse_buttons(c + 1); npress++;
        } else cue = argv[i];
    }
    if (collectf) rc_collect_load(collectf);
    if (gendir && !cue) {                                       /* traduction seule */
        int n = rc_generate(gendir);
        fprintf(stderr, "%d blocs traduits en C dans %s\n", n, gendir);
        return n > 0 ? 0 : 1;
    }
    /* dossier de l'exe : on y cherche le BIOS et, sans argument, le .chd du Remix */
    char dir[600] = "";
#ifdef _WIN32
    GetModuleFileNameA(0, dir, sizeof dir - 40);
    { char *sl = strrchr(dir, '\\'); if (sl) sl[1] = 0; else dir[0] = 0; }
    static char found[900];
    if (!cue) {                                                 /* .chd, sinon .cue, .bin, .iso ; « Remix » d'abord */
        static const char *pats[] = { "*.chd", "*.cue", "*.bin", "*.iso" };
        for (int k = 0; k < 4 && !found[0]; k++) {
            char pat[700]; snprintf(pat, sizeof pat, "%s%s", dir, pats[k]);
            WIN32_FIND_DATAA fd; HANDLE fh = FindFirstFileA(pat, &fd);
            if (fh == INVALID_HANDLE_VALUE) continue;
            int remix = 0;
            do {
                if (k == 2 && (strstr(fd.cFileName, "cb2native") || (fd.nFileSizeHigh == 0 && fd.nFileSizeLow < 1u << 24))) continue;   /* blocs notés, BIOS… */
                int r = strstr(fd.cFileName, "Remix") != 0;
                if (!found[0] || (r && !remix)) { snprintf(found, sizeof found, "%s%s", dir, fd.cFileName); remix = r; }
            } while (FindNextFileA(fh, &fd));
            FindClose(fh);
        }
        if (found[0]) cue = found;
    }
#endif
    if (!cue) {
        const char *msg = "Aucun disque : glisser le .chd du Remix sur cb2native.exe, ou le mettre à côté de l'exe.\n"
                          "Options : --bios scph5502.bin, --headless N --shot F:img.png --press F-G:START";
        fprintf(stderr, "%s\n", msg);
#ifdef _WIN32
        MessageBoxA(0, msg, "Cool Boarders 2 Remix natif", MB_OK);
#endif
        return 1;
    }

    /* disque, puis sa version (Europe PAL 50 Hz / USA NTSC 60 Hz, version.c) : elle choisit le BIOS */
    if (!cd_open(cue)) {
        fprintf(stderr, "disque illisible : %s\n", cue);
#ifdef _WIN32
        if (headless < 0) MessageBoxA(0, cue, "Disque illisible", MB_OK);
#endif
        return 1;
    }
    version_detect(cue); version_set_exe_dir(dir);
    if (toc) { cd_print_toc(stdout); return 0; }
    if (headless < 0 || P->trace) fprintf(stderr, "disque : %s\n", cd_disc_kind());
    if (cd_disc_info()[0]) fprintf(stderr, "attention : %s\n", cd_disc_info());
    /* BIOS : option, à côté de l'exe (ou bios/), ou dans emu/sys de l'atelier ; ceux de la région du disque d'abord */
    int ok = bios && load_file(bios, P->bios, BIOS_SIZE);
    { const char *pre[] = { dir, "bios/", "", "bios/", "../emu/sys/", "../../emu/sys/", "../../../emu/sys/" }; char bdir[700];
      snprintf(bdir, sizeof bdir, "%sbios/", dir); pre[1] = bdir;
      for (const char *const *nm = version_bios(); *nm && !ok; nm++)
          for (size_t i = 0; i < sizeof pre / sizeof *pre && !ok; i++) { char b[800]; snprintf(b, sizeof b, "%s%s", pre[i], *nm); ok = load_file(b, P->bios, BIOS_SIZE); } }
    if (!ok) {
        const char *msg = hw_hz == 60 ? "BIOS PlayStation introuvable : mettre scph1001.bin (BIOS américain) à côté de cb2native.exe."
                                      : "BIOS PlayStation introuvable : mettre scph5502.bin (BIOS PAL) à côté de cb2native.exe.";
        fprintf(stderr, "%s\n", msg);
#ifdef _WIN32
        if (headless < 0) MessageBoxA(0, msg, "Cool Boarders 2 Remix natif", MB_OK);
#endif
        return 1;
    }

    /* carte mémoire : à côté de l'exe en fenêtre ; en test, seulement avec --card */
    void card_open(const char *path);
    if (cardf) card_open(cardf);
    else if (headless < 0) { char cp[700]; snprintf(cp, sizeof cp, "%scarte_memoire_1.mcd", dir); card_open(cp); }

    { u8 s16[2048]; if (cd_read_sector_user(16, s16)) for (int i = 0; i + 8 <= 2048; i++) if (!memcmp(s16 + i, "CB2REMIX", 8)) { remix_present = cb2_version == CB2_EUROPE; break; } }   /* menu du Remix : adresses européennes */
    menu_init(remix_present);
    if (headless < 0) settings_load(dir);
    if (music_cli) { snprintf(cfg_music_path, sizeof cfg_music_path, "%s", music_cli); cfg.music = 1; }   /* musiques de l'autre version */
    if (cfg.music && !version_music_apply()) fprintf(stderr, "musiques : autre version introuvable (%s)\n", cfg_music_path[0] ? cfg_music_path : "pas de chemin");
    regions_apply();                                  /* écran titre, panneaux, musique de chargement de l'autre version */
    custom_init(perso_dir ? perso_dir : headless < 0 ? dir : 0);   /* tenues et planches perso (custom.c) */
    if (perso_dump && !custom_dump(perso_dump)) fprintf(stderr, "--perso-dump %s : écriture impossible\n", perso_dump);
    if (scale_opt) cfg.res = (scale_opt < 1 ? 1 : scale_opt > 4 ? 4 : scale_opt) - 1;
    else if (headless >= 0) cfg.res = 0;
    gpu_set_scale(cfg.res + 1);
    if (nosub) cfg.subpix = 0;
    gpu_subpixel = cfg.subpix;
    if (nopersp) cfg.persp = 0;
    gpu_perspective = cfg.persp;
    if (nohd) cfg.hdtex = 0;
    gpu_hdtex = cfg.hdtex;
    if (nohd2d) cfg.hd2d = 0;
    gpu_hd2d = cfg.hd2d;
    if (headless >= 0) cfg.arbres = 0;
    if (arbres_opt) cfg.arbres = arbres_opt > 0;
    { extern int gpu_arbres; gpu_arbres = cfg.arbres; }
    if (headless >= 0) { cfg.snow = fx_on & 1; cfg.light = fx_on >> 1 & 1; cfg.speed = fx_on >> 2 & 1; }
    else if (fx_on & 4) cfg.speed = 1;
    if (headless >= 0) cfg.tissus = 0;
    if (tissus_opt) cfg.tissus = tissus_opt > 0;
    costumes_on = cfg.tissus;
    fx_snow = cfg.snow; fx_light = cfg.light;
    fx_speed = cfg.speed; vit_gte_on = fx_speed && gpu_scale > 1;
    if (headless >= 0) cfg.interp = interp_opt;
    if (ciel_sync < 0) ciel_cfg = 0;          /* --no-ciel */
    ciel_on = ciel_cfg; ciel_sync = headless >= 0;
    gpu_interp = cfg.interp;
    if (format_opt >= 0) cfg.aspect = format_opt;
    gpu_record = headless < 0 || mshot != 0;          /* dernière image gardée pour l'aperçu du menu (apercu.c) */
    if (skip_opt) cfg.skip_intro = 1;
    if (wide_opt) cfg.aspect = 2;
    if (headless >= 0 && large_on && cfg.aspect == 2) gpu_interp = 1;   /* images enregistrées : nécessaires à la recomposition */
    skip_intro = cfg.skip_intro && cb2_version == CB2_EUROPE;   /* lu au lancement ; adresses européennes seulement */
    intro_ff = skip_intro && headless < 0;
#ifdef _WIN32
    if (jauge_opt) cfg.jauge = 1;
#endif

    cpu_reset(); hw_reset();

    if (headless >= 0) {
        hl_hf = hashf ? fopen(hashf, "w") : 0;
        hl_wf = wav ? fopen(wav, "wb") : 0; u8 wh_[44] = { 0 };
        if (hl_wf) fwrite(wh_, 1, 44, hl_wf);
        game_vblank_hook = hl_vblank;
        hl_f = 1; hl_pad(1);
        if (st_load_path) {                    /* --loadstate : la partie reprend à l'image du test où l'état a été pris */
            u32 meta;
            if (!etat_charger(st_load_path, &meta)) { fprintf(stderr, "--loadstate %s : %s\n", st_load_path, etat_erreur); return 1; }
            booted = 1; hl_f = (int)meta; hl_pad(hl_f);
            fprintf(stderr, "état chargé : %s, reprise à l'image %d\n", st_load_path, hl_f);
        }
        /* --savestate F:fichier : état pris à la première fin d'image hors fonction lisible après l'image F */
        if (!setjmp(hl_jb)) { hl_jb_on = 1; while (hl_f <= headless) {
            run_frame(); hl_vblank();
            if (st_save_f >= 0 && !st_saved && hl_f > st_save_f) {
                st_saved = 1; etat_pending_done();
                if (etat_sauver(st_save_path, (u32)hl_f)) fprintf(stderr, "état sauvé : %s, reprise à l'image %d\n", st_save_path, hl_f);
                else fprintf(stderr, "--savestate %s : %s\n", st_save_path, etat_erreur);
            }
        } }
        hl_jb_on = 0;
        record_close();                                           /* --record arrêté par la fin du test */
#ifdef _WIN32
        if (mshot) { grab(); menu_shot(mshot, mtab); }
#endif
        if (hl_hf) fclose(hl_hf);
        { void game_report(void); game_report(); }
        if (coverf) { void game_cover_save(const char *); game_cover_save(coverf); }
        if (proff) { void rc_profile_save(const char *); rc_profile_save(proff); }
        if (collectf) fprintf(stderr, "%d blocs notés dans %s\n", rc_collect_save(collectf), collectf);
        if (gendir) fprintf(stderr, "%d blocs traduits en C dans %s\n", rc_generate(gendir), gendir);
        if (hl_wf) {                                              /* en-tête WAV 44 100 Hz stéréo 16 bits */
            u32 v; memcpy(wh_, "RIFF", 4); v = 36 + hl_wav_n * 4; memcpy(wh_ + 4, &v, 4); memcpy(wh_ + 8, "WAVEfmt ", 8);
            v = 16; memcpy(wh_ + 16, &v, 4); u16 t = 1; memcpy(wh_ + 20, &t, 2); t = 2; memcpy(wh_ + 22, &t, 2);
            v = 44100; memcpy(wh_ + 24, &v, 4); v = 44100 * 4; memcpy(wh_ + 28, &v, 4); t = 4; memcpy(wh_ + 32, &t, 2); t = 16; memcpy(wh_ + 34, &t, 2);
            memcpy(wh_ + 36, "data", 4); v = hl_wav_n * 4; memcpy(wh_ + 40, &v, 4);
            fseek(hl_wf, 0, SEEK_SET); fwrite(wh_, 1, 44, hl_wf); fclose(hl_wf);
        }
        return 0;
    }
#ifdef _WIN32
    {
        char cbf[700]; snprintf(cbf, sizeof cbf, "%scb2native_blocs.bin", dir);
        if (!collectf) { collectf = cbf; rc_collect_load(cbf); }
        snprintf(etat_path, sizeof etat_path, "%scb2native_rapide.etat", dir);
        wl_open(dir, cue);
        { const char *e = getenv("PERF"); perf_on = gpu_perf_on = e && *e && *e != '0'; }
        if (cd_disc_info()[0]) {                                /* format sans musique ni son des films : bandeau 10 s */
            notice(cd_disc_info()); notice_ms = 10000;
            if (cd_music_ready()) { size_t l = strlen(notice_txt); snprintf(notice_txt + l, sizeof notice_txt - l, " (musiques de l'autre version)"); }
        }
        int r = run_window();
        rc_collect_save(collectf);
        return r;
    }
#else
    fprintf(stderr, "fenêtre : Windows seulement (utiliser --headless)\n"); return 1;
#endif
}
