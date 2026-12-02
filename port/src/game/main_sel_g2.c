/* Overlay MAIN_SEL.BIN (menus de sélection : rider, planche, parcours…), chargé à 0x8005AEA8 : grosses fonctions de
 * dessin et de préparation. Ici : la préparation des éléments de l'écran de choix (modèles, images, lumières), le
 * panneau de la planche (changement de planche, vignettes, modèle qui tourne), le modèle 3D d'un rider ou d'une
 * planche (primitives toutes prêtes, projetées par le GTE) et le libellé de la ligne de réglage à flèches.
 *
 * Les tables d'ordre sont deux GsOT de 20 octets (+4 : adresse des entrées) indexées par le tampon actif ; les
 * modèles sont préparés par main_sel_init_models dans MS_MODEL_BUF (POLY_FT4 par paires, ou POLY_FT3 par paires pour
 * les objets 21 et 22 des riders 5 et 6), une primitive par tampon. */
#include "../game.h"

/* --- fonctions de l'exe (libgte, libgpu, libgs) */
#define ROT_MATRIX          0x8002077Cu   /* RotMatrix(rotation, m) */
#define TRANS_MATRIX        0x8002004Cu   /* TransMatrix(m, v) */
#define SET_ROT_MATRIX      0x800201ACu   /* SetRotMatrix(m) */
#define SET_TRANS_MATRIX    0x800201DCu   /* SetTransMatrix(m) */
#define ROT_TRANS_SV        0x8002040Cu   /* RotTransSV(v, out, &flag) : rotation + translation en SVECTOR */
#define ROT_AVERAGE_NCLIP3  0x8002063Cu   /* RotAverageNclip3(v0, v1, v2, sxy0, sxy1, sxy2, p, otz, flag) */
#define ROT_AVERAGE_NCLIP4  0x800206CCu   /* RotAverageNclip4(v0..3, sxy0..3, p, otz, flag) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_SET_LIGHT_MATRIX 0x8002E700u   /* GsSetLightMatrix(m) */
#define GS_GET_ACTIVE_BUFF  0x8002E228u   /* tampon actif (0 ou 1) */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT            0x80028BDCu   /* GetClut(x, y) */
#define PLAY_SFX            0x80015BFCu   /* joue un bruitage (numéro, volume) */

/* --- fonctions de l'overlay */
#define MS_PLAYER_PIECE     0x8005CEF8u   /* pièce du joueur n (tables, p, x, y, mode, joueur, actif) */
#define MS_PANEL3_BARS      0x8006E940u   /* main_sel_panel3_bars (tables, p, mode) */
#define MS_PANEL3_FRAME     0x8006ED18u   /* main_sel_panel3_frame (tables, p, x, y, mode) */
#define MS_DRAW_MODEL       0x8006F31Cu   /* main_sel_draw_model (plus bas) */
#define MS_DRAW_RIDER_ICON  0x8006FC6Cu   /* main_sel_draw_rider_icon (tables, p, joueur, x, y, mode, image) */
#define MS_DRAW_RIDER_LABEL 0x8006FF30u   /* main_sel_draw_rider_label (idem) */
#define MS_LOAD_TIM         0x8005DB60u   /* main_sel_load_tim (image TIM) */
#define MALLOC              0x8001F270u   /* exe : réserve un bloc dans le tas du jeu */
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* GsMapModelingData(tmd) */
#define GS_INIT_COORD2      0x8002E628u   /* GsInitCoordinate2(super, coord) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* GsLinkObject4(adresse, GsDOBJ2 *, n) */

/* --- variables de l'exe */
#define GAME_MODE       0x80057420u   /* s32 : mode de jeu (3 : deux joueurs, 7 : 4 planches seulement) */
#define PLAYER_RIDER(i) (0x80057408u + 10u * (i))   /* s16 : rider du joueur i (fiche de 10 octets) */
#define P_BOARD(i)      (0x8005740Au + 10u * (i))   /* s16 : planche du joueur i (0..11 : type * 4 + n, n = 3 cachée) */
#define P_DESIGN(i)     (0x80057410u + 10u * (i))   /* s16 : modèle de la planche : type * 6 + déco, 18 + type cachée */
#define BOARDS_UNLOCKED 0x80057442u   /* u16 : bit t = planche cachée du type t débloquée */
#define SEL_ITEM        0x8005741Cu   /* s16 : élément choisi sur l'écran de choix (image MS_ITEM_TIM) */
#define ITEMS_FLAG      0x8005742Eu   /* s16 : non nul : le nombre d'éléments des modes 2 à 4 est ITEMS_N_B */
#define ITEMS_N_A       0x8005743Cu   /* u16 : nombre d'éléments débloqués (modes 2 à 4) */
#define ITEMS_N_B       0x8005743Eu   /* u16 : idem, l'autre cas */

/* --- variables de l'overlay */
#define MS_ITEM_TIM     0x8007C560u  /* u32[10] : images TIM des éléments du choix */
#define MS_ITEM_COUNT   0x8007C590u  /* s16 : nombre d'éléments du choix */
#define MS_ITEM_FIRST   0x8007C594u  /* s16 : premier élément (SEL_ITEM - MS_ITEM_FIRST = index de l'image) */
#define MS_ITEM_OBJ     0x8007C598u  /* u32 : GsDOBJ2[n] (16 octets) des modèles des éléments */
#define MS_ITEM_COORD   0x8007C59Cu  /* u32 : GsCOORDINATE2[n] (80 octets) */
#define MS_ITEM_LIGHTS  0x8007C5A0u  /* 3 lumières (vecteur 0, 0, 1 et couleur) de 16 octets par élément */
#define ITEM_COLORS     0x8007A458u  /* u16[16][3] : couleur de chaque élément (r, g, b) */
#define MS_MODEL_N      0x8007CFACu  /* s16[24] : nombre de primitives de chaque modèle */
#define MS_MODEL_BUF    0x8007CFDCu  /* u32[24] : bloc des primitives de chaque modèle */
#define PULSE_TABLE     0x8007A6E0u  /* u16[8] : agrandissement du cadre pulsant, par étape */
#define LABEL_STEP      0x8007D0E8u  /* s16 : étape du cadre pulsant du libellé (0..7) */
#define LABEL_TIMER     0x8007D0ECu  /* s16 : son compteur d'images (remis à 0 toutes les 31 images) */
#define PRIM_CUR2       0x8007D10Cu  /* u32 : primitive en cours de remplissage (ligne à flèches) */
#define BOARD_ROT       0x8007CF98u  /* SVECTOR : rotation du modèle de la planche (y tourne de 96 par image) */
#define SAVED_DECO(i)   (0x8007D044u + 2u * (i))   /* s16 : déco + 1 de la planche normale, gardée pendant la cachée */
#define PAD1_HELD       0x8007D17Eu  /* u16 : boutons tenus, manette 1 */
#define PAD2_HELD       0x8007D180u
#define PAD1_PRESSED    0x8007D186u  /* u16 : boutons tout juste appuyés, manette 1 */
#define PAD2_PRESSED    0x8007D188u

/* boutons */
#define PAD_R1    0x0008
#define PAD_RIGHT 0x2000
#define PAD_LEFT  0x8000

/* chaîne la primitive p en tête de l'entrée ot_entry (adresse) d'une table d'ordre */
static void ot_link(u32 ot_entry, u32 p) {
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(ot_entry) & 0x00ffffffu));
    wr32(ot_entry, (rd32(ot_entry) & 0xff000000u) | (p & 0x00ffffffu));
}
/* première entrée de la table d'ordre du tampon db */
static u32 ot_base(u32 tables, s16 db) { return rd32(tables + 20 * (u32)(s32)db + 4); }

/* ------------------------------------------------------------------------------------------------------------------
 * 0x8006F31C : dessine un modèle préparé (rider ou planche).
 *   tables : les deux GsOT ; light : éclat (0..127, 127 compté comme 117) ; model : numéro du modèle (MS_MODEL_BUF) ;
 *   player : joueur (le rider 5 ou 6 prend son objet 21 ou 22, en triangles) ; pos : translation (VECTOR) ;
 *   rot_local : rotation appliquée d'abord aux sommets ; rot_view : rotation de la vue.
 * Chaque sommet est tourné par rot_local (sans translation), puis projeté avec rot_view + pos ; les faces visibles
 * devant la caméra prennent la couleur light * 127 / 100 et sont chaînées dans l'OT à la profondeur otz / 2. */
static void main_sel_draw_model(u32 tables, u32 light, u32 model, u32 player, u32 pos, u32 rot_local, u32 rot_view) {
    SP -= 208;                        /* cadre du code d'origine */
    s16 db = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    u32 m = SP + 48;                  /* MATRIX */
    u32 v = SP + 80;                  /* 4 SVECTOR : sommets tournés */
    u32 zero = SP + 112;              /* VECTOR nul */
    u32 flag = SP + 128, p = SP + 132, otz = SP + 136;
    wr32(zero, 0); wr32(zero + 4, 0); wr32(zero + 8, 0);

    s16 l = (s16)light;
    if (l == 127) l = (s16)(light - 10);
    u8 shade = (u8)(((s32)l * 127) / 100);
    s16 pl = (s16)player;
    s16 rider = rds16(PLAYER_RIDER(pl));
    if (rider == 5) model = 21;
    if (rider == 6) model = 22;
    s16 n = (s16)model;

    for (s32 i = 0; i < rds16(MS_MODEL_N + 2 * (u32)(s32)n); i++) {
        CALL2(ROT_MATRIX, rot_local, m);
        CALL2(TRANS_MATRIX, m, zero);
        CALL1(GS_SET_LS_MATRIX, m);
        CALL1(GS_SET_LIGHT_MATRIX, m);
        rider = rds16(PLAYER_RIDER(pl));
        int tri = (rider == 5 || rider == 6);
        u32 buf = tri ? rd32(MS_MODEL_BUF + 4 * (u32)(21 + rider - 5)) : rd32(MS_MODEL_BUF + 4 * (u32)(s32)n);
        /* paire de primitives (une par tampon) puis les sommets : FT3 88 octets, FT4 112 octets */
        u32 e = tri ? buf + 88 * (u32)i : buf + 112 * (u32)i;
        u32 verts = e + (tri ? 64 : 80);
        int nv = tri ? 3 : 4;
        for (int k = 0; k < nv; k++) CALL3(ROT_TRANS_SV, verts + 8 * k, v + 8 * k, flag);

        CALL2(ROT_MATRIX, rot_view, m);
        CALL2(TRANS_MATRIX, m, pos);
        CALL1(SET_ROT_MATRIX, m);
        CALL1(SET_TRANS_MATRIX, m);

        u32 prim = e + (tri ? 32 : 40) * (u32)(s32)db;
        s32 nclip;
        if (tri) {
            wr32(SP + 16, prim + 16); wr32(SP + 20, prim + 24);
            wr32(SP + 24, p); wr32(SP + 28, otz); wr32(SP + 32, flag);
            nclip = (s32)CALL4(ROT_AVERAGE_NCLIP3, v, v + 8, v + 16, prim + 8);
        } else {
            wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 16); wr32(SP + 24, prim + 24); wr32(SP + 28, prim + 32);
            wr32(SP + 32, p); wr32(SP + 36, otz); wr32(SP + 40, flag);
            nclip = (s32)CALL4(ROT_AVERAGE_NCLIP4, v, v + 8, v + 16, v + 24);
        }
        if (nclip <= 0 || rds32(otz) <= 0) continue;   /* face de dos ou derrière la caméra */
        wr8(prim + 4, shade); wr8(prim + 5, shade); wr8(prim + 6, shade);
        ot_link(ot_base(tables, db) + 4 * (u32)(rds32(otz) >> 1), prim);
    }
    SP += 208;
}

/* ------------------------------------------------------------------------------------------------------------------
 * Libellé de la ligne de réglage */

/* POLY_FT4 (page 576, 256) : en-tête, page de texture et palette */
static void ft4_head(u32 p, u32 cx, u32 cy) {
    wr8(p + 3, 9); wr8(p + 7, 0x2C);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 576, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, cx, cy));
}
static void ft4_uv(u32 p, u8 u0, u8 v0, u8 u1, u8 v1) {
    wr8(p + 12, u0); wr8(p + 13, v0); wr8(p + 20, u1); wr8(p + 21, v0);
    wr8(p + 28, u0); wr8(p + 29, v1); wr8(p + 36, u1); wr8(p + 37, v1);
}
static void ft4_xy(u32 p, u32 x0, u32 y0, u32 x1, u32 y1) {
    wr16(p + 8, (u16)x0); wr16(p + 10, (u16)y0); wr16(p + 16, (u16)x1); wr16(p + 18, (u16)y0);
    wr16(p + 24, (u16)x0); wr16(p + 26, (u16)y1); wr16(p + 32, (u16)x1); wr16(p + 34, (u16)y1);
}
/* ligne choisie (sel 4) : opaque, claire, devant (entrée 8187) ; sinon semi-transparente, sombre (sel 11) ou
 * normale, entrée 8188 */
static void label_shade_link(u32 tables, s16 db, u32 p, s16 sel) {
    u8 c;
    u32 entry;
    if (sel == 4) {
        wr8(p + 7, rd8(p + 7) & 0xFD);
        c = 127;
        entry = 0x7FEC;
    } else {
        c = sel == 11 ? 50 : 76;
        wr8(p + 7, rd8(p + 7) | 2);
        entry = 0x7FF0;
    }
    wr8(p + 4, c); wr8(p + 5, c); wr8(p + 6, c);
    ot_link(ot_base(tables, db) + entry, p);
}

/* 0x80072024 : libellé de la ligne de réglage (deux POLY_FT4 : un cadre qui pulse quand sel = 4, puis le texte
 * fixe) ; renvoie la primitive suivante */
static u32 main_sel_draw_line_label(u32 tables, u32 p, u32 sel_arg) {
    s16 sel = (s16)sel_arg;
    SP -= 56;                         /* cadre du code d'origine (copie de la table d'agrandissement) */
    if (sel == 4) {
        wr16(LABEL_STEP, (u16)(rd16(LABEL_STEP) + 1));
        if (rds16(LABEL_STEP) >= 8) wr16(LABEL_STEP, 7);
        wr16(LABEL_TIMER, (u16)(rd16(LABEL_TIMER) + 1));
        if (rds16(LABEL_TIMER) >= 31) { wr16(LABEL_TIMER, 0); wr16(LABEL_STEP, 0); }
    } else {
        wr16(LABEL_STEP, 0);
        wr16(LABEL_TIMER, 0);
    }
    s16 db = (s16)CALL0(GS_GET_ACTIVE_BUFF);

    /* cadre : 64 x 48 en (-140, 54), agrandi de d de chaque côté */
    wr32(PRIM_CUR2, p);
    ft4_head(p, 768, 463);
    ft4_uv(p, 144, 72, 207, 119);
    u16 d = rd16(PULSE_TABLE + 2 * (u32)(s32)rds16(LABEL_STEP));
    wr16(p + 8, (u16)(-140 - d)); wr16(p + 10, (u16)(54 - d));
    wr16(p + 16, (u16)(d - 76));  wr16(p + 18, (u16)(54 - d));
    wr16(p + 24, (u16)(-140 - d)); wr16(p + 26, (u16)(d + 102));
    wr16(p + 32, (u16)(d - 76));  wr16(p + 34, (u16)(d + 102));
    label_shade_link(tables, db, p, sel);
    p += 40;

    /* texte du libellé, même place */
    wr32(PRIM_CUR2, p);
    ft4_head(p, 880, 455);
    ft4_uv(p, 80, 72, 144, 120);
    ft4_xy(p, (u32)-140, 54, (u32)-76, 102);
    label_shade_link(tables, db, p, sel);
    SP += 56;
    return p + 40;
}

/* ------------------------------------------------------------------------------------------------------------------
 * Panneau de la planche (couche 4 de l'écran de sélection) */

/* appel à 7 arguments dans un cadre déjà réservé (les trois derniers dans les mots 4 à 6 de la pile) */
static u32 call7(u32 fn, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g) {
    wr32(SP + 16, e); wr32(SP + 20, f); wr32(SP + 24, g);
    return CALL4(fn, a, b, c, d);
}

/* planche cachée (la 4e de chaque type) pas encore débloquée */
static int board_locked(s16 b) {
    return b % 4 == 3 && !((rd16(BOARDS_UNLOCKED) >> (b / 4)) & 1);
}
/* planche précédente (on tourne sur `count` planches), en sautant une planche cachée verrouillée */
static s16 board_prev(s16 b, s16 count) {
    b = (s16)(b - 1);
    if (b < 0) b = (s16)(b + count);
    if (board_locked(b)) b = (s16)(b - 1);
    return b;
}
/* planche suivante ; au mode 7 (4 planches) une planche cachée verrouillée ramène à la première */
static s16 board_next(s16 b, int mode7) {
    b = (s16)(b + 1);
    if (mode7) {
        if (b >= 4) b = (s16)(b - 4);
        if (board_locked(b)) b = 0;
    } else {
        if (b >= 12) b = (s16)(b - 12);
        if (board_locked(b)) b = (s16)(b + 1);
    }
    if (b >= 12) b = (s16)(b - 12);
    return b;
}
/* pose la planche b du joueur i et son modèle : type * 6 + déco pour une planche normale, 18 + type pour la cachée
 * (la déco + 1 est mise de côté pendant ce temps, puis rendue) */
static void board_set(int i, s16 b) {
    s32 type = b / 4;
    s16 saved = rds16(SAVED_DECO(i));
    if (b % 4 == 3) {
        if (saved == 0) wr16(SAVED_DECO(i), (u16)(rds16(P_DESIGN(i)) % 6 + 1));
        wr16(P_DESIGN(i), (u16)(type + 18));
    } else if (saved != 0) {
        wr16(P_DESIGN(i), (u16)(saved + type * 6 - 1));
        wr16(SAVED_DECO(i), 0);
    } else {
        wr16(P_DESIGN(i), (u16)(rds16(P_DESIGN(i)) % 6 + type * 6));
    }
    wr16(P_BOARD(i), (u16)b);
}
/* gauche / droite (boutons appuyés `pressed`) : planche précédente / suivante du joueur i, avec un bruitage */
static void board_input(int i, u16 pressed, int mode7) {
    s16 b = rds16(P_BOARD(i));
    if (pressed & PAD_LEFT) {
        CALL2(PLAY_SFX, 3, 127);
        b = board_prev(b, mode7 ? 4 : 12);
    } else if (pressed & PAD_RIGHT) {
        CALL2(PLAY_SFX, 3, 127);
        b = board_next(b, mode7);
    }
    board_set(i, b);
}

/* 0x80069C00 : panneau de la planche (ligne line ; ligne active quand line & 15 = 3). Avec le bouton 0x0008 tenu,
 * gauche / droite changent la planche (mode 3 : chaque joueur avec sa manette ; sinon le joueur 1, 4 planches au
 * mode 7 ; pas pour les riders 5 et 6). Puis dessine le cadre, les vignettes de la planche (image et type) et, hors
 * mode 3, le modèle 3D de la planche, qui tourne quand la ligne est active ; renvoie la primitive suivante */
static u32 main_sel_board_panel(u32 tables, u32 p, u32 line) {
    SP -= 112;                        /* cadre du code d'origine : position et rotation du modèle */
    if (rds32(GAME_MODE) == 3) {
        if (((rd16(PAD1_HELD) & PAD_R1) || (rd16(PAD2_HELD) & PAD_R1)) && (line & 15) == 3) {
            if (rds16(PLAYER_RIDER(0)) < 5) board_input(0, rd16(PAD1_PRESSED), 0);
            if (rds16(PLAYER_RIDER(1)) < 5) board_input(1, rd16(PAD2_PRESSED), 0);
        }
    } else if ((rd16(PAD1_HELD) & PAD_R1) && (s16)line == 3 && (rd16(PAD1_PRESSED) & (PAD_LEFT | PAD_RIGHT)) &&
               rds16(PLAYER_RIDER(0)) < 5) {
        board_input(0, rd16(PAD1_PRESSED), rds32(GAME_MODE) == 7);
    }
    u32 pos = SP + 32, rot = SP + 48;
    wr32(pos, 2304); wr32(pos + 4, 320); wr32(pos + 8, 12704);
    wr16(rot, 0); wr16(rot + 2, 0); wr16(rot + 4, 512);

    /* cadre du panneau (mode 10 : en avant) ; la ligne 8 devient ensuite la ligne sombre 11 */
    s16 frame_mode;
    if (line & 0x3000) frame_mode = (line & 15) == 3 ? 10 : (s16)line;
    else if ((s16)line == 8) frame_mode = 10;
    else frame_mode = (s16)line;
    p = call7(MS_PANEL3_FRAME, tables, p, 198, 67, (u32)(s32)frame_mode, 0, 0);
    if (!(line & 0x3000) && (s16)line == 8) line = 11;

    if (rds32(GAME_MODE) == 3) {
        u32 m = (line & 15) == 3 ? 10 : 11;
        s16 b1 = rds16(P_BOARD(0)), b2 = rds16(P_BOARD(1));
        p = call7(MS_DRAW_RIDER_ICON, tables, p, 0, 276, 107, m, (u32)(s32)(s16)(b1 % 4));
        p = call7(MS_DRAW_RIDER_ICON, tables, p, 1, 276, 139, m, (u32)(s32)(s16)(b2 % 4));
        p = call7(MS_DRAW_RIDER_LABEL, tables, p, 0, 243, 108, m, (u32)(b1 / 4));
        p = call7(MS_DRAW_RIDER_LABEL, tables, p, 1, 243, 139, m, (u32)(b2 / 4));
        p = call7(MS_PLAYER_PIECE, tables, p, 210, 94, m, 0, m == 10);
        p = call7(MS_PLAYER_PIECE, tables, p, 210, 120, m, 1, m == 10);
    } else {
        u32 m = (u32)(s32)(s16)line;
        s16 b1 = rds16(P_BOARD(0));
        p = call7(MS_DRAW_RIDER_ICON, tables, p, 0, 276, 139, m, (u32)(s32)(s16)(b1 % 4));
        p = call7(MS_DRAW_RIDER_LABEL, tables, p, 0, 210, 108, m, (u32)(b1 / 4));
        /* modèle de la planche : en avant et qui tourne sur la ligne active */
        s16 sl = (s16)line;
        u32 light = sl == 3 ? 127 : sl == 11 ? 50 : 76;
        call7(MS_DRAW_MODEL, tables, light, (u32)(s32)rds16(P_DESIGN(0)), 0, pos, BOARD_ROT, rot);
        wr16(BOARD_ROT + 2, sl == 3 ? (u16)(rd16(BOARD_ROT + 2) + 96) : 0);
    }
    p = CALL3(MS_PANEL3_BARS, tables, p, (u32)(s32)(s16)line);
    SP += 112;
    return p;
}

/* ------------------------------------------------------------------------------------------------------------------
 * Préparation de l'écran de choix d'un élément */

/* adresse de l'entrée k de l'archive de l'overlay (table de décalages en mots au début) */
static u32 arc_entry(u32 arc, u32 k) { return arc + rd32(arc + 4 * k) * 4; }

/* les trois lumières de l'élément i prennent la couleur c du tableau ITEM_COLORS */
static void item_lights(s32 i, s32 c) {
    u32 l = MS_ITEM_LIGHTS + 48 * (u32)i;
    for (u32 j = 0; j < 48; j += 16) {
        wr32(l + j, 0); wr32(l + j + 4, 0); wr32(l + j + 8, 1);
        for (u32 k = 0; k < 3; k++) wr8(l + j + 12 + k, (u8)rd16(ITEM_COLORS + 6 * (u32)c + 2 * k));
    }
}

/* 0x80065F24 : prépare les éléments du choix selon le mode de jeu (archive arc : par élément un modèle TMD, entrées
 * 8, 10, 12…, et une image TIM, entrées 9, 11, 13…) : nombre et premier élément, images ; affiche l'image de
 * l'élément choisi, puis réserve et relie les modèles (GsDOBJ2, GsCOORDINATE2) et pose leurs lumières */
static void main_sel_init_items(u32 arc) {
    SP -= 184;                        /* cadre du code d'origine (copie des couleurs, modèles) */
    u32 tmd = SP + 16;                /* u32[10] : adresses des modèles TMD (sur la pile du jeu, comme l'origine) */
    switch (rd32(GAME_MODE)) {
    case 0:                           /* deux éléments, à partir de l'élément choisi */
        wr32(tmd + 4 * 0, arc_entry(arc, 8));
        wr32(tmd + 4 * 1, arc_entry(arc, 10));
        wr16(MS_ITEM_FIRST, rd16(SEL_ITEM));
        wr32(MS_ITEM_TIM, arc_entry(arc, 9));
        wr16(MS_ITEM_COUNT, 2);
        wr32(MS_ITEM_TIM + 4, arc_entry(arc, 11));
        break;
    case 2: case 3: case 4:           /* jusqu'à dix éléments, selon ce qui est débloqué */
        for (u32 k = 0; k < 10; k++) wr32(tmd + 4 * k, arc_entry(arc, 8 + 2 * k));
        for (u32 k = 0; k < 10; k++) wr32(MS_ITEM_TIM + 4 * k, arc_entry(arc, 9 + 2 * k));
        wr16(MS_ITEM_COUNT, rds16(ITEMS_FLAG) ? rd16(ITEMS_N_B) : rd16(ITEMS_N_A));
        wr16(MS_ITEM_FIRST, 0);
        break;
    case 5:                           /* trois éléments, numéros 10 à 12 */
        for (u32 k = 0; k < 3; k++) wr32(tmd + 4 * k, arc_entry(arc, 8 + 2 * k));
        for (u32 k = 0; k < 3; k++) wr32(MS_ITEM_TIM + 4 * k, arc_entry(arc, 9 + 2 * k));
        wr16(MS_ITEM_COUNT, 3);
        wr16(MS_ITEM_FIRST, 10);
        break;
    case 7: case 8:                   /* un seul élément, 14 ou 15 */
        wr16(MS_ITEM_COUNT, 1);
        wr32(tmd + 4 * 0, arc_entry(arc, 8));
        wr16(MS_ITEM_FIRST, rd32(GAME_MODE) == 7 ? 14 : 15);
        wr32(MS_ITEM_TIM, arc_entry(arc, 9));
        break;
    default:                          /* modes 1 et 6 : rien à préparer */
        break;
    }
    CALL1(MS_LOAD_TIM, rd32(MS_ITEM_TIM + 4 * (u32)(rds16(SEL_ITEM) - rds16(MS_ITEM_FIRST))));
    wr32(MS_ITEM_OBJ, CALL1(MALLOC, (u32)(s32)rds16(MS_ITEM_COUNT) << 4));
    wr32(MS_ITEM_COORD, CALL1(MALLOC, (u32)(s32)rds16(MS_ITEM_COUNT) * 80));
    for (s32 i = 0; i < rds16(MS_ITEM_COUNT); i++) {
        /* au mode 0, le second élément prend toujours la couleur 10 */
        item_lights(i, (rd32(GAME_MODE) == 0 && i == 1) ? 10 : rds16(MS_ITEM_FIRST) + i);
        CALL1(GS_MAP_MODELING_DATA, rd32(tmd + 4 * (u32)i) + 4);
        u32 coord = rd32(MS_ITEM_COORD) + 80 * (u32)i;
        CALL2(GS_INIT_COORD2, 0, coord);
        u32 obj = rd32(MS_ITEM_OBJ) + 16 * (u32)i;
        CALL3(GS_LINK_OBJECT4, rd32(tmd + 4 * (u32)i) + 12, obj, 0);
        obj = rd32(MS_ITEM_OBJ) + 16 * (u32)i;
        wr32(obj + 4, rd32(MS_ITEM_COORD) + 80 * (u32)i);
        wr32(obj, 0);
    }
    SP += 184;
}

static void main_sel_draw_model_(void) {
    main_sel_draw_model(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}
static void main_sel_draw_line_label_(void) { V0 = main_sel_draw_line_label(A0, A1, A2); }
static void main_sel_board_panel_(void)     { V0 = main_sel_board_panel(A0, A1, A2); }
static void main_sel_init_items_(void)      { main_sel_init_items(A0); }

const GameFn game_main_sel_g2[] = {
    { 0x80065F24, 544, 0x07E8131B, main_sel_init_items_,      "main_sel_init_items",      0,      31428 },
    { 0x80069C00, 870, 0x06C58CA4, main_sel_board_panel_,     "main_sel_board_panel",     OUT_V0, 10172 },
    { 0x8006F31C, 596, 0x3C4DC7C8, main_sel_draw_model_,      "main_sel_draw_model",      0,      8807 },
    { 0x80072024, 415, 0x4745AEBB, main_sel_draw_line_label_, "main_sel_draw_line_label", OUT_V0, 415 },
    { 0 } };
