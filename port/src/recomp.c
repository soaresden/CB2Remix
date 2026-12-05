/* Recompilation MIPS -> C.
 *
 * 1. Collecte : pendant le jeu, chaque bloc que l'interpréteur exécute (et les blocs voisins qu'on atteint par des
 *    branchements) est noté avec ses mots de code, tels qu'ils sont en mémoire à ce moment-là (overlays et retouches du
 *    Remix compris). Le fichier des blocs vient du disque du joueur : il reste sur sa machine.
 * 2. Génération (--gen-c dossier) : chaque bloc devient une fonction C (build/gen/rc_*.c), puis build.sh compile l'exe
 *    avec ces fonctions.
 * 3. Exécution : au début de chaque bloc, on cherche une fonction pour cette adresse dont les mots d'origine sont
 *    exactement ceux en mémoire (les overlays partagent les mêmes adresses) ; sinon l'interpréteur fait le bloc.
 *
 * Le code généré fait exactement ce que fait l'interpréteur par blocs (cpu.c) : chargements retardés, cycles comptés
 * avant chaque accès au matériel, exceptions, interruptions vues au début des blocs. --exec blocs et --exec recomp
 * donnent donc la même partie, au bit près (c'est ainsi qu'on vérifie la traduction). */
#include "recomp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern RBlock rc_blocks[];
extern const int rc_nblocks;

int rc_mode = 2;                       /* 0 interpréteur instruction par instruction, 1 par blocs, 2 code recompilé */
u64 rc_hits, rc_misses;

void rc_exc(Cpu *c, int code, u32 pc, int bd) { c->cur_pc = pc; cpu_exception(code, bd); }

/* ------------------------------------------------------------------ forme d'un bloc */
static int is_ri(u32 op) {
    u32 o = op >> 26;
    if (o == 0) {
        u32 f = op & 63;
        return !(f == 0 || f == 2 || f == 3 || f == 4 || f == 6 || f == 7 || f == 8 || f == 9 || f == 0x0c || f == 0x0d ||
                 (f >= 0x10 && f <= 0x13) || (f >= 0x18 && f <= 0x1b) || (f >= 0x20 && f <= 0x27) || f == 0x2a || f == 0x2b);
    }
    return !(o <= 0x10 || o == 0x12 || (o >= 0x20 && o <= 0x26) || (o >= 0x28 && o <= 0x2b) || o == 0x2e || o == 0x32 || o == 0x3a);
}
/* nombre d'instructions du bloc (mêmes règles que cpu_block_interp), 0 si le bloc ne se traduit pas */
static int block_len(const u32 *w, int avail) {
    for (int i = 0; i < RC_MAXB && i < avail; i++) {
        u32 op = w[i];
        if (rc_is_branch(op)) {
            if (i + 1 >= RC_MAXB || i + 1 >= avail || rc_is_branch(w[i + 1])) return 0;
            return i + 2;
        }
        if (rc_is_term(op) || is_ri(op)) return i + 1;
    }
    return avail < RC_MAXB ? 0 : RC_MAXB;
}
static int words_avail(u32 pc) {      /* mots lisibles d'affilée à partir de pc (fin de la RAM ou du BIOS) */
    u32 p = pc & 0x1fffffff;
    if (p < 0x00800000) return (int)((RAM_SIZE - (p & (RAM_SIZE - 1))) / 4);
    if (p >= 0x1fc00000 && p < 0x1fc80000) return (int)((BIOS_SIZE - (p & (BIOS_SIZE - 1))) / 4);
    return 0;
}

/* ------------------------------------------------------------------ exécution */
static int *hidx; static u32 hmask;
static u32 hpc(u32 pc) { return ((pc >> 2) * 2654435761u) & hmask; }
static void rc_init(void) {
    u32 n = 1; while (n < (u32)rc_nblocks * 2 + 16) n <<= 1;
    hmask = n - 1; hidx = malloc(n * sizeof *hidx); memset(hidx, 0xff, n * sizeof *hidx);
    for (int i = 0; i < rc_nblocks; i++) {
        if (i && rc_blocks[i - 1].pc == rc_blocks[i].pc) continue;          /* variantes rangées à la suite */
        u32 h = hpc(rc_blocks[i].pc); while (hidx[h] >= 0) h = (h + 1) & hmask; hidx[h] = i;
    }
}
static const RBlock *rc_find(u32 pc) {
    if (!hidx) rc_init();
    u32 h = hpc(pc); int i;
    for (;;) { i = hidx[h]; if (i < 0) return 0; if (rc_blocks[i].pc == pc) break; h = (h + 1) & hmask; }
    const u32 *m = rc_code_ptr(pc); if (!m) return 0;
    for (; i < rc_nblocks && rc_blocks[i].pc == pc; i++) {
        const RBlock *b = &rc_blocks[i]; u32 k = 0;
        while (k < b->n && m[k] == b->w[k]) k++;
        if (k == b->n) return b;
    }
    return 0;
}

static void collect(u32 pc);
int rc_collecting;

/* profil (--profile) : instructions exécutées par bloc, pour trouver les fonctions qui comptent */
int rc_profiling;
static u32 *pf_pc; static u64 *pf_n; static u32 pf_mask;
static void prof(u32 pc, u32 n) {
    if (!pf_pc) { pf_mask = (1u << 17) - 1; pf_pc = calloc(pf_mask + 1, 4); pf_n = calloc(pf_mask + 1, 8); }
    u32 h = ((pc >> 2) * 2654435761u) & pf_mask;
    while (pf_pc[h] && pf_pc[h] != pc) h = (h + 1) & pf_mask;
    pf_pc[h] = pc; pf_n[h] += n;
}
void rc_profile_save(const char *path) {
    FILE *f = fopen(path, "w"); if (!f || !pf_pc) { if (f) fclose(f); return; }
    for (u32 i = 0; i <= pf_mask; i++) if (pf_pc[i]) fprintf(f, "%08x %llu\n", pf_pc[i], (unsigned long long)pf_n[i]);
    fclose(f);
}

void cpu_block(void) {
    Cpu *c = &P->cpu;
    if (!c->load_reg && !c->branch_taken && !(c->pc & 3) && (rc_atomic || !cpu_irq_pending())) {
        if (game_try(c->pc)) return;
        if (rc_mode == 2) {
            const RBlock *b = rc_find(c->pc);
            if (b) { rc_hits++; if (rc_profiling) prof(b->pc, b->n); b->fn(c); return; }
            rc_misses++;
        }
        if (rc_collecting) collect(c->pc);
    }
    cpu_block_interp();
}

/* ------------------------------------------------------------------ collecte */
typedef struct { u32 pc, n, crc, off; } CBlk;
static CBlk *cb; static u32 ncb, capcb; static u32 *pool; static u32 npool, cappool;
static u32 *cset; static u32 csmask;              /* index+1 dans cb, adressage ouvert par (pc, crc) */
static u32 crcw(const u32 *w, u32 n) { u32 h = 2166136261u; for (u32 i = 0; i < n; i++) { h ^= w[i]; h *= 16777619u; h ^= h >> 15; } return h; }
static u32 chash(u32 pc, u32 crc) { return ((pc >> 2) * 2654435761u ^ crc * 40503u) & csmask; }
static void cset_grow(void) {
    u32 n = csmask ? (csmask + 1) * 2 : 65536;
    free(cset); cset = calloc(n, 4); csmask = n - 1;
    for (u32 i = 0; i < ncb; i++) { u32 h = chash(cb[i].pc, cb[i].crc); while (cset[h]) h = (h + 1) & csmask; cset[h] = i + 1; }
}
static int cfind(u32 pc, u32 crc, const u32 *w, u32 n) {
    if (!csmask) return 0;
    for (u32 h = chash(pc, crc); cset[h]; h = (h + 1) & csmask) {
        CBlk *b = &cb[cset[h] - 1];
        if (b->pc == pc && b->crc == crc && b->n == n && !memcmp(pool + b->off, w, n * 4)) return 1;
    }
    return 0;
}
static int cadd(u32 pc, const u32 *w, u32 n) {        /* 1 si nouveau */
    u32 crc = crcw(w, n);
    if (cfind(pc, crc, w, n)) return 0;
    if ((ncb + 1) * 2 > csmask) cset_grow();
    if (ncb == capcb) { capcb = capcb ? capcb * 2 : 4096; cb = realloc(cb, capcb * sizeof *cb); }
    if (npool + n > cappool) { while (npool + n > cappool) cappool = cappool ? cappool * 2 : 65536; pool = realloc(pool, cappool * 4); }
    memcpy(pool + npool, w, n * 4);
    cb[ncb] = (CBlk){ pc, n, crc, npool }; npool += n;
    u32 h = chash(pc, crc); while (cset[h]) h = (h + 1) & csmask; cset[h] = ++ncb;
    return 1;
}
/* le bloc à pc, puis ceux qu'on atteint par ses branchements (même image de la mémoire), sans suivre les appels */
static void collect(u32 pc) {
    u32 work[64]; int nw = 0, budget = 64;
    work[nw++] = pc;
    while (nw && budget-- > 0) {
        u32 a = work[--nw];
        const u32 *m = rc_code_ptr(a); if (!m || (a & 3)) continue;
        int n = block_len(m, words_avail(a)); if (!n) continue;
        if (!cadd(a, m, (u32)n)) continue;
        u32 last = m[n - 1], bop = n >= 2 ? m[n - 2] : 0, bpc = a + (u32)(n - 2) * 4;
        if (n >= 2 && rc_is_branch(bop)) {
            u32 o = bop >> 26, tgt = bpc + 4 + ((u32)(s32)(s16)bop << 2);
            if (o == 2) tgt = ((bpc + 4) & 0xf0000000) | ((bop & 0x3ffffff) << 2);
            int cond = o == 1 || (o >= 4 && o <= 7), call = o == 3 || (o == 0 && (bop & 63) == 9) || (o == 1 && (((bop >> 16) & 0x1e) == 0x10));
            if (nw < 62 && (cond || o == 2)) work[nw++] = tgt;
            if (nw < 62 && (cond || call)) work[nw++] = bpc + 8;
        } else if (!is_ri(last) && (n == RC_MAXB || rc_is_term(last))) {
            if (nw < 62) work[nw++] = a + RC_MAXB * 4;
        }
    }
}
static const char MAGIC[8] = "CB2RC01";
void rc_collect_load(const char *path) {
    rc_collecting = 1;
    FILE *f = fopen(path, "rb"); if (!f) return;
    char m[8]; u32 n;
    if (fread(m, 1, 8, f) == 8 && !memcmp(m, MAGIC, 8) && fread(&n, 4, 1, f) == 1)
        for (u32 i = 0; i < n; i++) {
            u32 h[2], w[RC_MAXB];
            if (fread(h, 4, 2, f) != 2 || h[1] > RC_MAXB || fread(w, 4, h[1], f) != h[1]) break;
            cadd(h[0], w, h[1]);
        }
    fclose(f);
}
int rc_collect_save(const char *path) {
    FILE *f = fopen(path, "wb"); if (!f) return 0;
    fwrite(MAGIC, 1, 8, f); fwrite(&ncb, 4, 1, f);
    for (u32 i = 0; i < ncb; i++) { u32 h[2] = { cb[i].pc, cb[i].n }; fwrite(h, 4, 2, f); fwrite(pool + cb[i].off, 4, cb[i].n, f); }
    fclose(f); return (int)ncb;
}

/* ------------------------------------------------------------------ désassemblage (commentaires du C généré) */
static const char *RNAME[32] = { "zero", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
    "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra" };
static void dis(u32 pc, u32 op, char *o, size_t on) {
    u32 rs = (op >> 21) & 31, rt = (op >> 16) & 31, rd = (op >> 11) & 31, sa = (op >> 6) & 31, f = op & 63;
    s32 imm = (s16)op; u32 bt = pc + 4 + ((u32)imm << 2), jt = ((pc + 4) & 0xf0000000) | ((op & 0x3ffffff) << 2);
    static const char *SP[64] = { [0] = "sll", [2] = "srl", [3] = "sra", [4] = "sllv", [6] = "srlv", [7] = "srav", [8] = "jr", [9] = "jalr",
        [12] = "syscall", [13] = "break", [16] = "mfhi", [17] = "mthi", [18] = "mflo", [19] = "mtlo", [24] = "mult", [25] = "multu",
        [26] = "div", [27] = "divu", [32] = "add", [33] = "addu", [34] = "sub", [35] = "subu", [36] = "and", [37] = "or", [38] = "xor",
        [39] = "nor", [42] = "slt", [43] = "sltu" };
    static const char *PR[64] = { [4] = "beq", [5] = "bne", [6] = "blez", [7] = "bgtz", [8] = "addi", [9] = "addiu", [10] = "slti",
        [11] = "sltiu", [12] = "andi", [13] = "ori", [14] = "xori", [15] = "lui", [32] = "lb", [33] = "lh", [34] = "lwl", [35] = "lw",
        [36] = "lbu", [37] = "lhu", [38] = "lwr", [40] = "sb", [41] = "sh", [42] = "swl", [43] = "sw", [46] = "swr", [50] = "lwc2", [58] = "swc2" };
    u32 o6 = op >> 26;
    if (op == 0) { snprintf(o, on, "nop"); return; }
    if (o6 == 0 && SP[f]) {
        if (f <= 3) snprintf(o, on, "%s %s, %s, %u", SP[f], RNAME[rd], RNAME[rt], sa);
        else if (f <= 7) snprintf(o, on, "%s %s, %s, %s", SP[f], RNAME[rd], RNAME[rt], RNAME[rs]);
        else if (f == 8) snprintf(o, on, "jr %s", RNAME[rs]);
        else if (f == 9) snprintf(o, on, "jalr %s, %s", RNAME[rd], RNAME[rs]);
        else if (f == 12 || f == 13) snprintf(o, on, "%s", SP[f]);
        else if (f == 16 || f == 18) snprintf(o, on, "%s %s", SP[f], RNAME[rd]);
        else if (f == 17 || f == 19) snprintf(o, on, "%s %s", SP[f], RNAME[rs]);
        else if (f >= 24 && f <= 27) snprintf(o, on, "%s %s, %s", SP[f], RNAME[rs], RNAME[rt]);
        else snprintf(o, on, "%s %s, %s, %s", SP[f], RNAME[rd], RNAME[rs], RNAME[rt]);
    } else if (o6 == 1) snprintf(o, on, "%s %s, 0x%08x", (rt & 1) ? ((rt & 0x1e) == 0x10 ? "bgezal" : "bgez") : ((rt & 0x1e) == 0x10 ? "bltzal" : "bltz"), RNAME[rs], bt);
    else if (o6 == 2 || o6 == 3) snprintf(o, on, "%s 0x%08x", o6 == 2 ? "j" : "jal", jt);
    else if (o6 >= 4 && o6 <= 5) snprintf(o, on, "%s %s, %s, 0x%08x", PR[o6], RNAME[rs], RNAME[rt], bt);
    else if (o6 >= 6 && o6 <= 7) snprintf(o, on, "%s %s, 0x%08x", PR[o6], RNAME[rs], bt);
    else if (o6 >= 8 && o6 <= 14) snprintf(o, on, "%s %s, %s, %d", PR[o6], RNAME[rt], RNAME[rs], o6 >= 12 ? (int)(op & 0xffff) : imm);
    else if (o6 == 15) snprintf(o, on, "lui %s, 0x%04x", RNAME[rt], op & 0xffff);
    else if (o6 == 0x10) snprintf(o, on, "cop0 %s %u (%08x)", RNAME[rt], rd, op);
    else if (o6 == 0x12) snprintf(o, on, (op >> 25) & 1 ? "gte 0x%07x" : "cop2 %08x", (op >> 25) & 1 ? op & 0x1ffffff : op);
    else if (PR[o6]) snprintf(o, on, "%s %s, %d(%s)", PR[o6], o6 == 50 || o6 == 58 ? "gte" : RNAME[rt], imm, RNAME[rs]);
    else snprintf(o, on, ".word 0x%08x", op);
}

/* ------------------------------------------------------------------ génération du C */
static FILE *g;
static int pend, acc;                  /* registre en chargement retardé (0 : aucun), instructions pas encore comptées */
static char Sx[16], Tx[16];
static const char *reg(u32 r) { static char b[4][16]; static int k; k = (k + 1) & 3; if (!r) return "0u"; snprintf(b[k], 16, "r[%u]", r); return b[k]; }
static void flush_cy(void) { if (acc) fprintf(g, "    CY(%d);\n", acc); acc = 0; }
static void put(int rd, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void put(int rd, const char *fmt, ...) {      /* r[rd] = ... (rien pour r0) */
    if (!rd) return;
    va_list ap; va_start(ap, fmt); fprintf(g, "    r[%d] = ", rd); vfprintf(g, fmt, ap); fprintf(g, ";\n"); va_end(ap);
}
static void exc(int code, u32 pc, int bd, const char *badv) {
    fprintf(g, "{ CY(%d); %src_exc(c, %d, 0x%08xu, %d); return; }\n", acc, badv ? badv : "", code, pc, bd);
}
/* une instruction ; renvoie 1 si le bloc s'arrête là (exception certaine) */
static int gen_ins(u32 pc, u32 op, int bd) {
    u32 o = op >> 26, rs = (op >> 21) & 31, rt = (op >> 16) & 31, rd = (op >> 11) & 31, sa = (op >> 6) & 31, f = op & 63;
    u32 imm = (u32)(s32)(s16)op, immu = op & 0xffff;
    char d[64]; dis(pc, op, d, sizeof d);
    fprintf(g, "    /* %08x: %s */\n", pc, d);
    acc++;
    /* opérandes lus avant que le chargement retardé de l'instruction précédente ne devienne visible */
    strcpy(Sx, reg(rs)); strcpy(Tx, reg(rt));
    if (pend) {
        if (rs == (u32)pend) { fprintf(g, "    s = r[%d];\n", pend); strcpy(Sx, "s"); }
        if (rt == (u32)pend) { fprintf(g, "    t = r[%d];\n", pend); strcpy(Tx, "t"); }
        fprintf(g, "    r[%d] = ld;\n", pend); pend = 0;
    }
    const char *S = Sx, *T = Tx;
    int newpend = 0;
    if (is_ri(op)) { fprintf(g, "    "); exc(EXC_RI, pc, bd, 0); return 1; }
    switch (o) {
    case 0x00:
        switch (f) {
        case 0x00: if (op) put(rd, "%s << %u", T, sa); break;
        case 0x02: put(rd, "%s >> %u", T, sa); break;
        case 0x03: put(rd, "(u32)((s32)%s >> %u)", T, sa); break;
        case 0x04: put(rd, "%s << (%s & 31)", T, S); break;
        case 0x06: put(rd, "%s >> (%s & 31)", T, S); break;
        case 0x07: put(rd, "(u32)((s32)%s >> (%s & 31))", T, S); break;
        case 0x08: fprintf(g, "    tg = %s;\n", S); break;
        case 0x09: fprintf(g, "    tg = %s;\n", S); put(rd, "0x%08xu", pc + 8); break;
        case 0x0c: fprintf(g, "    "); exc(EXC_SYS, pc, bd, 0); return 1;
        case 0x0d: fprintf(g, "    "); exc(EXC_BP, pc, bd, 0); return 1;
        case 0x10: put(rd, "c->hi"); break;
        case 0x11: fprintf(g, "    c->hi = %s;\n", S); break;
        case 0x12: put(rd, "c->lo"); break;
        case 0x13: fprintf(g, "    c->lo = %s;\n", S); break;
        case 0x18: fprintf(g, "    { s64 m = (s64)(s32)%s * (s32)%s; c->lo = (u32)m; c->hi = (u32)(m >> 32); }\n", S, T); break;
        case 0x19: fprintf(g, "    { u64 m = (u64)%s * %s; c->lo = (u32)m; c->hi = (u32)(m >> 32); }\n", S, T); break;
        case 0x1a:
            fprintf(g, "    { u32 x = %s, y = %s;\n      if (y == 0) { c->hi = x; c->lo = ((s32)x < 0) ? 1 : 0xffffffffu; }\n"
                       "      else if (x == 0x80000000u && y == 0xffffffffu) { c->hi = 0; c->lo = 0x80000000u; }\n"
                       "      else { c->lo = (u32)((s32)x / (s32)y); c->hi = (u32)((s32)x %% (s32)y); } }\n", S, T); break;
        case 0x1b:
            fprintf(g, "    { u32 x = %s, y = %s; if (y == 0) { c->hi = x; c->lo = 0xffffffffu; } else { c->lo = x / y; c->hi = x %% y; } }\n", S, T); break;
        case 0x20: case 0x22:
            fprintf(g, "    v = %s %c %s; if (%s(%s ^ %s) & (%s ^ v) & 0x80000000u) ", S, f == 0x20 ? '+' : '-', T, f == 0x20 ? "~" : "", S, T, S);
            exc(EXC_OV, pc, bd, 0); put(rd, "v"); break;
        case 0x21: put(rd, "%s + %s", S, T); break;
        case 0x23: put(rd, "%s - %s", S, T); break;
        case 0x24: put(rd, "%s & %s", S, T); break;
        case 0x25: put(rd, "%s | %s", S, T); break;
        case 0x26: put(rd, "%s ^ %s", S, T); break;
        case 0x27: put(rd, "~(%s | %s)", S, T); break;
        case 0x2a: put(rd, "(s32)%s < (s32)%s", S, T); break;
        case 0x2b: put(rd, "%s < %s", S, T); break;
        }
        break;
    case 0x01: {
        int link = (rt & 0x1e) == 0x10, ge = rt & 1;
        fprintf(g, "    tk = (s32)%s %s 0;\n", S, ge ? ">=" : "<");
        if (link) put(31, "0x%08xu", pc + 8);
        break;
    }
    case 0x02: break;
    case 0x03: put(31, "0x%08xu", pc + 8); break;
    case 0x04: fprintf(g, "    tk = %s == %s;\n", S, T); break;
    case 0x05: fprintf(g, "    tk = %s != %s;\n", S, T); break;
    case 0x06: fprintf(g, "    tk = (s32)%s <= 0;\n", S); break;
    case 0x07: fprintf(g, "    tk = (s32)%s > 0;\n", S); break;
    case 0x08:
        fprintf(g, "    v = %s + 0x%08xu; if (~(%s ^ 0x%08xu) & (%s ^ v) & 0x80000000u) ", S, imm, S, imm, S);
        exc(EXC_OV, pc, bd, 0); put(rt, "v"); break;
    case 0x09: put(rt, "%s + 0x%08xu", S, imm); break;
    case 0x0a: put(rt, "(s32)%s < %d", S, (s32)imm); break;
    case 0x0b: put(rt, "%s < 0x%08xu", S, imm); break;
    case 0x0c: put(rt, "%s & 0x%04xu", S, immu); break;
    case 0x0d: put(rt, "%s | 0x%04xu", S, immu); break;
    case 0x0e: put(rt, "%s ^ 0x%04xu", S, immu); break;
    case 0x0f: put(rt, "0x%08xu", immu << 16); break;
    case 0x10:
        if (rs == 0) { fprintf(g, "    ld = c->cop0[%u];\n", rd); newpend = rt; }
        else if (rs == 4) { fprintf(g, "    c->cop0[%u] = %s;\n", rd, T); if (rd == C0_CAUSE) fprintf(g, "    c->cop0[13] = (c->cop0[13] & ~0x300u) | (%s & 0x300);\n", T); }
        else if (rs == 0x10 && f == 0x10) fprintf(g, "    { u32 sr = c->cop0[12]; c->cop0[12] = (sr & ~0xfu) | ((sr >> 2) & 0xf); }\n");
        break;
    case 0x12:
        if (op & (1 << 25)) fprintf(g, "    gte_command(0x%08xu);\n", op);
        else if (rs == 0) { fprintf(g, "    ld = gte_read_data(%u);\n", rd); newpend = rt; }
        else if (rs == 2) { fprintf(g, "    ld = gte_read_ctrl(%u);\n", rd); newpend = rt; }
        else if (rs == 4) fprintf(g, "    gte_write_data(%u, %s);\n", rd, T);
        else if (rs == 6) fprintf(g, "    gte_write_ctrl(%u, %s);\n", rd, T);
        break;
    case 0x20: case 0x21: case 0x23: case 0x24: case 0x25: {
        flush_cy();
        fprintf(g, "    a = %s + 0x%08xu;\n", S, imm);
        int al = (o == 0x21 || o == 0x25) ? 1 : o == 0x23 ? 3 : 0;
        if (al) { fprintf(g, "    if (a & %d) ", al); acc = 0; exc(EXC_ADEL, pc, bd, "c->cop0[8] = a; "); }
        static const char *LD[6] = { "(u32)(s32)(s8)LB(a)", "(u32)(s32)(s16)LH(a)", "", "LW(a)", "LB(a)", "LH(a)" };
        fprintf(g, "    ld = %s;\n", LD[o - 0x20]); newpend = rt;
        break;
    }
    case 0x22: case 0x26:
        flush_cy();
        fprintf(g, "    a = %s + 0x%08xu; w = LW(a & ~3u); v = %s;\n", S, imm, reg(rt));
        if (o == 0x22)
            fprintf(g, "    switch (a & 3) { case 0: ld = (v & 0x00ffffffu) | (w << 24); break; case 1: ld = (v & 0x0000ffffu) | (w << 16); break;\n"
                       "                     case 2: ld = (v & 0x000000ffu) | (w << 8); break; default: ld = w; }\n");
        else
            fprintf(g, "    switch (a & 3) { case 0: ld = w; break; case 1: ld = (v & 0xff000000u) | (w >> 8); break;\n"
                       "                     case 2: ld = (v & 0xffff0000u) | (w >> 16); break; default: ld = (v & 0xffffff00u) | (w >> 24); }\n");
        newpend = rt;
        break;
    case 0x28: case 0x29: case 0x2b: {
        flush_cy();
        fprintf(g, "    a = %s + 0x%08xu;\n", S, imm);
        int al = o == 0x29 ? 1 : o == 0x2b ? 3 : 0;
        if (al) { fprintf(g, "    if (a & %d) ", al); acc = 0; exc(EXC_ADES, pc, bd, "c->cop0[8] = a; "); }
        fprintf(g, "    %s(a, %s%s);\n", o == 0x28 ? "SB" : o == 0x29 ? "SH" : "SW", o == 0x28 ? "(u8)" : o == 0x29 ? "(u16)" : "", T);
        break;
    }
    case 0x2a: case 0x2e:
        flush_cy();
        fprintf(g, "    a = %s + 0x%08xu; w = LW(a & ~3u); t = %s;\n", S, imm, T);
        if (o == 0x2a)
            fprintf(g, "    switch (a & 3) { case 0: v = (w & 0xffffff00u) | (t >> 24); break; case 1: v = (w & 0xffff0000u) | (t >> 16); break;\n"
                       "                     case 2: v = (w & 0xff000000u) | (t >> 8); break; default: v = t; }\n");
        else
            fprintf(g, "    switch (a & 3) { case 0: v = t; break; case 1: v = (w & 0x000000ffu) | (t << 8); break;\n"
                       "                     case 2: v = (w & 0x0000ffffu) | (t << 16); break; default: v = (w & 0x00ffffffu) | (t << 24); }\n");
        fprintf(g, "    SW(a & ~3u, v);\n");
        break;
    case 0x32: flush_cy(); fprintf(g, "    a = %s + 0x%08xu; gte_write_data(%u, LW(a)); gte_vsrc(%u, a);\n", S, imm, rt, rt); break;
    case 0x3a: flush_cy(); fprintf(g, "    a = %s + 0x%08xu; SW(a, gte_read_data(%u));\n", S, imm, rt); break;
    }
    pend = newpend;
    return 0;
}
static void gen_block(u32 pc, const u32 *w, u32 n, const char *name) {
    fprintf(g, "static void %s(Cpu *c) {\n    u32 *r = c->r, s, t, a, v, w, ld = 0, tg = 0; int tk = 1;\n", name);
    pend = 0; acc = 0;
    u32 bop = n >= 2 ? w[n - 2] : 0;
    int br = n >= 2 && rc_is_branch(bop);
    for (u32 i = 0; i < n; i++) {
        if (gen_ins(pc + i * 4, w[i], br && i == n - 1)) { fprintf(g, "}\n\n"); return; }
        if (br && i == n - 2) {           /* cible connue d'avance (j, jal, branchements) */
            u32 o = bop >> 26, bpc = pc + i * 4;
            if (o == 2 || o == 3) fprintf(g, "    tg = 0x%08xu;\n", ((bpc + 4) & 0xf0000000) | ((bop & 0x3ffffff) << 2));
            else if (o != 0) fprintf(g, "    tg = tk ? 0x%08xu : 0x%08xu;\n", bpc + 4 + ((u32)(s32)(s16)bop << 2), bpc + 8);
        }
    }
    flush_cy();
    if (br) fprintf(g, "    c->pc = tg;\n"); else fprintf(g, "    c->pc = 0x%08xu;\n", pc + n * 4);
    fprintf(g, "    c->next_pc = c->pc + 4;\n");
    if (pend) fprintf(g, "    c->load_reg = %d; c->load_val = ld;\n", pend);
    fprintf(g, "}\n\n");
}
static int cmp_cb(const void *a, const void *b) {
    const CBlk *x = a, *y = b;
    if (x->pc != y->pc) return x->pc < y->pc ? -1 : 1;
    return x->off < y->off ? -1 : x->off > y->off;
}
/* rang du bloc parmi ceux de la même adresse (versions d'overlays), compté depuis le premier, même quand ils sont
 * répartis sur deux fichiers */
static int vnum(u32 i) { int v = 0; while (i > (u32)v && cb[i - v - 1].pc == cb[i].pc) v++; return v; }
int rc_generate(const char *dir) {
    if (!ncb) return 0;
    qsort(cb, ncb, sizeof *cb, cmp_cb);
    const u32 PER = 1500; u32 nf = (ncb + PER - 1) / PER;
    char path[800]; int var = 0;
    for (u32 fi = 0; fi < nf; fi++) {
        snprintf(path, sizeof path, "%s/rc_%03u.c", dir, fi);
        g = fopen(path, "w"); if (!g) return -1;
        fprintf(g, "/* Généré par cb2native --gen-c depuis le disque du joueur : ne pas mettre dans un dépôt. */\n#include \"recomp.h\"\n\n");
        for (u32 i = fi * PER; i < ncb && i < (fi + 1) * PER; i++) {
            var = vnum(i);
            char nm[32]; snprintf(nm, sizeof nm, "b_%08x_%d", cb[i].pc, var);
            fprintf(g, "static const u32 w_%08x_%d[%u] = {", cb[i].pc, var, cb[i].n);
            for (u32 k = 0; k < cb[i].n; k++) fprintf(g, "%s0x%08x", k ? "," : "", pool[cb[i].off + k]);
            fprintf(g, "};\n");
            gen_block(cb[i].pc, pool + cb[i].off, cb[i].n, nm);
        }
        fprintf(g, "const RBlock rc_part%03u[] = {\n", fi);
        for (u32 i = fi * PER; i < ncb && i < (fi + 1) * PER; i++) {
            var = vnum(i);
            fprintf(g, "    { 0x%08xu, %u, w_%08x_%d, b_%08x_%d },\n", cb[i].pc, cb[i].n, cb[i].pc, var, cb[i].pc, var);
        }
        fprintf(g, "};\n");
        fclose(g);
    }
    /* table : les parties à la suite (elles sont déjà triées) */
    snprintf(path, sizeof path, "%s/rc_table.c", dir);
    g = fopen(path, "w"); if (!g) return -1;
    fprintf(g, "/* Généré par cb2native --gen-c : ne pas mettre dans un dépôt. */\n#include \"recomp.h\"\n#include <string.h>\n");
    for (u32 fi = 0; fi < nf; fi++) fprintf(g, "extern const RBlock rc_part%03u[];\n", fi);
    fprintf(g, "RBlock rc_blocks[%u];\nconst int rc_nblocks = %u;\n", ncb, ncb);
    fprintf(g, "__attribute__((constructor)) static void rc_fill(void) {\n");
    for (u32 fi = 0; fi < nf; fi++) {
        u32 cnt = (fi + 1) * PER <= ncb ? PER : ncb - fi * PER;
        fprintf(g, "    memcpy(rc_blocks + %u, rc_part%03u, %u * sizeof(RBlock));\n", fi * PER, fi, cnt);
    }
    fprintf(g, "}\n");
    fclose(g);
    return (int)ncb;
}
