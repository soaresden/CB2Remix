/* Matériel : registres d'E/S, interruptions, DMA, timers, balayage vidéo, SPU et MDEC (registres). */
#include "psx.h"
#include <string.h>
#include <stdio.h>

u64 sched_at[EV_COUNT];
void sched_add(int id, u64 at) { sched_at[id] = at; }

/* ------------------------------------------------------------------ SPU (registres + mémoire son) */
static u16 spu_regs[0x200];
u8 spu_ram[512 * 1024];
static u32 spu_addr;

void spu_reset(void) { memset(spu_regs, 0, sizeof spu_regs); memset(spu_ram, 0, sizeof spu_ram); spu_addr = 0; }
u16 spu_read(u32 a) {
    u32 i = (a - 0x1f801c00) >> 1;
    if (i == 0x1ae / 2) return (spu_regs[0x1aa / 2] & 0x3f);          /* SPUSTAT */
    if (i == 0x1a8 / 2) return 0;
    if (i < 0x180 / 2 && (i & 7) == 6) return spu_regs[i];            /* ADSR volume courant */
    return spu_regs[i & 0x1ff];
}
void spu_write(u32 a, u16 v) {
    u32 i = (a - 0x1f801c00) >> 1;
    spu_regs[i & 0x1ff] = v;
    if (i == 0x1a6 / 2) spu_addr = (u32)v * 8;
    else if (i == 0x1a8 / 2) { spu_ram[spu_addr & 0x7ffff] = (u8)v; spu_ram[(spu_addr + 1) & 0x7ffff] = v >> 8; spu_addr += 2; }
    else if (i == 0x188 / 2 || i == 0x18a / 2) {                         /* KON : la voix n'est plus finie */
        u32 m = (i == 0x188 / 2) ? v : (u32)v << 16;
        u32 endx = spu_regs[0x19c / 2] | ((u32)spu_regs[0x19e / 2] << 16); endx &= ~m;
        spu_regs[0x19c / 2] = (u16)endx; spu_regs[0x19e / 2] = (u16)(endx >> 16);
    }
}
void spu_dma(u32 madr, u32 bcr, u32 chcr) {
    u32 n = (bcr >> 16) * (bcr & 0xffff); if (!n) n = 0x10000;
    if (chcr & 1) for (u32 k = 0; k < n; k++) { u32 w = *(u32 *)(P->ram + ((madr + k * 4) & 0x1ffffc)); memcpy(spu_ram + (spu_addr & 0x7fffc), &w, 4); spu_addr = (spu_addr + 4) & 0x7ffff; }
    else for (u32 k = 0; k < n; k++) { u32 w; memcpy(&w, spu_ram + (spu_addr & 0x7fffc), 4); *(u32 *)(P->ram + ((madr + k * 4) & 0x1ffffc)) = w; spu_addr = (spu_addr + 4) & 0x7ffff; }
}

/* ------------------------------------------------------------------ MDEC (mdec.c) */
void mdec_reset(void); u32 mdec_read(int reg); void mdec_write(int reg, u32 v);
void mdec_dma_in(u32 madr, u32 bcr); int mdec_dma_out(u32 madr, u32 bcr);

/* ------------------------------------------------------------------ DMA */
static void dma_done(int ch) {
    P->dma_chcr[ch] &= ~0x11000000u;
    u32 d = P->dicr;
    int was = (d >> 31) & 1;
    if (d & (1u << (16 + ch))) d |= 1u << (24 + ch);
    int now = ((d >> 15) & 1) || (((d >> 23) & 1) && ((d >> 16) & (d >> 24) & 0x7f));
    d = (d & 0x7fffffff) | ((u32)now << 31);
    P->dicr = d;
    if (now && !was) irq_raise(IRQ_DMA);
}

void dma_finish(int ch) { dma_done(ch); }

static void dma_run(int ch) {
    u32 madr = P->dma_madr[ch] & 0xfffffc, bcr = P->dma_bcr[ch], chcr = P->dma_chcr[ch];
    switch (ch) {
    case 2: gpu_dma(madr, bcr, chcr); break;
    case 3: cd_dma(madr, bcr); break;
    case 4: spu_dma(madr, bcr, chcr); break;
    case 6: {
        u32 n = bcr & 0xffff; if (!n) n = 0x10000;
        u32 a = madr;
        for (u32 k = 0; k < n; k++) {
            u32 v = (k == n - 1) ? 0xffffff : ((a - 4) & 0x1fffff);
            *(u32 *)(P->ram + (a & 0x1ffffc)) = v; a -= 4;
        }
        break;
    }
    case 0: mdec_dma_in(madr, bcr); break;
    case 1: if (!mdec_dma_out(madr, bcr)) return; break;          /* pixels pas encore prêts : fini plus tard */
    default: break;
    }
    dma_done(ch);
}

/* ------------------------------------------------------------------ timers */
static u32 tmr_rate_num(int n) {          /* horloge du compteur, en 1/256 de cycle processeur */
    u32 src = (P->tmr[n].mode >> 8) & 3;
    if (n == 0 && (src & 1)) return 256 * 11 / 7 / 8 * 2;     /* horloge de points (environ, 320 pixels) */
    if (n == 2 && (src & 2)) return 256 / 8;
    return 256;
}
static void tmr_update(int n) {
    if (n == 1 && (P->tmr[1].mode & 0x100)) return;            /* compté par les lignes */
    u64 now = P->cpu.cycles;
    u64 el = now - P->tmr[n].last;
    u32 rate = tmr_rate_num(n);
    u64 ticks = el * rate / 256;
    if (!ticks) return;
    P->tmr[n].last += ticks * 256 / rate;
    for (; ticks; ) {
        u32 tgt = P->tmr[n].target ? P->tmr[n].target : 0x10000;
        u32 c = P->tmr[n].count;
        u32 lim = (P->tmr[n].mode & 8) ? tgt : 0x10000;
        u64 step = (c < lim) ? lim - c : 0x10000 - c;
        if (step > ticks) { P->tmr[n].count = (u32)(c + ticks); if (P->tmr[n].count == tgt) { P->tmr[n].mode |= 0x800; } break; }
        ticks -= step; c += (u32)step;
        int irq = 0;
        if (c >= tgt) { P->tmr[n].mode |= 0x800; if (P->tmr[n].mode & 0x10) irq = 1; }
        if (c >= 0x10000 || ((P->tmr[n].mode & 8) && c >= tgt)) {
            if (c >= 0xffff) { P->tmr[n].mode |= 0x1000; if (P->tmr[n].mode & 0x20) irq = 1; }
            c = 0;
        }
        P->tmr[n].count = c & 0xffff;
        if (irq) { irq_raise(IRQ_TMR0 + n); P->tmr[n].mode &= ~0x400u; }
    }
}
static void tmr1_hblank(void) {
    if (!(P->tmr[1].mode & 0x100)) return;
    u32 c = P->tmr[1].count + 1, tgt = P->tmr[1].target ? P->tmr[1].target : 0x10000;
    int irq = 0;
    if (c == tgt) { P->tmr[1].mode |= 0x800; if (P->tmr[1].mode & 0x10) irq = 1; if (P->tmr[1].mode & 8) c = 0; }
    if (c >= 0x10000) { c = 0; P->tmr[1].mode |= 0x1000; if (P->tmr[1].mode & 0x20) irq = 1; }
    P->tmr[1].count = c;
    if (irq) irq_raise(IRQ_TMR1);
}

/* ------------------------------------------------------------------ balayage : lignes, VBlank, images */
void hw_tick(void) {
    u64 now = P->cpu.cycles;
    while (now >= P->next_line) {
        P->next_line += LINE_CYCLES;
        P->line++;
        tmr1_hblank();
        if (P->line == 288) { irq_raise(IRQ_VBLANK); gpu_vblank(); P->frame_done = 1; P->frames++; }
        if (P->line >= LINES_PER_FRAME) P->line = 0;
    }
    for (int i = 0; i < EV_COUNT; i++)
        if (sched_at[i] && now >= sched_at[i]) { sched_at[i] = 0; if (i == EV_CD) cd_tick(); else if (i == EV_SIO) sio_tick(); }
    if (P->tmr[0].mode & 0x30) tmr_update(0);
    if (P->tmr[2].mode & 0x30) tmr_update(2);
    if ((P->tmr[1].mode & 0x30) && !(P->tmr[1].mode & 0x100)) tmr_update(1);
}

void hw_reset(void) {
    P->i_stat = P->i_mask = 0;
    memset(P->dma_madr, 0, sizeof P->dma_madr); memset(P->dma_bcr, 0, sizeof P->dma_bcr); memset(P->dma_chcr, 0, sizeof P->dma_chcr);
    P->dpcr = 0x07654321; P->dicr = 0;
    memset(P->tmr, 0, sizeof P->tmr);
    P->line = 0; P->next_line = LINE_CYCLES; P->frame_done = 0;
    memset(sched_at, 0, sizeof sched_at);
    spu_reset(); mdec_reset(); gpu_reset(); cd_reset(); sio_reset();
}

/* ------------------------------------------------------------------ registres */
static u32 io_read32(u32 a) {
    if (a >= 0x1f801000 && a < 0x1f801024) return P->mem_ctrl[(a - 0x1f801000) >> 2];
    if (a == 0x1f801060) return P->ram_size;
    if (a >= 0x1f801040 && a < 0x1f801050) return sio_read(a, 4);
    if (a >= 0x1f801050 && a < 0x1f801060) return (a == 0x1f801054) ? 5 : 0;
    if (a == 0x1f801070) return P->i_stat;
    if (a == 0x1f801074) return P->i_mask;
    if (a >= 0x1f801080 && a < 0x1f8010f0) {
        int ch = (a - 0x1f801080) >> 4;
        switch (a & 0xf) { case 0: return P->dma_madr[ch]; case 4: return P->dma_bcr[ch]; case 8: return P->dma_chcr[ch]; }
        return 0;
    }
    if (a == 0x1f8010f0) return P->dpcr;
    if (a == 0x1f8010f4) return P->dicr;
    if (a >= 0x1f801100 && a < 0x1f801130) {
        int n = (a - 0x1f801100) >> 4;
        switch (a & 0xf) {
        case 0: tmr_update(n); return P->tmr[n].count;
        case 4: { tmr_update(n); u32 m = P->tmr[n].mode; P->tmr[n].mode &= ~0x1800u; return m; }
        case 8: return P->tmr[n].target;
        }
        return 0;
    }
    if (a == 0x1f801810) return gpu_read();
    if (a == 0x1f801814) return gpu_stat();
    if (a == 0x1f801820) return mdec_read(0);
    if (a == 0x1f801824) return mdec_read(1);
    if (a >= 0x1f801c00 && a < 0x1f802000) return spu_read(a) | ((u32)spu_read(a + 2) << 16);
    return 0;
}

u32 io_read(u32 a, int size) {
    if (a >= 0x1f801800 && a < 0x1f801804) return cd_read(a & 3);
    if (a >= 0x1f801c00 && a < 0x1f802000 && size == 2) return spu_read(a);
    if (a >= 0x1f801040 && a < 0x1f801050) return sio_read(a, size);
    u32 v = io_read32(a & ~3u);
    return v >> ((a & 3) * 8);
}

void io_write(u32 a, u32 v, int size) {
    if (a >= 0x1f801800 && a < 0x1f801804) { cd_write(a & 3, (u8)v); return; }
    if (a >= 0x1f801c00 && a < 0x1f802000) {
        if (size == 4) { spu_write(a, (u16)v); spu_write(a + 2, (u16)(v >> 16)); } else spu_write(a & ~1u, (u16)v);
        return;
    }
    if (a >= 0x1f801040 && a < 0x1f801050) { sio_write(a, v, size); return; }
    if (size < 4) { u32 sh = (a & 3) * 8; a &= ~3u; v <<= sh; }
    if (a >= 0x1f801000 && a < 0x1f801024) { P->mem_ctrl[(a - 0x1f801000) >> 2] = v; return; }
    if (a == 0x1f801060) { P->ram_size = v; return; }
    if (a == 0x1f801070) { P->i_stat &= v; return; }
    if (a == 0x1f801074) { P->i_mask = v & 0x7ff; return; }
    if (a >= 0x1f801080 && a < 0x1f8010f0) {
        int ch = (a - 0x1f801080) >> 4;
        switch (a & 0xf) {
        case 0: P->dma_madr[ch] = v & 0xffffff; break;
        case 4: P->dma_bcr[ch] = v; break;
        case 8:
            P->dma_chcr[ch] = v;
            if (ch == 6) P->dma_chcr[6] = (v & 0x51000000) | 2;
            if (v & 0x01000000) {
                int sync = (v >> 9) & 3;
                if (sync != 0 || (v & 0x10000000) || ch == 6) dma_run(ch);
            }
            break;
        }
        return;
    }
    if (a == 0x1f8010f0) { P->dpcr = v; return; }
    if (a == 0x1f8010f4) {
        u32 d = P->dicr;
        d = (d & 0xff000000u) | (v & 0x00ff803fu);
        d &= ~(v & 0x7f000000u);                                  /* acquitte les drapeaux écrits à 1 */
        int now = ((d >> 15) & 1) || (((d >> 23) & 1) && ((d >> 16) & (d >> 24) & 0x7f));
        P->dicr = (d & 0x7fffffff) | ((u32)now << 31);
        return;
    }
    if (a >= 0x1f801100 && a < 0x1f801130) {
        int n = (a - 0x1f801100) >> 4;
        switch (a & 0xf) {
        case 0: tmr_update(n); P->tmr[n].count = v & 0xffff; break;
        case 4: tmr_update(n); P->tmr[n].mode = (v & 0x3ff) | 0x400; P->tmr[n].count = 0; P->tmr[n].last = P->cpu.cycles; break;
        case 8: tmr_update(n); P->tmr[n].target = v & 0xffff; break;
        }
        return;
    }
    if (a == 0x1f801810) { gpu_gp0(v); return; }
    if (a == 0x1f801814) { gpu_gp1(v); return; }
    if (a == 0x1f801820) { mdec_write(0, v); return; }
    if (a == 0x1f801824) { mdec_write(1, v); return; }
}
