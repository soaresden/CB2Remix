/* Généré par tools/copies.py depuis sbc2_d.c (overlay SBC2 -> HP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay HP.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : affichage du tableau de
 * bord (sprites de l'interface, chiffres, temps, jauge), et quelques routines de la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). */
#include "../game.h"
#define DIGIT_SPRT      0x8009AE58u   /* u32 : SPRT des chiffres (u du chiffre 0 ; u += chiffre * largeur) */
#define DIGIT_MODE      0x8009AE5Cu   /* u32 : DR_MODE des chiffres */
#define DIGIT_DIM       0x8009AE60u   /* u32 : s16[] : pas entre deux chiffres, tailles de la jauge… */
#define HP_ADD_SPRT    0x8009085Cu  /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define HP_ADD_MODE    0x800908E0u  /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */


/* entrée 3 de la table d'ordre du GsOT ot (celle de l'interface) */
static u32 hud_entry(u32 ot) { return rd32(ot + 4) + 12; }

/* ================================================================== chiffres */

/* découpe value (valeur absolue) en chiffres, poids faible d'abord, au plus width ; au moins un chiffre (0) ; les
 * places restantes jusqu'à width reçoivent pad */
static void split_digits(s16 *d, s32 value, s32 width, s16 pad) {
    s32 n = value < 0 ? (s32)(0u - (u32)value) : value;
    s32 i = 0;
    while (n > 0 && i < width) { d[i++] = (s16)(n % 10); n /= 10; }
    if (i == 0) { i = 1; d[0] = 0; }
    for (; i < width; i++) d[i] = pad;
}

/* affiche les width chiffres de d (poids fort d'abord) avec le sprite spr placé en (x, y) : chaque chiffre décale u
 * de chiffre * largeur ; une place vide (< 0) avance aussi quand blank >= 0. Renvoie le nombre de places occupées */
static u32 draw_digits(u32 e, u32 spr, u32 x, u32 y, const s16 *d, s32 width, s32 blank, s32 step) {
    u32 count = 0;
    wr16(spr + 8, (u16)x); wr16(spr + 10, (u16)y);
    for (s32 i = width - 1; i >= 0; i--) {
        s16 v = d[i];
        if (v >= 0) {
            u8 u = rd8(spr + 12);
            wr8(spr + 12, (u8)(u + rds16(spr + 16) * v));
            CALL2(HP_ADD_SPRT, e, spr);
            wr8(spr + 12, u);
        } else if (blank < 0) continue;
        wr16(spr + 8, (u16)(rd16(spr + 8) + step));
        count++;
    }
    return count;
}

/* nombre complet : découpe puis affiche */
static u32 draw_number(u32 e, u32 spr, u32 x, u32 y, s32 value, s32 width, s16 pad, s32 blank, s32 step) {
    s16 d[32];
    split_digits(d, value, width, pad);
    return draw_digits(e, spr, x, y, d, width, blank, step);
}

/* 0x80076B44 : nombre avec le 2e sprite des chiffres, en (x - 24, y), sur width places (5e argument ; < 0 : 16
 * places, sans avancer sur les places vides) ; renvoie le nombre de places occupées */
static u32 hp_draw_number(u32 e, s32 value, u32 x, u32 y, s32 width) {
    SP -= 80;
    s32 blank = width;
    if (width < 0) { blank = -1; width = 16; }
    u32 n = draw_number(e, rd32(DIGIT_SPRT) + 20, x - 24, y, value, width, -1, blank,
                        rds16(rd32(DIGIT_DIM) + 4));
    CALL2(HP_ADD_MODE, e, rd32(DIGIT_MODE) + 12);
    SP += 80;
    return n;
}

/* 0x80078104 : valeur affichée deux fois avec deux sprites de chiffres (14e et 16e modèles : +140, +160) ; layout :
 * dizaines = places du 1er affichage, unités = places du 2nd (< 0 : 16 places sans avance sur les vides) ; une
 * place vide reçoit la valeur elle-même. Le 2nd est décalé de (places * pas, dimensions +30 - +34) */
static void hp_draw_value_pair(u32 ot, u32 x, u32 y, s32 layout, s32 value) {
    SP -= 136;
    u32 e = hud_entry(ot), dim = rd32(DIGIT_DIM), base = rd32(DIGIT_SPRT);
    s32 step1 = rds16(dim + 28), dy1 = rds16(dim + 30), step2 = rds16(dim + 32), dy2 = rds16(dim + 34);
    s32 w1 = layout / 10, w2 = layout - 10 * w1;
    s32 width = w1, blank = w1; s16 pad = (s16)value;
    if (w1 < 0) { blank = -1; width = 16; pad = -1; }
    draw_number(e, base + 140, x, y, value, width, pad, blank, step1);
    x += (u32)(w1 * step1);
    y += (u32)(dy1 - dy2);
    width = w2; blank = w2; pad = (s16)value;
    if (w2 < 0) { blank = -1; width = 16; pad = -1; }
    draw_number(e, base + 160, x, y, value, width, pad, blank, step2);
    CALL2(HP_ADD_MODE, e, rd32(DIGIT_MODE) + 96);
    SP += 136;
}
static void hp_draw_number_(void)       { V0 = hp_draw_number(A0, (s32)A1, A2, A3, (s32)game_arg(4)); }
static void hp_draw_value_pair_(void)   { hp_draw_value_pair(A0, A1, A2, (s32)A3, (s32)game_arg(4)); }

const GameFn game_hp_de_sbc2_d[] = {
    { 0x80076B44, 111, 0x9E484C9A, hp_draw_number_,       "hp_draw_number",       OUT_V0, 298 },
    { 0x80078104, 239, 0x7A140D15, hp_draw_value_pair_,   "hp_draw_value_pair",   0,      200 },
    { 0 } };
