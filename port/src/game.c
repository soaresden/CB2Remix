/* Décompilation lisible : branchement des fonctions de src/game/ et vérification (--verifier).
 *
 * Vérification d'un appel (les K premiers de chaque fonction) :
 *   1. état d'entrée gardé (registres, GTE, RAM, scratchpad) ;
 *   2. code d'origine exécuté d'un bloc (sans interruption), accès au matériel exécutés et notés ;
 *   3. retour à l'état d'entrée (le matériel, lui, garde ce que l'origine lui a fait) ;
 *   4. version lisible exécutée de même, accès au matériel rejoués depuis la note (lectures : mêmes valeurs ;
 *      écritures : comparées, pas refaites) ;
 *   5. comparaison : registres de sortie déclarés, S0..S7, FP, SP, GP, adresse de retour, GTE, RAM et scratchpad (sauf
 *      la pile morte sous SP d'entrée et les registres sauvés par le BIOS). En cas d'écart, l'état produit par
 *      l'origine est remis et l'écart est noté. */
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>

extern const GameFn *const game_tables[];     /* src/game/liste.c */
int game_on = 1, game_verify, rc_atomic, rc_no_override;
/* --verifier-seulement : noms (séparés par des virgules) des seules fonctions à vérifier ; les autres tournent en
 * version lisible sans vérification. Sert à vérifier les fonctions appelées seulement pendant l'appel vérifié d'une
 * autre (là, tout le code appelé est celui d'origine) : verifier.sh fait une 2e passe pour elles. */
const char *game_verify_only;
#define MAGIC_RET 0xFFFFFFF0u                 /* adresse de retour des appels faits depuis le C */

/* ------------------------------------------------------------------ table */
/* appels « origine trop longue » (plus de 20 millions de blocs : attente du CD, de la VSync…) : chacun est laissé au
 * code d'origine sans être vérifié ; après TOO_LONG_MAX, la fonction n'est plus vérifiée du tout */
#define TOO_LONG_MAX 3
typedef struct { const GameFn *f; u64 calls, ok, bad, orig_ins, orig_n; int io_bad, too_long, noverif; u8 *seen; } GState;
/* couverture : instructions de la fonction d'origine exécutées pendant ses appels vérifiés (seen[i] = mot i). Une
 * branche jamais prise pendant le parcours de test n'est pas vérifiée : « couvert » le dit. */
static GState *cov_g;
static void cov_mark(u32 pc) {
    GState *g = cov_g; u32 a = g->f->addr;
    if (pc < a || pc >= a + 4 * g->f->nwords) return;
    const u32 *m = rc_code_ptr(pc); if (!m) return;
    for (u32 i = (pc - a) >> 2, k = 0; i < g->f->nwords && k < RC_MAXB; i++, k++, m++) {
        g->seen[i] = 1;
        if (rc_is_branch(*m)) { if (i + 1 < g->f->nwords) g->seen[i + 1] = 1; break; }
        if (rc_is_term(*m)) break;
    }
}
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
        if (game_verify_only) {
            const char *p = game_verify_only; size_t l = strlen(f->name); gs[k].noverif = 1;
            while (p && *p) { if (!strncmp(p, f->name, l) && (p[l] == ',' || !p[l])) { gs[k].noverif = 0; break; } p = strchr(p, ','); if (p) p++; }
        }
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
/* VBlank pris pendant un appel fait depuis le C lisible (code d'origine appelé qui attend la VSync, le lecteur…) : la
 * boucle de l'exe (main.c) ne reprend la main qu'à la fin de la fonction lisible ; elle passe donc ce crochet, qui fait
 * son travail d'une image (affichage, son, manette, cadence ; en test : boutons programmés, captures, compteur
 * d'images), pour que tout suive les VBlank du jeu comme avec le code d'origine. Jamais pendant une vérification. */
void (*game_vblank_hook)(void);
static inline void vblank_check(void) {
    if (P->frame_done && game_vblank_hook && !rc_atomic) { P->frame_done = 0; game_vblank_hook(); }
}
/* lecture du matériel par le C lisible (hors vérification) : le temps avance un peu et le matériel avec, pour qu'une
 * boucle d'attente (fin d'un DMA, réponse du lecteur…) finisse comme dans le code d'origine */
int game_in_c;
const char *volatile game_cur;            /* fonction lisible en cours (nom), 0 : code d'origine */
u32 rc_io_read(u32 a, int size) {
    if (game_in_c && !rc_io_mode && !rc_atomic) { P->cpu.cycles += 4 * (u64)cpu_cyc; hw_tick(); vblank_check(); }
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
/* version lisible en cours de vérification : budget de blocs, au-delà (boucle sur un matériel qui ne répond pas comme
 * à l'origine…) on revient à verify() et l'appel compte comme un écart */
static jmp_buf vjmp; static u64 vbudget;
static inline void replay_tick(void) { if (rc_io_mode == 2 && vbudget-- == 0) longjmp(vjmp, 1); }
static void run_until(u32 ret, u32 sp, u64 budget, int *over) {
    Cpu *c = &P->cpu;
    while (!(c->pc == ret && c->r[29] == sp)) {
        if (budget-- == 0) { if (over) *over = 1; return; }
        cpu_block();
        if (!rc_atomic) hw_tick();
    }
}
/* ra = 0 : adresse de retour magique ; sinon celle du code d'origine (jal + 8), pour les fonctions qui la rangent en
 * RAM : l'appel se termine quand le processeur y revient avec la pile d'avant l'appel */
u32 game_call_ra(u32 ra, u32 fn, int n, u32 a0, u32 a1, u32 a2, u32 a3) {
    Cpu *c = &P->cpu;
    if (n > 0) c->r[4] = a0;
    if (n > 1) c->r[5] = a1;
    if (n > 2) c->r[6] = a2;
    if (n > 3) c->r[7] = a3;
    u32 ret = ra ? ra : MAGIC_RET;
    c->r[31] = ret; c->pc = fn; c->next_pc = fn + 4;
    u32 sp = c->r[29];
    int inc = game_in_c; game_in_c = 0;          /* code d'origine : le matériel avance entre les blocs */
    if (ra) while (!(c->pc == ret && c->r[29] == sp)) { replay_tick(); cpu_block(); if (!rc_atomic) { hw_tick(); vblank_check(); } }
    else while (c->pc != MAGIC_RET) { replay_tick(); cpu_block(); if (!rc_atomic) { hw_tick(); vblank_check(); } }
    game_in_c = inc;
    if (c->r[29] != sp) fprintf(stderr, "game_call %08x : pile déplacée (%08x -> %08x)\n", fn, sp, c->r[29]);
    return c->r[2];
}
u32 game_call(u32 fn, int n, u32 a0, u32 a1, u32 a2, u32 a3) { return game_call_ra(0, fn, n, a0, a1, a2, a3); }
/* instruction syscall (a0 = numéro : 1 EnterCriticalSection, 2 ExitCriticalSection…) : le gestionnaire du BIOS revient
 * à l'adresse qui suit, ici l'adresse de retour magique */
u32 game_syscall(u32 a0) {
    Cpu *c = &P->cpu;
    c->r[4] = a0;
    c->cur_pc = MAGIC_RET - 4; cpu_exception(EXC_SYS, 0);
    int inc = game_in_c; game_in_c = 0;
    while (c->pc != MAGIC_RET) { replay_tick(); cpu_block(); if (!rc_atomic) { hw_tick(); vblank_check(); } }
    game_in_c = inc;
    return c->r[2];
}
/* fin d'un appel lisible : retour, et temps du code d'origine (coût déclaré = instructions d'origine par appel, appelées
 * comprises). Les appelées faites en code d'origine (et les lectures du matériel) ont déjà fait avancer le temps
 * depuis cy0 : seul le reste est ajouté. */
static void finish(GState *g, u32 ret, u64 cy0) {
    Cpu *c = &P->cpu;
    c->r[31] = ret; c->pc = ret; c->next_pc = ret + 4;
    u64 want = (u64)(g->f->cost ? g->f->cost : g->f->nwords) * cpu_cyc, done = c->cycles - cy0;
    if (done < want) c->cycles += want - done;
}

/* ------------------------------------------------------------------ vérification */
#define VERIFY_K 40
static u8 *snap0, *snap1; static u8 scr0[1024], scr1[1024];
static void report(GState *g, const char *what) {
    if (g->bad++ < 3) fprintf(stderr, "LISIBLE %s (%08x) appel %llu : %s\n", g->f->name, g->f->addr, (unsigned long long)g->calls, what);
}
/* GTE comparé comme le programme peut le lire : VZ0..VZ2 et IR0..IR3 sur 16 bits signés, OTZ et SZ0..SZ3 sur 16 bits
 * (la moitié haute d'un lwc2 dans VZ, souvent un reste de pile, n'est jamais visible) */
static int gte_same(const Gte *a, const Gte *b) {
    Gte x = *a, y = *b;
    static const int s16r[] = { 1, 3, 5, 8, 9, 10, 11 }, u16r[] = { 7, 16, 17, 18, 19 };
    for (int i = 0; i < 7; i++) { x.d[s16r[i]] = (u32)(s32)(s16)x.d[s16r[i]]; y.d[s16r[i]] = (u32)(s32)(s16)y.d[s16r[i]]; }
    for (int i = 0; i < 5; i++) { x.d[u16r[i]] &= 0xffff; y.d[u16r[i]] &= 0xffff; }
    return !memcmp(&x, &y, sizeof x);
}
static void verify(GState *g) {
    Cpu *c = &P->cpu;
    if (!snap0) { snap0 = malloc(RAM_SIZE); snap1 = malloc(RAM_SIZE); }
    Cpu c0 = *c; Gte g0 = P->gte; u32 ret = c->r[31], sp0 = c->r[29];
    memcpy(snap0, P->ram, RAM_SIZE); memcpy(scr0, P->scratch, 1024);
    /* 1. code d'origine, d'un bloc */
    int over = 0; nio = 0; ndma = 0; io_err = 0;
    rc_atomic = 1; rc_no_override++; rc_io_mode = 1;
    if (!g->seen) g->seen = calloc(g->f->nwords, 1);
    cov_g = g;
    run_until(ret, sp0, 20000000, &over);
    cov_g = 0;
    rc_io_mode = 0; rc_no_override--; rc_atomic = 0;
    if (over) {                                   /* trop long (attente ?) : on laisse l'origine finir normalement ; */
        g->too_long++;                            /* cet appel n'est pas vérifié (abandon après TOO_LONG_MAX) */
        fprintf(stderr, "LISIBLE %s : origine trop longue, appel pas vérifié%s\n", g->f->name,
                g->too_long >= TOO_LONG_MAX ? " (abandon)" : "");
        return;
    }
    Cpu c1 = *c; Gte g1 = P->gte;
    memcpy(snap1, P->ram, RAM_SIZE); memcpy(scr1, P->scratch, 1024);
    g->orig_ins += (c1.cycles - c0.cycles) / (cpu_cyc ? cpu_cyc : 1); g->orig_n++;
    /* 2. retour à l'entrée, version lisible avec le matériel rejoué */
    *c = c0; P->gte = g0; memcpy(P->ram, snap0, RAM_SIZE); memcpy(P->scratch, scr0, 1024);
    int nov = rc_no_override;
    rc_atomic = 1; rc_no_override++; rc_io_mode = 2; iopos = 0; vbudget = 20000000;
    if (setjmp(vjmp)) {
        rc_io_mode = 0; rc_no_override = nov; rc_atomic = 0;
        report(g, "version lisible trop longue (boucle ?)");
        *c = c1; P->gte = g1; memcpy(P->ram, snap1, RAM_SIZE); memcpy(P->scratch, scr1, 1024);
        return;
    }
    u64 cy0 = c->cycles;
    g->f->fn();
    rc_io_mode = 0; rc_no_override--; rc_atomic = 0;
    finish(g, ret, cy0);
    /* 3. comparaison */
    char msg[200] = "";
    if (c1.load_reg) { c1.r[c1.load_reg] = c1.load_val; c1.load_reg = 0; }
    for (int r = 1; r < 32 && !msg[0]; r++) {
        if (r == 26 || r == 27) continue;                     /* k0, k1 : noyau */
        /* registres temporaires (at, v0, v1, a0..a3, t0..t9 : perdus à chaque appel pour le compilateur) : comparés
         * seulement s'ils sont déclarés en sortie ; les autres (s0..s8, gp) : rendus intacts s'ils l'étaient */
        int temp = r <= 15 || r == 24 || r == 25;
        int must = ((g->f->out >> r) & 1) || (!temp && c1.r[r] == c0.r[r]) || r == 29 || r == 31;
        if (must && c->r[r] != c1.r[r]) snprintf(msg, sizeof msg, "registre %d : %08x au lieu de %08x", r, c->r[r], c1.r[r]);
    }
    if (!msg[0] && c->pc != c1.pc) snprintf(msg, sizeof msg, "retour %08x au lieu de %08x", c->pc, c1.pc);
    if (!msg[0] && (io_err || iopos != nio)) snprintf(msg, sizeof msg, "accès au matériel différents (%d/%d rejoués)", iopos, nio);
    if (!msg[0] && !gte_same(&P->gte, &g1)) snprintf(msg, sizeof msg, "état du GTE différent");
    if (!msg[0]) {
        u32 dead_lo = 0, dead_hi = 0, sp_p = sp0 & 0x1fffffff;
        if (sp_p < 0x800000) { dead_hi = sp_p & (RAM_SIZE - 1); dead_lo = dead_hi > 0x4000 ? dead_hi - 0x4000 : 0; }
        /* registres sauvés par le BIOS à chaque exception (appel système, interruption) dans le bloc du fil courant
         * (TCB : *(*(0x108)), 0xC0 octets) : réécrits à la suivante, jamais relus ; le C lisible n'a pas les mêmes
         * registres de travail que l'origine au moment de l'appel système */
        u32 tcb = rd32(rd32(0x80000108u)) & (RAM_SIZE - 1);
        for (u32 a = 0; a < RAM_SIZE; a += 4096) {
            if (!memcmp(P->ram + a, snap1 + a, 4096)) continue;
            for (u32 b = a; b < a + 4096; b++)
                if (P->ram[b] != snap1[b] && !(b >= dead_lo && b < dead_hi) && !(b >= tcb && b < tcb + 0xC0)) {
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
    if (cov_g) cov_mark(pc);
    if (game_covering && !rc_no_override) cover(pc);
    if (!game_on || rc_no_override) return 0;
    if (!gs) { game_init(); for (int i = 0; i < ngs; i++) { u32 k = (gs[i].f->addr >> 2) & 0xffff; gbits[k >> 3] |= 1 << (k & 7); } }
    u32 k = (pc >> 2) & 0xffff; if (!(gbits[k >> 3] & (1 << (k & 7)))) return 0;
    GState *g = game_find(pc); if (!g) return 0;
    Cpu *c = &P->cpu;
    g->calls++;
    /* appels vérifiés : les VERIFY_K premiers, puis un sur 64 (jusqu'à 3 VERIFY_K) pour voir d'autres situations */
    if (game_verify && !g->noverif && g->too_long < TOO_LONG_MAX &&
        (g->ok + g->bad < VERIFY_K || (g->calls % 64 == 0 && g->ok + g->bad < 3 * VERIFY_K))) { verify(g); return 1; }
    u32 ret = c->r[31];
    int inc = game_in_c; game_in_c = 1;
    u64 cy0 = c->cycles;
    const char *cur = game_cur; game_cur = g->f->name;   /* pour le journal de la fenêtre (blocage) */
    g->f->fn();
    game_cur = cur;
    game_in_c = inc;
    finish(g, ret, cy0);
    return 1;
}

void game_report(void) {
    if (!gs) game_init();
    int used = 0;
    for (int i = 0; i < ngs; i++) {
        GState *g = &gs[i];
        if (g->calls) used++;
        if (game_verify && !g->noverif) {
            u32 nseen = 0; if (g->seen) for (u32 k = 0; k < g->f->nwords; k++) nseen += g->seen[k];
            fprintf(stderr, "  %-28s %08x  appels %8llu  vérifiés %3llu  écarts %llu%s  origine %.0f instr./appel (déclaré %u)  couvert %u%%\n", g->f->name, g->f->addr,
                    (unsigned long long)g->calls, (unsigned long long)g->ok, (unsigned long long)g->bad, g->too_long >= TOO_LONG_MAX ? "  (trop longue)" : "",
                    g->orig_n ? (double)g->orig_ins / g->orig_n : 0.0, g->f->cost, nseen * 100 / g->f->nwords);
            if (g->too_long && g->too_long < TOO_LONG_MAX)
                fprintf(stderr, "    %d appel(s) trop long(s), pas vérifié(s)\n", g->too_long);
        }
    }
    fprintf(stderr, "fonctions lisibles : %d, appelées : %d\n", ngs, used);
}
