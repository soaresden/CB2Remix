/* Overlay de la course du Half Pipe (HP.BIN, chargé à 0x8005AEA8), première moitié : préparation et fin de la
 * course, caméra du rider, physique (pesanteur, vitesse, pente, saut), classement, sons de glisse et de pause.
 *
 * Beaucoup de ces fonctions ont le même code que celles de SBC1 / BP / FREE (sbc1_a.c, bp_de_sbc1_a.c, free_a.c…),
 * mais le bloc du rider de HP est plus grand, ce qui empêche la copie automatique :
 *   - jusqu'à +2056 : mêmes champs que SBC1 (+40 / +304 sol, +60 s16 segment, +148 s16 segment de la piste,
 *     +150 s16 état, +474 s16 cap, +1752 caméra, +1756 caractéristiques, +1844 état de la chute…) ;
 *   - de +2104 à ~+3600 (figures, planche, sens…) : décalés de 172 octets (SBC1 +3120 -> HP +3292, +3148 -> +3320,
 *     +3156 -> +3328, +3160 -> +3332, +3240 -> +3412, +3256 -> +3428) ;
 *   - à partir de +18640 (poussée, vitesse, modèle, données du joueur) : décalés de 2408 octets (SBC1 +18640 ->
 *     HP +21048, +18656 -> +21064, +18700 -> +21108, +18712 -> +21120).
 * Les fonctions qui appellent gardent le cadre de pile du code d'origine (SP abaissé d'autant dès l'entrée) :
 * certaines appelées lisent des mots de pile jamais écrits. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) (SDK) : racine carrée en virgule fixe à 12 bits */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) : distance de projection */
#define MALLOC              0x8001F270u   /* réserve n octets dans le tas du jeu (0 si plein) */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define MEMSET              0x80044D20u   /* memset(p, c, n) */
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_GET_LWS          0x8003053Cu   /* GsGetLws(coord, lw, ls) */
#define GS_SORT_OBJECT4     0x80031414u   /* GsSortObject4(objet, ot, décalage) */
#define GS_SET_VIEW         0x8003085Cu   /* pose la vue de la caméra (libgs) */
#define GS_SET_REF_VIEW2    0x80030984u   /* GsSetRefView2(v) : vue {vp xyz, vr xyz, rz, super} */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define VSYNC               0x8003BE30u   /* VSync(mode) : n > 1 attend n VBlank */
#define RESET_GRAPH         0x800293F8u   /* ResetGraph(mode) */
#define DRAW_OTAG           0x80029EB8u   /* DrawOTag(ot) */
#define GS_SORT_CLEAR       0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_SET_OFFSET       0x8002E3FCu   /* GsSetOffset(x, y) */
#define GS_SET_CLIP         0x8002E4F4u   /* GsSetClip(rect) */
#define GS_SWAP_DISP_BUFF   0x8002E574u   /* GsSwapDispBuff() */
#define SNDQ_UPDATE         0x800167D4u   /* sndq_update (main_a.c) : file des sons de la voix 17 */
#define CMDQ_PROCESS        0x80016B78u   /* cmdq_process (main_a.c) : lance les sons de la file CMDQ */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) */
#define GS_INIT_COORD2      0x8002E628u   /* libgs GsInitCoordinate2(super, coord) */
#define GS_SET_REF_VIEW2B   0x8002F830u   /* libgs : pose la vue GsRVIEW2 (autre variante que GS_SET_REF_VIEW2) */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_DRAW_MODE       0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
#define SNDQ_CLEAR          0x80016730u   /* sndq_clear (main_a.c) : vide la file des sons */
#define CMDQ_CLEAR          0x80016890u   /* cmdq_clear (main_a.c) : vide la file des commandes de son */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define RIDER_FLIPPED       0x80010CE4u   /* s16 par personnage (exe) : texture à retourner en miroir */

/* ---- fonctions de l'overlay ---- */
#define HP_INIT_RACE        0x8005B284u   /* hp_init_race (ce fichier) */
#define HP_INIT_RIDER       0x8005F544u   /* hp_init_rider (ce fichier) */
#define HP_CAMERA_FILTER    0x8006022Cu   /* hp_camera_filter (ce fichier) */
#define HP_RIDER_SETUP      0x80063FB8u   /* hp_rider_setup (ce fichier) */
#define HP_INIT_RACERS      0x80063A70u   /* hp_initRacers : joueur (données, numéro, personnage, tenue…) */
#define HP_COUNTER_FN       0x8005BB8Cu   /* hp_counter (hp_de_sbc1_a.c) */
#define HP_SET_SETTING_FN   0x8005BC2Cu   /* hp_set_setting (hp_de_sbc1_a.c) */
#define HP_SET_VIEWS        0x8005BDFCu   /* hp_set_views (hp_de_sbc1_a.c) */
#define HP_OT_INIT          0x80063560u   /* prépare un GsOT (ot, tableau, précision 11) (hp_ringInit, hp_de_sbc1_b.c) */
#define HP_RESET_RECORD     0x800632D0u   /* hp_resetRecord (hp_de_sbc1_b.c) */
#define HP_SETUP_LIGHTS     0x80063318u   /* hp_setupLights */
#define HP_SET_LIGHTS       0x80090BDCu   /* hp_set_lights (hp_de_sbc1_d.c) */
#define HP_INIT_OBJECTS     0x80064748u   /* objets du décor de la piste (gestionnaire, liste, second, variante) */
#define HP_RECORD_INIT      0x80074B20u   /* enregistrement du rider (rider, paramètres, 0) */
#define HP_COL_RESET        0x8007093Cu   /* hp_col_reset (hp_de_sbc1_c.c) */
#define HP_RUN_RESET        0x80065070u   /* hp_run_reset (hp_b.c) */
#define HP_INIT_SHADOW_PRIM 0x8006A9DCu   /* hp_initShadowPrim (hp_de_sbc1_b.c) */
#define HP_MENU_CURSOR_CLEAR 0x80073F90u  /* hp_menu_cursor_clear (hp_de_sbc1_c.c) */
#define HP_PLAYER_SELECT    0x80074A78u   /* hp_player_select (hp_de_sbc1_c.c) */
#define HP_PADS_CLEAR       0x80075718u   /* hp_pads_clear (hp_de_sbc1_c.c) */
#define HP_CLUT_RESTORE     0x800804DCu   /* hp_clut_restore (hp_b.c) */
#define HP_INIT_EXTRA       0x80080654u   /* objet particulier des pistes 3 et 4 (modèle, piste, déjà fait, miroir) */
#define HP_FX_QUADS_INIT    0x8007F65Cu   /* hp_fx_quads_init (hp_de_sbc1_c.c) */
#define HP_SET_GHOST        0x80080E14u   /* hp_set_ghost (hp_de_free_d.c) */
#define HP_PARTICLES_NEW    0x80079CA8u   /* hp_particles_new (n, nom de modèle ou 0) : traînée de particules */
#define HP_DOME_INIT        0x80078924u   /* hp_dome_init (r, v, b, paramètre ; 1 mot de pile) : dôme du ciel */
#define HP_RESET_OBJECTS    0x8005E9F0u   /* hp_reset_objects (ce fichier) */
#define HP_DRAW_OBJECTS     0x8005E410u   /* hp_draw_objects (ce fichier) */
#define HP_RIDER_FX         0x8005ED34u   /* hp_rider_fx (ce fichier) */
#define HP_RIDER_FX2        0x8005EB4Cu   /* hp_rider_fx2 (ce fichier) */
#define HP_DRAW_PLAYER_VIEW 0x8005D67Cu   /* hp_draw_player_view (ce fichier) */
#define HP_SET_CAMERA_MODE  0x8005FF48u   /* hp_set_camera_mode (ce fichier) */
#define HP_UPDATE_CAMERA    0x800613C4u   /* hp_update_camera (ce fichier) */
#define HP_RESET_RIDER      0x80063E7Cu   /* hp_resetRider (ce fichier) */
#define HP_CAMERA_FOLLOW    0x80060A48u   /* caméra qui suit le rider (rider, distance, actif) */
#define HP_CAMERA_FIRST     0x8006041Cu   /* caméra subjective (rider, valeur gardée +400, actif) */
#define HP_CAMERA_IDLE      0x8006119Cu   /* caméra quand le rider n'est pas en course (+21120 : +100 >= 0) */
#define HP_CAMERA_ORBIT     0x80080E88u   /* caméra du mode 5 (rider) ; renvoie le résultat de la caméra */
#define HP_CAMERA_NEXT      0x8005FEDCu   /* passe au mode de caméra suivant */
#define HP_INIT_CAMERA      0x8005FDBCu   /* hp_init_camera (hp_de_sbc1_a.c) */
#define HP_ATTACH_CAMERA    0x8005F95Cu   /* hp_attach_camera (hp_de_sbc1_a.c) */
#define HP_DRAW_SCENERY     0x8005DBF4u   /* hp_draw_scenery (hp_de_sbc1_a.c) */
#define HP_FX_VALID         0x8005DB50u   /* hp_fx_valid (hp_de_sbc1_a.c) */
#define HP_DRAW_TRACK_SPRITES 0x8005E784u /* hp_draw_track_sprites (hp_de_sbc1_a.c) */
#define HP_SORT_BG_TILE     0x8005DA90u   /* TILE de fond (ot, 0, rect, r, g, b) dans la dernière entrée de la table */
#define HP_DRAW_SKY         0x80078B50u   /* hp_draw_sky : fond (ot, mot du scratchpad, hauteur ou -1) */
#define HP_DRAW_SNOW        0x80079828u   /* particules (ot, vitesse x, y, z ; 3 arguments sur la pile) */
#define HP_TEXTURE_SCROLL   0x800803ACu   /* hp_texture_scroll : textures qui défilent */
#define HP_DRAW_RIDER_PARTS 0x8006AD8Cu   /* trie les morceaux du rider (ot, rider, décalage) */
#define HP_SEG_INFO         0x800650C0u
#define HP_RIDER_START      0x80063588u
#define HP_RIDER_PLACE      0x8006390Cu   /* place le rider sur la piste (rider, piste, sens) */
#define HP_RIDER_PLACE_AT   0x80068FECu   /* place le rider à un point donné */
#define HP_SEG_START        0x8007ECD8u   /* point et cap de départ d'un segment ; renvoie le cap */
#define HP_PARTICLES_RESET  0x8007A76Cu   /* hp_particles_reset (traînée de particules du rider) */
#define HP_ROTATE_VECTOR    0x800900E8u   /* hp_rotate_vector : tourne un vecteur s16 par la matrice du rider */
/* effets et indications du rider (traînées, annonces, icônes…) : rôle exact à préciser */
#define HP_FX_BD28          0x8006BD28u   /* hp_sort_start_banner (hp_b.c) */
#define HP_FX_BDBC          0x8006BDBCu   /* hp_drawPrimsE078 (hp_de_sbc2_c.c) */
#define HP_FX_BE0C          0x8006BE0Cu   /* hp_drawPrims1D14 (hp_de_sbc2_c.c) */
#define HP_FX_AC4C          0x8006AC4Cu
#define HP_FX_ACA4          0x8006ACA4u   /* effet supplémentaire des sous-modes 6 et 7 */
#define HP_FX_AD24          0x8006AD24u
#define HP_FX_B694          0x8006B694u
#define HP_FX_C424          0x8006C424u
#define HP_ANIM_ICON        0x8006C394u   /* hp_animIcon (hp_de_sbc2_c.c) */
#define HP_SORT_BANNER      0x8006BE48u   /* hp_sort_banner (hp_b.c) */
#define HP_DRAW_LAP_TIMES   0x8006C0A8u   /* temps des tours du rider (ot, temps, tour, …) */
#define HP_SLIDE_SOUND      0x8007DD3Cu   /* son de la glisse (hp_slide_sound) */
#define HP_TRACK_DIST       0x8007D75Cu   /* distance parcourue sur la piste (piste, segment) */
#define HP_GROUND_HIT       0x8006F908u   /* sol sous un point (sol, &résultat) */
#define HP_GROUND_SLOPE     0x8006FF70u   /* pente du sol dans une direction (sol, angle) */
#define HP_FREE_PTR         0x8007A7F4u   /* rend un bloc au tas (simple relais de HEAP_FREE) */
#define HP_FREE_FX_BUF      0x80079734u   /* rend le tampon des effets */

/* ---- variables de l'overlay ---- */
#define HP_COURSE           0x8009BE9Cu   /* u32 : description de la course (+20 s16 piste, +22 s16 plage du CD) */
#define HP_RIDERS           0x8009BC58u   /* u32[] : riders (le 1er : joueur) */
#define HP_RIDER_EXTRA      0x80099874u   /* u32[] : bloc annexe de chaque rider */
#define HP_OT_TAGS          0x8009AB2Cu   /* 2 x u32 : tableaux des tables d'ordre */
#define HP_PLACED           0x8009AB4Cu   /* u32 : tableau des objets affichés (réservé au tas) */
#define HP_COURSE_OBJS      0x8009BC38u   /* u32 : table des segments (56 octets : +0 x, +8 z, +12 3 x s16 suivants) */
#define HP_GRAVITY_A        0x80091D70u   /* s32 : pesanteur en l'air au-delà de 0xA000 de vitesse verticale */
#define HP_GRAVITY_B        0x80091D74u   /* s32 : pesanteur ordinaire */
#define HP_GRAVITY_C        0x80091D78u   /* s32 : pesanteur des états 1 et 2 */
#define HP_JUMP_FORCE       0x80091D7Cu   /* s32 : force du saut (multipliée par celle de la planche) */
#define HP_JUMP_FORCE_SMALL 0x80091D80u   /* s32 : force du petit saut */
#define HP_TRACK_INFO       0x8009ABC4u   /* u32 : description de la piste (+8 nombre de segments) */
#define HP_RACE_INFO        0x8009ABC8u   /* u32 : description de la course (+4 u16 nombre de …) */
#define HP_SEG_BUF          0x8009BC54u   /* u32 : tampon réservé : 16 octets par segment de piste */
#define HP_SEG_BUF2         0x8009BE58u   /* u32 : tampon réservé : 80 octets par élément de HP_RACE_INFO */
#define HP_OT_SHIFT         0x8009374Cu   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define HP_SCRATCH_IDX      0x80093750u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define HP_TRACK_COLORS     0x80093B54u   /* 8 octets par piste : couleur du fond (r, v, b), puis du dôme du ciel (+4) */
#define HP_MIRROR           0x80093D78u   /* s16/s32 : -1 si la piste est en miroir (HP_FX_PARAM) */
#define HP_CAM_BUTTONS      0x80099838u   /* u16 : boutons qui changent la caméra */
#define HP_VIEW_POINT       0x80099850u   /* vue de la caméra passée à GS_SET_VIEW */
#define HP_RIDER_SCALE      0x80099860u   /* u32[] : échelle du modèle de chaque rider (4096 = 1) */
#define HP_MODE             0x80099864u   /* s32 : sous-mode de la course (6 ou 7 : effet supplémentaire) */
#define HP_RACE_STATE       0x80099868u   /* s32 : état de la course (5 : course finie) */
#define HP_SETTING          0x80099870u   /* s32 : nombre de VBlank par image (VSync de fin d'image) */
#define HP_VIEW             0x8009AB34u   /* s16 : x, y du centre de la vue, puis RECT de découpe (+4) */
#define HP_SHOW_FX_D        0x8009AB50u   /* s16 : effet B694 affiché */
#define HP_TRACK_COPY16     0x8009AB5Cu   /* s16 : piste (copie, sert à la couleur du fond) */
#define HP_SNOW_ON          0x8009AB98u   /* u32 : particules affichées */
#define HP_LAP_TIMES_P1     0x8009AB9Cu   /* u32[] : temps aux tours du rider classé premier */
#define HP_PLAYER_AUX_CUR   0x8009BC30u   /* u32 : entrée de PLAYER_AUX du joueur (temps de référence par tour) */
#define HP_LAP_SPLIT        0x8009BC50u   /* u32 : table des temps intermédiaires par tour */
#define HP_CUR_OT           0x8009BE4Cu   /* u32 : GsOT de l'image en cours */
#define S_CONTINUE          0x80091C54u   /* textes du menu de pause : « Continue » */
#define S_EXIT              0x80091C60u   /* « Exit » */
#define S_RESTART           0x80091C68u   /* « Restart » */
#define S_SELECT            0x80091C70u   /* « Select » */
#define S_PPT               0x80091C78u   /* nom de modèle de 3 lettres (piste 6) */
#define HP_START_OFS_X      0x80091EECu   /* s32[16][3] : décalage x du point de départ (piste, variante) */
#define HP_START_OFS_Z      0x80091FACu   /* s32[16][3] : décalage z */
#define HP_KIND_TABLE       0x80093754u   /* 60 octets par genre de course : 10 x { s16, s16, s16 drapeau } */
#define HP_TRACK_SKY_PARAM  0x80093BD4u   /* 2 x s16 par piste : paramètres du dôme du ciel */
#define HP_START_SLOTS      0x80093C8Cu   /* réglages de la planche du rider (16 octets) */
#define HP_EXTRA_DONE       0x80093D0Cu   /* s32 : objet particulier déjà préparé */
#define HP_KEYMAP           0x80099830u   /* u16[] : masque de boutons de chaque commande du rider */
#define HP_RACE_FLAG_986C   0x8009986Cu   /* s32 : remis à 0 au début de la course */
#define HP_RIDER_EXTRA0     0x80099878u   /* copie de HP_RIDER_EXTRA[0] */
#define HP_PLAYER_DATA      0x8009987Cu   /* 4744 octets par joueur (+3 u8 personnage, +91…) ; +128, +896, +3456 : blocs
                                             passés au rider (+500, +504, +508) */
#define HP_GS_OT            0x8009AB04u   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define HP_KIND_ENTRY       0x8009AB54u   /* u32 : entrée de HP_KIND_TABLE de la course */
#define HP_RACE_FLAG44      0x8009AB58u   /* s32 : -1 au début de la course */
#define HP_FADE_TILE        0x8009AB60u   /* 2 x TILE (16 octets) semi-transparents plein écran */
#define HP_FADE_MODE        0x8009AB80u   /* 2 x DR_MODE (12 octets) */
#define HP_TRACK_DOBJ       0x8009ABE0u   /* GsDOBJ2 du décor */
#define HP_TRACK_COORD      0x8009ABF0u   /* GsCOORDINATE2 du décor */
#define HP_EXTRA_MODEL      0x8009AC40u   /* u32 : modèle particulier des pistes 3 et 4 */
#define HP_FLAG_BC5C        0x8009BC5Cu   /* s16 : remis à 0 à la préparation de la course */
#define HP_RACE_OPTIONS     0x8009BE90u   /* u32 : options de la course (+0, +2 : s16) */
#define HP_LIGHTS           0x8009BE18u   /* 3 x 16 octets : lumières */
#define HP_COL_MODE_A       0x8009BE60u   /* dépend de la course */
#define HP_COL_MODE_B       0x8009BE70u
#define HP_PLACE_ARG        0x8009BEA4u   /* u32 : argument de l'affichage du décor (18 ici) */
#define HP_PAUSE_MENU       0x8009C028u   /* 6 mots : textes du menu de pause */
#define HP_CAM_FLAG         0x8009C040u   /* s32 : remis à 0 avec la caméra */

/* ---- champs du rider (HP) ---- */
#define R_REVERSED          3320          /* s16 : sens inversé */
#define R_BOARD_PITCH       3412          /* s16 : angle de la planche (tangage), +3414 cap vu, +3416 */
#define R_LAP               3418          /* s16 : tour en cours */
#define R_LAP_DONE          3420          /* s16 : dernier tour noté */
#define R_NAME              3432          /* char[4] : nom du rider (« USER »…) ; nul : rider pas affiché */
#define R_LAP_TIMES         6000          /* u32[] : temps aux tours */
#define R_SPEED_MAX         21080         /* s32 : vitesse de départ */
#define R_CAM_REQ           21094         /* s16 : demande de caméra (+21096 : second drapeau) */
#define R_PLAYER            21120         /* u32 : données du joueur (+100 s16 : < 0 en course) */
#define GSOT_ORG            4             /* GsOT : +4 début de la table */
#define R_STATE             150           /* s16 : état (0 au sol) */
#define R_GROUND_SEL        328           /* u32 : sol utilisé (0 : +40, sinon +304) */
#define R_HEADING           474           /* s16 : cap */
#define R_CAMERA            1752          /* u32 : caméra du rider */
#define R_BOARD             3292          /* u32 : réglages de la planche (+0 force du saut, +14 s16 pourcentage) */
#define R_SLOW              3328          /* s32 : ralentissement (> 0 : pesanteur réduite, < 0 : plafond réduit) */
#define R_OBJ_COUNT         3332          /* u32 : compteur remis à zéro avec les objets */
#define R_FRAME             3428          /* s32 : compteur d'images (moyenne glissante de la pente) */
#define R_PUSH              21048         /* s32[3] : poussée x, y, z de l'image */
#define R_SPEED_X           21064         /* s32 : vitesse x (+21068 y, +21072 z) */
#define R_SPEED_Y           21068
#define R_SPEED_Z           21072
#define R_BRAKE             21084         /* s32 : force du freinage */
#define R_TRAIL             21108         /* u32 : traînée de particules */
#define R_PLACE             21116         /* s16 : place au classement */
#define R_CAM_FLAGS         21118         /* s8 : < 1 : la projection suit le mode de la caméra */

#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

static s32 course_track(void) { return rds16(rd32(HP_COURSE) + 20); }

/* ================================================================== début et fin de la course */

/* 0x8005BA30 : fin de la course : rend au tas la traînée, le bloc annexe et le rider du joueur, les deux tableaux
 * des tables d'ordre, le tableau des objets affichés et le tampon des effets */
static void hp_free_race(void) {
    SP -= 32;
    CALL1(HP_FREE_PTR, rd32(rd32(HP_RIDERS) + R_TRAIL));
    CALL1(HEAP_FREE, rd32(HP_RIDER_EXTRA));
    CALL1(HEAP_FREE, rd32(HP_RIDERS));
    CALL1(HEAP_FREE, rd32(HP_OT_TAGS));
    CALL1(HEAP_FREE, rd32(HP_OT_TAGS + 4));
    CALL1(HEAP_FREE, rd32(HP_PLACED));
    CALL0(HP_FREE_FX_BUF);
    SP += 32;
}

/* 0x80063220 : réserve les deux tampons de la piste ; renvoie -1 si tout est réservé, 0 sinon */
static u32 hp_allocTrackBuffers(void) {
    u32 nseg = rd32(rd32(HP_TRACK_INFO) + 8);
    u32 n = rd16(rd32(HP_RACE_INFO) + 4);
    u32 p = CALL1(MALLOC, nseg << 4);
    wr32(HP_SEG_BUF, p);
    if (!p) return 0;
    p = CALL1(MALLOC, n * 80);
    wr32(HP_SEG_BUF2, p);
    return p ? (u32)-1 : 0;
}

/* 0x80063298 : rend les deux tampons de la piste */
static void hp_free_track_bufs(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(HP_SEG_BUF));
    CALL1(HEAP_FREE, rd32(HP_SEG_BUF2));
    SP += 24;
}

/* Non faites (pause) : 0x8005FCF8 (coupe les sons, met la musique du CD en pause, éteint les voix) et 0x8005FD30
 * (rend les sons, reprend la plage du CD de la course) : elles attendent la réponse du lecteur de CD (CdControl),
 * tous leurs appels sont « trop longs » à vérifier.
 * Non faites non plus : 0x8005AEAC (entrée de l'overlay), 0x8005BFF0 (boucle principale, 1 329 mots), 0x80062548
 * (boucle de la course, ne revient qu'à la fin), 0x80064DCC (attend la fin d'une lecture du CD et le VSync en lisant
 * la RAM) et 0x80064CAC (annonce vocale, appelle cette attente). */

/* ================================================================== objets, son, classement */

/* 0x8005E9F0 : vide la liste des objets d'un décor (attribut de chaque objet, compteurs +392 et +3332) */
static void hp_reset_objects(u32 o) {
    u32 obj = rd32(o + 484);
    s32 n = rds32(o + 488);
    wr32(o + 392, 0);
    wr32(o + R_OBJ_COUNT, 0);
    for (s32 i = 0; i < n; i++, obj += 24) wr32(rd32(obj + 4), 0);
}

/* 0x8005EA30 : son de glisse du rider r à la vitesse a1 : angle de la planche par rapport à la trajectoire, au sol
 * ou non, sorte de neige (forcée à 4 sur certaines pistes) */
static void hp_rider_slide_sound(u32 r, u32 a1) {
    SP -= 48;
    s32 hidden = rds16(r + R_STATE) == 0 ? -1 : 0;
    s32 style = rds16(r + 1838);
    u32 extra = rd32(r + 1828);
    u32 ang = CALL2(RATAN2, 0u - rd32(r + R_SPEED_X), 0u - rd32(r + R_SPEED_Z)) - (u32)(s32)rds16(r + R_HEADING);
    s32 rel = (s32)(ang << 20) >> 20;                 /* angle sur 12 bits signés */
    s32 track = course_track();
    if ((track == 3 || track == 5 || track == 9) && rds32(r + R_GROUND_SEL) == -1 && hidden == -1) style = 4;
    if ((u32)rd16(rd32(r + R_CAMERA)) - 3 < 2) hidden = 0;
    wr32(SP + 16, extra);
    CALL4(HP_SLIDE_SOUND, a1, (u32)(s32)(s16)rel, (u32)hidden, (u32)style);
    SP += 48;
}

/* 0x8005EE10 : classement des riders (+21116) : par distance parcourue sur la piste, et à segment égal par l'angle
 * de l'un vers l'autre comparé au sens du segment ; un seul rider ici. Écrit sur un tableau de 3 mots par rider
 * décalés d'un mot (segment, place, distance), comme dans le jeu. */
static void hp_update_ranking(void) {
    enum { N = 1 };
    s32 track = course_track();
    SP -= 96;
    u32 t = SP + 16;
    for (int i = 0; i < N; i++) {
        u32 r = rd32(HP_RIDERS + 4 * i), e = t + 4 * i;
        wr32(e + 4, (u32)(i + 1));
        wr32(e, (u32)(s32)rds16(r + 148));
        wr32(e + 8, CALL2(HP_TRACK_DIST, (u32)track, (u32)(s32)rds16(rd32(HP_RIDERS + 4 * i) + 148)));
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
            u32 objs = rd32(HP_COURSE_OBJS);
            u32 cur = objs + (u32)seg * 56;
            s32 next = seg;
            for (int k = 0; k < 3; k++) { s32 v = rds16(cur + 12 + 2 * k); if (next < v) next = v; }
            u32 ri = rd32(HP_RIDERS + 4 * i), rj = rd32(HP_RIDERS + 4 * j);
            u32 a = CALL2(RATAN2, rd32(rj + 132) - rd32(ri + 132), rd32(rj + 140) - rd32(ri + 140));
            u32 nxt = rd32(HP_COURSE_OBJS) + (u32)next * 56;
            u32 b = CALL2(RATAN2, rd32(nxt) - rd32(cur), rd32(nxt + 8) - rd32(cur + 8));
            s32 d = (s32)((a - b) << 20) >> 20;
            pi = rds32(ei + 4); pj = rds32(ej + 4);
            if ((u32)(d + 1024) < 2049 ? pi < pj : pj < pi) { wr32(ei + 4, (u32)pj); wr32(ej + 4, (u32)pi); }
        }
    for (int i = 0; i < N; i++) wr16(rd32(HP_RIDERS + 4 * i) + R_PLACE, (u16)rd32(t + 4 * i + 4));
    SP += 96;
}

/* ================================================================== caméra */

/* 0x8005FF48 : change le mode de la caméra du rider r (0 à 6 : distance de projection, recul, hauteur…) ; la
 * projection n'est reposée que si +21118 < 1 */
static void hp_set_camera_mode(u32 r, u32 mode) {
    u32 c = rd32(r + R_CAMERA);
    u32 proj = rds8(r + R_CAM_FLAGS) < 1 ? (u32)-1 : 0;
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

/* 0x8006022C : filtre d'une valeur de la caméra : historique de 4 valeurs (+264) ; target y entre (les valeurs qui
 * la dépassent dans le sens de la tendance sont ramenées à elle), la plus ancienne en sort ; cur s'en rapproche
 * (d'un coup si l'écart est < 6, sinon de 5 + écart/16 en descendant, 5 + écart/32 en montant : plus vite que
 * sur les autres pistes) ; renvoie la nouvelle valeur */
static s32 hp_camera_filter(u32 c, s32 target, s32 cur) {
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
        return d < 6 ? old : cur - 5 - (d >> 4);
    }
    s32 d = old - cur;
    return d < 6 ? old : cur + 5 + (d >> 5);
}

/* ================================================================== physique du rider */

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x80061848 : pesanteur du rider (ajoutée à la poussée +21048..+21056) ; au sol, ramenée le long de la pente
 * (sol sous le point suivant) ; réduite à 3/10 à l'horizontale si +3328 > 0 */
static void hp_apply_gravity(u32 r) {
    s32 slow = rds32(r + R_SLOW);
    s32 st = rds16(r + R_STATE);
    u32 ground = rd32(r + R_GROUND_SEL);
    SP -= 240;
    u32 g = SP + 208;                                 /* vecteur de pesanteur (3 mots) */
    wr32(g, 0); wr32(g + 8, 0);
    if (st > 0 && st < 3) wr32(g + 4, rd32(HP_GRAVITY_C));
    else wr32(g + 4, rd32(rds32(r + R_SPEED_Y) > 0xA000 ? HP_GRAVITY_A : HP_GRAVITY_B));
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)div10000((s32)(rd32(g + 4 * i) << 4)));
    if (st == 0) {                                    /* au sol */
        u32 a = SP + 32, b = SP + 120;                /* copies du sol (88 octets) */
        u32 src = ground == 0 ? r + 128 : r + 304;
        for (int i = 0; i < 22; i++) wr32(a + 4 * i, rd32(src + 4 * i));
        for (int i = 0; i < 22; i++) wr32(b + 4 * i, rd32(a + 4 * i));
        for (int i = 0; i < 3; i++) wr32(b + 4 + 4 * i, rd32(b + 4 + 4 * i) + rd32(g + 4 * i));
        if ((s32)(rd32(SP + 108) - rd32(b + 8)) < 0) {
            CALL2(HP_GROUND_HIT, b, SP + 16);
            for (int i = 0; i < 3; i++) wr32(g + 4 * i, rd32(SP + 16 + 4 * i) - rd32(a + 4 + 4 * i));
        }
    }
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)((s32)(rd32(g + 4 * i) * 10000) >> 4));
    if (slow > 0) {
        wr32(g, (u32)((s32)(rd32(g) * 3) / 10));
        wr32(g + 8, (u32)((s32)(rd32(g + 8) * 3) / 10));
    }
    for (int i = 0; i < 3; i++) wr32(r + R_PUSH + 4 * i, rd32(r + R_PUSH + 4 * i) + rd32(g + 4 * i));
    SP += 240;
}

/* 0x80061C10 : limite la vitesse horizontale du rider (x, z) : plafond +1788 (moitié si a2, réduit en pourcentage
 * si +3328 < 0), freinage selon l'état +1844 ; a1 : ralentir toujours */
static void hp_limit_speed(u32 r, s32 a1, s32 a2, s32 a3) {
    s32 lim = rds32(r + 1788);
    s32 pct = rds16(rd32(r + R_BOARD) + 14);
    s32 sign = rds32(r + R_SLOW);
    s32 braking = rds32(r + 1848);
    u32 state = rd32(r + 1844);
    s32 brake = 117;
    if (a2 != 0) lim >>= 1;
    else if (sign < 0 && a1 == 0) lim = (s32)((u32)lim * (u32)pct) / 100;
    s32 vx = rds32(r + R_SPEED_X) >> 6, vz = rds32(r + R_SPEED_Z) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
    if (braking != 0) {
        if (state == 3 || state == 4) {
            lim = 0;
            brake = (s32)((u32)rds32(r + R_BRAKE) * (a3 ? 4u : 1u)) / 100;
        } else if (state == 1 || state == 2 || speed >= 14723) {
            lim = 0;
            brake = rds32(r + R_BRAKE) / 100;
        }
    }
    if (speed < lim && a1 == 0) return;
    s32 target = lim;
    if ((s32)((u32)speed - (u32)lim) >= 1473) {
        wr32(r + R_PUSH, 0); wr32(r + R_PUSH + 8, 0);
        target = a2 ? speed - brake * 8 : speed - brake;
    } else if (a1 != 0) target = speed - 441;
    s32 s = speed >> 6;
    target >>= 6;
    if (s <= 0 || target <= 0) return;
    s32 nx = (s32)((u32)rds32(r + R_SPEED_X) * (u32)target) / s;
    s32 nz = (s32)((u32)rds32(r + R_SPEED_Z) * (u32)target) / s;
    wr32(r + R_SPEED_X, (u32)nx);
    wr32(r + R_SPEED_Z, (u32)nz);
}

/* 0x80061E80 : tourne la vitesse du rider vers son cap d'au plus max_turn ; la vitesse perd une part
 * (angle/div)/1024 ; renvoie -1 s'il va vers l'avant (écart < 90°), 0 sinon */
static u32 hp_steer_velocity(u32 r, s32 max_turn, s32 div) {
    s32 vx = rds32(r + R_SPEED_X), vz = rds32(r + R_SPEED_Z);
    s16 heading = (s16)rd16(r + R_HEADING);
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
    wr32(r + R_SPEED_X, (u32)(nx >> 12));
    wr32(r + R_SPEED_Z, (u32)(nz >> 12));
    return a < 1024 ? (u32)-1 : 0;
}

/* 0x80062034 : pente moyenne du sol sous le rider (moyenne glissante sur 16 images, tableaux +136 et +200 de sa
 * caméra) : renvoie (pente avant << 16) | pente de côté, chacune / 16 */
static u32 hp_slope_average(u32 r) {
    s32 n = rds32(r + R_FRAME) % 16;
    u32 ground = rd32(r + R_GROUND_SEL) == 0 ? r + 40 : r + 304;
    s32 head = (s32)((u32)rds16(r + R_HEADING) << 20) >> 20;
    u32 cam = rd32(r + R_CAMERA);
    u32 fwd = cam + 136, side = cam + 200;
    s32 a = (s16)CALL2(HP_GROUND_SLOPE, ground, (u32)head);
    s32 b = (s16)CALL2(HP_GROUND_SLOPE, ground, (u32)((s32)((u32)(head - 1024) << 20) >> 20));
    if (rds16(ground + 22) == 0) { wr32(fwd + 4 * n, (u32)a); wr32(side + 4 * n, (u32)b); }
    else wr32(side + 4 * n, 0);
    u32 sf = 0, ss = 0;
    for (int k = 0; k < 16; k++) { sf += rd32(fwd + 4 * k); ss += rd32(side + 4 * k); }
    s32 mf = (s32)sf / 16;
    s32 ms = (s32)((ss + ((s32)ss < 0 ? 15 : 0)) << 16) >> 20;
    return (u32)((s32)((u32)mf << 20) >> 4) | ((u32)ms & 0xffff);
}

/* 0x8006219C : départ du saut (small : petit saut) : poussée vers le haut = force du saut x force de la planche */
static void hp_jump_start(u32 r, u32 small) {
    s32 force = -(s32)rd32(small ? HP_JUMP_FORCE_SMALL : HP_JUMP_FORCE);
    s32 v = (s32)((u32)force * (u32)(rds32(rd32(r + R_BOARD)) >> 6));
    if (v < 0) v += 63;
    wr32(r + R_PUSH + 4, rd32(r + R_PUSH + 4) + (u32)(v >> 6));
}

/* ================================================================== objets et effets du rider */

/* 0x8005E410 : affiche les objets d'un décor (dans l'ordre ou à l'envers selon +3320), puis les morceaux du rider,
 * à l'échelle du rider idx (la matrice du repère +392 est agrandie le temps de l'affichage) */
static void hp_draw_objects(u32 ot, u32 o, u32 idx) {
    s32 n = rds32(o + 488);
    u32 objs = rd32(o + 484);
    s16 forward = rds16(o + R_REVERSED);
    SP -= 192;
    u32 save = SP + 80;                               /* matrice du repère gardée (8 mots) */
    for (int i = 0; i < 8; i++) wr32(save + 4 * i, rd32(o + 396 + 4 * i));
    s32 shift = rds32(HP_OT_SHIFT) + 3;
    u32 scale = SP + 128, vec = SP + 112;             /* VECTOR d'échelle (et sa copie passée) */
    CALL3(MEMSET, scale, 0, 16);
    u32 k = rd32(HP_RIDER_SCALE + 4 * idx);
    wr32(scale, k); wr32(scale + 4, k); wr32(scale + 8, k);
    for (int i = 0; i < 4; i++) wr32(vec + 4 * i, rd32(scale + 4 * i));
    CALL2(SCALE_MATRIX, o + 396, vec);
    CALL1(HP_RESET_OBJECTS, o);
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
    CALL3(HP_DRAW_RIDER_PARTS, ot, o, (u32)shift);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - 16);
    for (int i = 0; i < 8; i++) wr32(o + 396 + 4 * i, rd32(save + 4 * i));
    SP += 192;
}

/* 0x8005ED34 : effets d'un rider r (a2 != a3 : actif) ; mode 3 : effet des sous-modes 6..7 au lieu de l'effet
 * +2048 (numéro, négatif : aucun) */
static void hp_rider_fx(u32 ot, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    SP -= 48;
    CALL3(HP_FX_BD28, ot, r + 1992, on);
    wr32(SP + 16, 0);
    CALL4(HP_FX_BDBC, ot, 1, r + 2016, on);
    CALL3(HP_FX_BE0C, ot, r + 2028, on);
    if (a3 != 3) {
        s32 fx = rds32(r + 2048);
        if (fx >= 0) CALL4(HP_FX_AC4C, ot, (u32)fx, 0, 0);
    } else {
        s32 m = rds32(HP_MODE);
        if (m < 8 && m >= 6) CALL2(HP_FX_ACA4, ot, on);
    }
    SP += 48;
}

/* 0x8005F9A8 : passage de la ligne au temps t (un seul rider) : range t comme temps du tour en cours (+3418 tour,
 * +3420 dernier tour noté, temps en +6000) ; au changement de tour, écart au temps intermédiaire ; renvoie total
 * augmenté du temps de référence du tour (course finie au 4e tour) */
static u32 hp_lap_times(u32 total, u32 t) {
    for (int i = 0; i < 1; i++) {
        u32 r = rd32(HP_RIDERS + 4 * i);
        s32 lap = rds16(r + R_LAP), last = rds16(r + R_LAP_DONE);
        if (lap < 4) {
            wr32(r + R_LAP_TIMES + 4 * (u32)last, t);
            if (rds16(r + R_PLACE) == 1) wr32(HP_LAP_TIMES_P1 + 4 * (u32)last, t);
        }
        if (lap >= 2 && last < lap) {
            if (lap < 4) {
                wr32(r + 2016, 0); wr32(r + 2020, 0);
                wr32(r + 2024, t - rd32(r + R_LAP_TIMES - 8 + 4 * (u32)lap) - rd32(rd32(HP_LAP_SPLIT) + 4 * (u32)lap - 8));
            }
            if (i != 0) continue;
            if (lap < 4) {
                wr32(r + R_LAP_TIMES + 4 * (u32)lap, t);
                total += rd32(rd32(HP_PLAYER_AUX_CUR) + 4 * (u32)lap - 4);
            } else wr32(HP_RACE_STATE, 5);
        } else if (rd32(r + 2020) == 0) wr32(r + 2020, (u32)-1);
    }
    return total;
}

/* ================================================================== rider : préparation */

/* 0x8005F544 : prépare le rider r à partir des données du joueur d (+0 s16 segment de départ) : caméra, traînée,
 * position de départ (start = -1 : au début du segment, vitesse dans l'axe), sol (place = -1 : remis à plat) */
static void hp_init_rider(u32 r, u32 d, s32 place, s32 start) {
    s32 seg = rds16(d);
    u32 cam = rd32(r + R_CAMERA);
    u32 objs = rd32(HP_COURSE_OBJS);
    SP -= 96;                                         /* même cadre que le jeu (pile lue par les appelées) */
    wr32(r + R_PLAYER, d);
    wr32(r + R_BOARD, rd32(d + 84));
    wr16(r + R_PLACE, rd16(d + 88));
    wr8(r + R_CAM_FLAGS, rd8(d + 90));
    s32 heading = rds16(r + R_REVERSED) != 0 ? 2048 : 0;
    wr8(r + R_CAM_FLAGS + 1, rd8(d + 91));
    u32 segp = objs + (u32)seg * 56;
    wr32(r + 1824, 0); wr32(r + 1828, 0); wr16(r + 1836, 0);
    wr32(r + 1756, rd32(d + 4));
    wr16(r + 1838, (u16)CALL2(HP_SEG_INFO, r + 1756, 0));
    CALL1(HP_RIDER_START, r);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(HP_INIT_CAMERA, cam, 0, 0, 0);
    wr16(cam + 6, 0); wr16(cam + 8, (u16)-1); wr16(cam + 2, 0); wr16(cam + 4, 0);
    wr32(cam + 420, (u32)seg); wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    CALL3(HP_ATTACH_CAMERA, r + 484, d, r + R_OBJ_COUNT);
    wr32(r + 1732, 1);
    u32 p = SP + 24, v = SP + 40;                     /* point de départ, vitesse (4 mots, le dernier jamais écrit) */
    u32 spd = 0;
    if (start == -1) {
        s32 next = -1;
        for (int k = 0; k < 3; k++) { s32 id = rds16(segp + 12 + 2 * k); if (id > next) next = id; }
        wr32(SP + 16, (u32)(s32)rds16(HP_MIRROR));
        heading = (s16)CALL4(HP_SEG_START, rd8(d + 3), (u32)seg, (u32)(s32)(s16)next, p);
        wr32(p, rd32(p) - rd32(segp));
        wr32(p + 4, 0);
        wr32(p + 8, rd32(p + 8) - rd32(segp + 8));
        spd = rd32(r + 1756 + 32);
        s32 k = -((s32)spd >> 6);
        wr32(v, (u32)k * (u32)((s32)CALL1(RSIN, (u32)heading) >> 6));
        wr32(v + 4, 0);
        wr32(v + 8, (u32)k * (u32)((s32)CALL1(RCOS, (u32)heading) >> 6));
        if (rds16(r + 62) == 0) wr32(v + 4, rd32(r + R_SPEED_Y));
        if (rds16(r + R_REVERSED) != 0) heading = (s32)((u32)(heading + 2048) << 20) >> 20;
    } else {
        wr32(p, 0); wr32(p + 4, 0); wr32(p + 8, 0);
        for (int i = 0; i < 4; i++) wr32(v + 4 * i, rd32(p + 4 * i));
    }
    if (place == -1) {
        CALL1(HP_PARTICLES_RESET, rd32(r + R_TRAIL));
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
            CALL4(HP_RIDER_PLACE_AT, r, (u32)(s32)rds16(d), (u32)(s32)rds16(p), (u32)(s32)rds16(p + 4));
            for (int i = 0; i < 22; i++) wr32(r + 128 + 4 * i, rd32(r + 40 + 4 * i));
        } else {
            s16 n = (s16)rd16(rd32(r + R_PLAYER) + 88);
            CALL3(HP_RIDER_PLACE, r, (u32)course_track(), n % 2 == 0 ? 1 : (u32)-1);
        }
    }
    CALL2(HP_RESET_RIDER, r, (u32)(s32)rds16(r + R_REVERSED));
    wr16(r + R_HEADING, (u16)heading);
    wr32(r + R_SPEED_MAX, spd);
    for (int i = 0; i < 4; i++) wr32(r + R_SPEED_X + 4 * i, rd32(v + 4 * i));
    SP += 96;
}

/* 0x80063E7C : remet à zéro l'état d'un rider (début de course) ; flag : orientation de départ (demi-tour) */
static void hp_resetRider(u32 r, u32 flag) {
    wr16(r + 472, 0);
    wr16(r + R_HEADING, flag ? 2048 : 0);
    wr32(r + 21088, 460);
    wr16(r + 1888, 15);
    wr16(r + 476, 0);
    wr16(r + R_BOARD_PITCH, 0); wr16(r + R_BOARD_PITCH + 2, 0); wr16(r + R_BOARD_PITCH + 4, 0);
    static const u16 zw[] = { 21048, 21052, 21056, 21064, 21068, 21072, 21080, 21084, 480, 1956, 1960,
                              1844, 1848, 1852, 1860, 1864, 1868, 1872, 1876, 1880 };
    for (unsigned i = 0; i < sizeof zw / sizeof *zw; i++) wr32(r + zw[i], 0);
    wr16(r + 1856, 0); wr16(r + 1858, 0);
    wr16(r + 1886, 0xFFFF); wr16(r + 1884, 0xFFFF);
    wr16(r + 1890, 0);
    wr16(r + 1896, 1);
    wr16(r + 1898, 0xFFFF);
    wr16(r + 1900, 0); wr16(r + 1902, 0); wr16(r + 1904, 0); wr16(r + 1906, 0);
    for (int i = 0; i < 4; i++) {                 /* 2 x 2 entrées de 12 octets */
        u32 e = r + 12 * i;
        wr32(e + 1908, 0); wr32(e + 1912, 0); wr16(e + 1916, 0); wr16(e + 1918, 0);
    }
    wr16(r + 26, 0);
    wr16(r + 28, 0xFFFF);
    wr32(r + 32, 0); wr32(r + 36, 0);
    for (int o = 21092; o <= 21104; o += 2) wr16(r + o, 0);
    wr8(r + 21106, 0); wr8(r + 21107, 0);
}

/* 0x80062200 : petite poussée du rider (+21048.. : 3 x s32) dans une des 4 directions de son repère */
static void hp_rider_nudge(u32 r, s32 dir) {
    s32 f = rds16(r + R_REVERSED) ? 0x64000 : -0x64000;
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
    CALL4(HP_ROTATE_VECTOR, v, v, (u32)f, (u32)x);
    for (int i = 0; i < 3; i++) wr32(r + R_PUSH + 4 * i, rd32(r + R_PUSH + 4 * i) + 10000u * (u32)(s32)rds16(v + 2 * i));
    SP += 32;
}

/* ================================================================== caméra du rider */

/* 0x800613C4 : caméra du rider r à chaque image. La caméra (+1752) commence par une vue GsRVIEW2 en +12 (vp +12..+20,
 * vr +24..+32, rz +36, super +40) ; +0 s16 mode, +8 s16 étape de la transition vers le mode 1 (-1 : aucune).
 * Renvoie -1 (0 si le rider n'est pas encore en course ; en mode 5, le résultat de la caméra en orbite) */
static u32 hp_update_camera(u32 r, u32 on) {
    u32 cam = rd32(r + R_CAMERA);
    s32 lean = rds16(r + 1858), lean0 = rds16(r + 1856);
    s32 cmode = rds16(cam);
    u32 ret = 0, roll = 0;
    SP -= 56;                                         /* même cadre que le jeu */
    if (rds16(rd32(r + R_PLAYER) + 100) >= 0) {
        CALL2(HP_CAMERA_IDLE, r, on);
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
            CALL2(HP_SET_CAMERA_MODE, r, (u32)cmode);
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
        s32 vx = rds32(r + R_SPEED_X) >> 6, vz = rds32(r + R_SPEED_Z) >> 6;
        s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
        s32 d = (s32)((u32)speed * 36) / 10;
        CALL3(HP_CAMERA_FOLLOW, r, (u32)((s32)((u32)d * 17) / 11), on);
        wr32(cam + 400, 0);
        if (cmode == 6) wr32(cam + 80, rd32(cam + 80) + 50);
        break;
    }
    case 1: {                                         /* vue subjective : cap +3414 selon la zone */
        u32 b = r + R_BOARD_PITCH;
        if (zone == 7) wr16(b + 2, (u16)(rds16(r + R_REVERSED) ? rds16(b + 2) - 170 : rds16(b + 2) + 170));
        else if (zone == 8) {
            u16 a = rd16(b), c = rd16(b + 2);
            wr16(b + 2, (u16)((u32)a + c - (((s32)(s16)a + (s16)c) >> 2)));
        } else wr16(b + 2, rd16(b));
        s32 v = (s32)((u32)rds16(b + 2) << 20) >> 20;
        s16 keep = rds16(b);
        wr16(b + 2, (u16)v);
        wr16(b, (u16)v);
        wr32(cam + 400, CALL3(HP_CAMERA_FIRST, r, rd32(cam + 400), on));
        wr16(b, (u16)keep);
        break;
    }
    case 2: {                                         /* vue fixe en hauteur : matrice des lumières tournée de 90° */
        u32 c = rd32(r + R_CAMERA);
        for (int i = 0; i < 8; i++) wr32(c + 56 + 4 * i, rd32(LIGHT_ANGLES + 4 * i));
        CALL3(ROT_MATRIX_X, 1024, c + 56, LIGHT_ANGLES);   /* A2 comme dans le jeu */
        wr32(c + 80, (u32)-1000);
        wr32(c + 124, 0);
        wr32(c + 52, 0);
        wr32(c + 420, (u32)(s32)rds16(r + 60));
        wr32(cam + 400, 0);
        break;
    }
    case 5:                                           /* caméra en orbite autour du rider */
        ret = CALL1(HP_CAMERA_ORBIT, r);
        wr32(cam + 400, 0);
        break;
    default:
        break;
    }
    if (on != 0) roll = rd32(cam + 36);
    else if (rds16(cam) == 1) {                       /* roulis de la vue subjective */
        s32 v = rds16(r + R_REVERSED) ? rds32(r + 36) : -rds32(r + 36);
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

/* ================================================================== image du joueur */

/* 0x8005EB4C : effets et indications du rider r à l'écran (traînées, icône animée, annonce, temps des tours) ;
 * a2 != a3 : actif ; a3 = 3 : seulement les premiers */
static void hp_rider_fx2(u32 ot, u32 r, u32 a2, u32 a3) {
    u32 fx = r + 1992;                                /* blocs d'effets du rider */
    s32 n = rds16(r + 2350) - 1;
    u32 on = a2 != a3 ? (u32)-1 : 0;
    if (n < 0) n = 0;
    s32 cmode = rds16(rd32(r + R_CAMERA));
    u16 col = rd16(r + 1900);
    SP -= 80;
    if (cmode == 1 || rds32(rd32(HP_COURSE) + 24) == 6) {
        wr32(SP + 16, 0);
        wr16(r + 1978, (u16)CALL4(HP_FX_AD24, ot, (u32)(s32)rds16(r + 1984), (u32)(s32)rds16(r + 1978), 0));
    } else wr16(r + 1978, 200);
    wr32(SP + 16, rd32(fx + 32));
    CALL4(HP_FX_BDBC, ot, 2, fx + 28, on);
    CALL4(HP_ANIM_ICON, ot, fx + 52, on, (u32)(s32)rds16(r + 3450));
    CALL3(HP_SORT_BANNER, ot, fx + 12, on);
    if (rds16(HP_SHOW_FX_D) != 0) {
        wr32(SP + 16, 100);
        CALL4(HP_FX_B694, ot, rd32(r + 2292) + 52 * (u32)n, fx + 68, on);
    }
    if (a3 != 3) {
        s32 v = rds32(r + 1872);
        if (v != 0) {
            s32 amp = (s32)((u32)v * 180);
            if (amp < 0) amp = -amp;
            wr32(SP + 16, rd32(fx + 64));
            CALL4(HP_FX_C424, ot, fx + 60, on, (u32)amp);
        }
        wr32(SP + 16, (u32)(s32)rds16(r + 2350)); wr32(SP + 20, 0); wr32(SP + 24, 0); wr32(SP + 28, (u32)-1);
        wr32(SP + 32, col);
        CALL4(HP_DRAW_LAP_TIMES, ot, r + R_LAP_TIMES, (u32)(s32)rds16(r + R_LAP), rd32(r + 2292));
    }
    SP += 80;
}

/* 0x8005D67C : image du joueur idx : effets du rider, changement de caméra (bouton ou état), caméra, décor, fond,
 * particules, riders (others : dessiner aussi les autres), sprites de la piste ; renvoie hp_fx_valid de la position
 * du rider (-1 : fond dessiné) */
static u32 hp_draw_player_view(u32 ot, u32 idx, u32 a2, u32 a3) {
    u32 others = game_arg(4);
    SP -= 96;
    u32 r = rd32(HP_RIDERS + 4 * idx);
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 cam = rd32(r + R_CAMERA);
    s32 cmode = rds16(cam);
    s32 braking = rds32(r + 1848);
    u32 body = r + 40;
    CALL4(HP_RIDER_FX2, ot, r, a2, a3);
    if (a2 == a3 && a2 != 3) {
        int change = 0;                               /* demande de changement de caméra */
        if (rds16(r + R_CAM_REQ) != 0) {
            if (rds16(r + R_CAM_REQ + 2) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else if (((rd32(r + 128) ^ rd32(r + 216)) & rd32(r + 128) & rd16(HP_CAM_BUTTONS)) != 0) {
            if (a2 == 0 && (u32)(cmode - 3) >= 2) change = braking == 0;     /* bouton appuyé */
        } else if (a2 == 5) {
            change = cmode == 1;
        } else if (rds16(r + R_CAM_REQ + 2) != 0) {
            change = rds16(cam + 4) != cmode && braking == 0;
        } else if (braking != 0) {
            if (rd32(r + 1852) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else {
            change = rd32(r + 1852) != 0 && rds16(cam + 4) != cmode;
        }
        if (change && rds16(rd32(r + R_PLAYER) + 100) < 0) {
            CALL1(HP_CAMERA_NEXT, r);
            cmode = rds16(cam);
            CALL2(HP_SET_CAMERA_MODE, r, (u32)cmode);
        }
    }
    CALL2(HP_UPDATE_CAMERA, r, on);
    wr32(SP + 16, rd32(cam + 420));
    CALL4(HP_DRAW_SCENERY, ot, cam, body + 4, 3);
    CALL1(GS_SET_VIEW, HP_VIEW_POINT);
    u32 fxv = CALL2(HP_FX_VALID, (u32)course_track(), (u32)(s32)rds16(body + 20));
    u32 scratch = 0x1F800000u + rd32(HP_SCRATCH_IDX) * 4;
    if (fxv == (u32)-1) CALL3(HP_DRAW_SKY, ot, scratch, a3 == 3 ? 150 : (u32)-1);
    if (rd32(HP_SNOW_ON) != 0) {
        wr32(SP + 16, 1);
        wr32(SP + 20, 0x1F800000u + rd32(HP_SCRATCH_IDX) * 4);
        if (cmode == 3 || cmode == 5) {
            wr32(SP + 24, 0);
            CALL4(HP_DRAW_SNOW, ot, 0, 0, 0);
        } else {
            wr32(SP + 24, a2 != a3);
            CALL4(HP_DRAW_SNOW, ot, rd32(body + 92) - rd32(body + 180), rd32(body + 96) - rd32(body + 184),
                  rd32(body + 100) - rd32(body + 188));
        }
    }
    for (u32 i = 0; i < 1; i++) {
        u32 o = rd32(HP_RIDERS + 4 * i);
        if (rd32(o + R_NAME) == 0) continue;
        if (i == idx) {
            if (cmode == 1 && rds16(cam + 8) < 0 && braking == 0 && rds16(r + R_CAM_REQ) != 3) continue;   /* vue subjective */
            wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
        } else {
            if (others == 0) continue;
            for (int k = 0; k < 3; k++) wr32(o + 416 + 4 * k, rd32(o + 44 + 4 * k) - rd32(body + 4 + 4 * k));
        }
        CALL3(HP_DRAW_OBJECTS, ot, o, i);
        wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
    }
    CALL2(HP_DRAW_TRACK_SPRITES, ot, r);
    SP += 96;
    return fxv;
}

/* 0x8005D4B4 : une image de la course : effets du rider, vue du joueur dans la table d'ordre, textures qui
 * défilent (rider suivi = rider affiché), attente de HP_SETTING VBlank (2 en mode 3 quand le rider est au sol),
 * échange des tampons, puis fond (couleur de la manche s'il n'y a pas de décor, sinon un TILE) et envoi de la
 * table d'ordre ; sons de l'image */
static void hp_end_frame(u32 rider, u32 shown, u32 follow) {
    SP -= 56;
    CALL4(HP_RIDER_FX, rd32(HP_CUR_OT), rd32(HP_RIDERS), rider, shown);
    wr32(SP + 16, follow);
    s32 view = (s32)CALL4(HP_DRAW_PLAYER_VIEW, rd32(HP_CUR_OT), 0, rider, shown);
    wr32(SP + 24, (u32)view);
    if (rider == shown) CALL0(HP_TEXTURE_SCROLL);
    if (shown == 3 && rds16(rd32(HP_RIDERS) + R_STATE) == 0) wr32(HP_SETTING, 2);
    CALL1(VSYNC, rd32(HP_SETTING));
    CALL1(RESET_GRAPH, 1);
    CALL0(GS_SWAP_DISP_BUFF);
    /* une seule vue (le jeu prévoit une boucle sur les vues de l'écran partagé) */
    CALL2(GS_SET_OFFSET, (u32)(s32)rds16(HP_VIEW), (u32)(s32)rds16(HP_VIEW + 2));
    u32 clip = HP_VIEW + 4;
    CALL1(GS_SET_CLIP, clip);
    if (view == -1) {
        u32 bg = HP_TRACK_COLORS + 8 * (u32)(s32)rds16(HP_TRACK_COPY16);
        CALL4(GS_SORT_CLEAR, rd8(bg), rd8(bg + 1), rd8(bg + 2), rd32(HP_CUR_OT));
    } else {
        wr32(SP + 16, 0); wr32(SP + 20, 0);
        CALL4(HP_SORT_BG_TILE, rd32(HP_CUR_OT), 0, clip, 0);
    }
    CALL1(DRAW_OTAG, rd32(rd32(HP_CUR_OT) + 4) + 8188);
    CALL0(SNDQ_UPDATE);
    CALL0(CMDQ_PROCESS);
    SP += 56;
}

/* ================================================================== caméra qui suit */

/* division par 3600 telle que le compilateur l'écrit (multiplication par l'inverse) */
static s32 div3600(s32 x) {
    u32 hi = (u32)(((s64)x * (s32)0x91A2B3C5u) >> 32);
    return ((s32)(hi + (u32)x) >> 11) - (x >> 31);
}

/* 0x80060A48 : caméra qui suit le rider r (modes 0 et 6) : tangage d'après la pente de l'historique de positions de
 * la caméra (en l'air, corrigée de la hauteur du rider), filtré par hp_camera_filter ; cap vers le rider (au plus
 * 91 par image) ; hauteur fixe (recul +132) ; matrice de la vue tirée de la matrice des lumières. La distance (a1)
 * n'est pas lue ici. on : garder les valeurs de l'image précédente */
static void hp_camera_follow(u32 r, u32 dist, u32 on) {
    (void)dist;
    u32 cam = rd32(r + R_CAMERA);
    u32 lift = rd32(r + 116) - rd32(r + 48);          /* hauteur du rider au-dessus de son point bas */
    u16 seg = rd16(r + 60);
    u32 pitch = rd16(cam + 276);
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
        u32 h = CALL1(SQUARE_ROOT0, dx * dx + dz * dz);
        u32 dy = rd32(e0 + 4) - rd32(e1 + 4);
        if (jump != 0) dy += lift * 2;
        s32 a = (s32)CALL2(RATAN2, dy, h);
        s32 p = (s32)((u32)a * 3600) >> 12;
        if (p > 800) p = 800;
        if (p < -800) p = -800;
        pitch = CALL3(HP_CAMERA_FILTER, cam, (u32)p, (u32)(s32)(s16)pitch);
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
        height = -rds16(cam + 132);
    }
    s32 rx = div3600((s32)(pitch << 16) >> 4);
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

/* ================================================================== mémoire de la course */

/* 0x8005B7B4 : réserve la mémoire de la course (le rider, son bloc annexe et sa traînée, tables d'ordre, objets
 * placés) puis prépare le dôme du ciel aux couleurs de la piste ; renvoie -1, ou 0 si la mémoire manque */
static u32 hp_alloc_race(void) {
    u32 course = rd32(HP_COURSE);
    s32 who0 = rds16(course);                         /* personnage du joueur 1 */
    s32 track = rds16(course + 20);
    u32 ret = 0;
    SP -= 72;
    u32 name = SP + 24;                               /* copie du nom de modèle sur la pile */
    for (int k = 0; k < 4; k++) wr8(name + k, rd8(S_PPT + k));
    for (int i = 0; i < 1; i++) {
        u32 slot = HP_RIDERS + 4 * i;
        wr32(slot, CALL1(MALLOC, 21124));
        u32 extra = CALL1(MALLOC, 440);
        wr32(HP_RIDER_EXTRA + 4 * i, extra);
        if (rd32(slot) == 0 || extra == 0) goto out;
        wr32(rd32(slot) + R_TRAIL, CALL2(HP_PARTICLES_NEW, 1, course_track() == 6 ? name : 0));
        CALL1(HP_PARTICLES_RESET, rd32(rd32(slot) + R_TRAIL));
        u32 pd = HP_PLAYER_DATA + 4744 * (u32)i;
        wr32(rd32(slot) + 500, pd + 128);
        wr32(rd32(slot) + 504, pd + 896);
        wr32(rd32(slot) + 508, pd + 3456);
        s32 who = i == 0 ? who0 : rds16(rd32(HP_COURSE) + 10);
        u32 r = rd32(slot);
        CALL4(HP_INIT_OBJECTS, r + 484, r + R_OBJ_COUNT, i != 0, who == 6 ? (u32)-1 : 0);
    }
    for (int i = 0; i < 1; i++) {                     /* les deux tables d'ordre */
        u32 p = CALL1(MALLOC, 8384);
        wr32(HP_OT_TAGS + 8 * i, p);
        if (!p) goto out;
        p = CALL1(MALLOC, 8384);
        wr32(HP_OT_TAGS + 4 + 8 * i, p);
        if (!p) goto out;
    }
    u32 p = CALL1(MALLOC, 80);
    wr32(HP_PLACED, p);
    if (!p) goto out;
    wr16(HP_TRACK_COPY16, (u16)track);
    u32 col = HP_TRACK_COLORS + 8 * (u32)track + 4;
    wr32(SP + 16, (u32)(s32)rds16(HP_TRACK_SKY_PARAM + 4 * (u32)track + 2));
    CALL4(HP_DOME_INIT, rd8(col), rd8(col + 1), rd8(col + 2), (u32)(s32)rds16(HP_TRACK_SKY_PARAM + 4 * (u32)track));
    ret = (u32)-1;
out:
    SP += 72;
    return ret;
}

/* ================================================================== préparation d'un rider */

/* sonde du sol vide (88 octets) */
static void probe_clear(u32 p) {
    wr32(p, 0); wr32(p + 4, 0); wr32(p + 8, 2048); wr32(p + 12, 0);
    wr16(p + 20, 0xFFFF); wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
}

/* description d'un saut (50 octets) remise à zéro */
static void run_clear(u32 run) {
    wr8(run + 4, 0); wr8(run + 5, 0); wr8(run + 3, 0); wr8(run + 6, 0); wr8(run + 2, 0); wr8(run + 7, 0);
    wr8(run + 8, 0);
    wr16(run + 10, 0); wr16(run + 12, 0); wr16(run + 14, 0); wr16(run + 16, 0);
    wr32(run + 20, 0); wr32(run + 24, 0);
    wr16(run + 28, 0xFFFF); wr16(run + 30, 0xFFFF);
    wr16(run + 32, 0); wr16(run + 34, 0); wr16(run + 48, 0); wr16(run + 36, 0); wr16(run + 38, 0xFFFF);
    wr32(run + 40, 0); wr32(run + 44, 0);
    wr8(run + 1, 0);
}

/* combinaisons de figures du rider (13 x 72 octets en +2356 : +1 u8 15, +3 u8 nombre de commandes, +6 s16 figure,
 * +8 u32 masques de boutons des commandes) : numéro de figure, puis commandes (indices dans KEYMAP, en octets) */
static const s16 COMBOS[13][4] = {
    { 23, 26, -1, -1 }, { 24, 26, 28, -1 }, { 25, 0, 22, -1 }, { 26, 0, 24, -1 }, { 28, 2, 22, -1 },
    { 29, 2, 24, -1 }, { 27, 2, 28, -1 }, { 30, 0, 22, 28 }, { 31, 0, 24, 28 }, { 32, 2, 22, 26 },
    { 33, 2, 22, 28 }, { 34, 0, 0, 22 }, { 35, 2, 2, 24 } };

/* 0x80063FB8 : prépare le rider r et sa caméra cam : repères, sondes du sol, placement au départ de la piste
 * (variante start : 0 = milieu, -1 = première, autre = troisième), caméra, figures et commandes, compteurs ;
 * reverse : descente à l'envers ; n : numéro (+2348) ; flag : +21112. Même code que bp_rider_setup, bloc du rider
 * de HP (98 entrées de -1 en +2080 au lieu de 12). */
static void hp_rider_setup(u32 r, u32 cam, u32 reverse, u32 n, s32 start, u32 flag) {
    SP -= 440;
    CALL2(GS_INIT_COORD2, 0, r + 392);
    CALL2(GS_INIT_COORD2, r + 392, r + R_OBJ_COUNT);
    wr32(r + 3360, (u32)-120);
    probe_clear(r + 304);
    wr32(r + R_OBJ_COUNT, 0);
    for (int i = 0; i < 3; i++) probe_clear(r + 40 + 88 * (u32)i);   /* sonde, sonde précédente, troisième */

    /* point de départ */
    s32 track = rds16(rd32(HP_COURSE) + 20);
    u32 var = start == 0 ? 1 : start == -1 ? 0 : 2;
    u32 k = 12 * (u32)track + 4 * var;
    s32 dx = rds32(HP_START_OFS_X + k), dz = rds32(HP_START_OFS_Z + k);
    if (rds32(HP_MIRROR) == -1) dx = -dx;
    wr32(SP + 16, (u32)(s32)(s16)dz);
    CALL4(HP_RIDER_PLACE_AT, r, 1, (u32)(s32)(s16)dx, 0);
    for (int i = 0; i < 88; i += 4) wr32(r + 128 + i, rd32(r + 40 + i));

    /* repère et caméra */
    wr32(r + 416, 0); wr32(r + 420, 0); wr32(r + 424, 0); wr32(r + 392, 0);
    wr32(r + R_CAMERA, cam);
    wr32(HP_CAM_FLAG, 0);
    CALL2(GS_INIT_COORD2, 0, cam + 52);
    CALL2(HP_SET_CAMERA_MODE, r, 0);
    CALL1(GS_SET_REF_VIEW2B, cam + 12);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(HP_INIT_CAMERA, cam, 0, 0, 0);
    u16 c0 = rd16(cam);
    wr16(cam + 6, 0); wr16(cam + 8, 0xFFFF); wr16(cam + 2, c0); wr16(cam + 4, c0);
    wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    wr32(cam + 420, (u32)(s32)rds16(r + 60));

    /* zone de collision */
    wr16(r + 1836, 0); wr16(r + 1838, 0);
    wr16(r + 1842, (u16)rd32(HP_COL_MODE_B));
    wr32(r + 1756, 0); wr32(r + 1824, 0); wr32(r + 1828, 0);
    wr16(r + 1840, (u16)rd32(HP_COL_MODE_A));
    wr16(r + 1838, (u16)CALL2(HP_SEG_INFO, r + 1756, (u32)(s32)rds16(r + 1836)));

    /* état du rider */
    wr8(r + 1964, 0); wr16(r + 1974, 0); wr32(r + 1968, (u32)-1);
    wr16(r + 1976, 1024); wr16(r + 1972, (u16)-1024); wr16(r + 1978, 1024); wr16(r + 1980, 1024);
    for (u32 o = 1982; o <= 1990; o += 2) wr16(r + o, 0);
    static const u16 m1[] = { 1992, 1996, 2004, 2008, 2016, 2020, 2028, 2032, 2036, 2048, 2060 };
    static const u16 z0[] = { 2000, 2024, 2040, 2044, 2052, 2056, 2064, 2068, 2072 };
    for (unsigned i = 0; i < sizeof m1 / sizeof *m1; i++) wr32(r + m1[i], (u32)-1);
    for (unsigned i = 0; i < sizeof z0 / sizeof *z0; i++) wr32(r + z0[i], 0);
    wr32(r + 2076, HP_TRACK_DOBJ);
    CALL2(GS_INIT_COORD2, 0, HP_TRACK_COORD);
    wr16(r + 2276, 0);
    for (int i = 97; i >= 0; i--) wr16(r + 2080 + 2 * (u32)i, 0xFFFF);
    wr16(r + 2288, 0);
    for (int i = 4; i >= 0; i--) wr16(r + 2278 + 2 * (u32)i, 0xFFFF);
    run_clear(r + 2296);
    wr16(r + 2348, (u16)n); wr16(r + 2350, 0); wr32(r + 2352, 0);

    /* combinaisons de figures */
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2356 + 72 * (u32)i;
        wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0);
    }
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2356 + 72 * (u32)i;
        int nk = COMBOS[i][3] >= 0 ? 3 : COMBOS[i][2] >= 0 ? 2 : 1;
        wr8(e + 1, 15); wr8(e + 3, (u8)nk);
        wr16(e + 6, (u16)COMBOS[i][0]);
        for (int j = 0; j < nk; j++) wr32(e + 8 + 4 * (u32)j, rd16(HP_KEYMAP + (u32)COMBOS[i][1 + j]));
    }

    wr32(r + R_BOARD, HP_START_SLOTS);
    wr16(r + 3296, 0); wr16(r + 3298, 0); wr16(r + 3300, 0xFFFF);
    for (u32 o = 3302; o <= 3316; o += 2) wr16(r + o, 0);
    wr16(r + 3318, 0xFFFF);
    wr32(r + R_SLOW, 0);
    wr16(r + R_REVERSED, reverse ? 42 : 0);
    wr16(r + R_PLACE, 1);
    wr32(r + 21016, 0); wr32(r + 21020, 0); wr16(r + 21024, 0); wr32(r + 21028, 0); wr32(r + 21032, 0);
    wr32(r + 21036, 0); wr32(r + 21044, 0);
    wr16(r + 21112, (u16)flag); wr16(r + 21114, 0);
    wr32(r + 2292, r + 3452);
    wr8(r + R_CAM_FLAGS, 0); wr8(r + R_CAM_FLAGS + 1, 0);
    wr16(r + R_LAP, 0); wr16(r + R_LAP_DONE, 0);
    wr32(r + R_PLAYER, 0);
    wr32(r + 3324, (u32)(s32)rds16(r + R_REVERSED));
    CALL2(HP_RESET_RIDER, r, reverse);
    SP += 440;
}

/* ================================================================== préparation de la course */

/* 0x8006296C : prépare la course (prm : paramètres, mode : mode de jeu, two : deuxième passage / fantôme, x) :
 * enregistrement, lumières, rider (nommé « USER »), collisions, riders et caméras, ombre, écran, objets
 * particuliers de la piste, fantôme (sens selon le miroir) */
static void hp_initRace(u32 prm, s32 mode, u32 two, u32 x) {
    s32 course = rds16(prm + 20);
    u32 flip = rds16(RIDER_FLIPPED + 2 * (u32)(s32)rds16(prm + 0)) ? (u32)-1 : 0;
    u32 opt0 = two ? (u32)-1 : (rds16(rd32(HP_RACE_OPTIONS) + 0) ? (u32)-1 : 0);
    u32 opt1 = rds16(rd32(HP_RACE_OPTIONS) + 2) ? (u32)-1 : 0;
    u32 cpu = (u32)-1;
    SP -= 88;                                       /* même cadre que l'origine */
    CALL1(HP_RESET_RECORD, (u32)course);
    CALL1(HP_SETUP_LIGHTS, (u32)course);
    CALL3(HP_SET_LIGHTS, HP_LIGHTS, HP_LIGHTS + 16, HP_LIGHTS + 32);
    if ((u32)(mode - 2) < 8) {
        if (mode == 6) cpu = 0;
        else {                                      /* le joueur : nom « USER » */
            CALL3(HP_RECORD_INIT, rd32(HP_RIDERS), prm, 0);
            u32 p = rd32(HP_RIDERS);
            wr8(p + R_NAME, 'U'); wr8(p + R_NAME + 1, 'S'); wr8(p + R_NAME + 2, 'E'); wr8(p + R_NAME + 3, 'R');
        }
    }
    CALL0(HP_COL_RESET);
    wr32(SP + 16, cpu);
    CALL4(HP_INIT_RACE, (u32)course, flip, (u32)(s32)(s16)opt0, x);
    CALL1(HP_RUN_RESET, two);
    CALL1(HP_INIT_SHADOW_PRIM, (u32)(s32)(s16)opt1);
    CALL0(HP_MENU_CURSOR_CLEAR);
    CALL1(HP_PLAYER_SELECT, (u32)course);
    CALL0(HP_PADS_CLEAR);
    wr16(HP_FLAG_BC5C, 0);
    CALL1(HP_CLUT_RESTORE, 0);
    if (course >= 3 && course < 5 && rd32(HP_EXTRA_MODEL) != 0) {
        CALL4(HP_INIT_EXTRA, rd32(HP_EXTRA_MODEL), (u32)course, (u32)(s32)rds16(HP_EXTRA_DONE), (u32)(s32)rds16(HP_MIRROR));
        wr32(HP_EXTRA_DONE, 1);
    }
    CALL1(HP_FX_QUADS_INIT, (u32)(s32)rds16(HP_MIRROR));
    u32 ghost = two == 0 ? 0 : rds32(HP_MIRROR) == -1 ? (u32)-1 : 1;
    CALL1(HP_SET_GHOST, ghost);
    CALL0(SNDQ_CLEAR);
    CALL0(CMDQ_CLEAR);
    SP += 88;
}

/* 0x8005B284 : prépare la course (kind : genre de course) : compteurs, tables d'ordre, vues, joueur et rider,
 * tables du genre de course, voiles de fondu, menu de pause (Continue, Restart, Select, Exit), échelle de la vue
 * et du modèle du rider (plus petit pour le personnage 5), temps des tours remis à zéro */
static void hp_init_race(s32 kind, u32 a1, u32 fx_d, u32 snow) {
    u32 arg4 = game_arg(4);
    SP -= 80;
    wr32(HP_RACE_STATE, 0);
    CALL2(HP_COUNTER_FN, 0, 0);
    wr32(HP_RACE_FLAG_986C, 0);
    CALL1(HP_SET_SETTING_FN, 2);
    wr32(HP_SCRATCH_IDX, 0);
    for (int i = 0; i < 1; i++) {
        CALL3(HP_OT_INIT, HP_GS_OT + 40 * i, rd32(HP_OT_TAGS + 8 * i), 11);
        CALL3(HP_OT_INIT, HP_GS_OT + 20 + 40 * i, rd32(HP_OT_TAGS + 4 + 8 * i), 11);
    }
    CALL1(HP_SET_VIEWS, 0);
    for (u32 i = 0; i < 1; i++) {                     /* joueurs */
        u32 sel = i == 0 ? 0 : i != 2;
        u32 c = rd32(HP_COURSE) + 10 * sel;
        s32 x = rds16(c), y = rds16(c + 2);
        if (i != 0) x = ~x;
        u32 pd = HP_PLAYER_DATA + 4744 * i;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, pd + 128); wr32(SP + 24, pd + 896); wr32(SP + 28, pd + 3456);
        CALL4(HP_INIT_RACERS, pd, i, (u32)x, (u32)y);
        if (i == 0) wr8(HP_PLAYER_DATA + 91, 128);
    }
    wr32(HP_RIDER_EXTRA0, rd32(HP_RIDER_EXTRA));
    for (u32 i = 0; i < 1; i++) {                     /* riders */
        wr32(SP + 16, 0); wr32(SP + 20, arg4);
        CALL4(HP_RIDER_SETUP, rd32(HP_RIDERS + 4 * i), rd32(HP_RIDER_EXTRA + 4 * i), a1, 49);
        CALL4(HP_INIT_RIDER, rd32(HP_RIDERS + 4 * i), HP_PLAYER_DATA + 4744 * i, 0, 0);
    }
    u32 kt = HP_KIND_TABLE + (u32)kind * 60;
    wr32(HP_KIND_ENTRY, kt);
    for (int k = 0; k < 10; k++) wr16(kt + 6 * k + 4, rds16(kt + 6 * k) >= 0 ? (u16)-1 : 0);
    wr32(HP_RACE_FLAG44, (u32)-1);
    static const u32 sb[2] = { 0x8009BED0u, 0x8009BE98u };   /* octet remis à 0 avec chaque voile */
    for (u32 n = 0; n < 2; n++) {                     /* deux voiles noirs semi-transparents plein écran */
        s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
        u32 t = HP_FADE_TILE + 16 * n;
        wr8(sb[n], 0);
        wr8(t + 3, 3); wr8(t + 4, 0); wr8(t + 5, 0); wr8(t + 6, 0); wr8(t + 7, 0x62);
        wr16(t + 8, (u16)(-w / 2)); wr16(t + 10, (u16)(-h / 2)); wr16(t + 12, (u16)w); wr16(t + 14, (u16)h);
        u32 tp = CALL4(GET_TPAGE, 0, n + 1, 0, 0);
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, HP_FADE_MODE + 12 * n, 0, 0, tp & 0xffff);
    }
    for (int i = 0; i < 6; i++) wr32(HP_PAUSE_MENU + 4 * i, 0);
    wr32(HP_PAUSE_MENU + 8, S_CONTINUE);
    wr32(HP_PAUSE_MENU + 12, S_RESTART);
    wr32(HP_PAUSE_MENU + 16, S_SELECT);
    wr32(HP_PAUSE_MENU + 20, S_EXIT);
    wr32(HP_PLACE_ARG, 18);
    wr16(HP_SHOW_FX_D, (u16)fx_d);
    wr32(HP_SNOW_ON, snow);
    u16 sc = (u16)(4096 >> (rd32(HP_OT_SHIFT) & 31));
    wr16(HP_VIEW_POINT, 4096); wr16(HP_VIEW_POINT + 2, 4096); wr16(HP_VIEW_POINT + 4, 4096);
    wr16(HP_VIEW_POINT + 8, sc); wr16(HP_VIEW_POINT + 10, sc); wr16(HP_VIEW_POINT + 12, sc);
    for (int i = 0; i < 1; i++)                       /* échelle du modèle : 3/4 pour le personnage 5 */
        wr32(HP_RIDER_SCALE + 4 * i, rd8(rd32(rd32(HP_RIDERS + 4 * i) + R_PLAYER) + 3) == 5 ? 3072 : 4096);
    for (int i = 0; i < 5; i++) wr32(HP_LAP_TIMES_P1 + 4 * i, 0);
    SP += 80;
}

/* ================================================================== registres -> C */
/* ------------------------------------------------------------------ concurrents et données de la course */

#define UPLOAD_TIM          0x8001EE44u   /* envoie une image TIM en VRAM (tim, x et y de la palette, x ; y sur la pile) */
#define UPLOAD_IMAGE        0x8001F0B4u   /* même chose pour une image seule */
#define DRAW_SYNC           0x800298B8u   /* DrawSync(mode) */
#define LOAD_IMAGE          0x80029B7Cu   /* LoadImage(rect, adresse) */
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define HP_RIDER_STATS      0x800650C0u   /* hp_riderStats (hp_de_sbc1_b.c) : caractéristiques de conduite */
#define HP_ALLOC_TRACK_BUFS 0x80063220u   /* hp_allocTrackBuffers (ce fichier) */
#define HP_MIRROR_TEXTURES  0x80064AD4u   /* textures des riders retournées en miroir (deux drapeaux) */
#define HP_TRACK_SEGS       0x800708F0u   /* segments de la piste (deux tables du paquet) */
#define HP_RELOCATE         0x8008AF8Cu   /* rend absolus les pointeurs d'un paquet chargé */
#define HP_PREP_OBJECT      0x800916ACu   /* prépare un objet d'une liste */

#define HP_TBL_GOAL         0x8009206Cu   /* s16[16] par piste : dernier segment (+92 de la fiche) */
#define HP_TBL_SPEED        0x8009208Cu   /* 2 x 16 pistes x 8 places : s32 vitesse de base */
#define HP_TBL_LEVEL        0x8009230Cu   /* 2 x 16 pistes x 8 places : s16 niveau (+94 de la fiche) */
#define HP_TBL_SPEED_PCT    0x8009244Cu   /* s16[10] par piste : pourcentage de la vitesse de base */
#define HP_RACER_SET        0x80093D7Cu   /* s32 : jeu de tables des concurrents (0 ou 1) */
#define HP_OBJ_LISTS        0x8009ABB8u   /* u32 : listes d'objets (+3 u8 : nombre) (TRACK_OBJ_LIST de hp_de_sbc1_b.c) */
#define HP_OBJ_LISTS_B      0x8009ABBCu   /* u32 : seconde liste d'objets (TRACK_OBJ_LIST2) */
#define HP_TRACK_PACK       0x8009ABC0u   /* u32 : paquet de la piste (+4, +8, +12, +16, +20, +24, +108) */
#define HP_TRACK_EXTRA      0x8009ABCCu   /* u32 : troisième table du paquet de la piste (+12) */
#define HP_MODEL_PACK       0x8009ABD0u   /* u32 : paquet des modèles (OBJ_CTX_0 de hp_de_sbc1_b.c) */
#define HP_OBJ_LISTS_A      0x8009ABD4u   /* u32 : paquet des listes d'objets */
#define HP_TRACK_MODEL      0x8009ABDCu   /* u32 : modèle du décor (TMD) */
#define HP_EXTRA_MODEL2     0x8009BE6Cu   /* u32 : modèle particulier des pistes 9 et 13 (HP_FX_OBJ de hp_de_sbc1_a.c) */
#define HP_SKY_MODEL        0x8009BFF8u   /* u32 : modèle du ciel */

/* 0x80063A70 : prépare la fiche f d'un concurrent (slot : place de départ, négative = concurrent de l'ordinateur
 * n° -slot ; id : numéro du personnage, remplacé par 12 et 13 aux places 5 et 6) : dernier segment, niveau,
 * vitesse, attente (a4, 0 : -1) ; modèles du rider (a5..a7). Comme free_initRacers (free_b.c), sans la variante
 * de couleurs (le 2e argument n'est pas lu). */
static void hp_initRacers(u32 f, s32 slot, u32 id, u32 a4, u32 a5, u32 a6, u32 a7) {
    /* l'origine copie ses tables sur sa pile et lit les copies : de même (piste hors table = lecture plus loin) */
    u32 ta = SP + 16, tsp = SP + 48, tb = SP + 688, tpct = SP + 1008;
    for (int k = 0; k < 32; k++) wr8(ta + k, rd8(HP_TBL_GOAL + k));
    for (int k = 0; k < 640; k += 4) wr32(tsp + k, rd32(HP_TBL_SPEED + k));
    for (int k = 0; k < 320; k++) wr8(tb + k, rd8(HP_TBL_LEVEL + k));
    for (int k = 0; k < 20; k++) wr8(tpct + k, rd8(HP_TBL_SPEED_PCT + k));
    s32 course = rds16(rd32(HP_COURSE) + 20);
    u32 objs = CALL1(MALLOC, 1268);
    s32 cpu = 0;
    if (slot < 0) { cpu = -slot; slot = ~slot; }
    s32 set = rds32(HP_RACER_SET);
    s16 level = rds16(tb + 160 * (u32)set + 16 * (u32)course + 2 * (u32)slot);
    u32 speed = rd32(tsp + 320 * (u32)set + 32 * (u32)course + 4 * (u32)slot);
    wr16(f + 0, 1);
    wr8(f + 2, 255);
    wr32(f + 84, HP_START_SLOTS + 16 * (u32)slot);
    wr16(f + 102, 0xFFFF);
    wr8(f + 3, (u8)slot);
    wr16(f + 88, (u16)(cpu + 1));
    wr8(f + 90, (u8)cpu);
    wr8(f + 91, 0);
    if (slot == 5) id = 12;
    if (slot == 6) id = 13;
    wr32(f + 4, id);
    wr32(f + 4 + 68, 0);
    wr32(f + 4 + 72, 0);
    CALL2(HP_RIDER_STATS, f + 4, 0);
    wr16(f + 94, (u16)level);
    wr16(f + 92, rd16(ta + 2 * (u32)course));
    s32 v = (s32)(speed * (u32)(s32)rds16(tpct + 2 * (u32)course));
    wr32(f + 108, 0);
    wr16(f + 96, 25);
    wr16(f + 98, 0);
    wr32(f + 104, (u32)(v / 100));
    wr16(f + 100, a4 ? (u16)a4 : 0xFFFF);
    wr32(objs + 16, a5);
    wr32(objs + 20, a6);
    wr32(objs + 24, a7);
    CALL4(HP_INIT_OBJECTS, objs, 0, cpu != 0, slot == 6 ? (u32)-1 : 0);
    for (int k = 0; k < 16; k += 4) wr32(f + 112 + k, rd32(objs + k));
    wr16(f + 4740, rd16(objs + 1260));
    wr32(f + 4736, rd32(objs + 1264));
    CALL1(HEAP_FREE, objs);
}

/* envoie l'image n du paquet en VRAM (palette en cx, cy ; image en x, y), puis attend la fin du dessin */
static void hp_upload_tim(u32 pack, s32 n, u32 cx, u32 cy, u32 x, u32 y) {
    wr32(SP + 16, y);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * (u32)n), cx, cy, x);
    CALL1(DRAW_SYNC, 0);
}

/* 0x80062C4C : met en place les fichiers chargés pour la course (files : tableau des blocs chargés, prm : réglages
 * des deux joueurs, +20 piste) : image du rider, planches et tenues en VRAM, modèles, listes d'objets, paquet de la
 * piste (décor, ciel, objet particulier), puis tampons de la piste. Comme free_load_race_data (free_a.c), avec une
 * seule image de rider (files +32 ; le paquet des images est en +28) et les paquets des modèles relogés ici. */
static void hp_load_race_data(u32 files, u32 prm) {
    SP -= 184;
    s32 course = rds16(prm + 20);
    s32 who1 = rds16(prm), who2 = rds16(prm + 10);
    s32 board1 = rds16(prm + 8) + 4, board2 = rds16(prm + 18) + 4;
    s32 outfit1 = (s16)(rds16(prm + 2) / 3) + 1, outfit2 = (s16)(rds16(prm + 12) / 3) + 1;
    u32 flip1 = rds16(RIDER_FLIPPED + 2 * who1) ? (u32)-1 : 0;
    u32 flip2 = rds16(RIDER_FLIPPED + 2 * rds16(prm + 10)) ? (u32)-1 : 0;
    /* image du rider (image, x et y de la palette, x et y en VRAM) */
    wr32(SP + 16, 0);
    CALL4(UPLOAD_IMAGE, rd32(files + 32), 768, 493, 576);
    CALL1(DRAW_SYNC, 0);
    CALL1(HEAP_FREE, rd32(files + 32));
    u32 pack = rd32(files + 28);
    wr32(files + 32, 0);
    CALL1(HP_RELOCATE, pack);
    if (who1 != 5) {                                  /* planche et tenue du joueur 1 */
        hp_upload_tim(pack, board1, 768, 495, 512, 0);
        if (outfit1 < 4) hp_upload_tim(pack, outfit1, 768, 496, 512, 128);
    }
    if (who2 != 5) {                                  /* du joueur 2 */
        hp_upload_tim(pack, board2, 768, 502, 512, 64);
        if (outfit2 < 4) hp_upload_tim(pack, outfit2, 768, 503, 544, 128);
    }
    CALL1(HEAP_FREE, rd32(files + 28));
    wr32(files + 28, 0);
    if (rds16(prm + 8) == 23) {                       /* planche 23 : palette et image prises en RAM */
        u32 rect = SP + 104;
        wr16(rect + 4, 256); wr16(rect + 6, 1); wr16(rect + 0, 768); wr16(rect + 2, 495);
        CALL2(LOAD_IMAGE, rect, 0x801F1E00u);
        wr16(rect + 4, 64); wr16(rect + 6, 64); wr16(rect + 0, 512); wr16(rect + 2, 0);
        CALL2(LOAD_IMAGE, rect, 0x801F2000u);
    }
    CALL2(HP_MIRROR_TEXTURES, flip1, flip2);
    wr32(HP_MODEL_PACK, rd32(files + 16));
    CALL1(HP_RELOCATE, rd32(files + 16));
    u32 p = rd32(files + 20);
    wr32(HP_OBJ_LISTS_A, p);
    if (p) CALL1(HP_RELOCATE, p);
    p = rd32(files + 24);
    wr32(HP_OBJ_LISTS_B, p);
    if (p) CALL1(HP_RELOCATE, p);
    wr32(HP_OBJ_LISTS, rd32(HP_OBJ_LISTS_A));
    static const u32 lists[2] = { HP_OBJ_LISTS, HP_OBJ_LISTS_B };
    for (int l = 0; l < 2; l++) {                     /* prépare chaque objet des deux listes (+3 : nombre) */
        u32 q = rd32(lists[l]);
        if (q == 0) continue;
        u32 n = rd8(q + 3);
        for (u32 k = 1; k <= n; k++) CALL1(HP_PREP_OBJECT, rd32(rd32(lists[l]) + 4 * k));
    }
    wr32(HP_TRACK_PACK, rd32(files + 12));
    CALL1(HP_RELOCATE, rd32(files + 12));
    u32 tp = rd32(HP_TRACK_PACK);
    wr32(HP_TRACK_INFO, rd32(tp + 4));
    wr32(HP_RACE_INFO, rd32(tp + 8));
    wr32(HP_TRACK_EXTRA, rd32(tp + 12));
    CALL2(HP_TRACK_SEGS, rd32(tp + 8), rd32(tp + 12));
    u32 model = rd32(rd32(HP_TRACK_PACK) + 24);
    wr32(HP_TRACK_MODEL, model);
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    CALL3(GS_LINK_OBJECT4, rd32(HP_TRACK_MODEL) + 12, HP_TRACK_DOBJ, 0);
    tp = rd32(HP_TRACK_PACK);
    wr32(HP_TRACK_DOBJ + 4, HP_TRACK_COORD);
    wr32(HP_TRACK_DOBJ, 0);
    u32 sky = rd32(tp + 20);
    wr32(HP_SKY_MODEL, sky);
    CALL1(GS_MAP_MODELING_DATA, sky + 4);
    if (course == 9 || course == 13) {
        wr32(HP_EXTRA_MODEL, 0);
        wr32(HP_EXTRA_MODEL2, rd32(rd32(HP_TRACK_PACK) + (course == 9 ? 16 : 108)));
    } else if (course >= 3 && course < 5) {
        u32 m = rd32(rd32(HP_TRACK_PACK) + 16);
        wr32(HP_EXTRA_MODEL2, 0);
        wr32(HP_EXTRA_MODEL, m);
    } else {
        wr32(HP_EXTRA_MODEL, 0);
        wr32(HP_EXTRA_MODEL2, 0);
    }
    if (rd32(HP_EXTRA_MODEL) != 0) CALL1(GS_MAP_MODELING_DATA, rd32(HP_EXTRA_MODEL) + 4);
    CALL0(HP_ALLOC_TRACK_BUFS);
    SP += 184;
}

static void hp_free_race_(void)          { hp_free_race(); }
static void hp_allocTrackBuffers_(void)  { FRAME(24, V0 = hp_allocTrackBuffers()); }
static void hp_free_track_bufs_(void)    { hp_free_track_bufs(); }
static void hp_reset_objects_(void)      { hp_reset_objects(A0); }
static void hp_rider_slide_sound_(void)  { hp_rider_slide_sound(A0, A1); }
static void hp_update_ranking_(void)     { hp_update_ranking(); }
static void hp_set_camera_mode_(void)    { FRAME(24, hp_set_camera_mode(A0, A1)); }
static void hp_camera_filter_(void)      { V0 = (u32)hp_camera_filter(A0, (s32)A1, (s32)A2); }
static void hp_apply_gravity_(void)      { hp_apply_gravity(A0); }
static void hp_limit_speed_(void)        { FRAME(56, hp_limit_speed(A0, (s32)A1, (s32)A2, (s32)A3)); }
static void hp_steer_velocity_(void)     { FRAME(56, V0 = hp_steer_velocity(A0, (s32)A1, (s32)A2)); }
static void hp_slope_average_(void)      { FRAME(48, V0 = hp_slope_average(A0)); }
static void hp_jump_start_(void)         { hp_jump_start(A0, A1); }

static void hp_draw_objects_(void)       { hp_draw_objects(A0, A1, A2); }
static void hp_rider_fx_(void)           { hp_rider_fx(A0, A1, A2, A3); }
static void hp_lap_times_(void)          { V0 = hp_lap_times(A0, A1); }
static void hp_init_rider_(void)         { hp_init_rider(A0, A1, (s32)A2, (s32)A3); }
static void hp_resetRider_(void)         { hp_resetRider(A0, A1); }
static void hp_rider_nudge_(void)        { hp_rider_nudge(A0, (s32)A1); }
static void hp_update_camera_(void)      { V0 = hp_update_camera(A0, A1); }
static void hp_rider_fx2_(void)          { hp_rider_fx2(A0, A1, A2, A3); }
static void hp_draw_player_view_(void)   { V0 = hp_draw_player_view(A0, A1, A2, A3); }
static void hp_end_frame_(void)          { hp_end_frame(A0, A1, A2); }

static void hp_camera_follow_(void)      { hp_camera_follow(A0, A1, A2); }
static void hp_alloc_race_(void)         { V0 = hp_alloc_race(); }
static void hp_rider_setup_(void)        { hp_rider_setup(A0, A1, A2, A3, (s32)game_arg(4), game_arg(5)); }
static void hp_initRace_(void)           { hp_initRace(A0, (s32)A1, A2, A3); }
static void hp_init_race_(void)          { hp_init_race((s32)A0, A1, A2, A3); }
static void hp_initRacers_(void) {
    u32 a4 = game_arg(4), a5 = game_arg(5), a6 = game_arg(6), a7 = game_arg(7);
    SP -= 1080; hp_initRacers(A0, (s32)A2, A3, a4, a5, a6, a7); SP += 1080;
}
static void hp_load_race_data_(void)     { hp_load_race_data(A0, A1); }

const GameFn game_hp_a[] = {
    { 0x8005BA30,  49, 0xB8F63D11, hp_free_race_,         "hp_free_race",         0,      310 },
    { 0x8005E9F0,  16, 0x108CE264, hp_reset_objects_,     "hp_reset_objects",     0,      154 },
    { 0x8005EA30,  71, 0xBE8165A8, hp_rider_slide_sound_, "hp_rider_slide_sound", 0,      1186 },
    { 0x8005EE10, 171, 0xE8DE0782, hp_update_ranking_,    "hp_update_ranking",    0,      131 },
    { 0x8005FF48, 166, 0x452D7722, hp_set_camera_mode_,   "hp_set_camera_mode",   0,      57 },
    { 0x8006022C, 124, 0x1F2B2484, hp_camera_filter_,     "hp_camera_filter",     OUT_V0, 125 },
    { 0x80061848, 242, 0x5CCBCF9E, hp_apply_gravity_,     "hp_apply_gravity",     0,      460 },
    { 0x80061C10, 156, 0x27D83782, hp_limit_speed_,       "hp_limit_speed",       0,      102 },
    { 0x80061E80, 109, 0x81DE522D, hp_steer_velocity_,    "hp_steer_velocity",    OUT_V0, 191 },
    { 0x80062034,  90, 0xAE990EB4, hp_slope_average_,     "hp_slope_average",     OUT_V0, 731 },
    { 0x8006219C,  25, 0x6BB5CFF7, hp_jump_start_,        "hp_jump_start",        0,      21 },
    { 0x80063220,  30, 0x85318FE9, hp_allocTrackBuffers_, "hp_allocTrackBuffers", OUT_V0, 214 },
    { 0x80063298,  14, 0xA5AB1C4B, hp_free_track_bufs_,   "hp_free_track_bufs",   0,      81 },
    { 0x8005D4B4, 114, 0x9F20940C, hp_end_frame_,         "hp_end_frame",         0,      300 },
    { 0x8005D67C, 261, 0x555240F7, hp_draw_player_view_,  "hp_draw_player_view",  OUT_V0, 192596 },
    { 0x8005E410, 143, 0x3BED02EE, hp_draw_objects_,      "hp_draw_objects",      0,      23250 },
    { 0x8005EB4C, 122, 0x57572BED, hp_rider_fx2_,         "hp_rider_fx2",         0,      475 },
    { 0x8005ED34,  55, 0xAE0B00B4, hp_rider_fx_,          "hp_rider_fx",          0,      500 },
    { 0x8005F544, 262, 0xEBE646E8, hp_init_rider_,        "hp_init_rider",        0,      1768 },
    { 0x8005F9A8,  65, 0x9424F8A1, hp_lap_times_,         "hp_lap_times",         OUT_V0, 32 },
    { 0x800613C4, 289, 0xB9E4787F, hp_update_camera_,     "hp_update_camera",     OUT_V0, 1800 },
    { 0x80062200, 105, 0xB566FCB4, hp_rider_nudge_,       "hp_rider_nudge",       0,      201 },
    { 0x80063E7C,  79, 0x5AE94CE8, hp_resetRider_,        "hp_resetRider",        0,      109 },
    { 0x8005B284, 332, 0xF0BC498B, hp_init_race_,         "hp_init_race",         0,      47309 },
    { 0x8005B7B4, 159, 0xCED5FDBA, hp_alloc_race_,        "hp_alloc_race",        OUT_V0, 62914 },
    { 0x80060A48, 192, 0x34814EF4, hp_camera_follow_,     "hp_camera_follow",     0,      483 },
    { 0x8006296C, 184, 0xF9300761, hp_initRace_,          "hp_initRace",          0,      123231 },
    { 0x80063FB8, 484, 0x95E5DE10, hp_rider_setup_,       "hp_rider_setup",       0,      4200 },
    { 0x80063A70, 259, 0xC8507F34, hp_initRacers_,        "hp_initRacers",        0,      40638 },
    { 0x80062C4C, 373, 0xF17C5B1D, hp_load_race_data_,    "hp_load_race_data",    0,      24018 },
    { 0 } };
