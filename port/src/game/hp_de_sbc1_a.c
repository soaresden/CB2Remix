/* Généré par tools/copies.py depuis sbc1_a.c (overlay SBC1 -> HP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (HP.BIN, chargé à 0x8005AEA8) : préparation de la course et des riders, image du joueur
 * (décor, objets, riders, effets, sprites), caméras (modes, suivi, filtres), physique du rider (pesanteur, vitesse,
 * pente), classement et adversaires.
 *
 * Rider (u32 de HP_RIDERS, 18716 octets) : +40 / +304 sol (88 octets), +60 s16 segment, +128 / +216 boutons
 * (image, précédente), +474 s16 cap, +1752 caméra, +3148 s16 à l'envers, +18640.. poussée, +18656.. vitesse x y z,
 * +18700 modèle, +18712 données du joueur. Les fonctions qui appellent gardent le cadre de pile du code d'origine
 * (SP abaissé d'autant dès l'entrée) : certaines appelées lisent des mots de pile jamais écrits.
 *
 * Les noms Gs… des fonctions de l'exe viennent de la bibliothèque graphique étendue de Sony (libgs) : reconnus à leur
 * forme et à leurs arguments (pas de message de débogage), donc probables. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define CLEAR_OTAG_R        0x80029DC0u   /* ClearOTagR(ot, n) */
#define GS_GET_ACTIVE_BUFF  0x8002E228u   /* GsGetActiveBuff() : numéro du tampon d'image actif (0 ou 1) */
#define GS_SET_WORK_BASE    0x8002F820u   /* GsSetWorkBase(p) : zone où écrire les primitives */
#define READ_GEOM_OFFSET    0x800201FCu   /* ReadGeomOffset(&x, &y) : centre de l'écran du GTE */
#define HP_DRAW_RIDER_SHADOW  0x8006AB20u   /* ombre / effet du rider ; renvoie un pointeur gardé en +480 */
#define HP_DRAW_FX_PACKET     0x8007EE78u   /* écrit des primitives à partir de GS_PACKET_P ; renvoie la suite */
#define HP_FX_7               0x80080B7Cu
#define HP_FX_9               0x80080C68u
#define HP_FX_9_EXTRA         0x80080D28u
#define HP_DRAW_COURSE_SPRITES 0x8008091Cu
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define HP_OT_SHIFT       0x8009374Cu   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define HP_SCRATCH_IDX    0x80093750u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define HP_FX_PARAM       0x80093D78u   /* s16 : paramètre des effets (passé à plusieurs routines de tri) */
#define HP_COUNTER        0x80093C14u   /* u32 : compteur (posé ou augmenté sans débordement) */
#define HP_SETTING        0x80099870u   /* s32 : réglage posé par hp_set_setting (ni négatif ni 1) */
#define HP_FX_TABLE       0x80091C44u   /* 4 x { s16 type, s16 numéro } : effets à afficher */
#define HP_GS_OT          0x8009AB04u   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define HP_PACKET_AREA    0x8009AB40u   /* 2 x u32 : zones des primitives des deux tampons */
#define HP_RIDERS         0x8009BC58u   /* u32[] : riders affichés (pointeurs) */
#define HP_FX_OBJ         0x8009BE6Cu   /* u32 : objet de l'effet supplémentaire du type 9 */
#define HP_CUR_OT         0x8009BE4Cu   /* u32 : GsOT de l'image en cours */
#define HP_COURSE         0x8009BE9Cu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define HP_GEOM_OFS_X     0x8009BEA0u   /* s32 : centre de l'écran gardé (x) */
#define HP_GEOM_OFS_Y     0x8009BEA8u   /* s32 : (y) */
#define SET_LIGHT_ANGLES    0x8002E700u   /* matrice des lumières à partir d'angles (pile de matrices autour) */
#define HP_DRAW_SCENE_OBJ  0x8005DD44u  /* affiche un objet du décor (5 arguments de plus sur la pile) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define HP_VIEW           0x8009AB34u   /* s16[10] : centres et tailles des vues (écran partagé) */
#define HP_PLACED_N       0x8009AB48u   /* s32 : nombre d'objets affichés dans l'image */
#define HP_PLACED         0x8009AB4Cu   /* u32 : 20 numéros d'objets affichés (-1 : libre) */
#define HP_PLACING        0x8009ABB0u   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define HP_COURSE_OBJS    0x8009BC38u   /* u32 : table des objets par décor (56 octets : +12 3 x s16 numéros) */
#define HP_PLACE_ARG      0x8009BEA4u   /* u32 : argument de l'affichage du décor */

/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

static s32 course_track(void) { return rds16(rd32(HP_COURSE) + 20); }

/* 0x8005BAF4 : début d'image : la zone des primitives et la table d'ordre du tampon actif, table vidée (2048 entrées) */
static void hp_begin_frame(void) {
    s32 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL1(GS_SET_WORK_BASE, rd32(HP_PACKET_AREA + 4 * buf));
    u32 ot = HP_GS_OT + 20 * buf;
    for (int i = 0; i < 1; i++, ot += 40) {           /* une seule table par image */
        wr32(HP_CUR_OT + 4 * i, ot);
        CALL2(CLEAR_OTAG_R, rd32(ot + GSOT_ORG), 2048);
    }
}

/* 0x8005BB8C : compteur : mode 0 = le poser à v ; mode 1 = lui ajouter v s'il ne déborde pas ; renvoie sa valeur */
static u32 hp_counter(u32 v, u32 mode) {
    if (mode == 0) wr32(HP_COUNTER, v);
    else if (mode == 1) {
        u32 c = rd32(HP_COUNTER);
        if (c < ~v) wr32(HP_COUNTER, c + v);
    }
    return rd32(HP_COUNTER);
}

/* 0x8005BC2C : pose le réglage (les valeurs négatives et 1 sont ignorées) */
static void hp_set_setting(s32 v) {
    if (v >= 0 && v != 1) wr32(HP_SETTING, (u32)v);
}

/* 0x8005DB50 : 0 si l'effet (type, numéro) existe sur cette piste, -1 sinon */
static s32 hp_fx_valid(s32 type, u32 num) {
    switch (type) {
    case 0: return num - 113 < 17 ? 0 : -1;
    case 7: return num - 48 < 5 ? 0 : -1;
    case 8: return num - 100 < 6 ? 0 : -1;
    case 9: return (num - 4 < 48 || num - 57 < 16 || num - 80 < 115) ? 0 : -1;
    default: return -1;
    }
}

/* 0x8005E64C : affiche les effets de la table HP_FX_TABLE qui correspondent à (type, numéro) */
static void hp_draw_fx(u32 a0, u32 a1, s32 type, s32 num) {
    for (u32 k = 0; k < 16; k += 4) {
        if (type != rds16(HP_FX_TABLE + k) || num != rds16(HP_FX_TABLE + k + 2)) continue;
        if (type == 2)
            wr32(GS_PACKET_P, CALL4(HP_DRAW_FX_PACKET, a0, (u32)(s32)rds16(HP_FX_PARAM), rd32(GS_PACKET_P), a1));
        else if (type == 7) CALL0(HP_FX_7);       /* arguments laissés dans A0..A3 */
        else if (type == 9) CALL0(HP_FX_9);
    }
    if (type == 9 && ((u32)num - 142 < 3 || (u32)num - 180 < 5)) CALL1(HP_FX_9_EXTRA, rd32(HP_FX_OBJ));
}

/* 0x8005E8C4 : -1 si p et q (+20 : x, y, z) sont du même côté du plan de normale n, 0 sinon (p nul : origine) */
static s32 hp_same_side(u32 p, u32 q, u32 n) {
    u32 px = 0, py = 0, pz = 0;
    if (p) { px = rd32(p); py = rd32(p + 4); pz = rd32(p + 8); }
    u32 nx = rd32(n), ny = rd32(n + 4), nz = rd32(n + 8);
    u32 d = 0u - ((px - nx) * nx + (py - ny) * ny + (pz - nz) * nz);
    s32 sp = (s32)(px * nx + py * ny + pz * nz + d);
    s32 sq = (s32)(rd32(q + 20) * nx + rd32(q + 24) * ny + rd32(q + 28) * nz + d);
    if (sp > 0 && sq >= 0) return -1;
    if (sp < 0 && sq <= 0) return -1;
    return 0;
}

/* 0x8005E784 : sprites propres à certaines pistes (pistes 3 et 4, selon la position du rider), courses de genre 1 ou 2 */
static void hp_draw_track_sprites(u32 ot, u32 r) {
    SP -= 48;
    s32 which = -1, flag = 0, skip = 0;
    s32 shift = rds32(HP_OT_SHIFT) + 3;
    s32 track = course_track();
    s32 pos = rds16(r + 60);
    if (track == 3) {
        skip = 8;
        if ((u32)(pos - 99) < 12) { which = 0; flag = -1; }
        else if (pos >= 148) { which = 1; flag = -1; }
    } else if (track == 4 && pos == 83) {
        which = 0; flag = -1; skip = 48;
    }
    u32 kind = rd32(rd32(HP_COURSE) + 24);
    if (kind - 1 < 2 && which >= 0) {
        u32 ofs = (u32)skip * 4;
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + ofs);
        wr32(SP + 16, r + 44);
        wr32(SP + 20, (u32)shift);
        wr32(SP + 24, 0x1F800000u + rd32(HP_SCRATCH_IDX) * 4);
        CALL4(HP_DRAW_COURSE_SPRITES, ot, (u32)which, (u32)((s32)(flag << 16) >> 31), (u32)(s32)rds16(HP_FX_PARAM));
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - ofs);
    }
    SP += 48;
}

/* 0x8005F410 : ombre des riders affichés (un seul ici) ; en mode 2, a1 n'est passé que si l'état du rider n'est pas 3 */
static void hp_draw_shadows(s32 mode, u32 a1) {
    SP -= 56;
    for (int i = 0; i < 1; i++) {
        u32 r = rd32(HP_RIDERS + 4 * i);
        u32 arg = 0;
        if (i == 0 && mode == 2) arg = rds16(rd32(r + 1752)) != 3 ? a1 : 0;
        wr32(SP + 16, 0);
        wr32(r + 480, CALL4(HP_DRAW_RIDER_SHADOW, rd32(HP_CUR_OT), r, arg, 0));
    }
    SP += 56;
}

/* 0x8005F95C : relie une caméra c au rider r (copie de sa position +112..+124, pointeur +4736, numéro +4740) */
static void hp_attach_camera(u32 c, u32 r, u32 v) {
    for (int i = 0; i < 4; i++) wr32(c + 4 * i, rd32(r + 112 + 4 * i));
    wr16(c + 1260, rd16(r + 4740));
    u32 p = rd32(r + 4736);
    wr32(c + 1264, p);
    wr32(p + 28, (u32)(s32)rds16(c + 1260));
    wr32(rd32(c + 1264) + 72, v);
}

/* 0x8005FDBC : prépare une caméra (cibles vidées, 4 positions identiques, centre de l'écran gardé) */
static void hp_init_camera(u32 c, u32 a1, u32 a2, u32 a3) {
    u32 a4 = game_arg(4), a5 = game_arg(5);
    SP -= 24;
    for (int i = 0; i < 16; i++) { wr32(c + 136 + 4 * i, 0); wr32(c + 200 + 4 * i, 0); }
    wr32(c + 272, c + 264);
    for (int i = 3; i >= 0; i--) wr16(c + 264 + 2 * i, 0);
    s32 h = rds16(c + 132);
    wr16(c + 276, (u16)a1);
    wr32(c + 280, a2);
    wr32(c + 300, a3); wr32(c + 304, a4); wr32(c + 308, a5);
    wr16(c + 312, 0); wr16(c + 314, 0); wr16(c + 316, 0);
    wr32(c + 320, 1);
    wr32(c + 284, (u32)-h);
    for (int k = 1; k < 4; k++)                       /* historique de 4 positions (24 octets chacune) */
        for (int i = 0; i < 6; i++) wr32(c + 300 + 24 * k + 4 * i, rd32(c + 300 + 4 * i));
    wr32(c + 396, (u32)-1);
    wr32(c + 288, (u32)-10);
    wr32(c + 292, 0); wr32(c + 296, 0);
    for (int i = 0; i < 5; i++) wr32(c + 400 + 4 * i, 0);
    CALL2(READ_GEOM_OFFSET, HP_GEOM_OFS_X, HP_GEOM_OFS_Y);
    SP += 24;
}

/* 0x800601E0 : ajoute une position (3 mots) à l'historique circulaire de 4 positions de la caméra */
static void hp_camera_push(u32 c, u32 pos) {
    s32 i = rds32(c + 396) + 1;
    if (i >= 4) i = 0;
    wr32(c + 396, (u32)i);
    u32 e = c + 24 * (u32)i;
    wr32(e + 300, rd32(pos)); wr32(e + 304, rd32(pos + 4)); wr32(e + 308, rd32(pos + 8));
}

/* 0x8005BDFC : centres et tailles des vues : 1 = écran partagé en deux colonnes, 2 = en deux lignes, sinon une vue */
static void hp_set_views(s32 split) {
    s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
    u32 v = HP_VIEW;
    wr16(v + 4, 0); wr16(v + 6, 0);
    if (split == 1) {
        wr16(v, (u16)(w / 4)); wr16(v + 2, (u16)(h / 2));
        wr16(v + 8, (u16)(w / 2)); wr16(v + 10, (u16)h);
        wr16(v + 12, (u16)(w / 2)); wr16(v + 14, 0);
        wr16(v + 16, (u16)(w / 2)); wr16(v + 18, (u16)h);
    } else if (split == 2) {
        wr16(v, (u16)(w / 2)); wr16(v + 2, (u16)(h / 4));
        wr16(v + 8, (u16)w); wr16(v + 10, (u16)(h / 2));
        wr16(v + 12, 0); wr16(v + 14, (u16)(h / 2));
        wr16(v + 16, (u16)w); wr16(v + 18, (u16)(h / 2));
    } else {
        wr16(v, (u16)(w / 2)); wr16(v + 2, (u16)(h / 2));
        wr16(v + 8, (u16)w); wr16(v + 10, (u16)h);
    }
}

/* 0x8005DBF4 : affiche le décor (à chaque image) : lumières, les 3 objets fixes du décor a4 (numéros >= 0), puis
 * le décor a4 lui-même */
static void hp_draw_scenery(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 obj = game_arg(4);
    SP -= 72;
    wr32(HP_PLACED_N, 0);
    u32 placed = rd32(HP_PLACED);
    for (int i = 19; i >= 0; i--) wr32(placed + 4 * i, (u32)-1);
    CALL1(SET_LIGHT_ANGLES, LIGHT_ANGLES);
    wr32(HP_PLACING, (u32)-1);
    for (int k = 0; k < 3; k++) {
        s32 id = rds16(rd32(HP_COURSE_OBJS) + obj * 56 + 2 * k + 12);
        if (id < 0) continue;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, 1); wr32(SP + 28, 0); wr32(SP + 32, 0);
        CALL4(HP_DRAW_SCENE_OBJ, a0, a1, a2, (u32)id);
    }
    wr32(HP_PLACING, obj);
    wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, rd32(HP_PLACE_ARG)); wr32(SP + 28, a3); wr32(SP + 32, 2);
    CALL4(HP_DRAW_SCENE_OBJ, a0, a1, a2, obj);
    SP += 72;
}

static void hp_begin_frame_(void) { FRAME(40, hp_begin_frame()); }
static void hp_counter_(void)           { V0 = hp_counter(A0, A1); }
static void hp_set_setting_(void)       { hp_set_setting((s32)A0); }
static void hp_fx_valid_(void)          { V0 = (u32)hp_fx_valid((s32)A0, A1); }
static void hp_draw_fx_(void) { FRAME(40, hp_draw_fx(A0, A1, (s32)A2, (s32)A3)); }
static void hp_same_side_(void)         { V0 = (u32)hp_same_side(A0, A1, A2); }
static void hp_draw_track_sprites_(void){ hp_draw_track_sprites(A0, A1); }
static void hp_draw_shadows_(void)      { hp_draw_shadows((s32)A0, A1); }
static void hp_attach_camera_(void)     { hp_attach_camera(A0, A1, A2); }
static void hp_init_camera_(void)       { hp_init_camera(A0, A1, A2, A3); }
static void hp_camera_push_(void)       { hp_camera_push(A0, A1); }
static void hp_set_views_(void)         { hp_set_views((s32)A0); }
static void hp_draw_scenery_(void)     { hp_draw_scenery(A0, A1, A2, A3); }

const GameFn game_hp_de_sbc1_a[] = {
    { 0x8005BAF4, 38, 0xEE8D7D42, hp_begin_frame_,        "hp_begin_frame",        0,      160 },
    { 0x8005BB8C, 22, 0x5801223C, hp_counter_,            "hp_counter",            OUT_V0, 10 },
    { 0x8005BC2C,  8, 0xE9DD83D5, hp_set_setting_,        "hp_set_setting",        0,      8 },
    { 0x8005BDFC, 125, 0x1205B489, hp_set_views_,        "hp_set_views",          0,      31 },
    { 0x8005DB50, 41, 0xABBD2AF3, hp_fx_valid_,           "hp_fx_valid",           OUT_V0, 16 },
    { 0x8005DBF4, 84, 0x40F321F0, hp_draw_scenery_,     "hp_draw_scenery",      0,      157421 },
    { 0x8005E64C, 78, 0xC7E4AF67, hp_draw_fx_,            "hp_draw_fx",            0,      63 },
    { 0x8005E784, 80, 0xE7BF6A76, hp_draw_track_sprites_, "hp_draw_track_sprites", 0,      39 },
    { 0x8005E8C4, 75, 0x7F5B5A39, hp_same_side_,          "hp_same_side",          OUT_V0, 65 },
    { 0x8005F410, 51, 0xD8778CCC, hp_draw_shadows_,       "hp_draw_shadows",       0,      173 },
    { 0x8005F95C, 19, 0xF4C75D9B, hp_attach_camera_,      "hp_attach_camera",      0,      19 },
    { 0x8005FDBC, 72, 0x845049E3, hp_init_camera_,        "hp_init_camera",        0,      214 },
    { 0x800601E0, 19, 0xAD2AC1CF, hp_camera_push_,        "hp_camera_push",        0,      19 },
    { 0 } };
