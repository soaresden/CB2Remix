/* Généré par tools/copies.py depuis sbc2_c.c (overlay SBC2 -> HP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay HP.BIN (autre programme de course, chargé à 0x8005AEA8 comme SBC1) : matrices du rider, tableau de bord
 * (chronos, flèche de direction, compteurs clignotants) et contrôle du rider en l'air. */
#include "../game.h"
#define HP_HUD_ANIM_ICON   0x80078104u  /* icône animée (écran, x, y, a3 ; image) */
#define HP_DRAW_PRIMS_E078 0x8007D324u  /* dessin dans la table d'ordre (primitives prises à GS_PACKET_P) */
#define HP_DRAW_PRIMS_1D14 0x8008760Cu

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */

/* table d'ordre de l'écran scr (GsOT : +4 début), entrée k */
static u32 ot_entry(u32 scr, u32 k) { return rd32(scr + 4) + 4 * k; }

/* 0x8006BDBC : dessin dans l'entrée 3 de la table d'ordre (a, b, c, d) */
static void hp_drawPrimsE078(u32 scr, u32 a, u32 b, u32 c, u32 d) {
    wr32(SP + 16, c);
    wr32(SP + 20, d);
    wr32(GS_PACKET_P, CALL4(HP_DRAW_PRIMS_E078, ot_entry(scr, 3), rd32(GS_PACKET_P), a, b));
}
static void hp_drawPrimsE078_(void) {
    u32 arg4 = game_arg(4);
    SP -= 32; hp_drawPrimsE078(A0, A1, A2, A3, arg4); SP += 32;
}

/* 0x8006BE0C : dessin au début de la table d'ordre (a, b) */
static void hp_drawPrims1D14(u32 scr, u32 a, u32 b) {
    wr32(GS_PACKET_P, CALL4(HP_DRAW_PRIMS_1D14, rd32(scr + 4), rd32(GS_PACKET_P), a, b));
}
static void hp_drawPrims1D14_(void) { SP -= 24; hp_drawPrims1D14(A0, A1, A2); SP += 24; }

/* 0x8006C394 : icône animée en bas à gauche (-152, 104) : *cnt tourne sur 48 images (augmente si step == 0),
 * 8 images de 6 */
static void hp_animIcon(u32 scr, u32 cnt, u32 frozen, u32 a3) {
    s32 n = rds32(cnt);
    if (frozen == 0) n++;
    n %= 48;
    wr32(SP + 16, (u32)(n / 6));
    CALL4(HP_HUD_ANIM_ICON, scr, (u32)-152, 104, a3);
    wr32(cnt, (u32)n);
}
static void hp_animIcon_(void) { SP -= 40; hp_animIcon(A0, A1, A2, A3); SP += 40; }

const GameFn game_hp_de_sbc2_c[] = {
    { 0x8006BDBC,  20, 0x12AD36C8, hp_drawPrimsE078_,    "hp_drawPrimsE078",    0,      59 },
    { 0x8006BE0C,  15, 0x06DA0273, hp_drawPrims1D14_,    "hp_drawPrims1D14",    0,      62 },
    { 0x8006C394,  36, 0xFB8BDDCC, hp_animIcon_,         "hp_animIcon",         0,      199 },
    { 0 } };
