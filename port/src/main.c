/* Cool Boarders 2 natif : fenêtre Windows, manette, cadence 50 Hz, démarrage rapide.
 * Usage : cb2native.exe [options] disque.chd|disque.cue
 *   --bios fichier       BIOS PlayStation du joueur (défaut : scph5502.bin à côté de l'exe ou dans emu/sys)
 *   --logo               démarrage complet par le BIOS (logo PlayStation) au lieu du démarrage rapide
 *   --headless N         sans fenêtre : N images puis sortie (tests)
 *   --shot F:fichier     capture PNG à l'image F (répétable, mode headless)
 *   --press F-G:BOUTONS  boutons tenus des images F à G (ex. 300-310:START ; noms : CROSS CIRCLE SQUARE TRIANGLE
 *                        START SELECT UP DOWN LEFT RIGHT L1 R1 L2 R2, séparés par +)
 */
#include "psx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <mmsystem.h>
#endif

static Psx machine;
extern u32 n_irq;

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

static int fastboot = 1, booted;

/* une image : le processeur tourne jusqu'au VBlank */
static void run_frame(void) {
    P->frame_done = 0;
    while (!P->frame_done) {
        if (fastboot && !booted && P->cpu.pc == 0x80030000) {   /* shell du BIOS (logo) : retour immédiat, le BIOS lance le disque */
            booted = 1;
            P->cpu.pc = P->cpu.r[31]; P->cpu.next_pc = P->cpu.pc + 4;
        }
        cpu_step();
        hw_tick();
    }
}

/* ------------------------------------------------------------------ image affichée -> pixels 32 bits */
static u32 fb[1024 * 576]; static int fb_w, fb_h;

static void grab(void) {
    int x, y, w, h, is24; gpu_display_rect(&x, &y, &w, &h, &is24);
    if (w <= 0) { fb_w = 320; fb_h = 240; memset(fb, 0, sizeof(u32) * fb_w * fb_h); return; }
    if (h > 576) h = 576;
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
static void save_png(const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    int w = fb_w, h = fb_h; size_t rl = (size_t)w * 3 + 1, raw_n = rl * h;
    u8 *raw = malloc(raw_n);
    for (int j = 0; j < h; j++) { u8 *o = raw + j * rl; *o++ = 0; for (int i = 0; i < w; i++) { u32 c = fb[j * w + i]; *o++ = c >> 16; *o++ = c >> 8; *o++ = (u8)c; } }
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

/* ------------------------------------------------------------------ fenêtre */
#ifdef _WIN32
static HWND wnd; static volatile int running = 1;
static u16 key_buttons;

static const struct { int vk; u16 b; } keymap[] = {
    { VK_UP, B_UP }, { VK_DOWN, B_DOWN }, { VK_LEFT, B_LEFT }, { VK_RIGHT, B_RIGHT },
    { 'X', B_CROSS }, { 'C', B_CIRCLE }, { 'S', B_SQUARE }, { 'D', B_TRIANGLE },
    { VK_RETURN, B_START }, { VK_BACK, B_SELECT }, { VK_RSHIFT, B_SELECT },
    { 'Q', B_L1 }, { 'E', B_R1 }, { 'A', B_L2 }, { 'Z', B_R2 } };

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: running = 0; return 0;
    case WM_KEYDOWN: case WM_KEYUP: {
        int down = m == WM_KEYDOWN, vk = (int)w;
        if (vk == VK_SHIFT) vk = MapVirtualKey((l >> 16) & 0xff, MAPVK_VSC_TO_VK_EX);
        if (vk == VK_ESCAPE && down) { running = 0; return 0; }
        for (size_t i = 0; i < sizeof keymap / sizeof *keymap; i++)
            if (keymap[i].vk == vk) { if (down) key_buttons |= keymap[i].b; else key_buttons &= ~keymap[i].b; }
        return 0;
    }
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); return 0; }
    }
    return DefWindowProc(h, m, w, l);
}

typedef DWORD (WINAPI *XInputGetStateFn)(DWORD, XINPUT_STATE *);
static XInputGetStateFn xget;

static u16 pad_xinput(void) {
    if (!xget) return 0;
    XINPUT_STATE s; if (xget(0, &s) != ERROR_SUCCESS) return 0;
    WORD b = s.Gamepad.wButtons; u16 r = 0;
    if (b & XINPUT_GAMEPAD_DPAD_UP) r |= B_UP; if (b & XINPUT_GAMEPAD_DPAD_DOWN) r |= B_DOWN;
    if (b & XINPUT_GAMEPAD_DPAD_LEFT) r |= B_LEFT; if (b & XINPUT_GAMEPAD_DPAD_RIGHT) r |= B_RIGHT;
    if (b & XINPUT_GAMEPAD_A) r |= B_CROSS; if (b & XINPUT_GAMEPAD_B) r |= B_CIRCLE;
    if (b & XINPUT_GAMEPAD_X) r |= B_SQUARE; if (b & XINPUT_GAMEPAD_Y) r |= B_TRIANGLE;
    if (b & XINPUT_GAMEPAD_START) r |= B_START; if (b & XINPUT_GAMEPAD_BACK) r |= B_SELECT;
    if (b & XINPUT_GAMEPAD_LEFT_SHOULDER) r |= B_L1; if (b & XINPUT_GAMEPAD_RIGHT_SHOULDER) r |= B_R1;
    if (s.Gamepad.bLeftTrigger > 100) r |= B_L2; if (s.Gamepad.bRightTrigger > 100) r |= B_R2;
    int lx = s.Gamepad.sThumbLX, ly = s.Gamepad.sThumbLY;
    if (lx < -16000) r |= B_LEFT; if (lx > 16000) r |= B_RIGHT; if (ly > 16000) r |= B_UP; if (ly < -16000) r |= B_DOWN;
    return r;
}

/* son : waveOut, une trame (882 échantillons stéréo) par image */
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
    if (queued >= NBUF - 2) return;                         /* trop d'avance : on lâche cette trame */
    WAVEHDR *h = &wh[wnext];
    if (!(h->dwFlags & WHDR_DONE)) return;
    if (h->dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(wo, h, sizeof *h);
    memcpy(wbuf[wnext], tmp, (size_t)n * 4);
    memset(h, 0, sizeof *h); h->lpData = (LPSTR)wbuf[wnext]; h->dwBufferLength = (DWORD)n * 4;
    waveOutPrepareHeader(wo, h, sizeof *h); waveOutWrite(wo, h, sizeof *h);
    wnext = (wnext + 1) % NBUF;
}

static void present(void) {
    RECT rc; GetClientRect(wnd, &rc);
    int cw = rc.right, ch = rc.bottom; if (cw <= 0 || ch <= 0) return;
    /* 4:3 au centre */
    int dw = cw, dh = cw * 3 / 4; if (dh > ch) { dh = ch; dw = ch * 4 / 3; }
    int dx = (cw - dw) / 2, dy = (ch - dh) / 2;
    HDC dc = GetDC(wnd);
    BITMAPINFO bi; memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof bi.bmiHeader; bi.bmiHeader.biWidth = fb_w; bi.bmiHeader.biHeight = -fb_h;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32; bi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(dc, COLORONCOLOR);
    if (dx > 0) { PatBlt(dc, 0, 0, dx, ch, BLACKNESS); PatBlt(dc, dx + dw, 0, cw - dx - dw, ch, BLACKNESS); }
    if (dy > 0) { PatBlt(dc, 0, 0, cw, dy, BLACKNESS); PatBlt(dc, 0, dy + dh, cw, ch - dy - dh, BLACKNESS); }
    StretchDIBits(dc, dx, dy, dw, dh, 0, 0, fb_w, fb_h, fb, &bi, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(wnd, dc);
}

static int run_window(void) {
    HINSTANCE hi = GetModuleHandle(0);
    WNDCLASS wc; memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = wndproc; wc.hInstance = hi; wc.lpszClassName = "CB2Native"; wc.hCursor = LoadCursor(0, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClass(&wc);
    RECT r = { 0, 0, 960, 720 }; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    wnd = CreateWindow("CB2Native", "Cool Boarders 2 Remix - natif", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                       CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, 0, 0, hi, 0);
    HMODULE xi = LoadLibraryA("xinput1_4.dll"); if (!xi) xi = LoadLibraryA("xinput9_1_0.dll");
    if (xi) xget = (XInputGetStateFn)(void *)GetProcAddress(xi, "XInputGetState");
    timeBeginPeriod(1);
    audio_open();
    LARGE_INTEGER freq, t0, now; QueryPerformanceFrequency(&freq); QueryPerformanceCounter(&t0);
    u64 frame = 0;
    while (running) {
        MSG m; while (PeekMessage(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessage(&m); }
        pad_buttons = key_buttons | pad_xinput();
        run_frame(); frame++;
        audio_feed();
        grab(); present();
        /* cadence PAL : 50 images par seconde */
        for (;;) {
            QueryPerformanceCounter(&now);
            double el = (double)(now.QuadPart - t0.QuadPart) / freq.QuadPart, want = frame / 50.0;
            if (el >= want) { if (el - want > 0.25) { t0 = now; frame = 0; } break; }
            if (want - el > 0.002) Sleep(1);
        }
    }
    if (wo) { waveOutReset(wo); waveOutClose(wo); }
    timeEndPeriod(1);
    return 0;
}
#endif

/* ------------------------------------------------------------------ programme */
typedef struct { int from, to; u16 b; } Press;
typedef struct { int frame; char path[260]; } Shot;

int main(int argc, char **argv) {
    P = &machine;
    const char *bios = 0, *cue = 0, *wav = 0; int headless = -1;
    Press press[256]; int npress = 0; Shot shots[256]; int nshots = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--bios") && i + 1 < argc) bios = argv[++i];
        else if (!strcmp(argv[i], "--logo")) fastboot = 0;
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(argv[i], "--no-cd-audio")) { extern int spu_no_cd; spu_no_cd = 1; }
        else if (!strcmp(argv[i], "--headless") && i + 1 < argc) headless = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--trace")) P->trace++;
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc && nshots < 256) {
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            shots[nshots].frame = atoi(s); snprintf(shots[nshots].path, 260, "%s", c + 1); nshots++;
        } else if (!strcmp(argv[i], "--press") && i + 1 < argc && npress < 256) {
            char *s = argv[++i], *c = strchr(s, ':'); if (!c) continue;
            int a = atoi(s), b = a; char *d = strchr(s, '-'); if (d && d < c) b = atoi(d + 1);
            press[npress].from = a; press[npress].to = b; press[npress].b = parse_buttons(c + 1); npress++;
        } else cue = argv[i];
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

    cpu_reset(); hw_reset();

    if (headless >= 0) {
        FILE *wf = wav ? fopen(wav, "wb") : 0; u32 wav_n = 0; u8 wh_[44] = { 0 };
        if (wf) fwrite(wh_, 1, 44, wf);
        for (int f = 1; f <= headless; f++) {
            u16 b = 0; for (int i = 0; i < npress; i++) if (f >= press[i].from && f <= press[i].to) b |= press[i].b;
            pad_buttons = b;
            run_frame();
            { s16 tmp[4096 * 2]; int n = spu_out_pull(tmp, 4096); if (wf && n) { fwrite(tmp, 4, (size_t)n, wf); wav_n += (u32)n; } }
            for (int i = 0; i < nshots; i++) if (shots[i].frame == f) { grab(); save_png(shots[i].path); }
            if (f % 100 == 0 || (P->trace && f < 30))
                fprintf(stderr, "image %d pc=%08x istat=%03x imask=%03x sr=%08x irqs=%u vs=%u\n", f, P->cpu.pc, P->i_stat, P->i_mask, P->cpu.cop0[C0_SR], n_irq, *(u32 *)(P->ram + 0x4f6c4));
            if (f % 100 == 0) n_irq = 0;
            if (P->trace && f % 500 == 0) { void spu_debug(void); spu_debug(); }
        }
        if (wf) {                                              /* en-tête WAV 44 100 Hz stéréo 16 bits */
            u32 v; memcpy(wh_, "RIFF", 4); v = 36 + wav_n * 4; memcpy(wh_ + 4, &v, 4); memcpy(wh_ + 8, "WAVEfmt ", 8);
            v = 16; memcpy(wh_ + 16, &v, 4); u16 t = 1; memcpy(wh_ + 20, &t, 2); t = 2; memcpy(wh_ + 22, &t, 2);
            v = 44100; memcpy(wh_ + 24, &v, 4); v = 44100 * 4; memcpy(wh_ + 28, &v, 4); t = 4; memcpy(wh_ + 32, &t, 2); t = 16; memcpy(wh_ + 34, &t, 2);
            memcpy(wh_ + 36, "data", 4); v = wav_n * 4; memcpy(wh_ + 40, &v, 4);
            fseek(wf, 0, SEEK_SET); fwrite(wh_, 1, 44, wf); fclose(wf);
        }
        return 0;
    }
#ifdef _WIN32
    return run_window();
#else
    fprintf(stderr, "fenêtre : Windows seulement (utiliser --headless)\n"); return 1;
#endif
}
