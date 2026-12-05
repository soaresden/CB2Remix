/* Lecteur CD : contrôleur (commandes, réponses, interruptions), lecture des secteurs depuis l'image du joueur
 * (.cue + un .bin, secteurs bruts de 2352 octets). Pas encore de son CD (pistes audio, XA). */
#include "psx.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "chd.h"

static FILE *bin;
static Chd *chd;
static u32 chd_disc_first[100], chd_first[100], chd_frames[100];   /* LBA absolu / trame CHD du début stocké de chaque piste */
static int ntracks;
static u32 track_start[100];      /* LBA absolu (00:02:00 = 150) du début (INDEX 01) de chaque piste */
static u32 disc_end;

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

int cd_read_raw(u32 lba, u8 *out) {
    if (chd) {
        for (int t = 1; t <= ntracks; t++)
            if (lba >= chd_disc_first[t] && lba < chd_disc_first[t] + chd_frames[t]) return chd_read_frame(chd, chd_first[t] + (lba - chd_disc_first[t]), out);
        memset(out, 0, 2352); return 0;
    }
    if (!bin || lba < 150) { memset(out, 0, 2352); return 0; }
    if (_fseeki64(bin, (long long)(lba - 150) * 2352, SEEK_SET)) return 0;
    return fread(out, 1, 2352, bin) == 2352;
}
int cd_read_sector_user(u32 lba, u8 *out) {      /* lba : numéro ISO (0 = 00:02:00) */
    u8 s[2352]; if (!cd_read_raw(lba + 150, s)) return 0;
    memcpy(out, s + 24, 2048); return 1;
}

static int open_chd(const char *path) {
    ChdTrack tr[99]; int n = 0;
    chd = chd_open(path, tr, &n); if (!chd || !n) return 0;
    u32 disc = 150, frame = 0;
    for (int i = 0; i < n; i++) {
        int t = tr[i].number; if (t < 1 || t > 99) continue;
        if (!tr[i].pregap_stored) disc += tr[i].pregap;
        chd_disc_first[t] = disc; chd_first[t] = frame; chd_frames[t] = tr[i].frames;
        track_start[t] = disc + (tr[i].pregap_stored ? tr[i].pregap : 0);
        disc += tr[i].frames; frame += (tr[i].frames + 3) & ~3u;
        if (t > ntracks) ntracks = t;
    }
    disc_end = disc;
    return 1;
}

int cd_open(const char *cue) {
    { FILE *m = fopen(cue, "rb"); char mg[8] = { 0 }; if (m) { if (fread(mg, 1, 8, m) != 8) mg[0] = 0; fclose(m); }
      if (!memcmp(mg, "MComprHD", 8)) return open_chd(cue); }
    FILE *f = fopen(cue, "r"); if (!f) return 0;
    char line[512], dir[512], binname[512] = "";
    strncpy(dir, cue, sizeof dir - 1); dir[sizeof dir - 1] = 0;
    char *sl = strrchr(dir, '/'), *bs = strrchr(dir, '\\'); if (bs > sl) sl = bs; if (sl) sl[1] = 0; else dir[0] = 0;
    int t = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line; while (*p == ' ' || *p == '\t') p++;
        if (!strncmp(p, "FILE", 4) && !binname[0]) { char *a = strchr(p, '"'), *b = a ? strchr(a + 1, '"') : 0; if (a && b) { *b = 0; snprintf(binname, sizeof binname, "%s%s", dir, a + 1); } }
        else if (!strncmp(p, "TRACK", 5)) t = atoi(p + 5);
        else if (!strncmp(p, "INDEX 01", 8)) { int m, s, fr; if (sscanf(p + 8, "%d:%d:%d", &m, &s, &fr) == 3 && t > 0 && t < 100) { track_start[t] = (m * 60 + s) * 75 + fr + 150; if (t > ntracks) ntracks = t; } }
    }
    fclose(f);
    bin = fopen(binname, "rb"); if (!bin) return 0;
    _fseeki64(bin, 0, SEEK_END); disc_end = (u32)(_ftelli64(bin) / 2352) + 150;
    return 1;
}

void cd_reset(void) {
    idxreg = 0; ien = 0; iflag = 0; nparam = 0; nresp = rpos = 0; stat = 0x02; mode = 0;
    reading = playing = 0; nq = 0; ndata = dpos = 0; sector_ready = 0;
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
static u32 track_end(int t) {
    if (t < ntracks) return chd ? chd_disc_first[t + 1] : track_start[t + 1] - 150;   /* le bin : prégap de 2 s avant chaque piste */
    return disc_end;
}
static int play_count;
static void play_next(void) {
    u8 raw[2352];
    int t = track_of(read_lba);
    if (read_lba >= track_end(t)) {
        if (mode & 2) { playing = 0; stat = 0x02; u8 s = stat; push(4, &s, 1, 0); return; }   /* AutoPause : INT4 fin de piste */
    }
    cd_read_raw(read_lba, raw);
    for (int i = 0; i < 588; i++) {
        s16 l, r;
        if (chd) { l = (s16)(raw[i * 4] << 8 | raw[i * 4 + 1]); r = (s16)(raw[i * 4 + 2] << 8 | raw[i * 4 + 3]); }
        else { l = (s16)(raw[i * 4] | raw[i * 4 + 1] << 8); r = (s16)(raw[i * 4 + 2] | raw[i * 4 + 3] << 8); }
        cd_out(l, r);
    }
    read_lba++;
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
    read_lba++;
    int is_xa = (raw[15] == 2) && (raw[18] & 0x04);
    if (is_xa && (mode & 0x40)) {
        if (!(mode & 0x08) || (raw[16] == filt_file && raw[17] == filt_chan)) xa_decode(raw);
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
        read_lba = seek_lba; reading = 0; playing = 1; play_count = 0; stat = 0x82; push1(3, ACK); cd_tick(); break;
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
    case 0x11: {                                                                  /* GetlocP */
        u32 l = reading ? read_lba : seek_lba; int t = 1;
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
    case 0x1a:                                                                    /* GetID : disque PAL sous licence */
        push1(3, ACK);
        d[0] = 0x02; d[1] = 0x00; d[2] = 0x20; d[3] = 0x00; d[4] = 'S'; d[5] = 'C'; d[6] = 'E'; d[7] = 'E';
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
int iso_find(const char *name, u32 *lba, u32 *size) {
    u8 pvd[2048]; if (!cd_read_sector_user(16, pvd)) return 0;
    u32 dl = pvd[156 + 2] | (pvd[156 + 3] << 8) | (pvd[156 + 4] << 16) | ((u32)pvd[156 + 5] << 24);
    u32 ds = pvd[156 + 10] | (pvd[156 + 11] << 8) | (pvd[156 + 12] << 16) | ((u32)pvd[156 + 13] << 24);
    size_t nl = strlen(name);
    for (u32 s = 0; s < (ds + 2047) / 2048; s++) {
        u8 b[2048]; if (!cd_read_sector_user(dl + s, b)) return 0;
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
