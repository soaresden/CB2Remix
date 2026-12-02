/* Bibliothèque de calcul 3D de Sony (libgte), telle que liée dans l'exe. */
#include "../game.h"

/* 0x8001FFEC : out = m * v (rotation seule, vecteurs 16 bits) ; m devient la matrice de rotation du GTE ; renvoie out */
static u32 ApplyMatrixSV(u32 m, u32 v, u32 out) {
    for (int i = 0; i < 5; i++) gte_write_ctrl(i, rd32(m + 4 * i));
    gte_load(0, v); gte_load(1, v + 4);
    gte_command(0x4A486012);                       /* MVMVA : rotation de V0, résultat dans IR1..IR3 */
    wr16(out, (u16)gte_read_data(9)); wr16(out + 2, (u16)gte_read_data(10)); wr16(out + 4, (u16)gte_read_data(11));
    return out;
}
static void ApplyMatrixSV_(void) { V0 = ApplyMatrixSV(A0, A1, A2); }

const GameFn game_libgte[] = {
    { 0x8001FFEC, 23, 0xE3D1F6E9, ApplyMatrixSV_, "ApplyMatrixSV", OUT_V0, 23 },
    { 0 } };
