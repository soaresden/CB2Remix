/* Généré par tools/copies.py depuis free_d.c (overlay FREE -> BP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay BP.BIN (descente libre, chargé à la même adresse que SBC1) : tableau de bord (sprites de l'interface,
 * chiffres, score), animations à l'écran (ouverture, bannière, valeur notée, annonces), flocons de neige, fantôme de
 * la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). Mêmes fonctions qu'en SBC1 et SBC2 (sbc2_d.c), aux
 * adresses près. */
#include "../game.h"

/* ------------------------------------------------------------------ variables */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre (GsOUT_PACKET_P) */
#define SNOW_N          0x8009FE08u   /* s32 : nombre de flocons */
#define SNOW_POINTS     0x800A0018u   /* u32 : flocons (12 octets : s16 x, y, z ; +8 position à l'écran de l'image
                                         précédente, 0x7FFF7FFF : aucune) */

/* ------------------------------------------------------------------ fonctions de l'exe */
#define PUSH_MATRIX     0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX      0x8001FF4Cu   /* PopMatrix() */
#define GET_GRAPH_TYPE  0x800297A0u   /* GetGraphType (libgpu) */

/* ================================================================== particules */

/* 0x80078240 : flocons de neige : chaque flocon (SNOW_POINTS) est déplacé de -8 x (vx, vy, vz) (et descendu de 200
 * si still est nul), projeté, et tracé en ligne dégradée (LINE_G2 semi-transparente, du noir à un gris qui dépend
 * de la profondeur) depuis sa position à l'écran de l'image précédente ; still (7e argument) : le flocon reprend sa
 * place après le tracé. w (6e argument) : zone de travail (+0 indice, +4 position à l'écran, +8 profondeur, +12
 * drapeaux du GTE, +16 DR_TPAGE modèle, +24 ligne, +28 DR_TPAGE, +32 entrée, +36 décalage de la profondeur, +40
 * vitesse, +56 prochaine primitive) */
/* déplace le flocon pt de sign x 8 x (vitesse de w) */
static void snow_move(u32 pt, u32 w, s32 sign) {
    for (int k = 0; k < 3; k++)
        wr16(pt + 2 * k, (u16)(rd16(pt + 2 * k) + (u32)sign * (rd32(w + 40 + 4 * k) << 3)));
}
static void link_prim(u32 e, u32 prim) {
    wr32(prim, (rd32(prim) & 0xFF000000u) | (rd32(e) & 0x00FFFFFFu));
    wr32(e, (rd32(e) & 0xFF000000u) | (prim & 0x00FFFFFFu));
}
static void bp_draw_snow(u32 ot, u32 vx, u32 vy, u32 vz) {
    u32 w = game_arg(5), still = game_arg(6);
    SP -= 80;
    CALL0(PUSH_MATRIX);
    /* translation nulle (le code d'origine copie GS_WSMATRIX dans son cadre et met sa translation à zéro) */
    gte_write_ctrl(5, 0); gte_write_ctrl(6, 0); gte_write_ctrl(7, 0);
    wr32(w + 40, vx); wr32(w + 44, vy); wr32(w + 48, vz);
    wr32(w + 36, 12 - rd32(ot));
    wr32(w + 56, rd32(GS_PACKET_P));
    wr8(w + 19, 1);
    u32 tpage = (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2) ? 0xE1000820u : 0xE1000220u;
    u32 pts = rd32(SNOW_POINTS);
    wr32(w + 20, tpage);
    wr32(w, 0);
    for (; rds32(w) < rds32(SNOW_N); wr32(w, rd32(w) + 1)) {
        u32 pt = pts + 12 * rd32(w);
        snow_move(pt, w, -1);
        if (!still) wr16(pt + 2, (u16)(rd16(pt + 2) + 200));
        gte_write_data(0, (((u32)(s32)rds16(pt + 2) << 12) & 0xFFFF0000u) | ((u32)(rds16(pt) >> 4) & 0xffffu));
        gte_write_data(1, (u32)(rds16(pt + 4) >> 4));
        wr32(w + 24, rd32(w + 56));
        gte_command(0x4A180001);                      /* RTPS */
        u32 line = rd32(w + 24);
        wr8(line + 3, 4);
        wr8(line + 7, 0x52);                          /* LINE_G2 semi-transparente */
        wr8(line + 6, 0); wr8(line + 5, 0); wr8(line + 4, 0);
        wr32(w + 12, gte_read_ctrl(31));
        if (rds32(w + 12) < 0) wr32(pt + 8, 0x7FFF7FFFu);    /* hors de l'écran */
        else {
            wr32(w + 4, gte_read_data(14));
            s32 dxs = rds16(pt + 8) - rds16(w + 4), dys = rds16(pt + 10) - rds16(w + 6);
            if (rd32(pt + 8) != 0x7FFF7FFFu && (dxs < 0 ? -dxs : dxs) < 128 && (dys < 0 ? -dys : dys) < 128) {
                wr32(w + 8, (u32)((s32)gte_read_data(19) >> 2));
                wr32(w + 56, rd32(w + 56) + 20);
                wr32(line + 8, rd32(pt + 8));
                wr32(line + 16, rd32(w + 4));
                u8 c = (u8)~(u32)(rds32(w + 8) >> 2);
                wr8(line + 14, c); wr8(line + 13, c); wr8(line + 12, c);
                u32 tp = rd32(w + 56);
                wr32(w + 56, tp + 8);
                wr32(w + 28, tp);
                wr32(tp, rd32(w + 16));
                wr32(tp + 4, rd32(w + 20));
                wr32(w + 32, rd32(ot + 4) + ((u32)(rds32(w + 8) >> (rd32(w + 36) & 31)) << 2));
                link_prim(rd32(w + 32), rd32(w + 24));
                link_prim(rd32(w + 32), rd32(w + 28));
            }
            if (!still) wr32(pt + 8, rd32(w + 4));
        }
        if (still) snow_move(pt, w, 1);              /* le flocon reprend sa place */
    }
    wr32(GS_PACKET_P, rd32(w + 56));
    CALL0(POP_MATRIX);
    SP += 80;
}
static void bp_draw_snow_(void)      { bp_draw_snow(A0, A1, A2, A3); }

const GameFn game_bp_de_free_d[] = {
    { 0x80078240, 278, 0xDBE21F3A, bp_draw_snow_,      "bp_draw_snow",      0,      32851 },
    { 0 } };
