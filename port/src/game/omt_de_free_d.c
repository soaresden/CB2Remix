/* Généré par tools/copies.py depuis free_d.c (overlay FREE -> OMT) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay OMT.BIN (descente libre, chargé à la même adresse que SBC1) : tableau de bord (sprites de l'interface,
 * chiffres, score), animations à l'écran (ouverture, bannière, valeur notée, annonces), flocons de neige, fantôme de
 * la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). Mêmes fonctions qu'en SBC1 et SBC2 (sbc2_d.c), aux
 * adresses près. */
#include "../game.h"
#define OMT_COURSE     0x8009C36Cu   /* u32 : description de la course (+20 s16 : numéro de piste) */
#define GHOST_TABLE     0x80099C94u   /* 8 octets par piste : deux pointeurs (données du fantôme) */
#define GHOST_RUNS      0x80099D14u   /* u16 : nombre de descentes lancées */
#define GHOST_DATA_A    0x8009BDE8u   /* u32 : premier pointeur du fantôme de la piste */
#define GHOST_DATA_B    0x8009BDECu   /* u32 : second pointeur */
#define GHOST_POS_A     0x8009BDF0u   /* u32 : remis à zéro au départ */
#define GHOST_POS_B     0x8009BDF4u   /* u32 : remis à zéro au départ */
#define GHOST_MODE      0x8009BDF8u   /* s16 : mode du fantôme (0 : seul ; 1 ou -1 à deux joueurs) */

/* ================================================================== course */

/* 0x8007FE9C : prépare le fantôme de la course (mode : 0 seul, 1 ou -1 à deux joueurs) : pointeurs de la piste,
 * positions remises à zéro, une descente de plus */
static void omt_set_ghost(u32 mode) {
    u32 track = (u32)(s32)rds16(rd32(OMT_COURSE) + 20);
    wr32(GHOST_POS_A, 0);
    wr32(GHOST_POS_B, 0);
    wr16(GHOST_MODE, (u16)mode);
    wr16(GHOST_RUNS, (u16)(rd16(GHOST_RUNS) + 1));
    wr32(GHOST_DATA_B, rd32(GHOST_TABLE + 8 * track + 4));
    wr32(GHOST_DATA_A, rd32(GHOST_TABLE + 8 * track));
}
static void omt_set_ghost_(void)      { omt_set_ghost(A0); }

const GameFn game_omt_de_free_d[] = {
    { 0x8007FE9C,  29, 0xCB08872A, omt_set_ghost_,      "omt_set_ghost",      0,      29 },
    { 0 } };
