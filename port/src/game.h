/* Décompilation lisible : fonctions du jeu réécrites en C à la main (dossier src/game).
 *
 * Une fonction lisible remplace celle du jeu à son adresse, seulement si le code en mémoire est exactement celui
 * qu'elle décrit (taille et CRC32 de ses mots, des paramètres entiers : aucune donnée du jeu ici). Une fonction
 * retouchée par le Remix, ou un autre overlay chargé à la même adresse, garde donc le code d'origine traduit.
 *
 * Le C lisible travaille sur la machine du jeu : registres MIPS (A0..A3 à l'entrée, V0 au retour), mémoire par
 * adresses PS1 (rd32, wr16…), appels aux fonctions pas encore réécrites par game_call(). --verifier compare chaque
 * fonction lisible au code d'origine, appel par appel (voir game.c). */
#ifndef GAME_H
#define GAME_H
#include "recomp.h"

typedef struct {
    u32 addr, nwords, crc;               /* fonction d'origine : adresse, taille en mots, CRC32 de ses octets */
    void (*fn)(void);                    /* version lisible (lit A0..A3, écrit V0) */
    const char *name;
    u32 out;                             /* registres de sortie (OUT_V0…) ; les autres : rendus intacts s'ils l'étaient */
    u32 cost;                            /* instructions d'origine par appel, en moyenne (cadence du jeu) */
} GameFn;
#define OUT_V0 (1u << 2)
#define OUT_V1 (1u << 3)
#define OUT_A0 (1u << 4)

#define V0 (P->cpu.r[2])
#define V1 (P->cpu.r[3])
#define A0 (P->cpu.r[4])
#define A1 (P->cpu.r[5])
#define A2 (P->cpu.r[6])
#define A3 (P->cpu.r[7])
#define T0 (P->cpu.r[8])
#define T1 (P->cpu.r[9])
#define T2 (P->cpu.r[10])
#define SP (P->cpu.r[29])
#define RA (P->cpu.r[31])

/* mémoire du jeu (adresses PS1) */
static inline u8  rd8(u32 a)   { return LB(a); }
static inline s8  rds8(u32 a)  { return (s8)LB(a); }
static inline u16 rd16(u32 a)  { return LH(a); }
static inline s16 rds16(u32 a) { return (s16)LH(a); }
static inline u32 rd32(u32 a)  { return LW(a); }
static inline s32 rds32(u32 a) { return (s32)LW(a); }
static inline void wr8(u32 a, u8 v)   { SB(a, v); }
static inline void wr16(u32 a, u16 v) { SH(a, v); }
static inline void wr32(u32 a, u32 v) { SW(a, v); }

/* registre de données du GTE chargé depuis la mémoire, comme lwc2 (l'adresse sert à l'interpolation des images) */
static inline void gte_load(int reg, u32 a) { gte_write_data(reg, rd32(a)); gte_vsrc(reg, a); }

/* appelle une fonction du jeu (version lisible si elle existe, sinon code traduit) ; renvoie V0.
 * n : nombre d'arguments posés dans A0..A3 (les autres registres restent tels quels, comme dans le code d'origine) */
u32 game_call(u32 fn, int n, u32 a0, u32 a1, u32 a2, u32 a3);
#define CALL0(f)             game_call((f), 0, 0, 0, 0, 0)
#define CALL1(f, a)          game_call((f), 1, (a), 0, 0, 0)
#define CALL2(f, a, b)       game_call((f), 2, (a), (b), 0, 0)
#define CALL3(f, a, b, c)    game_call((f), 3, (a), (b), (c), 0)
#define CALL4(f, a, b, c, d) game_call((f), 4, (a), (b), (c), (d))
/* même chose avec l'adresse de retour du code d'origine (adresse du jal + 8) au lieu de l'adresse magique : pour les
 * fonctions qui rangent leur adresse de retour en RAM (InitGeom, découpeurs récursifs…) */
u32 game_call_ra(u32 ra, u32 fn, int n, u32 a0, u32 a1, u32 a2, u32 a3);
#define CALLR0(r, f)             game_call_ra((r), (f), 0, 0, 0, 0, 0)
#define CALLR1(r, f, a)          game_call_ra((r), (f), 1, (a), 0, 0, 0)
#define CALLR2(r, f, a, b)       game_call_ra((r), (f), 2, (a), (b), 0, 0)
#define CALLR3(r, f, a, b, c)    game_call_ra((r), (f), 3, (a), (b), (c), 0)
#define CALLR4(r, f, a, b, c, d) game_call_ra((r), (f), 4, (a), (b), (c), (d))
/* instruction syscall du code d'origine (a0 = numéro) ; renvoie V0 */
u32 game_syscall(u32 a0);
/* registres du coprocesseur 0 (SR = 12 : interruptions) */
#define COP0(n) (P->cpu.cop0[n])
/* argument n (n >= 4) d'un appel : sur la pile de l'appelant, comme le veut le compilateur de Sony */
static inline u32 game_arg(int n) { return rd32(SP + 4 * n); }

#endif
