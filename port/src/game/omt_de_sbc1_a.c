/* Généré par tools/copies.py depuis sbc1_a.c (overlay SBC1 -> OMT) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (OMT.BIN, chargé à 0x8005AEA8) : préparation de la course et des riders, image du joueur
 * (décor, objets, riders, effets, sprites), caméras (modes, suivi, filtres), physique du rider (pesanteur, vitesse,
 * pente), classement et adversaires.
 *
 * Rider (u32 de OMT_RIDERS, 18716 octets) : +40 / +304 sol (88 octets), +60 s16 segment, +128 / +216 boutons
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
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define OMT_DRAW_RIDER_SHADOW  0x80069CCCu   /* ombre / effet du rider ; renvoie un pointeur gardé en +480 */
#define OMT_RIDER_FX_A         0x8006ADD8u
#define OMT_RIDER_FX_B         0x80069E4Cu
#define OMT_DRAW_FX_PACKET     0x8007DF00u   /* écrit des primitives à partir de GS_PACKET_P ; renvoie la suite */
#define OMT_FX_7               0x8007FC04u
#define OMT_FX_9               0x8007FCF0u
#define OMT_FX_9_EXTRA         0x8007FDB0u
#define OMT_DRAW_COURSE_SPRITES 0x8007F9A4u
#define OMT_SLIDE_SOUND        0x8007CDC4u   /* son de la glisse, omt_c.c */
#define OMT_RIDER_FX2           0x8005EBB8u
#define OMT_SET_CAMERA_MODE     0x8005FE5Cu
#define OMT_DRAW_SCENERY        0x8005DC60u
#define OMT_FX_VALID            0x8005DBBCu
#define OMT_DRAW_OBJECTS        0x8005E47Cu
#define OMT_DRAW_TRACK_SPRITES  0x8005E7F0u
#define OMT_CAMERA_FILTER       0x80060140u
#define OMT_INIT_CAMERA         0x8005FCD0u
#define OMT_ATTACH_CAMERA       0x8005F8DCu
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define OMT_OT_SHIFT       0x80093CB0u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define OMT_SCRATCH_IDX    0x80093CB4u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define OMT_FX_PARAM       0x800942DCu   /* s16 : paramètre des effets (passé à plusieurs routines de tri) */
#define OMT_COUNTER        0x80094178u   /* u32 : compteur (posé ou augmenté sans débordement) */
#define OMT_MODE           0x80099D64u   /* s32 : sous-mode de la course (6 ou 7 : effet supplémentaire) */
#define OMT_SETTING        0x80099D70u   /* s32 : réglage posé par omt_set_setting (ni négatif ni 1) */
#define OMT_FX_TABLE       0x8009204Cu   /* 4 x { s16 type, s16 numéro } : effets à afficher */
#define OMT_GS_OT          0x8009B004u   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define OMT_PACKET_AREA    0x8009B040u   /* 2 x u32 : zones des primitives des deux tampons */
#define OMT_RIDERS         0x8009C128u   /* u32[] : riders affichés (pointeurs) */
#define OMT_FX_OBJ         0x8009C33Cu   /* u32 : objet de l'effet supplémentaire du type 9 */
#define OMT_CUR_OT         0x8009C31Cu   /* u32 : GsOT de l'image en cours */
#define OMT_COURSE         0x8009C36Cu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define OMT_GEOM_OFS_X     0x8009C370u   /* s32 : centre de l'écran gardé (x) */
#define OMT_GEOM_OFS_Y     0x8009C378u   /* s32 : (y) */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) (SDK) : racine carrée en virgule fixe à 12 bits */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define SET_LIGHT_ANGLES    0x8002E700u   /* matrice des lumières à partir d'angles (pile de matrices autour) */
#define OMT_DRAW_SCENE_OBJ  0x8005DDB0u  /* affiche un objet du décor (5 arguments de plus sur la pile) */
#define OMT_GROUND_SLOPE   0x8006EFE4u   /* pente du sol dans une direction (sol, angle) */
#define OMT_RIDER_FX_C     0x80069ECCu
#define OMT_RIDER_FX_D     0x8006A7E0u
#define OMT_RIDER_FX_E     0x8006B0CCu
#define OMT_USE_MODEL      0x800797F4u
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define OMT_VIEW           0x8009B034u   /* s16[10] : centres et tailles des vues (écran partagé) */
#define OMT_PLACED_N       0x8009B048u   /* s32 : nombre d'objets affichés dans l'image */
#define OMT_PLACED         0x8009B04Cu   /* u32 : 20 numéros d'objets affichés (-1 : libre) */
#define OMT_SHOW_FX_D      0x8009B050u   /* s16 : effet D affiché */
#define OMT_PLACING        0x8009B0B0u   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define OMT_COURSE_OBJS    0x8009C108u   /* u32 : table des objets par décor (56 octets : +12 3 x s16 numéros) */
#define OMT_PLACE_ARG      0x8009C374u   /* u32 : argument de l'affichage du décor */

#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) : distance de projection */
#define OMT_TRACK_DIST     0x8007C7E4u   /* distance parcourue sur la piste (piste, segment) */

#define GS_SET_VIEW         0x8003085Cu   /* pose la vue de la caméra (fonction de libgs, à préciser) */
#define OMT_CAMERA_NEXT    0x8005FDF0u   /* passe au mode de caméra suivant */
#define OMT_UPDATE_CAMERA  0x80061310u
#define OMT_DRAW_SKY       0x80077BD8u   /* fond (ot, mot du scratchpad, hauteur ou -1) */
#define OMT_DRAW_SNOW      0x800788B0u   /* particules (ot, vitesse x, y, z ; 3 arguments sur la pile) */
#define OMT_SET_MODEL_POS  0x80079274u   /* place le modèle du rider (ot, modèle, repère) */
#define OMT_CAM_BUTTONS    0x80099D34u   /* u16 : boutons qui changent la caméra */
#define OMT_VIEW_POINT     0x80099D50u   /* vue de la caméra passée à GS_SET_VIEW */
#define OMT_SNOW_ON        0x8009B098u   /* u32 : particules affichées */

#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */

#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) (SDK) : racine carrée entière */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) probable */
#define OMT_RIDER_START    0x800634D4u
#define OMT_RIDER_PLACE    0x80063858u   /* place le rider sur la piste (rider, piste, sens) */
#define OMT_RIDER_PLACE_AT 0x80068DACu   /* place le rider à un point donné */
#define OMT_RIDER_HEADING  0x80063DC8u   /* (rider, à l'envers) */
#define OMT_SEG_START      0x8007DD60u   /* point et cap de départ d'un segment ; renvoie le cap */
#define OMT_SEG_INFO       0x80064FB4u
#define OMT_GROUND_HIT     0x8006E97Cu   /* sol sous un point (sol, &résultat) */
#define OMT_GRAVITY_A      0x80092178u   /* s32 : pesanteur en l'air au-delà de 0xA000 de vitesse verticale */
#define OMT_GRAVITY_B      0x8009217Cu   /* s32 : pesanteur ordinaire */
#define OMT_GRAVITY_C      0x80092180u   /* s32 : pesanteur des états 1 et 2 */

/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

static s32 course_track(void) { return rds16(rd32(OMT_COURSE) + 20); }

/* 0x8005BAF8 : début d'image : la zone des primitives et la table d'ordre du tampon actif, table vidée (2048 entrées) */
static void omt_begin_frame(void) {
    s32 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL1(GS_SET_WORK_BASE, rd32(OMT_PACKET_AREA + 4 * buf));
    u32 ot = OMT_GS_OT + 20 * buf;
    for (int i = 0; i < 1; i++, ot += 40) {           /* une seule table par image */
        wr32(OMT_CUR_OT + 4 * i, ot);
        CALL2(CLEAR_OTAG_R, rd32(ot + GSOT_ORG), 2048);
    }
}

/* 0x8005BB90 : compteur : mode 0 = le poser à v ; mode 1 = lui ajouter v s'il ne déborde pas ; renvoie sa valeur */
static u32 omt_counter(u32 v, u32 mode) {
    if (mode == 0) wr32(OMT_COUNTER, v);
    else if (mode == 1) {
        u32 c = rd32(OMT_COUNTER);
        if (c < ~v) wr32(OMT_COUNTER, c + v);
    }
    return rd32(OMT_COUNTER);
}

/* 0x8005BC30 : pose le réglage (les valeurs négatives et 1 sont ignorées) */
static void omt_set_setting(s32 v) {
    if (v >= 0 && v != 1) wr32(OMT_SETTING, (u32)v);
}

/* 0x8005EA5C : vide la liste des objets d'un décor (attribut de chaque objet, compteurs +392 et +3160) */
static void omt_reset_objects(u32 o) {
    u32 obj = rd32(o + 484);
    s32 n = rds32(o + 488);
    wr32(o + 392, 0);
    wr32(o + 3160, 0);
    for (s32 i = 0; i < n; i++, obj += 24) wr32(rd32(obj + 4), 0);
}

/* 0x8005DBBC : 0 si l'effet (type, numéro) existe sur cette piste, -1 sinon */
static s32 omt_fx_valid(s32 type, u32 num) {
    switch (type) {
    case 0: return num - 113 < 17 ? 0 : -1;
    case 7: return num - 48 < 5 ? 0 : -1;
    case 8: return num - 100 < 6 ? 0 : -1;
    case 9: return (num - 4 < 48 || num - 57 < 16 || num - 80 < 115) ? 0 : -1;
    default: return -1;
    }
}

/* 0x8005E6B8 : affiche les effets de la table OMT_FX_TABLE qui correspondent à (type, numéro) */
static void omt_draw_fx(u32 a0, u32 a1, s32 type, s32 num) {
    for (u32 k = 0; k < 16; k += 4) {
        if (type != rds16(OMT_FX_TABLE + k) || num != rds16(OMT_FX_TABLE + k + 2)) continue;
        if (type == 2)
            wr32(GS_PACKET_P, CALL4(OMT_DRAW_FX_PACKET, a0, (u32)(s32)rds16(OMT_FX_PARAM), rd32(GS_PACKET_P), a1));
        else if (type == 7) CALL0(OMT_FX_7);       /* arguments laissés dans A0..A3 */
        else if (type == 9) CALL0(OMT_FX_9);
    }
    if (type == 9 && ((u32)num - 142 < 3 || (u32)num - 180 < 5)) CALL1(OMT_FX_9_EXTRA, rd32(OMT_FX_OBJ));
}

/* 0x8005E930 : -1 si p et q (+20 : x, y, z) sont du même côté du plan de normale n, 0 sinon (p nul : origine) */
static s32 omt_same_side(u32 p, u32 q, u32 n) {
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

/* 0x8005E7F0 : sprites propres à certaines pistes (pistes 3 et 4, selon la position du rider), courses de genre 1 ou 2 */
static void omt_draw_track_sprites(u32 ot, u32 r) {
    SP -= 48;
    s32 which = -1, flag = 0, skip = 0;
    s32 shift = rds32(OMT_OT_SHIFT) + 3;
    s32 track = course_track();
    s32 pos = rds16(r + 60);
    if (track == 3) {
        skip = 8;
        if ((u32)(pos - 99) < 12) { which = 0; flag = -1; }
        else if (pos >= 148) { which = 1; flag = -1; }
    } else if (track == 4 && pos == 83) {
        which = 0; flag = -1; skip = 48;
    }
    u32 kind = rd32(rd32(OMT_COURSE) + 24);
    if (kind - 1 < 2 && which >= 0) {
        u32 ofs = (u32)skip * 4;
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + ofs);
        wr32(SP + 16, r + 44);
        wr32(SP + 20, (u32)shift);
        wr32(SP + 24, 0x1F800000u + rd32(OMT_SCRATCH_IDX) * 4);
        CALL4(OMT_DRAW_COURSE_SPRITES, ot, (u32)which, (u32)((s32)(flag << 16) >> 31), (u32)(s32)rds16(OMT_FX_PARAM));
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - ofs);
    }
    SP += 48;
}

/* 0x8005EA9C : son de glisse du rider r à la vitesse a1 : angle de la planche par rapport à la trajectoire, au sol
 * ou non, sorte de neige (forcée à 4 sur certaines pistes) */
static void omt_rider_slide_sound(u32 r, u32 a1) {
    SP -= 48;
    s32 hidden = rds16(r + 150) == 0 ? -1 : 0;
    s32 style = rds16(r + 1838);
    u32 extra = rd32(r + 1828);
    u32 ang = CALL2(RATAN2, 0u - rd32(r + 18656), 0u - rd32(r + 18664)) - (u32)(s32)rds16(r + 474);
    s32 rel = (s32)(ang << 20) >> 20;                 /* angle sur 12 bits signés */
    s32 track = course_track();
    if ((track == 3 || track == 5 || track == 9) && rds32(r + 328) == -1 && hidden == -1) style = 4;
    if ((u32)rd16(rd32(r + 1752)) - 3 < 2) hidden = 0;
    wr32(SP + 16, extra);
    CALL4(OMT_SLIDE_SOUND, a1, (u32)(s32)(s16)rel, (u32)hidden, (u32)style);
    SP += 48;
}

/* 0x8005ED0C : effets d'un rider (a2 != a3 : actif) ; mode 3 et sous-mode 6..7 : effet supplémentaire */
static void omt_rider_fx(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    CALL3(OMT_RIDER_FX_A, a0, a1 + 1992, on);
    if (a3 == 3) {
        s32 m = rds32(OMT_MODE);
        if (m < 8 && m >= 6) CALL2(OMT_RIDER_FX_B, a0, on);
    }
}

/* 0x8005F390 : ombre des riders affichés (un seul ici) ; en mode 2, a1 n'est passé que si l'état du rider n'est pas 3 */
static void omt_draw_shadows(s32 mode, u32 a1) {
    SP -= 56;
    for (int i = 0; i < 1; i++) {
        u32 r = rd32(OMT_RIDERS + 4 * i);
        u32 arg = 0;
        if (i == 0 && mode == 2) arg = rds16(rd32(r + 1752)) != 3 ? a1 : 0;
        wr32(SP + 16, 0);
        wr32(r + 480, CALL4(OMT_DRAW_RIDER_SHADOW, rd32(OMT_CUR_OT), r, arg, 0));
    }
    SP += 56;
}

/* 0x8005F8DC : relie une caméra c au rider r (copie de sa position +112..+124, pointeur +4736, numéro +4740) */
static void omt_attach_camera(u32 c, u32 r, u32 v) {
    for (int i = 0; i < 4; i++) wr32(c + 4 * i, rd32(r + 112 + 4 * i));
    wr16(c + 1260, rd16(r + 4740));
    u32 p = rd32(r + 4736);
    wr32(c + 1264, p);
    wr32(p + 28, (u32)(s32)rds16(c + 1260));
    wr32(rd32(c + 1264) + 72, v);
}

/* 0x8005FCD0 : prépare une caméra (cibles vidées, 4 positions identiques, centre de l'écran gardé) */
static void omt_init_camera(u32 c, u32 a1, u32 a2, u32 a3) {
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
    CALL2(READ_GEOM_OFFSET, OMT_GEOM_OFS_X, OMT_GEOM_OFS_Y);
    SP += 24;
}

/* 0x800600F4 : ajoute une position (3 mots) à l'historique circulaire de 4 positions de la caméra */
static void omt_camera_push(u32 c, u32 pos) {
    s32 i = rds32(c + 396) + 1;
    if (i >= 4) i = 0;
    wr32(c + 396, (u32)i);
    u32 e = c + 24 * (u32)i;
    wr32(e + 300, rd32(pos)); wr32(e + 304, rd32(pos + 4)); wr32(e + 308, rd32(pos + 8));
}

/* 0x8005BE00 : centres et tailles des vues : 1 = écran partagé en deux colonnes, 2 = en deux lignes, sinon une vue */
static void omt_set_views(s32 split) {
    s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
    u32 v = OMT_VIEW;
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

/* 0x8005DC60 : affiche le décor (à chaque image) : lumières, les 3 objets fixes du décor a4 (numéros >= 0), puis
 * le décor a4 lui-même */
static void omt_draw_scenery(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 obj = game_arg(4);
    SP -= 72;
    wr32(OMT_PLACED_N, 0);
    u32 placed = rd32(OMT_PLACED);
    for (int i = 19; i >= 0; i--) wr32(placed + 4 * i, (u32)-1);
    CALL1(SET_LIGHT_ANGLES, LIGHT_ANGLES);
    wr32(OMT_PLACING, (u32)-1);
    for (int k = 0; k < 3; k++) {
        s32 id = rds16(rd32(OMT_COURSE_OBJS) + obj * 56 + 2 * k + 12);
        if (id < 0) continue;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, 1); wr32(SP + 28, 0); wr32(SP + 32, 0);
        CALL4(OMT_DRAW_SCENE_OBJ, a0, a1, a2, (u32)id);
    }
    wr32(OMT_PLACING, obj);
    wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, rd32(OMT_PLACE_ARG)); wr32(SP + 28, a3); wr32(SP + 32, 2);
    CALL4(OMT_DRAW_SCENE_OBJ, a0, a1, a2, obj);
    SP += 72;
}

/* 0x8005EBB8 : effets du rider r (traînée, neige…) ; a2 != a3 : actif ; a3 = 3 : sans le dernier effet */
static void omt_rider_fx2(u32 a0, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    s32 n = rds16(r + 2178) - 1;
    if (n < 0) n = 0;
    u16 col = rd16(r + 1900);
    SP -= 72;
    if (rds16(rd32(r + 1752)) == 1 || rds32(rd32(OMT_COURSE) + 24) == 6) {
        wr32(SP + 16, 0);
        wr16(r + 1978, (u16)CALL4(OMT_RIDER_FX_C, a0, (u32)(s32)rds16(r + 1984), (u32)(s32)rds16(r + 1978), 0));
    } else wr16(r + 1978, 200);
    if (rds16(OMT_SHOW_FX_D) != 0) {
        wr32(SP + 16, 100);
        CALL4(OMT_RIDER_FX_D, a0, rd32(r + 2120) + 52 * (u32)n, r + 1992 + 68, on);
    }
    if (a3 != 3) {
        wr32(SP + 16, (u32)(s32)rds16(r + 2178)); wr32(SP + 20, 0); wr32(SP + 24, 0);
        wr32(SP + 28, (u32)-1); wr32(SP + 32, col);
        CALL4(OMT_RIDER_FX_E, a0, r + 3592, (u32)(s32)rds16(r + 3246), rd32(r + 2120));
    }
    SP += 72;
}

/* 0x80060140 : filtre d'une valeur de la caméra : historique de 4 valeurs (+264) ; target y entre (les valeurs qui
 * la dépassent dans le sens de la tendance sont ramenées à elle), la plus ancienne en sort ; cur s'en rapproche
 * (d'un coup si l'écart est < 6, sinon de 5 + écart/64) ; renvoie la nouvelle valeur */
static s32 omt_camera_filter(u32 c, s32 target, s32 cur) {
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

/* 0x80061B5C : limite la vitesse horizontale du rider (+18656 x, +18664 z) : plafond +1788 (moitié si a2, réduit
 * en pourcentage si +3156 < 0), freinage selon l'état +1844 ; a1 : ralentir toujours */
static void omt_limit_speed(u32 r, s32 a1, s32 a2, s32 a3) {
    s32 lim = rds32(r + 1788);
    s32 pct = rds16(rd32(r + 3120) + 14);
    s32 sign = rds32(r + 3156);
    s32 braking = rds32(r + 1848);
    u32 state = rd32(r + 1844);
    s32 brake = 117;
    if (a2 != 0) lim >>= 1;
    else if (sign < 0 && a1 == 0) lim = (s32)((u32)lim * (u32)pct) / 100;
    s32 vx = rds32(r + 18656) >> 6, vz = rds32(r + 18664) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
    if (braking != 0) {
        if (state == 3 || state == 4) {
            lim = 0;
            brake = (s32)((u32)rds32(r + 18676) * (a3 ? 4u : 1u)) / 100;
        } else if (state == 1 || state == 2 || speed >= 14723) {
            lim = 0;
            brake = rds32(r + 18676) / 100;
        }
    }
    if (speed < lim && a1 == 0) return;
    s32 target = lim;
    if ((s32)((u32)speed - (u32)lim) >= 1473) {
        wr32(r + 18640, 0); wr32(r + 18648, 0);
        target = a2 ? speed - brake * 8 : speed - brake;
    } else if (a1 != 0) target = speed - 441;
    s32 s = speed >> 6;
    target >>= 6;
    if (s <= 0 || target <= 0) return;
    s32 nx = (s32)((u32)rds32(r + 18656) * (u32)target) / s;
    s32 nz = (s32)((u32)rds32(r + 18664) * (u32)target) / s;
    wr32(r + 18656, (u32)nx);
    wr32(r + 18664, (u32)nz);
}

/* 0x80061DCC : tourne la vitesse du rider vers son cap (+474) d'au plus max_turn ; la vitesse perd une part
 * (angle/div)/1024 ; renvoie -1 s'il va vers l'avant (écart < 90°), 0 sinon */
static u32 omt_steer_velocity(u32 r, s32 max_turn, s32 div) {
    s32 vx = rds32(r + 18656), vz = rds32(r + 18664);
    s16 heading = (s16)rd16(r + 474);
    u32 sq = (u32)(vx >> 6) * (u32)(vx >> 6) + (u32)(vz >> 6) * (u32)(vz >> 6);
    s32 speed = (s32)CALL1(SQUARE_ROOT12, sq);
    s32 dir = (s32)CALL2(RATAN2, 0u - (u32)vx, 0u - (u32)vz);
    s32 rel = (s32)((u32)(dir - heading) << 20) >> 20;
    s32 a = rel < 0 ? -rel : rel;
    s32 fold = a <= 1024 ? a : 2048 - a;              /* écart à l'axe du cap (avant ou arrière) */
    s32 q = div ? fold / div : 0;                     /* (div nul : break 7 dans le jeu, jamais vu) */
    s32 k = (s32)((u32)speed * (u32)(1024 - q)) >> 10;
    s32 ang;
    if (max_turn < fold) {
        s32 d = rel >= 0 ? max_turn : -max_turn;
        ang = a < 1024 ? dir - d : dir + d;
    } else ang = a < 1024 ? heading : (s32)((u32)(heading - 2048) << 20) >> 20;
    s32 s = (s32)CALL1(RSIN, (u32)ang);
    s32 nx = (s32)(0u - (u32)k * (u32)s);
    s32 c = (s32)CALL1(RCOS, (u32)ang);
    s32 nz = (s32)(0u - (u32)k * (u32)c);
    wr32(r + 18656, (u32)(nx >> 12));
    wr32(r + 18664, (u32)(nz >> 12));
    return a < 1024 ? (u32)-1 : 0;
}

/* 0x80061F80 : pente moyenne du sol sous le rider (moyenne glissante sur 16 images, tableaux +136 et +200 de sa
 * caméra) : renvoie (pente avant << 16) | pente de côté, chacune / 16 */
static u32 omt_slope_average(u32 r) {
    s32 n = rds32(r + 3256) % 16;
    u32 ground = rd32(r + 328) == 0 ? r + 40 : r + 304;
    s32 head = (s32)((u32)rds16(r + 474) << 20) >> 20;
    u32 cam = rd32(r + 1752);
    u32 fwd = cam + 136, side = cam + 200;
    s32 a = (s16)CALL2(OMT_GROUND_SLOPE, ground, (u32)head);
    s32 b = (s16)CALL2(OMT_GROUND_SLOPE, ground, (u32)((s32)((u32)(head - 1024) << 20) >> 20));
    if (rds16(ground + 22) == 0) { wr32(fwd + 4 * n, (u32)a); wr32(side + 4 * n, (u32)b); }
    else wr32(side + 4 * n, 0);
    u32 sf = 0, ss = 0;
    for (int k = 0; k < 16; k++) { sf += rd32(fwd + 4 * k); ss += rd32(side + 4 * k); }
    s32 mf = (s32)sf / 16;
    s32 ms = (s32)((ss + ((s32)ss < 0 ? 15 : 0)) << 16) >> 20;
    return (u32)((s32)((u32)mf << 20) >> 4) | ((u32)ms & 0xffff);
}

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x8005ED90 : classement des riders (+18708) : par distance parcourue sur la piste, et à segment égal par l'angle
 * de l'un vers l'autre comparé au sens du segment ; un seul rider ici. Écrit sur un tableau de 3 mots par rider
 * décalés d'un mot (segment, place, distance), comme dans le jeu. */
static void omt_update_ranking(void) {
    enum { N = 1 };
    s32 track = course_track();
    SP -= 96;
    u32 t = SP + 16;
    for (int i = 0; i < N; i++) {
        u32 r = rd32(OMT_RIDERS + 4 * i), e = t + 4 * i;
        wr32(e + 4, (u32)(i + 1));
        wr32(e, (u32)(s32)rds16(r + 148));
        wr32(e + 8, CALL2(OMT_TRACK_DIST, (u32)track, (u32)(s32)rds16(rd32(OMT_RIDERS + 4 * i) + 148)));
    }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            if (i == j) continue;
            u32 ei = t + 4 * i, ej = t + 4 * j;
            s32 pi = rds32(ei + 4), pj = rds32(ej + 4);
            if (rds32(ei + 8) < rds32(ej + 8)) {
                if (pi < pj) { wr32(ei + 4, (u32)pj); wr32(ej + 4, (u32)pi); }
                continue;
            }
            s32 seg = rds32(ei);
            if (seg != rds32(ej)) continue;
            u32 objs = rd32(OMT_COURSE_OBJS);
            u32 cur = objs + (u32)seg * 56;
            s32 next = seg;
            for (int k = 0; k < 3; k++) { s32 v = rds16(cur + 12 + 2 * k); if (next < v) next = v; }
            u32 ri = rd32(OMT_RIDERS + 4 * i), rj = rd32(OMT_RIDERS + 4 * j);
            u32 a = CALL2(RATAN2, rd32(rj + 132) - rd32(ri + 132), rd32(rj + 140) - rd32(ri + 140));
            u32 nxt = rd32(OMT_COURSE_OBJS) + (u32)next * 56;
            u32 b = CALL2(RATAN2, rd32(nxt) - rd32(cur), rd32(nxt + 8) - rd32(cur + 8));
            s32 d = (s32)((a - b) << 20) >> 20;
            pi = rds32(ei + 4); pj = rds32(ej + 4);
            if ((u32)(d + 1024) < 2049 ? pi < pj : pj < pi) { wr32(ei + 4, (u32)pj); wr32(ej + 4, (u32)pi); }
        }
    for (int i = 0; i < N; i++) wr16(rd32(OMT_RIDERS + 4 * i) + 18708, (u16)rd32(t + 4 * i + 4));
    SP += 96;
}

/* 0x8005FE5C : change le mode de la caméra du rider r (0 à 6 : distance de projection, recul, hauteur…) ; la
 * projection n'est reposée que si +18710 < 1 */
static void omt_set_camera_mode(u32 r, u32 mode) {
    u32 c = rd32(r + 1752);
    u32 proj = rds8(r + 18710) < 1 ? (u32)-1 : 0;
    if (mode >= 7) return;
    static const struct { s16 id, h, back, up; s32 v20, v32; } m[7] = {
        { 0, 150, 350, 200, 512, 0 },   { 1, 150, 250, 250, 0, -512 }, { 2, 150, 350, 200, 512, 0 },
        { 3, 150, 350, 200, 512, 0 },   { 0, 150, 350, 200, 512, 0 },  { 5, 600, 350, 200, 0, 0 },
        { 6, 250, 350, 200, 1024, 0 } };
    wr16(c, (u16)m[mode].id);
    wr16(c + 10, (u16)m[mode].h);
    wr16(c + 132, (u16)m[mode].back);
    wr16(c + 134, (u16)m[mode].up);
    if (mode == 5) {                                  /* vue fixe : position tirée du rider */
        wr32(c + 12, rd32(r + 4));
        wr32(c + 16, (u32)((s32)(rd32(r + 8) + rd32(r + 48)) >> 1));
        wr32(c + 20, rd32(r + 12));
        wr32(c + 40, 0);
    } else {
        wr32(c + 12, 0); wr32(c + 16, 0); wr32(c + 20, (u32)m[mode].v20);
        wr32(c + 40, c + 52);
    }
    wr32(c + 24, 0); wr32(c + 28, 0); wr32(c + 32, (u32)m[mode].v32); wr32(c + 36, 0);
    if (proj == (u32)-1) CALL3(GS_SET_PROJECTION, rd16(c + 10), mode, proj);   /* A1, A2 comme dans le jeu */
    if (mode == 2 || mode == 5) { wr16(c + 44, 0); wr16(c + 46, 0); wr16(c + 48, 0); }
    if (mode == 4) wr16(c, 4);                        /* posé à 0 puis 4 après la projection */
}

/* 0x8005D6D8 : image du joueur idx : effets du rider, changement de caméra (bouton ou état), caméra, décor, fond,
 * particules, riders (others : dessiner aussi les autres), sprites de la piste ; renvoie omt_fx_valid de la position
 * du rider (-1 : fond dessiné) */
static u32 omt_draw_player_view(u32 ot, u32 idx, u32 a2, u32 a3) {
    u32 others = game_arg(4);
    SP -= 96;
    u32 r = rd32(OMT_RIDERS + 4 * idx);
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 cam = rd32(r + 1752);
    s32 cmode = rds16(cam);
    s32 braking = rds32(r + 1848);
    u32 body = r + 40;
    CALL4(OMT_RIDER_FX2, ot, r, a2, a3);
    if (a2 == a3 && a2 != 3) {
        int change = 0;                               /* demande de changement de caméra */
        if (rds16(r + 18686) != 0) {
            if (rds16(r + 18688) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else if (((rd32(r + 128) ^ rd32(r + 216)) & rd32(r + 128) & rd16(OMT_CAM_BUTTONS)) != 0) {
            if (a2 == 0 && (u32)(cmode - 3) >= 2) change = braking == 0;     /* bouton appuyé */
        } else if (a2 == 5) {
            change = cmode == 1;
        } else if (rds16(r + 18688) != 0) {
            change = rds16(cam + 4) != cmode && braking == 0;
        } else if (braking != 0) {
            if (rd32(r + 1852) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else {
            change = rd32(r + 1852) != 0 && rds16(cam + 4) != cmode;
        }
        if (change && rds16(rd32(r + 18712) + 100) < 0) {
            CALL1(OMT_CAMERA_NEXT, r);
            cmode = rds16(cam);
            CALL2(OMT_SET_CAMERA_MODE, r, (u32)cmode);
        }
    }
    CALL2(OMT_UPDATE_CAMERA, r, on);
    wr32(SP + 16, rd32(cam + 420));
    CALL4(OMT_DRAW_SCENERY, ot, cam, body + 4, 1);
    CALL1(GS_SET_VIEW, OMT_VIEW_POINT);
    u32 fxv = CALL2(OMT_FX_VALID, (u32)course_track(), (u32)(s32)rds16(body + 20));
    u32 scratch = 0x1F800000u + rd32(OMT_SCRATCH_IDX) * 4;
    if (fxv == (u32)-1) CALL3(OMT_DRAW_SKY, ot, scratch, a3 == 3 ? 150 : (u32)-1);
    if (rd32(OMT_SNOW_ON) != 0) {
        wr32(SP + 16, 1);
        wr32(SP + 20, 0x1F800000u + rd32(OMT_SCRATCH_IDX) * 4);
        if (cmode == 3 || cmode == 5) {
            wr32(SP + 24, 0);
            CALL4(OMT_DRAW_SNOW, ot, 0, 0, 0);
        } else {
            wr32(SP + 24, a2 != a3);
            CALL4(OMT_DRAW_SNOW, ot, rd32(body + 92) - rd32(body + 180), rd32(body + 96) - rd32(body + 184),
                  rd32(body + 100) - rd32(body + 188));
        }
    }
    for (u32 i = 0; i < 1; i++) {
        u32 o = rd32(OMT_RIDERS + 4 * i);
        if (rd32(o + 3260) == 0) continue;
        if (i == idx) {
            if (cmode == 1 && rds16(cam + 8) < 0 && braking == 0 && rds16(r + 18686) != 3) continue;   /* vue subjective */
            wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
        } else {
            if (others == 0) continue;
            for (int k = 0; k < 3; k++) wr32(o + 416 + 4 * k, rd32(o + 44 + 4 * k) - rd32(body + 4 + 4 * k));
        }
        CALL3(OMT_SET_MODEL_POS, ot, rd32(o + 18700), o + 392);
        CALL3(OMT_DRAW_OBJECTS, ot, o, i);
        wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
    }
    CALL2(OMT_DRAW_TRACK_SPRITES, ot, r);
    SP += 96;
    return fxv;
}

/* division par 3600 telle que le compilateur l'écrit (multiplication par l'inverse) */
static s32 div3600(s32 x) {
    u32 hi = (u32)(((s64)x * (s32)0x91A2B3C5u) >> 32);
    return ((s32)(hi + (u32)x) >> 11) - (x >> 31);
}

/* 0x8006095C : caméra qui suit le rider r (mode 0) : tangage d'après la pente de l'historique de positions de la
 * caméra (filtré par omt_camera_filter), cap vers le rider (au plus 91 par image), hauteur ; matrice de la vue tirée
 * de la matrice des lumières. on : garder les valeurs de l'image précédente */
static void omt_camera_follow(u32 r, u32 on) {
    u32 cam = rd32(r + 1752);
    u16 seg = rd16(r + 60);
    s32 pitch = rd16(cam + 276);
    s32 yaw = rds32(cam + 280);
    s32 height = rds32(cam + 284);
    u16 jump = rd16(r + 62);
    u32 pos = r + 44;
    SP -= 80;
    wr16(SP + 32, seg);
    if (on == 0) {
        s32 i = rds32(cam + 396), j = i - 3;
        if (j < 0) j = i + 1;                         /* position la plus ancienne de l'historique */
        u32 e0 = cam + 300 + 24 * (u32)i, e1 = cam + 300 + 24 * (u32)j;
        u32 dx = rd32(e0) - rd32(e1), dz = rd32(e0 + 8) - rd32(e1 + 8);
        s32 a = (s32)CALL1(SQUARE_ROOT0, dx * dx + dz * dz);
        a = a < 11 ? 0 : (s32)CALL2(RATAN2, rd32(e0 + 4) - rd32(e1 + 4), (u32)a);
        s32 p = (s32)((u32)a * 3600) >> 12;
        if (p > 800) p = 800;
        if (p < -800) p = -800;
        pitch = (s32)CALL3(OMT_CAMERA_FILTER, cam, (u32)p, (u32)(s32)(s16)pitch);
        s32 k = rds32(cam + 396) + 1;
        u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);
        wr32(SP + 16, rd32(e) - rd32(pos));
        wr32(SP + 20, rd32(e + 4) - rd32(pos + 4));
        wr32(SP + 24, rd32(e + 8) - rd32(pos + 8));
        s32 to = (s32)CALL2(RATAN2, rd32(SP + 16), rd32(SP + 24));
        s32 d = (s32)((u32)(to - yaw) << 20) >> 20;
        if ((u32)(d + 91) < 183) yaw = to;
        else yaw += d > 0 ? 91 : -91;
        yaw = (s32)((u32)yaw << 20) >> 20;
        if (rds32(r + 18660) < 0 && jump != 0) {      /* en l'air : la caméra monte */
            height += 10;
            if (-rds16(cam + 134) < height) height = -rds16(cam + 134);
        } else {
            height -= 5;
            if (height < -rds16(cam + 132)) height = -rds16(cam + 132);
        }
    }
    s32 rx = div3600((s32)((u32)pitch << 16) >> 4);
    for (int i = 0; i < 8; i++) wr32(cam + 56 + 4 * i, rd32(LIGHT_ANGLES + 4 * i));
    CALL3(ROT_MATRIX_X, (u32)rx, cam + 56, LIGHT_ANGLES);
    CALL2(ROT_MATRIX_Y, (u32)yaw, cam + 56);
    wr32(cam + 80, (u32)height);
    wr32(cam + 124, 0);
    wr32(cam + 52, 0);
    wr16(cam + 44, (u16)rx); wr16(cam + 46, (u16)yaw); wr16(cam + 48, 0);
    wr16(cam + 276, (u16)pitch);
    wr32(cam + 280, (u32)yaw);
    wr32(cam + 284, (u32)height);
    wr32(cam + 420, (u32)(s32)(s16)seg);
    SP += 80;
}

/* 0x80061794 : pesanteur du rider (ajoutée à +18640..+18648) ; au sol, ramenée le long de la pente (sol sous le
 * point suivant) ; réduite à 3/10 à l'horizontale si +3156 > 0 */
static void omt_apply_gravity(u32 r) {
    s32 slow = rds32(r + 3156);
    s32 st = rds16(r + 150);
    u32 ground = rd32(r + 328);
    SP -= 240;
    u32 g = SP + 208;                                 /* vecteur de pesanteur (3 mots) */
    wr32(g, 0); wr32(g + 8, 0);
    if (st > 0 && st < 3) wr32(g + 4, rd32(OMT_GRAVITY_C));
    else wr32(g + 4, rd32(rds32(r + 18660) > 0xA000 ? OMT_GRAVITY_A : OMT_GRAVITY_B));
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)div10000((s32)(rd32(g + 4 * i) << 4)));
    if (st == 0) {                                    /* au sol */
        u32 a = SP + 32, b = SP + 120;                /* copies du sol (88 octets) */
        u32 src = ground == 0 ? r + 128 : r + 304;
        for (int i = 0; i < 22; i++) wr32(a + 4 * i, rd32(src + 4 * i));
        for (int i = 0; i < 22; i++) wr32(b + 4 * i, rd32(a + 4 * i));
        for (int i = 0; i < 3; i++) wr32(b + 4 + 4 * i, rd32(b + 4 + 4 * i) + rd32(g + 4 * i));
        if ((s32)(rd32(SP + 108) - rd32(b + 8)) < 0) {
            CALL2(OMT_GROUND_HIT, b, SP + 16);
            for (int i = 0; i < 3; i++) wr32(g + 4 * i, rd32(SP + 16 + 4 * i) - rd32(a + 4 + 4 * i));
        }
    }
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)((s32)(rd32(g + 4 * i) * 10000) >> 4));
    if (slow > 0) {
        wr32(g, (u32)((s32)(rd32(g) * 3) / 10));
        wr32(g + 8, (u32)((s32)(rd32(g + 8) * 3) / 10));
    }
    for (int i = 0; i < 3; i++) wr32(r + 18640 + 4 * i, rd32(r + 18640 + 4 * i) + rd32(g + 4 * i));
    SP += 240;
}

/* 0x8005F4C4 : prépare le rider r à partir des données du joueur d (+0 s16 segment de départ) : caméra, modèle,
 * position de départ (start = -1 : au début du segment, vitesse dans l'axe), sol (place = -1 : remis à plat) */
static void omt_init_rider(u32 r, u32 d, s32 place, s32 start) {
    s32 seg = rds16(d);
    u32 cam = rd32(r + 1752);
    u32 objs = rd32(OMT_COURSE_OBJS);
    SP -= 96;                                         /* même cadre que le jeu (pile lue par les appelées) */
    wr32(r + 18712, d);
    wr32(r + 3120, rd32(d + 84));
    wr16(r + 18708, rd16(d + 88));
    wr8(r + 18710, rd8(d + 90));
    s32 heading = rds16(r + 3148) != 0 ? 2048 : 0;
    wr8(r + 18711, rd8(d + 91));
    u32 segp = objs + (u32)seg * 56;
    wr32(r + 1824, 0); wr32(r + 1828, 0); wr16(r + 1836, 0);
    wr32(r + 1756, rd32(d + 4));
    wr16(r + 1838, (u16)CALL2(OMT_SEG_INFO, r + 1756, 0));
    CALL1(OMT_RIDER_START, r);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(OMT_INIT_CAMERA, cam, 0, 0, 0);
    wr16(cam + 6, 0); wr16(cam + 8, (u16)-1); wr16(cam + 2, 0); wr16(cam + 4, 0);
    wr32(cam + 420, (u32)seg); wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    CALL3(OMT_ATTACH_CAMERA, r + 484, d, r + 3160);
    wr32(r + 1732, 1);
    u32 p = SP + 24, v = SP + 40;                     /* point de départ, vitesse (4 mots, le dernier jamais écrit) */
    u32 spd = 0;
    if (start == -1) {
        s32 next = -1;
        for (int k = 0; k < 3; k++) { s32 id = rds16(segp + 12 + 2 * k); if (id > next) next = id; }
        wr32(SP + 16, (u32)(s32)rds16(OMT_FX_PARAM));
        heading = (s16)CALL4(OMT_SEG_START, rd8(d + 3), (u32)seg, (u32)(s32)(s16)next, p);
        wr32(p, rd32(p) - rd32(segp));
        wr32(p + 4, 0);
        wr32(p + 8, rd32(p + 8) - rd32(segp + 8));
        spd = rd32(r + 1756 + 32);
        s32 k = -((s32)spd >> 6);
        wr32(v, (u32)k * (u32)((s32)CALL1(RSIN, (u32)heading) >> 6));
        wr32(v + 4, 0);
        wr32(v + 8, (u32)k * (u32)((s32)CALL1(RCOS, (u32)heading) >> 6));
        if (rds16(r + 62) == 0) wr32(v + 4, rd32(r + 18660));
        if (rds16(r + 3148) != 0) heading = (s32)((u32)(heading + 2048) << 20) >> 20;
    } else {
        wr32(p, 0); wr32(p + 4, 0); wr32(p + 8, 0);
        for (int i = 0; i < 4; i++) wr32(v + 4 * i, rd32(p + 4 * i));
    }
    if (place == -1) {
        CALL1(OMT_USE_MODEL, rd32(r + 18700));
        wr32(r + 312, 2048); wr16(r + 324, (u16)-1); wr32(r + 304, 0); wr32(r + 308, 0); wr32(r + 316, 0);
        wr16(r + 326, 2); wr32(r + 380, 0); wr32(r + 328, 0); wr32(r + 388, 0); wr32(r + 384, 0);
        for (int k = 0; k < 3; k++) {                 /* trois sols (88 octets) remis à plat */
            u32 o = r + 88 * k;
            wr32(o + 40, 0); wr32(o + 44, 0); wr32(o + 48, 2048); wr32(o + 52, 0);
            wr16(o + 60, (u16)-1); wr16(o + 62, 2);
            wr32(o + 116, 0); wr32(o + 64, 0); wr32(o + 124, 0); wr32(o + 120, 0);
        }
        if (rds16(d + 100) < 0) {
            wr32(SP + 16, (u32)(s32)rds16(p + 8));
            CALL4(OMT_RIDER_PLACE_AT, r, (u32)(s32)rds16(d), (u32)(s32)rds16(p), (u32)(s32)rds16(p + 4));
            for (int i = 0; i < 22; i++) wr32(r + 128 + 4 * i, rd32(r + 40 + 4 * i));
        } else {
            s16 n = (s16)rd16(rd32(r + 18712) + 88);
            CALL3(OMT_RIDER_PLACE, r, (u32)course_track(), n % 2 == 0 ? 1 : (u32)-1);
        }
    }
    CALL2(OMT_RIDER_HEADING, r, (u32)(s32)rds16(r + 3148));
    wr16(r + 474, (u16)heading);
    wr32(r + 18672, spd);
    for (int i = 0; i < 4; i++) wr32(r + 18656 + 4 * i, rd32(v + 4 * i));
    SP += 96;
}

static void omt_begin_frame_(void) { FRAME(40, omt_begin_frame()); }
static void omt_counter_(void)           { V0 = omt_counter(A0, A1); }
static void omt_set_setting_(void)       { omt_set_setting((s32)A0); }
static void omt_reset_objects_(void)     { omt_reset_objects(A0); }
static void omt_fx_valid_(void)          { V0 = (u32)omt_fx_valid((s32)A0, A1); }
static void omt_draw_fx_(void) { FRAME(40, omt_draw_fx(A0, A1, (s32)A2, (s32)A3)); }
static void omt_same_side_(void)         { V0 = (u32)omt_same_side(A0, A1, A2); }
static void omt_draw_track_sprites_(void){ omt_draw_track_sprites(A0, A1); }
static void omt_rider_slide_sound_(void)  { omt_rider_slide_sound(A0, A1); }
static void omt_rider_fx_(void) { FRAME(32, omt_rider_fx(A0, A1, A2, A3)); }
static void omt_draw_shadows_(void)      { omt_draw_shadows((s32)A0, A1); }
static void omt_attach_camera_(void)     { omt_attach_camera(A0, A1, A2); }
static void omt_init_camera_(void)       { omt_init_camera(A0, A1, A2, A3); }
static void omt_camera_push_(void)       { omt_camera_push(A0, A1); }
static void omt_set_views_(void)         { omt_set_views((s32)A0); }
static void omt_draw_scenery_(void)     { omt_draw_scenery(A0, A1, A2, A3); }
static void omt_rider_fx2_(void)         { omt_rider_fx2(A0, A1, A2, A3); }
static void omt_camera_filter_(void)     { V0 = (u32)omt_camera_filter(A0, (s32)A1, (s32)A2); }
static void omt_limit_speed_(void) { FRAME(56, omt_limit_speed(A0, (s32)A1, (s32)A2, (s32)A3)); }
static void omt_steer_velocity_(void) { FRAME(56, V0 = omt_steer_velocity(A0, (s32)A1, (s32)A2)); }
static void omt_slope_average_(void) { FRAME(48, V0 = omt_slope_average(A0)); }
static void omt_update_ranking_(void)    { omt_update_ranking(); }
static void omt_set_camera_mode_(void) { FRAME(24, omt_set_camera_mode(A0, A1)); }
static void omt_draw_player_view_(void)  { V0 = omt_draw_player_view(A0, A1, A2, A3); }
static void omt_camera_follow_(void)     { omt_camera_follow(A0, A2); }   /* A1 (distance) n'est pas lu */
static void omt_apply_gravity_(void)     { omt_apply_gravity(A0); }
static void omt_init_rider_(void)        { omt_init_rider(A0, A1, (s32)A2, (s32)A3); }

const GameFn game_omt_de_sbc1_a[] = {
    { 0x8005BAF8, 38, 0x98F6D92C, omt_begin_frame_,        "omt_begin_frame",        0,      160 },
    { 0x8005BB90, 22, 0x078E95EB, omt_counter_,            "omt_counter",            OUT_V0, 10 },
    { 0x8005BC30,  8, 0x988A2F97, omt_set_setting_,        "omt_set_setting",        0,      8 },
    { 0x8005BE00, 125, 0xE53A38A3, omt_set_views_,        "omt_set_views",          0,      31 },
    { 0x8005D6D8, 265, 0x792FA006, omt_draw_player_view_, "omt_draw_player_view",  OUT_V0, 300302 },
    { 0x8005DBBC, 41, 0xA49D45A1, omt_fx_valid_,           "omt_fx_valid",           OUT_V0, 16 },
    { 0x8005DC60, 84, 0x03B58327, omt_draw_scenery_,     "omt_draw_scenery",      0,      258323 },
    { 0x8005E6B8, 78, 0xD89496E7, omt_draw_fx_,            "omt_draw_fx",            0,      63 },
    { 0x8005E7F0, 80, 0x00EE6F69, omt_draw_track_sprites_, "omt_draw_track_sprites", 0,      39 },
    { 0x8005E930, 75, 0x4782F7BE, omt_same_side_,          "omt_same_side",          OUT_V0, 65 },
    { 0x8005EA5C, 16, 0x656E2B69, omt_reset_objects_,      "omt_reset_objects",      0,      154 },
    { 0x8005EA9C, 71, 0x2672B747, omt_rider_slide_sound_,   "omt_rider_slide_sound",   0,      1199 },
    { 0x8005EBB8, 85, 0x9B27F311, omt_rider_fx2_,         "omt_rider_fx2",          0,      158 },
    { 0x8005ED0C, 33, 0xAA21CFA4, omt_rider_fx_,           "omt_rider_fx",           0,      73 },
    { 0x8005ED90, 171, 0x7D48ACBA, omt_update_ranking_,   "omt_update_ranking",     0,      107 },
    { 0x8005F390, 51, 0x132E6C6A, omt_draw_shadows_,       "omt_draw_shadows",       0,      173 },
    { 0x8005F4C4, 262, 0xF7955C3C, omt_init_rider_,       "omt_init_rider",         0,      1770 },
    { 0x8005F8DC, 19, 0xF4C75D9B, omt_attach_camera_,      "omt_attach_camera",      0,      19 },
    { 0x8005FCD0, 72, 0x76803918, omt_init_camera_,        "omt_init_camera",        0,      214 },
    { 0x8005FE5C, 166, 0x760B0D68, omt_set_camera_mode_,  "omt_set_camera_mode",    0,      57 },
    { 0x800600F4, 19, 0xAD2AC1CF, omt_camera_push_,        "omt_camera_push",        0,      19 },
    { 0x80060140, 124, 0x7E41F33B, omt_camera_filter_,    "omt_camera_filter",      OUT_V0, 129 },
    { 0x8006095C, 206, 0x4FDC3445, omt_camera_follow_,    "omt_camera_follow",      0,      558 },
    { 0x80061794, 242, 0x8B830212, omt_apply_gravity_,    "omt_apply_gravity",      0,      509 },
    { 0x80061B5C, 156, 0xC4970C22, omt_limit_speed_,      "omt_limit_speed",        0,      105 },
    { 0x80061DCC, 109, 0xDE809A4F, omt_steer_velocity_,   "omt_steer_velocity",     OUT_V0, 196 },
    { 0x80061F80, 90, 0x4D5F054F, omt_slope_average_,     "omt_slope_average",      OUT_V0, 739 },
    { 0 } };
