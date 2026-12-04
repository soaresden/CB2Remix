/* Généré par tools/copies.py depuis sbc1_h.c (overlay SBC1 -> OMT) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (OMT.BIN, chargé à 0x8005AEA8) : restes de la troisième campagne : fin d'une image de la
 * course (attente de la VSync, échange des tampons, fond, envoi de la table d'ordre), libération de tampons, petite
 * poussée du rider, groupe d'animation défait.
 *
 * Rider r (bloc de 18716 octets, voir omt_a.c) : +3148 s16 sens inversé, +18640.. poussée x, y, z (3 x s32). */
#include "../game.h"
#define OMT_ANIM_UNDO      0x80091BACu   /* omt_anim_command_undo (omt_f.c) : défait une commande d'animation */

/* ================================================================== animations */

/* 0x80091B08 : pendant de omt_anim_group (omt_d.c) : défait le groupe de commandes d'animation keys (+2 : nombre,
 * +4 : instant de départ) si l'instant time est atteint ; renvoie la suite */
static u32 omt_anim_group_undo(u32 time, u32 keys, u32 tbl, u32 list, u32 arg4, u32 arg5) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, arg5);
        keys = CALL4(OMT_ANIM_UNDO, keys, tbl, list, arg4);
    }
    SP += 64;
    return keys;
}
static void omt_anim_group_undo_(void) { V0 = omt_anim_group_undo(A0, A1, A2, A3, game_arg(4), game_arg(5)); }

const GameFn game_omt_de_sbc1_h[] = {
    { 0x80091B08,  41, 0xFB57BD17, omt_anim_group_undo_,  "omt_anim_group_undo",  OUT_V0, 17077 },
    { 0 } };
