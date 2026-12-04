/* Overlay de la course OMT (OMT.BIN, chargé à 0x8005AEA8 comme SBC1, appelé sur le parcours hasard27) : fonctions
 * réécrites à la main d'après leurs sœurs déjà lisibles de SBC1, FREE et BP (même code, adresses et rider d'OMT).
 *
 * Le rider d'OMT a la disposition de celui de SBC1 : +3148 s16 sens (à l'envers), +18640.. poussée (3 x s32).
 * Les copies automatiques (omt_de_*.c) nomment déjà beaucoup d'adresses d'OMT : leurs noms sont repris ici. */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions de l'exe */
#define MALLOC              0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define LOAD_IMAGE          0x80029B7Cu   /* LoadImage(rect, pixels) */
#define CMDQ_ADD_BANK1      0x80016AB0u   /* son de la banque 1 ajouté à la file des commandes de son */
#define MEMSET              0x80044D20u
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_GET_LWS          0x8003053Cu   /* GsGetLws(coord, lw, ls) */
#define GS_SORT_OBJECT4     0x80031414u   /* GsSortObject4(objet, ot, décalage) */

/* ------------------------------------------------------------------ fonctions de l'overlay */
#define OMT_RESET_OBJECTS   0x8005EA5Cu   /* omt_reset_objects */
#define OMT_DRAW_SHADOW     0x80069F34u   /* omt_drawShadow : ombre du rider (ot, rider, décalage) */
#define OMT_SCREEN_SPRITE2_SET 0x80074CB0u /* omt_screen_sprite2_set */
#define OMT_BANNER_DRAW     0x8007989Cu   /* omt_banner_draw : annonce du départ */
#define OMT_ROTATE_VECTOR   0x800904F0u   /* omt_rotate_vector : tourne un vecteur s16 par la matrice du rider */
#define OMT_ANIM_COMMAND    0x80091130u   /* omt_anim_command : une commande d'animation */

/* ------------------------------------------------------------------ variables de l'overlay */
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define OMT_OT_SHIFT        0x80093CB0u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define OMT_RIDER_SCALE     0x80099D60u   /* u32[2] : échelle du modèle de chaque rider (4096 = 1) */
#define OMT_COURSE_INFO     0x8009B0C4u   /* pointeur : description de la piste (+8 : nombre de segments) */
#define OMT_RACE_INFO       0x8009B0C8u   /* pointeur : description de la course (+4 : nombre de points) */
#define BUF_360             0x8009B328u   /* u32 : tampon de 360 octets (sprites de l'écran de course) */
#define BUF_216             0x8009B32Cu   /* u32 : tampon de 216 octets */
#define DOME_PTS            0x8009B370u   /* u32 : points du dôme du ciel */
#define CLUT_SAVE           0x8009B6A8u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */
#define OMT_SEG_BUF         0x8009C124u   /* tampon réservé : 16 octets par segment de piste */
#define OMT_PARTICLES_BUF   0x8009C318u   /* u32 : bloc des particules (rendu au tas en fin de course) */
#define OMT_SEG_BUF2        0x8009C328u   /* tampon réservé : 80 octets par point de la course */

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

/* écrit les arguments 5 et suivants d'un appel sur la pile du jeu (cadre frame) */
static void stack_args(u32 frame, int n, const u32 *v) { for (int i = 0; i < n; i++) wr32(frame + 16 + 4 * i, v[i]); }

/* ================================================================== petites fonctions */

/* 0x80064FAC : fonction vide */
static void omt_nop(void) { }

/* 0x8007987C : rend un bloc au tas (simple relais) */
static void omt_free_ptr(void) { SP -= 24; CALL1(HEAP_FREE, A0); SP += 24; }

/* 0x800787BC : rend au tas les points du dôme du ciel */
static void omt_dome_free(void) { SP -= 24; CALL1(HEAP_FREE, rd32(DOME_PTS)); SP += 24; }

/* 0x80078D08 : rend au tas le bloc des particules */
static void omt_particles_free(void) { SP -= 24; CALL1(HEAP_FREE, rd32(OMT_PARTICLES_BUF)); SP += 24; }

/* 0x80074E2C : rend au tas les deux tampons des sprites de l'écran de course */
static void omt_free_bufs_a(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(BUF_360));
    CALL1(HEAP_FREE, rd32(BUF_216));
    SP += 24;
}

/* 0x800631E4 : rend au tas les deux tampons de la piste */
static void omt_free_track_bufs(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(OMT_SEG_BUF));
    CALL1(HEAP_FREE, rd32(OMT_SEG_BUF2));
    SP += 24;
}

/* 0x8006316C : réserve les deux tampons de la piste ; renvoie -1 si tout est réservé, 0 sinon */
static u32 omt_alloc_track_bufs(void) {
    u32 nseg = rd32(rd32(OMT_COURSE_INFO) + 8);
    u32 n = rd16(rd32(OMT_RACE_INFO) + 4);
    u32 p = CALL1(MALLOC, nseg << 4);
    wr32(OMT_SEG_BUF, p);
    if (!p) return 0;
    p = CALL1(MALLOC, n * 80);
    wr32(OMT_SEG_BUF2, p);
    return p ? (u32)-1 : 0;
}
static void omt_alloc_track_bufs_(void) { SP -= 24; V0 = omt_alloc_track_bufs(); SP += 24; }

/* Non faite : 0x80069064 (voix du rider, comme sbc1_say) : jamais appelée sur les parcours de test, donc pas
 * vérifiée. */

/* 0x8006ADD8 : trace l'annonce du départ dans l'entrée 3 de la table d'ordre de l'écran, aux primitives libres */
static void omt_sort_start_banner(void) {
    SP -= 24;
    wr32(GS_PACKET_P, CALL4(OMT_BANNER_DRAW, rd32(A0 + 4) + 12, rd32(GS_PACKET_P), A1, A2));
    SP += 24;
}

/* palettes gardées remises en mémoire vidéo ((768,455) et (784,455), 16 couleurs) : mode 1 : alt dans la
 * première, mode 2 : alt dans la seconde, sinon def dans les deux */
static u32 clut_restore(s16 mode, u32 def, u32 alt) {
    SP -= 32;
    u32 r = SP + 16;
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    u32 a = def, b = def;
    if (mode == 1) a = alt;
    else if (mode == 2) b = alt;
    CALL2(LOAD_IMAGE, r, a);
    wr16(r, 784);
    u32 v = CALL2(LOAD_IMAGE, r, b);
    SP += 32;
    return v;
}
/* 0x8007F564 : la première palette gardée par défaut, la seconde échangée ; 0x8007F620 : l'inverse */
static void omt_clut_restore_(void)  { V0 = clut_restore((s16)A0, CLUT_SAVE, CLUT_SAVE + 64); }
static void omt_clut_restore2_(void) { V0 = clut_restore((s16)A0, CLUT_SAVE + 64, CLUT_SAVE); }

/* exécute le groupe de commandes d'animation keys (+2 : nombre, +4 : instant de départ) si l'instant time est
 * atteint ; renvoie la suite */
static u32 omt_anim_group(u32 time, u32 keys, u32 tbl, u32 list, u32 arg4, u32 arg5) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, arg5);
        keys = CALL4(OMT_ANIM_COMMAND, keys, tbl, list, arg4);
    }
    SP += 64;
    return keys;
}
/* 0x8009108C : pose les objets du groupe */
static void omt_anim_group_(void) { V0 = omt_anim_group(A0, A1, A2, A3, game_arg(4), game_arg(5)); }

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x8006214C (et sa copie exacte 0x800622F0) : petite poussée du rider (+18640.. : 3 x s32) dans une des 4
 * directions de son repère */
static void omt_rider_nudge(u32 r, s32 dir) {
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
    CALL4(OMT_ROTATE_VECTOR, v, v, (u32)f, (u32)x);
    for (int i = 0; i < 3; i++) wr32(r + 18640 + 4 * i, rd32(r + 18640 + 4 * i) + 10000u * (u32)(s32)rds16(v + 2 * i));
    SP += 32;
}
static void omt_rider_nudge_(void) { omt_rider_nudge(A0, (s32)A1); }

/* 0x8005E47C : affiche les objets d'un décor (dans l'ordre ou à l'envers selon +3148), puis l'ombre du rider, à
 * l'échelle du rider idx (la matrice du repère +392 est agrandie le temps de l'affichage) */
static void omt_draw_objects(u32 ot, u32 o, u32 idx) {
    s32 n = rds32(o + 488);
    u32 objs = rd32(o + 484);
    s16 forward = rds16(o + 3148);
    SP -= 192;
    u32 save = SP + 80;                               /* matrice du repère gardée (8 mots) */
    for (int i = 0; i < 8; i++) wr32(save + 4 * i, rd32(o + 396 + 4 * i));
    s32 shift = rds32(OMT_OT_SHIFT) + 3;
    u32 scale = SP + 128, vec = SP + 112;             /* VECTOR d'échelle (et sa copie passée) */
    CALL3(MEMSET, scale, 0, 16);
    u32 k = rd32(OMT_RIDER_SCALE + 4 * idx);
    wr32(scale, k); wr32(scale + 4, k); wr32(scale + 8, k);
    for (int i = 0; i < 4; i++) wr32(vec + 4 * i, rd32(scale + 4 * i));
    CALL2(SCALE_MATRIX, o + 396, vec);
    CALL1(OMT_RESET_OBJECTS, o);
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
    CALL3(OMT_DRAW_SHADOW, ot, o, (u32)shift);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - 16);
    for (int i = 0; i < 8; i++) wr32(o + 396 + 4 * i, rd32(save + 4 * i));
    SP += 192;
}
static void omt_draw_objects_(void) { omt_draw_objects(A0, A1, A2); }

/* 0x8007487C : prépare les 18 sprites de l'écran de course (tampons BUF_360 / BUF_216) : image (u, v), palette
 * (cx, cy), taille, position à l'écran (par rapport au centre) ; le sprite 0 est teinté. Même table que SBC1, sauf
 * le sprite 16 (autre image et autre palette). */
static void omt_hud2_init(void) {
    static const s16 s[18][8] = {
        /* u,   v,   cx,  cy,  w,   h,   x,    y */
        { 362, 400, 784, 460,  24, 16,  112,   96 }, { 372, 400, 880, 460,  16, 16, -112,   80 },
        { 428, 400, 976, 460,  16, 16, -132,  104 }, { 420, 256, 944, 460,  48, 12,   84, -112 },
        { 426, 292, 960, 460,  24,  8,   60,  -99 }, { 426, 300, 960, 460,  24,  8, -152,  -87 },
        { 426, 308, 960, 460,  24,  8, -152,  -78 }, { 412, 308, 960, 460,  24,  8, -152,  -69 },
        { 420, 292, 960, 460,  24,  8,   60,  -81 }, { 404, 304, 848, 460,  32, 12, -152, -100 },
        { 400, 388, 912, 460,  64, 12, -144,  -60 }, { 320, 176, 848, 467,  64, 12, -144, -100 },
        { 320, 228, 912, 467,  64, 12, -144, -100 }, { 352, 400, 832, 464,  40, 12,    0,    0 },
        { 320,   0, 768, 466,  40, 12, -152,  -87 }, { 330,   0, 784, 466,  64, 12, -152,  -74 },
        { 320, 216, 992, 466,  88, 24,   64, -120 }, { 336, 228, 928, 467, 108, 20,  -54,   24 } };
    SP -= 80;
    for (u32 n = 0; n < 18; n++) {
        const s16 *a = s[n];
        stack_args(SP, 6, (const u32[]){ (u32)a[3], (u32)a[4], (u32)a[5], (u32)(s32)a[6], (u32)(s32)a[7], 0 });
        CALL4(OMT_SCREEN_SPRITE2_SET, n, (u32)a[0], (u32)a[1], (u32)a[2]);
        if (n == 0) {
            wr8(rd32(BUF_360) + 4, 44); wr8(rd32(BUF_360) + 5, 100); wr8(rd32(BUF_360) + 6, 60);
        }
    }
    SP += 80;
}

/* ================================================================== caméra */

#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe à 12 bits */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define GS_SET_REF_VIEW2    0x80030984u   /* GsSetRefView2(v) : vue {vp xyz, vr xyz, rz, super} */
#define LIGHT_ANGLES        0x80059160u   /* angles des lumières de la course */
#define OMT_SET_CAMERA_MODE 0x8005FE5Cu   /* omt_set_camera_mode (rider, mode) */
#define OMT_CAMERA_FIRST    0x80060330u   /* caméra subjective (rider, valeur gardée +400, actif) */
#define OMT_CAMERA_FOLLOW   0x8006095Cu   /* omt_camera_follow : caméra qui suit le rider (rider, distance, actif) */
#define OMT_CAMERA_IDLE     0x800610E8u   /* caméra quand le rider n'est pas en course (+18712 : +100 >= 0) */
#define OMT_CAMERA_SCRIPTED 0x8007FF10u   /* caméra du mode 5 propre à OMT (5 893 mots : plans fixes par zone de la
                                           * piste, table de 36 octets en 0x8009BDEC, nombre en 0x8009BDE8) */

/* 0x80061310 : caméra du rider r à chaque image. La caméra (+1752) commence par une vue GsRVIEW2 en +12 (vp +12..+20,
 * vr +24..+32, rz +36, super +40) ; +0 s16 mode, +8 s16 étape de la transition vers le mode 1 (-1 : aucune).
 * Renvoie -1 (0 si le rider n'est pas encore en course) ; en mode 5, ce que rend la caméra scriptée d'OMT (c'est
 * la seule différence avec la caméra de SBC1). */
static u32 omt_update_camera(u32 r, u32 on) {
    u32 cam = rd32(r + 1752);
    s32 lean = rds16(r + 1858), lean0 = rds16(r + 1856);
    s32 cmode = rds16(cam);
    u32 ret = 0, roll = 0;
    SP -= 56;                                         /* même cadre que le jeu : les appelées lisent des mots de pile
                                                         jamais écrits (bourrage des SVECTOR) */
    if (rds16(rd32(r + 18712) + 100) >= 0) {
        CALL2(OMT_CAMERA_IDLE, r, on);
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
            CALL2(OMT_SET_CAMERA_MODE, r, (u32)cmode);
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
        CALL3(OMT_CAMERA_FOLLOW, r, (u32)((s32)((u32)d * 17) / 11), on);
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
        wr32(cam + 400, CALL3(OMT_CAMERA_FIRST, r, rd32(cam + 400), on));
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
    case 5:                                           /* caméra scriptée d'OMT */
        ret = CALL1(OMT_CAMERA_SCRIPTED, r);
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
static void omt_update_camera_(void) { V0 = omt_update_camera(A0, A1); }

/* ================================================================== fin d'image */

#define VSYNC               0x8003BE30u   /* VSync(n) */
#define RESET_GRAPH         0x800293F8u   /* ResetGraph(mode) */
#define DRAW_OTAG           0x80029EB8u   /* DrawOTag(ot) */
#define GS_SORT_CLEAR       0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_SET_OFFSET       0x8002E3FCu   /* GsSetOffset(x, y) */
#define GS_SET_CLIP         0x8002E4F4u   /* GsSetClip(rect) */
#define GS_SWAP_DISP_BUFF   0x8002E574u   /* GsSwapDispBuff() */
#define SNDQ_UPDATE         0x800167D4u   /* sndq_update : file des sons de la voix 17 */
#define CMDQ_PROCESS        0x80016B78u   /* cmdq_process : lance les sons de la file CMDQ */
#define OMT_DRAW_PLAYER_VIEW 0x8005D6D8u  /* omt_draw_player_view : vue d'un joueur ; -1 s'il n'y a pas de décor */
#define OMT_SORT_BG_TILE    0x8005DAFCu   /* TILE de fond (ot, vue, rect, 0, 0, 0) dans la dernière entrée de la table */
#define OMT_RIDER_FX        0x8005ED0Cu   /* omt_rider_fx : effets du rider */
#define OMT_TEXTURE_SCROLL  0x8007F434u   /* omt_texture_scroll : textures qui défilent */
#define OMT_TRACK_COLOR     0x800940B8u   /* 8 octets par piste : +0 r, v, b du fond (GsSortClear), +4 r, v, b du ciel */
#define OMT_SETTING         0x80099D70u   /* s32 : nombre de VBlank par image (VSync de fin d'image) */
#define OMT_VIEW            0x8009B034u   /* s16 : x, y du centre de la vue, puis RECT de découpe (+4) */
#define OMT_TRACK_COPY16    0x8009B05Cu   /* s16 : piste (copie, sert à la couleur du fond) */
#define OMT_RIDERS          0x8009C128u   /* u32[] : riders (le 1er : joueur) */
#define OMT_CUR_OT          0x8009C31Cu   /* u32 : GsOT de l'image en cours */

/* 0x8005D510 : une image de la course : effets du rider, vue du joueur dans la table d'ordre, textures qui
 * défilent (rider suivi = rider affiché), attente de OMT_SETTING VBlank (2 en mode 3 quand le rider est au sol),
 * échange des tampons, puis fond (couleur de la piste s'il n'y a pas de décor, sinon un TILE) et envoi de la
 * table d'ordre ; sons de l'image. Coût déclaré : 1000 (le million d'instructions mesuré est l'attente de la
 * VSync, qui reste dans le code d'origine appelé et fait avancer le temps elle-même) */
static void omt_end_frame(u32 rider, u32 shown, u32 follow) {
    SP -= 56;
    CALL4(OMT_RIDER_FX, rd32(OMT_CUR_OT), rd32(OMT_RIDERS), rider, shown);
    wr32(SP + 16, follow);
    s32 view = (s32)CALL4(OMT_DRAW_PLAYER_VIEW, rd32(OMT_CUR_OT), 0, rider, shown);
    wr32(SP + 24, (u32)view);
    if (rider == shown) CALL0(OMT_TEXTURE_SCROLL);
    if (shown == 3 && rds16(rd32(OMT_RIDERS) + 150) == 0) wr32(OMT_SETTING, 2);
    CALL1(VSYNC, rd32(OMT_SETTING));
    CALL1(RESET_GRAPH, 1);
    CALL0(GS_SWAP_DISP_BUFF);
    /* une seule vue (le jeu prévoit une boucle sur les vues de l'écran partagé) */
    CALL2(GS_SET_OFFSET, (u32)(s32)rds16(OMT_VIEW), (u32)(s32)rds16(OMT_VIEW + 2));
    u32 clip = OMT_VIEW + 4;
    CALL1(GS_SET_CLIP, clip);
    if (view == -1) {
        u32 bg = OMT_TRACK_COLOR + 8 * (u32)(s32)rds16(OMT_TRACK_COPY16);
        CALL4(GS_SORT_CLEAR, rd8(bg), rd8(bg + 1), rd8(bg + 2), rd32(OMT_CUR_OT));
    } else {
        wr32(SP + 16, 0); wr32(SP + 20, 0);
        CALL4(OMT_SORT_BG_TILE, rd32(OMT_CUR_OT), 0, clip, 0);
    }
    CALL1(DRAW_OTAG, rd32(rd32(OMT_CUR_OT) + 4) + 8188);
    CALL0(SNDQ_UPDATE);
    CALL0(CMDQ_PROCESS);
    SP += 56;
}
static void omt_end_frame_(void) { omt_end_frame(A0, A1, A2); }

/* ================================================================== préparation de la course */

#define OMT_INIT_OBJECTS    0x80064694u   /* omt_initTrackObjects : objets de la piste d'un rider (r + 484, r + 3160,
                                           * second, Snowman) */
#define OMT_DOME_INIT       0x800779ACu   /* omt_dome_init : couleur (r, v, b) et deux paramètres du ciel de la piste */
#define OMT_PARTICLES_NEW   0x80078D30u   /* omt_particles_new (n, couleur) : groupe de particules */
#define OMT_PARTICLES_RESET 0x800797F4u   /* omt_particles_reset : remet à zéro un groupe de particules */
#define S_PPT               0x80092080u   /* 3 octets « ppt » : couleur des particules de la piste 6 */
#define OMT_TRACK_SKY_PARAM 0x80094138u   /* 2 x s16 par piste */
#define OMT_RIDER_EXTRA     0x80099D74u   /* u32[] : bloc de 440 octets par rider */
#define OMT_PLAYER_DATA     0x80099D7Cu   /* 4744 octets par joueur (+128, +896, +3456 : blocs donnés au rider) */
#define OMT_OT_TAGS         0x8009B02Cu   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define OMT_PLACED          0x8009B04Cu   /* u32 : 20 numéros d'objets affichés */
#define OMT_COURSE          0x8009C36Cu   /* u32 : description de la course (+0 s16 personnage, +10 s16 second
                                           * personnage, +20 s16 piste) */

/* 0x8005B7B8 : réserve la mémoire de la course (le rider, son bloc annexe et ses particules, tables d'ordre, objets
 * placés) puis pose la couleur du ciel de la piste ; renvoie -1, ou 0 si la mémoire manque. Comme celle de FREE,
 * mais avec un seul rider. */
static u32 omt_alloc_race(void) {
    u32 course = rd32(OMT_COURSE);
    s32 who0 = rds16(course);                         /* personnage du joueur 1 */
    s32 track = rds16(course + 20);
    u32 ret = 0;
    SP -= 72;
    u32 name = SP + 24;                               /* copie de la couleur « ppt » sur la pile */
    for (int k = 0; k < 4; k++) wr8(name + k, rd8(S_PPT + k));
    for (int i = 0; i < 1; i++) {
        u32 slot = OMT_RIDERS + 4 * i;
        wr32(slot, CALL1(MALLOC, 18716));
        u32 extra = CALL1(MALLOC, 440);
        wr32(OMT_RIDER_EXTRA + 4 * i, extra);
        if (rd32(slot) == 0 || extra == 0) goto out;
        wr32(rd32(slot) + 18700, CALL2(OMT_PARTICLES_NEW, 8, rds16(rd32(OMT_COURSE) + 20) == 6 ? name : 0));
        CALL1(OMT_PARTICLES_RESET, rd32(rd32(slot) + 18700));
        u32 pd = OMT_PLAYER_DATA + 4744 * (u32)i;
        wr32(rd32(slot) + 500, pd + 128);
        wr32(rd32(slot) + 504, pd + 896);
        wr32(rd32(slot) + 508, pd + 3456);
        s32 who = i == 0 ? who0 : rds16(rd32(OMT_COURSE) + 10);
        u32 r = rd32(slot);
        CALL4(OMT_INIT_OBJECTS, r + 484, r + 3160, i != 0, who == 6 ? (u32)-1 : 0);
    }
    for (int i = 0; i < 1; i++) {                     /* les deux tables d'ordre */
        u32 p = CALL1(MALLOC, 8384);
        wr32(OMT_OT_TAGS + 8 * i, p);
        if (!p) goto out;
        p = CALL1(MALLOC, 8384);
        wr32(OMT_OT_TAGS + 4 + 8 * i, p);
        if (!p) goto out;
    }
    u32 p = CALL1(MALLOC, 80);
    wr32(OMT_PLACED, p);
    if (!p) goto out;
    wr16(OMT_TRACK_COPY16, (u16)track);
    wr32(SP + 16, (u32)(s32)rds16(OMT_TRACK_SKY_PARAM + 4 * track + 2));
    CALL4(OMT_DOME_INIT, rd8(OMT_TRACK_COLOR + 8 * track + 4), rd8(OMT_TRACK_COLOR + 8 * track + 5),
          rd8(OMT_TRACK_COLOR + 8 * track + 6), (u32)(s32)rds16(OMT_TRACK_SKY_PARAM + 4 * track));
    ret = (u32)-1;
out:
    SP += 72;
    return ret;
}
static void omt_alloc_race_(void) { V0 = omt_alloc_race(); }

#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_DRAW_MODE       0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define OMT_COUNTER_FN      0x8005BB90u   /* omt_counter */
#define OMT_SET_SETTING     0x8005BC30u   /* omt_set_setting */
#define OMT_SET_VIEWS       0x8005BE00u   /* omt_set_views */
#define OMT_INIT_RIDER      0x8005F4C4u   /* omt_init_rider (rider, données du joueur, 0, 0) */
#define OMT_OT_INIT         0x800634ACu   /* « omt_ringInit » : prépare un GsOT (ot, étiquettes, longueur) */
#define OMT_RIDER_SETUP     0x80063F04u   /* omt_rider_setup */
#define OMT_VIEW_POINT      0x80099D50u   /* vue de la caméra passée à GS_SET_VIEW */
#define OMT_RACE_FLAG54     0x80099D68u
#define OMT_RACE_FLAG58     0x80099D6Cu
#define OMT_RIDER_EXTRA0    0x80099D78u   /* copie de OMT_RIDER_EXTRA[0] */
#define OMT_SCRATCH_IDX     0x80093CB4u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define OMT_KIND_TABLE      0x80093CB8u   /* 60 octets par genre de course : 10 x { s16, s16, s16 drapeau } */
#define OMT_GS_OT           0x8009B004u   /* 2 x GsOT (20 octets) : tables d'ordre des deux tampons */
#define OMT_SHOW_FX_D       0x8009B050u   /* s16 : effet D affiché */
#define OMT_KIND_ENTRY      0x8009B054u   /* u32 : entrée de OMT_KIND_TABLE de la course */
#define OMT_RACE_FLAG44     0x8009B058u
#define OMT_FADE_TILE       0x8009B060u   /* 2 x TILE (16 octets) semi-transparents plein écran */
#define OMT_FADE_MODE       0x8009B080u   /* 2 x DR_MODE (12 octets) */
#define OMT_SNOW_ON         0x8009B098u   /* u32 : particules affichées (suivi de 5 mots remis à zéro) */
#define OMT_FADE_BYTE0      0x8009C3A0u   /* octet remis à 0 avec le premier voile */
#define OMT_FADE_BYTE1      0x8009C368u   /* octet remis à 0 avec le second voile */
#define OMT_PLACE_ARG       0x8009C374u   /* u32 : argument de l'affichage du décor (18 dans OMT) */
#define OMT_PAUSE_MENU      0x8009C4F0u   /* 6 mots : textes du menu de pause */
#define S_CONTINUE          0x8009205Cu   /* textes du menu de pause : « Continue » */
#define S_EXIT              0x80092068u   /* « Exit » */
#define S_RESTART           0x80092070u   /* « Restart » */
#define S_SELECT            0x80092078u   /* « Select » */

/* 0x8005B284 : prépare la course : compteurs, tables d'ordre, vues, joueur et rider, tables du genre de course,
 * voiles de fondu, menu de pause (4 choix), échelle de la vue et du modèle du rider (3/4 pour le personnage 5).
 * Comme celle de SBC1, sans les adversaires. */
static void omt_init_race(s32 kind, u32 a1, u32 fx_d, u32 snow) {
    u32 arg4 = game_arg(4);
    SP -= 80;
    wr32(OMT_RACE_FLAG54, 0);
    CALL2(OMT_COUNTER_FN, 0, 0);
    wr32(OMT_RACE_FLAG58, (u32)-1);
    CALL1(OMT_SET_SETTING, 2);
    wr32(OMT_SCRATCH_IDX, 0);
    for (int i = 0; i < 1; i++) {
        CALL3(OMT_OT_INIT, OMT_GS_OT + 40 * i, rd32(OMT_OT_TAGS + 8 * i), 11);
        CALL3(OMT_OT_INIT, OMT_GS_OT + 20 + 40 * i, rd32(OMT_OT_TAGS + 4 + 8 * i), 11);
    }
    CALL1(OMT_SET_VIEWS, 0);
    for (u32 i = 0; i < 1; i++) {                     /* joueurs */
        u32 sel = i == 0 ? 0 : i != 2;
        u32 c = rd32(OMT_COURSE) + 10 * sel;
        s32 x = rds16(c), y = rds16(c + 2);
        if (i != 0) x = ~x;
        u32 pd = OMT_PLAYER_DATA + 4744 * i;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, pd + 128); wr32(SP + 24, pd + 896); wr32(SP + 28, pd + 3456);
        CALL4(0x800639BCu, pd, i, (u32)x, (u32)y);
        if (i == 0) wr8(OMT_PLAYER_DATA + 91, 128);
    }
    wr32(OMT_RIDER_EXTRA0, rd32(OMT_RIDER_EXTRA));
    for (u32 i = 0; i < 1; i++) {                     /* riders */
        wr32(SP + 16, 0); wr32(SP + 20, arg4);
        CALL4(OMT_RIDER_SETUP, rd32(OMT_RIDERS + 4 * i), rd32(OMT_RIDER_EXTRA + 4 * i), a1, 6);
        CALL4(OMT_INIT_RIDER, rd32(OMT_RIDERS + 4 * i), OMT_PLAYER_DATA + 4744 * i, 0, 0);
    }
    u32 kt = OMT_KIND_TABLE + (u32)kind * 60;
    wr32(OMT_KIND_ENTRY, kt);
    for (int k = 0; k < 10; k++) wr16(kt + 6 * k + 4, rds16(kt + 6 * k) >= 0 ? (u16)-1 : 0);
    wr32(OMT_RACE_FLAG44, (u32)-1);
    for (u32 n = 0; n < 2; n++) {                     /* deux voiles noirs semi-transparents plein écran */
        s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
        u32 t = OMT_FADE_TILE + 16 * n;
        wr8(n == 0 ? OMT_FADE_BYTE0 : OMT_FADE_BYTE1, 0);
        wr8(t + 3, 3); wr8(t + 4, 0); wr8(t + 5, 0); wr8(t + 6, 0); wr8(t + 7, 0x62);
        wr16(t + 8, (u16)(-w / 2)); wr16(t + 10, (u16)(-h / 2)); wr16(t + 12, (u16)w); wr16(t + 14, (u16)h);
        u32 tp = CALL4(GET_TPAGE, 0, n + 1, 0, 0);
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, OMT_FADE_MODE + 12 * n, 0, 0, tp & 0xffff);
    }
    for (int i = 0; i < 6; i++) wr32(OMT_PAUSE_MENU + 4 * i, 0);
    wr32(OMT_PAUSE_MENU + 8, S_CONTINUE);
    wr32(OMT_PAUSE_MENU + 12, S_RESTART);
    wr32(OMT_PAUSE_MENU + 16, S_SELECT);
    wr32(OMT_PAUSE_MENU + 20, S_EXIT);
    wr32(OMT_PLACE_ARG, 18);
    u16 sc = (u16)(4096 >> (rd32(OMT_OT_SHIFT) & 31));
    wr16(OMT_VIEW_POINT, 4096); wr16(OMT_VIEW_POINT + 2, 4096); wr16(OMT_VIEW_POINT + 4, 4096);
    wr16(OMT_SHOW_FX_D, (u16)fx_d);
    wr32(OMT_SNOW_ON, snow);
    wr16(OMT_VIEW_POINT + 8, sc); wr16(OMT_VIEW_POINT + 10, sc); wr16(OMT_VIEW_POINT + 12, sc);
    for (int i = 0; i < 1; i++)                       /* échelle du modèle : 3/4 pour le personnage 5 */
        wr32(OMT_RIDER_SCALE + 4 * i, rd8(rd32(rd32(OMT_RIDERS + 4 * i) + 18712) + 3) == 5 ? 3072 : 4096);
    for (int i = 0; i < 5; i++) wr32(OMT_SNOW_ON + 4 + 4 * i, 0);
    SP += 80;
}
static void omt_init_race_(void) { omt_init_race((s32)A0, A1, A2, A3); }

#define RIDER_FLIPPED       0x80010CE4u   /* s16 par personnage (exe) : texture à retourner en miroir */
#define CMDQ_CLEAR          0x80016890u   /* cmdq_clear : vide la file des commandes de son */
#define SNDQ_CLEAR          0x80016730u   /* sndq_clear : vide la file des sons de la voix 17 */
#define OMT_SETUP_LIGHTS    0x80063264u   /* lumières de la piste (piste) */
#define OMT_RESET_RECORD    0x8006321Cu   /* omt_resetRecord (piste) */
#define OMT_INIT_SHADOW_PRIM 0x80069B88u  /* omt_initShadowPrim (ombres) */
#define OMT_COL_RESET       0x8006F9B0u   /* omt_col_reset */
#define OMT_MENU_CURSOR_CLEAR 0x80072F7Cu /* omt_menu_cursor_clear */
#define OMT_PLAYER_SELECT   0x80073A64u   /* omt_player_select (piste) */
#define OMT_RECORD_INIT     0x80073B0Cu   /* omt_record_init (rider, paramètres, 0) */
#define OMT_PADS_CLEAR      0x800747A0u   /* omt_pads_clear */
#define OMT_FX_QUADS_INIT   0x8007E6E4u   /* omt_fx_quads_init (miroir) */
#define OMT_EXTRA_INIT      0x8007F6DCu   /* modèle particulier des pistes 3 et 4 (modèle, piste, fait, miroir) */
#define OMT_SET_GHOST       0x8007FE9Cu   /* omt_set_ghost (0, 1 ou -1 en miroir) */
#define OMT_SET_LIGHTS      0x80090FE4u   /* omt_set_lights (3 lumières) */
#define OMT_EXTRA_DONE      0x80094270u   /* s32 : modèle particulier déjà préparé */
#define OMT_MIRROR          0x800942DCu   /* s32 : -1 si la piste est en miroir */
#define OMT_EXTRA_MODEL     0x8009B140u   /* modèle particulier des pistes 3 et 4 (0 : aucun) */
#define OMT_LIGHTS          0x8009C2E8u   /* 3 GsF_LIGHT de 16 octets (vx, vy, vz, r, g, b) */
#define OMT_RACE_OPTIONS    0x8009C360u   /* pointeur : options (+0 s16, +2 s16 : ombres ?) */
#define OMT_RIDERS_N16      0x8009C12Cu   /* s16 remis à zéro au début de la course */

/* 0x800628B8 : prépare la course (prm : paramètres, mode : mode de jeu) : enregistrement, lumières, rider (nom
 * « USER »), ombre, affichage, objets particuliers de la piste ; two non nul : fantôme (1, ou -1 en miroir) */
static void omt_initRace(u32 prm, s32 mode, u32 two, u32 x) {
    s32 course = rds16(prm + 20);
    u32 flip = rds16(RIDER_FLIPPED + 2 * rds16(prm + 0)) ? (u32)-1 : 0;
    u32 opt0 = two ? (u32)-1 : (rds16(rd32(OMT_RACE_OPTIONS) + 0) ? (u32)-1 : 0);
    u32 opt1 = rds16(rd32(OMT_RACE_OPTIONS) + 2) ? 0xFFFF : 0;
    u32 cpu = (u32)-1;
    SP -= 88;                                       /* même cadre que l'origine */
    CALL1(OMT_RESET_RECORD, (u32)course);
    CALL1(OMT_SETUP_LIGHTS, (u32)course);
    CALL3(OMT_SET_LIGHTS, OMT_LIGHTS, OMT_LIGHTS + 16, OMT_LIGHTS + 32);
    if ((u32)(mode - 2) < 8) {
        if (mode == 6) cpu = 0;
        else {                                      /* le joueur : nom « USER » */
            CALL3(OMT_RECORD_INIT, rd32(OMT_RIDERS), prm, 0);
            u32 p = rd32(OMT_RIDERS);
            wr8(p + 3260, 'U'); wr8(p + 3261, 'S'); wr8(p + 3262, 'E'); wr8(p + 3263, 'R');
        }
    }
    CALL0(OMT_COL_RESET);
    wr32(SP + 16, cpu);
    CALL4(0x8005B284u, (u32)course, flip, (u32)(s32)(s16)opt0, x);     /* omt_init_race */
    CALL1(0x80064FACu, two);                        /* omt_nop */
    CALL1(OMT_INIT_SHADOW_PRIM, (u32)(s32)(s16)opt1);
    CALL0(OMT_MENU_CURSOR_CLEAR);
    CALL1(OMT_PLAYER_SELECT, (u32)course);
    CALL0(OMT_PADS_CLEAR);
    wr16(OMT_RIDERS_N16, 0);
    CALL1(0x8007F564u, 0);                          /* omt_clut_restore */
    if (course >= 3 && course < 5 && rd32(OMT_EXTRA_MODEL) != 0) {
        CALL4(OMT_EXTRA_INIT, rd32(OMT_EXTRA_MODEL), (u32)course, (u32)(s32)rds16(OMT_EXTRA_DONE),
              (u32)(s32)rds16(OMT_MIRROR));
        wr32(OMT_EXTRA_DONE, 1);
    }
    CALL1(OMT_FX_QUADS_INIT, (u32)(s32)rds16(OMT_MIRROR));
    CALL1(OMT_SET_GHOST, two == 0 ? 0 : rds32(OMT_MIRROR) == -1 ? (u32)-1 : 1);
    CALL0(SNDQ_CLEAR);
    CALL0(CMDQ_CLEAR);
    SP += 88;
}
static void omt_initRace_(void) { omt_initRace(A0, (s32)A1, A2, A3); }

/* ================================================================== fiche du concurrent */

#define OMT_INIT_TRACK_OBJECTS 0x80064694u /* omt_initTrackObjects (objets, 0, ordinateur, Snowman) */
#define OMT_RIDER_STATS     0x80064FB4u   /* omt_riderStats : caractéristiques de conduite (r + 4, classe) */
#define OMT_TBL_GOAL        0x80092474u   /* s16[16] par piste : dernier segment (+92 de la fiche) */
#define OMT_TBL_SPEED       0x80092494u   /* 2 x 16 pistes x 8 places : s32 vitesse de base */
#define OMT_TBL_LEVEL       0x80092714u   /* 2 x 16 pistes x 8 places : s16 niveau (+94 de la fiche) */
#define OMT_TBL_SPEED_PCT   0x80092854u   /* s16[10] par piste : pourcentage de la vitesse de base */
#define OMT_START_SLOTS     0x800941F0u   /* 16 octets par place de départ */
#define OMT_RACER_SET       0x800942E0u   /* s32 : jeu de tables des concurrents (0 ou 1) */

/* 0x800639BC : prépare la fiche f d'un concurrent (slot : place de départ, négative = concurrent de l'ordinateur
 * n° -slot ; id : numéro du personnage, remplacé par 12 et 13 aux places 5 et 6) : dernier segment, niveau,
 * vitesse, attente (a4, 0 : -1) ; modèles du rider (a5..a7). Comme free_initRacers (free_b.c), sans la variante
 * de couleurs (le 2e argument n'est pas lu). */
static void omt_initRacers(u32 f, s32 slot, u32 id, u32 a4, u32 a5, u32 a6, u32 a7) {
    /* l'origine copie ses tables sur sa pile et lit les copies : de même (piste hors table = lecture plus loin) */
    u32 ta = SP + 16, tsp = SP + 48, tb = SP + 688, tpct = SP + 1008;
    for (int k = 0; k < 32; k++) wr8(ta + k, rd8(OMT_TBL_GOAL + k));
    for (int k = 0; k < 640; k += 4) wr32(tsp + k, rd32(OMT_TBL_SPEED + k));
    for (int k = 0; k < 320; k++) wr8(tb + k, rd8(OMT_TBL_LEVEL + k));
    for (int k = 0; k < 20; k++) wr8(tpct + k, rd8(OMT_TBL_SPEED_PCT + k));
    s32 course = rds16(rd32(OMT_COURSE) + 20);
    u32 objs = CALL1(MALLOC, 1268);
    s32 cpu = 0;
    if (slot < 0) { cpu = -slot; slot = ~slot; }
    s32 set = rds32(OMT_RACER_SET);
    s16 level = rds16(tb + 160 * (u32)set + 16 * (u32)course + 2 * (u32)slot);
    u32 speed = rd32(tsp + 320 * (u32)set + 32 * (u32)course + 4 * (u32)slot);
    wr16(f + 0, 1);
    wr8(f + 2, 255);
    wr32(f + 84, OMT_START_SLOTS + 16 * (u32)slot);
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
    CALL2(OMT_RIDER_STATS, f + 4, 0);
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
    CALL4(OMT_INIT_TRACK_OBJECTS, objs, 0, cpu != 0, slot == 6 ? (u32)-1 : 0);
    for (int k = 0; k < 16; k += 4) wr32(f + 112 + k, rd32(objs + k));
    wr16(f + 4740, rd16(objs + 1260));
    wr32(f + 4736, rd32(objs + 1264));
    CALL1(HEAP_FREE, objs);
}
static void omt_initRacers_(void) {
    u32 a4 = game_arg(4), a5 = game_arg(5), a6 = game_arg(6), a7 = game_arg(7);
    SP -= 1080; omt_initRacers(A0, (s32)A2, A3, a4, a5, a6, a7); SP += 1080;
}

/* ================================================================== chargement des données de la course */

#define UPLOAD_TIM          0x8001EE44u   /* envoie une image d'un paquet en VRAM (image, x et y de la palette, x, y) */
#define UPLOAD_IMAGE        0x8001F0B4u   /* même chose pour une image seule */
#define DRAW_SYNC           0x800298B8u   /* DrawSync(mode) */
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define OMT_MIRROR_TEXTURES 0x80064A20u   /* textures des riders retournées en miroir (deux drapeaux) */
#define OMT_COL_MESH_SET    0x8006F964u   /* omt_col_mesh_set : maillage de collision de la piste (+8, +12 du paquet) */
#define OMT_RELOC_TABLE     0x8008B394u   /* omt_reloc_table : rend absolus les pointeurs d'un paquet chargé */
#define OMT_RELOC_OFFSETS   0x80091AB4u   /* omt_reloc_offsets : prépare un objet d'une liste */
#define TRACK_OBJ_LIST      0x8009B0B8u   /* pointeur : listes d'objets (+3 u8 : nombre) */
#define TRACK_OBJ_LIST2     0x8009B0BCu   /* pointeur : seconde liste d'objets */
#define OMT_TRACK_PACK      0x8009B0C0u   /* u32 : paquet de la piste (+4, +8, +12, +16, +20, +24, +108) */
#define OMT_TRACK_EXTRA     0x8009B0CCu   /* u32 : +12 du paquet de la piste */
#define OMT_OBJ_CTX_0       0x8009B0D0u   /* u32 : paquet du modèle du rider */
#define OMT_OBJ_CTX_1       0x8009B0D4u   /* u32 : second paquet (0 : aucun) ; ses objets forment TRACK_OBJ_LIST */
#define OMT_TRACK_MODEL     0x8009B0DCu   /* u32 : modèle du décor (+24 du paquet) */
#define OMT_TRACK_DOBJ      0x8009B0E0u   /* GsDOBJ2 du décor (repère en +16) */
#define OMT_EXTRA_MODEL2    0x8009C33Cu   /* u32 : modèle particulier des pistes 9 et 13 */
#define OMT_SKY_MODEL       0x8009C4C4u   /* u32 : modèle du ciel (+20 du paquet) */

/* envoie en VRAM l'image n du paquet pack (palette en (cx, cy), image en (x, y)) et attend la fin du transfert */
static void upload_tim(u32 pack, s32 n, u32 cx, u32 cy, u32 x, u32 y) {
    wr32(SP + 16, y);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * (u32)n), cx, cy, x);
    CALL1(DRAW_SYNC, 0);
}

/* 0x80062B98 : charge les données de la course (comme free_load_race_data, un seul rider) : image du rider,
 * textures des planches et des tenues (sauf pour le personnage 5), paquets des modèles et listes d'objets, paquet
 * de la piste, modèles du décor ; réserve les tampons de la piste */
static void omt_load_race_data(u32 files, u32 prm) {
    SP -= 184;
    s32 course = rds16(prm + 20);
    s32 who1 = rds16(prm), who2 = rds16(prm + 10);
    s32 board1 = rds16(prm + 8) + 4, board2 = rds16(prm + 18) + 4;
    s32 outfit1 = (s16)(rds16(prm + 2) / 3) + 1, outfit2 = (s16)(rds16(prm + 12) / 3) + 1;
    u32 flip1 = rds16(RIDER_FLIPPED + 2 * who1) ? (u32)-1 : 0;
    u32 flip2 = rds16(RIDER_FLIPPED + 2 * rds16(prm + 10)) ? (u32)-1 : 0;
    wr32(SP + 16, 0);                                 /* image du rider (image, x et y de la palette, x et y) */
    CALL4(UPLOAD_IMAGE, rd32(files + 32), 768, 493, 576);
    CALL1(DRAW_SYNC, 0);
    CALL1(HEAP_FREE, rd32(files + 32));
    u32 pack = rd32(files + 28);
    wr32(files + 32, 0);
    CALL1(OMT_RELOC_TABLE, pack);
    if (who1 != 5) {                                  /* planche et tenue du joueur 1 */
        upload_tim(pack, board1, 768, 495, 512, 0);
        if (outfit1 < 4) upload_tim(pack, outfit1, 768, 496, 512, 128);
    }
    if (who2 != 5) {                                  /* du second personnage */
        upload_tim(pack, board2, 768, 502, 512, 64);
        if (outfit2 < 4) upload_tim(pack, outfit2, 768, 503, 544, 128);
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
    CALL2(OMT_MIRROR_TEXTURES, flip1, flip2);
    wr32(OMT_OBJ_CTX_0, rd32(files + 16));
    CALL1(OMT_RELOC_TABLE, rd32(files + 16));
    wr32(OMT_OBJ_CTX_1, rd32(files + 20));
    if (rd32(files + 20)) CALL1(OMT_RELOC_TABLE, rd32(files + 20));
    wr32(TRACK_OBJ_LIST2, rd32(files + 24));
    if (rd32(files + 24)) CALL1(OMT_RELOC_TABLE, rd32(files + 24));
    wr32(TRACK_OBJ_LIST, rd32(OMT_OBJ_CTX_1));
    static const u32 lists[2] = { TRACK_OBJ_LIST, TRACK_OBJ_LIST2 };
    for (int l = 0; l < 2; l++) {                     /* prépare chaque objet des deux listes (+3 : nombre) */
        u32 p = rd32(lists[l]);
        if (p == 0) continue;
        u32 n = rd8(p + 3);
        for (u32 k = 1; k <= n; k++) CALL1(OMT_RELOC_OFFSETS, rd32(rd32(lists[l]) + 4 * k));
    }
    wr32(OMT_TRACK_PACK, rd32(files + 12));
    CALL1(OMT_RELOC_TABLE, rd32(files + 12));
    u32 tp = rd32(OMT_TRACK_PACK);
    wr32(OMT_COURSE_INFO, rd32(tp + 4));
    wr32(OMT_RACE_INFO, rd32(tp + 8));
    wr32(OMT_TRACK_EXTRA, rd32(tp + 12));
    CALL2(OMT_COL_MESH_SET, rd32(tp + 8), rd32(tp + 12));
    u32 model = rd32(rd32(OMT_TRACK_PACK) + 24);
    wr32(OMT_TRACK_MODEL, model);
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    CALL3(GS_LINK_OBJECT4, rd32(OMT_TRACK_MODEL) + 12, OMT_TRACK_DOBJ, 0);
    tp = rd32(OMT_TRACK_PACK);
    wr32(OMT_TRACK_DOBJ + 4, OMT_TRACK_DOBJ + 16);
    wr32(OMT_TRACK_DOBJ, 0);
    u32 sky = rd32(tp + 20);
    wr32(OMT_SKY_MODEL, sky);
    CALL1(GS_MAP_MODELING_DATA, sky + 4);
    if (course == 9 || course == 13) {
        wr32(OMT_EXTRA_MODEL, 0);
        wr32(OMT_EXTRA_MODEL2, rd32(rd32(OMT_TRACK_PACK) + (course == 9 ? 16 : 108)));
    } else if (course >= 3 && course < 5) {
        u32 m = rd32(rd32(OMT_TRACK_PACK) + 16);
        wr32(OMT_EXTRA_MODEL2, 0);
        wr32(OMT_EXTRA_MODEL, m);
    } else {
        wr32(OMT_EXTRA_MODEL, 0);
        wr32(OMT_EXTRA_MODEL2, 0);
    }
    if (rd32(OMT_EXTRA_MODEL) != 0) CALL1(GS_MAP_MODELING_DATA, rd32(OMT_EXTRA_MODEL) + 4);
    CALL0(0x8006316Cu);                               /* omt_alloc_track_bufs */
    SP += 184;
}
static void omt_load_race_data_(void) { omt_load_race_data(A0, A1); }

const GameFn game_omt_a[] = {
    { 0x8005B284, 333, 0x1576C505, omt_init_race_,        "omt_init_race",        0,      47290 },
    { 0x8005B7B8, 159, 0xA12F0FEC, omt_alloc_race_,       "omt_alloc_race",       OUT_V0, 63369 },
    { 0x8005D510, 114, 0x5A33391B, omt_end_frame_,        "omt_end_frame",        0,      1000 },
    { 0x8005E47C, 143, 0xE8DD9831, omt_draw_objects_,     "omt_draw_objects",     0,      23767 },
    { 0x80061310, 289, 0x58F5422D, omt_update_camera_,    "omt_update_camera",    OUT_V0, 1710 },
    { 0x8006214C, 105, 0x4D0C34AC, omt_rider_nudge_,      "omt_rider_nudge",      0,      331 },
    { 0x800622F0, 105, 0x4B37B9EA, omt_rider_nudge_,      "omt_rider_nudge2",     0,      274 },
    { 0x80062B98, 373, 0x1C98555E, omt_load_race_data_,   "omt_load_race_data",   0,      85282 },
    { 0x8006316C,  30, 0xEF353405, omt_alloc_track_bufs_, "omt_alloc_track_bufs", OUT_V0, 214 },
    { 0x800631E4,  14, 0x65887095, omt_free_track_bufs,   "omt_free_track_bufs",  0,      81 },
    { 0x800628B8, 184, 0xF5BB7194, omt_initRace_,         "omt_initRace",         0,      84300 },
    { 0x800639BC, 259, 0xD570636D, omt_initRacers_,       "omt_initRacers",       0,      40643 },
    { 0x80064FAC,   2, 0xE723A58E, omt_nop,               "omt_nop",              0,      2 },
    { 0x8006ADD8,  15, 0x47FF7675, omt_sort_start_banner, "omt_sort_start_banner", 0,     50 },
    { 0x8007487C, 269, 0xC97E9C02, omt_hud2_init,         "omt_hud2_init",        0,      3491 },
    { 0x80074E2C,  14, 0x81662C12, omt_free_bufs_a,       "omt_free_bufs_a",      0,      91 },
    { 0x800787BC,  10, 0xBE261049, omt_dome_free,         "omt_dome_free",        0,      45 },
    { 0x80078D08,  10, 0xD0043DDC, omt_particles_free,    "omt_particles_free",   0,      49 },
    { 0x8007987C,   8, 0x914DF690, omt_free_ptr,          "omt_free_ptr",         0,      33 },
    { 0x8007F564,  47, 0x211B83B1, omt_clut_restore_,     "omt_clut_restore",     OUT_V0, 792 },
    { 0x8007F620,  47, 0x7DE1B7E1, omt_clut_restore2_,    "omt_clut_restore2",    OUT_V0, 792 },
    { 0x8009108C,  41, 0x1EDC6441, omt_anim_group_,       "omt_anim_group",       OUT_V0, 5506 },
    { 0 } };
