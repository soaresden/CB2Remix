/* Processeur R3000A : bus mémoire et interpréteur (filet de sécurité du code recompilé). */
#include "psx.h"
#include <string.h>
#include <stdio.h>

Psx *P;
int cpu_cyc = 2;                  /* cycles comptés par instruction (1 = processeur deux fois plus rapide) */
u32 n_irq;

/* ------------------------------------------------------------------ bus */
static inline u32 phys(u32 a) {
    static const u32 mask[8] = { 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff, 0x7fffffff, 0x1fffffff, 0xffffffff, 0xffffffff };
    return a & mask[a >> 29];
}
#define ISOLATED (P->cpu.cop0[C0_SR] & 0x10000)

u32 mem_read32(u32 a) {
    u32 p = phys(a);
    if (p < 0x00800000) return *(u32 *)(P->ram + (p & (RAM_SIZE - 1)));
    if (p >= 0x1fc00000 && p < 0x1fc80000) return *(u32 *)(P->bios + (p & (BIOS_SIZE - 1)));
    if ((p & 0xfffffc00) == 0x1f800000) return *(u32 *)(P->scratch + (p & 0x3ff));
    if (p >= 0x1f801000 && p < 0x1f803000) return rc_io_read(p, 4);
    if (a == 0xfffe0130) return P->cache_ctrl;
    if (p >= 0x1f000000 && p < 0x1f800000) return 0xffffffff;
    return 0;
}
u16 mem_read16(u32 a) {
    u32 p = phys(a);
    if (p < 0x00800000) return *(u16 *)(P->ram + (p & (RAM_SIZE - 1)));
    if (p >= 0x1fc00000 && p < 0x1fc80000) return *(u16 *)(P->bios + (p & (BIOS_SIZE - 1)));
    if ((p & 0xfffffc00) == 0x1f800000) return *(u16 *)(P->scratch + (p & 0x3ff));
    if (p >= 0x1f801000 && p < 0x1f803000) return (u16)rc_io_read(p, 2);
    if (p >= 0x1f000000 && p < 0x1f800000) return 0xffff;
    return 0;
}
u8 mem_read8(u32 a) {
    u32 p = phys(a);
    if (p < 0x00800000) return P->ram[p & (RAM_SIZE - 1)];
    if (p >= 0x1fc00000 && p < 0x1fc80000) return P->bios[p & (BIOS_SIZE - 1)];
    if ((p & 0xfffffc00) == 0x1f800000) return P->scratch[p & 0x3ff];
    if (p >= 0x1f801000 && p < 0x1f803000) return (u8)rc_io_read(p, 1);
    if (p >= 0x1f000000 && p < 0x1f800000) return 0xff;
    return 0;
}
void mem_write32(u32 a, u32 v) {
    if (ISOLATED) return;
    u32 p = phys(a);
    if (p < 0x00800000) { *(u32 *)(P->ram + (p & (RAM_SIZE - 1))) = v; return; }
    if ((p & 0xfffffc00) == 0x1f800000) { *(u32 *)(P->scratch + (p & 0x3ff)) = v; return; }
    if (p >= 0x1f801000 && p < 0x1f803000) { rc_io_write(p, v, 4); return; }
    if (a == 0xfffe0130) { P->cache_ctrl = v; return; }
}
void mem_write16(u32 a, u16 v) {
    if (ISOLATED) return;
    u32 p = phys(a);
    if (p < 0x00800000) { *(u16 *)(P->ram + (p & (RAM_SIZE - 1))) = v; return; }
    if ((p & 0xfffffc00) == 0x1f800000) { *(u16 *)(P->scratch + (p & 0x3ff)) = v; return; }
    if (p >= 0x1f801000 && p < 0x1f803000) { rc_io_write(p, v, 2); return; }
}
void mem_write8(u32 a, u8 v) {
    if (ISOLATED) return;
    u32 p = phys(a);
    if (p < 0x00800000) { P->ram[p & (RAM_SIZE - 1)] = v; return; }
    if ((p & 0xfffffc00) == 0x1f800000) { P->scratch[p & 0x3ff] = v; return; }
    if (p >= 0x1f801000 && p < 0x1f803000) { rc_io_write(p, v, 1); return; }
}

/* ------------------------------------------------------------------ interruptions et exceptions */
void irq_raise(int n) { P->i_stat |= 1u << n; }

int cpu_irq_pending(void) {
    Cpu *c = &P->cpu;
    if (P->i_stat & P->i_mask) c->cop0[C0_CAUSE] |= 0x400; else c->cop0[C0_CAUSE] &= ~0x400u;
    return (c->cop0[C0_SR] & 1) && (c->cop0[C0_SR] & c->cop0[C0_CAUSE] & 0xff00);
}

/* exception : EPC = instruction en cours (ou le saut si elle est dans un délai de branchement) */
int cpu_exc_taken;                /* une exception a eu lieu (fin de bloc) */
void cpu_exception(int code, int bd) {
    Cpu *c = &P->cpu;
    cpu_exc_taken = 1;
    u32 sr = c->cop0[C0_SR];
    c->cop0[C0_SR] = (sr & ~0x3fu) | ((sr << 2) & 0x3f);
    c->cop0[C0_CAUSE] = (c->cop0[C0_CAUSE] & ~0x8000007cu) | (code << 2);
    if (bd) { c->cop0[C0_EPC] = c->cur_pc - 4; c->cop0[C0_CAUSE] |= 0x80000000u; }
    else c->cop0[C0_EPC] = c->cur_pc;
    c->pc = (sr & 0x400000) ? 0xbfc00180 : 0x80000080;
    c->next_pc = c->pc + 4;
}

void cpu_reset(void) {
    memset(&P->cpu, 0, sizeof P->cpu);
    P->cpu.pc = 0xbfc00000; P->cpu.next_pc = P->cpu.pc + 4;
    P->cpu.cop0[C0_PRID] = 2;
    P->cpu.cop0[C0_SR] = 0x00400000;
}

/* ------------------------------------------------------------------ interpréteur */
#define RS ((op >> 21) & 31)
#define RT ((op >> 16) & 31)
#define RD ((op >> 11) & 31)
#define SA ((op >> 6) & 31)
#define IMM ((u32)(s32)(s16)op)
#define IMMU (op & 0xffff)

static u32 dly_reg, dly_val;           /* chargement à appliquer après l'instruction suivante */

static inline void set_reg(u32 r, u32 v) {
    if (r) P->cpu.r[r] = v;
    if (dly_reg == r) dly_reg = 0;      /* l'écriture directe gagne sur le chargement retardé en vol */
}
static inline void load_delay(u32 r, u32 v) {
    if (!r) return;
    Cpu *c = &P->cpu;
    if (c->load_reg && c->load_reg != r) c->r[c->load_reg] = c->load_val;
    dly_reg = r; dly_val = v;
    c->load_reg = 0;
}

static void branch(u32 target) { Cpu *c = &P->cpu; c->next_pc = target; c->branch_taken = 1; }

static void step(int check_irq) {
    Cpu *c = &P->cpu;
    c->cur_pc = c->pc;
    int was_delay = c->in_delay;
    c->in_delay = c->branch_taken; c->branch_taken = 0;
    if (check_irq && cpu_irq_pending()) {
        /* la GTE : si l'instruction interrompue est une commande COP2, le vrai processeur l'exécute d'abord */
        u32 nop = mem_read32(c->pc);
        if ((nop >> 25) == 0x25) gte_command(nop);
        if (c->load_reg) { c->r[c->load_reg] = c->load_val; c->load_reg = 0; }
        cpu_exception(EXC_INT, c->in_delay); n_irq++;
        c->in_delay = 0;
        return;
    }
    (void)was_delay;
    if (c->pc & 3) { c->cop0[C0_BADV] = c->pc; cpu_exception(EXC_ADEL, c->in_delay); return; }
    u32 op = mem_read32(c->pc);
    c->pc = c->next_pc; c->next_pc += 4;
    c->cycles += cpu_cyc;
    dly_reg = 0;
    u32 *r = c->r;
    u32 s = r[RS], t = r[RT];
    /* le chargement retardé de l'instruction précédente devient visible après la lecture des opérandes */
    if (c->load_reg) { r[c->load_reg] = c->load_val; c->load_reg = 0; }

    switch (op >> 26) {
    case 0x00:
        switch (op & 63) {
        case 0x00: set_reg(RD, t << SA); break;
        case 0x02: set_reg(RD, t >> SA); break;
        case 0x03: set_reg(RD, (u32)((s32)t >> SA)); break;
        case 0x04: set_reg(RD, t << (s & 31)); break;
        case 0x06: set_reg(RD, t >> (s & 31)); break;
        case 0x07: set_reg(RD, (u32)((s32)t >> (s & 31))); break;
        case 0x08: branch(s); break;
        case 0x09: set_reg(RD, c->next_pc); branch(s); break;
        case 0x0c: cpu_exception(EXC_SYS, c->in_delay); break;
        case 0x0d: cpu_exception(EXC_BP, c->in_delay); break;
        case 0x10: set_reg(RD, c->hi); break;
        case 0x11: c->hi = s; break;
        case 0x12: set_reg(RD, c->lo); break;
        case 0x13: c->lo = s; break;
        case 0x18: { s64 m = (s64)(s32)s * (s32)t; c->lo = (u32)m; c->hi = (u32)(m >> 32); break; }
        case 0x19: { u64 m = (u64)s * t; c->lo = (u32)m; c->hi = (u32)(m >> 32); break; }
        case 0x1a:
            if (t == 0) { c->hi = s; c->lo = ((s32)s < 0) ? 1 : 0xffffffff; }
            else if (s == 0x80000000 && t == 0xffffffff) { c->hi = 0; c->lo = 0x80000000; }
            else { c->lo = (u32)((s32)s / (s32)t); c->hi = (u32)((s32)s % (s32)t); }
            break;
        case 0x1b:
            if (t == 0) { c->hi = s; c->lo = 0xffffffff; } else { c->lo = s / t; c->hi = s % t; }
            break;
        case 0x20: { u32 v = s + t; if (~(s ^ t) & (s ^ v) & 0x80000000) cpu_exception(EXC_OV, c->in_delay); else set_reg(RD, v); break; }
        case 0x21: set_reg(RD, s + t); break;
        case 0x22: { u32 v = s - t; if ((s ^ t) & (s ^ v) & 0x80000000) cpu_exception(EXC_OV, c->in_delay); else set_reg(RD, v); break; }
        case 0x23: set_reg(RD, s - t); break;
        case 0x24: set_reg(RD, s & t); break;
        case 0x25: set_reg(RD, s | t); break;
        case 0x26: set_reg(RD, s ^ t); break;
        case 0x27: set_reg(RD, ~(s | t)); break;
        case 0x2a: set_reg(RD, (s32)s < (s32)t); break;
        case 0x2b: set_reg(RD, s < t); break;
        default: cpu_exception(EXC_RI, c->in_delay); break;
        }
        break;
    case 0x01: {
        int link = (RT & 0x1e) == 0x10, ge = RT & 1;
        int take = ge ? (s32)s >= 0 : (s32)s < 0;
        if (link) set_reg(31, c->next_pc);
        if (take) branch(c->pc + (IMM << 2));
        break;
    }
    case 0x02: branch((c->pc & 0xf0000000) | ((op & 0x3ffffff) << 2)); break;
    case 0x03: set_reg(31, c->next_pc); branch((c->pc & 0xf0000000) | ((op & 0x3ffffff) << 2)); break;
    case 0x04: if (s == t) branch(c->pc + (IMM << 2)); break;
    case 0x05: if (s != t) branch(c->pc + (IMM << 2)); break;
    case 0x06: if ((s32)s <= 0) branch(c->pc + (IMM << 2)); break;
    case 0x07: if ((s32)s > 0) branch(c->pc + (IMM << 2)); break;
    case 0x08: { u32 v = s + IMM; if (~(s ^ IMM) & (s ^ v) & 0x80000000) cpu_exception(EXC_OV, c->in_delay); else set_reg(RT, v); break; }
    case 0x09: set_reg(RT, s + IMM); break;
    case 0x0a: set_reg(RT, (s32)s < (s32)IMM); break;
    case 0x0b: set_reg(RT, s < IMM); break;
    case 0x0c: set_reg(RT, s & IMMU); break;
    case 0x0d: set_reg(RT, s | IMMU); break;
    case 0x0e: set_reg(RT, s ^ IMMU); break;
    case 0x0f: set_reg(RT, IMMU << 16); break;
    case 0x10: /* COP0 */
        switch (RS) {
        case 0x00: load_delay(RT, c->cop0[RD]); break;
        case 0x04: c->cop0[RD] = t; if (RD == C0_CAUSE) c->cop0[C0_CAUSE] = (c->cop0[C0_CAUSE] & ~0x300u) | (t & 0x300); break;
        case 0x10: if ((op & 63) == 0x10) { u32 sr = c->cop0[C0_SR]; c->cop0[C0_SR] = (sr & ~0xfu) | ((sr >> 2) & 0xf); } break;
        }
        break;
    case 0x12: /* COP2 (GTE) */
        if (op & (1 << 25)) { gte_command(op); break; }
        switch (RS) {
        case 0x00: load_delay(RT, gte_read_data(RD)); break;
        case 0x02: load_delay(RT, gte_read_ctrl(RD)); break;
        case 0x04: gte_write_data(RD, t); break;
        case 0x06: gte_write_ctrl(RD, t); break;
        }
        break;
    case 0x20: load_delay(RT, (u32)(s32)(s8)mem_read8(s + IMM)); break;
    case 0x21: { u32 a = s + IMM; if (a & 1) { c->cop0[C0_BADV] = a; cpu_exception(EXC_ADEL, c->in_delay); break; } load_delay(RT, (u32)(s32)(s16)mem_read16(a)); break; }
    case 0x22: { /* lwl */
        u32 a = s + IMM, w = mem_read32(a & ~3u);
        u32 cur = (c->load_reg == RT) ? c->load_val : (dly_reg == RT ? dly_val : r[RT]);
        u32 v;
        switch (a & 3) { case 0: v = (cur & 0x00ffffff) | (w << 24); break; case 1: v = (cur & 0x0000ffff) | (w << 16); break;
                         case 2: v = (cur & 0x000000ff) | (w << 8); break; default: v = w; }
        load_delay(RT, v); break;
    }
    case 0x23: { u32 a = s + IMM; if (a & 3) { c->cop0[C0_BADV] = a; cpu_exception(EXC_ADEL, c->in_delay); break; } load_delay(RT, mem_read32(a)); break; }
    case 0x24: load_delay(RT, mem_read8(s + IMM)); break;
    case 0x25: { u32 a = s + IMM; if (a & 1) { c->cop0[C0_BADV] = a; cpu_exception(EXC_ADEL, c->in_delay); break; } load_delay(RT, mem_read16(a)); break; }
    case 0x26: { /* lwr */
        u32 a = s + IMM, w = mem_read32(a & ~3u);
        u32 cur = (c->load_reg == RT) ? c->load_val : (dly_reg == RT ? dly_val : r[RT]);
        u32 v;
        switch (a & 3) { case 0: v = w; break; case 1: v = (cur & 0xff000000) | (w >> 8); break;
                         case 2: v = (cur & 0xffff0000) | (w >> 16); break; default: v = (cur & 0xffffff00) | (w >> 24); }
        load_delay(RT, v); break;
    }
    case 0x28: mem_write8(s + IMM, (u8)t); break;
    case 0x29: { u32 a = s + IMM; if (a & 1) { c->cop0[C0_BADV] = a; cpu_exception(EXC_ADES, c->in_delay); break; } mem_write16(a, (u16)t); break; }
    case 0x2a: { /* swl */
        u32 a = s + IMM, w = mem_read32(a & ~3u), v;
        switch (a & 3) { case 0: v = (w & 0xffffff00) | (t >> 24); break; case 1: v = (w & 0xffff0000) | (t >> 16); break;
                         case 2: v = (w & 0xff000000) | (t >> 8); break; default: v = t; }
        mem_write32(a & ~3u, v); break;
    }
    case 0x2b: { u32 a = s + IMM; if (a & 3) { c->cop0[C0_BADV] = a; cpu_exception(EXC_ADES, c->in_delay); break; } mem_write32(a, t); break; }
    case 0x2e: { /* swr */
        u32 a = s + IMM, w = mem_read32(a & ~3u), v;
        switch (a & 3) { case 0: v = t; break; case 1: v = (w & 0x000000ff) | (t << 8); break;
                         case 2: v = (w & 0x0000ffff) | (t << 16); break; default: v = (w & 0x00ffffff) | (t << 24); }
        mem_write32(a & ~3u, v); break;
    }
    case 0x32: gte_write_data(RT, mem_read32(s + IMM)); gte_vsrc(RT, s + IMM); break;      /* lwc2 (on note d'où vient le sommet) */
    case 0x3a: mem_write32(s + IMM, gte_read_data(RT)); break;      /* swc2 */
    default: cpu_exception(EXC_RI, c->in_delay); break;
    }
    /* le chargement de cette instruction prendra effet après la suivante */
    if (dly_reg) { c->load_reg = dly_reg; c->load_val = dly_val; }
}
void cpu_step(void) { step(1); }

/* ------------------------------------------------------------------ blocs
 * Un bloc commence à une adresse quelconque et va jusqu'au premier saut ou branchement (pris ou non) et son
 * instruction de délai, ou jusqu'à une instruction qui finit le bloc (syscall, break, COP0 sauf mfc0), une exception, ou
 * RC_MAXB instructions (plus l'instruction de délai si la dernière est un saut). Les interruptions ne sont regardées qu'au début d'un bloc : l'interpréteur par blocs et le code
 * recompilé (recomp.c) font exactement la même chose, au cycle près. */
int rc_is_branch(u32 op) {
    u32 o = op >> 26;
    return (o >= 1 && o <= 7) || (o == 0 && ((op & 63) == 8 || (op & 63) == 9));
}
int rc_is_term(u32 op) {
    u32 o = op >> 26;
    if (o == 0) return (op & 63) == 0x0c || (op & 63) == 0x0d;
    if (o == 0x10) return ((op >> 21) & 31) != 0;
    return 0;
}
/* mot de code à une adresse (RAM ou BIOS), sans effet de bord ; NULL ailleurs */
const u32 *rc_code_ptr(u32 a) {
    u32 p = phys(a);
    if (p < 0x00800000) return (const u32 *)(P->ram + (p & (RAM_SIZE - 1) & ~3u));
    if (p >= 0x1fc00000 && p < 0x1fc80000) return (const u32 *)(P->bios + (p & (BIOS_SIZE - 1) & ~3u));
    return 0;
}

void cpu_block_interp(void) {
    Cpu *c = &P->cpu;
    int prev_branch = 0;
    cpu_exc_taken = 0;
    /* un saut garde son instruction de délai dans le même bloc, même en 64e position (sinon le bloc suivant partirait
     * de l'instruction de délai et filerait jusqu'à la cible : un retour vers l'adresse magique de game_call passerait
     * inaperçu) ; le recompilateur ne traduit pas ces blocs-là (block_len) */
    for (int n = 0; n < RC_MAXB || prev_branch; n++) {
        const u32 *w = rc_code_ptr(c->pc);
        u32 op = w ? *w : 0;
        step(n == 0 && !rc_atomic);
        if (cpu_exc_taken || !w) break;
        if (prev_branch || rc_is_term(op)) break;
        prev_branch = rc_is_branch(op);
    }
}

/* sauvegarde rapide : chargement retardé de l'interpréteur en vol (le reste est dans P->cpu) */
void cpu_state(StIo io) { io(&dly_reg, sizeof dly_reg); io(&dly_val, sizeof dly_val); }
