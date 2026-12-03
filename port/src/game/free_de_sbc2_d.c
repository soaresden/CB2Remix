/* Généré par tools/copies.py depuis sbc2_d.c (overlay SBC2 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay FREE.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : affichage du tableau de
 * bord (sprites de l'interface, chiffres, temps, jauge), et quelques routines de la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). */
#include "../game.h"
#define HUD_SPRT        0x800A2F98u   /* u32 : modèles de SPRT de l'interface (20 octets chacun) */
#define HUD_MODE        0x800A2F9Cu   /* u32 : modèles de DR_MODE de l'interface (12 octets chacun) */
#define DIGIT_SPRT      0x800A2FA0u   /* u32 : SPRT des chiffres (u du chiffre 0 ; u += chiffre * largeur) */
#define DIGIT_MODE      0x800A2FA4u   /* u32 : DR_MODE des chiffres */
#define DIGIT_DIM       0x800A2FA8u   /* u32 : s16[] : pas entre deux chiffres, tailles de la jauge… */
#define HUD_FONT        0x800A3FB8u   /* u32 : police du texte de l'interface */

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define FREE_PRINT       0x800942E4u  /* écrit un texte (entrée de table d'ordre, police, texte, x, y, 0) */
#define FREE_ADD_SPRT    0x80095148u  /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define FREE_ADD_MODE    0x800951CCu  /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */


/* entrée 3 de la table d'ordre du GsOT ot (celle de l'interface) */
static u32 hud_entry(u32 ot) { return rd32(ot + 4) + 12; }
static u32 hud_sprt(int i) { return rd32(HUD_SPRT) + 20 * i; }
static u32 hud_mode(int i) { return rd32(HUD_MODE) + 12 * i; }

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
            CALL2(FREE_ADD_SPRT, e, spr);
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

/* 0x80076D20 : place le sprite 0 en (x, y) et l'affiche dans l'entrée e */
static void free_hud_draw_at(u32 e, u32 x, u32 y) {
    SP -= 24;
    u32 s = hud_sprt(0);
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    CALL2(FREE_ADD_SPRT, e, s);
    CALL2(FREE_ADD_MODE, e, hud_mode(0));
    SP += 24;
}

/* 0x80077A00 : nombre avec le 2e sprite des chiffres, en (x - 24, y), sur width places (5e argument ; < 0 : 16
 * places, sans avancer sur les places vides) ; renvoie le nombre de places occupées */
static u32 free_draw_number(u32 e, s32 value, u32 x, u32 y, s32 width) {
    SP -= 80;
    s32 blank = width;
    if (width < 0) { blank = -1; width = 16; }
    u32 n = draw_number(e, rd32(DIGIT_SPRT) + 20, x - 24, y, value, width, -1, blank,
                        rds16(rd32(DIGIT_DIM) + 4));
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE) + 12);
    SP += 80;
    return n;
}

/* 0x80077BBC : nombre de 3 chiffres en rouge (couleur 128, 64, 64 le temps de l'affichage) ; renvoie le nombre de
 * places occupées */
static u32 free_draw_number3_red(u32 e, s32 value, u32 x, u32 y) {
    SP -= 80;
    u32 s = rd32(DIGIT_SPRT);
    wr8(s + 4, 128); wr8(s + 5, 64); wr8(s + 6, 64);
    u32 n = draw_number(e, s, x, y, value, 3, -1, 3, rds16(rd32(DIGIT_DIM)));
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE));
    wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
    SP += 80;
    return n;
}

/* 0x800781C4 : temps (ms) en chiffres : M:SS.mmm (le deux-points et le point sont les glyphes 10 et 11), en vert
 * pâle (96, 128, 96), en (x, y - 4) */
static void free_draw_time(u32 ot, u32 x, u32 y, u32 ms) {
    SP -= 104;
    u32 e = hud_entry(ot), s = rd32(DIGIT_SPRT);
    s32 step = rds16(rd32(DIGIT_DIM));
    wr8(s + 4, 96); wr8(s + 5, 128); wr8(s + 6, 96);
    u8 u = rd8(s + 12);
    u8 usep = (u8)(u + rds16(s + 16) * 10);          /* glyphes après le 9 : « : » puis « . » */
    y -= 4;
    draw_number(e, s, x, y, (s32)(ms / 60000 % 10), 1, -1, 1, step);
    x += step;
    wr8(s + 12, usep);
    draw_number(e, s, x, y, 0, 1, -1, 1, step);
    x += step;
    wr8(s + 12, u);
    draw_number(e, s, x, y, (s32)(ms / 1000 % 60), 2, 0, 2, step);
    x += 2 * step;
    wr8(s + 12, usep);
    draw_number(e, s, x, y, 1, 1, -1, 1, step);
    x += step;
    wr8(s + 12, u);
    draw_number(e, s, x, y, (s32)(ms % 1000), 3, 0, 3, step);
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE));
    wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
    SP += 104;
}

/* 0x80078944 : temps (ms) en texte M'SS"mmm écrit avec la police de l'interface en (x, y) */
static void free_draw_time_text(u32 ot, u32 x, u32 y, u32 ms) {
    SP -= 48;
    u32 str = SP + 24, sec = ms / 1000 % 60, m = ms % 1000;
    wr8(str + 0, (u8)('0' + ms / 60000 % 10));
    wr8(str + 1, '\'');
    wr8(str + 2, (u8)('0' + sec / 10));
    wr8(str + 3, (u8)('0' + sec % 10));
    wr8(str + 4, '"');
    wr8(str + 5, (u8)('0' + m / 100));
    wr8(str + 6, (u8)('0' + m / 10 % 10));
    wr8(str + 7, (u8)('0' + m % 10));
    wr8(str + 8, 0);
    wr32(SP + 16, y);
    wr32(SP + 20, 0);
    CALL4(FREE_PRINT, hud_entry(ot), rd32(HUD_FONT), str, x);
    SP += 48;
}

/* 0x80078FC0 : valeur affichée deux fois avec deux sprites de chiffres (14e et 16e modèles : +140, +160) ; layout :
 * dizaines = places du 1er affichage, unités = places du 2nd (< 0 : 16 places sans avance sur les vides) ; une
 * place vide reçoit la valeur elle-même. Le 2nd est décalé de (places * pas, dimensions +30 - +34) */
static void free_draw_value_pair(u32 ot, u32 x, u32 y, s32 layout, s32 value) {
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
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE) + 96);
    SP += 136;
}
static void free_hud_draw_at_(void)       { free_hud_draw_at(A0, A1, A2); }
static void free_draw_number_(void)       { V0 = free_draw_number(A0, (s32)A1, A2, A3, (s32)game_arg(4)); }
static void free_draw_number3_red_(void)  { V0 = free_draw_number3_red(A0, (s32)A1, A2, A3); }
static void free_draw_time_(void)         { free_draw_time(A0, A1, A2, A3); }
static void free_draw_time_text_(void)    { free_draw_time_text(A0, A1, A2, A3); }
static void free_draw_value_pair_(void)   { free_draw_value_pair(A0, A1, A2, (s32)A3, (s32)game_arg(4)); }

const GameFn game_free_de_sbc2_d[] = {
    { 0x80076D20,  19, 0x51B8E947, free_hud_draw_at_,       "free_hud_draw_at",       0,      80 },
    { 0x80077A00, 111, 0xC9EAB565, free_draw_number_,       "free_draw_number",       OUT_V0, 226 },
    { 0x80077BBC, 128, 0x93BBA7AF, free_draw_number3_red_,  "free_draw_number3_red",  OUT_V0, 267 },
    { 0x800781C4, 480, 0xD169123E, free_draw_time_,         "free_draw_time",         0,      773 },
    { 0x80078944,  92, 0xF695C657, free_draw_time_text_,    "free_draw_time_text",    0,      738 },
    { 0x80078FC0, 239, 0x9882CD22, free_draw_value_pair_,   "free_draw_value_pair",   0,      209 },
    { 0 } };
