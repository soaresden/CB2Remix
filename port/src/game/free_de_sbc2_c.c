/* Généré par tools/copies.py depuis sbc2_c.c (overlay SBC2 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay FREE.BIN (autre programme de course, chargé à 0x8005AEA8 comme SBC1) : matrices du rider, tableau de bord
 * (chronos, flèche de direction, compteurs clignotants) et contrôle du rider en l'air. */
#include "../game.h"
#define FREE_HUD_NUMBER      0x80077A00u  /* nombre à deux chiffres (table d'ordre, n, a2, x ; nombre de chiffres) */
#define FREE_HUD_ANIM_ICON   0x80078FC0u  /* icône animée (écran, x, y, a3 ; image) */
#define FREE_DRAW_PRIMS_E078 0x8007E1E0u  /* dessin dans la table d'ordre (primitives prises à GS_PACKET_P) */
#define FREE_DRAW_PRIMS_1D14 0x8008D004u

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */

/* table d'ordre de l'écran scr (GsOT : +4 début), entrée k */
static u32 ot_entry(u32 scr, u32 k) { return rd32(scr + 4) + 4 * k; }

/* 0x8006BBD4 : affiche un temps en millièmes sous forme de secondes (99 au plus), à x - 120, sur deux chiffres */
static void free_drawSeconds(u32 scr, u32 ms, u32 a2, u32 x) {
    u32 s = ms / 1000;
    if (s >= 100) s = 99;
    wr32(SP + 16, 2);
    CALL4(FREE_HUD_NUMBER, ot_entry(scr, 3), s, a2, x - 120);
}
static void free_drawSeconds_(void) { SP -= 32; free_drawSeconds(A0, A1, A2, A3); SP += 32; }

/* 0x8006CC48 : dessin dans l'entrée 3 de la table d'ordre (a, b, c, d) */
static void free_drawPrimsE078(u32 scr, u32 a, u32 b, u32 c, u32 d) {
    wr32(SP + 16, c);
    wr32(SP + 20, d);
    wr32(GS_PACKET_P, CALL4(FREE_DRAW_PRIMS_E078, ot_entry(scr, 3), rd32(GS_PACKET_P), a, b));
}
static void free_drawPrimsE078_(void) {
    u32 arg4 = game_arg(4);
    SP -= 32; free_drawPrimsE078(A0, A1, A2, A3, arg4); SP += 32;
}

/* 0x8006CC98 : dessin au début de la table d'ordre (a, b) */
static void free_drawPrims1D14(u32 scr, u32 a, u32 b) {
    wr32(GS_PACKET_P, CALL4(FREE_DRAW_PRIMS_1D14, rd32(scr + 4), rd32(GS_PACKET_P), a, b));
}
static void free_drawPrims1D14_(void) { SP -= 24; free_drawPrims1D14(A0, A1, A2); SP += 24; }

/* 0x8006D274 : icône animée en bas à gauche (-152, 104) : *cnt tourne sur 48 images (augmente si step == 0),
 * 8 images de 6 */
static void free_animIcon(u32 scr, u32 cnt, u32 frozen, u32 a3) {
    s32 n = rds32(cnt);
    if (frozen == 0) n++;
    n %= 48;
    wr32(SP + 16, (u32)(n / 6));
    CALL4(FREE_HUD_ANIM_ICON, scr, (u32)-152, 104, a3);
    wr32(cnt, (u32)n);
}
static void free_animIcon_(void) { SP -= 40; free_animIcon(A0, A1, A2, A3); SP += 40; }

const GameFn game_free_de_sbc2_c[] = {
    { 0x8006BBD4,  21, 0xD91ECE8C, free_drawSeconds_,      "free_drawSeconds",      0,      246 },
    { 0x8006CC48,  20, 0x62F712DD, free_drawPrimsE078_,    "free_drawPrimsE078",    0,      59 },
    { 0x8006CC98,  15, 0xAA80CA16, free_drawPrims1D14_,    "free_drawPrims1D14",    0,      62 },
    { 0x8006D274,  36, 0x7A559C01, free_animIcon_,         "free_animIcon",         0,      230 },
    { 0 } };
