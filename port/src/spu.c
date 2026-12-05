/* SPU : 24 voix ADPCM, enveloppes ADSR, volumes, audio du CD (pistes et XA), sortie 44 100 Hz stéréo.
 * Une voix avance d'un échantillon tous les 768 cycles processeur (spu_tick appelé par hw_tick). */
#include "psx.h"
#include <string.h>

static u16 regs[0x200];
u8 spu_ram[512 * 1024];
static u32 xfer_addr;
static u32 endx;
static u32 n_kon; int spu_no_cd;
/* musique de chargement de l'autre version (regions.c) */
void regions_spu_key_on(int v, const u8 *ram, u32 addr); s32 regions_spu_sample(int v, u32 pitch); extern u32 regions_spu_alt;

typedef struct {
    u32 cur, repeat;          /* adresses en octets */
    u32 counter;              /* position : 12 bits de fraction, échantillon = counter >> 12 */
    s16 dec[28]; s16 old, older;
    s16 last[2];              /* deux derniers échantillons (interpolation) */
    u8 flags;                 /* drapeaux du bloc en cours */
    int phase;                /* 0 éteinte, 1 attaque, 2 déclin, 3 maintien, 4 relâchement */
    s32 env; s32 env_wait;
    int need_block;
} Voice;
static Voice V[24];
enum { OFF, ATTACK, DECAY, SUSTAIN, RELEASE };

/* sortie */
#define OUT_N 16384
static s16 out_buf[OUT_N * 2]; static volatile u32 out_w, out_r;
/* audio du CD (pistes CD-DA et XA rééchantillonné), 44 100 Hz stéréo */
#define CD_N 32768
static s16 cd_buf[CD_N * 2]; static u32 cd_w, cd_r;

void spu_cd_push(s16 l, s16 r) {
    if (cd_w - cd_r >= CD_N) return;
    cd_buf[(cd_w % CD_N) * 2] = l; cd_buf[(cd_w % CD_N) * 2 + 1] = r; cd_w++;
}
u32 spu_cd_fill(void) { return cd_w - cd_r; }

int spu_out_pull(s16 *dst, int n) {
    int k = 0;
    while (k < n && out_r != out_w) { dst[k * 2] = out_buf[(out_r % OUT_N) * 2]; dst[k * 2 + 1] = out_buf[(out_r % OUT_N) * 2 + 1]; out_r++; k++; }
    return k;
}
u32 spu_out_avail(void) { return out_w - out_r; }

void spu_reset(void) {
    memset(regs, 0, sizeof regs); memset(spu_ram, 0, sizeof spu_ram); memset(V, 0, sizeof V);
    xfer_addr = 0; endx = 0; out_w = out_r = 0; cd_w = cd_r = 0;
}

/* ------------------------------------------------------------------ ADPCM */
static const int fpos[5] = { 0, 60, 115, 98, 122 }, fneg[5] = { 0, 0, -52, -55, -60 };

static void check_irq(u32 addr) {
    if ((regs[0x1aa / 2] & 0x40) && ((addr >> 3) & 0xffff) / 2 == regs[0x1a4 / 2] / 2) {
        if (!(regs[0x1ae / 2] & 0x40)) { regs[0x1ae / 2] |= 0x40; irq_raise(IRQ_SPU); }
    }
}

static void decode_block(Voice *v) {
    const u8 *b = spu_ram + (v->cur & 0x7fff0);
    check_irq(v->cur & 0x7fff0);
    int shift = b[0] & 15, filt = (b[0] >> 4) & 7;
    if (shift > 12) shift = 9;
    if (filt > 4) filt = 4;
    v->flags = b[1];
    if (v->flags & 4) v->repeat = v->cur & 0x7fff0;
    for (int i = 0; i < 28; i++) {
        int nib = (b[2 + i / 2] >> ((i & 1) * 4)) & 15;
        s32 s = ((s32)(s16)(nib << 12)) >> shift;
        s += (v->old * fpos[filt] + v->older * fneg[filt] + 32) >> 6;
        if (s > 32767) s = 32767; if (s < -32768) s = -32768;
        v->dec[i] = (s16)s; v->older = v->old; v->old = (s16)s;
    }
}

/* ------------------------------------------------------------------ enveloppe */
static void env_apply(Voice *v, int exp, int dec, int shift, int step) {
    s32 cycles = 1 << (shift > 11 ? shift - 11 : 0);
    s32 st = step << (shift < 11 ? 11 - shift : 0);
    if (exp && !dec && v->env > 0x6000) cycles *= 4;
    if (exp && dec) st = (s32)((s64)st * v->env >> 15);
    if (--v->env_wait > 0) return;
    v->env_wait = cycles;
    v->env += st;
    if (v->env > 0x7fff) v->env = 0x7fff;
    if (v->env < 0) v->env = 0;
}

static void env_step(Voice *v, int i) {
    u16 lo = regs[i * 8 + 4], hi = regs[i * 8 + 5];
    switch (v->phase) {
    case ATTACK:
        env_apply(v, lo >> 15, 0, (lo >> 10) & 31, 7 - ((lo >> 8) & 3));
        if (v->env >= 0x7fff) { v->env = 0x7fff; v->phase = DECAY; v->env_wait = 0; }
        break;
    case DECAY: {
        env_apply(v, 1, 1, (lo >> 4) & 15, -8);
        s32 sl = ((lo & 15) + 1) * 0x800;
        if (v->env <= sl) { v->phase = SUSTAIN; v->env_wait = 0; }
        break;
    }
    case SUSTAIN: {
        int dec = (hi >> 14) & 1, st = (hi >> 6) & 3;
        env_apply(v, hi >> 15, dec, (hi >> 8) & 31, dec ? -8 + st : 7 - st);
        break;
    }
    case RELEASE:
        env_apply(v, (hi >> 5) & 1, 1, hi & 31, -8);
        if (v->env <= 0) { v->env = 0; v->phase = OFF; }
        break;
    }
    regs[i * 8 + 6] = (u16)v->env;
}

static inline s32 vol(u16 r) { return (r & 0x8000) ? 0x7fff : (s32)(s16)(r << 1); }

/* ------------------------------------------------------------------ un échantillon */
void spu_tick(void) {
    s32 L = 0, R = 0;
    u16 cnt = regs[0x1aa / 2];
    for (int i = 0; i < 24; i++) {
        Voice *v = &V[i];
        if (v->phase == OFF && !v->need_block) continue;
        if (v->need_block) { decode_block(v); v->need_block = 0; }
        u32 idx = v->counter >> 12;
        s32 s0 = idx ? v->dec[idx - 1] : v->last[1], s1 = v->dec[idx];
        u32 frac = v->counter & 0xfff;
        s32 smp = s0 + (((s1 - s0) * (s32)frac) >> 12);
        if (regions_spu_alt >> i & 1) smp = regions_spu_sample(i, regs[i * 8 + 2]);   /* son entendu seulement */
        env_step(v, i);
        smp = (smp * v->env) >> 15;
        L += (smp * vol(regs[i * 8 + 0])) >> 15;
        R += (smp * vol(regs[i * 8 + 1])) >> 15;
        u32 pitch = regs[i * 8 + 2]; if (pitch > 0x3fff) pitch = 0x3fff;
        v->counter += pitch;
        while ((v->counter >> 12) >= 28) {
            v->counter -= 28 << 12;
            v->last[1] = v->dec[27];
            if (v->flags & 1) {
                endx |= 1u << i;
                v->cur = v->repeat;
                if (!(v->flags & 2)) { v->phase = OFF; v->env = 0; regs[i * 8 + 6] = 0; }
            } else v->cur = (v->cur + 16) & 0x7fff0;
            decode_block(v);
        }
    }
    /* audio du CD */
    s32 cl = 0, cr = 0;
    if (cd_r != cd_w) { cl = cd_buf[(cd_r % CD_N) * 2]; cr = cd_buf[(cd_r % CD_N) * 2 + 1]; cd_r++; }
    if ((cnt & 1) && !spu_no_cd) { L += (cl * (s16)regs[0x1b0 / 2]) >> 15; R += (cr * (s16)regs[0x1b2 / 2]) >> 15; }
    if (!(cnt & 0x4000)) { L = 0; R = 0; }                        /* sourdine */
    L = (L * vol(regs[0x180 / 2])) >> 15; R = (R * vol(regs[0x182 / 2])) >> 15;
    if (L > 32767) L = 32767; if (L < -32768) L = -32768; if (R > 32767) R = 32767; if (R < -32768) R = -32768;
    if (out_w - out_r < OUT_N) { out_buf[(out_w % OUT_N) * 2] = (s16)L; out_buf[(out_w % OUT_N) * 2 + 1] = (s16)R; out_w++; }
}

/* ------------------------------------------------------------------ registres */

static void key_on(u32 m) {
    if (m) n_kon++;
    for (int i = 0; i < 24; i++) if (m & (1u << i)) {
        Voice *v = &V[i];
        regions_spu_key_on(i, spu_ram, (u32)regs[i * 8 + 3] * 8);   /* musique de chargement de l'autre version */
        v->cur = (u32)regs[i * 8 + 3] * 8; v->counter = 0; v->old = v->older = 0; v->last[0] = v->last[1] = 0;
        v->phase = ATTACK; v->env = 0; v->env_wait = 0; v->need_block = 1;
        endx &= ~(1u << i);
    }
}
static void key_off(u32 m) { for (int i = 0; i < 24; i++) if ((m & (1u << i)) && V[i].phase != OFF) { V[i].phase = RELEASE; V[i].env_wait = 0; } }

u16 spu_read(u32 a) {
    u32 i = (a - 0x1f801c00) >> 1;
    if (i >= 0x200) return 0;
    if (i == 0x19c / 2) return (u16)endx;
    if (i == 0x19e / 2) return (u16)(endx >> 16);
    if (i == 0x1ae / 2) return (u16)((regs[0x1aa / 2] & 0x3f) | (regs[0x1ae / 2] & 0x40));
    if (i == 0x1a8 / 2) return 0;
    if (i < 0x180 / 2 && (i & 7) == 7) return (u16)(V[i >> 3].repeat >> 3);
    return regs[i];
}

void spu_write(u32 a, u16 v) {
    u32 i = (a - 0x1f801c00) >> 1;
    if (i >= 0x200) return;
    regs[i] = v;
    if (i < 0x180 / 2 && (i & 7) == 7) { V[i >> 3].repeat = (u32)v * 8; return; }
    switch (i * 2) {
    case 0x188: key_on(v); break;
    case 0x18a: key_on((u32)v << 16); break;
    case 0x18c: key_off(v); break;
    case 0x18e: key_off((u32)v << 16); break;
    case 0x1a6: xfer_addr = (u32)v * 8; break;
    case 0x1a8: check_irq(xfer_addr); spu_ram[xfer_addr & 0x7ffff] = (u8)v; spu_ram[(xfer_addr + 1) & 0x7ffff] = v >> 8; xfer_addr = (xfer_addr + 2) & 0x7ffff; break;
    case 0x1aa: if (!(v & 0x40)) regs[0x1ae / 2] &= ~0x40; break;     /* acquittement de l'IRQ du SPU */
    }
}

void spu_dma(u32 madr, u32 bcr, u32 chcr) {
    u32 n = (bcr >> 16) * (bcr & 0xffff); if (!n) n = 0x10000;
    for (u32 k = 0; k < n; k++) {
        check_irq(xfer_addr);
        if (chcr & 1) { u32 w = *(u32 *)(P->ram + ((madr + k * 4) & 0x1ffffc)); memcpy(spu_ram + (xfer_addr & 0x7fffc), &w, 4); }
        else { u32 w; memcpy(&w, spu_ram + (xfer_addr & 0x7fffc), 4); dma_w32(madr + k * 4, w); }
        xfer_addr = (xfer_addr + 4) & 0x7ffff;
    }
}

#include <stdio.h>
void spu_debug(void) {
    fprintf(stderr, "[spu] main %04x %04x cd %04x %04x ext %04x %04x cnt %04x rev %04x %04x kon %u\n", regs[0x180 / 2], regs[0x182 / 2],
            regs[0x1b0 / 2], regs[0x1b2 / 2], regs[0x1b4 / 2], regs[0x1b6 / 2], regs[0x1aa / 2], regs[0x184 / 2], regs[0x186 / 2], n_kon);
}

/* sauvegarde rapide : registres, mémoire du SPU, voix, audio du CD en attente ; au chargement, la sortie déjà
 * mixée (pas encore jouée) est abandonnée */
void spu_state(StIo io, int load) {
    io(regs, sizeof regs); io(spu_ram, sizeof spu_ram); io(&xfer_addr, sizeof xfer_addr); io(&endx, sizeof endx);
    io(V, sizeof V); io(cd_buf, sizeof cd_buf); io(&cd_w, sizeof cd_w); io(&cd_r, sizeof cd_r);
    if (load) out_r = out_w;
}
