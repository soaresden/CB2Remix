/* Généré par tools/copies.py depuis free_c.c (overlay FREE -> BP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay BP.BIN (course libre, chargé à la même adresse que SBC1) : sons, dessin de valeurs à l'écran, bords
 * spéciaux du maillage de collision, contrôle du rider. Le bloc du rider y a 8 octets de plus qu'en SBC1 au-delà de
 * +2012 (champs de sbc1_g2.c décalés de 8 : +2088 au lieu de +2080, +18718 au lieu de +18710…). */
#include "../game.h"

/* --- fonctions de l'exe */
#define CMDQ_ADD_BANK1   0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */

#define VOICE_16         0x10000u      /* masque de la voix 16 */

/* 0x80068F24 : joue le son n sur la voix 16 (rien si n < 0) ; pour les sortes 5 et 6, le son est 26 pour n de 29
 * à 33, et 27 sinon */
static void bp_say(s32 n, s32 kind) {
    if (n < 0) return;
    SP -= 24;
    if (kind == 5 || kind == 6) n = (n >= 29 && n < 34) ? 26 : 27;
    CALL2(CMDQ_ADD_BANK1, VOICE_16, (u32)n);
    SP += 24;
}
static void bp_say_(void) { bp_say((s32)A0, (s32)A1); }

const GameFn game_bp_de_free_c[] = {
    { 0x80068F24, 31, 0x1793EE1E, bp_say_, "bp_say", 0, 62 },
    { 0 } };
