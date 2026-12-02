/* Décompilation lisible : branchement des fonctions de src/game/ et vérification (--verifier).
 *
 * Vérification d'un appel (les K premiers de chaque fonction) :
 *   1. état d'entrée gardé (registres, GTE, RAM, scratchpad) ;
 *   2. code d'origine exécuté d'un bloc (sans interruption), accès au matériel exécutés et notés ;
 *   3. retour à l'état d'entrée (le matériel, lui, garde ce que l'origine lui a fait) ;
 *   4. version lisible exécutée de même, accès au matériel rejoués depuis la note (lectures : mêmes valeurs ;
 *      écritures : comparées, pas refaites) ;
 *   5. comparaison : V0, V1, S0..S7, FP, SP, GP, adresse de retour, GTE, RAM et scratchpad (sauf la pile morte, sous
 *      SP d'entrée). En cas d'écart, l'état produit par l'origine est remis et l'écart est noté. */
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const GameFn *const game_tables[];     /* src/game/liste.c */
int game_on = 1, game_verify, rc_atomic, rc_no_override;
#define MAGIC_RET 0xFFFFFFF0u                 /* adresse de retour des appels faits depuis le C */

/* ------------------------------------------------------------------ table */
typedef struct { const GameFn *f; u64 calls, ok, bad, orig_ins, orig_n; int io_bad, too_long; } GState;
static GState *gs; static int ngs; static int *gh; static u32 ghmask;
static u32 crc_t[256];
static u32 crc_mem(const u8 *p, u32 n) {
    if (!crc_t[1]) for (u32 i = 0; i < 256; i++) { u32 k = i; for (int j = 0; j < 8; j++) k = (k & 1) ? 0xedb88320u ^ (k >> 1) : k >> 1; crc_t[i] = k; }
    u32 c = ~0u; while (n--) c = crc_t[(c ^ *p++) & 255] ^ (c >> 8); return ~c;
}
static void game_init(void) {
    for (int t = 0; game_tables[t]; t++) for (const GameFn *f = game_tables[t]; f->fn; f++) ngs++;
    gs = calloc(ngs + 1, sizeof *gs);
    u32 n = 64; while (n < (u32)ngs * 4) n <<= 1; ghmask = n - 1; gh = malloc(n * sizeof *gh); memset(gh, 0xff, n * sizeof *gh);
    int k = 0;
    for (int t = 0; game_tables[t]; t++) for (const GameFn *f = game_tables[t]; f->fn; f++, k++) {
        gs[k].f = f;
        u32 h = ((f->addr >> 2) * 2654435761u) & ghmask; while (gh[h] >= 0) h = (h + 1) & ghmask; gh[h] = k;
    }
}
/* fonction lisible pour pc, si le code en mémoire est bien celui qu'elle décrit (plusieurs peuvent partager pc) */
static GState *game_find(u32 pc) {
    if (!gs) game_init();
    for (u32 h = ((pc >> 2) * 2654435761u) & ghmask; gh[h] >= 0; h = (h + 1) & ghmask) {
        GState *g = &gs[gh[h]];
        if (g->f->addr != pc) continue;
        const u32 *m = rc_code_ptr(pc);
        if (m && crc_mem((const u8 *)m, g->f->nwords * 4) == g->f->crc) return g;
    }
    return 0;
}

/* ------------------------------------------------------------------ accès au matériel : notés / rejoués */
int rc_io_mode;                              /* 0 normal, 1 noter, 2 rejouer */
typedef struct { u32 a, v; int size, wr, dma0, dma1; } IoRec;    /* dma0..dma1 : écritures en RAM du DMA lancé */
static IoRec *iolog; static int nio, capio, iopos, io_err;
static u32 (*dmalog)[2]; static int ndma, capdma;
void rc_dma_note(u32 a, u32 v) {
    if (ndma == capdma) dmalog = realloc(dmalog, (capdma = capdma ? capdma * 2 : 4096) * sizeof *dmalog);
    dmalog[ndma][0] = a; dmalog[ndma][1] = v; ndma++;
}
u32 rc_io_read(u32 a, int size) {
    if (rc_io_mode == 2) {
        if (iopos < nio && !iolog[iopos].wr && iolog[iopos].a == a && iolog[iopos].size == size) return iolog[iopos++].v;
        io_err = 1; return 0;
    }
    u32 v = io_read(a, size);
    if (rc_io_mode == 1) { if (nio == capio) iolog = realloc(iolog, (capio = capio ? capio * 2 : 256) * sizeof *iolog); iolog[nio++] = (IoRec){ a, v, size, 0, 0, 0 }; }
    return v;
}
void rc_io_write(u32 a, u32 v, int size) {
    if (rc_io_mode == 2) {
        if (iopos < nio && iolog[iopos].wr && iolog[iopos].a == a && iolog[iopos].size == size && iolog[iopos].v == v) {
            for (int k = iolog[iopos].dma0; k < iolog[iopos].dma1; k++) *(u32 *)(P->ram + (dmalog[k][0] & 0x1ffffc)) = dmalog[k][1];
            iopos++; return;
        }
        io_err = 1; return;
    }
    if (rc_io_mode != 1) { io_write(a, v, size); return; }
    if (nio == capio) iolog = realloc(iolog, (capio = capio ? capio * 2 : 256) * sizeof *iolog);
    int k = nio++; iolog[k] = (IoRec){ a, v, size, 1, ndma, ndma };
    io_write(a, v, size);
    iolog[k].dma1 = ndma;
}

/* ------------------------------------------------------------------ appels */
static void run_until(u32 ret, u32 sp, u64 budget, int *over) {
    Cpu *c = &P->cpu;
    while (!(c->pc == ret && c->r[29] == sp)) {
        if (budget-- == 0) { if (over) *over = 1; return; }
        cpu_block();
        if (!rc_atomic) hw_tick();
    }
}
u32 game_call(u32 fn, int n, u32 a0, u32 a1, u32 a2, u32 a3) {
    Cpu *c = &P->cpu;
    if (n > 0) c->r[4] = a0;
    if (n > 1) c->r[5] = a1;
    if (n > 2) c->r[6] = a2;
    if (n > 3) c->r[7] = a3;
    c->r[31] = MAGIC_RET; c->pc = fn; c->next_pc = fn + 4;
    u32 sp = c->r[29];
    while (c->pc != MAGIC_RET) { cpu_block(); if (!rc_atomic) hw_tick(); }
    if (c->r[29] != sp) fprintf(stderr, "game_call %08x : pile déplacée (%08x -> %08x)\n", fn, sp, c->r[29]);
    return c->r[2];
}
/* instruction syscall (a0 = numéro : 1 EnterCriticalSection, 2 ExitCriticalSection…) : le gestionnaire du BIOS revient
 * à l'adresse qui suit, ici l'adresse de retour magique */
u32 game_syscall(u32 a0) {
    Cpu *c = &P->cpu;
    c->r[4] = a0;
    c->cur_pc = MAGIC_RET - 4; cpu_exception(EXC_SYS, 0);
    while (c->pc != MAGIC_RET) { cpu_block(); if (!rc_atomic) hw_tick(); }
    return c->r[2];
}
static void finish(GState *g, u32 ret) {
    Cpu *c = &P->cpu;
    c->r[31] = ret; c->pc = ret; c->next_pc = ret + 4;
    c->cycles += (u64)(g->f->cost ? g->f->cost : g->f->nwords) * cpu_cyc;
}

/* ------------------------------------------------------------------ vérification */
#define VERIFY_K 40
static u8 *snap0, *snap1; static u8 scr0[1024], scr1[1024];
static void report(GState *g, const char *what) {
    if (g->bad++ < 3) fprintf(stderr, "LISIBLE %s (%08x) appel %llu : %s\n", g->f->name, g->f->addr, (unsigned long long)g->calls, what);
}
static void verify(GState *g) {
    Cpu *c = &P->cpu;
    if (!snap0) { snap0 = malloc(RAM_SIZE); snap1 = malloc(RAM_SIZE); }
    Cpu c0 = *c; Gte g0 = P->gte; u32 ret = c->r[31], sp0 = c->r[29];
    memcpy(snap0, P->ram, RAM_SIZE); memcpy(scr0, P->scratch, 1024);
    /* 1. code d'origine, d'un bloc */
    int over = 0; nio = 0; ndma = 0; io_err = 0;
    rc_atomic = 1; rc_no_override++; rc_io_mode = 1;
    run_until(ret, sp0, 20000000, &over);
    rc_io_mode = 0; rc_no_override--; rc_atomic = 0;
    if (over) {                                   /* trop long (attente ?) : on laisse l'origine finir normalement */
        g->too_long = 1; fprintf(stderr, "LISIBLE %s : origine trop longue, pas vérifiée\n", g->f->name); return;
    }
    Cpu c1 = *c; Gte g1 = P->gte;
    memcpy(snap1, P->ram, RAM_SIZE); memcpy(scr1, P->scratch, 1024);
    g->orig_ins += (c1.cycles - c0.cycles) / (cpu_cyc ? cpu_cyc : 1); g->orig_n++;
    /* 2. retour à l'entrée, version lisible avec le matériel rejoué */
    *c = c0; P->gte = g0; memcpy(P->ram, snap0, RAM_SIZE); memcpy(P->scratch, scr0, 1024);
    rc_atomic = 1; rc_no_override++; rc_io_mode = 2; iopos = 0;
    g->f->fn();
    rc_io_mode = 0; rc_no_override--; rc_atomic = 0;
    finish(g, ret);
    /* 3. comparaison */
    char msg[200] = "";
    if (c1.load_reg) { c1.r[c1.load_reg] = c1.load_val; c1.load_reg = 0; }
    for (int r = 1; r < 32 && !msg[0]; r++) {
        if (r == 26 || r == 27) continue;                     /* k0, k1 : noyau */
        int must = ((g->f->out >> r) & 1) || c1.r[r] == c0.r[r] || r == 29 || r == 31;
        if (must && c->r[r] != c1.r[r]) snprintf(msg, sizeof msg, "registre %d : %08x au lieu de %08x", r, c->r[r], c1.r[r]);
    }
    if (!msg[0] && c->pc != c1.pc) snprintf(msg, sizeof msg, "retour %08x au lieu de %08x", c->pc, c1.pc);
    if (!msg[0] && (io_err || iopos != nio)) snprintf(msg, sizeof msg, "accès au matériel différents (%d/%d rejoués)", iopos, nio);
    if (!msg[0] && memcmp(&P->gte, &g1, sizeof g1)) snprintf(msg, sizeof msg, "état du GTE différent");
    if (!msg[0]) {
        u32 dead_lo = 0, dead_hi = 0, sp_p = sp0 & 0x1fffffff;
        if (sp_p < 0x800000) { dead_hi = sp_p & (RAM_SIZE - 1); dead_lo = dead_hi > 0x4000 ? dead_hi - 0x4000 : 0; }
        for (u32 a = 0; a < RAM_SIZE; a += 4096) {
            if (!memcmp(P->ram + a, snap1 + a, 4096)) continue;
            for (u32 b = a; b < a + 4096; b++)
                if (P->ram[b] != snap1[b] && !(b >= dead_lo && b < dead_hi)) {
                    snprintf(msg, sizeof msg, "RAM %08x : %02x au lieu de %02x", 0x80000000u | b, P->ram[b], snap1[b]); break;
                }
            if (msg[0]) break;
        }
        if (!msg[0] && (sp_p & 0xfffffc00) != 0x1f800000 && memcmp(P->scratch, scr1, 1024)) snprintf(msg, sizeof msg, "scratchpad différent");
    }
    if (msg[0]) {                                 /* l'origine fait foi */
        report(g, msg);
        *c = c1; P->gte = g1; memcpy(P->ram, snap1, RAM_SIZE); memcpy(P->scratch, scr1, 1024);
    } else g->ok++;
}

/* ------------------------------------------------------------------ couverture (--couverture liste résultat) :
 * combien de fois chaque fonction de la liste (programme, adresse, mots, crc, nom ; tools/fonctions.py tout) a été
 * appelée avec exactement son code d'origine en mémoire. Sert à choisir et vérifier les fonctions à réécrire. */
typedef struct { u32 addr, n, crc; char prog[12], name[40]; u64 calls; } Cover;
static Cover *cov; static int ncov; static int *covh; static u32 covmask; static u8 covbits[8192];
int game_covering;
void game_cover_load(const char *path) {
    FILE *f = fopen(path, "r"); if (!f) { fprintf(stderr, "couverture : %s illisible\n", path); return; }
    char l[256]; int cap = 0;
    while (fgets(l, sizeof l, f)) {
        Cover c = { 0 };
        if (sscanf(l, "%11s %x %u %x %39s", c.prog, &c.addr, &c.n, &c.crc, c.name) != 5) continue;
        if (ncov == cap) cov = realloc(cov, (cap = cap ? cap * 2 : 1024) * sizeof *cov);
        cov[ncov++] = c;
    }
    fclose(f);
    u32 n = 64; while (n < (u32)ncov * 4) n <<= 1; covmask = n - 1; covh = malloc(n * sizeof *covh); memset(covh, 0xff, n * sizeof *covh);
    for (int i = 0; i < ncov; i++) {
        u32 h = ((cov[i].addr >> 2) * 2654435761u) & covmask; while (covh[h] >= 0) h = (h + 1) & covmask; covh[h] = i;
        u32 k = (cov[i].addr >> 2) & 0xffff; covbits[k >> 3] |= 1 << (k & 7);
    }
    game_covering = 1;
}
static void cover(u32 pc) {
    u32 k = (pc >> 2) & 0xffff; if (!(covbits[k >> 3] & (1 << (k & 7)))) return;
    const u32 *m = rc_code_ptr(pc); if (!m) return;
    for (u32 h = ((pc >> 2) * 2654435761u) & covmask; covh[h] >= 0; h = (h + 1) & covmask) {
        Cover *c = &cov[covh[h]];
        if (c->addr == pc && crc_mem((const u8 *)m, c->n * 4) == c->crc) c->calls++;
    }
}
void game_cover_save(const char *path) {
    FILE *f = fopen(path, "w"); if (!f) return;
    for (int i = 0; i < ncov; i++) fprintf(f, "%s %08X %u %08X %s %llu\n", cov[i].prog, cov[i].addr, cov[i].n, cov[i].crc, cov[i].name, (unsigned long long)cov[i].calls);
    fclose(f);
}

/* au début d'un bloc (recomp.c) : 1 si une fonction lisible a pris l'appel */
static u8 gbits[8192];                       /* filtre rapide : adresses qui ont peut-être une fonction lisible */
int game_try(u32 pc) {
    if (game_covering && !rc_no_override) cover(pc);
    if (!game_on || rc_no_override) return 0;
    if (!gs) { game_init(); for (int i = 0; i < ngs; i++) { u32 k = (gs[i].f->addr >> 2) & 0xffff; gbits[k >> 3] |= 1 << (k & 7); } }
    u32 k = (pc >> 2) & 0xffff; if (!(gbits[k >> 3] & (1 << (k & 7)))) return 0;
    GState *g = game_find(pc); if (!g) return 0;
    Cpu *c = &P->cpu;
    g->calls++;
    if (game_verify && !g->too_long && g->ok + g->bad < VERIFY_K) { verify(g); return 1; }
    u32 ret = c->r[31];
    g->f->fn();
    finish(g, ret);
    return 1;
}

void game_report(void) {
    if (!gs) game_init();
    int used = 0;
    for (int i = 0; i < ngs; i++) {
        GState *g = &gs[i];
        if (g->calls) used++;
        if (game_verify)
            fprintf(stderr, "  %-28s %08x  appels %8llu  vérifiés %3llu  écarts %llu%s  origine %.0f instr./appel (déclaré %u)\n", g->f->name, g->f->addr,
                    (unsigned long long)g->calls, (unsigned long long)g->ok, (unsigned long long)g->bad, g->too_long ? "  (trop longue)" : "",
                    g->orig_n ? (double)g->orig_ins / g->orig_n : 0.0, g->f->cost);
    }
    fprintf(stderr, "fonctions lisibles : %d, appelées : %d\n", ngs, used);
}
