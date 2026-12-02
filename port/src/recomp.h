/* Recompilation MIPS -> C : ce que voit le code généré (build/gen/rc_NNN.c, fabriqué sur la machine du joueur depuis son
 * disque, jamais dans le dépôt). Chaque bloc du jeu devient une fonction C qui fait exactement ce que ferait
 * l'interpréteur par blocs (cpu.c) : mêmes registres, même mémoire, mêmes cycles. */
#ifndef RECOMP_H
#define RECOMP_H
#include "psx.h"

typedef struct { u32 pc, n; const u32 *w; void (*fn)(Cpu *); } RBlock;   /* adresse, mots d'origine, code traduit */

/* accès mémoire : RAM en direct (miroirs compris), le reste par le bus */
static inline u8 *rc_ram(u32 a) {
    u32 p = a & 0x1fffffff;
    return (((0x31u >> (a >> 29)) & 1) && p < 0x00800000) ? P->ram + (p & (RAM_SIZE - 1)) : 0;
}
static inline u32 LW(u32 a) { u8 *m = rc_ram(a); return m ? *(u32 *)m : mem_read32(a); }
static inline u16 LH(u32 a) { u8 *m = rc_ram(a); return m ? *(u16 *)m : mem_read16(a); }
static inline u8  LB(u32 a) { u8 *m = rc_ram(a); return m ? *m : mem_read8(a); }
#define ISOL (P->cpu.cop0[C0_SR] & 0x10000)
static inline void SW(u32 a, u32 v) { u8 *m = rc_ram(a); if (m) { if (!ISOL) *(u32 *)m = v; } else mem_write32(a, v); }
static inline void SH(u32 a, u16 v) { u8 *m = rc_ram(a); if (m) { if (!ISOL) *(u16 *)m = v; } else mem_write16(a, v); }
static inline void SB(u32 a, u8 v)  { u8 *m = rc_ram(a); if (m) { if (!ISOL) *m = v; } else mem_write8(a, v); }

void rc_exc(Cpu *c, int code, u32 pc, int bd);   /* exception levée par l'instruction à pc (bd : dans un délai) */
#define CY(n) (c->cycles += (u64)(n) * cpu_cyc)

#endif
