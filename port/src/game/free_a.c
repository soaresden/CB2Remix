/* Overlay de la descente libre (FREE.BIN, chargé à 0x8005AEA8 comme SBC1) : image du joueur, objets, effets des
 * riders, classement, temps au tour, caméra, préparation de la course.
 *
 * Beaucoup de fonctions sont celles de SBC1 (sbc1_a.c, sbc1_b.c) avec d'autres adresses : deux riders au lieu d'un, et
 * un rider plus grand (18724 octets) : 8 octets de plus quelque part entre +1852 et +3148, donc +3148 de SBC1 devient
 * +3156 ici, +18686 -> +18694, +18700 -> +18708, +18708 -> +18716, +18712 -> +18720, +18656 (vitesse) -> +18664. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define MALLOC              0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */
#define MEMSET              0x80044D20u
#define SQUARE_ROOT0        0x8001FCACu   /* SquareRoot0(x) : racine carrée entière (par le GTE) */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_GET_LWS          0x8003053Cu   /* GsGetLws(coord, lw, ls) */
#define GS_SORT_OBJECT4     0x80031414u   /* GsSortObject4(objet, ot, décalage) */
#define GS_SET_VIEW         0x8003085Cu   /* pose la vue de la caméra (libgs) */
#define GS_SET_REF_VIEW2    0x80030984u   /* GsSetRefView2(v) */

/* ---- fonctions de l'overlay FREE (pas encore lisibles, ou dans d'autres fichiers) ---- */
#define FREE_DRAW_SCENERY      0x8005DF58u   /* sbc1_draw_scenery */
#define FREE_FX_VALID          0x8005DEB4u   /* sbc1_fx_valid */
#define FREE_RESET_OBJECTS     0x8005ED54u   /* sbc1_reset_objects */
#define FREE_DRAW_TRACK_SPRITES 0x8005EAE8u  /* sbc1_draw_track_sprites */
#define FREE_CAMERA_NEXT       0x8006051Cu   /* passe au mode de caméra suivant */
#define FREE_SET_CAMERA_MODE   0x80060588u   /* sbc1_set_camera_mode */
#define FREE_CAMERA_FIRST      0x80060A5Cu   /* caméra subjective (rider, valeur gardée +400, actif) */
#define FREE_CAMERA_FOLLOW     0x80061088u   /* caméra qui suit le rider (rider, distance, actif) */
#define FREE_CAMERA_IDLE       0x80061868u   /* caméra quand le rider n'est pas en course */
#define FREE_DRAW_SKY          0x80079A0Cu   /* fond (ot, mot du scratchpad, hauteur ou -1) */
#define FREE_DRAW_SNOW         0x8007A6E4u   /* particules (ot, vitesse x, y, z ; 3 arguments sur la pile) */
#define FREE_SET_MODEL_POS     0x8007B0A8u   /* place le modèle du rider (ot, modèle, repère) */
#define FREE_TRACK_DIST        0x8007E618u   /* distance parcourue sur la piste (piste, segment) */
#define FREE_CAMERA_ORBIT      0x80081D44u   /* caméra du mode 5 (rider) ; renvoie le résultat de la caméra */
#define FREE_RIDER_MATRIX      0x80094AFCu   /* matrice du rider tirée de ses angles (+472) */
#define FREE_DRAW_RIDER_PARTS  0x8006BD10u   /* trie les morceaux du rider (ot, rider, décalage) */
#define FREE_COUNTER_FN     0x8005BD64u   /* sbc1_counter */
#define FREE_SET_SETTING    0x8005BE04u   /* sbc1_set_setting */
#define FREE_SET_VIEWS      0x8005BFD4u   /* sbc1_set_views */
#define FREE_INIT_RIDER     0x8005F9C8u   /* sbc1_init_rider */
#define FREE_OT_INIT        0x80063EA8u   /* prépare un GsOT (ot, tableau, précision 11 = 2048 entrées) */
#define FREE_INIT_RACERS    0x800643B8u   /* free_initRacers (nom du Remix) */
#define FREE_RIDER_SETUP    0x80064930u   /* sbc1_rider_setup */
#define FREE_INIT_OBJECTS   0x800650E8u   /* sbc1_initTrackObjects */
#define FREE_SET_SKY        0x800797E0u   /* couleur (r, v, b) et deux paramètres de la piste */
#define FREE_LOAD_MODEL     0x8007AB64u   /* charge un modèle (8, nom) ; renvoie son descripteur */
#define FREE_USE_MODEL      0x8007B628u
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) probable */
#define SET_DRAW_MODE       0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) probable */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define LOAD_FILE           0x8001EA38u   /* charge un fichier (nom, &adresse, 0) dans un bloc du tas */
#define UPLOAD_TIM          0x8001EE44u   /* envoie une image d'un paquet en VRAM (image, x et y de la palette, x, y) */
#define UPLOAD_IMAGE        0x8001F0B4u   /* même chose pour une image seule */
#define DRAW_SYNC           0x800298B8u
#define LOAD_IMAGE          0x80029B7Cu
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define SNDQ_CLEAR          0x80016730u   /* vide la file des sons */
#define CMDQ_CLEAR          0x80016890u   /* vide la file des commandes de son */
#define FREE_INIT_RACE      0x8005B318u
#define FREE_ALLOC_TRACK    0x80063A9Cu
#define FREE_RESET_RECORD   0x80063C18u   /* sbc1_resetRecord */
#define FREE_SETUP_LIGHTS   0x80063C60u   /* sbc1_setupLights */
#define FREE_MIRROR_TEXTURES 0x8006679Cu  /* sbc1_mirrorTextures (deux drapeaux de miroir) */
#define FREE_SET_TWO_PLAYERS 0x80066DA4u
#define FREE_SET_OPTION1    0x8006B964u
#define FREE_TRACK_SEGS     0x800717CCu   /* segments de la piste (deux tables du paquet) */
#define FREE_RESET_SHADOWS  0x80071818u
#define FREE_INIT_DISPLAY   0x80074DB0u
#define FREE_INIT_TRACK_FX  0x80075898u
#define FREE_SET_RIDER_NAME 0x80075940u   /* nom et réglages d'un rider (rider, joueur, nom) */
#define FREE_INIT_PANEL     0x800765D4u
#define FREE_INIT_GHOST     0x80080518u
#define FREE_INIT_SOUNDS    0x80081398u
#define FREE_INIT_EXTRA     0x80081510u   /* objet particulier des pistes 3 et 4 */
#define FREE_SET_GHOST      0x80081CD0u
#define FREE_RELOCATE       0x8008F878u   /* rend absolus les pointeurs d'un paquet chargé */
#define FREE_SET_LIGHTS     0x800954C8u
#define FREE_PREP_OBJECT    0x80095F98u   /* prépare un objet d'une liste */
/* effets des riders (traînées, neige soulevée, éclats…) : rôle exact à préciser */
#define FREE_FX_BBD4        0x8006BBD4u
#define FREE_FX_BC28        0x8006BC28u   /* effet supplémentaire des sous-modes 6 et 7 */
#define FREE_FX_BCA8        0x8006BCA8u   /* sbc1 : SBC1_RIDER_FX_C */
#define FREE_FX_BF80        0x8006BF80u
#define FREE_FX_C364        0x8006C364u
#define FREE_FX_C5BC        0x8006C5BCu   /* sbc1 : SBC1_RIDER_FX_D */
#define FREE_FX_CBB4        0x8006CBB4u
#define FREE_FX_CBF0        0x8006CBF0u
#define FREE_FX_CC48        0x8006CC48u
#define FREE_FX_CC98        0x8006CC98u
#define FREE_FX_CCD4        0x8006CCD4u
#define FREE_FX_CF34        0x8006CF34u   /* sbc1 : SBC1_RIDER_FX_E */
#define FREE_FX_D274        0x8006D274u
#define FREE_FX_D304        0x8006D304u

/* fonctions de ce fichier, appelées par leur adresse */
#define FREE_DRAW_PLAYER_VIEW  0x8005D9C8u
#define FREE_DRAW_OBJECTS      0x8005E774u
#define FREE_RIDER_FX2         0x8005EEB0u
#define FREE_UPDATE_CAMERA     0x80061A90u

/* ---- variables de l'overlay FREE ---- */
#define FREE_OT_SHIFT       0x8009818Cu   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define FREE_SCRATCH_IDX    0x80098190u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define FREE_CAM_BUTTONS    0x8009E1FCu   /* u16 : boutons qui changent la caméra */
#define FREE_VIEW_POINT     0x8009E218u   /* vue de la caméra passée à GS_SET_VIEW */
#define FREE_RIDER_SCALE    0x8009E228u   /* u32[2] : échelle du modèle de chaque rider (4096 = 1) */
#define FREE_RACE_STATE     0x8009E234u   /* s32 : état de la course (5 : course finie) */
#define FREE_MODE           0x8009E230u   /* s32 : sous-mode (6 ou 7 : effet supplémentaire) */
#define FREE_SHOW_FX_D      0x800A2CB8u   /* s16 : effet D affiché */
#define FREE_SNOW_ON        0x800A2D00u   /* u32 : particules affichées */
#define FREE_LAP_TIMES_P1   0x800A2D04u   /* u32[] : temps aux tours du rider classé premier */
#define FREE_TRACK_PARTS    0x800A2D2Cu   /* u32 : description des morceaux de la piste (+8 : nombre) */
#define FREE_TRACK_HDR      0x800A2D30u   /* u32 : en-tête de la piste (+4 u16 : nombre de points) */
#define FREE_MODEL_A        0x800A2D38u   /* u32 : paquet du modèle du rider (0xABE0 octets) chargé */
#define FREE_MODEL_B        0x800A2D40u   /* u32 : second paquet */
#define FREE_MODEL_COPY_A  0x800A2D44u   /* u32 : copie de travail de FREE_MODEL_A */
#define FREE_MODEL_COPY_B  0x800A2D48u   /* u32 : copie de travail de FREE_MODEL_B */
#define FREE_LAP_REF        0x800A3D70u   /* u32 : table des temps de référence par tour */
#define FREE_COURSE_OBJS    0x800A3D78u   /* u32 : table des objets par décor (56 octets) */
#define FREE_LAP_SPLIT      0x800A3D90u   /* u32 : table des temps intermédiaires par tour */
#define FREE_PARTS_BUF      0x800A3D94u   /* u32 : tampon des morceaux de la piste (16 octets chacun) */
#define FREE_RIDERS         0x800A3DA0u   /* u32[2] : riders (pointeurs) */
#define FREE_CUR_OT         0x800A3F9Cu   /* u32 : GsOT de l'image en cours */
#define FREE_POINTS_BUF     0x800A3FA8u   /* u32 : tampon des points de la piste (80 octets chacun) */
#define FREE_COURSE         0x800A3FECu   /* u32 : description de la course (+20 s16 piste, +24 s32 genre) */

#define FREE_KIND_TABLE     0x80098194u   /* 60 octets par genre de course : 10 x { s16, s16, s16 drapeau } */
#define FREE_TRACK_COLOR    0x80098598u   /* 8 octets par piste : r, v, b… (couleur du ciel) */
#define FREE_TRACK_SKY_PARAM 0x80098614u  /* 2 x s16 par piste */
#define FREE_RACE_FLAG      0x8009E238u
#define FREE_RIDER_EXTRA    0x8009E240u   /* u32[2] : bloc de 440 octets par rider */
#define FREE_RIDER_EXTRA0   0x8009E248u   /* copie de FREE_RIDER_EXTRA[0] */
#define FREE_PLAYER_DATA    0x8009E24Cu   /* 4 x 4744 octets : données des joueurs (+3 u8 personnage…) */
#define FREE_GS_OT          0x800A2C6Cu   /* 2 x GsOT (20 octets) */
#define FREE_OT_TAGS        0x800A2C94u   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define FREE_PLACED         0x800A2CB4u   /* u32 : 20 numéros d'objets affichés */
#define FREE_KIND_ENTRY     0x800A2CBCu   /* u32 : entrée de FREE_KIND_TABLE de la course */
#define FREE_RACE_FLAG44    0x800A2CC0u
#define FREE_TRACK_COPY16   0x800A2CC4u   /* s16 : piste (copie, sert à la couleur du fond) */
#define FREE_FADE_TILE      0x800A2CC8u   /* 2 x TILE (16 octets) semi-transparents plein écran */
#define FREE_FADE_MODE      0x800A2CE8u   /* 2 x DR_MODE (12 octets) */
#define FREE_PLACE_ARG      0x800A3FF4u   /* u32 : argument de l'affichage du décor */
#define FREE_PAUSE_MENU     0x800A4170u   /* 6 mots : textes du menu de pause */
#define S_CONTINUE          0x80096540u   /* textes du menu de pause : « Continue » */
#define S_EXIT              0x8009654Cu   /* « Exit » */
#define S_RESTART           0x80096554u   /* « Restart » */
#define S_SELECT            0x8009655Cu   /* « Select » */
#define S_PPT               0x80096564u   /* nom de modèle de 3 lettres (piste 6) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define RIDER_FLIPPED       0x80010CE4u   /* s16 par personnage (exe) : texture à retourner en miroir */
#define FREE_EXTRA_DONE     0x8009874Cu   /* s32 : objet particulier déjà préparé */
#define FREE_MIRROR         0x800987B8u   /* s32 : -1 si la piste est en miroir */
#define FREE_OBJ_LISTS      0x800A2D20u   /* u32 : listes d'objets (+3 u8 : nombre) */
#define FREE_OBJ_LISTS_B    0x800A2D24u   /* u32 : seconde liste d'objets */
#define FREE_TRACK_PACK     0x800A2D28u   /* u32 : paquet de la piste (+4, +8, +12, +16, +20, +24, +108) */
#define FREE_TRACK_EXTRA    0x800A2D34u
#define FREE_OBJ_LISTS_A    0x800A2D3Cu
#define FREE_TRACK_MODEL    0x800A2D4Cu   /* u32 : modèle du décor (TMD) */
#define FREE_TRACK_DOBJ     0x800A2D50u   /* GsDOBJ2 du décor */
#define FREE_EXTRA_MODEL    0x800A2DB0u   /* u32 : modèle particulier des pistes 3 et 4 */
#define FREE_RECORD_FILE    0x800A2DB4u   /* u32 : nom du fichier d'un enregistrement */
#define FREE_LIGHTS         0x800A3F68u   /* 3 x 16 octets : lumières */
#define FREE_FLAG_3DA8      0x800A3DA8u   /* s16 */
#define FREE_EXTRA_MODEL2   0x800A3FBCu   /* u32 : modèle particulier des pistes 9 et 13 */
#define FREE_NAME_P2        0x800A3FDCu   /* u32 : nom du second rider */
#define FREE_RACE_OPTIONS   0x800A3FE0u   /* u32 : options de la course (+0, +2 : s16) */
#define FREE_SKY_MODEL      0x800A4144u
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */
#define NRIDERS 2

static s32 course_track(void) { return rds16(rd32(FREE_COURSE) + 20); }

/* 0x8005F1AC : effets d'un rider r (a2 != a3 : actif) ; mode 3 : effet des sous-modes 6..7 au lieu de l'effet
 * +2056 (numéro, négatif : aucun) */
static void free_rider_fx(u32 ot, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    SP -= 48;
    CALL3(FREE_FX_CBB4, ot, r + 1992, on);
    wr32(SP + 16, 0);
    CALL4(FREE_FX_CC48, ot, 1, r + 2016, on);
    CALL3(FREE_FX_CC98, ot, r + 2028, on);
    if (a3 != 3) {
        s32 fx = rds32(r + 2056);
        if (fx >= 0) CALL4(FREE_FX_BBD4, ot, (u32)fx, 0, 0);
    } else {
        s32 m = rds32(FREE_MODE);
        if (m < 8 && m >= 6) CALL2(FREE_FX_BC28, ot, on);
    }
    SP += 48;
}

/* 0x8005FE2C : passage de la ligne au temps t : pour chaque rider, range t comme temps du tour en cours (+3254 tour,
 * +3256 dernier tour noté, temps en +3600) ; au changement de tour, écart au temps intermédiaire ; renvoie total
 * augmenté du temps de référence du tour du premier rider (course finie au 4e tour) */
static u32 free_lap_times(u32 total, u32 t) {
    for (int i = 0; i < NRIDERS; i++) {
        u32 r = rd32(FREE_RIDERS + 4 * i);
        s32 lap = rds16(r + 3254), last = rds16(r + 3256);
        if (lap < 4) {
            wr32(r + 3600 + 4 * (u32)last, t);
            if (rds16(r + 18716) == 1) wr32(FREE_LAP_TIMES_P1 + 4 * (u32)last, t);
        }
        if (lap >= 2 && last < lap) {
            if (lap < 4) {
                wr32(r + 2016, 0); wr32(r + 2020, 0);
                wr32(r + 2024, t - rd32(r + 3592 + 4 * (u32)lap) - rd32(rd32(FREE_LAP_SPLIT) + 4 * (u32)lap - 8));
            }
            if (i != 0) continue;
            if (lap < 4) {
                wr32(r + 3600 + 4 * (u32)lap, t);
                total += rd32(rd32(FREE_LAP_REF) + 4 * (u32)lap - 4);
            } else wr32(FREE_RACE_STATE, 5);
        } else if (rd32(r + 2020) == 0) wr32(r + 2020, (u32)-1);
    }
    return total;
}

/* 0x80063A9C : réserve les tampons de la piste (morceaux, points) et les deux copies de travail de 0xABE0 octets,
 * remplies depuis les données chargées ; renvoie -1, ou 0 si la mémoire manque */
static u32 free_alloc_track(void) {
    SP -= 24;
    u32 ret = 0;
    u32 p = CALL1(MALLOC, rd32(rd32(FREE_TRACK_PARTS) + 8) << 4);
    wr32(FREE_PARTS_BUF, p);
    u32 n = rd16(rd32(FREE_TRACK_HDR) + 4);
    if (p != 0) {
        p = CALL1(MALLOC, n * 80);
        wr32(FREE_POINTS_BUF, p);
        if (p != 0) {
            wr32(FREE_MODEL_COPY_A, CALL1(MALLOC, 0xABE0));
            wr32(FREE_MODEL_COPY_B, CALL1(MALLOC, 0xABE0));
            u32 s = rd32(FREE_MODEL_A), d = rd32(FREE_MODEL_COPY_A);
            for (u32 k = 0; k < 0xABE0; k += 4) wr32(d + k, rd32(s + k));
            s = rd32(FREE_MODEL_B); d = rd32(FREE_MODEL_COPY_B);
            for (u32 k = 0; k < 0xABE0; k += 4) wr32(d + k, rd32(s + k));
            ret = (u32)-1;
        }
    }
    SP += 24;
    return ret;
}

/* 0x8005E774 : affiche les objets d'un décor (dans l'ordre ou à l'envers selon +3156), puis les morceaux du rider,
 * à l'échelle du rider idx (la matrice du repère +392 est agrandie le temps de l'affichage) */
static void free_draw_objects(u32 ot, u32 o, u32 idx) {
    s32 n = rds32(o + 488);
    u32 objs = rd32(o + 484);
    s16 forward = rds16(o + 3156);
    SP -= 192;
    u32 save = SP + 80;                               /* matrice du repère gardée (8 mots) */
    for (int i = 0; i < 8; i++) wr32(save + 4 * i, rd32(o + 396 + 4 * i));
    s32 shift = rds32(FREE_OT_SHIFT) + 3;
    u32 scale = SP + 128, vec = SP + 112;             /* VECTOR d'échelle (et sa copie passée) */
    CALL3(MEMSET, scale, 0, 16);
    u32 k = rd32(FREE_RIDER_SCALE + 4 * idx);
    wr32(scale, k); wr32(scale + 4, k); wr32(scale + 8, k);
    for (int i = 0; i < 4; i++) wr32(vec + 4 * i, rd32(scale + 4 * i));
    CALL2(SCALE_MATRIX, o + 396, vec);
    CALL1(FREE_RESET_OBJECTS, o);
    u32 ls = SP + 16, lw = SP + 48;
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
    CALL3(FREE_DRAW_RIDER_PARTS, ot, o, (u32)shift);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - 16);
    for (int i = 0; i < 8; i++) wr32(o + 396 + 4 * i, rd32(save + 4 * i));
    SP += 192;
}

/* 0x8005EEB0 : effets du rider r (traînées, neige…) ; a2 != a3 : actif ; a3 = 3 : seulement les premiers ; a3 = 4 :
 * sans l'effet +2072 */
static void free_rider_fx2(u32 ot, u32 r, u32 a2, u32 a3) {
    u32 fx = r + 1992;                                /* blocs d'effets du rider */
    s32 n = rds16(r + 2186) - 1;
    u32 on = a2 != a3 ? (u32)-1 : 0;
    if (n < 0) n = 0;
    s32 cmode = rds16(rd32(r + 1752));
    u16 col = rd16(r + 1900);
    SP -= 88;
    if (cmode == 1 || rds32(rd32(FREE_COURSE) + 24) == 6) {
        wr32(SP + 16, 0);
        wr16(r + 1978, (u16)CALL4(FREE_FX_BCA8, ot, (u32)(s32)rds16(r + 1984), (u32)(s32)rds16(r + 1978), 0));
    } else wr16(r + 1978, 200);
    wr32(SP + 16, rd32(fx + 32));
    CALL4(FREE_FX_CC48, ot, 2, fx + 28, on);
    wr32(SP + 16, (u32)(s32)rds16(r + 18716));
    CALL4(FREE_FX_CBF0, ot, rd32(fx + 8), fx + 4, on);
    CALL4(FREE_FX_D274, ot, fx + 60, on, (u32)(s32)rds16(r + 3286));
    CALL3(FREE_FX_CCD4, ot, fx + 12, on);
    if (rds16(FREE_SHOW_FX_D) != 0) {
        wr32(SP + 16, 100);
        CALL4(FREE_FX_C5BC, ot, rd32(r + 2128) + 52 * (u32)n, fx + 76, on);
    }
    if (a3 != 3) {
        s32 v = rds32(r + 1872);
        if (v != 0) {
            s32 amp = (s32)((u32)v * 180);
            if (amp < 0) amp = -amp;
            wr32(SP + 16, rd32(fx + 72));
            CALL4(FREE_FX_D304, ot, fx + 68, on, (u32)amp);
        }
        if (a3 != 4) {
            u32 flag = 0;
            if (cmode != 3 && cmode != 5 && a2 != 5 && rds16(r + 60) >= 5) {
                int behind = rds32(r + 18680) < rds32(r + 1796);
                if (behind || rd32(fx + 84) != 0) {
                    flag = (u32)-1;
                    if (!behind && on == 0) wr32(fx + 84, rd32(fx + 84) - 1);   /* compte à rebours */
                }
            }
            wr32(SP + 16, rd32(fx + 92)); wr32(SP + 20, rd32(fx + 88)); wr32(SP + 24, flag); wr32(SP + 28, 3);
            wr32(fx + 88, CALL4(FREE_FX_BF80, ot, fx + 80, on, r));
        }
        wr32(SP + 16, (u32)(s32)rds16(r + 2186)); wr32(SP + 20, 0); wr32(SP + 24, 0); wr32(SP + 28, 0);
        wr32(SP + 32, col);
        CALL4(FREE_FX_CF34, ot, r + 3600, (u32)(s32)rds16(r + 3254), rd32(r + 2128));
        wr32(SP + 16, on); wr32(SP + 20, 0);
        CALL4(FREE_FX_C364, ot, rd32(r + 2128) + 52 * (u32)n, fx + 16, rd32(fx + 20));
    }
    SP += 88;
}

/* 0x8005F288 : classement des deux riders (+18716) : par distance parcourue sur la piste, et à segment égal par
 * l'angle de l'un vers l'autre comparé au sens du segment. Tableaux sur la pile : segments, places, distances. */
static void free_update_ranking(void) {
    s32 track = course_track();
    SP -= 104;
    u32 segs = SP + 16, place = segs + 4 * NRIDERS, dist = segs + 8 * NRIDERS;
    for (int i = 0; i < NRIDERS; i++) {
        u32 r = rd32(FREE_RIDERS + 4 * i);
        wr32(place + 4 * i, (u32)(i + 1));
        wr32(segs + 4 * i, (u32)(s32)rds16(r + 148));
        wr32(dist + 4 * i, CALL2(FREE_TRACK_DIST, (u32)track, (u32)(s32)rds16(rd32(FREE_RIDERS + 4 * i) + 148)));
    }
    for (int i = 0; i < NRIDERS; i++)
        for (int j = 0; j < NRIDERS; j++) {
            if (i == j) continue;
            u32 pi = place + 4 * i, pj = place + 4 * j;
            s32 a = rds32(pi), b = rds32(pj);
            if (rds32(dist + 4 * i) < rds32(dist + 4 * j)) {
                if (a < b) { wr32(pi, (u32)b); wr32(pj, (u32)a); }
                continue;
            }
            s32 seg = rds32(segs + 4 * i);
            if (seg != rds32(segs + 4 * j)) continue;
            u32 cur = rd32(FREE_COURSE_OBJS) + (u32)seg * 56;
            s32 next = seg;
            for (int k = 0; k < 3; k++) { s32 v = rds16(cur + 12 + 2 * k); if (next < v) next = v; }
            u32 ri = rd32(FREE_RIDERS + 4 * i), rj = rd32(FREE_RIDERS + 4 * j);
            u32 to = CALL2(RATAN2, rd32(rj + 132) - rd32(ri + 132), rd32(rj + 140) - rd32(ri + 140));
            u32 nxt = rd32(FREE_COURSE_OBJS) + (u32)next * 56;
            u32 dir = CALL2(RATAN2, rd32(nxt) - rd32(cur), rd32(nxt + 8) - rd32(cur + 8));
            s32 d = (s32)((to - dir) << 20) >> 20;
            a = rds32(pi); b = rds32(pj);
            if ((u32)(d + 1024) < 2049 ? a < b : b < a) { wr32(pi, (u32)b); wr32(pj, (u32)a); }
        }
    for (int i = 0; i < NRIDERS; i++) wr16(rd32(FREE_RIDERS + 4 * i) + 18716, (u16)rd32(place + 4 * i));
    SP += 104;
}

/* recul de la caméra qui suit, selon la vitesse horizontale du rider ((vitesse * 36 / 10) * 17 / 11) */
static u32 follow_distance(u32 r) {
    s32 vx = rds32(r + 18664) >> 6, vz = rds32(r + 18672) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT0, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
    s32 d = (s32)((u32)speed * 36) / 10;
    return (u32)((s32)((u32)d * 17) / 11);
}

/* 0x80061A90 : caméra du rider r à chaque image (comme sbc1_update_camera ; mode 5 : caméra tournante, dont le
 * résultat est rendu). Renvoie -1 (0 si le rider n'est pas encore en course) */
static u32 free_update_camera(u32 r, u32 on) {
    u32 cam = rd32(r + 1752);
    s32 lean = rds16(r + 1858), lean0 = rds16(r + 1856);
    s32 cmode = rds16(cam);
    u32 ret = 0, roll = 0;
    SP -= 56;
    if (rds16(rd32(r + 18720) + 100) >= 0) {
        CALL2(FREE_CAMERA_IDLE, r, on);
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
            CALL2(FREE_SET_CAMERA_MODE, r, (u32)cmode);
            step = -1;
        }
        wr16(cam + 8, (u16)step);
    }
    s32 zone = rds32(r + 1732);
    if (zone >= 44) zone -= 42;
    ret = (u32)-1;
    switch (cmode) {
    case 0:                                           /* derrière le rider, recul selon la vitesse */
        CALL3(FREE_CAMERA_FOLLOW, r, follow_distance(r), on);
        wr32(cam + 400, 0);
        break;
    case 6:                                           /* idem, plus haut */
        CALL3(FREE_CAMERA_FOLLOW, r, follow_distance(r), on);
        wr32(cam + 400, 0);
        wr32(cam + 80, rd32(cam + 80) + 50);
        break;
    case 1: {                                         /* vue subjective : cap +3250 selon la zone */
        if (zone == 7) wr16(r + 3250, (u16)(rds16(r + 3156) ? rds16(r + 3250) - 170 : rds16(r + 3250) + 170));
        else if (zone == 8) {
            u16 a = rd16(r + 3248), b = rd16(r + 3250);
            wr16(r + 3250, (u16)((u32)a + b - (((s32)(s16)a + (s16)b) >> 2)));
        } else wr16(r + 3250, rd16(r + 3248));
        s16 keep = rds16(r + 3248);
        s32 v = (s32)((u32)rds16(r + 3250) << 20) >> 20;
        u16 ax = rd16(r + 472), az = rd16(r + 476);   /* matrice du rider calculée sans tangage ni roulis */
        wr16(r + 472, 0); wr16(r + 476, 0);
        wr16(r + 3250, (u16)v);
        wr16(r + 3248, (u16)v);
        CALL1(FREE_RIDER_MATRIX, r + 472);
        wr16(r + 472, ax); wr16(r + 476, az);
        wr32(cam + 400, CALL3(FREE_CAMERA_FIRST, r, rd32(cam + 400), on));
        wr16(r + 3248, (u16)keep);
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
    case 5:                                           /* caméra tournante */
        ret = CALL1(FREE_CAMERA_ORBIT, r);
        wr32(cam + 400, 0);
        break;
    default:
        break;
    }
    if (on != 0) roll = rd32(cam + 36);
    else if (rds16(cam) == 1) {                       /* roulis de la vue subjective */
        s32 v = rds16(r + 3156) ? rds32(r + 36) : -rds32(r + 36);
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

/* 0x8005D9C8 : image du joueur idx (comme sbc1_draw_player_view, deux riders : le modèle n'est placé que pour le
 * premier) ; renvoie FREE_FX_VALID de la position du rider (-1 : fond dessiné) */
static u32 free_draw_player_view(u32 ot, u32 idx, u32 a2, u32 a3) {
    u32 others = game_arg(4);
    SP -= 96;
    u32 r = rd32(FREE_RIDERS + 4 * idx);
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 cam = rd32(r + 1752);
    s32 cmode = rds16(cam);
    s32 braking = rds32(r + 1848);
    u32 body = r + 40;
    CALL4(FREE_RIDER_FX2, ot, r, a2, a3);
    if (a2 == a3 && a2 != 3) {
        int change = 0;                               /* demande de changement de caméra */
        if (rds16(r + 18694) != 0) {
            if (rds16(r + 18696) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else if (((rd32(r + 128) ^ rd32(r + 216)) & rd32(r + 128) & rd16(FREE_CAM_BUTTONS)) != 0) {
            if (a2 == 0 && (u32)(cmode - 3) >= 2) change = braking == 0;     /* bouton appuyé */
        } else if (a2 == 5) {
            change = cmode == 1;
        } else if (rds16(r + 18696) != 0) {
            change = rds16(cam + 4) != cmode && braking == 0;
        } else if (braking != 0) {
            if (rd32(r + 1852) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else {
            change = rd32(r + 1852) != 0 && rds16(cam + 4) != cmode;
        }
        if (change && rds16(rd32(r + 18720) + 100) < 0) {
            CALL1(FREE_CAMERA_NEXT, r);
            cmode = rds16(cam);
            CALL2(FREE_SET_CAMERA_MODE, r, (u32)cmode);
        }
    }
    CALL2(FREE_UPDATE_CAMERA, r, on);
    wr32(SP + 16, rd32(cam + 420));
    CALL4(FREE_DRAW_SCENERY, ot, cam, body + 4, 1);
    CALL1(GS_SET_VIEW, FREE_VIEW_POINT);
    u32 fxv = CALL2(FREE_FX_VALID, (u32)course_track(), (u32)(s32)rds16(body + 20));
    u32 scratch = 0x1F800000u + rd32(FREE_SCRATCH_IDX) * 4;
    if (fxv == (u32)-1) CALL3(FREE_DRAW_SKY, ot, scratch, a3 == 3 ? 150 : (u32)-1);
    if (rd32(FREE_SNOW_ON) != 0) {
        wr32(SP + 16, 1);
        wr32(SP + 20, 0x1F800000u + rd32(FREE_SCRATCH_IDX) * 4);
        if (cmode == 3 || cmode == 5) {
            wr32(SP + 24, 0);
            CALL4(FREE_DRAW_SNOW, ot, 0, 0, 0);
        } else {
            wr32(SP + 24, a2 != a3);
            CALL4(FREE_DRAW_SNOW, ot, rd32(body + 92) - rd32(body + 180), rd32(body + 96) - rd32(body + 184),
                  rd32(body + 100) - rd32(body + 188));
        }
    }
    for (u32 i = 0; i < NRIDERS; i++) {
        u32 o = rd32(FREE_RIDERS + 4 * i);
        if (rd32(o + 3268) == 0) continue;
        if (i == idx) {
            if (cmode == 1 && rds16(cam + 8) < 0 && braking == 0 && rds16(r + 18694) != 3) continue;   /* vue subjective */
            wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
        } else {
            if (others == 0) continue;
            for (int k = 0; k < 3; k++) wr32(o + 416 + 4 * k, rd32(o + 44 + 4 * k) - rd32(body + 4 + 4 * k));
        }
        if (i == 0) CALL3(FREE_SET_MODEL_POS, ot, rd32(o + 18708), o + 392);
        CALL3(FREE_DRAW_OBJECTS, ot, o, i);
        wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
    }
    CALL2(FREE_DRAW_TRACK_SPRITES, ot, r);
    SP += 96;
    return fxv;
}

/* 0x8005B984 : réserve la mémoire de la course (deux riders, leurs blocs annexes et modèles, tables d'ordre, objets
 * placés) puis pose la couleur du ciel de la piste ; renvoie -1, ou 0 si la mémoire manque */
static u32 free_alloc_race(void) {
    u32 course = rd32(FREE_COURSE);
    s32 who0 = rds16(course);                         /* personnage du joueur 1 */
    s32 track = rds16(course + 20);
    u32 ret = 0;
    SP -= 72;
    u32 name = SP + 24;                               /* copie du nom de modèle sur la pile */
    for (int k = 0; k < 4; k++) wr8(name + k, rd8(S_PPT + k));
    for (int i = 0; i < NRIDERS; i++) {
        u32 slot = FREE_RIDERS + 4 * i;
        wr32(slot, CALL1(MALLOC, 18724));
        u32 extra = CALL1(MALLOC, 440);
        wr32(FREE_RIDER_EXTRA + 4 * i, extra);
        if (rd32(slot) == 0 || extra == 0) goto out;
        wr32(rd32(slot) + 18708, CALL2(FREE_LOAD_MODEL, 8, course_track() == 6 ? name : 0));
        CALL1(FREE_USE_MODEL, rd32(rd32(slot) + 18708));
        u32 pd = FREE_PLAYER_DATA + 4744 * (u32)i;
        wr32(rd32(slot) + 500, pd + 128);
        wr32(rd32(slot) + 504, pd + 896);
        wr32(rd32(slot) + 508, pd + 3456);
        s32 who = i == 0 ? who0 : rds16(rd32(FREE_COURSE) + 10);
        u32 r = rd32(slot);
        CALL4(FREE_INIT_OBJECTS, r + 484, r + 3168, i != 0, who == 6 ? (u32)-1 : 0);
    }
    for (int i = 0; i < 1; i++) {                     /* les deux tables d'ordre */
        u32 p = CALL1(MALLOC, 8384);
        wr32(FREE_OT_TAGS + 8 * i, p);
        if (!p) goto out;
        p = CALL1(MALLOC, 8384);
        wr32(FREE_OT_TAGS + 4 + 8 * i, p);
        if (!p) goto out;
    }
    u32 p = CALL1(MALLOC, 80);
    wr32(FREE_PLACED, p);
    if (!p) goto out;
    wr16(FREE_TRACK_COPY16, (u16)track);
    wr32(SP + 16, (u32)(s32)rds16(FREE_TRACK_SKY_PARAM + 4 * track + 2));
    CALL4(FREE_SET_SKY, rd8(FREE_TRACK_COLOR + 8 * track), rd8(FREE_TRACK_COLOR + 8 * track + 1),
          rd8(FREE_TRACK_COLOR + 8 * track + 2), (u32)(s32)rds16(FREE_TRACK_SKY_PARAM + 4 * track));
    ret = (u32)-1;
out:
    SP += 72;
    return ret;
}

/* 0x8005B318 : prépare la course : compteurs, tables d'ordre, vues, joueurs (4), les deux riders (le second copie
 * des tables du premier s'il n'est pas un adversaire), tables du genre de course, voiles de fondu, menu de pause,
 * échelle de la vue et des modèles */
static void free_init_race(s32 kind, u32 a1, u32 fx_d, u32 snow) {
    u32 arg4 = game_arg(4);
    SP -= 88;
    wr32(FREE_RACE_STATE, 0);
    CALL2(FREE_COUNTER_FN, 0, 0);
    wr32(FREE_RACE_FLAG, 0);
    CALL1(FREE_SET_SETTING, 2);
    wr32(FREE_SCRATCH_IDX, 0);
    for (int i = 0; i < 1; i++) {
        CALL3(FREE_OT_INIT, FREE_GS_OT + 40 * i, rd32(FREE_OT_TAGS + 8 * i), 11);
        CALL3(FREE_OT_INIT, FREE_GS_OT + 20 + 40 * i, rd32(FREE_OT_TAGS + 4 + 8 * i), 11);
    }
    CALL1(FREE_SET_VIEWS, 0);
    for (u32 i = 0; i < 4; i++) {                     /* joueurs */
        u32 sel = i == 0 ? 0 : i != 2;
        u32 c = rd32(FREE_COURSE) + 10 * sel;
        s32 x = rds16(c), y = rds16(c + 2);
        if (i != 0) x = ~x;
        u32 pd = FREE_PLAYER_DATA + 4744 * i;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, pd + 128); wr32(SP + 24, pd + 896); wr32(SP + 28, pd + 3456);
        CALL4(FREE_INIT_RACERS, pd, i, (u32)x, (u32)y);
        if (i == 0) wr8(FREE_PLAYER_DATA + 91, 128);
    }
    wr32(FREE_RIDER_EXTRA0, rd32(FREE_RIDER_EXTRA));
    for (u32 i = 0; i < NRIDERS; i++) {               /* riders */
        u32 flip = a1;
        if (i == 1) {                                 /* texture en miroir selon le personnage du second */
            u32 course = rd32(FREE_COURSE);
            s32 who = rd32(rd32(FREE_RIDERS + 4) + 3272) == 1 ? rds16(course + 10) : rds16(course);
            flip = rds16(RIDER_FLIPPED + 2 * who) != 0 ? (u32)-1 : 0;
        }
        wr32(SP + 16, 1); wr32(SP + 20, arg4);
        CALL4(FREE_RIDER_SETUP, rd32(FREE_RIDERS + 4 * i), rd32(FREE_RIDER_EXTRA + 4 * i), flip, 6);
        CALL4(FREE_INIT_RIDER, rd32(FREE_RIDERS + 4 * i), FREE_PLAYER_DATA + 4744 * i, 0, 0);
    }
    u32 r1 = rd32(FREE_RIDERS + 4);
    if (rd32(r1 + 3272) == 1) CALL4(FREE_INIT_RIDER, r1, FREE_PLAYER_DATA + 3 * 4744, 0, 0);
    else {
        CALL4(FREE_INIT_RIDER, r1, FREE_PLAYER_DATA + 2 * 4744, 0, 0);
        u32 r0 = rd32(FREE_RIDERS);
        r1 = rd32(FREE_RIDERS + 4);
        wr32(r1 + 916, rd32(r0 + 916));
        for (int k = 0; k < 101; k++) {               /* tables des objets du premier rider recopiées */
            wr32(r1 + 920 + 4 * k, rd32(r0 + 920 + 4 * k));
            wr32(r1 + 1324 + 4 * k, rd32(r0 + 1324 + 4 * k));
            wr32(r1 + 512 + 4 * k, rd32(r0 + 512 + 4 * k));
        }
    }
    u32 kt = FREE_KIND_TABLE + (u32)kind * 60;
    wr32(FREE_KIND_ENTRY, kt);
    for (int k = 0; k < 10; k++) wr16(kt + 6 * k + 4, rds16(kt + 6 * k) >= 0 ? (u16)-1 : 0);
    wr32(FREE_RACE_FLAG44, (u32)-1);
    static const u32 sb[2] = { 0x800A4020u, 0x800A3FE8u };   /* octet remis à 0 avec chaque voile */
    for (u32 n = 0; n < 2; n++) {                     /* deux voiles noirs semi-transparents plein écran */
        s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
        u32 t = FREE_FADE_TILE + 16 * n;
        wr8(sb[n], 0);
        wr8(t + 3, 3); wr8(t + 4, 0); wr8(t + 5, 0); wr8(t + 6, 0); wr8(t + 7, 0x62);
        wr16(t + 8, (u16)(-w / 2)); wr16(t + 10, (u16)(-h / 2)); wr16(t + 12, (u16)w); wr16(t + 14, (u16)h);
        u32 tp = CALL4(GET_TPAGE, 0, n + 1, 0, 0);
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, FREE_FADE_MODE + 12 * n, 0, 0, tp & 0xffff);
    }
    for (int i = 0; i < 6; i++) wr32(FREE_PAUSE_MENU + 4 * i, 0);
    wr32(FREE_PAUSE_MENU + 8, S_CONTINUE);
    wr32(FREE_PAUSE_MENU + 20, S_EXIT);
    wr32(FREE_PAUSE_MENU + 12, S_RESTART);
    wr32(FREE_PAUSE_MENU + 16, S_SELECT);
    wr16(FREE_SHOW_FX_D, (u16)fx_d);
    wr32(FREE_SNOW_ON, snow);
    wr32(FREE_PLACE_ARG, kind == 2 ? 6 : kind == 8 ? 10 : 12);
    u16 sc = (u16)(4096 >> (rd32(FREE_OT_SHIFT) & 31));
    wr16(FREE_VIEW_POINT, 4096); wr16(FREE_VIEW_POINT + 2, 4096); wr16(FREE_VIEW_POINT + 4, 4096);
    wr16(FREE_VIEW_POINT + 8, sc); wr16(FREE_VIEW_POINT + 10, sc); wr16(FREE_VIEW_POINT + 12, sc);
    for (int i = 0; i < NRIDERS; i++)                 /* personnage 5 : modèle aux trois quarts */
        wr32(FREE_RIDER_SCALE + 4 * i, rd8(rd32(rd32(FREE_RIDERS + 4 * i) + 18720) + 3) == 5 ? 3072 : 4096);
    for (int i = 0; i < 5; i++) wr32(FREE_LAP_TIMES_P1 + 4 * i, 0);
    SP += 88;
}

/* envoie en VRAM l'image n du paquet pack (palette en (cx, cy), image en (x, y)) et attend la fin du transfert */
static void upload_tim(u32 pack, s32 n, u32 cx, u32 cy, u32 x, u32 y) {
    wr32(SP + 16, y);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * (u32)n), cx, cy, x);
    CALL1(DRAW_SYNC, 0);
}

/* 0x80063484 : charge les données de la course (comme sbc1_loadRaceData, deux riders) : images des riders, textures
 * des planches et des tenues (sauf pour le personnage 5), listes d'objets, paquet de la piste, modèles du décor ;
 * réserve les tampons de la piste */
static void free_load_race_data(u32 files, u32 prm) {
    SP -= 200;
    s32 course = rds16(prm + 20);
    s32 who1 = rds16(prm), who2 = rds16(prm + 10);
    s32 board1 = rds16(prm + 8) + 4, board2 = rds16(prm + 18) + 4;
    s32 outfit1 = (s16)(rds16(prm + 2) / 3) + 1, outfit2 = (s16)(rds16(prm + 12) / 3) + 1;
    u32 flip1 = rds16(RIDER_FLIPPED + 2 * who1) ? (u32)-1 : 0;
    u32 flip2 = rds16(RIDER_FLIPPED + 2 * rds16(prm + 10)) ? (u32)-1 : 0;
    /* images des deux riders (image, x et y de la palette, x et y en VRAM) */
    wr32(SP + 16, 0);
    CALL4(UPLOAD_IMAGE, rd32(files + 36), 768, 493, 576);
    CALL1(DRAW_SYNC, 0);
    wr32(SP + 16, 0);
    CALL4(UPLOAD_IMAGE, rd32(files + 40), 768, 500, 608);
    CALL1(DRAW_SYNC, 0);
    CALL1(HEAP_FREE, rd32(files + 36));
    CALL1(HEAP_FREE, rd32(files + 40));
    u32 pack = rd32(files + 32);
    wr32(files + 36, 0);
    wr32(files + 40, 0);
    CALL1(FREE_RELOCATE, pack);
    if (who1 != 5) {                                  /* planche et tenue du joueur 1 */
        upload_tim(pack, board1, 768, 495, 512, 0);
        if (outfit1 < 4) upload_tim(pack, outfit1, 768, 496, 512, 128);
    }
    if (who2 != 5) {                                  /* du joueur 2 */
        upload_tim(pack, board2, 768, 502, 512, 64);
        if (outfit2 < 4) upload_tim(pack, outfit2, 768, 503, 544, 128);
    }
    CALL1(HEAP_FREE, rd32(files + 32));
    wr32(files + 32, 0);
    if (rds16(prm + 8) == 23) {                       /* planche 23 : palette et image prises en RAM */
        u32 rect = SP + 120;
        wr16(rect + 4, 256); wr16(rect + 6, 1); wr16(rect + 0, 768); wr16(rect + 2, 495);
        CALL2(LOAD_IMAGE, rect, 0x801F1E00u);
        wr16(rect + 4, 64); wr16(rect + 6, 64); wr16(rect + 0, 512); wr16(rect + 2, 0);
        CALL2(LOAD_IMAGE, rect, 0x801F2000u);
    }
    CALL2(FREE_MIRROR_TEXTURES, flip1, flip2);
    wr32(FREE_MODEL_A, rd32(files + 16));
    wr32(FREE_MODEL_B, rd32(files + 20));
    wr32(FREE_OBJ_LISTS_A, rd32(files + 24));
    CALL1(FREE_RELOCATE, rd32(files + 24));
    wr32(FREE_OBJ_LISTS_B, rd32(files + 28));
    CALL1(FREE_RELOCATE, rd32(files + 28));
    wr32(FREE_OBJ_LISTS, rd32(FREE_OBJ_LISTS_A));
    static const u32 lists[2] = { FREE_OBJ_LISTS, FREE_OBJ_LISTS_B };
    for (int l = 0; l < 2; l++) {                     /* prépare chaque objet des deux listes (+3 : nombre) */
        u32 p = rd32(lists[l]);
        if (p == 0) continue;
        u32 n = rd8(p + 3);
        for (u32 k = 1; k <= n; k++) CALL1(FREE_PREP_OBJECT, rd32(rd32(lists[l]) + 4 * k));
    }
    wr32(FREE_TRACK_PACK, rd32(files + 12));
    CALL1(FREE_RELOCATE, rd32(files + 12));
    u32 tp = rd32(FREE_TRACK_PACK);
    wr32(FREE_TRACK_PARTS, rd32(tp + 4));
    wr32(FREE_TRACK_HDR, rd32(tp + 8));
    wr32(FREE_TRACK_EXTRA, rd32(tp + 12));
    CALL2(FREE_TRACK_SEGS, rd32(tp + 8), rd32(tp + 12));
    u32 model = rd32(rd32(FREE_TRACK_PACK) + 24);
    wr32(FREE_TRACK_MODEL, model);
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    CALL3(GS_LINK_OBJECT4, rd32(FREE_TRACK_MODEL) + 12, FREE_TRACK_DOBJ, 0);
    tp = rd32(FREE_TRACK_PACK);
    wr32(FREE_TRACK_DOBJ + 4, FREE_TRACK_DOBJ + 16);
    wr32(FREE_TRACK_DOBJ, 0);
    u32 sky = rd32(tp + 20);
    wr32(FREE_SKY_MODEL, sky);
    CALL1(GS_MAP_MODELING_DATA, sky + 4);
    if (course == 9 || course == 13) {
        wr32(FREE_EXTRA_MODEL, 0);
        wr32(FREE_EXTRA_MODEL2, rd32(rd32(FREE_TRACK_PACK) + (course == 9 ? 16 : 108)));
    } else if (course >= 3 && course < 5) {
        u32 m = rd32(rd32(FREE_TRACK_PACK) + 16);
        wr32(FREE_EXTRA_MODEL2, 0);
        wr32(FREE_EXTRA_MODEL, m);
    } else {
        wr32(FREE_EXTRA_MODEL, 0);
        wr32(FREE_EXTRA_MODEL2, 0);
    }
    if (rd32(FREE_EXTRA_MODEL) != 0) CALL1(GS_MAP_MODELING_DATA, rd32(FREE_EXTRA_MODEL) + 4);
    CALL0(FREE_ALLOC_TRACK);
    SP += 200;
}

/* 0x800630EC : prépare une descente (prm : paramètres de la course, mode : mode de jeu, two : deux joueurs) :
 * lumières, riders (le joueur s'appelle « USER », le second reprend le premier au mode 7 ou un enregistrement au
 * mode 8), course, ombres, affichage, objets particuliers des pistes 3 et 4, sons remis à zéro */
static void free_setup_race(u32 prm, s32 mode, u32 two, u32 a3) {
    SP -= 96;
    u32 flip = rds16(RIDER_FLIPPED + 2 * rds16(prm)) ? (u32)-1 : 0;
    s32 track = rds16(prm + 20);
    u32 cpu = (u32)-1;
    u32 opt0 = two ? (u32)-1 : (rds16(rd32(FREE_RACE_OPTIONS)) ? (u32)-1 : 0);
    s16 opt1 = rds16(rd32(FREE_RACE_OPTIONS) + 2) ? -1 : 0;
    CALL1(FREE_RESET_RECORD, (u32)track);
    CALL1(FREE_SETUP_LIGHTS, (u32)track);
    CALL3(FREE_SET_LIGHTS, FREE_LIGHTS, FREE_LIGHTS + 16, FREE_LIGHTS + 32);
    if ((u32)(mode - 2) < 8) {
        if (mode == 6) cpu = 0;
        else
            for (int i = 0; i < NRIDERS; i++) {
                u32 r = rd32(FREE_RIDERS + 4 * i);
                if (i == 0) {
                    CALL3(FREE_SET_RIDER_NAME, r, prm, 0);
                    /* nom du joueur : « USER » */
                    wr8(r + 3268, 85); wr8(r + 3269, 83); wr8(r + 3270, 69); wr8(r + 3271, 82);
                } else CALL3(FREE_SET_RIDER_NAME, r, prm + 10, rd32(FREE_NAME_P2));
            }
    }
    if (mode == 7) {                                  /* le premier rider reprend l'état du second */
        u32 d = rd32(FREE_RIDERS) + 3268, s = rd32(FREE_RIDERS + 4) + 3268;
        for (u32 k = 0; k < 15348; k += 4) wr32(d + k, rd32(s + k));
        cpu = 0;
    } else if (mode == 8) {                           /* ou un enregistrement chargé */
        CALL3(LOAD_FILE, rd32(FREE_RECORD_FILE), SP + 24, 0);
        u32 s = rd32(SP + 24), d = rd32(FREE_RIDERS) + 3268;
        for (u32 k = 0; k < 15348; k += 4) wr32(d + k, rd32(s + k));
        CALL1(HEAP_FREE, rd32(SP + 24));
        cpu = 0;
    }
    CALL0(FREE_RESET_SHADOWS);
    wr32(SP + 16, cpu);
    CALL4(FREE_INIT_RACE, (u32)track, flip, (u32)(s32)(s16)opt0, a3);
    CALL1(FREE_SET_TWO_PLAYERS, two);
    CALL1(FREE_SET_OPTION1, (u32)(s32)opt1);
    CALL0(FREE_INIT_DISPLAY);
    CALL1(FREE_INIT_TRACK_FX, (u32)track);
    CALL0(FREE_INIT_PANEL);
    wr16(FREE_FLAG_3DA8, 0);
    CALL1(FREE_INIT_SOUNDS, 0);
    if (track < 5 && track >= 3) {                    /* pistes 3 et 4 : objet particulier */
        u32 m = rd32(FREE_EXTRA_MODEL);
        if (m != 0) {
            CALL4(FREE_INIT_EXTRA, m, (u32)track, (u32)(s32)rds16(FREE_EXTRA_DONE), (u32)(s32)rds16(FREE_MIRROR));
            wr32(FREE_EXTRA_DONE, 1);
        }
    }
    CALL1(FREE_INIT_GHOST, (u32)(s32)rds16(FREE_MIRROR));
    u32 g = two == 0 ? 0 : rds32(FREE_MIRROR) == -1 ? (u32)-1 : 1;
    CALL1(FREE_SET_GHOST, g);
    CALL0(SNDQ_CLEAR);
    CALL0(CMDQ_CLEAR);
    SP += 96;
}

static void free_rider_fx_(void)          { free_rider_fx(A0, A1, A2, A3); }
static void free_lap_times_(void)         { V0 = free_lap_times(A0, A1); }
static void free_alloc_track_(void)       { V0 = free_alloc_track(); }
static void free_draw_objects_(void)      { free_draw_objects(A0, A1, A2); }
static void free_rider_fx2_(void)         { free_rider_fx2(A0, A1, A2, A3); }
static void free_update_ranking_(void)    { free_update_ranking(); }
static void free_update_camera_(void)     { V0 = free_update_camera(A0, A1); }
static void free_draw_player_view_(void)  { V0 = free_draw_player_view(A0, A1, A2, A3); }
static void free_alloc_race_(void)        { V0 = free_alloc_race(); }
static void free_init_race_(void)         { free_init_race((s32)A0, A1, A2, A3); }
static void free_load_race_data_(void)    { free_load_race_data(A0, A1); }
static void free_setup_race_(void)        { free_setup_race(A0, (s32)A1, A2, A3); }

const GameFn game_free_a[] = {
    { 0x8005F1AC,  55, 0x4359B700, free_rider_fx_,         "free_rider_fx",         0,      386 },
    { 0x8005FE2C,  66, 0x7110AABF, free_lap_times_,        "free_lap_times",        OUT_V0, 56 },
    { 0x80063A9C,  73, 0x19CB2AE4, free_alloc_track_,      "free_alloc_track",      OUT_V0, 61001 },
    { 0x8005E774, 143, 0x8DABAA68, free_draw_objects_,     "free_draw_objects",     0,      23266 },
    { 0x8005EEB0, 191, 0xC92FF5FA, free_rider_fx2_,        "free_rider_fx2",        0,      7159 },
    { 0x8005F288, 170, 0xB4F4EBBD, free_update_ranking_,   "free_update_ranking",   0,      498 },
    { 0x80061A90, 297, 0x407A7753, free_update_camera_,    "free_update_camera",    OUT_V0, 1754 },
    { 0x8005D9C8, 267, 0x7B8383D4, free_draw_player_view_, "free_draw_player_view", OUT_V0, 233349 },
    { 0x8005B984, 160, 0x4EE8E365, free_alloc_race_,       "free_alloc_race",       OUT_V0, 103737 },
    { 0x8005B318, 411, 0x793EE0EC, free_init_race_,        "free_init_race",        0,      179718 },
    { 0x80063484, 390, 0x638E137C, free_load_race_data_,   "free_load_race_data",   0,      85689 },
    { 0x800630EC, 230, 0x69F71218, free_setup_race_,       "free_setup_race",       0,      307098 },
    { 0 } };
