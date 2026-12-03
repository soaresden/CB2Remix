/* Généré par tools/copies.py depuis sbc2_c.c (overlay SBC2 -> BP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay BP.BIN (autre programme de course, chargé à 0x8005AEA8 comme SBC1) : matrices du rider, tableau de bord
 * (chronos, flèche de direction, compteurs clignotants) et contrôle du rider en l'air. */
#include "../game.h"

/* --- fonctions de l'overlay (dessin du tableau de bord) */
#define BP_SCORE_OF_COURSE 0x8005F434u  /* convertit le total des figures en score selon la piste */
#define BP_HUD_MODE_LABEL  0x80074A78u  /* affiche l'intitulé du mode (écran, x, y, mode) */
#define BP_HUD_COUNTER     0x80074C88u  /* compteur des passages (écran, n) */
#define BP_HUD_TIME_BIG    0x80075DB0u  /* affiche le temps courant en grand */
#define BP_HUD_TIME_SMALL  0x80076530u  /* affiche un temps intermédiaire */
#define BP_HUD_TOTAL       0x800766A0u  /* affiche un total (écran, x, y, valeur ; couleur) */
#define BP_HUD_GAUGE       0x80076ABCu  /* jauge du tableau de bord */
#define BP_DRAW_TEXT       0x80093A5Cu  /* écrit un texte (table d'ordre, police, texte, x ; y, …) */
#define SHADOW_TEXT     0x8009EE48u   /* texte du chrono vide */
#define HUD_GAUGES      0x8009FE18u   /* pointeur : jauges du tableau de bord (+4 n : par palier, +12, +48) */
#define HUD_SPRITE_A    0x800A0038u   /* s32 : numéro du premier sprite du tableau de bord */
#define BP_COURSE     0x800A006Cu   /* u32 : description de la course (+20 s16 numéro de piste) */

/* table d'ordre de l'écran scr (GsOT : +4 début), entrée k */
static u32 ot_entry(u32 scr, u32 k) { return rd32(scr + 4) + 4 * k; }

/* ------------------------------------------------------------------ tableau de bord de la course */

/* somme des points (+20) de n figures de 52 octets */
static u32 tricks_total(u32 list, s32 n) {
    u32 s = 0;
    for (s32 k = 0; k < n; k++) s += rd32(list + 52 * (u32)k + 20);
    return s;
}

/* 0x8006AD34 : tableau de bord de la course : temps (times : n temps de passage cumulés), total des figures
 * (list, nlist), selon mode (0 : course ; 2, 3, 4 : épreuves à points ; -1, 1, 5 : rien) ; puis jauge et compteur.
 * Même chose que sbc1_drawRaceHud, sans le total des figures en mode course. */
static void bp_drawRaceHud(u32 scr, u32 times, s32 n, u32 list, s32 nlist, s32 x, s32 y, s32 mode, u32 extra) {
    s32 last = n < 4 ? n : 3;
    if (mode == 2 || mode == 3 || mode == 4) {
        u32 score;
        if (mode == 2) score = extra;
        else if (mode == 3) score = tricks_total(list, nlist);
        else score = CALL4(BP_SCORE_OF_COURSE, (u32)(s32)rds16(rd32(BP_COURSE) + 20), tricks_total(list, nlist),
                           rd32(times + 4 * (u32)last) - rd32(times), extra);
        wr32(SP + 16, (u32)-1);
        CALL4(BP_HUD_TOTAL, scr, (u32)(x - 152 - 8), (u32)(y - 47), score);
        CALL4(BP_HUD_MODE_LABEL, scr, (u32)(x - 152), (u32)(y - 60), (u32)mode);
    } else if (mode != -1 && mode != 1 && mode != 5) {
        CALL4(BP_HUD_TIME_BIG, scr, (u32)(x - 118), (u32)(y - 100), rd32(times + 4 * (u32)last) - rd32(times));
        s32 tx = -124, ty = -87;
        for (int k = 0; k < 3; k++, times += 4, ty += 9) {
            if (k < last || n >= 4)
                CALL4(BP_HUD_TIME_SMALL, scr, (u32)tx, (u32)ty, rd32(times + 4) - rd32(times));
            else {                                  /* passage pas encore atteint : chrono vide */
                wr32(SP + 16, (u32)ty);
                wr32(SP + 20, 0);
                CALL4(BP_DRAW_TEXT, ot_entry(scr, 3), rd32(HUD_SPRITE_A), SHADOW_TEXT, (u32)tx);
            }
        }
        CALL4(BP_HUD_MODE_LABEL, scr, (u32)-152, (u32)ty, (u32)mode);
    }
    if (mode != -1) {
        s32 g = last - 1;
        if (g < 0) g = 0;
        u32 gauges = rd32(HUD_GAUGES);
        wr32(SP + 16, rd32(gauges + 4 * (u32)g));
        wr32(SP + 20, rd32(gauges + 48));
        CALL4(BP_HUD_GAUGE, scr, 84, (u32)-99, rd32(gauges + 12));
        CALL2(BP_HUD_COUNTER, scr, (u32)n);
    }
}
static void bp_drawRaceHud_(void) {
    s32 nlist = (s32)game_arg(4), x = (s32)game_arg(5), y = (s32)game_arg(6), mode = (s32)game_arg(7);
    u32 extra = game_arg(8);
    SP -= 80;
    bp_drawRaceHud(A0, A1, (s32)A2, A3, nlist, x, y, mode, extra);
    SP += 80;
}

const GameFn game_bp_de_sbc2_c[] = {
    { 0x8006AD34, 181, 0x8FEC2E53, bp_drawRaceHud_,      "bp_drawRaceHud",      0,      50 },
    { 0 } };
