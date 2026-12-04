/* Overlay MAIN_SEL.BIN (menus de sélection), chargé à 0x8005AEA8 : fin d'image commune à tous les écrans de
 * l'overlay (manettes, VSync, échange des tampons, câble de liaison) et présentation animée du rider choisi.
 *
 * La boucle d'attente de la VSync reste dans le code d'origine (VSync, appelée par CALL1). Coûts déclarés : les
 * instructions propres de chaque fonction (estimées), pas le coût « origine » mesuré : pendant la vérification, la
 * VSync attend sans interruption jusqu'à son délai de garde (environ une image d'instructions, 0,62 à 0,69 million
 * par appel) ; le déclarer ajouterait une image de plus à chaque image des menus (et l'appelée VSync avance déjà le
 * temps d'elle-même hors vérification).
 * Pas réécrites ici : les boucles d'écran 0x80060200 (choix du rider), 0x80061020 (sel_drawBoarderStats),
 * 0x8006198C, 0x800650A8 et main_sel_entry (0x8005AEAC) : elles attendent un bouton de la manette, image après
 * image, et le code d'origine vérifié (sans interruption, manettes figées) ne revient jamais. */
#include "../game.h"

/* --- fonctions de l'exe */
#define GS_GET_ACTIVE_BUFF 0x8002E228u   /* côté actif du double tampon */
#define GS_SWAP_DISP_BUFF  0x8002E574u
#define GS_SORT_CLEAR      0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_DRAW_OT         0x8002F758u
#define GS_CLEAR_OT        0x8002F77Cu   /* GsClearOt(offset, point, ot) */
#define GS_SET_WORK_BASE   0x8002F820u
#define DRAW_SYNC          0x800298B8u
#define VSYNC              0x8003BE30u
#define FUNC_80028414      0x80028414u   /* exe, inconnue (appelée avec -1 quand MS_FLAG_B1FC est posé) */
#define FUNC_8001BFD4      0x8001BFD4u   /* exe, inconnue (après l'échange par câble sans liaison) */
#define BANK1_PLAY         0x80015EA4u   /* bank1_play(voix, n) : son n de la banque 1 */
#define SOUND_SET_VOLUMES  0x80015F54u   /* sound_set_volumes(bruitages, banque 1, CD) ; 256 ou plus : inchangé */

/* --- fonctions de l'overlay */
#define MS_END_FRAME       0x8005BFD0u   /* main_sel_end_frame (plus haut) */
#define MS_PAD_READ        0x8005C19Cu   /* main_sel_pad_read */
#define MS_DRAW_SCREEN     0x8005C2ACu   /* main_sel_draw_screen (ots, p, couches) */
#define MS_STAT_BAR        0x8005C6F4u   /* main_sel_stat_bar (ots, p, x, y, longueur, sens, couleurs) */
#define MS_STAT_LABEL      0x8005CC78u   /* main_sel_stat_label (ots, p, x, y, étiquette) */
#define MS_PLAYER_PIECE    0x8005CEF8u   /* pièce du joueur n (ots, p, x, y, mode, joueur, actif) */
#define MS_RIDER_FRAME     0x80062D30u   /* main_sel_rider_frame (ots, p, x, y, mode) */
#define MS_TITLE_SPRITE    0x80063164u   /* main_sel_title_sprite (ots, p) */
#define MS_RIDER_PORTRAIT  0x80063324u   /* main_sel_rider_portrait (ots, p, x, y, mode, perso) */
#define MS_RIDER_NAME      0x800637A4u   /* main_sel_rider_name (ots, p, x, y, mode, perso) */
#define MS_ANIM_START      0x80064B60u   /* main_sel_anim_start (perso, partie) */
#define MS_DRAW_RIDER_MODEL 0x80064BC4u  /* main_sel_draw_rider_model (ots, perso, partie, figé, pos, rot) */
#define MS_LINK_XCHG       0x8007A074u   /* échange avec l'autre console (câble de liaison) */
#define MS_LINK_RESULT     0x8007A1D8u

/* --- variables de l'exe */
#define G_RIDER            0x80057408u   /* s16 : rider du joueur 1 (bloc des choix échangé par câble) */
#define G_RIDER2           0x80057412u   /* s16 : rider du joueur 2 */
#define SEL_ITEM           0x8005741Cu   /* s16 : élément choisi sur l'écran (échangé par câble) */
#define GAME_MODE          0x80057420u   /* s32 : mode de jeu (3 : deux joueurs, 4 : câble de liaison) */
#define VOL_BANK1          0x800582FAu   /* s16 : volume des sons de la banque 1 */
#define GS_PACKET_P        0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define LINK_STATE         0x8005AE9Cu   /* s32 : état de la liaison (-1 : pas d'autre console) */

/* --- variables de l'overlay */
#define MS_PACKET_AREA     0x8007B1F4u   /* u32[2] : zone de paquets de la libgs, par tampon */
#define MS_FLAG_B1FC       0x8007B1FCu   /* s16 */
#define MS_OVERLAY_PRIM    0x8007B218u   /* primitive chaînée en entrée 14 de la table d'ordre à chaque image */
#define LINK_MY_STATE      0x8007B224u   /* u8 */
#define LINK_RESULT        0x8007B228u   /* u8 : 255 = échange terminé */
#define RIDER_CHAR         0x8007B310u   /* s16[2] : personnage de chaque joueur */
#define MS_ORDER           0x8007B31Cu   /* s16[6] : étiquette de chaque caractéristique */
#define CHAR_STATS         0x8007B328u   /* s16[7][6] : caractéristiques de chaque personnage */
#define STAT_POS           0x8007B37Cu   /* s16[6][2] : position (x, y) de chaque caractéristique */
#define STAT_COLORS        0x8007B394u   /* 3 x 8 octets : couleurs de début et de fin des barres */
#define VSYNC_MODE         0x8007D17Cu   /* s16 : argument de VSync à chaque image */
#define RIDER_POS          0x8007C400u   /* VECTOR : position du modèle du rider */
#define RIDER_ROT          0x8007C410u   /* SVECTOR : rotation du modèle du rider (+2 : vy) */

/* ======================================================================================================== */
/* 0x8005BFD0 : fin d'une image des menus. Chaîne MS_OVERLAY_PRIM en tête de l'entrée 14 de la table d'ordre du
 * tampon actif, lit les manettes, attend le GPU et la VSync, échange les tampons et lance le dessin de la table
 * remplie (avec un fond noir), puis vide la table de l'autre côté et y place la zone de paquets. En partie par câble
 * (mode 4), poursuit l'échange des choix tant qu'il n'est pas terminé. */
static void main_sel_end_frame(u32 ots) {
    SP -= 32;
    u32 ot = ots + (u32)(s32)(s16)CALL0(GS_GET_ACTIVE_BUFF) * 20;   /* GsOT : +4 org (tableau des entrées) */
    u32 org = rd32(ot + 4);
    wr32(MS_OVERLAY_PRIM, (rd32(MS_OVERLAY_PRIM) & 0xFF000000u) | (rd32(org + 56) & 0x00FFFFFFu));
    org = rd32(ot + 4);
    wr32(org + 56, (rd32(org + 56) & 0xFF000000u) | (MS_OVERLAY_PRIM & 0x00FFFFFFu));
    CALL0(MS_PAD_READ);
    if (rds16(MS_FLAG_B1FC) != 0) CALL1(FUNC_80028414, (u32)-1);
    CALL1(DRAW_SYNC, 0);
    CALL1(VSYNC, (u32)(s32)rds16(VSYNC_MODE));
    CALL0(GS_SWAP_DISP_BUFF);
    CALL4(GS_SORT_CLEAR, 0, 0, 0, ot);
    CALL1(GS_DRAW_OT, ot);

    s32 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL3(GS_CLEAR_OT, 0, 0, ots + (u32)buf * 20);
    CALL1(GS_SET_WORK_BASE, rd32(MS_PACKET_AREA + (u32)buf * 4));

    if (rd32(GAME_MODE) == 4 && rd8(LINK_RESULT) != 255) {
        if (rds32(LINK_STATE) == -1) {                 /* pas d'autre console */
            wr8(LINK_MY_STATE, 255);
            CALL4(MS_LINK_XCHG, 0, G_RIDER, G_RIDER2, 255);
            CALL0(FUNC_8001BFD4);
        } else {
            u32 item = CALL4(MS_LINK_XCHG, (u32)(s32)rds16(SEL_ITEM), G_RIDER, G_RIDER2, rd8(LINK_MY_STATE));
            wr16(SEL_ITEM, (u16)item);
            wr8(LINK_RESULT, (u8)CALL0(MS_LINK_RESULT));
        }
    }
    SP += 32;
}
static void main_sel_end_frame_(void) { main_sel_end_frame(A0); }

/* ======================================================================================================== */
/* 0x80064300 : présentation du rider choisi par le joueur player. Le panneau du rider (cadre, titre, portrait, nom,
 * six caractéristiques avec leurs barres) reste affiché ; le modèle 3D tourne d'abord (vy de 64 ou 128 par image)
 * jusqu'à faire face (multiple de 4096), puis joue sa 2e animation avec le son du personnage (banque 1, volume
 * monté de 50 le temps de l'animation), et l'écran tient encore 9 images après la dernière image. */
/* une image du panneau du rider ; le cadre de l'appelante est déjà réservé (arguments 5 et suivants à SP + 16) */
static void rider_panel(u32 ots, u32 player, u32 ch) {
    u32 p = CALL3(MS_DRAW_SCREEN, ots, rd32(GS_PACKET_P), 12);
    wr32(GS_PACKET_P, p);
    wr32(SP + 16, 10);
    wr32(GS_PACKET_P, CALL4(MS_RIDER_FRAME, ots, p, 4, 16));
    if ((s16)ch < 4) wr32(GS_PACKET_P, CALL2(MS_TITLE_SPRITE, ots, rd32(GS_PACKET_P)));
    wr32(SP + 16, 10); wr32(SP + 20, ch);
    p = CALL4(MS_RIDER_PORTRAIT, ots, rd32(GS_PACKET_P), 220, 16);
    wr32(GS_PACKET_P, p);
    wr32(SP + 16, 10); wr32(SP + 20, ch);
    wr32(GS_PACKET_P, CALL4(MS_RIDER_NAME, ots, p, 257, 58));

    for (s32 i = 0; i < 6; i++) {
        s16 x = rds16(STAT_POS + 4 * i), y = rds16(STAT_POS + 4 * i + 2);
        wr32(SP + 16, (u32)(s32)rds16(MS_ORDER + 2 * i));
        p = CALL4(MS_STAT_LABEL, ots, rd32(GS_PACKET_P), (u32)(s32)x, (u32)(s32)y);
        wr32(GS_PACKET_P, p);
        s32 bx = i < 3 ? (s16)(x + 80) : x;               /* barres de droite (vers la gauche) pour les 3 dernières */
        s16 v = rds16(CHAR_STATS + 12 * (u32)(s32)(s16)ch + 2 * i);
        wr32(SP + 16, (u32)(s32)(s16)(v * 9));
        wr32(SP + 20, i < 3 ? 0 : 1);
        wr32(SP + 24, STAT_COLORS + 8 * (i % 3));
        wr32(GS_PACKET_P, CALL4(MS_STAT_BAR, ots, p, (u32)bx, (u32)(s32)y));
    }
    if (rd32(GAME_MODE) == 3) {
        wr32(SP + 16, 10); wr32(SP + 20, player); wr32(SP + 24, 1);
        wr32(GS_PACKET_P, CALL4(MS_PLAYER_PIECE, ots, rd32(GS_PACKET_P), 16, 32));
    }
}

static void main_sel_rider_turn(u32 ots, u32 player_) {
    SP -= 112;
    u32 player = (u32)(s32)(s16)player_;
    u32 chp = RIDER_CHAR + 2 * player;

    /* 1. le modèle tourne jusqu'à faire face */
    for (;;) {
        rider_panel(ots, player, (u32)(s32)rds16(chp));
        wr32(SP + 16, RIDER_POS); wr32(SP + 20, RIDER_ROT);
        CALL4(MS_DRAW_RIDER_MODEL, ots, (u32)(s32)rds16(chp), 0, 1);
        CALL1(MS_END_FRAME, ots);
        u16 r = rd16(RIDER_ROT + 2);
        if ((r & 0xFFF) == 0) break;
        wr16(RIDER_ROT + 2, (u16)(r + ((r & 0x7F) ? 64 : 128)));
    }

    /* 2. animation du personnage, avec son cri */
    CALL2(MS_ANIM_START, (u32)(s32)rds16(chp), 1);
    s16 vol = rds16(VOL_BANK1);
    if (vol != 0)
        CALL3(SOUND_SET_VOLUMES, (u32)-1, vol + 50 < 256 ? (u32)(s32)(s16)(vol + 50) : 255, (u32)-1);
    CALL2(BANK1_PLAY, 0x10000, (u32)(s32)rds16(chp) + 8);
    s16 held = 0;                                         /* images passées sur la dernière image */
    do {
        rider_panel(ots, player, (u32)(s32)rds16(chp));
        wr32(SP + 16, RIDER_POS); wr32(SP + 20, RIDER_ROT);
        if ((s16)CALL4(MS_DRAW_RIDER_MODEL, ots, (u32)(s32)rds16(chp), 1, (u32)(s32)held) == 0) held++;
        CALL1(MS_END_FRAME, ots);
    } while (held != 10);
    CALL3(SOUND_SET_VOLUMES, (u32)-1, (u32)(s32)vol, (u32)-1);
    SP += 112;
}
static void main_sel_rider_turn_(void) { main_sel_rider_turn(A0, A1); }

const GameFn game_main_sel_h[] = {
    { 0x8005BFD0, 115, 0xD1764237, main_sel_end_frame_,  "main_sel_end_frame",  0, 75 },
    { 0x80064300, 450, 0x83E983E9, main_sel_rider_turn_, "main_sel_rider_turn", 0, 33000 },
    { 0 } };
