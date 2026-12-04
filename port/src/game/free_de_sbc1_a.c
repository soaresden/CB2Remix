/* Généré par tools/copies.py depuis sbc1_a.c (overlay SBC1 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (FREE.BIN, chargé à 0x8005AEA8) : préparation de la course et des riders, image du joueur
 * (décor, objets, riders, effets, sprites), caméras (modes, suivi, filtres), physique du rider (pesanteur, vitesse,
 * pente), classement et adversaires.
 *
 * Rider (u32 de FREE_RIDERS, 18716 octets) : +40 / +304 sol (88 octets), +60 s16 segment, +128 / +216 boutons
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
#define FREE_DRAW_FX_PACKET     0x8007FD34u   /* écrit des primitives à partir de GS_PACKET_P ; renvoie la suite */
#define FREE_FX_7               0x80081A38u
#define FREE_FX_9               0x80081B24u
#define FREE_FX_9_EXTRA         0x80081BE4u
#define FREE_DRAW_COURSE_SPRITES 0x800817D8u
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define FREE_OT_SHIFT       0x8009818Cu   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define FREE_SCRATCH_IDX    0x80098190u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define FREE_FX_PARAM       0x800987B8u   /* s16 : paramètre des effets (passé à plusieurs routines de tri) */
#define FREE_COUNTER        0x80098654u   /* u32 : compteur (posé ou augmenté sans débordement) */
#define FREE_SETTING        0x8009E23Cu   /* s32 : réglage posé par free_set_setting (ni négatif ni 1) */
#define FREE_FX_TABLE       0x80096530u   /* 4 x { s16 type, s16 numéro } : effets à afficher */
#define FREE_GS_OT          0x800A2C6Cu   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define FREE_PACKET_AREA    0x800A2CA8u   /* 2 x u32 : zones des primitives des deux tampons */
#define FREE_FX_OBJ         0x800A3FBCu   /* u32 : objet de l'effet supplémentaire du type 9 */
#define FREE_CUR_OT         0x800A3F9Cu   /* u32 : GsOT de l'image en cours */
#define FREE_COURSE         0x800A3FECu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define FREE_GEOM_OFS_X     0x800A3FF0u   /* s32 : centre de l'écran gardé (x) */
#define FREE_GEOM_OFS_Y     0x800A3FF8u   /* s32 : (y) */
#define SET_LIGHT_ANGLES    0x8002E700u   /* matrice des lumières à partir d'angles (pile de matrices autour) */
#define FREE_DRAW_SCENE_OBJ  0x8005E0A8u  /* affiche un objet du décor (5 arguments de plus sur la pile) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define FREE_VIEW           0x800A2C9Cu   /* s16[10] : centres et tailles des vues (écran partagé) */
#define FREE_PLACED_N       0x800A2CB0u   /* s32 : nombre d'objets affichés dans l'image */
#define FREE_PLACED         0x800A2CB4u   /* u32 : 20 numéros d'objets affichés (-1 : libre) */
#define FREE_PLACING        0x800A2D18u   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define FREE_COURSE_OBJS    0x800A3D78u   /* u32 : table des objets par décor (56 octets : +12 3 x s16 numéros) */
#define FREE_PLACE_ARG      0x800A3FF4u   /* u32 : argument de l'affichage du décor */

/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

static s32 course_track(void) { return rds16(rd32(FREE_COURSE) + 20); }

/* 0x8005BCCC : début d'image : la zone des primitives et la table d'ordre du tampon actif, table vidée (2048 entrées) */
static void free_begin_frame(void) {
    s32 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL1(GS_SET_WORK_BASE, rd32(FREE_PACKET_AREA + 4 * buf));
    u32 ot = FREE_GS_OT + 20 * buf;
    for (int i = 0; i < 1; i++, ot += 40) {           /* une seule table par image */
        wr32(FREE_CUR_OT + 4 * i, ot);
        CALL2(CLEAR_OTAG_R, rd32(ot + GSOT_ORG), 2048);
    }
}

/* 0x8005BD64 : compteur : mode 0 = le poser à v ; mode 1 = lui ajouter v s'il ne déborde pas ; renvoie sa valeur */
static u32 free_counter(u32 v, u32 mode) {
    if (mode == 0) wr32(FREE_COUNTER, v);
    else if (mode == 1) {
        u32 c = rd32(FREE_COUNTER);
        if (c < ~v) wr32(FREE_COUNTER, c + v);
    }
    return rd32(FREE_COUNTER);
}

/* 0x8005BE04 : pose le réglage (les valeurs négatives et 1 sont ignorées) */
static void free_set_setting(s32 v) {
    if (v >= 0 && v != 1) wr32(FREE_SETTING, (u32)v);
}

/* 0x8005DEB4 : 0 si l'effet (type, numéro) existe sur cette piste, -1 sinon */
static s32 free_fx_valid(s32 type, u32 num) {
    switch (type) {
    case 0: return num - 113 < 17 ? 0 : -1;
    case 7: return num - 48 < 5 ? 0 : -1;
    case 8: return num - 100 < 6 ? 0 : -1;
    case 9: return (num - 4 < 48 || num - 57 < 16 || num - 80 < 115) ? 0 : -1;
    default: return -1;
    }
}

/* 0x8005E9B0 : affiche les effets de la table FREE_FX_TABLE qui correspondent à (type, numéro) */
static void free_draw_fx(u32 a0, u32 a1, s32 type, s32 num) {
    for (u32 k = 0; k < 16; k += 4) {
        if (type != rds16(FREE_FX_TABLE + k) || num != rds16(FREE_FX_TABLE + k + 2)) continue;
        if (type == 2)
            wr32(GS_PACKET_P, CALL4(FREE_DRAW_FX_PACKET, a0, (u32)(s32)rds16(FREE_FX_PARAM), rd32(GS_PACKET_P), a1));
        else if (type == 7) CALL0(FREE_FX_7);       /* arguments laissés dans A0..A3 */
        else if (type == 9) CALL0(FREE_FX_9);
    }
    if (type == 9 && ((u32)num - 142 < 3 || (u32)num - 180 < 5)) CALL1(FREE_FX_9_EXTRA, rd32(FREE_FX_OBJ));
}

/* 0x8005EC28 : -1 si p et q (+20 : x, y, z) sont du même côté du plan de normale n, 0 sinon (p nul : origine) */
static s32 free_same_side(u32 p, u32 q, u32 n) {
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

/* 0x8005EAE8 : sprites propres à certaines pistes (pistes 3 et 4, selon la position du rider), courses de genre 1 ou 2 */
static void free_draw_track_sprites(u32 ot, u32 r) {
    SP -= 48;
    s32 which = -1, flag = 0, skip = 0;
    s32 shift = rds32(FREE_OT_SHIFT) + 3;
    s32 track = course_track();
    s32 pos = rds16(r + 60);
    if (track == 3) {
        skip = 8;
        if ((u32)(pos - 99) < 12) { which = 0; flag = -1; }
        else if (pos >= 148) { which = 1; flag = -1; }
    } else if (track == 4 && pos == 83) {
        which = 0; flag = -1; skip = 48;
    }
    u32 kind = rd32(rd32(FREE_COURSE) + 24);
    if (kind - 1 < 2 && which >= 0) {
        u32 ofs = (u32)skip * 4;
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + ofs);
        wr32(SP + 16, r + 44);
        wr32(SP + 20, (u32)shift);
        wr32(SP + 24, 0x1F800000u + rd32(FREE_SCRATCH_IDX) * 4);
        CALL4(FREE_DRAW_COURSE_SPRITES, ot, (u32)which, (u32)((s32)(flag << 16) >> 31), (u32)(s32)rds16(FREE_FX_PARAM));
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - ofs);
    }
    SP += 48;
}

/* 0x8005FDE0 : relie une caméra c au rider r (copie de sa position +112..+124, pointeur +4736, numéro +4740) */
static void free_attach_camera(u32 c, u32 r, u32 v) {
    for (int i = 0; i < 4; i++) wr32(c + 4 * i, rd32(r + 112 + 4 * i));
    wr16(c + 1260, rd16(r + 4740));
    u32 p = rd32(r + 4736);
    wr32(c + 1264, p);
    wr32(p + 28, (u32)(s32)rds16(c + 1260));
    wr32(rd32(c + 1264) + 72, v);
}

/* 0x800603FC : prépare une caméra (cibles vidées, 4 positions identiques, centre de l'écran gardé) */
static void free_init_camera(u32 c, u32 a1, u32 a2, u32 a3) {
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
    CALL2(READ_GEOM_OFFSET, FREE_GEOM_OFS_X, FREE_GEOM_OFS_Y);
    SP += 24;
}

/* 0x80060820 : ajoute une position (3 mots) à l'historique circulaire de 4 positions de la caméra */
static void free_camera_push(u32 c, u32 pos) {
    s32 i = rds32(c + 396) + 1;
    if (i >= 4) i = 0;
    wr32(c + 396, (u32)i);
    u32 e = c + 24 * (u32)i;
    wr32(e + 300, rd32(pos)); wr32(e + 304, rd32(pos + 4)); wr32(e + 308, rd32(pos + 8));
}

/* 0x8005BFD4 : centres et tailles des vues : 1 = écran partagé en deux colonnes, 2 = en deux lignes, sinon une vue */
static void free_set_views(s32 split) {
    s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
    u32 v = FREE_VIEW;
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

/* 0x8005DF58 : affiche le décor (à chaque image) : lumières, les 3 objets fixes du décor a4 (numéros >= 0), puis
 * le décor a4 lui-même */
static void free_draw_scenery(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 obj = game_arg(4);
    SP -= 72;
    wr32(FREE_PLACED_N, 0);
    u32 placed = rd32(FREE_PLACED);
    for (int i = 19; i >= 0; i--) wr32(placed + 4 * i, (u32)-1);
    CALL1(SET_LIGHT_ANGLES, LIGHT_ANGLES);
    wr32(FREE_PLACING, (u32)-1);
    for (int k = 0; k < 3; k++) {
        s32 id = rds16(rd32(FREE_COURSE_OBJS) + obj * 56 + 2 * k + 12);
        if (id < 0) continue;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, 1); wr32(SP + 28, 0); wr32(SP + 32, 0);
        CALL4(FREE_DRAW_SCENE_OBJ, a0, a1, a2, (u32)id);
    }
    wr32(FREE_PLACING, obj);
    wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, rd32(FREE_PLACE_ARG)); wr32(SP + 28, a3); wr32(SP + 32, 2);
    CALL4(FREE_DRAW_SCENE_OBJ, a0, a1, a2, obj);
    SP += 72;
}

/* 0x8006086C : filtre d'une valeur de la caméra : historique de 4 valeurs (+264) ; target y entre (les valeurs qui
 * la dépassent dans le sens de la tendance sont ramenées à elle), la plus ancienne en sort ; cur s'en rapproche
 * (d'un coup si l'écart est < 6, sinon de 5 + écart/64) ; renvoie la nouvelle valeur */
static s32 free_camera_filter(u32 c, s32 target, s32 cur) {
    u32 h = c + 264;
    s32 trend = rds16(h) - cur;
    for (int i = 1; i < 4; i++) {
        s32 v = rds16(h + 2 * i);
        if (v == cur) continue;
        if (trend == 0) trend = v - cur;
        else if ((s32)((u32)trend * (u32)(v - cur)) < 0) { trend = 0; break; }   /* tendance contradictoire */
    }
    if (trend != 0) {
        int j = 0;
        if (trend > 0) while (j < 4 && !(target < rds16(h + 2 * j))) j++;
        else           while (j < 4 && !(rds16(h + 2 * j) < target)) j++;
        for (; j < 4; j++) wr16(h + 2 * j, (u16)target);
    }
    s32 old = rds16(h);
    for (int j = 0; j < 3; j++) wr16(h + 2 * j, rd16(h + 2 * j + 2));
    wr16(h + 6, (u16)target);
    if (old < cur) {
        s32 d = cur - old;
        return d < 6 ? old : cur - 5 - (d >> 6);
    }
    s32 d = old - cur;
    return d < 6 ? old : cur + 5 + (d >> 6);
}

static void free_begin_frame_(void) { FRAME(40, free_begin_frame()); }
static void free_counter_(void)           { V0 = free_counter(A0, A1); }
static void free_set_setting_(void)       { free_set_setting((s32)A0); }
static void free_fx_valid_(void)          { V0 = (u32)free_fx_valid((s32)A0, A1); }
static void free_draw_fx_(void) { FRAME(40, free_draw_fx(A0, A1, (s32)A2, (s32)A3)); }
static void free_same_side_(void)         { V0 = (u32)free_same_side(A0, A1, A2); }
static void free_draw_track_sprites_(void){ free_draw_track_sprites(A0, A1); }
static void free_attach_camera_(void)     { free_attach_camera(A0, A1, A2); }
static void free_init_camera_(void)       { free_init_camera(A0, A1, A2, A3); }
static void free_camera_push_(void)       { free_camera_push(A0, A1); }
static void free_set_views_(void)         { free_set_views((s32)A0); }
static void free_draw_scenery_(void)     { free_draw_scenery(A0, A1, A2, A3); }
static void free_camera_filter_(void)     { V0 = (u32)free_camera_filter(A0, (s32)A1, (s32)A2); }

const GameFn game_free_de_sbc1_a[] = {
    { 0x8005BCCC, 38, 0x8BFA9218, free_begin_frame_,        "free_begin_frame",        0,      160 },
    { 0x8005BD64, 22, 0x62D4AE16, free_counter_,            "free_counter",            OUT_V0, 10 },
    { 0x8005BE04,  8, 0xC03973D3, free_set_setting_,        "free_set_setting",        0,      8 },
    { 0x8005BFD4, 125, 0x424C0A0F, free_set_views_,        "free_set_views",          0,      31 },
    { 0x8005DEB4, 41, 0x2004C8F1, free_fx_valid_,           "free_fx_valid",           OUT_V0, 15 },
    { 0x8005DF58, 84, 0xC0F5AF00, free_draw_scenery_,     "free_draw_scenery",      0,      178311 },
    { 0x8005E9B0, 78, 0x8C20BAB8, free_draw_fx_,            "free_draw_fx",            0,      63 },
    { 0x8005EAE8, 80, 0x7FE77C10, free_draw_track_sprites_, "free_draw_track_sprites", 0,      41 },
    { 0x8005EC28, 75, 0xC55A1B81, free_same_side_,          "free_same_side",          OUT_V0, 65 },
    { 0x8005FDE0, 19, 0xF4C75D9B, free_attach_camera_,      "free_attach_camera",      0,      19 },
    { 0x800603FC, 72, 0x2DDC4D93, free_init_camera_,        "free_init_camera",        0,      214 },
    { 0x80060820, 19, 0xAD2AC1CF, free_camera_push_,        "free_camera_push",        0,      19 },
    { 0x8006086C, 124, 0xED34C8F1, free_camera_filter_,    "free_camera_filter",      OUT_V0, 115 },
    { 0 } };
