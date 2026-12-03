/* Course à plusieurs riders (overlay SBC2.BIN, chargé à la même adresse que SBC1) : réservation et libération de la
 * mémoire de la course, ombres, classement, passages de portes.
 *
 * Le rider de SBC2 fait 18732 octets (16 de plus que celui de SBC1, insérés entre +1752 et +3160) : +1752 caméra,
 * +2016 / +2020 drapeaux de fin, +3176 objets, +3262 s16 portes passées, +3264 s16 portes de l'image précédente,
 * +3608 s32[4] valeur notée à chaque porte, +18716 modèle (particules), +18724 s16 place au classement,
 * +18728 données du joueur. Trois riders (le joueur et deux adversaires). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define MALLOC              0x8001F270u   /* réserve un bloc du tas du jeu (0 si plein) */
#define FREE                0x8001F448u   /* rend un bloc au tas */
#define RAND                0x80044D30u   /* rand() */
#define VOICE_QUEUE         0x80016768u   /* met une annonce vocale dans la file */

/* ---- fonctions de l'overlay SBC2 ---- */
#define SBC2_RIDER_SPEED        0x8006BBCCu   /* vitesse du rider, affichée ou non ; renvoie un pointeur gardé en +480 */
#define SBC2_PARTICLES_FREE     0x8007B548u   /* rend la mémoire d'un groupe de particules */
#define SBC2_FREE_SKY           0x8007A488u   /* libère le fond (dôme) */
#define SBC2_PARTICLES_NEW      0x8007A9FCu   /* crée un groupe de particules (8, couleur) ; renvoie son descripteur */
#define SBC2_PARTICLES_RESET    0x8007B4C0u   /* remet à zéro un groupe de particules */
#define SBC2_LOAD_RACER_MODELS  0x800666A4u   /* prépare les objets d'un rider (+484, +3176, numéro de tenue, 0) */
#define SBC2_DOME_INIT          0x80079678u   /* fond de la manche : couleur (r, v, b) et deux paramètres */
#define SBC2_DRAW_SCENE_OBJ     0x8005E4C4u   /* affiche un objet du décor (5 arguments de plus sur la pile) */
#define SBC2_DRAW_SCENERY_FN    0x8005E354u   /* affiche le décor */
#define SBC2_DRAW_HUD_B         0x8005F254u   /* affichage du rider */
#define SBC2_PLAYER_RANK_FN     0x8005F5C4u   /* place du joueur au classement */
/* éléments de l'affichage de la course (écran, …, actif) */
#define SBC2_HUD_A              0x8006CA80u
#define SBC2_HUD_NUMBER         0x8006CB00u   /* (écran, 1 ou 2, valeur, actif, 1 argument sur la pile) */
#define SBC2_HUD_C              0x8006CB50u
#define SBC2_HUD_D              0x8006BCF8u
#define SBC2_HUD_PLAYER         0x8006D2A4u   /* (écran, données du joueur) */
#define SBC2_HUD_MODE67         0x8006BD4Cu   /* sous-modes 6 et 7 */
#define SBC2_HUD_SPEED          0x8006BDCCu   /* renvoie la valeur gardée en +1978 */
#define SBC2_HUD_RANK           0x8006CABCu
#define SBC2_HUD_G              0x8006D0C0u
#define SBC2_HUD_H              0x8006D150u
#define SBC2_HUD_I              0x8006C0A4u   /* renvoie la valeur gardée en +1992 + 96 */
#define SBC2_HUD_GATES          0x8006CDECu   /* valeurs notées aux portes */
#define SBC2_HUD_PLACE          0x8006CBC8u   /* place au classement */
#define SET_LIGHT_ANGLES        0x8002E700u   /* matrice des lumières à partir d'angles */
#define RATAN2                  0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define SBC2_RACER_HIT_TEST     0x80072860u   /* contact entre deux riders (r, r+220, r+132, autre+132, 1 sur la pile) */
#define SBC2_RACER_BUMP         0x80073714u   /* sbc2_racerBumpResponse (r, &écart r, &écart autre, 70) */
#define SBC2_CAMERA_NEXT        0x80061EBCu   /* passe au mode de caméra suivant */
#define SBC2_SET_CAMERA_MODE    0x80061F28u   /* (rider, mode) */
#define SBC2_UPDATE_CAMERA      0x80063430u   /* caméra du rider à chaque image (rider, actif) */
#define SBC2_FX_VALID           0x8005E2B0u   /* 0 si l'effet (piste, segment) existe, -1 sinon */
#define SBC2_DRAW_SKY           0x800798A4u   /* fond (ot, mot du scratchpad, hauteur ou -1) */
#define SBC2_DRAW_SNOW          0x8007A57Cu   /* particules (ot, vitesse x, y, z ; 3 arguments sur la pile) */
#define SBC2_PARTICLES_DRAW     0x8007AF40u   /* affiche un groupe de particules (ot, groupe, repère) */
#define SBC2_DRAW_OBJECTS       0x8005EC04u   /* objets du rider (ot, rider, numéro) */
#define SBC2_MARKER_HIDDEN      0x8006CC2Cu   /* 0 si l'adversaire doit être signalé (ot, rider, décalage, -32) */
#define SBC2_DRAW_MARKER        0x8006CD30u   /* repère d'un adversaire hors de vue (ot, case, actif, ...) */
#define SBC2_DRAW_TRACK_SPRITES 0x8005EE8Cu   /* sprites propres à certaines pistes */
#define SBC2_TRACK_DIST         0x8007E4B0u   /* avancée sur la piste (piste, segment) : 0 à 255 */
#define SBC2_VOICE_IS_OFF       0x8006AF14u   /* -1 si la voix est libre */
#define SBC2_PLAY_VOICE         0x8006AF74u   /* joue l'échantillon n */
#define SBC2_COUNTER_FN         0x8005BE14u   /* compteur (valeur, mode) */
#define SBC2_SET_SETTING        0x8005BEB4u   /* pose le réglage */
#define SBC2_OT_INIT            0x80065434u   /* prépare un GsOT (ot, tableau, précision 11 = 2048 entrées) */
#define SBC2_SET_VIEWS          0x8005C084u   /* centres et tailles des vues */
#define SBC2_INIT_RACERS        0x80065944u   /* sbc2_initRacers : prépare la fiche d'un concurrent */
#define SBC2_RIDER_SETUP        0x80065EE8u   /* prépare un rider et son bloc annexe */
#define SBC2_RIDER_TAKE         0x80060130u   /* donne à un rider la fiche d'un concurrent */
#define SBC2_UPDATE_RANKING_FN  0x8005F5DCu
#define SBC2_RANK_AHEAD         0x80060CACu   /* avant le départ : choisit les deux concurrents affichés */
#define SBC2_RACE_FAST_FORWARD  0x800616C8u
#define SBC2_PLACE_AT_START     0x800657E0u   /* place le rider au départ (rider, genre, côté) */
#define GET_TPAGE               0x80028B0Cu   /* GetTPage(tp, abr, x, y) probable */
#define SET_DRAW_MODE           0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) probable */
#define SBC2_DRAW_FX            0x8005ED54u   /* effets qui correspondent à (type, numéro) */
#define SBC2_SAME_SIDE          0x8005EFCCu   /* -1 si deux points sont du même côté d'un plan */
#define SBC2_SORT_OBJ_NEAR      0x800866E8u   /* tri d'un objet proche de la caméra (objet, ot, décalage, scratch) */
#define PUSH_MATRIX             0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX              0x8001FF4Cu   /* PopMatrix() */
#define APPLY_MATRIX_LV         0x8001FD4Cu   /* ApplyMatrixLV(m, VECTOR *v, VECTOR *out) */
#define GS_SET_LS_MATRIX        0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_GET_LS               0x80030268u   /* GsGetLs(coord, ls) */
#define GS_SET_VIEW             0x8003085Cu   /* pose la vue de la caméra */
#define GS_SORT_OBJECT4J        0x800329D8u   /* GsSortObject4J(objet, ot, décalage, scratch) probable */

/* ---- variables de l'overlay SBC2 ---- */
#define SBC2_MODE           0x8009144Cu   /* s32 : sous-mode de la course (6 ou 7 : effet supplémentaire) */
#define SBC2_RACE_FLAG50    0x80091450u   /* s32 : mis à 5 quand le joueur passe sa dernière porte */
#define SBC2_RIDER_EXTRA    0x8009145Cu   /* u32[3] : bloc annexe de 440 octets par rider */
#define SBC2_PLAYER_DATA    0x8009146Cu   /* 4744 octets par joueur */
#define SBC2_PLAYER_AUX_CUR 0x8009B980u   /* u32 : entrée de la table annexe du joueur en cours (+0.. points par porte) */
#define SBC2_RIDERS         0x8009B9A8u   /* u32[3] : riders (pointeurs) */
#define SBC2_OT_TAGS        0x8009A8D4u   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define SBC2_PLACED         0x8009A8F4u   /* u32 : 20 numéros d'objets affichés */
#define SBC2_GATE_VALUE     0x8009A944u   /* s32[4] : valeur notée à chaque porte par le premier du classement */
#define SBC2_CUR_OT         0x8009BBA4u   /* u32 : GsOT de l'image en cours */
#define SBC2_COURSE         0x8009BBFCu   /* u32 : description de la course (+0 s16 tenue, +20 s16 piste, +24 s32 genre) */
#define SBC2_BUMP_FORCE     0x8009BBA8u   /* s32 : force du choc en cours (0 à 90), lue par sbc2_racerBumpResponse */
#define SBC2_CAM_BUTTONS    0x800913CCu   /* u16 : boutons qui changent la caméra */
#define SBC2_SNOW_ON        0x8009A940u   /* u32 : particules affichées */
#define SBC2_RANK_ORDER     0x80091440u   /* u8[8] : joueur à chaque place */
#define SBC2_RANK_VOICE_T   0x8008EC08u   /* s16 : délai avant une nouvelle annonce de changement de place */
#define SBC2_RACE_FLAG54    0x80091454u   /* s32 : -1 au départ */
#define SBC2_PLACE_BOOST    0x80091448u   /* u32 : s16[] par place du joueur : vitesse en plus ou en moins */
#define SBC2_BOOST_TABLES   0x8008EBE8u   /* deux tables pour SBC2_PLACE_BOOST (16 octets chacune) */
#define SBC2_RIDER_EXTRA0   0x80091468u   /* copie de SBC2_RIDER_EXTRA[0] */
#define SBC2_GS_OT          0x8009A8ACu   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define SBC2_SHOW_FX_D      0x8009A8F8u   /* s16 : effet D affiché */
#define SBC2_KIND_ENTRY     0x8009A8FCu   /* u32 : entrée de SBC2_KIND_TABLE de la course */
#define SBC2_RACE_FLAG00    0x8009A900u   /* s32 : -1 au départ */
#define SBC2_FADE_TILE      0x8009A908u   /* 2 x TILE (16 octets) semi-transparents plein écran */
#define SBC2_FADE_MODE      0x8009A928u   /* 2 x DR_MODE (12 octets) */
#define SBC2_SEG_LINKS      0x8009A958u   /* u32 : embranchements de la piste (8 octets chacun) */
#define SBC2_SEG_LINKS_N    0x8009A95Cu   /* s32 : leur nombre */
#define SBC2_STANDINGS      0x8009BBACu   /* u32 : classement de la compétition (+0 s32 manche ; 168 octets par
                                             concurrent : +12 s16 personnage, +156 s32 points) */
#define SBC2_FADE_FLAG0     0x8009BC30u   /* u8 remis à 0 avec le premier voile */
#define SBC2_FADE_FLAG1     0x8009BBF8u   /* u8 remis à 0 avec le second */
#define SBC2_PAUSE_MENU     0x8009BD80u   /* 6 mots : textes du menu de pause */
#define SBC2_RACER_SET      0x8008F2E8u   /* s32 : jeu de tables des concurrents (0 ou 1) */
#define SBC2_OPP_CHARS      0x8008D234u   /* 2 jeux x 10 manches x 8 s16 : personnage des adversaires */
#define SBC2_KIND_TABLE     0x8008EC10u   /* 60 octets par genre de course : 10 x { s16, s16, s16 drapeau } */
#define SBC2_LINKS_A        0x8008F0D0u   /* embranchements selon le genre de course (3, 3, 3, 2 et 11 entrées) */
#define SBC2_LINKS_B        0x8008F0E8u
#define SBC2_LINKS_C        0x8008F100u
#define SBC2_LINKS_D        0x8008F118u
#define SBC2_LINKS_E        0x8008F128u
#define S_CONTINUE          0x8008D374u   /* textes du menu de pause : « Continue » */
#define S_EXIT              0x8008D380u   /* « Exit » */
#define S_RETIRE            0x8008D388u   /* « Retire » */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define SBC2_FADE8          0x80091438u   /* u8[8] : mis à 128 avant l'affichage du décor */
#define SBC2_PLACED_N       0x8009A8F0u   /* s32 : nombre d'objets affichés dans l'image */
#define SBC2_ROUND_COPY     0x8009A904u   /* s16 : manche (copie) */
#define SBC2_PLACING        0x8009A960u   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define SBC2_COURSE_OBJS    0x8009B988u   /* u32 : table des objets par décor (56 octets : +12 3 x s16 numéros) */
#define SBC2_PLACE_ARG      0x8009BC04u   /* u32 : argument de l'affichage du décor */
#define SBC2_ROUND_COLOR    0x8008F014u   /* 8 octets par manche : r, v, b… */
#define SBC2_ROUND_PARAM    0x8008F090u   /* 2 x s16 par manche */
#define SBC2_OT_SHIFT       0x8008EB88u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define SBC2_SCRATCH_IDX    0x8008EC0Cu   /* s32 : indice d'un mot du scratchpad passé au tri des objets */
#define SBC2_VIEW_POINT     0x800913E8u   /* vue de la caméra passée à GS_SET_VIEW (objets proches) */
#define SBC2_VIEW_POINT_FAR 0x800913F0u   /* vue pour les objets lointains */
#define SBC2_FOG_ON         0x8009BDA0u   /* s32 : brouillard */
#define SCRATCHPAD          0x1F800000u
#define GSOT_ORG 4                        /* GsOT : +4 début de la table */
#define S_PPT               0x8008D3BCu   /* nom de modèle de 3 lettres (piste 6) */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define ROUND               0x80057458u   /* u32 : manche en cours */
#define FRAME_COUNT         0x800583E4u   /* u32 : passé (+1) à l'affichage de la place */

#define N_RIDERS 3

/* ---- champs du rider ---- */
#define R_CAMERA        1752
#define R_DONE_A        2016    /* u32 : remis à 0 à chaque porte */
#define R_DONE_B        2020    /* u32 : -1 quand il n'y a plus de porte à passer */
#define R_GATES         3262    /* s16 : portes passées */
#define R_GATES_PREV    3264    /* s16 */
#define R_GATE_VALUE    3608    /* s32[4] */
#define R_GATE_LAST     3620    /* s32 : valeur à la 4e porte */
#define R_MODEL         18716
#define R_RANK          18724   /* s16 : place au classement (1 = premier) */
#define R_PLAYER_DATA   18728

static u32 rider(int i) { return rd32(SBC2_RIDERS + 4 * (u32)i); }

/* 0x8005F5C4 : place du joueur (rider 0) au classement */
static u32 sbc2_player_rank(void) { return (u32)(s32)rds16(rider(0) + R_RANK); }

/* 0x8005BCB4 : rend la mémoire de la course (particules, blocs annexes et riders, tables d'ordre, objets placés,
 * fond) */
static void sbc2_free_race(void) {
    SP -= 32;
    for (int i = 0; i < N_RIDERS; i++) {
        CALL1(SBC2_PARTICLES_FREE, rd32(rider(i) + R_MODEL));
        CALL1(FREE, rd32(SBC2_RIDER_EXTRA + 4 * (u32)i));
        CALL1(FREE, rider(i));
    }
    CALL1(FREE, rd32(SBC2_OT_TAGS));
    CALL1(FREE, rd32(SBC2_OT_TAGS + 4));
    CALL1(FREE, rd32(SBC2_PLACED));
    CALL0(SBC2_FREE_SKY);
    SP += 32;
}

/* 0x8005FFF4 : ombres (et vitesse) des trois riders ; en mode 2, show n'est passé au joueur que si sa caméra n'est
 * pas en mode 3 */
static void sbc2_draw_shadows(s32 mode, u32 show) {
    SP -= 56;
    for (int i = 0; i < N_RIDERS; i++) {
        u32 r = rider(i);
        u32 arg = 0;
        if (i == 0 && mode == 2) arg = rds16(rd32(r + R_CAMERA)) != 3 ? show : 0;
        wr32(SP + 16, 0);
        wr32(r + 480, CALL4(SBC2_RIDER_SPEED, rd32(SBC2_CUR_OT), r, arg, 0));
    }
    SP += 56;
}

/* 0x80060594 : passages de portes des trois riders. Pour chaque rider qui vient de passer une porte (plus de 2 et
 * plus que l'image précédente) : valeur notée, et pour le joueur des points (table annexe) et des annonces
 * vocales tirées au hasard ; renvoie score augmenté des points gagnés */
static u32 sbc2_gates_update(u32 score, u32 value) {
    s32 start_rank = rds16(rd32(rider(0) + R_PLAYER_DATA) + 88);
    SP -= 40;
    for (int i = 0; i < N_RIDERS; i++) {
        u32 r = rider(i);
        s32 g = rds16(r + R_GATES), prev = rds16(r + R_GATES_PREV);
        if (g < 4) {
            wr32(r + R_GATE_VALUE + 4 * (u32)g, value);
            if (rds16(r + R_RANK) == 1) wr32(SBC2_GATE_VALUE + 4 * (u32)g, value);
        }
        if (g < 2 || !(prev < g)) {
            if (rd32(r + R_DONE_B) == 0) wr32(r + R_DONE_B, (u32)-1);
            continue;
        }
        if (g == 4) wr32(r + R_GATE_LAST, value);
        if (g < 4) wr32(r + R_DONE_A, 0);
        if (i != 0) continue;
        if (g >= 4) { wr32(SBC2_RACE_FLAG50, 5); continue; }
        score += rd32(rd32(SBC2_PLAYER_AUX_CUR) + 4 * (u32)g - 4);
        CALL1(VOICE_QUEUE, (CALL0(RAND) & 1) ? 25 : 26);
        if (start_rank == 1) CALL1(VOICE_QUEUE, (CALL0(RAND) & 1) ? 27 : 28);
        if (start_rank >= 7) CALL1(VOICE_QUEUE, (CALL0(RAND) & 1) ? 29 : 30);
    }
    SP += 40;
    return score;
}

/* 0x8005BA40 : réserve la mémoire de la course (trois riders, leurs blocs annexes et leurs particules, tables
 * d'ordre, objets placés) puis pose le fond de la manche ; renvoie -1, ou 0 si la mémoire manque */
static u32 sbc2_alloc_race(void) {
    u32 ret = 0;
    s32 outfit = rds16(rd32(SBC2_COURSE));
    SP -= 72;
    u32 name = SP + 24;                               /* copie du nom de modèle sur la pile */
    for (int k = 0; k < 4; k++) wr8(name + k, rd8(S_PPT + k));
    for (int i = 0; i < N_RIDERS; i++) {
        u32 slot = SBC2_RIDERS + 4 * (u32)i;
        wr32(slot, CALL1(MALLOC, 18732));
        u32 extra = CALL1(MALLOC, 440);
        wr32(SBC2_RIDER_EXTRA + 4 * (u32)i, extra);
        if (rd32(slot) == 0 || extra == 0) goto out;
        s32 track = rds16(rd32(SBC2_COURSE) + 20);
        wr32(rd32(slot) + R_MODEL, CALL2(SBC2_PARTICLES_NEW, 8, track == 6 ? name : 0));
        CALL1(SBC2_PARTICLES_RESET, rd32(rd32(slot) + R_MODEL));
        u32 pd = SBC2_PLAYER_DATA + 4744 * (u32)i;
        wr32(rd32(slot) + 500, pd + 128);
        wr32(rd32(slot) + 504, pd + 896);
        wr32(rd32(slot) + 508, pd + 3456);
        u32 r = rd32(slot);
        u32 o = i == 0 ? (u32)(outfit + 1) : i == 1 ? 8 : 7;   /* adversaires : tenues 8 et 7 */
        CALL4(SBC2_LOAD_RACER_MODELS, r + 484, r + 3176, o, 0);
    }
    u32 p = CALL1(MALLOC, 8384);                      /* les deux tables d'ordre */
    wr32(SBC2_OT_TAGS, p);
    if (!p) goto out;
    p = CALL1(MALLOC, 8384);
    wr32(SBC2_OT_TAGS + 4, p);
    if (!p) goto out;
    p = CALL1(MALLOC, 80);
    wr32(SBC2_PLACED, p);
    if (!p) goto out;
    u32 round = rd32(ROUND);
    wr16(SBC2_ROUND_COPY, (u16)round);
    s32 k = (s16)round;
    wr32(SP + 16, (u32)(s32)rds16(SBC2_ROUND_PARAM + 4 * (u32)k + 2));
    CALL4(SBC2_DOME_INIT, rd8(SBC2_ROUND_COLOR + 8 * (u32)k), rd8(SBC2_ROUND_COLOR + 8 * (u32)k + 1),
          rd8(SBC2_ROUND_COLOR + 8 * (u32)k + 2), (u32)(s32)rds16(SBC2_ROUND_PARAM + 4 * (u32)k));
    ret = (u32)-1;
out:
    SP += 72;
    return ret;
}

/* 0x8005E354 : affiche le décor (à chaque image) : lumières, les 3 objets fixes du décor obj (numéros >= 0), puis
 * le décor obj lui-même */
static void sbc2_draw_scenery(u32 a0, u32 a1, u32 a2, u32 a3) {
    u32 obj = game_arg(4);
    SP -= 72;
    for (int i = 7; i >= 0; i--) wr8(SBC2_FADE8 + (u32)i, 128);
    wr32(SBC2_PLACED_N, 0);
    u32 placed = rd32(SBC2_PLACED);
    for (int i = 19; i >= 0; i--) wr32(placed + 4 * (u32)i, (u32)-1);
    CALL1(SET_LIGHT_ANGLES, LIGHT_ANGLES);
    wr32(SBC2_PLACING, (u32)-1);
    for (int k = 0; k < 3; k++) {
        s32 id = rds16(rd32(SBC2_COURSE_OBJS) + obj * 56 + 2 * (u32)k + 12);
        if (id < 0) continue;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, 1); wr32(SP + 28, 0); wr32(SP + 32, 0);
        CALL4(SBC2_DRAW_SCENE_OBJ, a0, a1, a2, (u32)id);
    }
    wr32(SBC2_PLACING, obj);
    wr32(SP + 16, (u32)-1); wr32(SP + 20, 0); wr32(SP + 24, rd32(SBC2_PLACE_ARG)); wr32(SP + 28, a3); wr32(SP + 32, 2);
    CALL4(SBC2_DRAW_SCENE_OBJ, a0, a1, a2, obj);
    SP += 72;
}

/* Objet du décor (SBC2_COURSE_OBJS, 56 octets) : +12 3 x s16 numéros des objets voisins (-1 : aucun), +32 GsDOBJ2 *
 * du décor lui-même, +36..+52 cinq GsDOBJ2 * de couches supplémentaires (0 : aucune). Le repère (GsCOORDINATE2)
 * de l'objet de +32 porte la translation en +24..+32. */

/* tri d'une couche : l'attribut est posé, la table d'ordre avancée de skip octets le temps du tri ; les objets
 * proches de la caméra (near) passent par le tri particulier de l'overlay, sauf la première couche */
static void sort_layer(u32 obj, u32 attr, u32 ot, u32 skip, s32 shift, s32 near, int always_gs) {
    u32 scratch = SCRATCHPAD + rd32(SBC2_SCRATCH_IDX) * 4;
    if (obj == 0) return;
    wr32(obj, attr);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + skip);
    if (always_gs || near == 0) CALL4(GS_SORT_OBJECT4J, obj, ot, (u32)shift, scratch);
    else CALL4(SBC2_SORT_OBJ_NEAR, obj, ot, (u32)shift, scratch);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - skip);
}

/* translation du repère de l'objet e décalée de -off (sign = -1) ou +off (sign = 1) */
static void shift_coord(u32 e, u32 off, s32 sign) {
    for (int k = 0; k < 3; k++) {
        u32 coord = rd32(rd32(e + 32) + 4);
        wr32(coord + 24 + 4 * k, rd32(coord + 24 + 4 * k) + (u32)sign * rd32(off + 4 * k));
    }
}

/* 0x8005E4C4 : affiche l'objet du décor id (s'il ne l'est pas déjà dans cette image), puis ses voisins jusqu'à la
 * profondeur max_depth (comme sbc1_draw_scene_obj). En plus : les joueurs dont le segment de départ est id notent
 * la profondeur de l'objet (+1 pour les objets fixes) dans SBC2_FADE8. */
static void sbc2_draw_scene_obj(u32 ot, u32 view, u32 off, u32 id, s32 parent, s32 depth, s32 max_depth,
                                s32 clip_depth, s32 hl_depth) {
    SP -= 152;
    u32 ls = SP + 40, vec = SP + 72;                  /* matrice et vecteur sur la pile du jeu */
    u32 e = rd32(SBC2_COURSE_OBJS) + id * 56;
    s32 track = rds16(rd32(SBC2_COURSE) + 20);
    s32 shift = 3;

    /* déjà affiché dans cette image ? */
    s32 i = 0, n = rds32(SBC2_PLACED_N);
    if (n > 0)
        for (u32 p = rd32(SBC2_PLACED); i < n && rd32(p) != id; i++, p += 4) {}

    if (i == rds32(SBC2_PLACED_N) && depth < max_depth) {
        shift_coord(e, off, -1);
        wr32(rd32(rd32(e + 32) + 4), 0);             /* repère à recalculer */
        for (int pl = 0; pl < 8; pl++) {
            u32 pd = SBC2_PLAYER_DATA + 4744 * (u32)pl;
            if ((u32)(s32)rds16(pd) != id) continue;
            u8 d = rds32(SBC2_PLACING) >= 0 ? (u8)depth : (u8)(depth + 1);
            wr8(SBC2_FADE8 + rd8(pd + 3), d);
        }
        int visible = 1;
        if (clip_depth < depth) {
            for (int k = 0; k < 3; k++) wr32(vec + 4 * k, rd32(view + 24 + 4 * k) - rd32(view + 12 + 4 * k));
            if (rd32(view + 40) != 0) {
                CALL0(PUSH_MATRIX);
                CALL3(APPLY_MATRIX_LV, view + 88, vec, vec);
                CALL0(POP_MATRIX);
            }
            visible = CALL3(SBC2_SAME_SIDE, 0, rd32(rd32(e + 32) + 4) + 4, vec) != 0;
        }
        if (visible) {
            s32 k = rds32(SBC2_PLACED_N);
            u32 placed = rd32(SBC2_PLACED);
            wr32(SBC2_PLACED_N, (u32)(k + 1));
            wr32(placed + 4 * (u32)k, id);
            if (depth < 2) {
                CALL1(GS_SET_VIEW, SBC2_VIEW_POINT);
                shift += rds32(SBC2_OT_SHIFT);
            } else {
                CALL1(GS_SET_VIEW, SBC2_VIEW_POINT_FAR);
            }
            CALL2(GS_GET_LS, rd32(rd32(e + 32) + 4), ls);
            CALL1(GS_SET_LS_MATRIX, ls);
            u32 attr_a = rds32(SBC2_FOG_ON) != 0 ? 8 : 0;   /* décor et couche +48 */
            u32 attr_b = attr_a;                            /* autres couches */
            if (!(hl_depth < depth)) {
                attr_a |= id == rd32(SBC2_PLACING) ? 0x400 : 0x200;
                attr_b |= 0x200;
            }
            s32 near = depth < 2;
            sort_layer(rd32(e + 36), attr_b, ot, 32, shift, near, 1);
            sort_layer(rd32(e + 40), attr_b, ot, 192, shift, near, 0);
            sort_layer(rd32(e + 44), attr_b, ot, 32, shift, near, 0);
            sort_layer(rd32(e + 48), attr_a, ot, 128, shift, near, 0);
            sort_layer(rd32(e + 52), attr_b, ot, 32, shift, near, 0);
            sort_layer(rd32(e + 32), attr_a, ot, 96, shift, near, 0);
            CALL4(SBC2_DRAW_FX, ot, (u32)shift, (u32)track, id);
        }
        shift_coord(e, off, 1);
    }

    /* les voisins, un niveau plus loin (la limite baisse d'un cran quand l'objet a trois voisins) */
    if (depth < max_depth - 1) {
        for (int k = 0; k < 3; k++) {
            s32 child = rds16(e + 12 + 2 * k);
            if (child == parent || child == -1) continue;
            if (rds32(SBC2_PLACED_N) >= 20) continue;
            wr32(SP + 16, id);
            wr32(SP + 20, (u32)(depth + 1));
            wr32(SP + 24, (u32)(rds16(e + 16) == -1 ? max_depth : max_depth - 1));
            wr32(SP + 28, (u32)clip_depth);
            wr32(SP + 32, (u32)hl_depth);
            CALL4(SBC2_DRAW_SCENE_OBJ, ot, view, off, (u32)child);
        }
    }
    SP += 152;
}

/* 0x8005F4D8 : éléments de l'affichage propres au rider r ; a2 != a3 : actif ; a3 = 3 : seulement l'effet des
 * sous-modes 6 et 7 */
static void sbc2_draw_hud_a(u32 scr, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    SP -= 48;
    CALL3(SBC2_HUD_A, scr, r + 1992, on);
    wr32(SP + 16, 0);
    CALL4(SBC2_HUD_NUMBER, scr, 1, r + 2016, on);
    CALL3(SBC2_HUD_C, scr, r + 2028, on);
    if (a3 != 3) {
        s32 v = rds32(r + 2064);
        if (v >= 0) CALL4(SBC2_HUD_D, scr, (u32)v, 0, 0);
        CALL2(SBC2_HUD_PLAYER, scr, SBC2_PLAYER_DATA);
    } else {
        s32 m = rds32(SBC2_MODE);
        if (m < 8 && m >= 6) CALL2(SBC2_HUD_MODE67, scr, on);
    }
    SP += 48;
}

/* 0x8005F254 : autres éléments de l'affichage du rider r (h = r + 1992) ; a2 != a3 : actif ; a3 = 3 : rien après
 * les trois premiers ; a3 = 4 : sans l'élément I */
static void sbc2_draw_hud_b(u32 scr, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 h = r + 1992;
    s32 cam = rds16(rd32(r + R_CAMERA));
    u16 col = rd16(r + 1900);
    SP -= 80;
    if (cam == 1 || rds32(rd32(SBC2_COURSE) + 24) == 6) {
        wr32(SP + 16, 0);
        wr16(r + 1978, (u16)CALL4(SBC2_HUD_SPEED, scr, (u32)(s32)rds16(r + 1984), (u32)(s32)rds16(r + 1978), 0));
    } else wr16(r + 1978, 200);
    wr32(SP + 16, rd32(h + 32));
    CALL4(SBC2_HUD_NUMBER, scr, 2, h + 28, on);
    wr32(SP + 16, (u32)(s32)rds16(r + R_RANK));
    CALL4(SBC2_HUD_RANK, scr, rd32(h + 8), h + 4, on);
    CALL4(SBC2_HUD_G, scr, h + 68, on, (u32)(s32)rds16(r + 3294));
    if (a3 == 3) { SP += 80; return; }
    u32 v = rd32(r + 1872);
    if (v != 0) {
        s32 t = (s32)(v * 180);
        if (t < 0) t = -t;
        wr32(SP + 16, rd32(h + 80));
        CALL4(SBC2_HUD_H, scr, h + 76, on, (u32)t);
    }
    if (a3 != 4) {
        u32 flag = 0;
        if (cam != 3 && cam != 5 && a2 != 5 && rds16(r + 60) >= 5) {
            int late = rds32(r + 18688) < rds32(r + 1796);
            if (late || rd32(h + 92) != 0) {
                flag = (u32)-1;
                if (!late && on == 0 && rd32(h + 92) != 0) wr32(h + 92, rd32(h + 92) - 1);
            }
        }
        wr32(SP + 16, rd32(h + 100)); wr32(SP + 20, rd32(h + 96)); wr32(SP + 24, flag); wr32(SP + 28, 3);
        wr32(h + 96, CALL4(SBC2_HUD_I, scr, h + 88, on, r));
    }
    wr32(SP + 16, (u32)(s32)rds16(r + 2194)); wr32(SP + 20, 0); wr32(SP + 24, 0); wr32(SP + 28, 0); wr32(SP + 32, col);
    CALL4(SBC2_HUD_GATES, scr, r + R_GATE_VALUE, (u32)(s32)rds16(r + R_GATES), rd32(r + 2136));
    u32 rank = CALL0(SBC2_PLAYER_RANK_FN);
    wr32(SP + 16, 0);
    CALL4(SBC2_HUD_PLACE, scr, rank, rd32(FRAME_COUNT) + 1, 0);
    SP += 80;
}

/* 0x8005FC98 : chocs entre les riders. Chaque rider qui n'est pas déjà en choc cherche un autre rider proche en y
 * (moins que la distance +18696 du joueur) qui le touche ; pour chaque paire trouvée, les riders qui ne sont pas en
 * l'air (+100 de leurs données < 0) reçoivent la réponse au choc, d'autant plus forte que leurs déplacements
 * (+132 position - +220 position précédente) sont de face, puis leur cap +474 suit leur vitesse */
static void sbc2_racerCollisions(void) {
    SP -= 120;
    u32 va = SP + 24, vb = SP + 32, hit = SP + 40;   /* deux vecteurs s16 et les paires sur la pile du jeu */
    s32 dist = rds32(rider(0) + 18696);
    wr32(SP + 56, (u32)dist);
    for (int i = 2; i >= 0; i--) wr32(hit + 4 * (u32)i, (u32)-1);
    for (int i = 0; i < N_RIDERS; i++) {
        u32 r = rider(i);
        for (int j = 0; j < N_RIDERS; j++) {
            if (j == i || rds32(hit + 4 * (u32)j) >= 0) continue;
            u32 o = rider(j);
            s32 d = (s32)(rd32(r + 136) - rd32(o + 136));
            if (d < 0) d = -d;
            if (!(d < dist)) continue;
            wr32(SP + 16, 60);
            if (CALL4(SBC2_RACER_HIT_TEST, r, r + 220, r + 132, o + 132) != 0) {
                wr32(hit + 4 * (u32)i, (u32)j);
                wr32(hit + 4 * (u32)j, (u32)i);
                break;
            }
        }
    }
    for (int i = 0; i < N_RIDERS; i++) {
        s32 j = rds32(hit + 4 * (u32)i);
        if (j < 0) continue;
        u32 r = rider(i);
        if (rds16(rd32(r + R_PLAYER_DATA) + 100) >= 0) continue;
        u32 o = rider(j);
        for (int k = 0; k < 3; k++) {
            wr16(va + 2 * k, (u16)(rd32(r + 132 + 4 * k) - rd32(r + 220 + 4 * k)));
            wr16(vb + 2 * k, (u16)(rd32(o + 132 + 4 * k) - rd32(o + 220 + 4 * k)));
        }
        s32 a = (s32)CALL2(RATAN2, (u32)(s32)rds16(va), (u32)(s32)rds16(va + 4));
        s32 b = (s32)CALL2(RATAN2, (u32)(s32)rds16(vb), (u32)(s32)rds16(vb + 4));
        s32 diff = (s32)((u32)(a - b) << 20) >> 20;   /* écart des directions, -2048..2047 */
        if (diff > 0)
            for (int k = 0; k < 3; k++) wr16(vb + 2 * k, (u16)(0 - rd16(vb + 2 * k)));
        if (diff < 0) diff = -diff;
        s32 face = diff < 1025 ? diff : 2048 - diff;
        s32 force = face * 90 / 1024 + rds16(rd32(r + 3136) + 10);
        if (force < 0) force = 0;
        if (force > 90) force = 90;
        wr32(SBC2_BUMP_FORCE, (u32)force);
        CALL4(SBC2_RACER_BUMP, r, va, vb, 70);
        wr32(SBC2_BUMP_FORCE, 0);
        s32 h = (s32)CALL2(RATAN2, rd32(r + 18672), rd32(r + 18680));
        if (rds16(r + 3164) == 0) h = (s32)((u32)(h - 2048) << 20) >> 20;
        wr16(r + 474, (u16)h);
    }
    SP += 120;
}

/* 0x8005DC38 : image du joueur idx : affichage du rider, changement de caméra (bouton ou état), caméra, décor, fond,
 * particules, riders (others : dessiner aussi les autres, sauf ceux qu'on ne doit pas voir), repères des adversaires
 * hors de vue, sprites de la piste ; renvoie sbc2_fx_valid de la position du rider (-1 : fond dessiné) */
static u32 sbc2_draw_player_view(u32 ot, u32 idx, u32 a2, u32 a3) {
    u32 others = game_arg(4);
    SP -= 128;
    u32 r = rider((int)idx);
    u32 cam = rd32(r + R_CAMERA);
    u32 shift = rd32(SBC2_OT_SHIFT) + 3;
    s32 cmode = rds16(cam);
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 pd = rd32(r + R_PLAYER_DATA);
    s32 braking = rds32(r + 1848);
    u32 body = r + 40;
    s32 hide_rank = rds16(pd + 100) >= 0 ? rds16(pd + 88) + 2 : -1;   /* place des riders à ne pas montrer */
    CALL4(SBC2_DRAW_HUD_B, ot, r, a2, a3);
    if (a2 == a3 && a3 != 3) {
        int change = 0;                               /* demande de changement de caméra */
        if (rds16(r + 18702) != 0) {
            if (rds16(r + 18704) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else if (((rd32(r + 128) ^ rd32(r + 216)) & rd32(r + 128) & rd16(SBC2_CAM_BUTTONS)) != 0) {
            if (a3 == 0 && (u32)(cmode - 3) >= 2) change = braking == 0;     /* bouton appuyé */
        } else if (a3 == 5) {
            change = cmode == 1;
        } else if (rds16(r + 18704) != 0) {
            change = rds16(cam + 4) != cmode && braking == 0;
        } else if (braking != 0) {
            if (rd32(r + 1852) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else {
            change = rd32(r + 1852) != 0 && rds16(cam + 4) != cmode;
        }
        if (change && rds16(rd32(r + R_PLAYER_DATA) + 100) < 0) {
            CALL1(SBC2_CAMERA_NEXT, r);
            cmode = rds16(cam);
            CALL2(SBC2_SET_CAMERA_MODE, r, (u32)cmode);
        }
    }
    CALL2(SBC2_UPDATE_CAMERA, r, on);
    wr32(SP + 16, rd32(cam + 420));
    CALL4(SBC2_DRAW_SCENERY_FN, ot, cam, body + 4, 1);
    CALL1(GS_SET_VIEW, SBC2_VIEW_POINT);
    u32 fxv = CALL2(SBC2_FX_VALID, (u32)(s32)rds16(rd32(SBC2_COURSE) + 20), (u32)(s32)rds16(body + 20));
    if (fxv == (u32)-1)
        CALL3(SBC2_DRAW_SKY, ot, SCRATCHPAD + rd32(SBC2_SCRATCH_IDX) * 4, a3 == 3 ? 150 : (u32)-1);
    if (rd32(SBC2_SNOW_ON) != 0) {
        wr32(SP + 16, 1);
        wr32(SP + 20, SCRATCHPAD + rd32(SBC2_SCRATCH_IDX) * 4);
        if (cmode == 3 || cmode == 5) {
            wr32(SP + 24, 0);
            CALL4(SBC2_DRAW_SNOW, ot, 0, 0, 0);
        } else {
            wr32(SP + 24, a2 != a3);
            CALL4(SBC2_DRAW_SNOW, ot, rd32(body + 92) - rd32(body + 180), rd32(body + 96) - rd32(body + 184),
                  rd32(body + 100) - rd32(body + 188));
        }
    }
    for (u32 i = 0; i < N_RIDERS; i++) {
        u32 o = rider((int)i);
        if (rd32(o + 3276) == 0) continue;
        if (i == idx) {
            if (cmode == 1 && rds16(cam + 8) < 0 && braking == 0 && rds16(r + 18702) != 3) continue;   /* vue subjective */
            wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
        } else {
            if (others == 0) continue;
            if (hide_rank != -1) {
                u32 opd = rd32(o + R_PLAYER_DATA);
                if (rds16(opd + 100) >= 0 && rds16(opd + 88) == hide_rank) continue;
            }
            u32 rpd = rd32(r + R_PLAYER_DATA);
            if (rds16(rpd + 102) > 0 && rds16(rpd + 88) < rds16(rd32(o + R_PLAYER_DATA) + 88)) continue;
            for (int k = 0; k < 3; k++) wr32(o + 416 + 4 * k, rd32(o + 44 + 4 * k) - rd32(body + 4 + 4 * k));
        }
        CALL3(SBC2_PARTICLES_DRAW, ot, rd32(o + R_MODEL), o + 392);
        CALL3(SBC2_DRAW_OBJECTS, ot, o, i);
        if (a3 == 0 && i != idx && CALL4(SBC2_MARKER_HIDDEN, ot, o, shift, (u32)-32) == 0) {
            u32 slot = r + 2044 + 8 * (idx < i ? i - 1 : i);   /* une case par adversaire */
            s32 ang = (s32)CALL2(RATAN2, rd32(o + 132) - rd32(body + 92), rd32(o + 140) - rd32(body + 100));
            wr32(SP + 16, (u32)((s32)((rd32(cam + 280) - (u32)ang) << 20) >> 20));
            wr32(SP + 20, (u32)(s32)rds16(o + R_RANK));
            CALL4(SBC2_DRAW_MARKER, ot, slot, on, (u32)(s32)rds16(slot + 4));
        }
        wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
    }
    CALL2(SBC2_DRAW_TRACK_SPRITES, ot, r);
    SP += 128;
    return fxv;
}

static void sbc2_draw_player_view_(void) { V0 = sbc2_draw_player_view(A0, A1, A2, A3); }
/* 0x8005F5DC : classement des 8 joueurs (+88 de leurs données, recopié en +18724 des riders). Données du joueur :
 * +0 s16 segment, +96 / +98 s16 (écart pris en compte à segment égal), +100 s16 (< 0 : en course), +102 s16 ordre
 * d'arrivée (< 0 : pas arrivé). Les arrivés passent d'abord (par ordre d'arrivée), puis les autres par avancée sur
 * la piste, à égalité par +100 puis l'écart ; deux riders en course sur le même segment sont ensuite départagés par
 * l'angle de l'un vers l'autre comparé au sens du segment. Le joueur entend une annonce quand il gagne ou perd une
 * place. Les tableaux de travail (8 valeurs chacun) sont rangés comme sur la pile du jeu. */
static void sbc2_update_ranking(void) {
    s32 w[80];
#define SEG(p)   w[(p)]          /* segment */
#define RANK(p)  w[8 + (p)]      /* place */
#define SEGB(p)  w[16 + (p)]     /* segment (-2 : déjà classé) */
#define RUN(p)   w[24 + (p)]     /* +100 (-1 si négatif) */
#define FIN0(p)  w[32 + (p)]     /* +102 */
#define FIN(p)   w[40 + (p)]     /* +102 (20000 : déjà classé) */
#define GAP(p)   w[48 + (p)]     /* +96 - +98 */
#define ORDER(k) w[56 + (k)]     /* joueur à la place k + 1 */
#define OWNER(j) w[64 + (j)]     /* joueur du rider j */
#define DIST(p)  w[68 + (p)]     /* avancée sur la piste (511 si arrivé) */
    SP -= 368;
    for (int j = 0; j < 3; j++) OWNER(j) = rds32(SP + 272 + 4 * j);   /* laissé tel quel si aucun joueur n'est le sien */
    s32 old_rank = rds16(SBC2_PLAYER_DATA + 88);
    s32 track = rds16(rd32(SBC2_COURSE) + 20);
    for (int p = 0; p < 8; p++) {
        u32 pd = SBC2_PLAYER_DATA + 4744 * (u32)p;
        s32 seg = rds16(pd);
        RANK(p) = p + 1;
        SEG(p) = seg; SEGB(p) = seg;
        GAP(p) = rds16(pd + 96) - rds16(pd + 98);
        RUN(p) = rds16(pd + 100);
        FIN0(p) = FIN(p) = rds16(pd + 102);
        DIST(p) = FIN0(p) < 0 ? (s32)CALL2(SBC2_TRACK_DIST, (u32)track, (u32)SEG(p)) : 511;
        if (RUN(p) < 0) RUN(p) = -1;
        for (int j = 0; j < N_RIDERS; j++)
            if (rd32(rider(j) + R_PLAYER_DATA) == pd) OWNER(j) = p;
    }
    /* tri par sélection */
    for (int k = 0; k < 8; k++) {
        s32 best = -1, b_seg = -1, b_run = 10000, b_fin = 10000, b_gap = 10000, b_dist = -1;
        for (int p = 0; p < 8; p++) {
            if (FIN(p) >= 0) {                        /* arrivé */
                if (!(FIN(p) < b_fin)) continue;
                b_fin = FIN(p); best = p; b_dist = 511;
                b_seg = SEGB(p); b_run = RUN(p); b_gap = GAP(p);
            } else {
                if (!(b_dist < 256)) continue;
                if (b_dist < DIST(p)) {
                    best = p; b_dist = DIST(p);
                    b_seg = SEGB(p); b_run = RUN(p); b_gap = GAP(p);
                } else if (SEGB(p) == b_seg) {
                    if (RUN(p) < b_run) { b_gap = GAP(p); b_run = RUN(p); best = p; }
                    else if (RUN(p) < 0 && GAP(p) < b_gap) { b_run = RUN(p); b_gap = GAP(p); best = p; }
                }
            }
        }
        ORDER(k) = best;
        SEGB(best) = -2; RUN(best) = 20000; FIN(best) = 20000; GAP(best) = 20000; DIST(best) = -2;
    }
    for (int k = 0; k < 8; k++) RANK(ORDER(k)) = k + 1;
    /* deux riders en course sur le même segment */
    for (int a = 0; a < 8; a++)
        for (int b = 0; b < 8; b++) {
            if (a == b || SEG(a) != SEG(b) || FIN0(a) >= 0 || FIN0(b) >= 0) continue;
            u32 ra = 0, rb = 0;
            for (int j = 0; j < N_RIDERS; j++) {
                if (OWNER(j) == a) { if (rds16(rd32(rider(j) + R_PLAYER_DATA) + 100) < 0) ra = rider(j); }
                else if (OWNER(j) == b) { if (rds16(rd32(rider(j) + R_PLAYER_DATA) + 100) < 0) rb = rider(j); }
            }
            if (ra == 0 || rb == 0) continue;
            s32 seg = SEG(a);
            u32 cur = rd32(SBC2_COURSE_OBJS) + (u32)seg * 56;
            s32 next = seg;
            for (int k = 0; k < 3; k++) { s32 v = rds16(cur + 12 + 2 * k); if (next < v) next = v; }
            u32 ang = CALL2(RATAN2, rd32(rb + 132) - rd32(ra + 132), rd32(rb + 140) - rd32(ra + 140));
            u32 nxt = rd32(SBC2_COURSE_OBJS) + (u32)next * 56;
            u32 dir = CALL2(RATAN2, rd32(nxt) - rd32(cur), rd32(nxt + 8) - rd32(cur + 8));
            s32 d = (s32)((ang - dir) << 20) >> 20;
            s32 pa = RANK(a), pb = RANK(b);
            if ((u32)(d + 1024) < 2049 ? pa < pb : pb < pa) { RANK(a) = pb; RANK(b) = pa; }
        }
    for (int p = 0; p < 8; p++) {
        u32 pd = SBC2_PLAYER_DATA + 4744 * (u32)p;
        wr16(pd + 88, (u16)RANK(p));
        for (int j = 0; j < N_RIDERS; j++)
            if (rd32(rider(j) + R_PLAYER_DATA) == pd) wr16(rider(j) + R_RANK, (u16)RANK(p));
    }
    for (int p = 0; p < 8; p++) wr8(SBC2_RANK_ORDER + (u32)(RANK(p) - 1), (u8)p);
    /* annonce du changement de place du joueur */
    if (rds16(SBC2_PLAYER_DATA + 100) < 0) {
        if (CALL1(SBC2_VOICE_IS_OFF, 0x20000) == (u32)-1) {
            s32 rank = rds16(SBC2_PLAYER_DATA + 88);
            if (rank < old_rank && rds16(SBC2_RANK_VOICE_T) == 0) {
                CALL1(SBC2_PLAY_VOICE, (CALL0(RAND) & 1) ? 11 : 12);   /* place gagnée */
                wr16(SBC2_RANK_VOICE_T, 50);
            }
            if (old_rank < rank && rds16(SBC2_RANK_VOICE_T) == 0) {
                CALL1(SBC2_PLAY_VOICE, (CALL0(RAND) & 1) ? 23 : 24);   /* place perdue */
                wr16(SBC2_RANK_VOICE_T, 50);
            }
        }
        if (rds16(SBC2_RANK_VOICE_T) != 0) wr16(SBC2_RANK_VOICE_T, (u16)(rd16(SBC2_RANK_VOICE_T) - 1));
    }
    SP += 368;
#undef SEG
#undef RANK
#undef SEGB
#undef RUN
#undef FIN0
#undef FIN
#undef GAP
#undef ORDER
#undef OWNER
#undef DIST
}

/* 0x8005B2AC : prépare la course : compteurs, tables d'ordre, vues, fiches des 8 concurrents (personnage des
 * adversaires selon la manche), riders, classement, embranchements et tables du genre de course, voiles de fondu,
 * menu de pause, échelle de la vue */
static void sbc2_init_race(s32 kind, u32 a1, u32 fx_d, u32 snow) {
    u32 arg4 = game_arg(4);
    SP -= 408;
    u32 chars = SP + 32;                              /* copie de SBC2_OPP_CHARS sur la pile, comme le jeu */
    for (u32 k = 0; k < 320; k++) wr8(chars + k, rd8(SBC2_OPP_CHARS + k));
    s32 me = rds16(rd32(SBC2_COURSE));
    wr32(SBC2_RACE_FLAG50, 0);
    CALL2(SBC2_COUNTER_FN, 0, 0);
    wr32(SBC2_RACE_FLAG54, (u32)-1);
    CALL1(SBC2_SET_SETTING, 2);
    wr32(SBC2_SCRATCH_IDX, 0);
    CALL3(SBC2_OT_INIT, SBC2_GS_OT, rd32(SBC2_OT_TAGS), 11);
    CALL3(SBC2_OT_INIT, SBC2_GS_OT + 20, rd32(SBC2_OT_TAGS + 4), 11);
    CALL1(SBC2_SET_VIEWS, 0);
    s32 next = 0;
    for (u32 p = 0; p < 8; p++) {                     /* fiches des concurrents : le joueur, puis les autres */
        u32 id;
        s32 who;
        if (p == 0) {
            id = (u32)me;
            who = rds16(rd32(SBC2_STANDINGS) + (u32)me * 168 + 12);
        } else {
            if (next == me) next++;
            id = (u32)next++;
            who = rds16(chars + rd32(SBC2_RACER_SET) * 160 + rd32(rd32(SBC2_STANDINGS)) * 16 + 2 * (u32)next);
        }
        s32 pts = rds32(rd32(SBC2_STANDINGS) + id * 168 + 156);
        u32 pd = SBC2_PLAYER_DATA + 4744 * p;
        wr32(SP + 16, (u32)(pts / 40 + 270));
        wr32(SP + 20, pd + 128); wr32(SP + 24, pd + 896); wr32(SP + 28, pd + 3456);
        CALL4(SBC2_INIT_RACERS, pd, p, p == 0 ? id : ~id, (u32)who);
        if (p == 0) wr8(SBC2_PLAYER_DATA + 91, 128);
    }
    wr32(SBC2_RIDER_EXTRA0, rd32(SBC2_RIDER_EXTRA));
    for (int j = 0; j < N_RIDERS; j++) {              /* riders */
        wr32(SP + 16, j == 0 ? (u32)-1 : 1); wr32(SP + 20, arg4);
        CALL4(SBC2_RIDER_SETUP, rider(j), rd32(SBC2_RIDER_EXTRA + 4 * (u32)j), a1, 6);
        CALL4(SBC2_RIDER_TAKE, rider(j), SBC2_PLAYER_DATA + 4744 * (u32)j, 0, 0);
    }
    wr32(SBC2_PLACE_BOOST, SBC2_BOOST_TABLES + (rd32(SBC2_RACER_SET) != 0 ? 16 : 0));
    CALL0(SBC2_UPDATE_RANKING_FN);
    CALL0(SBC2_RANK_AHEAD);
    CALL0(SBC2_RACE_FAST_FORWARD);
    for (int j = 0; j < N_RIDERS; j++) {
        s16 n = (s16)rd16(rd32(rider(j) + R_PLAYER_DATA) + 88);
        CALL3(SBC2_PLACE_AT_START, rider(j), (u32)kind, n % 2 == 0 ? 1 : (u32)-1);
    }
    switch (kind) {                                   /* embranchements de la piste */
    case 5: wr32(SBC2_SEG_LINKS, SBC2_LINKS_A); wr32(SBC2_SEG_LINKS_N, 3); break;
    case 8: wr32(SBC2_SEG_LINKS, SBC2_LINKS_B); wr32(SBC2_SEG_LINKS_N, 3); break;
    case 6: wr32(SBC2_SEG_LINKS, SBC2_LINKS_C); wr32(SBC2_SEG_LINKS_N, 3); break;
    case 0: wr32(SBC2_SEG_LINKS, SBC2_LINKS_D); wr32(SBC2_SEG_LINKS_N, 2); break;
    case 9: wr32(SBC2_SEG_LINKS, SBC2_LINKS_E); wr32(SBC2_SEG_LINKS_N, 11); break;
    default: break;
    }
    u32 kt = SBC2_KIND_TABLE + (u32)kind * 60;
    wr32(SBC2_KIND_ENTRY, kt);
    for (int k = 0; k < 10; k++) wr16(kt + 6 * (u32)k + 4, rds16(kt + 6 * (u32)k) >= 0 ? (u16)-1 : 0);
    wr32(SBC2_RACE_FLAG00, (u32)-1);
    static const u32 flag[2] = { SBC2_FADE_FLAG0, SBC2_FADE_FLAG1 };
    for (u32 n = 0; n < 2; n++) {                     /* deux voiles noirs semi-transparents plein écran */
        s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
        u32 t = SBC2_FADE_TILE + 16 * n;
        wr8(flag[n], 0);
        wr8(t + 3, 3); wr8(t + 4, 0); wr8(t + 5, 0); wr8(t + 6, 0); wr8(t + 7, 0x62);
        wr16(t + 8, (u16)(-w / 2)); wr16(t + 10, (u16)(-h / 2)); wr16(t + 12, (u16)w); wr16(t + 14, (u16)h);
        u32 tp = CALL4(GET_TPAGE, 0, n + 1, 0, 0);
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, SBC2_FADE_MODE + 12 * n, 0, 0, tp & 0xffff);
    }
    for (int i = 0; i < 6; i++) wr32(SBC2_PAUSE_MENU + 4 * (u32)i, 0);
    wr32(SBC2_PAUSE_MENU + 8, S_CONTINUE);
    wr32(SBC2_PAUSE_MENU + 20, S_EXIT);
    wr32(SBC2_PAUSE_MENU + 12, S_RETIRE);
    wr16(SBC2_SHOW_FX_D, (u16)fx_d);
    wr32(SBC2_SNOW_ON, snow);
    wr32(SBC2_PLACE_ARG, kind == 2 ? 6 : kind == 8 ? 10 : 12);
    u16 sc = (u16)(4096 >> (rd32(SBC2_OT_SHIFT) & 31));
    wr16(SBC2_VIEW_POINT, 4096); wr16(SBC2_VIEW_POINT + 2, 4096); wr16(SBC2_VIEW_POINT + 4, 4096);
    wr16(SBC2_VIEW_POINT + 8, sc); wr16(SBC2_VIEW_POINT + 10, sc); wr16(SBC2_VIEW_POINT + 12, sc);
    for (int i = 0; i < 5; i++) wr32(SBC2_GATE_VALUE + 4 * (u32)i, 0);   /* et le mot qui suit */
    SP += 408;
    P->cpu.r[1] = 0x80090000u;                        /* at : laissé par les derniers accès du jeu (lui at, 0x8009) */
}

static void sbc2_init_race_(void) { sbc2_init_race((s32)A0, A1, A2, A3); }
static void sbc2_update_ranking_(void) { sbc2_update_ranking(); }
static void sbc2_racerCollisions_(void) { sbc2_racerCollisions(); }
static void sbc2_alloc_race_(void)   { V0 = sbc2_alloc_race(); }
static void sbc2_draw_scenery_(void) { sbc2_draw_scenery(A0, A1, A2, A3); }
static void sbc2_draw_scene_obj_(void) {
    sbc2_draw_scene_obj(A0, A1, A2, A3, (s32)game_arg(4), (s32)game_arg(5), (s32)game_arg(6), (s32)game_arg(7),
                        (s32)game_arg(8));
}
static void sbc2_draw_hud_a_(void)   { sbc2_draw_hud_a(A0, A1, A2, A3); }
static void sbc2_draw_hud_b_(void)   { sbc2_draw_hud_b(A0, A1, A2, A3); }
static void sbc2_player_rank_(void)  { V0 = sbc2_player_rank(); }
static void sbc2_free_race_(void)    { sbc2_free_race(); }
static void sbc2_draw_shadows_(void) { sbc2_draw_shadows((s32)A0, A1); }
static void sbc2_gates_update_(void) { V0 = sbc2_gates_update(A0, A1); }

const GameFn game_sbc2_a[] = {
    { 0x8005F5C4,   6, 0xFE5EB600, sbc2_player_rank_,  "sbc2_player_rank",  OUT_V0, 6 },
    { 0x8005BCB4,  50, 0x0B2DD8F0, sbc2_free_race_,    "sbc2_free_race",    0,      567 },
    { 0x8005FFF4,  53, 0x71442450, sbc2_draw_shadows_, "sbc2_draw_shadows", 0,      722 },
    { 0x80060594, 109, 0xA8BB4ACD, sbc2_gates_update_, "sbc2_gates_update", OUT_V0, 101 },
    { 0x8005BA40, 157, 0x8870E549, sbc2_alloc_race_,   "sbc2_alloc_race",   OUT_V0, 142641 },
    { 0x8005E354,  92, 0x516D4039, sbc2_draw_scenery_, "sbc2_draw_scenery", 0,      200260 },
    { 0x8005F4D8,  59, 0x829C09B9, sbc2_draw_hud_a_,   "sbc2_draw_hud_a",   0,      2059 },
    { 0x8005F254, 161, 0x88E94E70, sbc2_draw_hud_b_,   "sbc2_draw_hud_b",   0,      8529 },
    { 0x8005E4C4, 464, 0x36C102A5, sbc2_draw_scene_obj_, "sbc2_draw_scene_obj", 0, 35800 },
    { 0x8005FC98, 215, 0x543AA143, sbc2_racerCollisions_, "sbc2_racerCollisions", 0, 273 },
    { 0x8005DC38, 366, 0xB5545537, sbc2_draw_player_view_, "sbc2_draw_player_view", OUT_V0, 276000 },
    { 0x8005F5DC, 431, 0x16ED6818, sbc2_update_ranking_, "sbc2_update_ranking", 0, 4498 },
    { 0x8005B2AC, 485, 0x2C9171DF, sbc2_init_race_,      "sbc2_init_race",      0, 1625520 },
    { 0 } };
