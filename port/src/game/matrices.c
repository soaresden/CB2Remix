/* Pile de matrices du jeu (exe) : garde et reprend la matrice de rotation et la translation du GTE (registres de
 * contrôle 0 à 7), 20 niveaux au plus. Écrit en assembleur dans le jeu (registres t0..t7, at). */
#include "../game.h"

#define MAT_DEPTH   0x80048CA8u   /* s32 : profondeur en octets (32 par matrice) */
#define MAT_STACK   0x80048CACu   /* 20 x 8 mots */
#define MAT_SAVE_RA 0x80048C9Cu   /* adresse de retour gardée pendant le message d'erreur */
#define S_PUSH_FULL 0x80048F2Cu   /* "Error: Can't push matrix,stack(max 20) is full!" */
#define S_POP_EMPTY 0x80048F5Du   /* "Error: Can't pop matrix,stack is empty!" */
#define PRINTF      0x80044D50u

/* 0x8001FEAC */
static void PushMatrix(void) {
    s32 d = rds32(MAT_DEPTH);
    if (d >= 20 * 32) { wr32(MAT_SAVE_RA, RA); CALL1(PRINTF, S_PUSH_FULL); return; }
    for (int i = 0; i < 8; i++) wr32(MAT_STACK + d + 4 * i, gte_read_ctrl(i));
    wr32(MAT_DEPTH, d + 32);
}

/* 0x8001FF4C */
static void PopMatrix(void) {
    s32 d = rds32(MAT_DEPTH);
    if (d <= 0) { wr32(MAT_SAVE_RA, RA); CALL1(PRINTF, S_POP_EMPTY); return; }
    d -= 32;
    wr32(MAT_DEPTH, d);
    for (int i = 0; i < 8; i++) gte_write_ctrl(i, rd32(MAT_STACK + d + 4 * i));
}

const GameFn game_matrices[] = {
    { 0x8001FEAC, 40, 0xF2A7D26D, PushMatrix, "PushMatrix", 0, 31 },
    { 0x8001FF4C, 40, 0x6A547E52, PopMatrix,  "PopMatrix",  0, 31 },
    { 0 } };
