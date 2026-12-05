/* Cool Boarders 2 natif : fenêtre Windows, manette, cadence 50 Hz, démarrage rapide.
 * Usage : cb2native.exe [options] disque.chd|disque.cue
 *   --bios fichier       BIOS PlayStation du joueur (défaut : scph5502.bin à côté de l'exe ou dans emu/sys)
 *   --logo               démarrage complet par le BIOS (logo PlayStation) au lieu du démarrage rapide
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
 *   --no-textes          textes du jeu d'origine (sinon redessinés en vectoriel en x2..x4)
 *   --dump-2d F:fichier  outil : éléments 2D texturés de l'image F et mémoire vidéo (pour tools/hd2d.py)
 *   --no-subpixel        sommets entiers comme la console (sinon positions exactes du GTE)
 *   --poke F:ADR:VAL     écrit le mot de 16 bits VAL (hexadécimal) à l'adresse ADR de la RAM à l'image F (essais :
 *                        parcours débloqués…)
 *   --neige / --eclairage   effets en x2..x4 : neige poudreuse, éclairage réaliste (sinon cb2native.ini ; coupés en test)
 *   --scale N            résolution interne x1..x4 (sinon cb2native.ini ; x1 en test)
 *   --shot F:fichier     capture PNG à l'image F (répétable, mode headless)
 *   --press F-G:BOUTONS  boutons tenus des images F à G (ex. 300-310:START ; noms : CROSS CIRCLE SQUARE TRIANGLE
 *                        START SELECT UP DOWN LEFT RIGHT L1 R1 L2 R2, séparés par +)
 *   --fenetre-test N:dossier:pas   en fenêtre : boutons de --press/--hasard, image affichée enregistrée toutes les
 *                        « pas » images (dossier/f_IMAGE.png), sortie à l'image N
 *   --hasard F-G:GRAINE  de F à G, un bouton tiré au hasard (graine donnée) toutes les 8 images, tenu 3 images : pour
 *                        parcourir menus et modes au hasard (tests de --verifier)
 */
#include <setjmp.h>
#include "psx.h"
#include "menu.h"
#include "fx.h"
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

/* une image : le processeur tourne jusqu'au VBlank */
static void run_frame(void) {
    P->frame_done = 0;
    while (!P->frame_done) {
        if (fastboot && !booted && P->cpu.pc == 0x80030000) {   /* shell du BIOS (logo) : retour immédiat, le BIOS lance le disque */
            booted = 1;
            P->cpu.pc = P->cpu.r[31]; P->cpu.next_pc = P->cpu.pc + 4;
        }
        if (rc_mode) cpu_block(); else cpu_step();
        hw_tick();
    }
}

/* ------------------------------------------------------------------ image affichée -> pixels 32 bits */
#define FB_MAX (2560 * 2304)          /* 640 x 576 en x4 */
static u32 fb[FB_MAX]; static int fb_w, fb_h;

/* image 15 bits d'une mémoire vidéo à l'échelle S (coin x, y et taille w, h en pixels d'origine) */
static u32 c15[32768];                /* couleur 15 bits -> 32 bits */
static void grab_from(const u16 *buf, int S, int x, int y, int w, int h) {
    if (!c15[0x7fff]) for (u32 c = 0; c < 32768; c++) c15[c] = (c & 31) << 19 | ((c >> 5) & 31) << 11 | ((c >> 10) & 31) << 3;
    int st = 1024 * S, W = w * S, H = h * S, X = x * S, Y = y * S;
    fb_w = W; fb_h = H;
    for (int j = 0; j < H; j++) {
        const u16 *row = buf + (size_t)((Y + j) % (512 * S)) * st;
        u32 *o = fb + (size_t)j * W;
        if (X + W <= st) { const u16 *r = row + X; for (int i = 0; i < W; i++) o[i] = c15[r[i] & 0x7fff]; }
        else for (int i = 0; i < W; i++) o[i] = c15[row[(X + i) % st] & 0x7fff];
    }
    fx_post(fb, buf, S, X, Y, W, H);                   /* neige poudreuse, éclairage (fx.c) */
}

static void grab(void) {
    int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24);
    if (w <= 0) { fb_w = 320; fb_h = 240; memset(fb, 0, sizeof(u32) * fb_w * fb_h); return; }
    if (h > 576) h = 576;
    gpu_flush();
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
    int st = w > 0 && !is24 ? gpu_interp_info(&shown, &dt) : 0;
    if (st) {
        double a = st == 2 ? 1 : force_alpha >= 0 ? force_alpha : (t - shown) / dt;
        int dx, dy;
        if (h > 576) h = 576;
        if (gpu_interp_render(a, &dx, &dy)) { grab_from(gpu_ivram, gpu_scale, dx, dy, w, h); return; }
    }
    grab();
}
static void save_png(const char *path) { save_png_buf(path, fb, fb_w, fb_h); }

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
static int is_full, win_wide;
/* image 16:9 : format choisi dans le menu, ou option WIDESCREEN du Remix (mode auto) */
static int want_wide(void) { return cfg.aspect == 2 || (cfg.aspect == 0 && remix_widescreen()); }
/* Seules les images 3D sont rendues en 16:9 par le jeu (matrice de vue) : les écrans 2D (chargements, vidéos, écran
 * titre, menus) restent en 4:3, montrés avec des bandes noires sur les côtés. Image 3D : le GTE a projeté des sommets
 * depuis moins de 12 VBlank (le jeu dessine une image toutes les 2 ou 3 VBlank). */
/* Seulement dans les overlays de course : le menu BOARDER (rider en 3D) n'utilise pas la matrice élargie. Overlay
 * reconnu à ses 32 premiers octets en mémoire (0x8005AEA8), lus sur le disque au premier besoin. */
static u32 w3_seen; static u64 w3_n, w3_last;
static u8 race_sig[9][32]; static int race_n = -1;
static int race_now(void) {
    if (race_n < 0) {
        static const char *nm[] = { "SBC1.BIN", "SBC2.BIN", "FREE.BIN", "BP.BIN", "HP.BIN", "OMT.BIN", "TM.BIN", "VS.BIN", "COMB.BIN" };
        race_n = 0;
        for (int i = 0; i < 9; i++) { u32 l, sz; u8 b[2048]; if (iso_find(nm[i], &l, &sz) && sz >= 32 && cd_read_sector_user(l, b)) memcpy(race_sig[race_n++], b, 32); }
    }
    for (int i = 0; i < race_n; i++) if (!memcmp(P->ram + 0x5AEA8, race_sig[i], 32)) return 1;
    return 0;
}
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
        RECT r = { 0, 0, w, h }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
        RECT cur; GetClientRect(wnd, &cur);
        if (cur.right != w || cur.bottom != h) SetWindowPos(wnd, 0, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    }
}

static void menu_key(int k) { if (menu_input(k)) apply_window(); }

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
    MenuLine L[16]; int n = menu_lines(L);
    y = py + lh * 3 + lh / 3;
    for (int i = 0; i < n; i++, y += lh) {
        int sel = i == menu_cursor;
        if (sel) { RECT r = { px + lh / 2, y - 2, px + pw - lh / 2, y + lh - 4 }; HBRUSH b = CreateSolidBrush(RGB(50, 56, 90)); FillRect(dc, &r, b); DeleteObject(b); }
        SetTextColor(dc, sel ? RGB(255, 255, 255) : RGB(200, 205, 220));
        txt(dc, px + lh, y, L[i].label);
        int on = !strcmp(L[i].value, "ON");
        SetTextColor(dc, on ? RGB(90, 230, 120) : !strcmp(L[i].value, "OFF") ? RGB(240, 90, 80) : RGB(240, 200, 40));
        txt(dc, px + pw - lh - txt_w(dc, L[i].value), y, L[i].value);
    }
    SelectObject(dc, font_small); SetTextColor(dc, RGB(130, 140, 170));
    const char *h1 = menu_tab < 6 ? "Effet à la scène suivante (16:9 et chocs : tout de suite). Sauvé avec la carte mémoire."
                                  : "Alt+Entrée ou F11 : plein écran    Tab maintenu : accéléré    Alt+F4 : quitter";
    const char *h2 = "Haut/Bas : choisir    Gauche/Droite, Entrée (A) : changer    Q/E (LB/RB) : onglet    Échap, F1 (L3+R3) : fermer";
    int fh = lh * 3 / 5;
    txt(dc, px + lh, py + ph - lh / 3 - fh * 2 - fh / 2, h1);
    txt(dc, px + lh, py + ph - lh / 3 - fh, h2);
}

static void render(HDC dc, int cw, int ch) {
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
    int wide = scene_wide();
    int an = wide ? 16 : 4, ad = wide ? 9 : 3;
    int dw = cw, dh = cw * ad / an; if (dh > ch) { dh = ch; dw = ch * an / ad; }
    int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
    const u32 *src = fb;
    if (menu_open) { for (int i = 0; i < fb_w * fb_h; i++) dim[i] = (fb[i] >> 2) & 0x3f3f3f; src = dim; }
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = fb_w; bi.bmiHeader.biHeight = -fb_h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(bdc, cfg.smooth ? HALFTONE : COLORONCOLOR); SetBrushOrgEx(bdc, 0, 0, 0);
    StretchDIBits(bdc, dx, dy, dw, dh, 0, 0, fb_w, fb_h, src, &bi, DIB_RGB_COLORS, SRCCOPY);
    if (menu_open) draw_menu(bdc, cw, ch);
}

static void present(void) {
    RECT rc; GetClientRect(wnd, &rc);
    int cw = rc.right, ch = rc.bottom; if (cw <= 0 || ch <= 0) return;
    HDC dc = GetDC(wnd);
    render(dc, cw, ch);
    BitBlt(dc, 0, 0, cw, ch, bdc, 0, 0, SRCCOPY);
    ReleaseDC(wnd, dc);
}

/* test : l'image avec le menu ouvert sur l'onglet t, en PNG 960 x 720 */
static void menu_shot(const char *path, int tab) {
    HDC sc = GetDC(0);
    menu_open = 1; menu_tab = tab; menu_cursor = 1;
    render(sc, 960, 720);
    static u32 px[960 * 720];
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = 960; bi.bmiHeader.biHeight = -720;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    GetDIBits(bdc, bbm, 0, 720, px, &bi, DIB_RGB_COLORS);
    ReleaseDC(0, sc);
    save_png_buf(path, px, 960, 720);
    menu_open = 0;
}

/* Fenêtre, une image (un VBlank) : win_vblank() est appelé après chaque VBlank du jeu, par la boucle de run_window()
 * ou, quand une fonction lisible appelle du code d'origine qui attend un VBlank, depuis cet appel (game_vblank_hook) :
 * le son, l'affichage, la manette et la cadence suivent les VBlank du jeu, même au milieu d'une fonction lisible. */
typedef HRESULT (WINAPI *DwmFlushFn)(void);
static DwmFlushFn w_dwm_flush;                /* attente du prochain rafraîchissement de l'écran (composition de Windows) */
static LARGE_INTEGER w_freq, w_t0;
static u64 w_frame;                           /* VBlank émulés depuis w_t0 */
static int w_smooth;
/* test en fenêtre (--fenetre-test N:dossier:pas) : boutons programmés (--press, --hasard), image affichée enregistrée
 * toutes les « pas » images dans dossier/f_IMAGE.png, sortie à l'image N (réglages : cb2native.ini à côté de l'exe) */
static int wt_n, wt_step = 25, wt_f, wt_saved; static char wt_dir[260]; static u16 wt_pad;
static u16 script_pad(int f);
static void save_png(const char *path);
static void win_poll(void) {                  /* messages, manette, réglages du menu */
    MSG m; while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
    u16 xb = pad_xinput();
    pad_buttons = menu_open ? 0 : (key_buttons | xb | wt_pad);
    if (gpu_scale != cfg.res + 1) { gpu_set_scale(cfg.res + 1); grab(); }   /* changé dans le menu */
    gpu_subpixel = cfg.subpix; gpu_perspective = cfg.persp; gpu_interp = cfg.interp; gpu_hdtex = cfg.hdtex; gpu_hd2d = cfg.hd2d;
    fx_snow = cfg.snow; fx_light = cfg.light;
    if (want_wide() != win_wide) apply_window();   /* option 16:9 changée (menu ou écran REMIX du jeu) : la fenêtre suit */
    /* images fluides : l'émulation garde sa cadence (50 VBlank par seconde), l'affichage suit l'écran
     * (60 Hz ou plus) et redessine la dernière image du jeu à l'instant voulu, sommets interpolés */
    int smooth = cfg.interp && !turbo && !menu_open && w_dwm_flush;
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
static FILE *wlog; static volatile LONG64 wl_last;     /* instant de la dernière image (compteur de performance) */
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
        fprintf(wlog, "image %u : %.1f images du jeu/s (50 voulues), %.1f affichées/s, pire écart %.0f ms (image %u), "
                "affichage %.1f ms/image, écran %dx%d%s, %s, fenêtre %ldx%ld%s\n", P->frames, wl_n * 1000.0 / el, wl_shown * 1000.0 / el,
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
            "sous-pixel %d, perspective %d, format %d, plein écran %d, neige %d, éclairage %d\n", __DATE__, __TIME__, ts,
            (unsigned)si.dwNumberOfProcessors, disc, cfg.res + 1, cfg.interp, cfg.subpix, cfg.persp, cfg.aspect, cfg.fullscreen, cfg.snow, cfg.light);
    fflush(wlog);
    CreateThread(0, 0, wl_watch, 0, 0, 0);
}

static void win_vblank(void) {
    LARGE_INTEGER now;
    wl_note(); scene_tick();
    audio_feed();
    w_frame++;
    if (wt_n) { wt_f++; wt_pad = script_pad(wt_f); if (wt_f > wt_n) ExitProcess(0); }
    for (;;) {
        win_poll();
        if (!running) return;
        if (menu_open) {                          /* menu ouvert : le jeu attend */
            present();
            Sleep(20);
            QueryPerformanceCounter(&w_t0); w_frame = 0;
            continue;
        }
        if (w_smooth) {
            QueryPerformanceCounter(&now);
            double want = (double)(now.QuadPart - w_t0.QuadPart) / w_freq.QuadPart * 50.0;   /* VBlank voulus depuis t0 */
            if (want - w_frame > 12) { w_t0 = now; w_frame = 0; want = 0; }                 /* trop de retard : on repart */
            if ((double)w_frame < want) return;                                             /* en retard : émuler encore */
            grab_at(P->frames - ((double)w_frame - want), -1);
            present(); wt_dump();
            { LARGE_INTEGER t2; QueryPerformanceCounter(&t2); wl_show += wl_ms(now.QuadPart, t2.QuadPart); wl_shown++; }
            if (FAILED(w_dwm_flush())) Sleep(4);
            gpu_interp_display = 1;
            continue;
        }
        { LARGE_INTEGER t1, t2; QueryPerformanceCounter(&t1); grab(); present(); QueryPerformanceCounter(&t2);
          wl_show += wl_ms(t1.QuadPart, t2.QuadPart); wl_shown++; }
        wt_dump();
        if (turbo) { QueryPerformanceCounter(&w_t0); w_frame = 0; return; }
        /* cadence PAL : 50 images par seconde */
        for (;;) {
            QueryPerformanceCounter(&now);
            double el = (double)(now.QuadPart - w_t0.QuadPart) / w_freq.QuadPart, want = w_frame / 50.0;
            if (el >= want) { if (el - want > 0.25) { w_t0 = now; w_frame = 0; } break; }
            if (want - el > 0.002) Sleep(1);
        }
        return;
    }
}

static int run_window(void) {
    HINSTANCE hi = GetModuleHandle(0);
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
    win_poll();
    game_vblank_hook = win_vblank;
    while (running) { run_frame(); win_vblank(); }
    settings_save();
    if (wo) { waveOutReset(wo); waveOutClose(wo); }
    timeEndPeriod(1);
    return 0;
}
#endif

/* ------------------------------------------------------------------ programme */
typedef struct { int from, to; u16 b; } Press;
typedef struct { int frame; char path[260]; } Shot;

/* options du mode test (--headless) */
static const char *hashf, *wav; static int headless = -1, ibench, vbench;
static struct { int f, t; double a; char path[260]; } ishots[256]; static int nishots;   /* test : --ishot F:alpha:img.png, --tshot F:retard:img.png */
static Press press[256]; static int npress, hz_from, hz_to = -1; static u32 hz_seed = 1; static Shot shots[256]; static int nshots; static Shot d2f[64]; static int nd2;
static int mk_f[16], mk_t[16], mk_c[16], nmk;
static struct { int f; u32 a, v; } pokes[32]; static int npoke;   /* test : --poke F:ADRESSE:VALEUR (16 bits en RAM) */           /* test : --menu-key F:onglet:ligne (comme Entrée dans le menu) */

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
    int f = hl_f;
    if (f > headless) return;
    { s16 tmp[4096 * 2]; int n = spu_out_pull(tmp, 4096); if (hl_wf && n) { fwrite(tmp, 4, (size_t)n, hl_wf); hl_wav_n += (u32)n; } }
    for (int i = 0; i < npoke; i++) if (pokes[i].f == f) *(u16 *)(P->ram + (pokes[i].a & 0x1ffffe)) = (u16)pokes[i].v;
    for (int i = 0; i < nshots; i++) if (shots[i].frame == f) { grab(); save_png(shots[i].path); }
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
    const char *bios = 0, *cue = 0, *cardf = 0, *mshot = 0; int mtab = 0, scale_opt = 0, fx_on = 0, nosub = 0, nopersp = 0, interp_opt = 0, nohd = 0, nohd2d = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(argv[i], "--logo")) fastboot = 0;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--card") && i + 1 < argc) cardf = argv[++i];
        else if (!strcmp(argv[i], "--menu-shot") && i + 2 < argc) { mtab = atoi(argv[++i]); mshot = argv[++i]; }
        else if (!strcmp(argv[i], "--menu-key") && i + 1 < argc && nmk < 16) { if (sscanf(argv[++i], "%d:%d:%d", &mk_f[nmk], &mk_t[nmk], &mk_c[nmk]) == 3) nmk++; }
        else if (!strcmp(argv[i], "--no-cd-audio")) { extern int spu_no_cd; spu_no_cd = 1; }
        else if (!strcmp(argv[i], "--headless") && i + 1 < argc) headless = atoi(argv[++i]);
#ifdef _WIN32
        else if (!strcmp(argv[i], "--fenetre-test") && i + 1 < argc) { char *t = argv[++i], *c = strchr(t, ':'); wt_n = atoi(t);
            if (c) { snprintf(wt_dir, sizeof wt_dir, "%s", c + 1); char *e = strrchr(wt_dir, ':'); if (e && e > wt_dir + 2) { *e = 0; wt_step = atoi(e + 1); } } }
#endif
        else if (!strcmp(argv[i], "--trace")) P->trace++;
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale_opt = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--no-subpixel")) nosub = 1;
        else if (!strcmp(argv[i], "--no-perspective")) nopersp = 1;
        else if (!strcmp(argv[i], "--no-hdtex")) nohd = 1;
        else if (!strcmp(argv[i], "--hdtex")) cfg.hdtex = 1;
        else if (!strcmp(argv[i], "--no-textes")) nohd2d = 1;
        else if (!strcmp(argv[i], "--poke") && i + 1 < argc && npoke < 32) {
            char *e; pokes[npoke].f = (int)strtol(argv[++i], &e, 10);
            if (*e == ':') { pokes[npoke].a = (u32)strtoul(e + 1, &e, 16); if (*e == ':') { pokes[npoke].v = (u32)strtoul(e + 1, 0, 16); npoke++; } }
        }
        else if (!strcmp(argv[i], "--neige")) fx_on |= 1;
        else if (!strcmp(argv[i], "--eclairage")) fx_on |= 2;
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
        } else if (!strcmp(argv[i], "--dump-2d") && i + 1 < argc && nd2 < 64) {      /* outil : éléments 2D texturés + mémoire vidéo */
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            extern int gpu_d2on; gpu_d2on = 1; d2f[nd2].frame = atoi(s); snprintf(d2f[nd2].path, 260, "%s", c + 1); nd2++;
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
    if (!cue) {
        char pat[700]; snprintf(pat, sizeof pat, "%s*.chd", dir);
        WIN32_FIND_DATAA fd; HANDLE fh = FindFirstFileA(pat, &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            do { if (!found[0] || strstr(fd.cFileName, "Remix")) snprintf(found, sizeof found, "%s%s", dir, fd.cFileName); } while (FindNextFileA(fh, &fd));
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

    /* BIOS : option, à côté de l'exe (ou bios/), ou dans emu/sys de l'atelier */
    char b1[700], b2[700];
    snprintf(b1, sizeof b1, "%sscph5502.bin", dir); snprintf(b2, sizeof b2, "%sbios/scph5502.bin", dir);
    const char *cands[] = { bios, b1, b2, "scph5502.bin", "bios/scph5502.bin", "../emu/sys/scph5502.bin", "../../emu/sys/scph5502.bin", "../../../emu/sys/scph5502.bin" };
    int ok = 0;
    for (size_t i = 0; i < sizeof cands / sizeof *cands && !ok; i++) if (cands[i]) ok = load_file(cands[i], P->bios, BIOS_SIZE);
    if (!ok) {
        const char *msg = "BIOS PlayStation introuvable : mettre scph5502.bin (BIOS PAL) à côté de cb2native.exe.";
        fprintf(stderr, "%s\n", msg);
#ifdef _WIN32
        if (headless < 0) MessageBoxA(0, msg, "Cool Boarders 2 Remix natif", MB_OK);
#endif
        return 1;
    }
    if (!cd_open(cue)) {
        fprintf(stderr, "disque illisible : %s\n", cue);
#ifdef _WIN32
        if (headless < 0) MessageBoxA(0, cue, "Disque illisible", MB_OK);
#endif
        return 1;
    }

    /* carte mémoire : à côté de l'exe en fenêtre ; en test, seulement avec --card */
    void card_open(const char *path);
    if (cardf) card_open(cardf);
    else if (headless < 0) { char cp[700]; snprintf(cp, sizeof cp, "%scarte_memoire_1.mcd", dir); card_open(cp); }

    { u8 s16[2048]; if (cd_read_sector_user(16, s16)) for (int i = 0; i + 8 <= 2048; i++) if (!memcmp(s16 + i, "CB2REMIX", 8)) { remix_present = 1; break; } }
    menu_init(remix_present);
    if (headless < 0) settings_load(dir);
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
    if (headless >= 0) { cfg.snow = fx_on & 1; cfg.light = fx_on >> 1 & 1; }
    fx_snow = cfg.snow; fx_light = cfg.light;
    if (headless >= 0) cfg.interp = interp_opt;
    gpu_interp = cfg.interp;

    cpu_reset(); hw_reset();

    if (headless >= 0) {
        hl_hf = hashf ? fopen(hashf, "w") : 0;
        hl_wf = wav ? fopen(wav, "wb") : 0; u8 wh_[44] = { 0 };
        if (hl_wf) fwrite(wh_, 1, 44, hl_wf);
        game_vblank_hook = hl_vblank;
        hl_f = 1; hl_pad(1);
        if (!setjmp(hl_jb)) { hl_jb_on = 1; while (hl_f <= headless) { run_frame(); hl_vblank(); } }
        hl_jb_on = 0;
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
        wl_open(dir, cue);
        int r = run_window();
        rc_collect_save(collectf);
        return r;
    }
#else
    fprintf(stderr, "fenêtre : Windows seulement (utiliser --headless)\n"); return 1;
#endif
}
