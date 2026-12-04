/* Généré par tools/copies.py depuis sbc1_a.c (overlay SBC1 -> SBC2) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (SBC2.BIN, chargé à 0x8005AEA8) : préparation de la course et des riders, image du joueur
 * (décor, objets, riders, effets, sprites), caméras (modes, suivi, filtres), physique du rider (pesanteur, vitesse,
 * pente), classement et adversaires.
 *
 * Rider (u32 de SBC2_RIDERS, 18716 octets) : +40 / +304 sol (88 octets), +60 s16 segment, +128 / +216 boutons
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
#define SBC2_DRAW_FX_PACKET     0x8007FBCCu   /* écrit des primitives à partir de GS_PACKET_P ; renvoie la suite */
#define SBC2_FX_7               0x800818D0u
#define SBC2_FX_9               0x800819BCu
#define SBC2_FX_9_EXTRA         0x80081A7Cu
#define SBC2_DRAW_COURSE_SPRITES 0x80081670u
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define SBC2_OT_SHIFT       0x8008EB88u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define SBC2_SCRATCH_IDX    0x8008EC0Cu   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define SBC2_FX_PARAM       0x8008F2E4u   /* s16 : paramètre des effets (passé à plusieurs routines de tri) */
#define SBC2_COUNTER        0x8008F180u   /* u32 : compteur (posé ou augmenté sans débordement) */
#define SBC2_SETTING        0x80091458u   /* s32 : réglage posé par sbc2_set_setting (ni négatif ni 1) */
#define SBC2_FX_TABLE       0x8008D224u   /* 4 x { s16 type, s16 numéro } : effets à afficher */
#define SBC2_GS_OT          0x8009A8ACu   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define SBC2_PACKET_AREA    0x8009A8E8u   /* 2 x u32 : zones des primitives des deux tampons */
#define SBC2_FX_OBJ         0x8009BBC4u   /* u32 : objet de l'effet supplémentaire du type 9 */
#define SBC2_CUR_OT         0x8009BBA4u   /* u32 : GsOT de l'image en cours */
#define SBC2_COURSE         0x8009BBFCu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define SBC2_GEOM_OFS_X     0x8009BC00u   /* s32 : centre de l'écran gardé (x) */
#define SBC2_GEOM_OFS_Y     0x8009BC08u   /* s32 : (y) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define SBC2_VIEW           0x8009A8DCu   /* s16[10] : centres et tailles des vues (écran partagé) */

/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

static s32 course_track(void) { return rds16(rd32(SBC2_COURSE) + 20); }

/* 0x8005BD7C : début d'image : la zone des primitives et la table d'ordre du tampon actif, table vidée (2048 entrées) */
static void sbc2_begin_frame(void) {
    s32 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL1(GS_SET_WORK_BASE, rd32(SBC2_PACKET_AREA + 4 * buf));
    u32 ot = SBC2_GS_OT + 20 * buf;
    for (int i = 0; i < 1; i++, ot += 40) {           /* une seule table par image */
        wr32(SBC2_CUR_OT + 4 * i, ot);
        CALL2(CLEAR_OTAG_R, rd32(ot + GSOT_ORG), 2048);
    }
}

/* 0x8005BE14 : compteur : mode 0 = le poser à v ; mode 1 = lui ajouter v s'il ne déborde pas ; renvoie sa valeur */
static u32 sbc2_counter(u32 v, u32 mode) {
    if (mode == 0) wr32(SBC2_COUNTER, v);
    else if (mode == 1) {
        u32 c = rd32(SBC2_COUNTER);
        if (c < ~v) wr32(SBC2_COUNTER, c + v);
    }
    return rd32(SBC2_COUNTER);
}

/* 0x8005BEB4 : pose le réglage (les valeurs négatives et 1 sont ignorées) */
static void sbc2_set_setting(s32 v) {
    if (v >= 0 && v != 1) wr32(SBC2_SETTING, (u32)v);
}

/* 0x8005E2B0 : 0 si l'effet (type, numéro) existe sur cette piste, -1 sinon */
static s32 sbc2_fx_valid(s32 type, u32 num) {
    switch (type) {
    case 0: return num - 113 < 17 ? 0 : -1;
    case 7: return num - 48 < 5 ? 0 : -1;
    case 8: return num - 100 < 6 ? 0 : -1;
    case 9: return (num - 4 < 48 || num - 57 < 16 || num - 80 < 115) ? 0 : -1;
    default: return -1;
    }
}

/* 0x8005ED54 : affiche les effets de la table SBC2_FX_TABLE qui correspondent à (type, numéro) */
static void sbc2_draw_fx(u32 a0, u32 a1, s32 type, s32 num) {
    for (u32 k = 0; k < 16; k += 4) {
        if (type != rds16(SBC2_FX_TABLE + k) || num != rds16(SBC2_FX_TABLE + k + 2)) continue;
        if (type == 2)
            wr32(GS_PACKET_P, CALL4(SBC2_DRAW_FX_PACKET, a0, (u32)(s32)rds16(SBC2_FX_PARAM), rd32(GS_PACKET_P), a1));
        else if (type == 7) CALL0(SBC2_FX_7);       /* arguments laissés dans A0..A3 */
        else if (type == 9) CALL0(SBC2_FX_9);
    }
    if (type == 9 && ((u32)num - 142 < 3 || (u32)num - 180 < 5)) CALL1(SBC2_FX_9_EXTRA, rd32(SBC2_FX_OBJ));
}

/* 0x8005EFCC : -1 si p et q (+20 : x, y, z) sont du même côté du plan de normale n, 0 sinon (p nul : origine) */
static s32 sbc2_same_side(u32 p, u32 q, u32 n) {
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

/* 0x8005EE8C : sprites propres à certaines pistes (pistes 3 et 4, selon la position du rider), courses de genre 1 ou 2 */
static void sbc2_draw_track_sprites(u32 ot, u32 r) {
    SP -= 48;
    s32 which = -1, flag = 0, skip = 0;
    s32 shift = rds32(SBC2_OT_SHIFT) + 3;
    s32 track = course_track();
    s32 pos = rds16(r + 60);
    if (track == 3) {
        skip = 8;
        if ((u32)(pos - 99) < 12) { which = 0; flag = -1; }
        else if (pos >= 148) { which = 1; flag = -1; }
    } else if (track == 4 && pos == 83) {
        which = 0; flag = -1; skip = 48;
    }
    u32 kind = rd32(rd32(SBC2_COURSE) + 24);
    if (kind - 1 < 2 && which >= 0) {
        u32 ofs = (u32)skip * 4;
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + ofs);
        wr32(SP + 16, r + 44);
        wr32(SP + 20, (u32)shift);
        wr32(SP + 24, 0x1F800000u + rd32(SBC2_SCRATCH_IDX) * 4);
        CALL4(SBC2_DRAW_COURSE_SPRITES, ot, (u32)which, (u32)((s32)(flag << 16) >> 31), (u32)(s32)rds16(SBC2_FX_PARAM));
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - ofs);
    }
    SP += 48;
}

/* 0x80060548 : relie une caméra c au rider r (copie de sa position +112..+124, pointeur +4736, numéro +4740) */
static void sbc2_attach_camera(u32 c, u32 r, u32 v) {
    for (int i = 0; i < 4; i++) wr32(c + 4 * i, rd32(r + 112 + 4 * i));
    wr16(c + 1260, rd16(r + 4740));
    u32 p = rd32(r + 4736);
    wr32(c + 1264, p);
    wr32(p + 28, (u32)(s32)rds16(c + 1260));
    wr32(rd32(c + 1264) + 72, v);
}

/* 0x80061D9C : prépare une caméra (cibles vidées, 4 positions identiques, centre de l'écran gardé) */
static void sbc2_init_camera(u32 c, u32 a1, u32 a2, u32 a3) {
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
    CALL2(READ_GEOM_OFFSET, SBC2_GEOM_OFS_X, SBC2_GEOM_OFS_Y);
    SP += 24;
}

/* 0x800621C0 : ajoute une position (3 mots) à l'historique circulaire de 4 positions de la caméra */
static void sbc2_camera_push(u32 c, u32 pos) {
    s32 i = rds32(c + 396) + 1;
    if (i >= 4) i = 0;
    wr32(c + 396, (u32)i);
    u32 e = c + 24 * (u32)i;
    wr32(e + 300, rd32(pos)); wr32(e + 304, rd32(pos + 4)); wr32(e + 308, rd32(pos + 8));
}

/* 0x8005C084 : centres et tailles des vues : 1 = écran partagé en deux colonnes, 2 = en deux lignes, sinon une vue */
static void sbc2_set_views(s32 split) {
    s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
    u32 v = SBC2_VIEW;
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

/* 0x8006220C : filtre d'une valeur de la caméra : historique de 4 valeurs (+264) ; target y entre (les valeurs qui
 * la dépassent dans le sens de la tendance sont ramenées à elle), la plus ancienne en sort ; cur s'en rapproche
 * (d'un coup si l'écart est < 6, sinon de 5 + écart/64) ; renvoie la nouvelle valeur */
static s32 sbc2_camera_filter(u32 c, s32 target, s32 cur) {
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

static void sbc2_begin_frame_(void) { FRAME(40, sbc2_begin_frame()); }
static void sbc2_counter_(void)           { V0 = sbc2_counter(A0, A1); }
static void sbc2_set_setting_(void)       { sbc2_set_setting((s32)A0); }
static void sbc2_fx_valid_(void)          { V0 = (u32)sbc2_fx_valid((s32)A0, A1); }
static void sbc2_draw_fx_(void) { FRAME(40, sbc2_draw_fx(A0, A1, (s32)A2, (s32)A3)); }
static void sbc2_same_side_(void)         { V0 = (u32)sbc2_same_side(A0, A1, A2); }
static void sbc2_draw_track_sprites_(void){ sbc2_draw_track_sprites(A0, A1); }
static void sbc2_attach_camera_(void)     { sbc2_attach_camera(A0, A1, A2); }
static void sbc2_init_camera_(void)       { sbc2_init_camera(A0, A1, A2, A3); }
static void sbc2_camera_push_(void)       { sbc2_camera_push(A0, A1); }
static void sbc2_set_views_(void)         { sbc2_set_views((s32)A0); }
static void sbc2_camera_filter_(void)     { V0 = (u32)sbc2_camera_filter(A0, (s32)A1, (s32)A2); }

const GameFn game_sbc2_de_sbc1_a[] = {
    { 0x8005BD7C, 38, 0x9F11451D, sbc2_begin_frame_,        "sbc2_begin_frame",        0,      160 },
    { 0x8005BE14, 22, 0x01A99548, sbc2_counter_,            "sbc2_counter",            OUT_V0, 10 },
    { 0x8005BEB4,  8, 0xA3D33D79, sbc2_set_setting_,        "sbc2_set_setting",        0,      8 },
    { 0x8005C084, 125, 0xA148A856, sbc2_set_views_,        "sbc2_set_views",          0,      31 },
    { 0x8005E2B0, 41, 0xBB8E52C1, sbc2_fx_valid_,           "sbc2_fx_valid",           OUT_V0, 15 },
    { 0x8005ED54, 78, 0x31628BE7, sbc2_draw_fx_,            "sbc2_draw_fx",            0,      63 },
    { 0x8005EE8C, 80, 0x5DB8C060, sbc2_draw_track_sprites_, "sbc2_draw_track_sprites", 0,      41 },
    { 0x8005EFCC, 75, 0x73E30E90, sbc2_same_side_,          "sbc2_same_side",          OUT_V0, 65 },
    { 0x80060548, 19, 0xF4C75D9B, sbc2_attach_camera_,      "sbc2_attach_camera",      0,      19 },
    { 0x80061D9C, 72, 0xBB870E84, sbc2_init_camera_,        "sbc2_init_camera",        0,      214 },
    { 0x800621C0, 19, 0xAD2AC1CF, sbc2_camera_push_,        "sbc2_camera_push",        0,      19 },
    { 0x8006220C, 124, 0x34F764C8, sbc2_camera_filter_,    "sbc2_camera_filter",      OUT_V0, 126 },
    { 0 } };
