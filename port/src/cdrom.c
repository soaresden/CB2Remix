/* Lecteur CD : contrôleur (commandes, réponses, interruptions), lecture des secteurs depuis l'image du joueur, et son CD
 * (pistes audio, XA-ADPCM).
 *
 * Formats d'image acceptés (img_open) :
 *   - .chd v5 (codecs cdlz / cdzl / cdfl), lu directement ;
 *   - .cue avec un seul .bin ou un .bin par piste (format Redump : « (Track 01).bin », « (Track 02).bin »…), lignes
 *     FILE / TRACK / INDEX 00 / INDEX 01 / PREGAP ; FILE … BINARY (audio petit-boutiste), MOTOROLA (gros-boutiste),
 *     WAVE (.wav PCM 16 bits stéréo) ; pistes MODE2/2352, et MODE1/2048 / MODE2/2048 (image .iso dans un .cue) ;
 *     Un .cue de la seule piste de données reçoit aussi les pistes audio des *.DA (absentes, muettes), voir plus bas ;
 *   - .bin seul (secteurs bruts de 2352 octets) : si un .cue du même dossier le cite, c'est lui qu'on ouvre ; sinon la
 *     table des pistes est refaite d'après le disque : piste 1 = données, pistes audio = fichiers *.DA du système de
 *     fichiers (Cool Boarders 2 : /CDDA/BGMx.DA, chacun pointe sur le début, INDEX 01, d'une piste ; prégap de 2 s
 *     supposé, comme sur le disque). Un « (Track 01).bin » seul n'a que les données : pistes audio muettes ;
 *   - .iso (secteurs de 2048 octets, données seules) : secteurs bruts refaits (synchro, en-tête MSF, mode 2,
 *     sous-en-tête). Un .iso n'a ni pistes audio (pas de musique) ni secteurs mode 2 forme 2 : la voix des films XA
 *     (fichiers .STR) est perdue. Sous-en-têtes refaits selon la convention des films PsyQ : dans un .STR, secteur
 *     vidéo (mot 0x80010160 en tête) = fichier 1 canal 1 « temps réel + données » ; autre secteur non nul = son XA
 *     (fichier 1 canal 1, stéréo 37,8 kHz), pas décodé (ses 2 048 octets sont le début tronqué de 2 324 : du bruit),
 *     mais ses données restent lisibles telles quelles (le Remix range des fichiers à la fin des films) ; ailleurs =
 *     données. Mêmes règles que tools/cb2disc.py (ISO) et site/remix/disc.js. Le jeu se joue (films compris, sans leur son) ; cd_disc_info() dit ce qui manque.
 */
#include "psx.h"
#include "menu.h"                     /* cfg.menu_cont : musique des menus continue */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include "chd.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* un morceau de fichier image : secteurs foff.. du fichier = LBA absolus abs.. (00:02:00 = 150) */
typedef struct { FILE *f; u32 abs, foff, n; u16 ssz; u8 be; u32 hdr; } Seg;
enum { IMG_NONE, IMG_CHD, IMG_CUE, IMG_BIN, IMG_ISO };
/* une image de disque : le disque du jeu (D0) ; celui des musiques de l'autre version (D1, voir version.c) */
typedef struct {
    int kind;
    Chd *ichd;
    u32 chd_disc_first[100], chd_first[100], chd_frames[100];   /* LBA absolu / trame CHD du début stocké de chaque piste */
    Seg seg[128]; int nseg;
    FILE *fl[100]; int nfl;
    u32 str[32][2]; int nstr;  /* secteurs (LBA ISO) des fichiers .STR / .XA */
    u8 *smap; u32 nsmap;       /* .iso : sorte de chaque secteur (K_…), pour refaire les sous-en-têtes */
    int ntr;
    u32 tstart[100];           /* LBA absolu du début (INDEX 01) de chaque piste */
    u32 tbeg[100];             /* LBA absolu du début de la piste, prégap compris (fin de la piste précédente) */
    u8 taudio[100];
    u32 dend;
} Img;
static Img D0, D1;
#define ntracks (D0.ntr)
#define track_start (D0.tstart)
#define disc_end (D0.dend)
char cd_licence = 'E';

static u8 idxreg, ien, iflag;
static u8 param[16]; static int nparam;
static u8 resp[16]; static int nresp, rpos;
static u8 stat, mode, filt_file, filt_chan;
static u32 seek_lba, read_lba;
static int reading, playing;
static u8 sector[2352]; static int sector_ready;
static u8 data[2352]; static int ndata, dpos;
static u8 last_hdr[8];

/* file de réponses en attente : la suivante n'arrive qu'une fois la précédente acquittée */
typedef struct { u8 type; u8 d[16]; int n; u64 at; } Resp;
static Resp q[8]; static int nq;

static u8 bcd(int v) { return (u8)(((v / 10) << 4) | (v % 10)); }
static int unbcd(u8 v) { return (v >> 4) * 10 + (v & 15); }

static void resched(void) {
    u64 t = 0;
    for (int i = 0; i < nq; i++) if (!t || q[i].at < t) t = q[i].at;
    if (reading) { /* la lecture passe aussi par la file */ }
    if (t) sched_add(EV_CD, t);
}
static void push(u8 type, const u8 *d, int n, u64 delay) {
    if (nq >= 8) return;
    Resp *r = &q[nq++]; r->type = type; r->n = n; memcpy(r->d, d, n); r->at = P->cpu.cycles + delay;
    resched();
}
static void push1(u8 type, u64 delay) { u8 s = stat; push(type, &s, 1, delay); }

static u32 period(void) { return (mode & 0x80) ? CPU_HZ / 150 : CPU_HZ / 75; }

static const u8 SYNC[12] = { 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0 };
static int str_video(const u8 *u) { return u[0] == 0x60 && u[1] == 0x01 && u[2] == 0x01 && u[3] == 0x80; }

/* EDC / ECC (mode 2 forme 1) des secteurs refaits */
static u8 ecc_f[256], ecc_b[256]; static u32 edc_t[256];
static void ecc_init(void) {
    if (edc_t[1]) return;
    for (int i = 0; i < 256; i++) {
        int j = ((i << 1) ^ (i & 0x80 ? 0x11d : 0)) & 0xff; ecc_f[i] = (u8)j; ecc_b[i ^ j] = (u8)i;
        u32 e = (u32)i; for (int k = 0; k < 8; k++) e = (e >> 1) ^ (e & 1 ? 0xd8018001u : 0); edc_t[i] = e;
    }
}
static u32 edc_calc(const u8 *p, int n) { u32 e = 0; while (n--) e = (e >> 8) ^ edc_t[(e ^ *p++) & 0xff]; return e; }
static void ecc_part(u8 *s, int majc, int minc, int majm, int mininc, int dst) {
    int size = majc * minc;
    for (int maj = 0; maj < majc; maj++) {
        int idx = (maj >> 1) * majm + (maj & 1); u8 a = 0, b = 0;
        for (int k = 0; k < minc; k++) { u8 t = s[12 + idx]; idx += mininc; if (idx >= size) idx -= size; a ^= t; b ^= t; a = ecc_f[a]; }
        a = ecc_b[ecc_f[a] ^ b]; s[dst + maj] = a; s[dst + maj + majc] = a ^ b;
    }
}
static void put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }

/* .iso : sortes de secteurs, d'après le système de fichiers (règles de gravure des disques PS1, vérifiées sur les deux
 * versions de Cool Boarders 2 : tous les sous-en-têtes refaits sont ceux du disque) */
enum { K_NONE, K_DATA, K_EOF, K_VD, K_F2, K_STR, K_STRL };
static void smap_mark(Img *d, u32 lba, u32 n, int k) {
    for (u32 i = 0; i < n; i++) if (lba + i < d->nsmap) d->smap[lba + i] = (u8)(i == n - 1 ? (k == K_STR ? K_STRL : k == K_DATA ? K_EOF : k) : k);
}
/* secteur brut refait autour des 2 048 octets de données d'un .iso (déjà en out + 24) */
static void synth_sector(const Img *d, u32 lba, u8 *out) {
    ecc_init();
    memcpy(out, SYNC, 12); out[12] = bcd(lba / 4500); out[13] = bcd(lba / 75 % 60); out[14] = bcd(lba % 75); out[15] = 2;
    u32 il = lba - 150; int k = il < d->nsmap ? d->smap[il] : K_NONE;
    u8 sh[4] = { 0, 0, 0, 0 };
    memset(out + 2072, 0, 2352 - 2072);
    switch (k) {
    case K_DATA: sh[2] = 0x08; break;
    case K_EOF: sh[2] = 0x89; break;
    case K_VD: sh[2] = 0x09; break;
    case K_F2: sh[2] = 0x20; break;                       /* zone système, secteurs 12 à 15 */
    case K_STR: case K_STRL: {                            /* film : vidéo, son XA, ou secteur vide */
        const u8 *u = out + 24; int z = 1; for (int i = 0; i < 2048 && z; i++) z = !u[i];
        u8 eof = k == K_STRL ? 0x80 : 0;
        if (str_video(u)) { sh[0] = 1; sh[1] = 1; sh[2] = 0x48 | eof; }
        else if (z) { sh[0] = 1; }
        else { sh[0] = 1; sh[1] = 1; sh[2] = 0x64 | eof; sh[3] = 1; }   /* son XA tronqué : pas décodé (read_next) */
        break;
    }
    }
    memcpy(out + 16, sh, 4); memcpy(out + 20, sh, 4);
    if (sh[2] & 0x20) return;                             /* forme 2 : EDC laissé à 0, comme sur le disque */
    put32(out + 2072, edc_calc(out + 16, 8 + 2048));
    u8 h[4]; memcpy(h, out + 12, 4); memset(out + 12, 0, 4);
    ecc_part(out, 86, 24, 2, 86, 0x81c); ecc_part(out, 52, 43, 86, 88, 0x8c8);
    memcpy(out + 12, h, 4);
}
static int raw_synth;                 /* le dernier secteur lu a été refait d'un .iso */
static int img_read_raw(Img *d, u32 lba, u8 *out) {
    raw_synth = 0;
    if (d->ichd) {
        for (int t = 1; t <= d->ntr; t++)
            if (lba >= d->chd_disc_first[t] && lba < d->chd_disc_first[t] + d->chd_frames[t]) {
                if (!chd_read_frame(d->ichd, d->chd_first[t] + (lba - d->chd_disc_first[t]), out)) return 0;
                if (d->taudio[t]) for (int i = 0; i < 2352; i += 2) { u8 x = out[i]; out[i] = out[i + 1]; out[i + 1] = x; }   /* audio du CHD : gros-boutiste */
                return 1;
            }
        memset(out, 0, 2352); return 0;
    }
    for (int k = 0; k < d->nseg; k++) {
        Seg *s = &d->seg[k];
        if (lba < s->abs || lba - s->abs >= s->n) continue;
        long long off = (long long)s->hdr + (long long)(s->foff + lba - s->abs) * s->ssz;
        if (s->ssz == 2048) {
            if (_fseeki64(s->f, off, SEEK_SET) || fread(out + 24, 1, 2048, s->f) != 2048) break;
            synth_sector(d, lba, out); raw_synth = 1; return 1;
        }
        if (_fseeki64(s->f, off, SEEK_SET) || fread(out, 1, 2352, s->f) != 2352) break;
        if (s->be) for (int i = 0; i < 2352; i += 2) { u8 x = out[i]; out[i] = out[i + 1]; out[i + 1] = x; }
        return 1;
    }
    memset(out, 0, 2352); return 0;
}
int cd_read_raw(u32 lba, u8 *out) { return img_read_raw(&D0, lba, out); }
int cd_read_sector_user(u32 lba, u8 *out) {      /* lba : numéro ISO (0 = 00:02:00) */
    u8 s[2352]; if (!cd_read_raw(lba + 150, s)) return 0;
    memcpy(out, s + 24, 2048); return 1;
}

static int open_chd(Img *d, const char *path) {
    ChdTrack tr[99]; int n = 0;
    d->ichd = chd_open(path, tr, &n); if (!d->ichd || !n) return 0;
    d->kind = IMG_CHD;
    u32 disc = 150, frame = 0;
    for (int i = 0; i < n; i++) {
        int t = tr[i].number; if (t < 1 || t > 99) continue;
        if (!tr[i].pregap_stored) disc += tr[i].pregap;
        d->chd_disc_first[t] = disc; d->chd_first[t] = frame; d->chd_frames[t] = tr[i].frames;
        d->tbeg[t] = disc; d->taudio[t] = (u8)tr[i].audio;
        d->tstart[t] = disc + (tr[i].pregap_stored ? tr[i].pregap : 0);
        disc += tr[i].frames; frame += (tr[i].frames + 3) & ~3u;
        if (t > d->ntr) d->ntr = t;
    }
    d->dend = disc;
    return 1;
}

static u32 rd32(const u8 *p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static int img_user(Img *d, u32 lba, u8 *out);
/* parcours du système de fichiers : fichiers *.DA (pistes audio) et *.STR / *.XA (films) */
typedef struct { u32 lba, size; } DaRec;
static void iso_scan(Img *d, u32 lba, u32 size, int depth, DaRec *da, int *nda, u32 *data_end) {
    if (depth > 8 || size > (1u << 20)) return;
    smap_mark(d, lba, (size + 2047) / 2048, K_DATA);
    for (u32 s = 0; s < (size + 2047) / 2048; s++) {
        u8 b[2048]; if (!img_user(d, lba + s, b)) return;
        for (u32 o = 0; o + 33 < 2048 && b[o]; o += b[o]) {
            u32 el = rd32(b + o + 2), es = rd32(b + o + 10); u8 fl = b[o + 25], nl = b[o + 32];
            if (o + 33 + nl > 2048) break;
            if (nl == 1 && b[o + 33] <= 1) continue;                     /* « . » et « .. » */
            if (fl & 2) { iso_scan(d, el, es, depth + 1, da, nda, data_end); continue; }
            char n[40]; int k = 0; for (; k < nl && k < 39 && b[o + 33 + k] != ';'; k++) n[k] = (char)toupper(b[o + 33 + k]); n[k] = 0;
            const char *x = strrchr(n, '.');
            if (x && !strcmp(x, ".DA")) { if (*nda < 99) { da[*nda].lba = el; da[*nda].size = es; (*nda)++; } continue; }
            int film = x && (!strcmp(x, ".STR") || !strcmp(x, ".XA"));
            if (film && d->nstr < 32) { d->str[d->nstr][0] = el; d->str[d->nstr][1] = el + (es + 2047) / 2048; d->nstr++; }
            smap_mark(d, el, es ? (es + 2047) / 2048 : 1, film ? K_STR : K_DATA);
            if (el + (es + 2047) / 2048 > *data_end) *data_end = el + (es + 2047) / 2048;
        }
    }
}
/* .iso : zone système, descripteurs de volume, tables des chemins (les répertoires et fichiers : iso_scan) */
static void iso_prepare(Img *d) {
    u32 n = 0;
    for (int k = 0; k < d->nseg; k++) if (d->seg[k].ssz == 2048 && d->seg[k].abs + d->seg[k].n - 150 > n) n = d->seg[k].abs + d->seg[k].n - 150;
    if (!n || d->smap) return;
    d->smap = calloc(n, 1); if (!d->smap) return;
    d->nsmap = n;
    smap_mark(d, 0, 12, K_DATA); d->smap[11] = K_DATA; smap_mark(d, 12, 4, K_F2);
    u8 b[2048], pvd[2048] = { 0 };
    for (u32 l = 16; l < 48 && img_user(d, l, b); l++) {
        if (l == 16) memcpy(pvd, b, 2048);
        if (b[0] == 255) { smap_mark(d, l, 1, K_EOF); break; }
        smap_mark(d, l, 1, K_VD);
    }
    if (memcmp(pvd + 1, "CD001", 5)) return;
    u32 psz = rd32(pvd + 132), pn = (psz + 2047) / 2048;
    u32 pt[4] = { rd32(pvd + 140), rd32(pvd + 144), (u32)pvd[148] << 24 | pvd[149] << 16 | pvd[150] << 8 | pvd[151], (u32)pvd[152] << 24 | pvd[153] << 16 | pvd[154] << 8 | pvd[155] };
    for (int i = 0; i < 4; i++) if (pt[i]) smap_mark(d, pt[i], pn, K_DATA);
}

/* .bin seul ou .iso : piste 1 = données ; pistes audio d'après les fichiers *.DA (début INDEX 01, prégap de 2 s) */
static void toc_from_fs(Img *d) {
    d->ntr = 1; d->tstart[1] = d->tbeg[1] = 150; d->taudio[1] = 0;
    u8 pvd[2048]; if (!img_user(d, 16, pvd) || memcmp(pvd + 1, "CD001", 5)) return;
    DaRec da[100]; int nda = 0; u32 data_end = 0;
    iso_scan(d, rd32(pvd + 158), rd32(pvd + 166), 0, da, &nda, &data_end);
    for (int i = 1; i < nda; i++) for (int j = i; j > 0 && da[j].lba < da[j - 1].lba; j--) { DaRec x = da[j]; da[j] = da[j - 1]; da[j - 1] = x; }
    u32 end = d->dend;
    for (int i = 0; i < nda && d->ntr < 99; i++) {
        if (da[i].lba < data_end || da[i].lba < 150 || (i && da[i].lba == da[i - 1].lba)) continue;
        int t = ++d->ntr; d->tstart[t] = da[i].lba + 150; d->tbeg[t] = da[i].lba; d->taudio[t] = 1;
        u32 e = d->tstart[t] + (da[i].size + 2047) / 2048; if (e > end) end = e;
    }
    d->dend = end;
}

static FILE *img_file(Img *d, const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    if (d->nfl < 100) d->fl[d->nfl++] = f; else { fclose(f); return 0; }
    return f;
}
static long long fsize(FILE *f) { _fseeki64(f, 0, SEEK_END); return _ftelli64(f); }

static int open_raw(Img *d, const char *path, int ssz) {
    FILE *f = img_file(d, path); if (!f) return 0;
    long long sz = fsize(f);
    d->kind = ssz == 2048 ? IMG_ISO : IMG_BIN;
    Seg *s = &d->seg[d->nseg++]; memset(s, 0, sizeof *s);
    s->f = f; s->abs = 150; s->n = (u32)(sz / ssz); s->ssz = (u16)ssz;
    d->dend = 150 + s->n;
    if (ssz == 2048) iso_prepare(d);
    toc_from_fs(d);
    return d->ntr >= 1;
}

static int msf_parse(const char *p, u32 *v) { int m, s, f; if (sscanf(p, "%d:%d:%d", &m, &s, &f) != 3) return 0; *v = (u32)((m * 60 + s) * 75 + f); return 1; }
static void seg_close(Seg *s) {         /* le dernier morceau d'un fichier va jusqu'à sa fin */
    if (!s || !s->f || s->n) return;
    long long sz = fsize(s->f) - s->hdr; u32 tot = sz > 0 ? (u32)(sz / s->ssz) : 0;
    s->n = tot > s->foff ? tot - s->foff : 0;
}
static int open_cue(Img *d, const char *cue) {
    FILE *f = fopen(cue, "r"); if (!f) return 0;
    char line[1024], dir[700];
    snprintf(dir, sizeof dir, "%s", cue);
    char *sl = strrchr(dir, '/'), *bs = strrchr(dir, '\\'); if (bs > sl) sl = bs; if (sl) sl[1] = 0; else dir[0] = 0;
    int t = 0, ok = 1, nfile = 0; u32 gap = 0; Seg *cur = 0;
    d->kind = IMG_CUE;
    while (ok && fgets(line, sizeof line, f)) {
        char *p = line; while (*p == ' ' || *p == '\t' || (u8)*p == 0xEF || (u8)*p == 0xBB || (u8)*p == 0xBF) p++;
        if (!strncmp(p, "FILE", 4)) {
            char name[600] = "", *q = p + 4; while (*q == ' ' || *q == '\t') q++;
            if (*q == '"') { char *e = strchr(q + 1, '"'); if (!e) { ok = 0; break; } *e = 0; snprintf(name, sizeof name, "%s", q + 1); q = e + 1; }
            else { char *e = q; while (*e && *e != ' ' && *e != '\t') e++; char c = *e; *e = 0; snprintf(name, sizeof name, "%s", q); *e = c; q = e; }
            while (*q == ' ' || *q == '\t') q++;
            char path[1300]; if (name[0] == '/' || name[0] == '\\' || (name[0] && name[1] == ':')) snprintf(path, sizeof path, "%s", name); else snprintf(path, sizeof path, "%s%s", dir, name);
            if (cur) seg_close(cur);
            if (d->nseg >= 128) { ok = 0; break; }
            u32 abs = cur ? cur->abs + cur->n : 150;
            cur = &d->seg[d->nseg++]; memset(cur, 0, sizeof *cur);
            cur->f = img_file(d, path); if (!cur->f) { fprintf(stderr, "[cd] fichier du .cue introuvable : %s\n", path); ok = 0; break; }
            cur->abs = abs; cur->ssz = 2352; cur->be = !strncmp(q, "MOTOROLA", 8);
            if (!strncmp(q, "WAVE", 4)) {                          /* RIFF : début du bloc « data » */
                u8 h[12]; _fseeki64(cur->f, 0, SEEK_SET);
                if (fread(h, 1, 12, cur->f) == 12 && !memcmp(h, "RIFF", 4)) {
                    u32 o = 12; u8 c[8];
                    while (_fseeki64(cur->f, o, SEEK_SET) == 0 && fread(c, 1, 8, cur->f) == 8) {
                        if (!memcmp(c, "data", 4)) { cur->hdr = o + 8; break; }
                        o += 8 + rd32(c + 4) + (rd32(c + 4) & 1);
                    }
                }
                if (!cur->hdr) { fprintf(stderr, "[cd] .wav illisible : %s\n", path); ok = 0; break; }
            }
            nfile++;
        } else if (!strncmp(p, "TRACK", 5)) {
            t = atoi(p + 5); if (t < 1 || t > 99 || !cur) { ok = 0; break; }
            char *ty = p + 5; while (*ty == ' ' || *ty == '\t' || isdigit((u8)*ty)) ty++;
            d->taudio[t] = !strncmp(ty, "AUDIO", 5);
            if (strstr(ty, "/2048")) cur->ssz = 2048;
            else if (strstr(ty, "/2336") || strstr(ty, "/2328") || strstr(ty, "CDG")) { fprintf(stderr, "[cd] piste %d : format %s non géré\n", t, ty); ok = 0; break; }
            if (t > d->ntr) d->ntr = t;
            gap = 0;
        } else if (!strncmp(p, "PREGAP", 6)) { if (!msf_parse(p + 6, &gap)) gap = 0; }
        else if (!strncmp(p, "INDEX", 5) && t) {
            int i = atoi(p + 5); char *m = p + 5; while (*m == ' ' || *m == '\t') m++; while (isdigit((u8)*m)) m++;
            u32 x; if (!msf_parse(m, &x)) continue;
            if (i == 0) d->tbeg[t] = cur->abs + (x - cur->foff);
            else if (i == 1) {
                if (gap) {                                          /* prégap absent du fichier : le disque avance */
                    if (d->nseg >= 128) { ok = 0; break; }
                    Seg *nx = &d->seg[d->nseg++]; *nx = *cur;
                    cur->n = x - cur->foff; nx->foff = x; nx->abs = cur->abs + cur->n + gap; nx->n = 0; cur = nx;
                    if (!d->tbeg[t]) d->tbeg[t] = cur->abs - gap;
                    gap = 0;
                }
                d->tstart[t] = cur->abs + (x - cur->foff);
                if (!d->tbeg[t]) d->tbeg[t] = d->tstart[t];
            }
        }
    }
    fclose(f);
    if (cur) seg_close(cur);
    if (!ok || !nfile || !d->ntr) return 0;
    for (int k = 1; k <= d->ntr; k++) if (!d->tstart[k]) return 0;
    d->dend = d->seg[d->nseg - 1].abs + d->seg[d->nseg - 1].n;
    iso_prepare(d);                                         /* .iso dans un .cue : sous-en-têtes à refaire */
    if (d->ntr == 1 && !d->taudio[1] && d->tstart[1] == 150) {   /* .cue de la piste de données seule : pistes audio
        * annoncées d'après les fichiers *.DA (absentes : muettes), comme sur le disque ; le jeu voit la même table */
        u32 e = d->dend; toc_from_fs(d); if (d->dend < e) d->dend = e;
    } else if (d->smap) {                                   /* films à repérer */
        u8 pvd[2048]; DaRec da[100]; int nda = 0; u32 de = 0;
        if (img_user(d, 16, pvd) && !memcmp(pvd + 1, "CD001", 5)) iso_scan(d, rd32(pvd + 158), rd32(pvd + 166), 0, da, &nda, &de);
    }
    return 1;
}

/* .cue du même dossier qui cite ce fichier (même nom, ou un .cue qui le nomme dans une ligne FILE) */
static int cue_for(const char *path, char *out, size_t n) {
    char base[700]; snprintf(base, sizeof base, "%s", path);
    char *dot = strrchr(base, '.'), *sl = strrchr(base, '/'), *bs = strrchr(base, '\\'); if (bs > sl) sl = bs;
    if (dot && (!sl || dot > sl)) {
        static const char *ext[] = { ".cue", ".CUE", ".Cue" };
        for (int i = 0; i < 3; i++) { snprintf(out, n, "%.*s%s", (int)(dot - base), base, ext[i]); FILE *f = fopen(out, "r"); if (f) { fclose(f); return 1; } }
    }
#ifdef _WIN32
    char dir[700]; snprintf(dir, sizeof dir, "%s", path);
    char *a = strrchr(dir, '/'), *b = strrchr(dir, '\\'); if (b > a) a = b;
    const char *fname = a ? path + (a - dir) + 1 : path;
    if (a) a[1] = 0; else dir[0] = 0;
    char pat[800]; snprintf(pat, sizeof pat, "%s*.cue", dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd); int found = 0;
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        char c[1000]; snprintf(c, sizeof c, "%s%s", dir, fd.cFileName);
        FILE *f = fopen(c, "r"); if (!f) continue;
        char line[1024];
        while (!found && fgets(line, sizeof line, f)) {
            char *p = line; while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "FILE", 4)) continue;
            char *q = strchr(p, '"'), *e = q ? strchr(q + 1, '"') : 0; if (!q || !e) continue;
            *e = 0; const char *nm = q + 1, *s1 = strrchr(nm, '/'), *s2 = strrchr(nm, '\\'); if (s2 > s1) s1 = s2; if (s1) nm = s1 + 1;
            if (!_stricmp(nm, fname)) { snprintf(out, n, "%s", c); found = 1; }
        }
        fclose(f);
    } while (!found && FindNextFileA(h, &fd));
    FindClose(h);
    return found;
#else
    return 0;
#endif
}

static void img_close(Img *d) { for (int i = 0; i < d->nfl; i++) fclose(d->fl[i]); chd_close(d->ichd); free(d->smap); memset(d, 0, sizeof *d); }
static int img_open(Img *d, const char *path) {
    img_close(d);
    FILE *m = fopen(path, "rb"); if (!m) return 0;
    u8 h[16] = { 0 }, pv[8] = { 0 }; size_t got = fread(h, 1, 16, m);
    long long sz = fsize(m);
    int iso = sz >= 17 * 2048 && sz % 2048 == 0 && !_fseeki64(m, 16 * 2048, SEEK_SET) && fread(pv, 1, 8, m) == 8 && !memcmp(pv + 1, "CD001", 5);
    fclose(m);
    if (got >= 8 && !memcmp(h, "MComprHD", 8)) return open_chd(d, path);
    int raw = got >= 12 && !memcmp(h, SYNC, 12) && sz % 2352 == 0;
    int r = 0;
    if (raw || iso) {
        char cue[1000];
        if (cue_for(path, cue, sizeof cue) && open_cue(d, cue)) return 1;
        img_close(d);
        r = open_raw(d, path, raw ? 2352 : 2048);
    } else if (sz < (1 << 20)) r = open_cue(d, path);        /* un .cue est un petit fichier texte */
    if (!r) img_close(d);
    return r;
}
int cd_open(const char *cue) { return img_open(&D0, cue); }

/* pistes audio annoncées par la table des pistes mais absentes de l'image (.iso, « (Track 01).bin » seul…) */
static int img_audio_missing(Img *d) {
    int miss = 0, any = 0;
    for (int t = 1; t <= d->ntr; t++) {
        if (!d->taudio[t]) continue;
        any++;
        if (d->ichd) continue;
        int in = 0; for (int k = 0; k < d->nseg; k++) if (d->tstart[t] >= d->seg[k].abs && d->tstart[t] - d->seg[k].abs < d->seg[k].n && d->seg[k].ssz == 2352) in = 1;
        if (!in) miss++;
    }
    return any ? miss : -1;           /* -1 : aucune piste audio connue */
}
/* ce qui manque au disque du jeu, pour le journal et le bandeau de la fenêtre ("" : rien) */
const char *cd_disc_info(void) {
    static char s[200]; s[0] = 0;
    int miss = img_audio_missing(&D0), iso = D0.kind == IMG_ISO;
    for (int k = 0; k < D0.nseg; k++) if (D0.seg[k].ssz == 2048) iso = 1;
    int nomus = miss > 0 || (miss < 0 && (D0.kind == IMG_ISO || D0.kind == IMG_BIN));
    const char *films = iso && D0.nstr ? "films sans son (pas de secteurs XA)" : "";
    if (iso && nomus) snprintf(s, sizeof s, "Image .iso : pas de musique (pas de pistes audio CD)%s%s", films[0] ? ", " : "", films);
    else if (iso && films[0]) snprintf(s, sizeof s, "Image .iso : %s", films);
    else if (nomus) snprintf(s, sizeof s, "Pas de musique : image sans pistes audio CD (seulement la piste de données)");
    return s;
}
void cd_print_toc(void *file) {
    FILE *f = file;
    fprintf(f, "format : %s\n", cd_disc_kind());
    for (int t = 1; t <= D0.ntr; t++) {
        int in = D0.ichd != 0; for (int k = 0; k < D0.nseg; k++) if (D0.tstart[t] >= D0.seg[k].abs && D0.tstart[t] - D0.seg[k].abs < D0.seg[k].n) in = 1;
        fprintf(f, "piste %2d %s début %6u prégap %3u fin %6u%s\n", t, D0.taudio[t] ? "audio  " : "données", D0.tstart[t], D0.tstart[t] - D0.tbeg[t],
                t < D0.ntr ? D0.tbeg[t + 1] : D0.dend, in ? "" : "  (absente de l'image)");
    }
    for (int k = 0; k < D0.nstr; k++) fprintf(f, "film (.STR/.XA) : secteurs %u..%u\n", D0.str[k][0], D0.str[k][1] - 1);
    fprintf(f, "fin du disque %u ; %s\n", D0.dend, cd_disc_info()[0] ? cd_disc_info() : "rien ne manque");
}
const char *cd_disc_kind(void) {
    static const char *k[] = { "?", "CHD", "BIN/CUE", "BIN seul", "ISO" };
    static char s[80];
    if (D0.kind == IMG_CUE) { int nf = D0.nfl; snprintf(s, sizeof s, "BIN/CUE (%d fichier%s, %d piste%s)", nf, nf > 1 ? "s" : "", D0.ntr, D0.ntr > 1 ? "s" : ""); return s; }
    snprintf(s, sizeof s, "%s (%d piste%s)", k[D0.kind], D0.ntr, D0.ntr > 1 ? "s" : ""); return s;
}

static void menu_forget(void);
void cd_reset(void) {
    idxreg = 0; ien = 0; iflag = 0; nparam = 0; nresp = rpos = 0; stat = 0x02; mode = 0;
    reading = playing = 0; nq = 0; ndata = dpos = 0; sector_ready = 0;
    menu_forget();
}

static void lba_to_msf(u32 lba, u8 *m, u8 *s, u8 *f) { *m = bcd(lba / 4500); *s = bcd((lba / 75) % 60); *f = bcd(lba % 75); }

/* ------------------------------------------------------------------ audio : XA-ADPCM et pistes CD */
void spu_cd_push(s16 l, s16 r); u32 spu_cd_fill(void);
static int muted;
static u8 vol_ll = 0x80, vol_lr = 0, vol_rr = 0x80, vol_rl = 0, pend_ll = 0x80, pend_lr = 0, pend_rr = 0x80, pend_rl = 0;

static void cd_out(s32 l, s32 r) {
    if (muted) { l = r = 0; }
    s32 L = (l * vol_ll + r * vol_rl) >> 7, R = (r * vol_rr + l * vol_lr) >> 7;
    if (L > 32767) L = 32767; if (L < -32768) L = -32768; if (R > 32767) R = 32767; if (R < -32768) R = -32768;
    spu_cd_push((s16)L, (s16)R);
}

/* rééchantillonnage 37 800 / 18 900 Hz -> 44 100 Hz (linéaire) */
static s32 xa_old[2], xa_older[2];
static s32 rs_prev[2]; static u32 rs_frac;
static void xa_emit(s32 l, s32 r, u32 rate) {
    /* entre l'échantillon précédent et celui-ci : sorties à 44 100 Hz */
    u32 step = (rate << 16) / 44100;
    while (rs_frac < 0x10000) {
        s32 L = rs_prev[0] + (((l - rs_prev[0]) * (s32)rs_frac) >> 16), R = rs_prev[1] + (((r - rs_prev[1]) * (s32)rs_frac) >> 16);
        cd_out(L, R); rs_frac += step;
    }
    rs_frac -= 0x10000; rs_prev[0] = l; rs_prev[1] = r;
}

static void xa_decode(const u8 *raw) {
    u8 ci = raw[19];
    int stereo = ci & 1, rate = (ci & 4) ? 18900 : 37800, bits8 = (ci >> 4) & 1;
    static const int K0[4] = { 0, 60, 115, 98 }, K1[4] = { 0, 0, -52, -55 };
    static s32 mono[4032], st[2][2016];
    int nm = 0, ns[2] = { 0, 0 };
    for (int g = 0; g < 18; g++) {
        const u8 *grp = raw + 24 + g * 128;
        int units = bits8 ? 4 : 8;
        for (int u = 0; u < units; u++) {
            u8 prm = grp[4 + u];
            int filt = (prm >> 4) & 3;
            int ch = stereo ? (u & 1) : 0;
            for (int j = 0; j < 28; j++) {
                s32 smp;
                if (bits8) smp = (s32)(s8)grp[16 + j * 4 + u] << 8;
                else { int nib = (grp[16 + j * 4 + u / 2] >> ((u & 1) * 4)) & 15; smp = (s32)(s16)(nib << 12); }
                smp >>= (prm & 15);                                   /* t << (12 - plage) */
                smp += (xa_old[ch] * K0[filt] + xa_older[ch] * K1[filt] + 32) >> 6;
                if (smp > 32767) smp = 32767; if (smp < -32768) smp = -32768;
                xa_older[ch] = xa_old[ch]; xa_old[ch] = smp;
                if (stereo) st[ch][ns[ch]++] = smp; else mono[nm++] = smp;
            }
        }
    }
    if (stereo) { int n = ns[0] < ns[1] ? ns[0] : ns[1]; for (int i = 0; i < n; i++) xa_emit(st[0][i], st[1][i], (u32)rate); }
    else for (int i = 0; i < nm; i++) xa_emit(mono[i], mono[i], (u32)rate);
}

/* piste CD : 588 échantillons stéréo par secteur (dans un CHD l'audio est rangé gros-boutiste) */
static int track_of(u32 lba) { int t = 1; for (int i = 1; i <= ntracks; i++) if (track_start[i] && lba >= track_start[i]) t = i; return t; }
static u32 img_track_end(const Img *d, int t) {
    if (t < d->ntr) return d->tbeg[t + 1];               /* début du prégap de la piste suivante */
    return d->dend;
}
static u32 track_end(int t) { return img_track_end(&D0, t); }
static void audio_sample(const u8 *raw, int i, s32 *l, s32 *r) {   /* img_read_raw rend l'audio petit-boutiste */
    *l = (s16)(raw[i * 4] | raw[i * 4 + 1] << 8); *r = (s16)(raw[i * 4 + 2] | raw[i * 4 + 3] << 8);
}

/* ---- musiques d'un autre disque (option « musiques de l'autre version », voir version.c)
 * Quand le jeu lance une piste t de son disque (Play), on joue à la place la piste mus_map[t] de D1. Les deux pistes
 * n'ont pas la même durée : la position rendue au jeu (rapports, GetlocP, fin de piste) est celle de la piste du jeu
 * à la même proportion, pour qu'il voie la fin (boucle, piste suivante de la liste) quand la musique de D1 finit.
 * Niveau égalisé : gain = niveau efficace (RMS) de la piste du jeu / celui de la piste jouée, mesurés sur les disques
 * au premier besoin (8 secteurs sur 64), entre 1/4 et 2. */
static int mus_on, sub_t, sub_m; static u8 mus_map[100];
static u32 sub_lba; static s32 sub_gain = 4096;           /* gain en 1/4096 */
static float rms0[100], rms1[100];                       /* 0 : pas encore mesuré */
static float track_rms(Img *d, int t) {
    u32 a = d->tstart[t], e = img_track_end(d, t); double sum = 0; u64 n = 0; u8 raw[2352];
    /* 128 tranches de la piste, 4 secteurs de suite (un bloc du CHD) à une place tirée dans chaque tranche : un pas
     * régulier tomberait toujours sur le même temps de la mesure */
    u32 len = e > a ? e - a : 0, sl = len / 128, x = 12345;
    for (u32 k = 0; k < 128 && sl >= 4; k++) {
        x = x * 1103515245u + 12345; u32 b = a + k * sl + (x >> 8) % (sl - 3);
        for (u32 l = b; l < b + 4 && l < e; l++) {
            if (!img_read_raw(d, l, raw)) continue;
            for (int i = 0; i < 588; i++) { s32 sl_, sr_; audio_sample(raw, i, &sl_, &sr_); sum += (double)sl_ * sl_ + (double)sr_ * sr_; }
            n += 1176;
        }
    }
    double v = n ? sum / n : 0; float r = 1; while ((double)r * r < v) r *= 2;  /* racine (Newton) sans libm */
    for (int k = 0; k < 30; k++) r = (float)((r + v / r) / 2);
    return r < 1 ? 1 : r;
}
static void sub_begin(void) {                             /* read_lba (position dans le disque du jeu) -> source */
    sub_t = 0;
    if (!mus_on || !D1.kind) return;
    int t = track_of(read_lba);
    if (t < ntracks && read_lba >= track_end(t)) t++;     /* dans le prégap de la piste suivante */
    int m = t >= 2 && t < 100 ? mus_map[t] : 0;
    if (!m || m > D1.ntr) return;
    u32 ml = track_end(t) - track_start[t], sl = img_track_end(&D1, m) - D1.tstart[m];
    if (!ml || !sl) return;
    s64 rel = (s64)read_lba - track_start[t];
    sub_lba = rel < 0 ? (u32)((s64)D1.tstart[m] + rel) : D1.tstart[m] + (u32)((u64)rel * sl / ml);
    if (sub_lba >= D1.tstart[m] + sl) return;
    clock_t c0 = clock();
    if (!rms0[t]) rms0[t] = track_rms(&D0, t);
    if (!rms1[m]) rms1[m] = track_rms(&D1, m);
    float g = rms0[t] / rms1[m];
    if (rms0[t] < 64 || rms1[m] < 64) g = 1;              /* piste presque muette : pas de correction */
    if (g < 0.25f) g = 0.25f; if (g > 2) g = 2;
    sub_gain = (s32)(g * 4096); sub_t = t; sub_m = m;
    if (P->trace) fprintf(stderr, "[cd] musique : piste %d du jeu -> piste %d de l'autre disque, gain %.2f (%.0f / %.0f, %ld ms)\n", t, m, g, rms0[t], rms1[m], (long)((clock() - c0) * 1000 / CLOCKS_PER_SEC));
}
int cd_music_open(const char *path) {
    cd_music_close();
    if (!img_open(&D1, path) || img_audio_missing(&D1) != 0) { cd_music_close(); return 0; }   /* il faut ses pistes audio */
    return 1;
}
void cd_music_close(void) {
    img_close(&D1); memset(rms1, 0, sizeof rms1); sub_t = 0;
}
void cd_music_map(const u8 *map) { memcpy(mus_map, map, sizeof mus_map); }
int  cd_music_ready(void) { return D1.kind != IMG_NONE; }
void cd_music_enable(int on) {
    mus_on = on;
    if (playing) { sub_t = 0; sub_begin(); }              /* tout de suite, à la même place dans la piste */
}

/* ---- option « musique des menus continue » (cfg.menu_cont, onglet CONFORT, clé musique_menus_continue)
 * Le jeu lance ses musiques par Setloc sur le début de la piste puis Play, et relance celle d'un menu depuis le début à
 * chaque changement d'écran : piste 2 au menu des modes, piste 3 sur les écrans du rider, de la tenue, de la planche et
 * du parcours (mêmes numéros sur les deux disques), à chaque retour d'une course, après chaque écoute à la radio…
 * Ici on retient, pour ces deux pistes, le dernier secteur joué et le moment ; quand le jeu redemande Play depuis le
 * début d'une de ces pistes, on reprend là où elle en serait si elle n'avait jamais été coupée (position gardée +
 * temps écoulé, en boucle sur la durée de la piste), sauf si elle venait de finir : le jeu la reboucle et on repart du
 * début comme lui. Les rapports de position (Report, GetlocP) disent la vraie position : le jeu voit la fin de la
 * piste au bon moment et la reboucle. Mémoire propre au lancement (pas dans les sauvegardes rapides). */
#define MENU_TRACK(t) ((t) == 2 || (t) == 3)
static struct { u32 pos; u64 at; } menu_mem[100];           /* par piste : dernier secteur joué, et quand (cycles) */
static void menu_forget(void) { memset(menu_mem, 0, sizeof menu_mem); }
static void menu_note(void) {
    int t = track_of(read_lba);
    if (MENU_TRACK(t)) { menu_mem[t].pos = read_lba; menu_mem[t].at = P->cpu.cycles; }
}
static u32 menu_resume(u32 lba) {                           /* position demandée par Play -> position reprise */
    int t = track_of(lba);
    if (!cfg.menu_cont || !MENU_TRACK(t) || lba != track_start[t] || !menu_mem[t].at) return lba;
    u64 now = P->cpu.cycles; if (now < menu_mem[t].at) return lba;
    u32 len = track_end(t) - track_start[t]; if (len < 300) return lba;
    u64 rel = menu_mem[t].pos - track_start[t], adv = (now - menu_mem[t].at) * 75 / CPU_HZ;
    if (adv < 150 && rel + adv + 150 >= len) return lba;    /* la piste venait de finir : le jeu la reboucle */
    u32 pos = (u32)((rel + adv) % len);
    if (pos + 150 >= len) return lba;
    if (P->trace) fprintf(stderr, "[cd %u] musique des menus : piste %d reprise au secteur %u (+%u s) au lieu du début (dernier secteur joué %u, il y a %u s)\n",
                          P->frames, t, track_start[t] + pos, pos / 75, menu_mem[t].pos, (u32)(adv / 75));
    return track_start[t] + pos;
}

static int play_count;
static void play_next(void) {
    u8 raw[2352];
    if (sub_t && sub_lba >= img_track_end(&D1, sub_m)) {   /* la musique de remplacement finit : fin de la piste du jeu */
        read_lba = track_end(sub_t); sub_t = 0;
        if (!(mode & 2)) sub_begin();
    }
    int t = track_of(read_lba);
    if (!sub_t && read_lba >= track_end(t)) {
        if (mode & 2) { playing = 0; stat = 0x02; u8 s = stat; push(4, &s, 1, 0); return; }   /* AutoPause : INT4 fin de piste */
    }
    if (sub_t) {
        img_read_raw(&D1, sub_lba, raw);
        for (int i = 0; i < 588; i++) { s32 l, r; audio_sample(raw, i, &l, &r); cd_out((l * sub_gain) >> 12, (r * sub_gain) >> 12); }
        sub_lba++;
        s64 rs = (s64)sub_lba - D1.tstart[sub_m];
        u32 ml = track_end(sub_t) - track_start[sub_t], sl = img_track_end(&D1, sub_m) - D1.tstart[sub_m];
        read_lba = rs < 0 ? (u32)((s64)track_start[sub_t] + rs) : track_start[sub_t] + (u32)((u64)rs * ml / sl);
    } else {
        cd_read_raw(read_lba, raw);
        for (int i = 0; i < 588; i++) { s32 l, r; audio_sample(raw, i, &l, &r); cd_out(l, r); }
        read_lba++;
    }
    menu_note();
    if ((mode & 4) && (++play_count % 10) == 0) {                     /* Report : position toutes les 10 trames */
        u8 d[8]; u32 rel = read_lba - track_start[t];
        d[0] = stat; d[1] = bcd(t); d[2] = 1;
        if (play_count % 20) lba_to_msf(rel, d + 3, d + 4, d + 5), d[4] |= 0x80; else lba_to_msf(read_lba, d + 3, d + 4, d + 5);
        d[6] = 0; d[7] = 0;
        push(1, d, 8, 0);
    }
}

/* un secteur de données arrive : on le garde et on prévient le processeur (INT1) ; l'audio XA part au SPU */
static void read_next(void) {
    u8 raw[2352];
    cd_read_raw(read_lba, raw);
    { void regions_sector(u32, u8 *); regions_sector(read_lba, raw); }   /* contenus de l'autre version (regions.c) */
    { void custom_sector(u32, u8 *); custom_sector(read_lba, raw); }     /* tenues perso (custom.c) */
    read_lba++;
    int is_xa = (raw[15] == 2) && (raw[18] & 0x04);
    if (is_xa && (mode & 0x40)) {
        if (!raw_synth && (!(mode & 0x08) || (raw[16] == filt_file && raw[17] == filt_chan))) xa_decode(raw);   /* .iso : muet */
        return;
    }
    memcpy(sector, raw, 2352); sector_ready = 1;
    memcpy(last_hdr, raw + 12, 8);
    stat = 0x22;
    u8 s = stat; push(1, &s, 1, 0);
}

static u64 next_read;              /* lecture continue : prochain secteur (cycles absolus) */
void cd_tick(void) {
    u64 now = P->cpu.cycles;
    /* lecture continue : un secteur par période */
    if ((reading || playing) && now >= next_read && next_read) {
        if (reading) { next_read = now + period(); read_next(); }
        else { next_read = now + CPU_HZ / 75; play_next(); }
    }
    /* livrer la plus ancienne réponse échue si l'interruption précédente est acquittée */
    if (!(iflag & 7) && nq) {
        int k = -1;
        for (int i = 0; i < nq; i++) if (q[i].at <= now && (k < 0 || q[i].at < q[k].at)) k = i;
        if (k >= 0) {
            Resp r = q[k]; memmove(q + k, q + k + 1, (nq - k - 1) * sizeof(Resp)); nq--;
            iflag = (iflag & ~7) | r.type;
            memcpy(resp, r.d, r.n); nresp = r.n; rpos = 0;
            if (P->trace) fprintf(stderr, "[cd %u] INT%d ien=%02x n=%d\n", P->frames, r.type, ien, r.n);
            if (iflag & ien & 0x1f) irq_raise(IRQ_CDROM);
        }
    }
    u64 t = 0;
    for (int i = 0; i < nq; i++) { u64 a = q[i].at < now + 2000 && (iflag & 7) ? now + 2000 : q[i].at; if (!t || a < t) t = a; }
    if (reading || playing) { if (!next_read) next_read = now + period() + 20000; if (!t || next_read < t) t = next_read; }
    else next_read = 0;
    if (t) sched_add(EV_CD, t);
}

static void command(u8 c) {
    u8 d[16];
    const u64 ACK = 25000, DONE = 200000;
    if (P->trace) { fprintf(stderr, "[cd %u] cmd %02x", P->frames, c); for (int i = 0; i < nparam; i++) fprintf(stderr, " %02x", param[i]); fputc('\n', stderr); }
    switch (c) {
    case 0x01: push1(3, ACK); stat &= ~0x10; break;                               /* GetStat */
    case 0x02: seek_lba = (u32)(unbcd(param[0]) * 4500 + unbcd(param[1]) * 75 + unbcd(param[2])); push1(3, ACK); break;
    case 0x03:                                                                    /* Play (piste CD) */
        if (nparam && param[0]) { int t = unbcd(param[0]); if (t >= 1 && t <= ntracks) seek_lba = track_start[t]; }
        read_lba = menu_resume(seek_lba); reading = 0; playing = 1; play_count = 0; stat = 0x82; sub_begin(); push1(3, ACK); cd_tick(); break;
    case 0x06: case 0x1b:                                                         /* ReadN / ReadS */
        read_lba = seek_lba; reading = 1; playing = 0; stat = 0x22; push1(3, ACK); cd_tick(); break;
    case 0x07: stat = 0x02; push1(3, ACK); push1(2, DONE); break;                /* MotorOn */
    case 0x08: reading = playing = 0; push1(3, ACK); stat = 0x00; push1(2, DONE); break;   /* Stop */
    case 0x09: push1(3, ACK); reading = playing = 0; stat = 0x02; push1(2, reading ? DONE : 9000 + ACK); break;  /* Pause */
    case 0x0a: reading = playing = 0; mode = 0x20; stat = 0x02; push1(3, ACK); push1(2, DONE); break;   /* Init */
    case 0x0b: muted = 1; push1(3, ACK); break;                                  /* Mute */
    case 0x0c: muted = 0; push1(3, ACK); break;                                  /* Demute */
    case 0x0d: filt_file = param[0]; filt_chan = param[1]; push1(3, ACK); break;
    case 0x0e: mode = param[0]; push1(3, ACK); break;
    case 0x0f: d[0] = stat; d[1] = mode; d[2] = 0; d[3] = filt_file; d[4] = filt_chan; push(3, d, 5, ACK); break;
    case 0x10: memcpy(d, last_hdr, 8); push(3, d, 8, ACK); break;                /* GetlocL */
    case 0x11: {                                                                  /* GetlocP : position de la tête (lecture ou musique en cours) */
        u32 l = (reading || playing) ? read_lba : seek_lba; int t = 1;
        for (int i = 1; i <= ntracks; i++) if (track_start[i] && l >= track_start[i]) t = i;
        u32 rel = l - track_start[t];
        d[0] = bcd(t); d[1] = 1; lba_to_msf(rel, d + 2, d + 3, d + 4); lba_to_msf(l, d + 5, d + 6, d + 7);
        push(3, d, 8, ACK); break;
    }
    case 0x12: push1(3, ACK); push1(2, DONE); break;                             /* SetSession */
    case 0x13: d[0] = stat; d[1] = 1; d[2] = bcd(ntracks); push(3, d, 3, ACK); break;
    case 0x14: {                                                                  /* GetTD */
        int t = nparam ? unbcd(param[0]) : 0; u32 l = (t == 0 || t > ntracks) ? disc_end : track_start[t];
        d[0] = stat; d[1] = bcd(l / 4500); d[2] = bcd((l / 75) % 60); push(3, d, 3, ACK); break;
    }
    case 0x15: case 0x16: reading = playing = 0; stat = 0x42; push1(3, ACK); stat = 0x02; push1(2, DONE); break;   /* SeekL / SeekP */
    case 0x19:                                                                    /* Test */
        if (nparam && param[0] == 0x20) { d[0] = 0x94; d[1] = 0x09; d[2] = 0x19; d[3] = 0xc0; push(3, d, 4, ACK); }
        else { push1(3, ACK); }
        break;
    case 0x1a:                                                                    /* GetID : disque sous licence (région du disque) */
        push1(3, ACK);
        d[0] = 0x02; d[1] = 0x00; d[2] = 0x20; d[3] = 0x00; d[4] = 'S'; d[5] = 'C'; d[6] = 'E'; d[7] = (u8)cd_licence;
        push(2, d, 8, DONE); break;
    case 0x1e: push1(3, ACK); push1(2, DONE * 2); break;                         /* ReadTOC */
    default: d[0] = stat | 1; d[1] = 0x40; push(5, d, 2, ACK); break;
    }
    nparam = 0;
}

u8 cd_read(int reg) {
    switch (reg) {
    case 0: return (u8)(idxreg | (nparam == 0 ? 0x08 : 0) | (nparam < 16 ? 0x10 : 0) | (rpos < nresp ? 0x20 : 0) | (dpos < ndata ? 0x40 : 0));
    case 1: { u8 v = rpos < nresp ? resp[rpos++] : 0; return v; }
    case 2: return dpos < ndata ? data[dpos++] : 0;
    case 3: return (idxreg & 1) ? (u8)(iflag | 0xe0) : (u8)(ien | 0xe0);
    }
    return 0;
}

void cd_write(int reg, u8 v) {
    if (P->trace > 1) fprintf(stderr, "[cdw %u] r%d.%d <- %02x  pc=%08x\n", P->frames, reg, idxreg, v, P->cpu.cur_pc);
    if (reg == 0) { idxreg = v & 3; return; }
    switch (reg * 4 + idxreg) {
    case 1 * 4 + 0: command(v); break;
    case 2 * 4 + 0: if (nparam < 16) param[nparam++] = v; break;
    case 2 * 4 + 2: pend_ll = v; break;                                         /* gauche CD -> gauche SPU */
    case 3 * 4 + 2: pend_lr = v; break;                                         /* gauche CD -> droite SPU */
    case 1 * 4 + 3: pend_rr = v; break;                                         /* droite CD -> droite SPU */
    case 2 * 4 + 3: pend_rl = v; break;                                         /* droite CD -> gauche SPU */
    case 3 * 4 + 3: if (v & 0x20) { vol_ll = pend_ll; vol_lr = pend_lr; vol_rr = pend_rr; vol_rl = pend_rl; } break;
    case 2 * 4 + 1: ien = v & 0x1f; if (P->trace) fprintf(stderr, "[cd] ien=%02x\n", ien); break;
    case 3 * 4 + 0:                                                              /* demande de données */
        if (v & 0x80) {
            if (sector_ready && dpos >= ndata) {
                if (mode & 0x20) { memcpy(data, sector + 12, 2340); ndata = 2340; }
                else { memcpy(data, sector + 24, 2048); ndata = 2048; }
                dpos = 0;
            }
        } else { ndata = dpos = 0; }
        break;
    case 3 * 4 + 1:
        iflag &= ~(v & 0x1f);
        if (v & 0x40) nparam = 0;
        if (!(iflag & 7)) { u64 t = P->cpu.cycles + 1000; if (nq || reading) sched_add(EV_CD, t); }
        break;
    default: break;
    }
}

void cd_dma(u32 madr, u32 bcr) {
    u32 n = (bcr & 0xffff) * ((bcr >> 16) ? (bcr >> 16) : 1);
    for (u32 k = 0; k < n; k++) {
        u32 w = 0;
        for (int b = 0; b < 4; b++) { u8 x = dpos < ndata ? data[dpos++] : 0; w |= (u32)x << (b * 8); }
        dma_w32(madr + k * 4, w);
    }
}

/* ------------------------------------------------------------------ ISO 9660 (pour le démarrage rapide) */
static int img_user(Img *d, u32 lba, u8 *out) { u8 s[2352]; if (!img_read_raw(d, lba + 150, s)) return 0; memcpy(out, s + 24, 2048); return 1; }
int cd_other_read_user(u32 lba, u8 *out) { return D1.kind != IMG_NONE && img_user(&D1, lba, out); }   /* autre disque (regions.c) */
static int img_iso_find(Img *d, const char *name, u32 *lba, u32 *size) {
    u8 pvd[2048]; if (!img_user(d, 16, pvd)) return 0;
    u32 dl = pvd[156 + 2] | (pvd[156 + 3] << 8) | (pvd[156 + 4] << 16) | ((u32)pvd[156 + 5] << 24);
    u32 ds = pvd[156 + 10] | (pvd[156 + 11] << 8) | (pvd[156 + 12] << 16) | ((u32)pvd[156 + 13] << 24);
    size_t nl = strlen(name);
    for (u32 s = 0; s < (ds + 2047) / 2048; s++) {
        u8 b[2048]; if (!img_user(d, dl + s, b)) return 0;
        for (u32 o = 0; o < 2048 && b[o]; o += b[o]) {
            u8 len = b[o + 32]; const char *n = (const char *)b + o + 33;
            if (len >= nl && !strncmp(n, name, nl) && (len == nl || n[nl] == ';')) {
                *lba = b[o + 2] | (b[o + 3] << 8) | (b[o + 4] << 16) | ((u32)b[o + 5] << 24);
                *size = b[o + 10] | (b[o + 11] << 8) | (b[o + 12] << 16) | ((u32)b[o + 13] << 24);
                return 1;
            }
        }
    }
    return 0;
}

/* sauvegarde rapide : contrôleur, secteur en cours, file des réponses, audio (XA et pistes) ; pas le disque */
void cd_state(StIo io) {
    io(&idxreg, sizeof idxreg); io(&ien, sizeof ien); io(&iflag, sizeof iflag);
    io(param, sizeof param); io(&nparam, sizeof nparam); io(resp, sizeof resp); io(&nresp, sizeof nresp); io(&rpos, sizeof rpos);
    io(&stat, sizeof stat); io(&mode, sizeof mode); io(&filt_file, sizeof filt_file); io(&filt_chan, sizeof filt_chan);
    io(&seek_lba, sizeof seek_lba); io(&read_lba, sizeof read_lba); io(&reading, sizeof reading); io(&playing, sizeof playing);
    io(sector, sizeof sector); io(&sector_ready, sizeof sector_ready); io(data, sizeof data); io(&ndata, sizeof ndata);
    io(&dpos, sizeof dpos); io(last_hdr, sizeof last_hdr); io(q, sizeof q); io(&nq, sizeof nq);
    io(&muted, sizeof muted); io(&vol_ll, 1); io(&vol_lr, 1); io(&vol_rr, 1); io(&vol_rl, 1);
    io(&pend_ll, 1); io(&pend_lr, 1); io(&pend_rr, 1); io(&pend_rl, 1);
    io(xa_old, sizeof xa_old); io(xa_older, sizeof xa_older); io(rs_prev, sizeof rs_prev); io(&rs_frac, sizeof rs_frac);
    io(&play_count, sizeof play_count); io(&next_read, sizeof next_read);
    if (nq < 0 || nq > 8) nq = 0;
}

int iso_find(const char *name, u32 *lba, u32 *size) { return img_iso_find(&D0, name, lba, size); }

/* nom de l'exe de démarrage d'une image (ligne BOOT de SYSTEM.CNF, ex. « SCUS_943.58 ») ; path = 0 : disque du jeu */
int cd_image_boot(const char *path, char *exe, int n) {
    static Img tmp; Img *d = &D0; int ok = 0;
    if (path) { memset(&tmp, 0, sizeof tmp); if (!img_open(&tmp, path)) { img_close(&tmp); return 0; } d = &tmp; }
    u32 l, sz; u8 b[2048];
    exe[0] = 0;
    if (img_iso_find(d, "SYSTEM.CNF", &l, &sz) && img_user(d, l, b)) {
        b[2047] = 0;
        char *p = strstr((char *)b, "cdrom:");
        if (p) {
            p += 6; while (*p == '\\' || *p == '/') p++;
            int k = 0; while (p[k] && p[k] != ';' && p[k] != '\r' && p[k] != '\n' && k < n - 1) { exe[k] = p[k]; k++; }
            exe[k] = 0; ok = k > 0;
        }
    }
    if (d == &tmp) img_close(&tmp);
    return ok;
}
