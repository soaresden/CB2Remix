/* Overlay de la course (SBC1.BIN, chargé à 0x8005AEA8) : restes de la troisième campagne : fin d'une image de la
 * course (attente de la VSync, échange des tampons, fond, envoi de la table d'ordre), libération de tampons, petite
 * poussée du rider, groupe d'animation défait.
 *
 * Rider r (bloc de 18716 octets, voir sbc1_a.c) : +3148 s16 sens inversé, +18640.. poussée x, y, z (3 x s32). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define SNDQ_UPDATE         0x800167D4u   /* sndq_update (main_a.c) : file des sons de la voix 17 */
#define CMDQ_PROCESS        0x80016B78u   /* cmdq_process (main_a.c) : lance les sons de la file CMDQ */
#define RESET_GRAPH         0x800293F8u   /* ResetGraph(mode) */
#define DRAW_OTAG           0x80029EB8u   /* DrawOTag(ot) */
#define GS_SORT_CLEAR       0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_SET_OFFSET       0x8002E3FCu   /* GsSetOffset(x, y) */
#define GS_SET_CLIP         0x8002E4F4u   /* GsSetClip(rect) */
#define GS_SWAP_DISP_BUFF   0x8002E574u   /* GsSwapDispBuff() */
#define VSYNC               0x8003BE30u   /* VSync(mode) : n > 1 attend n VBlank */
/* ---- fonctions de l'overlay ---- */
#define SBC1_DRAW_PLAYER_VIEW 0x8005D6A4u /* sbc1_draw_player_view (ot, 0, rider, rider, suivi) : -1 sans décor */
#define SBC1_SORT_BG_TILE   0x8005DAC8u   /* TILE de fond (ot, 0, rect, r, g, b) dans la dernière entrée de la table */
#define SBC1_RIDER_FX       0x8005EBECu   /* sbc1_rider_fx (ot, riders, rider, rider) */
#define SBC1_TEXTURE_SCROLL 0x80080218u   /* sbc1_texture_scroll : textures qui défilent */
#define SBC1_ROTATE_VECTOR  0x80088F1Cu   /* tourne un vecteur s16 (entrée, sortie) par la matrice du rider */
#define SBC1_ANIM_UNDO      0x8008A5D8u   /* sbc1_anim_command_undo (sbc1_f.c) : défait une commande d'animation */
/* ---- variables de l'overlay ---- */
#define SBC1_ROUND_BG       0x8008C6E0u   /* 8 octets par manche : couleur de fond r, g, b (GsSortClear) */
#define SBC1_SETTING        0x8008EA5Cu   /* s32 : nombre de VBlank par image (VSync de fin d'image) */
#define SBC1_VIEW           0x8008FD20u   /* s16 : x, y du centre de la vue, puis RECT de découpe (+4) */
#define SBC1_ROUND_COPY     0x8008FD48u   /* s16 : manche (copie) */
#define BUF_360             0x80090020u   /* u32 : 18 SPRT (20 octets) des images de l'écran de course */
#define BUF_216             0x80090024u   /* u32 : 18 DR_MODE (12 octets) qui vont avec */
#define SBC1_RIDERS         0x80090DF0u   /* u32 : riders affichés */
#define RPOINTS             0x80090FE0u   /* u32 : tableau de points (12 octets : 3 x s16 au hasard, puis 0x7FFF7FFF) */
#define SBC1_CUR_OT         0x80090FE4u   /* u32 : GsOT de l'image en cours */

/* ================================================================== tampons */

/* 0x8007A660 : rend un bloc au tas (simple relais) */
static void sbc1_free_ptr_(void) { CALL1(HEAP_FREE, A0); }

/* 0x80079AEC : rend le tableau de points RPOINTS */
static void sbc1_free_rpoints(void) { CALL1(HEAP_FREE, rd32(RPOINTS)); }

/* 0x80075C10 : rend les deux tampons des images de l'écran de course (SPRT et DR_MODE) */
static void sbc1_free_hud_bufs(void) {
    CALL1(HEAP_FREE, rd32(BUF_360));
    CALL1(HEAP_FREE, rd32(BUF_216));
}

/* Non faites (sons) : 0x8005FFA8 (pause : coupe les sons, met la musique du CD en pause, éteint les voix) et
 * 0x8005FFE0 (fin de la pause) : CdControl attend la réponse du lecteur, tous les appels sont « trop longs » ;
 * 0x80064E80 (annonce vocale de la course : jeu de sons 0x8008B2D4[piste], numéro 0x8008B2C4[course]) et
 * 0x80064FA0 (joue un son du CD en continu et attend sa fin, VSync(0) à chaque tour) : la fin de la lecture en
 * continu vient d'une interruption, « trop longs ».
 * Non faites (boucles d'écran, un seul appel de plusieurs images) : 0x8005AEAC (entrée), 0x8005BFB8 (boucle de la
 * course), 0x80062804, 0x80072E1C et 0x80073628 (séquences de plusieurs images qui appellent sbc1_end_frame),
 * 0x80081758 (tableau des adversaires, boucle sur VSync(0)) ; 0x8005FBB4 (lance la musique du CD et l'attend). */

/* ================================================================== image */

/* 0x8005D508 : une image de la course : effets du rider, vue du joueur dans la table d'ordre, textures qui
 * défilent (rider suivi = rider affiché), attente de SBC1_SETTING VBlank, échange des tampons, puis fond (couleur de
 * la manche s'il n'y a pas de décor, sinon un TILE noir) et envoi de la table d'ordre ; sons de l'image */
static void sbc1_end_frame(u32 rider, u32 shown, u32 follow) {
    SP -= 56;
    CALL4(SBC1_RIDER_FX, rd32(SBC1_CUR_OT), rd32(SBC1_RIDERS), rider, shown);
    wr32(SP + 16, follow);
    s32 view = (s32)CALL4(SBC1_DRAW_PLAYER_VIEW, rd32(SBC1_CUR_OT), 0, rider, shown);
    if (rider == shown) CALL0(SBC1_TEXTURE_SCROLL);
    CALL1(VSYNC, rd32(SBC1_SETTING));
    CALL1(RESET_GRAPH, 1);
    CALL0(GS_SWAP_DISP_BUFF);
    /* une seule vue (le jeu prévoit une boucle sur les vues de l'écran partagé) */
    CALL2(GS_SET_OFFSET, (u32)(s32)rds16(SBC1_VIEW), (u32)(s32)rds16(SBC1_VIEW + 2));
    u32 clip = SBC1_VIEW + 4;
    CALL1(GS_SET_CLIP, clip);
    if (view == -1) {
        u32 bg = SBC1_ROUND_BG + 8 * (u32)(s32)rds16(SBC1_ROUND_COPY);
        CALL4(GS_SORT_CLEAR, rd8(bg), rd8(bg + 1), rd8(bg + 2), rd32(SBC1_CUR_OT));
    } else {
        wr32(SP + 16, 0); wr32(SP + 20, 0);
        CALL4(SBC1_SORT_BG_TILE, rd32(SBC1_CUR_OT), 0, clip, 0);
    }
    CALL1(DRAW_OTAG, rd32(rd32(SBC1_CUR_OT) + 4) + 8188);
    CALL0(SNDQ_UPDATE);
    CALL0(CMDQ_PROCESS);
    SP += 56;
}
static void sbc1_end_frame_(void) { sbc1_end_frame(A0, A1, A2); }

/* ================================================================== rider */

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x80062660 : copie exacte de sbc1_rider_nudge (sbc1_a.c) : petite poussée du rider (+18640.. : 3 x s32) dans une
 * des 4 directions de son repère */
static void sbc1_rider_nudge2(u32 r, s32 dir) {
    s32 f = rds16(r + 3148) ? 0x64000 : -0x64000;
    s32 x = 0, z = 0;
    switch (dir) {
    case 0: z = div10000(f); break;
    case 1: z = div10000(-f); break;
    case 2: x = div10000(-f); break;
    case 3: x = div10000(f); break;
    }
    SP -= 32;
    u32 v = SP + 16;
    wr16(v, (u16)x); wr16(v + 2, 0); wr16(v + 4, (u16)z);
    CALL4(SBC1_ROTATE_VECTOR, v, v, (u32)f, (u32)x);
    for (int i = 0; i < 3; i++) wr32(r + 18640 + 4 * i, rd32(r + 18640 + 4 * i) + 10000u * (u32)(s32)rds16(v + 2 * i));
    SP += 32;
}
static void sbc1_rider_nudge2_(void) { sbc1_rider_nudge2(A0, (s32)A1); }

/* ================================================================== animations */

/* 0x8008A534 : pendant de sbc1_anim_group (sbc1_d.c) : défait le groupe de commandes d'animation keys (+2 : nombre,
 * +4 : instant de départ) si l'instant time est atteint ; renvoie la suite */
static u32 sbc1_anim_group_undo(u32 time, u32 keys, u32 tbl, u32 list, u32 arg4, u32 arg5) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, arg5);
        keys = CALL4(SBC1_ANIM_UNDO, keys, tbl, list, arg4);
    }
    SP += 64;
    return keys;
}
static void sbc1_anim_group_undo_(void) { V0 = sbc1_anim_group_undo(A0, A1, A2, A3, game_arg(4), game_arg(5)); }

const GameFn game_sbc1_h[] = {
    { 0x8007A660,   8, 0x914DF690, sbc1_free_ptr_,         "sbc1_free_ptr",         0,      33 },
    { 0x80079AEC,  10, 0x9284DF98, sbc1_free_rpoints,      "sbc1_free_rpoints",     0,      49 },
    { 0x80075C10,  14, 0x405D8BA0, sbc1_free_hud_bufs,     "sbc1_free_hud_bufs",    0,      91 },
    { 0x8005D508, 103, 0xA8229D00, sbc1_end_frame_,        "sbc1_end_frame",        0,      300 },
    { 0x80062660, 105, 0x4ED383A1, sbc1_rider_nudge2_,     "sbc1_rider_nudge2",     0,      230 },
    { 0x8008A534,  41, 0xBA0EC46C, sbc1_anim_group_undo_,  "sbc1_anim_group_undo",  OUT_V0, 6000 },
    { 0 } };
