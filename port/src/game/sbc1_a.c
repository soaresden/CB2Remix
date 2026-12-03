/* Overlay de la course (SBC1.BIN, chargé à 0x8005AEA8) : préparation de la course et des riders, image du joueur
 * (décor, objets, riders, effets, sprites), caméras (modes, suivi, filtres), physique du rider (pesanteur, vitesse,
 * pente), classement et adversaires.
 *
 * Rider (u32 de SBC1_RIDERS, 18716 octets) : +40 / +304 sol (88 octets), +60 s16 segment, +128 / +216 boutons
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
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) : matrice local -> écran dans le GTE */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_GET_LWS          0x8003053Cu   /* GsGetLws(coord, lw, ls) */
#define GS_SORT_OBJECT4     0x80031414u   /* GsSortObject4(objet, ot, décalage) */
#define READ_GEOM_OFFSET    0x800201FCu   /* ReadGeomOffset(&x, &y) : centre de l'écran du GTE */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */

/* ---- fonctions de l'overlay (pas encore lisibles) ---- */
#define SBC1_DRAW_RIDER_PARTS   0x8006ACA0u   /* trie les morceaux du rider (ot, rider, décalage) */
#define SBC1_DRAW_RIDER_SHADOW  0x8006AA38u   /* ombre / effet du rider ; renvoie un pointeur gardé en +480 */
#define SBC1_RIDER_FX_A         0x8006BB44u
#define SBC1_RIDER_FX_B         0x8006ABB8u
#define SBC1_DRAW_FX_PACKET     0x8007ECE4u   /* écrit des primitives à partir de GS_PACKET_P ; renvoie la suite */
#define SBC1_FX_7               0x800809E8u
#define SBC1_FX_9               0x80080AD4u
#define SBC1_FX_9_EXTRA         0x80080B94u
#define SBC1_DRAW_COURSE_SPRITES 0x80080788u
#define SBC1_SLIDE_SOUND        0x8007DBA8u   /* son de la glisse, sbc1_c.c */

/* fonctions de ce fichier, appelées par leur adresse (version lisible ou code d'origine) */
#define SBC1_RESET_OBJECTS       0x8005E93Cu
#define SBC1_RIDER_FX2           0x8005EA98u
#define SBC1_SET_CAMERA_MODE     0x800601E0u
#define SBC1_DRAW_SCENERY        0x8005DC2Cu
#define SBC1_FX_VALID            0x8005DB88u
#define SBC1_DRAW_OBJECTS        0x8005E448u
#define SBC1_DRAW_TRACK_SPRITES  0x8005E6D0u
#define SBC1_CAMERA_FILTER       0x800604C4u
#define SBC1_INIT_CAMERA         0x80060054u
#define SBC1_ATTACH_CAMERA       0x8005F7BCu
#define SBC1_COUNTER_FN          0x8005BB54u
#define SBC1_SET_SETTING         0x8005BBF4u
#define SBC1_SET_VIEWS           0x8005BDC4u
#define SBC1_INIT_RIDER          0x8005F3A4u

/* ---- variables ---- */
#define GS_ACTIVE_BUFF      0x8005AE7Cu   /* s16 : tampon d'image actif (libgs) */
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define SBC1_OT_SHIFT       0x8008C2D8u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define SBC1_SCRATCH_IDX    0x8008C2DCu   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define SBC1_FX_PARAM       0x8008C904u   /* s16 : paramètre des effets (passé à plusieurs routines de tri) */
#define SBC1_COUNTER        0x8008C7A0u   /* u32 : compteur (posé ou augmenté sans débordement) */
#define SBC1_MODE           0x8008EA50u   /* s32 : sous-mode de la course (6 ou 7 : effet supplémentaire) */
#define SBC1_SETTING        0x8008EA5Cu   /* s32 : réglage posé par sbc1_set_setting (ni négatif ni 1) */
#define SBC1_FX_TABLE       0x8008AA88u   /* 4 x { s16 type, s16 numéro } : effets à afficher */
#define SBC1_GS_OT          0x8008FCF0u   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define SBC1_PACKET_AREA    0x8008FD2Cu   /* 2 x u32 : zones des primitives des deux tampons */
#define SBC1_RIDERS         0x80090DF0u   /* u32[] : riders affichés (pointeurs) */
#define SBC1_FX_OBJ         0x80091004u   /* u32 : objet de l'effet supplémentaire du type 9 */
#define SBC1_CUR_OT         0x80090FE4u   /* u32 : GsOT de l'image en cours */
#define SBC1_COURSE         0x80091034u   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define SBC1_GEOM_OFS_X     0x80091038u   /* s32 : centre de l'écran gardé (x) */
#define SBC1_GEOM_OFS_Y     0x80091040u   /* s32 : (y) */

#define MALLOC              0x8001F270u   /* allocation dans le tas du jeu (taille arrondie à 16) ; 0 si plein */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) (SDK) : racine carrée en virgule fixe à 12 bits */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define SET_LIGHT_ANGLES    0x8002E700u   /* matrice des lumières à partir d'angles (pile de matrices autour) */
#define SBC1_DRAW_SCENE_OBJ  0x8005DD7Cu  /* affiche un objet du décor (5 arguments de plus sur la pile) */
#define SBC1_INIT_OBJECTS   0x8006491Cu   /* prépare la liste des objets d'un rider (+484, +3160) */
#define SBC1_GROUND_SLOPE   0x8006FD50u   /* pente du sol dans une direction (sol, angle) */
#define SBC1_RIDER_FX_C     0x8006AC38u
#define SBC1_RIDER_FX_D     0x8006B54Cu
#define SBC1_RIDER_FX_E     0x8006BE38u
#define SBC1_LOAD_MODEL     0x80079B14u   /* charge un modèle (8, nom) ; renvoie son descripteur */
#define SBC1_USE_MODEL      0x8007A5D8u
#define SBC1_SET_SKY        0x80078790u   /* couleur (r, v, b) et deux paramètres de la manche */
#define SBC1_ROTATE_VECTOR  0x80088F1Cu   /* tourne un vecteur s16 (entrée, sortie) par la matrice du rider */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define ROUND               0x80057458u   /* u32 : manche en cours */
#define SBC1_ROUND_COLOR    0x8008C6E4u   /* 8 octets par manche : r, v, b… */
#define SBC1_ROUND_PARAM    0x8008C760u   /* 2 x s16 par manche */
#define SBC1_RIDER_EXTRA    0x8008EA60u   /* u32[] : bloc de 440 octets par rider */
#define SBC1_PLAYER_DATA    0x8008EA68u   /* 4744 octets par joueur (+0 s16 segment de départ, +128, +896, +3456 :
                                             blocs donnés au rider en +500..+508, +4736 caméra…) */
#define SBC1_OT_TAGS        0x8008FD18u   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define SBC1_VIEW           0x8008FD20u   /* s16[10] : centres et tailles des vues (écran partagé) */
#define SBC1_PLACED_N       0x8008FD34u   /* s32 : nombre d'objets affichés dans l'image */
#define SBC1_PLACED         0x8008FD38u   /* u32 : 20 numéros d'objets affichés (-1 : libre) */
#define SBC1_SHOW_FX_D      0x8008FD3Cu   /* s16 : effet D affiché */
#define SBC1_ROUND_COPY     0x8008FD48u   /* s16 : manche (copie) */
#define SBC1_PLACING        0x8008FD9Cu   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define SBC1_COURSE_OBJS    0x80090DD0u   /* u32 : table des objets par décor (56 octets : +12 3 x s16 numéros) */
#define SBC1_PLACE_ARG      0x8009103Cu   /* u32 : argument de l'affichage du décor */
#define S_PPT               0x8008AAACu   /* nom de modèle de 3 lettres (piste 6) */

#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) : distance de projection */
#define SBC1_TRACK_DIST     0x8007D5C8u   /* distance parcourue sur la piste (piste, segment) */
#define SBC1_OPP_UPDATE     0x800692F0u   /* avance un adversaire (segment, numéro, &arguments, joueur + 2184) */
#define SBC1_OPP_LIST       0x80081464u   /* liste des adversaires proches (mode, liste, table) */
#define SBC1_OPP_NEAR       0x8008EA10u   /* indices des adversaires proches ; +32 : nombre, par joueur */
#define SBC1_OPPONENTS      0x80090FECu   /* u32 : table des adversaires (+0 s32, +4 s32 jeu de données 0/1 ;
                                             8 x 168 octets dès +0 : +14 s16 état par jeu, +18 68 octets par jeu) */

#define GS_SET_VIEW         0x8003085Cu   /* pose la vue de la caméra (fonction de libgs, à préciser) */
#define SBC1_CAMERA_NEXT    0x80060174u   /* passe au mode de caméra suivant */
#define SBC1_UPDATE_CAMERA  0x80061694u
#define SBC1_DRAW_SKY       0x800789BCu   /* fond (ot, mot du scratchpad, hauteur ou -1) */
#define SBC1_DRAW_SNOW      0x80079694u   /* particules (ot, vitesse x, y, z ; 3 arguments sur la pile) */
#define SBC1_SET_MODEL_POS  0x8007A058u   /* place le modèle du rider (ot, modèle, repère) */
#define SBC1_CAM_BUTTONS    0x8008E9E4u   /* u16 : boutons qui changent la caméra */
#define SBC1_VIEW_POINT     0x8008EA00u   /* vue de la caméra passée à GS_SET_VIEW */
#define SBC1_SNOW_ON        0x8008FD84u   /* u32 : particules affichées */

#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define GS_SET_REF_VIEW2    0x80030984u   /* GsSetRefView2(v) : vue {vp xyz, vr xyz, rz, super} */
#define SBC1_CAMERA_IDLE    0x8006146Cu   /* caméra quand le rider n'est pas en course (+18712 : +100 >= 0) */
#define SBC1_CAMERA_FOLLOW  0x80060CE0u   /* caméra qui suit le rider (rider, distance, actif) */
#define SBC1_CAMERA_FIRST   0x800606B4u   /* caméra subjective (rider, valeur gardée +400, actif) */

#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) (SDK) : racine carrée entière */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) probable */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) probable */
#define SET_DRAW_MODE       0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) probable */
#define SBC1_OT_INIT        0x80063758u   /* prépare un GsOT (ot, tableau, précision 11 = 2048 entrées) */
#define SBC1_INIT_RACERS    0x80063C68u   /* sbc1_initRacers (nom du Remix) */
#define SBC1_RIDER_SETUP    0x8006418Cu 
#define SBC1_RIDER_START    0x80063780u
#define SBC1_RIDER_PLACE    0x80063B04u   /* place le rider sur la piste (rider, piste, sens) */
#define SBC1_RIDER_PLACE_AT 0x80069010u   /* place le rider à un point donné */
#define SBC1_RIDER_HEADING  0x80064050u   /* (rider, à l'envers) */
#define SBC1_SEG_START      0x8007EB44u   /* point et cap de départ d'un segment ; renvoie le cap */
#define SBC1_SEG_INFO       0x8006524Cu
#define SBC1_GROUND_HIT     0x8006F6E8u   /* sol sous un point (sol, &résultat) */
#define SBC1_GRAVITY_A      0x8008ABB4u   /* s32 : pesanteur en l'air au-delà de 0xA000 de vitesse verticale */
#define SBC1_GRAVITY_B      0x8008ABB8u   /* s32 : pesanteur ordinaire */
#define SBC1_GRAVITY_C      0x8008ABBCu   /* s32 : pesanteur des états 1 et 2 */
#define SBC1_OPP_DEFAULT    0x8008AA70u   /* 8 x s16 : valeur +12 par défaut des adversaires */
#define S_CONTINUE          0x8008AA98u   /* texte du menu de pause (« Continue ») */
#define S_EXIT              0x8008AAA4u   /* (« Exit ») */
#define SBC1_KIND_TABLE     0x8008C2E0u   /* 60 octets par genre de course : 10 x { s16, s16, s16 drapeau } */
#define SBC1_RACE_FLAG54    0x8008EA54u
#define SBC1_RACE_FLAG58    0x8008EA58u
#define SBC1_RIDER_EXTRA0   0x8008EA64u   /* copie de SBC1_RIDER_EXTRA[0] */
#define SBC1_KIND_ENTRY     0x8008FD40u   /* u32 : entrée de SBC1_KIND_TABLE de la course */
#define SBC1_RACE_FLAG44    0x8008FD44u
#define SBC1_FADE_TILE      0x8008FD4Cu   /* 2 x TILE (16 octets) semi-transparents plein écran */
#define SBC1_FADE_MODE      0x8008FD6Cu   /* 2 x DR_MODE (12 octets) */
#define SBC1_PAUSE_MENU     0x800911B8u   /* 6 mots : textes du menu de pause */

/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

static s32 course_track(void) { return rds16(rd32(SBC1_COURSE) + 20); }

/* 0x8005BABC : début d'image : la zone des primitives et la table d'ordre du tampon actif, table vidée (2048 entrées) */
static void sbc1_begin_frame(void) {
    s32 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL1(GS_SET_WORK_BASE, rd32(SBC1_PACKET_AREA + 4 * buf));
    u32 ot = SBC1_GS_OT + 20 * buf;
    for (int i = 0; i < 1; i++, ot += 40) {           /* une seule table par image */
        wr32(SBC1_CUR_OT + 4 * i, ot);
        CALL2(CLEAR_OTAG_R, rd32(ot + GSOT_ORG), 2048);
    }
}

/* 0x8005BB54 : compteur : mode 0 = le poser à v ; mode 1 = lui ajouter v s'il ne déborde pas ; renvoie sa valeur */
static u32 sbc1_counter(u32 v, u32 mode) {
    if (mode == 0) wr32(SBC1_COUNTER, v);
    else if (mode == 1) {
        u32 c = rd32(SBC1_COUNTER);
        if (c < ~v) wr32(SBC1_COUNTER, c + v);
    }
    return rd32(SBC1_COUNTER);
}

/* 0x8005BBF4 : pose le réglage (les valeurs négatives et 1 sont ignorées) */
static void sbc1_set_setting(s32 v) {
    if (v >= 0 && v != 1) wr32(SBC1_SETTING, (u32)v);
}

/* 0x8005E93C : vide la liste des objets d'un décor (attribut de chaque objet, compteurs +392 et +3160) */
static void sbc1_reset_objects(u32 o) {
    u32 obj = rd32(o + 484);
    s32 n = rds32(o + 488);
    wr32(o + 392, 0);
    wr32(o + 3160, 0);
    for (s32 i = 0; i < n; i++, obj += 24) wr32(rd32(obj + 4), 0);
}

/* 0x8005E448 : affiche les objets d'un décor (dans l'ordre ou à l'envers selon +3148), puis les morceaux du rider */
static void sbc1_draw_objects(u32 ot, u32 o) {
    s32 shift = rds32(SBC1_OT_SHIFT) + 3;
    s32 n = rds32(o + 488);
    u32 objs = rd32(o + 484);
    s16 forward = rds16(o + 3148);
    SP -= 128;
    CALL1(SBC1_RESET_OBJECTS, o);
    u32 ls = SP + 16, lw = SP + 48;                   /* deux matrices sur la pile */
    for (s32 i = 0; i < n; i++) {
        u32 obj = objs + 24 * (u32)(forward ? i : n - 1 - i);    /* objet : +0 attribut, +4 repère, +8 modèle */
        if (rds32(obj + 20) == -1 || rd32(obj + 8) == 0) continue;
        u32 coord = rd32(obj + 4);
        wr32(obj, 0);
        CALL3(GS_GET_LWS, coord, lw, ls);
        CALL1(GS_SET_LS_MATRIX, ls);
        CALL3(GS_SORT_OBJECT4, obj, ot, (u32)shift);
    }
    CALL2(GS_GET_LS, o + 392, ls);
    CALL1(GS_SET_LS_MATRIX, ls);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + 16);     /* 4 entrées plus loin dans la table */
    CALL3(SBC1_DRAW_RIDER_PARTS, ot, o, (u32)shift);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - 16);
    SP += 128;
}

/* 0x8005DB88 : 0 si l'effet (type, numéro) existe sur cette piste, -1 sinon */
static s32 sbc1_fx_valid(s32 type, u32 num) {
    switch (type) {
    case 0: return num - 113 < 17 ? 0 : -1;
    case 7: return num - 48 < 5 ? 0 : -1;
    case 8: return num - 100 < 6 ? 0 : -1;
    case 9: return (num - 4 < 48 || num - 57 < 16 || num - 80 < 115) ? 0 : -1;
    default: return -1;
    }
}

/* 0x8005E598 : affiche les effets de la table SBC1_FX_TABLE qui correspondent à (type, numéro) */
static void sbc1_draw_fx(u32 a0, u32 a1, s32 type, s32 num) {
    for (u32 k = 0; k < 16; k += 4) {
        if (type != rds16(SBC1_FX_TABLE + k) || num != rds16(SBC1_FX_TABLE + k + 2)) continue;
        if (type == 2)
            wr32(GS_PACKET_P, CALL4(SBC1_DRAW_FX_PACKET, a0, (u32)(s32)rds16(SBC1_FX_PARAM), rd32(GS_PACKET_P), a1));
        else if (type == 7) CALL0(SBC1_FX_7);       /* arguments laissés dans A0..A3 */
        else if (type == 9) CALL0(SBC1_FX_9);
    }
    if (type == 9 && ((u32)num - 142 < 3 || (u32)num - 180 < 5)) CALL1(SBC1_FX_9_EXTRA, rd32(SBC1_FX_OBJ));
}

/* 0x8005E810 : -1 si p et q (+20 : x, y, z) sont du même côté du plan de normale n, 0 sinon (p nul : origine) */
static s32 sbc1_same_side(u32 p, u32 q, u32 n) {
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

/* 0x8005E6D0 : sprites propres à certaines pistes (pistes 3 et 4, selon la position du rider), courses de genre 1 ou 2 */
static void sbc1_draw_track_sprites(u32 ot, u32 r) {
    SP -= 48;
    s32 which = -1, flag = 0, skip = 0;
    s32 shift = rds32(SBC1_OT_SHIFT) + 3;
    s32 track = course_track();
    s32 pos = rds16(r + 60);
    if (track == 3) {
        skip = 8;
        if ((u32)(pos - 99) < 12) { which = 0; flag = -1; }
        else if (pos >= 148) { which = 1; flag = -1; }
    } else if (track == 4 && pos == 83) {
        which = 0; flag = -1; skip = 48;
    }
    u32 kind = rd32(rd32(SBC1_COURSE) + 24);
    if (kind - 1 < 2 && which >= 0) {
        u32 ofs = (u32)skip * 4;
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + ofs);
        wr32(SP + 16, r + 44);
        wr32(SP + 20, (u32)shift);
        wr32(SP + 24, 0x1F800000u + rd32(SBC1_SCRATCH_IDX) * 4);
        CALL4(SBC1_DRAW_COURSE_SPRITES, ot, (u32)which, (u32)((s32)(flag << 16) >> 31), (u32)(s32)rds16(SBC1_FX_PARAM));
        wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - ofs);
    }
    SP += 48;
}

/* 0x8005E97C : son de glisse du rider r à la vitesse a1 : angle de la planche par rapport à la trajectoire, au sol
 * ou non, sorte de neige (forcée à 4 sur certaines pistes) */
static void sbc1_rider_slide_sound(u32 r, u32 a1) {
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
    CALL4(SBC1_SLIDE_SOUND, a1, (u32)(s32)(s16)rel, (u32)hidden, (u32)style);
    SP += 48;
}

/* 0x8005EBEC : effets d'un rider (a2 != a3 : actif) ; mode 3 et sous-mode 6..7 : effet supplémentaire */
static void sbc1_rider_fx(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    CALL3(SBC1_RIDER_FX_A, a0, a1 + 1992, on);
    if (a3 == 3) {
        s32 m = rds32(SBC1_MODE);
        if (m < 8 && m >= 6) CALL2(SBC1_RIDER_FX_B, a0, on);
    }
}

/* 0x8005F270 : ombre des riders affichés (un seul ici) ; en mode 2, a1 n'est passé que si l'état du rider n'est pas 3 */
static void sbc1_draw_shadows(s32 mode, u32 a1) {
    SP -= 56;
    for (int i = 0; i < 1; i++) {
        u32 r = rd32(SBC1_RIDERS + 4 * i);
        u32 arg = 0;
        if (i == 0 && mode == 2) arg = rds16(rd32(r + 1752)) != 3 ? a1 : 0;
        wr32(SP + 16, 0);
        wr32(r + 480, CALL4(SBC1_DRAW_RIDER_SHADOW, rd32(SBC1_CUR_OT), r, arg, 0));
    }
    SP += 56;
}

/* 0x8005F7BC : relie une caméra c au rider r (copie de sa position +112..+124, pointeur +4736, numéro +4740) */
static void sbc1_attach_camera(u32 c, u32 r, u32 v) {
    for (int i = 0; i < 4; i++) wr32(c + 4 * i, rd32(r + 112 + 4 * i));
    wr16(c + 1260, rd16(r + 4740));
    u32 p = rd32(r + 4736);
    wr32(c + 1264, p);
    wr32(p + 28, (u32)(s32)rds16(c + 1260));
    wr32(rd32(c + 1264) + 72, v);
}

/* 0x80060054 : prépare une caméra (cibles vidées, 4 positions identiques, centre de l'écran gardé) */
static void sbc1_init_camera(u32 c, u32 a1, u32 a2, u32 a3) {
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
    CALL2(READ_GEOM_OFFSET, SBC1_GEOM_OFS_X, SBC1_GEOM_OFS_Y);
    SP += 24;
}

/* 0x80060478 : ajoute une position (3 mots) à l'historique circulaire de 4 positions de la caméra */
static void sbc1_camera_push(u32 c, u32 pos) {
    s32 i = rds32(c + 396) + 1;
    if (i >= 4) i = 0;
    wr32(c + 396, (u32)i);
    u32 e = c + 24 * (u32)i;
    wr32(e + 300, rd32(pos)); wr32(e + 304, rd32(pos + 4)); wr32(e + 308, rd32(pos + 8));
}

/* 0x8005B7C0 : réserve la mémoire de la course (rider, son bloc annexe, son modèle, tables d'ordre, objets placés)
 * puis pose la couleur de la manche ; renvoie -1, ou 0 si la mémoire manque */
static u32 sbc1_alloc_race(void) {
    u32 ret = 0;
    SP -= 64;
    u32 name = SP + 24;                               /* copie du nom de modèle sur la pile */
    for (int k = 0; k < 4; k++) wr8(name + k, rd8(S_PPT + k));
    for (int i = 0; i < 1; i++) {                     /* un rider */
        u32 slot = SBC1_RIDERS + 4 * i;
        wr32(slot, CALL1(MALLOC, 18716));
        u32 extra = CALL1(MALLOC, 440);
        wr32(SBC1_RIDER_EXTRA + 4 * i, extra);
        if (rd32(slot) == 0 || extra == 0) goto out;
        wr32(rd32(slot) + 18700, CALL2(SBC1_LOAD_MODEL, 8, course_track() == 6 ? name : 0));
        CALL1(SBC1_USE_MODEL, rd32(rd32(slot) + 18700));
        u32 pd = SBC1_PLAYER_DATA + 4744 * i;
        wr32(rd32(slot) + 500, pd + 128);
        wr32(rd32(slot) + 504, pd + 896);
        wr32(rd32(slot) + 508, pd + 3456);
        u32 r = rd32(slot);
        CALL4(SBC1_INIT_OBJECTS, r + 484, r + 3160, i != 0, 0);
    }
    for (int i = 0; i < 1; i++) {                     /* les deux tables d'ordre */
        u32 p = CALL1(MALLOC, 8384);
        wr32(SBC1_OT_TAGS + 8 * i, p);
        if (!p) goto out;
        p = CALL1(MALLOC, 8384);
        wr32(SBC1_OT_TAGS + 4 + 8 * i, p);
        if (!p) goto out;
    }
    u32 p = CALL1(MALLOC, 80);
    wr32(SBC1_PLACED, p);
    if (!p) goto out;
    u32 round = rd32(ROUND);
    wr16(SBC1_ROUND_COPY, (u16)round);
    s32 k = (s16)round;
    wr32(SP + 16, (u32)(s32)rds16(SBC1_ROUND_PARAM + 4 * k + 2));
    CALL4(SBC1_SET_SKY, rd8(SBC1_ROUND_COLOR + 8 * k), rd8(SBC1_ROUND_COLOR + 8 * k + 1),
          rd8(SBC1_ROUND_COLOR + 8 * k + 2), (u32)(s32)rds16(SBC1_ROUND_PARAM + 4 * k));
    ret = (u32)-1;
out:
    SP += 64;
    return ret;
}

/* 0x8005BDC4 : centres et tailles des vues : 1 = écran partagé en deux colonnes, 2 = en deux lignes, sinon une vue */
static void sbc1_set_views(s32 split) {
    s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
    u32 v = SBC1_VIEW;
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

/* 0x8005DC2C : affiche le décor (à chaque image) : lumières, les 3 objets fixes du décor a4 (numéros >= 0), puis
 * le décor a4 lui-même */
static void sbc1_draw_scenery(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 obj = game_arg(4);
    SP -= 72;
    wr32(SBC1_PLACED_N, 0);
    u32 placed = rd32(SBC1_PLACED);
    for (int i = 19; i >= 0; i--) wr32(placed + 4 * i, (u32)-1);
    CALL1(SET_LIGHT_ANGLES, LIGHT_ANGLES);
    wr32(SBC1_PLACING, (u32)-1);
    for (int k = 0; k < 3; k++) {
        s32 id = rds16(rd32(SBC1_COURSE_OBJS) + obj * 56 + 2 * k + 12);
        if (id < 0) continue;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, 1); wr32(SP + 28, 0); wr32(SP + 32, 0);
        CALL4(SBC1_DRAW_SCENE_OBJ, a0, a1, a2, (u32)id);
    }
    wr32(SBC1_PLACING, obj);
    wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, rd32(SBC1_PLACE_ARG)); wr32(SP + 28, a3); wr32(SP + 32, 2);
    CALL4(SBC1_DRAW_SCENE_OBJ, a0, a1, a2, obj);
    SP += 72;
}

/* 0x8005EA98 : effets du rider r (traînée, neige…) ; a2 != a3 : actif ; a3 = 3 : sans le dernier effet */
static void sbc1_rider_fx2(u32 a0, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    s32 n = rds16(r + 2178) - 1;
    if (n < 0) n = 0;
    u16 col = rd16(r + 1900);
    SP -= 72;
    if (rds16(rd32(r + 1752)) == 1 || rds32(rd32(SBC1_COURSE) + 24) == 6) {
        wr32(SP + 16, 0);
        wr16(r + 1978, (u16)CALL4(SBC1_RIDER_FX_C, a0, (u32)(s32)rds16(r + 1984), (u32)(s32)rds16(r + 1978), 0));
    } else wr16(r + 1978, 200);
    if (rds16(SBC1_SHOW_FX_D) != 0) {
        wr32(SP + 16, 100);
        CALL4(SBC1_RIDER_FX_D, a0, rd32(r + 2120) + 52 * (u32)n, r + 1992 + 68, on);
    }
    if (a3 != 3) {
        wr32(SP + 16, (u32)(s32)rds16(r + 2178)); wr32(SP + 20, 0); wr32(SP + 24, 0);
        wr32(SP + 28, (u32)-1); wr32(SP + 32, col);
        CALL4(SBC1_RIDER_FX_E, a0, r + 3592, (u32)(s32)rds16(r + 3246), rd32(r + 2120));
    }
    SP += 72;
}

/* 0x800604C4 : filtre d'une valeur de la caméra : historique de 4 valeurs (+264) ; target y entre (les valeurs qui
 * la dépassent dans le sens de la tendance sont ramenées à elle), la plus ancienne en sort ; cur s'en rapproche
 * (d'un coup si l'écart est < 6, sinon de 5 + écart/64) ; renvoie la nouvelle valeur */
static s32 sbc1_camera_filter(u32 c, s32 target, s32 cur) {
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

/* 0x80061ECC : limite la vitesse horizontale du rider (+18656 x, +18664 z) : plafond +1788 (moitié si a2, réduit
 * en pourcentage si +3156 < 0), freinage selon l'état +1844 ; a1 : ralentir toujours */
static void sbc1_limit_speed(u32 r, s32 a1, s32 a2, s32 a3) {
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

/* 0x8006213C : tourne la vitesse du rider vers son cap (+474) d'au plus max_turn ; la vitesse perd une part
 * (angle/div)/1024 ; renvoie -1 s'il va vers l'avant (écart < 90°), 0 sinon */
static u32 sbc1_steer_velocity(u32 r, s32 max_turn, s32 div) {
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

/* 0x800622F0 : pente moyenne du sol sous le rider (moyenne glissante sur 16 images, tableaux +136 et +200 de sa
 * caméra) : renvoie (pente avant << 16) | pente de côté, chacune / 16 */
static u32 sbc1_slope_average(u32 r) {
    s32 n = rds32(r + 3256) % 16;
    u32 ground = rd32(r + 328) == 0 ? r + 40 : r + 304;
    s32 head = (s32)((u32)rds16(r + 474) << 20) >> 20;
    u32 cam = rd32(r + 1752);
    u32 fwd = cam + 136, side = cam + 200;
    s32 a = (s16)CALL2(SBC1_GROUND_SLOPE, ground, (u32)head);
    s32 b = (s16)CALL2(SBC1_GROUND_SLOPE, ground, (u32)((s32)((u32)(head - 1024) << 20) >> 20));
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

/* 0x800624BC : petite poussée du rider (+18640.. : 3 x s32) dans une des 4 directions de son repère */
static void sbc1_rider_nudge(u32 r, s32 dir) {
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

/* 0x8005EC70 : classement des riders (+18708) : par distance parcourue sur la piste, et à segment égal par l'angle
 * de l'un vers l'autre comparé au sens du segment ; un seul rider ici. Écrit sur un tableau de 3 mots par rider
 * décalés d'un mot (segment, place, distance), comme dans le jeu. */
static void sbc1_update_ranking(void) {
    enum { N = 1 };
    s32 track = course_track();
    SP -= 96;
    u32 t = SP + 16;
    for (int i = 0; i < N; i++) {
        u32 r = rd32(SBC1_RIDERS + 4 * i), e = t + 4 * i;
        wr32(e + 4, (u32)(i + 1));
        wr32(e, (u32)(s32)rds16(r + 148));
        wr32(e + 8, CALL2(SBC1_TRACK_DIST, (u32)track, (u32)(s32)rds16(rd32(SBC1_RIDERS + 4 * i) + 148)));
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
            u32 objs = rd32(SBC1_COURSE_OBJS);
            u32 cur = objs + (u32)seg * 56;
            s32 next = seg;
            for (int k = 0; k < 3; k++) { s32 v = rds16(cur + 12 + 2 * k); if (next < v) next = v; }
            u32 ri = rd32(SBC1_RIDERS + 4 * i), rj = rd32(SBC1_RIDERS + 4 * j);
            u32 a = CALL2(RATAN2, rd32(rj + 132) - rd32(ri + 132), rd32(rj + 140) - rd32(ri + 140));
            u32 nxt = rd32(SBC1_COURSE_OBJS) + (u32)next * 56;
            u32 b = CALL2(RATAN2, rd32(nxt) - rd32(cur), rd32(nxt + 8) - rd32(cur + 8));
            s32 d = (s32)((a - b) << 20) >> 20;
            pi = rds32(ei + 4); pj = rds32(ej + 4);
            if ((u32)(d + 1024) < 2049 ? pi < pj : pj < pi) { wr32(ei + 4, (u32)pj); wr32(ej + 4, (u32)pi); }
        }
    for (int i = 0; i < N; i++) wr16(rd32(SBC1_RIDERS + 4 * i) + 18708, (u16)rd32(t + 4 * i + 4));
    SP += 96;
}

/* appel de la mise à jour d'un adversaire k (jeu de données set) ; son état est rangé en +14 + 2 * set */
static void opp_update(s32 k, s32 set) {
    u32 e = rd32(SBC1_OPPONENTS) + 168 * (u32)k;
    u32 args = SP + 16;                               /* deux arguments sur la pile, dont l'adresse est passée */
    wr32(args, e + 18 + 68 * (u32)set);
    wr32(args + 4, e + 18 + 68 * (u32)set + 34);
    u32 st = CALL4(SBC1_OPP_UPDATE, (u32)(s32)rds16(e + 14), (u32)k, args, rd32(SBC1_RIDERS) + 2184);
    wr16(rd32(SBC1_OPPONENTS) + 168 * (u32)k + 2 * (u32)set + 14, (u16)st);
}

/* 0x8005F90C : adversaires : all = -1 : tous mis à jour au départ (sauf celui du joueur), ou les proches seulement
 * en course ; sinon : ceux dont l'état est négatif */
static void sbc1_update_opponents(s32 all) {
    s32 me = rds16(rd32(SBC1_COURSE));
    u32 tbl = rd32(SBC1_OPPONENTS);
    s32 set = rds32(tbl + 4);
    SP -= 64;
    if (all == -1) {
        if (rd32(tbl) == 0 && set == 0) {
            for (int k = 0; k < 8; k++) if (k != me) opp_update(k, 0);
            CALL3(SBC1_OPP_LIST, 1, SBC1_OPP_NEAR, rd32(SBC1_OPPONENTS));
        } else {
            u32 mode = (rds32(rd32(SBC1_OPPONENTS)) > 0 && set == 0) ? 3 : 1;
            CALL3(SBC1_OPP_LIST, mode, SBC1_OPP_NEAR, rd32(SBC1_OPPONENTS));
            s32 n = rds32(SBC1_OPP_NEAR + 32 + 4 * me);
            for (s32 i = 0; i < n; i++) opp_update(rds32(SBC1_OPP_NEAR + 4 * i), set);
        }
    } else {
        for (int k = 0; k < 8; k++)
            if (rds16(rd32(SBC1_OPPONENTS) + 168 * k + 2 * set + 14) < 0) opp_update(k, set);
    }
    SP += 64;
}

/* 0x800601E0 : change le mode de la caméra du rider r (0 à 6 : distance de projection, recul, hauteur…) ; la
 * projection n'est reposée que si +18710 < 1 */
static void sbc1_set_camera_mode(u32 r, u32 mode) {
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

/* 0x8005D6A4 : image du joueur idx : effets du rider, changement de caméra (bouton ou état), caméra, décor, fond,
 * particules, riders (others : dessiner aussi les autres), sprites de la piste ; renvoie sbc1_fx_valid de la position
 * du rider (-1 : fond dessiné) */
static u32 sbc1_draw_player_view(u32 ot, u32 idx, u32 a2, u32 a3) {
    u32 others = game_arg(4);
    SP -= 96;
    u32 r = rd32(SBC1_RIDERS + 4 * idx);
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 cam = rd32(r + 1752);
    s32 cmode = rds16(cam);
    s32 braking = rds32(r + 1848);
    u32 body = r + 40;
    CALL4(SBC1_RIDER_FX2, ot, r, a2, a3);
    if (a2 == a3 && a2 != 3) {
        int change = 0;                               /* demande de changement de caméra */
        if (rds16(r + 18686) != 0) {
            if (rds16(r + 18688) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else if (((rd32(r + 128) ^ rd32(r + 216)) & rd32(r + 128) & rd16(SBC1_CAM_BUTTONS)) != 0) {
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
            CALL1(SBC1_CAMERA_NEXT, r);
            cmode = rds16(cam);
            CALL2(SBC1_SET_CAMERA_MODE, r, (u32)cmode);
        }
    }
    CALL2(SBC1_UPDATE_CAMERA, r, on);
    wr32(SP + 16, rd32(cam + 420));
    CALL4(SBC1_DRAW_SCENERY, ot, cam, body + 4, 1);
    CALL1(GS_SET_VIEW, SBC1_VIEW_POINT);
    u32 fxv = CALL2(SBC1_FX_VALID, (u32)course_track(), (u32)(s32)rds16(body + 20));
    u32 scratch = 0x1F800000u + rd32(SBC1_SCRATCH_IDX) * 4;
    if (fxv == (u32)-1) CALL3(SBC1_DRAW_SKY, ot, scratch, a3 == 3 ? 150 : (u32)-1);
    if (rd32(SBC1_SNOW_ON) != 0) {
        wr32(SP + 16, 1);
        wr32(SP + 20, 0x1F800000u + rd32(SBC1_SCRATCH_IDX) * 4);
        if (cmode == 3 || cmode == 5) {
            wr32(SP + 24, 0);
            CALL4(SBC1_DRAW_SNOW, ot, 0, 0, 0);
        } else {
            wr32(SP + 24, a2 != a3);
            CALL4(SBC1_DRAW_SNOW, ot, rd32(body + 92) - rd32(body + 180), rd32(body + 96) - rd32(body + 184),
                  rd32(body + 100) - rd32(body + 188));
        }
    }
    for (u32 i = 0; i < 1; i++) {
        u32 o = rd32(SBC1_RIDERS + 4 * i);
        if (rd32(o + 3260) == 0) continue;
        if (i == idx) {
            if (cmode == 1 && rds16(cam + 8) < 0 && braking == 0 && rds16(r + 18686) != 3) continue;   /* vue subjective */
            wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
        } else {
            if (others == 0) continue;
            for (int k = 0; k < 3; k++) wr32(o + 416 + 4 * k, rd32(o + 44 + 4 * k) - rd32(body + 4 + 4 * k));
        }
        CALL3(SBC1_SET_MODEL_POS, ot, rd32(o + 18700), o + 392);
        CALL3(SBC1_DRAW_OBJECTS, ot, o, i);
        wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
    }
    CALL2(SBC1_DRAW_TRACK_SPRITES, ot, r);
    SP += 96;
    return fxv;
}

/* 0x80061694 : caméra du rider r à chaque image. La caméra (+1752) commence par une vue GsRVIEW2 en +12 (vp +12..+20,
 * vr +24..+32, rz +36, super +40) ; +0 s16 mode, +8 s16 étape de la transition vers le mode 1 (-1 : aucune).
 * Renvoie -1 (0 si le rider n'est pas encore en course) */
static u32 sbc1_update_camera(u32 r, u32 on) {
    u32 cam = rd32(r + 1752);
    s32 lean = rds16(r + 1858), lean0 = rds16(r + 1856);
    s32 cmode = rds16(cam);
    u32 ret = 0, roll = 0;
    SP -= 56;                                         /* même cadre que le jeu : les appelées lisent des mots de pile
                                                         jamais écrits (bourrage des SVECTOR) */
    if (rds16(rd32(r + 18712) + 100) >= 0) {
        CALL2(SBC1_CAMERA_IDLE, r, on);
        goto view;
    }
    s32 step = rds16(cam + 8);
    if (step >= 0) {                                  /* transition en 4 étapes */
        step++;
        if (step < 4) {
            s32 t = cmode == 0 ? step : 4 - step;
            wr16(cam + 132, (u16)(t * 100 / 4 + 250));
            wr32(cam + 20, (u32)(t << 7));
            wr32(cam + 32, 0);
            cmode = 1;
            wr16(cam + 134, rd16(cam + 132));
        } else {
            CALL2(SBC1_SET_CAMERA_MODE, r, (u32)cmode);
            step = -1;
        }
        wr16(cam + 8, (u16)step);
    }
    s32 zone = rds32(r + 1732);
    if (zone >= 44) zone -= 42;
    ret = (u32)-1;
    switch (cmode) {
    case 0:                                           /* derrière le rider, recul selon la vitesse */
    case 6: {                                         /* (6 : plus haut, la hauteur monte de 50) */
        s32 vx = rds32(r + 18656) >> 6, vz = rds32(r + 18664) >> 6;
        s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
        s32 d = (s32)((u32)speed * 36) / 10;
        CALL3(SBC1_CAMERA_FOLLOW, r, (u32)((s32)((u32)d * 17) / 11), on);
        wr32(cam + 400, 0);
        if (cmode == 6) wr32(cam + 80, rd32(cam + 80) + 50);
        break;
    }
    case 1: {                                         /* vue subjective : cap +3242 selon la zone */
        if (zone == 7) wr16(r + 3242, (u16)(rds16(r + 3148) ? rds16(r + 3242) - 170 : rds16(r + 3242) + 170));
        else if (zone == 8) {
            u16 a = rd16(r + 3240), b = rd16(r + 3242);
            wr16(r + 3242, (u16)((u32)a + b - (((s32)(s16)a + (s16)b) >> 2)));
        } else wr16(r + 3242, rd16(r + 3240));
        s32 v = (s32)((u32)rds16(r + 3242) << 20) >> 20;
        s16 keep = rds16(r + 3240);
        wr16(r + 3242, (u16)v);
        wr16(r + 3240, (u16)v);
        wr32(cam + 400, CALL3(SBC1_CAMERA_FIRST, r, rd32(cam + 400), on));
        wr16(r + 3240, (u16)keep);
        break;
    }
    case 2: {                                         /* vue fixe en hauteur : matrice des lumières tournée de 90° */
        u32 c = rd32(r + 1752);
        for (int i = 0; i < 8; i++) wr32(c + 56 + 4 * i, rd32(LIGHT_ANGLES + 4 * i));
        CALL3(ROT_MATRIX_X, 1024, c + 56, LIGHT_ANGLES);   /* A2 comme dans le jeu */
        wr32(c + 80, (u32)-1000);
        wr32(c + 124, 0);
        wr32(c + 52, 0);
        wr32(c + 420, (u32)(s32)rds16(r + 60));
        wr32(cam + 400, 0);
        break;
    }
    case 5:
        wr32(cam + 400, 0);
        break;
    default:
        break;
    }
    if (on != 0) roll = rd32(cam + 36);
    else if (rds16(cam) == 1) {                       /* roulis de la vue subjective */
        s32 v = rds16(r + 3148) ? rds32(r + 36) : -rds32(r + 36);
        s32 rz = (s32)((u32)v * 360);
        if (lean0 != 0) {
            s32 t = (rz < 0 ? rz + 4095 : rz) >> 12;
            rz = (s32)((u32)rz + (((u32)(lean - lean0) * (u32)(90 - t)) << 7));
        }
        roll = (u32)rz;
        wr32(cam + 36, roll);
    } else if (rds16(cam) == 5) roll = rd32(cam + 36);
    else wr32(cam + 36, 0);
view:
    wr32(rd32(cam + 40), 0);
    CALL1(GS_SET_REF_VIEW2, cam + 12);
    wr32(cam + 36, roll);
    SP += 56;
    return ret;
}

/* division par 3600 telle que le compilateur l'écrit (multiplication par l'inverse) */
static s32 div3600(s32 x) {
    u32 hi = (u32)(((s64)x * (s32)0x91A2B3C5u) >> 32);
    return ((s32)(hi + (u32)x) >> 11) - (x >> 31);
}

/* 0x80060CE0 : caméra qui suit le rider r (mode 0) : tangage d'après la pente de l'historique de positions de la
 * caméra (filtré par sbc1_camera_filter), cap vers le rider (au plus 91 par image), hauteur ; matrice de la vue tirée
 * de la matrice des lumières. on : garder les valeurs de l'image précédente */
static void sbc1_camera_follow(u32 r, u32 on) {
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
        pitch = (s32)CALL3(SBC1_CAMERA_FILTER, cam, (u32)p, (u32)(s32)(s16)pitch);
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

/* 0x80061B04 : pesanteur du rider (ajoutée à +18640..+18648) ; au sol, ramenée le long de la pente (sol sous le
 * point suivant) ; réduite à 3/10 à l'horizontale si +3156 > 0 */
static void sbc1_apply_gravity(u32 r) {
    s32 slow = rds32(r + 3156);
    s32 st = rds16(r + 150);
    u32 ground = rd32(r + 328);
    SP -= 240;
    u32 g = SP + 208;                                 /* vecteur de pesanteur (3 mots) */
    wr32(g, 0); wr32(g + 8, 0);
    if (st > 0 && st < 3) wr32(g + 4, rd32(SBC1_GRAVITY_C));
    else wr32(g + 4, rd32(rds32(r + 18660) > 0xA000 ? SBC1_GRAVITY_A : SBC1_GRAVITY_B));
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)div10000((s32)(rd32(g + 4 * i) << 4)));
    if (st == 0) {                                    /* au sol */
        u32 a = SP + 32, b = SP + 120;                /* copies du sol (88 octets) */
        u32 src = ground == 0 ? r + 128 : r + 304;
        for (int i = 0; i < 22; i++) wr32(a + 4 * i, rd32(src + 4 * i));
        for (int i = 0; i < 22; i++) wr32(b + 4 * i, rd32(a + 4 * i));
        for (int i = 0; i < 3; i++) wr32(b + 4 + 4 * i, rd32(b + 4 + 4 * i) + rd32(g + 4 * i));
        if ((s32)(rd32(SP + 108) - rd32(b + 8)) < 0) {
            CALL2(SBC1_GROUND_HIT, b, SP + 16);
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

/* 0x8005F3A4 : prépare le rider r à partir des données du joueur d (+0 s16 segment de départ) : caméra, modèle,
 * position de départ (start = -1 : au début du segment, vitesse dans l'axe), sol (place = -1 : remis à plat) */
static void sbc1_init_rider(u32 r, u32 d, s32 place, s32 start) {
    s32 seg = rds16(d);
    u32 cam = rd32(r + 1752);
    u32 objs = rd32(SBC1_COURSE_OBJS);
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
    wr16(r + 1838, (u16)CALL2(SBC1_SEG_INFO, r + 1756, 0));
    CALL1(SBC1_RIDER_START, r);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(SBC1_INIT_CAMERA, cam, 0, 0, 0);
    wr16(cam + 6, 0); wr16(cam + 8, (u16)-1); wr16(cam + 2, 0); wr16(cam + 4, 0);
    wr32(cam + 420, (u32)seg); wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    CALL3(SBC1_ATTACH_CAMERA, r + 484, d, r + 3160);
    wr32(r + 1732, 1);
    u32 p = SP + 24, v = SP + 40;                     /* point de départ, vitesse (4 mots, le dernier jamais écrit) */
    u32 spd = 0;
    if (start == -1) {
        s32 next = -1;
        for (int k = 0; k < 3; k++) { s32 id = rds16(segp + 12 + 2 * k); if (id > next) next = id; }
        wr32(SP + 16, (u32)(s32)rds16(SBC1_FX_PARAM));
        heading = (s16)CALL4(SBC1_SEG_START, rd8(d + 3), (u32)seg, (u32)(s32)(s16)next, p);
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
        CALL1(SBC1_USE_MODEL, rd32(r + 18700));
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
            CALL4(SBC1_RIDER_PLACE_AT, r, (u32)(s32)rds16(d), (u32)(s32)rds16(p), (u32)(s32)rds16(p + 4));
            for (int i = 0; i < 22; i++) wr32(r + 128 + 4 * i, rd32(r + 40 + 4 * i));
        } else {
            s16 n = (s16)rd16(rd32(r + 18712) + 88);
            CALL3(SBC1_RIDER_PLACE, r, (u32)course_track(), n % 2 == 0 ? 1 : (u32)-1);
        }
    }
    CALL2(SBC1_RIDER_HEADING, r, (u32)(s32)rds16(r + 3148));
    wr16(r + 474, (u16)heading);
    wr32(r + 18672, spd);
    for (int i = 0; i < 4; i++) wr32(r + 18656 + 4 * i, rd32(v + 4 * i));
    SP += 96;
}

/* 0x8005B280 : prépare la course : compteurs, tables d'ordre, vues, adversaires, joueur et rider, tables du genre de
 * course, voiles de fondu, menu de pause, échelle de la vue */
static void sbc1_init_race(s32 kind, u32 a1, u32 fx_d, u32 snow) {
    u32 arg4 = game_arg(4);
    SP -= 80;
    wr32(SBC1_RACE_FLAG54, 0);
    s32 me = rds16(rd32(SBC1_COURSE));
    CALL2(SBC1_COUNTER_FN, 0, 0);
    wr32(SBC1_RACE_FLAG58, (u32)-1);
    CALL1(SBC1_SET_SETTING, 2);
    wr32(SBC1_SCRATCH_IDX, 0);
    for (int i = 0; i < 1; i++) {
        CALL3(SBC1_OT_INIT, SBC1_GS_OT + 40 * i, rd32(SBC1_OT_TAGS + 8 * i), 11);
        CALL3(SBC1_OT_INIT, SBC1_GS_OT + 20 + 40 * i, rd32(SBC1_OT_TAGS + 4 + 8 * i), 11);
    }
    CALL1(SBC1_SET_VIEWS, 0);
    u32 course = rd32(SBC1_COURSE), opp = rd32(SBC1_OPPONENTS);
    for (int k = 0; k < 8; k++)
        wr16(opp + 168 * k + 12, k == me ? rd16(course + 2) : rd16(SBC1_OPP_DEFAULT + 2 * k));
    for (u32 i = 0; i < 1; i++) {                     /* joueurs */
        u32 sel = i == 0 ? 0 : i != 2;
        u32 c = rd32(SBC1_COURSE) + 10 * sel;
        s32 x = rds16(c), y = rds16(c + 2);
        if (i != 0) x = ~x;
        u32 pd = SBC1_PLAYER_DATA + 4744 * i;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, pd + 128); wr32(SP + 24, pd + 896); wr32(SP + 28, pd + 3456);
        CALL4(SBC1_INIT_RACERS, pd, i, (u32)x, (u32)y);
        if (i == 0) wr8(SBC1_PLAYER_DATA + 91, 128);
    }
    wr32(SBC1_RIDER_EXTRA0, rd32(SBC1_RIDER_EXTRA));
    for (u32 i = 0; i < 1; i++) {                     /* riders */
        wr32(SP + 16, 0); wr32(SP + 20, arg4);
        CALL4(SBC1_RIDER_SETUP, rd32(SBC1_RIDERS + 4 * i), rd32(SBC1_RIDER_EXTRA + 4 * i), a1, 6);
        CALL4(SBC1_INIT_RIDER, rd32(SBC1_RIDERS + 4 * i), SBC1_PLAYER_DATA + 4744 * i, 0, 0);
    }
    u32 kt = SBC1_KIND_TABLE + (u32)kind * 60;
    wr32(SBC1_KIND_ENTRY, kt);
    for (int k = 0; k < 10; k++) wr16(kt + 6 * k + 4, rds16(kt + 6 * k) >= 0 ? (u16)-1 : 0);
    wr32(SBC1_RACE_FLAG44, (u32)-1);
    static const u32 sb[2] = { 0x80091068u, 0x80091030u };   /* octet remis à 0 avec chaque voile */
    for (u32 n = 0; n < 2; n++) {                     /* deux voiles noirs semi-transparents plein écran */
        s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
        u32 t = SBC1_FADE_TILE + 16 * n;
        wr8(sb[n], 0);
        wr8(t + 3, 3); wr8(t + 4, 0); wr8(t + 5, 0); wr8(t + 6, 0); wr8(t + 7, 0x62);
        wr16(t + 8, (u16)(-w / 2)); wr16(t + 10, (u16)(-h / 2)); wr16(t + 12, (u16)w); wr16(t + 14, (u16)h);
        u32 tp = CALL4(GET_TPAGE, 0, n + 1, 0, 0);
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, SBC1_FADE_MODE + 12 * n, 0, 0, tp & 0xffff);
    }
    for (int i = 0; i < 6; i++) wr32(SBC1_PAUSE_MENU + 4 * i, 0);
    wr32(SBC1_PAUSE_MENU + 8, S_CONTINUE);
    wr32(SBC1_PAUSE_MENU + 20, S_EXIT);
    wr16(SBC1_SHOW_FX_D, (u16)fx_d);
    wr32(SBC1_SNOW_ON, snow);
    wr32(SBC1_PLACE_ARG, kind == 2 ? 6 : kind == 8 ? 10 : 12);
    u16 sc = (u16)(4096 >> (rd32(SBC1_OT_SHIFT) & 31));
    wr16(SBC1_VIEW_POINT, 4096); wr16(SBC1_VIEW_POINT + 2, 4096); wr16(SBC1_VIEW_POINT + 4, 4096);
    wr16(SBC1_VIEW_POINT + 8, sc); wr16(SBC1_VIEW_POINT + 10, sc); wr16(SBC1_VIEW_POINT + 12, sc);
    for (int i = 0; i < 5; i++) wr32(0x8008FD88u + 4 * i, 0);
    SP += 80;
    P->cpu.r[1] = 0x80090000u;                        /* at : laissé par les derniers accès du jeu (lui at, 0x8009) */
}

static void sbc1_begin_frame_(void) { FRAME(40, sbc1_begin_frame()); }
static void sbc1_counter_(void)           { V0 = sbc1_counter(A0, A1); }
static void sbc1_set_setting_(void)       { sbc1_set_setting((s32)A0); }
static void sbc1_reset_objects_(void)     { sbc1_reset_objects(A0); }
static void sbc1_draw_objects_(void)      { sbc1_draw_objects(A0, A1); }
static void sbc1_fx_valid_(void)          { V0 = (u32)sbc1_fx_valid((s32)A0, A1); }
static void sbc1_draw_fx_(void) { FRAME(40, sbc1_draw_fx(A0, A1, (s32)A2, (s32)A3)); }
static void sbc1_same_side_(void)         { V0 = (u32)sbc1_same_side(A0, A1, A2); }
static void sbc1_draw_track_sprites_(void){ sbc1_draw_track_sprites(A0, A1); }
static void sbc1_rider_slide_sound_(void)  { sbc1_rider_slide_sound(A0, A1); }
static void sbc1_rider_fx_(void) { FRAME(32, sbc1_rider_fx(A0, A1, A2, A3)); }
static void sbc1_draw_shadows_(void)      { sbc1_draw_shadows((s32)A0, A1); }
static void sbc1_attach_camera_(void)     { sbc1_attach_camera(A0, A1, A2); }
static void sbc1_init_camera_(void)       { sbc1_init_camera(A0, A1, A2, A3); }
static void sbc1_camera_push_(void)       { sbc1_camera_push(A0, A1); }
static void sbc1_alloc_race_(void)        { V0 = sbc1_alloc_race(); }
static void sbc1_set_views_(void)         { sbc1_set_views((s32)A0); }
static void sbc1_draw_scenery_(void)     { sbc1_draw_scenery(A0, A1, A2, A3); }
static void sbc1_rider_fx2_(void)         { sbc1_rider_fx2(A0, A1, A2, A3); }
static void sbc1_camera_filter_(void)     { V0 = (u32)sbc1_camera_filter(A0, (s32)A1, (s32)A2); }
static void sbc1_limit_speed_(void) { FRAME(56, sbc1_limit_speed(A0, (s32)A1, (s32)A2, (s32)A3)); }
static void sbc1_steer_velocity_(void) { FRAME(56, V0 = sbc1_steer_velocity(A0, (s32)A1, (s32)A2)); }
static void sbc1_slope_average_(void) { FRAME(48, V0 = sbc1_slope_average(A0)); }
static void sbc1_rider_nudge_(void)       { sbc1_rider_nudge(A0, (s32)A1); }
static void sbc1_update_ranking_(void)    { sbc1_update_ranking(); }
static void sbc1_update_opponents_(void)  { sbc1_update_opponents((s32)A0); }
static void sbc1_set_camera_mode_(void) { FRAME(24, sbc1_set_camera_mode(A0, A1)); }
static void sbc1_draw_player_view_(void)  { V0 = sbc1_draw_player_view(A0, A1, A2, A3); }
static void sbc1_update_camera_(void)     { V0 = sbc1_update_camera(A0, A1); }
static void sbc1_camera_follow_(void)     { sbc1_camera_follow(A0, A2); }   /* A1 (distance) n'est pas lu */
static void sbc1_apply_gravity_(void)     { sbc1_apply_gravity(A0); }
static void sbc1_init_rider_(void)        { sbc1_init_rider(A0, A1, (s32)A2, (s32)A3); }
static void sbc1_init_race_(void)         { sbc1_init_race((s32)A0, A1, A2, A3); }

const GameFn game_sbc1_a[] = {
    { 0x8005BABC, 38, 0xE9E00DE6, sbc1_begin_frame_,        "sbc1_begin_frame",        0,      160 },
    { 0x8005BB54, 22, 0x85BB9A06, sbc1_counter_,            "sbc1_counter",            OUT_V0, 10 },
    { 0x8005BBF4,  8, 0x7B604A6C, sbc1_set_setting_,        "sbc1_set_setting",        0,      8 },
    { 0x8005E93C, 16, 0x656E2B69, sbc1_reset_objects_,      "sbc1_reset_objects",      0,      154 },
    { 0x8005E448, 84, 0x7A51F0C8, sbc1_draw_objects_,       "sbc1_draw_objects",       0,      22973 },
    { 0x8005DB88, 41, 0x65BF80F7, sbc1_fx_valid_,           "sbc1_fx_valid",           OUT_V0, 16 },
    { 0x8005E598, 78, 0x0847B01B, sbc1_draw_fx_,            "sbc1_draw_fx",            0,      63 },
    { 0x8005E810, 75, 0x4445C1A9, sbc1_same_side_,          "sbc1_same_side",          OUT_V0, 65 },
    { 0x8005E6D0, 80, 0x972089AB, sbc1_draw_track_sprites_, "sbc1_draw_track_sprites", 0,      39 },
    { 0x8005E97C, 71, 0x1EA7F977, sbc1_rider_slide_sound_,   "sbc1_rider_slide_sound",   0,      1199 },
    { 0x8005EBEC, 33, 0x4B70979A, sbc1_rider_fx_,           "sbc1_rider_fx",           0,      73 },
    { 0x8005F270, 51, 0x1FE271A5, sbc1_draw_shadows_,       "sbc1_draw_shadows",       0,      173 },
    { 0x8005F7BC, 19, 0xF4C75D9B, sbc1_attach_camera_,      "sbc1_attach_camera",      0,      19 },
    { 0x80060054, 72, 0x4B38AEFE, sbc1_init_camera_,        "sbc1_init_camera",        0,      214 },
    { 0x80060478, 19, 0xAD2AC1CF, sbc1_camera_push_,        "sbc1_camera_push",        0,      19 },
    { 0x8005B7C0, 142, 0x607AE43C, sbc1_alloc_race_,       "sbc1_alloc_race",         OUT_V0, 63065 },
    { 0x8005BDC4, 125, 0x43A31E21, sbc1_set_views_,        "sbc1_set_views",          0,      31 },
    { 0x8005DC2C, 84, 0xE65ADF2C, sbc1_draw_scenery_,     "sbc1_draw_scenery",      0,      262187 },
    { 0x8005EA98, 85, 0x75EA58EF, sbc1_rider_fx2_,         "sbc1_rider_fx2",          0,      115 },
    { 0x800604C4, 124, 0x6CF60D01, sbc1_camera_filter_,    "sbc1_camera_filter",      OUT_V0, 108 },
    { 0x80061ECC, 156, 0x4288A64A, sbc1_limit_speed_,      "sbc1_limit_speed",        0,      85 },
    { 0x8006213C, 109, 0x9EAF7610, sbc1_steer_velocity_,   "sbc1_steer_velocity",     OUT_V0, 191 },
    { 0x800622F0, 90, 0x9F20FA75, sbc1_slope_average_,     "sbc1_slope_average",      OUT_V0, 729 },
    { 0x800624BC, 105, 0x720BCE43, sbc1_rider_nudge_,      "sbc1_rider_nudge",        0,      201 },
    { 0x8005EC70, 171, 0xD8B04357, sbc1_update_ranking_,   "sbc1_update_ranking",     0,      107 },
    { 0x8005F90C, 170, 0x85EF0AC5, sbc1_update_opponents_, "sbc1_update_opponents",   0,      11904 },
    { 0x800601E0, 166, 0x10E261FF, sbc1_set_camera_mode_,  "sbc1_set_camera_mode",    0,      41 },
    { 0x8005D6A4, 265, 0xC30F66E0, sbc1_draw_player_view_, "sbc1_draw_player_view",  OUT_V0, 299715 },
    { 0x80061694, 284, 0x9308A1B7, sbc1_update_camera_,   "sbc1_update_camera",      OUT_V0, 1668 },
    { 0x80060CE0, 206, 0x9E8406A7, sbc1_camera_follow_,    "sbc1_camera_follow",      0,      519 },
    { 0x80061B04, 242, 0x17AF727B, sbc1_apply_gravity_,    "sbc1_apply_gravity",      0,      509 },
    { 0x8005F3A4, 262, 0x44C23761, sbc1_init_rider_,       "sbc1_init_rider",         0,      1768 },
    { 0x8005B280, 336, 0xE27204AC, sbc1_init_race_,        "sbc1_init_race",          1u << 1, 47316 },
    { 0 } };
