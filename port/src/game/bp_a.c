/* Overlay du Board Park (BP.BIN, chargé à 0x8005AEA8 comme les autres overlays de course) : fonctions qui n'ont pas
 * pu être recopiées d'un autre overlay (adresses ambiguës ou structures décalées) ; la plupart ont le même code que
 * des fonctions déjà lisibles de SBC1, SBC2 ou FREE (indiquées pour chacune).
 *
 * Rider (BP) : même disposition que dans SBC1 (bp_de_sbc1_*.c) : +474 s16 cap, +3148 s16 sens inversé, +3164
 * matrice de la planche, +3240/+3244 inclinaison et axe de la planche, +18640.. poussée (3 x s32). Par rapport à
 * FREE : 8 octets de moins au-delà de +1960 ; par rapport à SBC2 : 16 octets de moins au-delà d'environ +2044. */
#include "../game.h"

#define AT     (P->cpu.r[1])
#define OUT_AT (1u << 1)

/* ---- fonctions de l'exe */
#define MALLOC              0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define APPLY_MATRIX_LV     0x8001FD4Cu   /* ApplyMatrixLV(m, VECTOR *v, VECTOR *out) */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */
#define ROT_MATRIX          0x8002077Cu   /* RotMatrix(SVECTOR *rotation, MATRIX *m) */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) */
#define ROT_MATRIX_Z        0x80020D4Cu   /* RotMatrixZ(angle, m) */
#define LOAD_IMAGE          0x80029B7Cu   /* LoadImage(rect, pixels) */

/* ---- fonctions de l'overlay */
#define BP_BANNER_DRAW      0x8007922Cu   /* bp_banner_draw : annonce du départ (bp_de_sbc1_c.c) */
#define BP_ANIM_COMMAND     0x80094D8Cu   /* bp_anim_command : une commande d'animation (pose des objets) */
#define BP_ANIM_UNDO        0x80095808u   /* bp_anim_command_undo : défait une commande (retire les objets) */
#define BP_ROTATE_VECTOR    0x8009414Cu   /* tourne un vecteur s16 (entrée, sortie) par la matrice du rider */

/* ---- variables de l'exe */
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define GS_IDMATRIX         0x80059160u   /* MATRIX (32 octets) : matrice unité */

/* ---- variables de l'overlay */
#define COURSE_INFO         0x8009ED94u   /* pointeur : description de la piste (+8 : nombre de segments) */
#define RACE_INFO           0x8009ED98u   /* pointeur : description de la course (+4 : nombre de …) */
#define BUF_360             0x8009F000u   /* u32 : tampon de 360 octets (bp_alloc_bufs_a) */
#define BUF_216             0x8009F004u   /* u32 : tampon de 216 octets */
#define DOME_PTS            0x8009F048u   /* u32 : points du dôme du ciel (10 cercles de 16 points) */
#define CLUT_SAVE           0x8009F380u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */
#define ROT_CACHED          0x8009FE10u   /* SVECTOR : rotation de ROT_MATRIX_2 (refaite seulement au changement) */
#define SEG_BUF             0x8009FE1Cu   /* tampon réservé : 16 octets par segment de piste */
#define SNOW_POINTS         0x800A0018u   /* u32 : flocons de neige (12 octets chacun) */
#define SEG_BUF2            0x800A0028u   /* tampon réservé : 80 octets par … */
#define ROT_CUR             0x800A00A8u   /* SVECTOR : rotation courante (angles sur 12 bits) */
#define ROT_MATRIX_2        0x800A0250u   /* MATRIX : inverse de la rotation courante */

/* ================================================================== petites fonctions */

/* 0x80064EEC : fonction vide */
static void bp_nop(void) { }

/* 0x80068F10 : renvoie 0 (fonction laissée vide, avec son cadre de pile) */
static void bp_return_zero(void) { V0 = 0; }

/* 0x8007920C : rend un bloc au tas (simple relais de HEAP_FREE) */
static void bp_free_ptr(void) { SP -= 24; CALL1(HEAP_FREE, A0); SP += 24; }

/* 0x8007814C : rend au tas les points du dôme du ciel ; 0x80078698 : les flocons de neige */
static void bp_free_dome(void) { SP -= 24; CALL1(HEAP_FREE, rd32(DOME_PTS)); SP += 24; }
static void bp_free_snow(void) { SP -= 24; CALL1(HEAP_FREE, rd32(SNOW_POINTS)); SP += 24; }

/* rend au tas les deux tampons pointés par les mots a et b */
static void free_two(u32 a, u32 b) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(a));
    CALL1(HEAP_FREE, rd32(b));
    SP += 24;
}
/* 0x800630A8 : rend les deux tampons de la piste ; 0x800748FC : ceux de bp_alloc_bufs_a */
static void bp_free_track_bufs(void) { free_two(SEG_BUF, SEG_BUF2); }
static void bp_free_bufs_a(void)     { free_two(BUF_360, BUF_216); }

/* 0x80063030 : réserve les deux tampons de la piste ; renvoie -1 si tout est réservé, 0 sinon (sbc1_allocTrackBuffers) */
static u32 bp_allocTrackBuffers(void) {
    u32 nseg = rd32(rd32(COURSE_INFO) + 8);
    u32 n = rd16(rd32(RACE_INFO) + 4);
    u32 p = CALL1(MALLOC, nseg << 4);
    wr32(SEG_BUF, p);
    if (!p) return 0;
    p = CALL1(MALLOC, n * 80);
    wr32(SEG_BUF2, p);
    return p ? (u32)-1 : 0;
}
static void bp_allocTrackBuffers_(void) {
    SP -= 24;
    V0 = bp_allocTrackBuffers();
    SP += 24;
    AT = 0x800A0000u;          /* l'origine laisse at sur la page des variables de l'overlay (lui at, 0x800a) */
}

/* 0x8006AA40 : annonce du départ, tracée dans l'entrée 3 de la table d'ordre de l'écran (GsOT : +4 début) aux
 * primitives libres (free_sort_start_banner) */
static void bp_sort_start_banner(void) {
    SP -= 24;
    wr32(GS_PACKET_P, CALL4(BP_BANNER_DRAW, rd32(A0 + 4) + 12, rd32(GS_PACKET_P), A1, A2));
    SP += 24;
}

/* 0x8007EEF4 : remet en mémoire vidéo les deux palettes gardées de 16 couleurs, en (768,455) et (784,455) ; mode 1 :
 * la seconde à la place de la première, mode 2 : la seconde à sa place (sinon la première aux deux) */
static u32 bp_clut_restore(s16 mode) {
    SP -= 32;
    u32 r = SP + 16;                                   /* RECT sur la pile */
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    u32 a = CLUT_SAVE, b = CLUT_SAVE;
    if (mode == 1) a = CLUT_SAVE + 64;
    else if (mode == 2) b = CLUT_SAVE + 64;
    CALL2(LOAD_IMAGE, r, a);
    wr16(r, 784);
    u32 v = CALL2(LOAD_IMAGE, r, b);
    SP += 32;
    return v;
}
static void bp_clut_restore_(void) { V0 = bp_clut_restore((s16)A0); }

/* 0x80093E6C : tourne le VECTOR (32 bits) in par l'inverse de la rotation courante ROT_CUR (out = ROT_MATRIX_2 . in) ;
 * la matrice n'est refaite que si ROT_CUR a changé depuis la dernière fois (sbc1_rotate_vector_l) */
static void bp_rotate_vector_l(u32 in, u32 out) {
    SP -= 40;
    if (rds16(ROT_CACHED) != rds16(ROT_CUR) || rds16(ROT_CACHED + 2) != rds16(ROT_CUR + 2) ||
        rds16(ROT_CACHED + 4) != rds16(ROT_CUR + 4)) {
        for (u32 i = 0; i < 32; i += 4) wr32(ROT_MATRIX_2 + i, rd32(GS_IDMATRIX + i));
        for (u32 i = 0; i < 6; i += 2) wr16(ROT_CACHED + i, (u16)(0u - rd16(ROT_CUR + i)));
        CALL2(ROT_MATRIX, ROT_CACHED, ROT_MATRIX_2);
        wr32(ROT_CACHED, rd32(ROT_CUR));
        wr32(ROT_CACHED + 4, rd32(ROT_CUR + 4));
    }
    CALL0(PUSH_MATRIX);
    CALL3(APPLY_MATRIX_LV, ROT_MATRIX_2, in, out);
    CALL0(POP_MATRIX);
    SP += 40;
}
static void bp_rotate_vector_l_(void) { bp_rotate_vector_l(A0, A1); }

/* exécute le groupe de commandes d'animation keys (+2 : nombre, +4 : instant de départ) par la fonction cmd si
 * l'instant time est atteint ; renvoie la suite (free_anim_group) */
static u32 anim_group(u32 cmd, u32 time, u32 keys, u32 tbl, u32 list, u32 arg4, u32 arg5) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, arg5);
        keys = CALL4(cmd, keys, tbl, list, arg4);
    }
    SP += 64;
    return keys;
}
/* 0x80094CE8 : pose les objets d'un groupe (OBJ_SPAWN) ; 0x80095764 : les retire (OBJ_DESPAWN) */
static void bp_anim_group_(void)      { V0 = anim_group(BP_ANIM_COMMAND, A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void bp_anim_group_undo_(void) { V0 = anim_group(BP_ANIM_UNDO, A0, A1, A2, A3, game_arg(4), game_arg(5)); }

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x8006217C : petite poussée du rider (+18640.. : 3 x s32) dans une des 4 directions de son repère
 * (free_rider_nudge) */
static void bp_rider_nudge(u32 r, s32 dir) {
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
    CALL4(BP_ROTATE_VECTOR, v, v, (u32)f, (u32)x);
    for (int i = 0; i < 3; i++) wr32(r + 18640 + 4 * i, rd32(r + 18640 + 4 * i) + 10000u * (u32)(s32)rds16(v + 2 * i));
    SP += 32;
}
static void bp_rider_nudge_(void) { bp_rider_nudge(A0, (s32)A1); }

/* 0x80068B70 : matrices de rotation du rider (r + 396 : angles x, z, y) et de sa planche (r + 3164 : inclinaison
 * +3240 autour de l'axe tourné de +3244) ; garde la translation y de la planche (sbc2_riderRotMatrices) */
static void bp_riderRotMatrices(u32 r) {
    u32 keep_ty = rd32(r + 3188);
    for (u32 k = 0; k < 32; k += 4) wr32(r + 3164 + k, rd32(GS_IDMATRIX + k));
    for (u32 k = 0; k < 32; k += 4) wr32(r + 396 + k, rd32(GS_IDMATRIX + k));
    u32 m = r + 396;
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 472), m);
    CALL2(ROT_MATRIX_Z, (u32)(s32)rds16(r + 476), m);
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), m);
    m = r + 3164;
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 474) - rds16(r + 3244)), m);
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3240), m);
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 3244) - rds16(r + 474)), m);
    wr32(r + 3188, keep_ty);
    wr32(r + 3160, 0);
    wr32(r + 392, 0);
}
static void bp_riderRotMatrices_(void) { SP -= 32; bp_riderRotMatrices(A0); SP += 32; }

/* ================================================================== image du joueur */

#define MEMSET              0x80044D20u   /* memset(p, c, n) */
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_GET_LWS          0x8003053Cu   /* GsGetLws(coord, lw, ls) */
#define GS_SORT_OBJECT4     0x80031414u   /* GsSortObject4(objet, ot, décalage) */
#define GS_SET_VIEW         0x8003085Cu   /* pose la vue de la caméra (libgs) */
#define BP_FX_VALID         0x8005DB64u   /* bp_fx_valid (piste, segment) : -1 si le fond est à dessiner */
#define BP_DRAW_SCENERY     0x8005DC08u   /* bp_draw_scenery (ot, caméra, position, a3 ; segment sur la pile) */
#define BP_DRAW_OBJECTS     0x8005E424u   /* bp_draw_objects, plus bas */
#define BP_DRAW_TRACK_SPRITES 0x8005E798u /* bp_draw_track_sprites (ot, rider) */
#define BP_RESET_OBJECTS    0x8005EA04u   /* bp_reset_objects (rider) */
#define BP_RIDER_FX2        0x8005EB60u   /* effets du rider (ot, rider, a2, a3) */
#define BP_CAMERA_NEXT      0x8005FC3Cu   /* bp_next_camera : passe au mode de caméra suivant */
#define BP_SET_CAMERA_MODE  0x8005FCA8u   /* bp_set_camera_mode (rider, mode) */
#define BP_UPDATE_CAMERA    0x800611B0u   /* bp_update_camera (rider, actif) */
#define BP_DRAW_RIDER_PARTS 0x80069DF4u   /* trie les morceaux du rider (ot, rider, décalage) (bp_drawShadow) */
#define BP_DRAW_SKY         0x80077568u   /* bp_draw_sky : fond (ot, mot du scratchpad, hauteur ou -1) */
#define BP_DRAW_SNOW        0x80078240u   /* bp_draw_snow : neige (ot, vitesse x, y, z ; 3 arguments sur la pile) */
#define BP_PARTICLES_DRAW   0x80078C04u   /* bp_particles_draw : traînée du rider (ot, particules, repère) */
#define BP_OT_SHIFT         0x80097950u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define BP_SCRATCH_IDX      0x80097954u   /* s32 : indice d'un mot du scratchpad passé au tri des sprites */
#define BP_CAM_BUTTONS      0x8009DA08u   /* u16 : boutons qui changent la caméra */
#define BP_VIEW_POINT       0x8009DA20u   /* vue de la caméra passée à GS_SET_VIEW */
#define BP_RIDER_SCALE      0x8009DA30u   /* s32 par rider : échelle du modèle (4096 = 1) */
#define BP_SNOW_ON          0x8009ED6Cu   /* u32 : neige affichée */
#define BP_RIDERS           0x8009FE24u   /* u32[] : riders affichés (pointeurs) */
#define BP_COURSE           0x800A006Cu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define SCRATCHPAD          0x1F800000u
#define GSOT_ORG            4             /* GsOT : +4 début de la table */

static s32 course_track(void) { return rds16(rd32(BP_COURSE) + 20); }

/* 0x8005D680 : image du joueur idx : effets du rider, changement de caméra (bouton ou état), caméra, décor, fond,
 * neige, rider, sprites de la piste ; renvoie bp_fx_valid de la position du rider (-1 : fond dessiné)
 * (omt_draw_player_view, sauf le dernier argument du décor : 3) */
static u32 bp_draw_player_view(u32 ot, u32 idx, u32 a2, u32 a3) {
    u32 others = game_arg(4);
    SP -= 96;
    u32 r = rd32(BP_RIDERS + 4 * idx);
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 cam = rd32(r + 1752);
    s32 cmode = rds16(cam);
    s32 braking = rds32(r + 1848);
    u32 body = r + 40;
    CALL4(BP_RIDER_FX2, ot, r, a2, a3);
    if (a2 == a3 && a2 != 3) {
        int change = 0;                               /* demande de changement de caméra */
        if (rds16(r + 18686) != 0) {
            if (rds16(r + 18688) == 0) { wr16(cam + 4, (u16)cmode); change = cmode == 1; }
        } else if (((rd32(r + 128) ^ rd32(r + 216)) & rd32(r + 128) & rd16(BP_CAM_BUTTONS)) != 0) {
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
            CALL1(BP_CAMERA_NEXT, r);
            cmode = rds16(cam);
            CALL2(BP_SET_CAMERA_MODE, r, (u32)cmode);
        }
    }
    CALL2(BP_UPDATE_CAMERA, r, on);
    wr32(SP + 16, rd32(cam + 420));
    CALL4(BP_DRAW_SCENERY, ot, cam, body + 4, 3);
    CALL1(GS_SET_VIEW, BP_VIEW_POINT);
    u32 fxv = CALL2(BP_FX_VALID, (u32)course_track(), (u32)(s32)rds16(body + 20));
    u32 scratch = SCRATCHPAD + rd32(BP_SCRATCH_IDX) * 4;
    if (fxv == (u32)-1) CALL3(BP_DRAW_SKY, ot, scratch, a3 == 3 ? 150 : (u32)-1);
    if (rd32(BP_SNOW_ON) != 0) {
        wr32(SP + 16, 1);
        wr32(SP + 20, SCRATCHPAD + rd32(BP_SCRATCH_IDX) * 4);
        if (cmode == 3 || cmode == 5) {
            wr32(SP + 24, 0);
            CALL4(BP_DRAW_SNOW, ot, 0, 0, 0);
        } else {
            wr32(SP + 24, a2 != a3);
            CALL4(BP_DRAW_SNOW, ot, rd32(body + 92) - rd32(body + 180), rd32(body + 96) - rd32(body + 184),
                  rd32(body + 100) - rd32(body + 188));
        }
    }
    for (u32 i = 0; i < 1; i++) {                     /* un seul rider affiché */
        u32 o = rd32(BP_RIDERS + 4 * i);
        if (rd32(o + 3260) == 0) continue;
        if (i == idx) {
            if (cmode == 1 && rds16(cam + 8) < 0 && braking == 0 && rds16(r + 18686) != 3) continue;   /* vue subjective */
            wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
        } else {
            if (others == 0) continue;
            for (int k = 0; k < 3; k++) wr32(o + 416 + 4 * k, rd32(o + 44 + 4 * k) - rd32(body + 4 + 4 * k));
        }
        CALL3(BP_PARTICLES_DRAW, ot, rd32(o + 18700), o + 392);
        CALL3(BP_DRAW_OBJECTS, ot, o, i);
        wr32(o + 416, 0); wr32(o + 420, 0); wr32(o + 424, 0);
    }
    CALL2(BP_DRAW_TRACK_SPRITES, ot, r);
    SP += 96;
    return fxv;
}
static void bp_draw_player_view_(void) { V0 = bp_draw_player_view(A0, A1, A2, A3); }

/* 0x8005E424 : affiche les objets d'un rider (dans l'ordre ou à l'envers selon +3148), puis ses morceaux, à
 * l'échelle du rider idx (la matrice du repère +392 est agrandie le temps de l'affichage) (free_draw_objects) */
static void bp_draw_objects(u32 ot, u32 o, u32 idx) {
    s32 n = rds32(o + 488);
    u32 objs = rd32(o + 484);
    s16 forward = rds16(o + 3148);
    SP -= 192;
    u32 save = SP + 80;                               /* matrice du repère gardée (8 mots) */
    for (int i = 0; i < 8; i++) wr32(save + 4 * i, rd32(o + 396 + 4 * i));
    s32 shift = rds32(BP_OT_SHIFT) + 3;
    u32 scale = SP + 128, vec = SP + 112;             /* VECTOR d'échelle (et sa copie passée) */
    CALL3(MEMSET, scale, 0, 16);
    u32 k = rd32(BP_RIDER_SCALE + 4 * idx);
    wr32(scale, k); wr32(scale + 4, k); wr32(scale + 8, k);
    for (int i = 0; i < 4; i++) wr32(vec + 4 * i, rd32(scale + 4 * i));
    CALL2(SCALE_MATRIX, o + 396, vec);
    CALL1(BP_RESET_OBJECTS, o);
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
    CALL3(BP_DRAW_RIDER_PARTS, ot, o, (u32)shift);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - 16);
    for (int i = 0; i < 8; i++) wr32(o + 396 + 4 * i, rd32(save + 4 * i));
    SP += 192;
}
static void bp_draw_objects_(void) { bp_draw_objects(A0, A1, A2); }

/* ================================================================== caméra */

#define SQUARE_ROOT_B       0x8001F97Cu   /* racine carrée (autre routine de l'exe) */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define BP_CAMERA_FILTER    0x8005FF8Cu   /* bp_camera_filter : filtre du tangage de la caméra (cam, tangage, précédent) */

/* division par 3600 telle que le compilateur l'écrit (multiplication par l'inverse) */
static s32 div3600(s32 x) {
    u32 hi = (u32)(((s64)x * (s32)0x91A2B3C5u) >> 32);
    return ((s32)(hi + (u32)x) >> 11) - (x >> 31);
}

/* 0x800607A8 : caméra qui suit le rider r : tangage d'après la pente de l'historique de positions de la caméra,
 * cap vers le rider seulement quand il est à moins de dist (+1796), sinon celui du rider (+474, retourné à
 * l'envers), hauteur qui monte en l'air ; on : garder les valeurs de l'image précédente (sbc2_camera_follow) */
static void bp_camera_follow(u32 r, s32 dist, u32 on) {
    u32 cam = rd32(r + 1752);
    u16 seg = rd16(r + 60);
    s32 pitch = rd16(cam + 276);
    s32 yaw = rds32(cam + 280);
    s32 height = rds32(cam + 284);
    u16 jump = rd16(r + 62);
    u32 pos = r + 44;
    wr16(SP + 32, seg);
    wr16(SP + 40, jump);
    if (on == 0) {
        s32 i = rds32(cam + 396), j = i - 3;
        if (j < 0) j = i + 1;                         /* position la plus ancienne de l'historique */
        u32 e0 = cam + 300 + 24 * (u32)i, e1 = cam + 300 + 24 * (u32)j;
        u32 dx = rd32(e0) - rd32(e1), dz = rd32(e0 + 8) - rd32(e1 + 8);
        s32 a = (s32)CALL1(SQUARE_ROOT_B, dx * dx + dz * dz);
        a = a < 11 ? 0 : (s32)CALL2(RATAN2, rd32(e0 + 4) - rd32(e1 + 4), (u32)a);
        s32 p = (s32)((u32)a * 3600) >> 12;
        if (p > 800) p = 800;
        if (p < -800) p = -800;
        pitch = (s32)CALL3(BP_CAMERA_FILTER, cam, (u32)p, (u32)(s32)(s16)pitch);
        s32 k = rds32(cam + 396) + 1;
        u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);
        wr32(SP + 16, rd32(e) - rd32(pos));
        wr32(SP + 20, rd32(e + 4) - rd32(pos + 4));
        wr32(SP + 24, rd32(e + 8) - rd32(pos + 8));
        s32 to;
        if (rds32(r + 1796) < dist) to = (s32)CALL2(RATAN2, rd32(SP + 16), rd32(SP + 24));
        else to = rds16(r + 3148) == 0 ? rds16(r + 474) : rds16(r + 474) - 2048;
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
    for (int i = 0; i < 8; i++) wr32(cam + 56 + 4 * i, rd32(GS_IDMATRIX + 4 * i));
    CALL3(ROT_MATRIX_X, (u32)rx, cam + 56, GS_IDMATRIX);
    CALL2(ROT_MATRIX_Y, (u32)yaw, cam + 56);
    wr32(cam + 80, (u32)height);
    wr32(cam + 124, 0);
    wr32(cam + 52, 0);
    wr16(cam + 44, (u16)rx); wr16(cam + 46, (u16)yaw); wr16(cam + 48, 0);
    wr16(cam + 276, (u16)pitch);
    wr32(cam + 280, (u32)yaw);
    wr32(cam + 284, (u32)height);
    wr32(cam + 420, (u32)(s32)(s16)seg);
}
static void bp_camera_follow_(void) { SP -= 88; bp_camera_follow(A0, (s32)A1, A2); SP += 88; }

/* ================================================================== préparation de la course */

#define SNDQ_CLEAR          0x80016730u   /* vide la file des sons */
#define CMDQ_CLEAR          0x80016890u   /* vide la file des commandes de son */
#define RIDER_FLIPPED       0x80010CE4u   /* s16 par personnage (exe) : texture à retourner en miroir */
#define BP_INIT_RACE        0x8005B274u   /* prépare compteurs, tables d'ordre, vues, joueurs et rider (5 arguments) */
#define BP_RESET_RECORD     0x800630E0u   /* bp_resetRecord (piste) */
#define BP_SETUP_LIGHTS     0x80063128u   /* bp_setupLights (piste) */
#define BP_INIT_TRACK_OBJECTS 0x80064558u /* bp_initTrackObjects (gestionnaire, propriétaire, variante, autre) */
#define BP_NOP              0x80064EECu   /* bp_nop */
#define BP_INIT_SHADOW_PRIM 0x80069A48u   /* bp_initShadowPrim (drapeau) */
#define BP_COL_RESET        0x8006F820u   /* bp_col_reset, plus bas */
#define COL_SEEN_CLEAR      0x80070A34u   /* bp_col_seen_clear : oublie les faces déjà traitées */
#define BP_MENU_CURSOR_CLEAR 0x80072A4Cu  /* bp_menu_cursor_clear */
#define BP_PLAYER_SELECT    0x80073534u   /* bp_player_select (n) */
#define BP_RECORD_INIT      0x800735DCu   /* bp_record_init (joueur, départ, source) */
#define BP_PADS_CLEAR       0x80074270u   /* bp_pads_clear */
#define BP_DOME_INIT        0x8007733Cu   /* bp_dome_init (r, g, b, angle ; hauteur) : couleur du ciel */
#define BP_PARTICLES_NEW    0x800786C0u   /* bp_particles_new (n, couleur) : traînée de particules */
#define BP_PARTICLES_RESET  0x80079184u   /* bp_particles_reset (traînée) */
#define BP_FX_QUADS_INIT    0x8007E074u   /* bp_fx_quads_init (miroir) */
#define BP_CLUT_RESTORE     0x8007EEF4u   /* bp_clut_restore (mode) */
#define BP_EXTRA_INIT       0x8007F06Cu   /* prépare l'objet particulier des pistes 3 et 4 (modèle, piste, fait, miroir) */
#define BP_GLOW_RESET       0x800854B4u   /* bp_glow_reset, plus bas */
#define BP_SET_LIGHTS       0x80094C40u   /* bp_set_lights (trois GsF_LIGHT) */
#define S_PPT               0x80095CDCu   /* 3 octets (« ppt ») : couleur de la traînée de la piste 6 */
#define TRACK_COLOR         0x80097D5Cu   /* 8 octets par piste : r, v, b… (couleur du ciel) */
#define TRACK_SKY_PARAM     0x80097DD8u   /* 2 x s16 par piste */
#define EXTRA_DONE          0x80097F10u   /* s32 : objet particulier déjà préparé */
#define BP_MIRROR           0x80097F7Cu   /* s16 : -1 si la piste est en miroir (BP_FX_PARAM) */
#define START_PAIRS         0x80098318u   /* 12 octets par piste : deux points {s16 x, s16 ?, s16 drapeau} */
#define BP_RIDER_EXTRA      0x8009DA48u   /* u32[] : bloc de 440 octets par rider */
#define BP_PLAYER_DATA      0x8009DA50u   /* fiches des joueurs (4744 octets) */
#define BP_OT_TAGS          0x8009ED00u   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define BP_PLACED           0x8009ED20u   /* u32 : 20 numéros d'objets affichés */
#define BP_TRACK_COPY16     0x8009ED30u   /* s16 : piste (copie, sert à la couleur du fond) */
#define EXTRA_MODEL         0x8009EE10u   /* u32 : modèle particulier des pistes 3 et 4 */
#define COL_TIMER           0x8009EE88u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST            0x8009EE8Cu   /* s32 : plus grande distance trouvée */
#define COL_LAST            0x8009EE90u   /* s32 : dernière face touchée (-1 : aucune) */
#define COL_FLAGS           0x8009EE94u
#define COL_START_PAIR      0x8009EE98u   /* u32 : paire de points de départ de la course (START_PAIRS) */
#define LIGHTS              0x8009FFE8u   /* 3 GsF_LIGHT de 16 octets */
#define COL_FLAG2           0x800A0020u
#define COL_MODE_A          0x800A0030u   /* dépend de la piste (1, 3 ou 76) */
#define COL_MODE_B          0x800A0040u   /* dépend de la piste (1, 3, 4 ou 76) */
#define RACE_OPTIONS        0x800A0060u   /* u32 : options de la course (+0, +2 : s16) */
#define COL_FLAG3           0x800A0248u   /* remis à 0 avec les collisions (propre à BP) */
#define BP_RIDER_SIZE       18716u

/* 0x8006F820 : remet à zéro l'état des collisions au départ d'une course (sbc1_col_reset, plus COL_FLAG3) */
static void bp_col_reset(void) {
    SP -= 24;
    s16 track = rds16(rd32(BP_COURSE) + 20);
    wr32(COL_TIMER, 0);
    u32 pair = START_PAIRS + (u32)(s32)track * 12;
    wr32(COL_START_PAIR, pair);
    for (int i = 0; i < 2; i++) {
        u32 pt = pair + 6 * i;
        wr16(pt + 4, rds16(pt) >= 0 ? 0xFFFF : 0);   /* point valable */
    }
    wr32(COL_BEST, 0);
    wr32(COL_LAST, (u32)-1);
    wr32(COL_FLAGS, 0);
    wr32(COL_FLAG2, 0);
    u32 a, b;
    switch (track) {
    case 0:  a = 1;  b = 1;  break;
    case 10: a = 3;  b = 3;  break;
    case 14: a = 76; b = 76; break;
    default: a = 1;  b = 4;  break;
    }
    wr32(COL_MODE_A, a);
    wr32(COL_MODE_B, b);
    wr32(COL_FLAG3, 0);
    CALL0(COL_SEEN_CLEAR);
    SP += 24;
}

/* 0x80062744 : prépare la course (prm : paramètres, mode : mode de jeu) : enregistrement, lumières, rider (nommé
 * « USER » sauf en mode 6), collisions, ombre, affichage, objets particuliers de la piste, effets ; vide les
 * files de son (sbc1_initRace, plus bp_glow_reset) */
static void bp_initRace(u32 prm, s32 mode, u32 two, u32 x) {
    s32 course = rds16(prm + 20);
    u32 flip = rds16(RIDER_FLIPPED + 2 * rds16(prm + 0)) ? (u32)-1 : 0;
    u32 opt0 = two ? (u32)-1 : (rds16(rd32(RACE_OPTIONS) + 0) ? (u32)-1 : 0);
    u32 opt1 = rds16(rd32(RACE_OPTIONS) + 2) ? 0xFFFF : 0;
    u32 cpu = (u32)-1;
    SP -= 88;
    CALL1(BP_RESET_RECORD, (u32)course);
    CALL1(BP_SETUP_LIGHTS, (u32)course);
    CALL3(BP_SET_LIGHTS, LIGHTS, LIGHTS + 16, LIGHTS + 32);
    if ((u32)(mode - 2) < 8) {
        if (mode == 6) cpu = 0;
        else {                                      /* le joueur : nom « USER » */
            CALL3(BP_RECORD_INIT, rd32(BP_RIDERS), prm, 0);
            u32 p = rd32(BP_RIDERS);
            wr8(p + 3260, 'U'); wr8(p + 3261, 'S'); wr8(p + 3262, 'E'); wr8(p + 3263, 'R');
        }
    }
    CALL0(BP_COL_RESET);
    wr32(SP + 16, cpu);
    CALL4(BP_INIT_RACE, (u32)course, flip, (u32)(s32)(s16)opt0, x);
    CALL1(BP_NOP, two);
    CALL1(BP_INIT_SHADOW_PRIM, (u32)(s32)(s16)opt1);
    CALL0(BP_MENU_CURSOR_CLEAR);
    CALL1(BP_PLAYER_SELECT, (u32)course);
    CALL0(BP_PADS_CLEAR);
    wr16(BP_RIDERS + 4, 0);
    CALL1(BP_CLUT_RESTORE, 0);
    if (course >= 3 && course < 5 && rd32(EXTRA_MODEL) != 0) {
        CALL4(BP_EXTRA_INIT, rd32(EXTRA_MODEL), (u32)course, (u32)(s32)rds16(EXTRA_DONE), (u32)(s32)rds16(BP_MIRROR));
        wr32(EXTRA_DONE, 1);
    }
    CALL1(BP_FX_QUADS_INIT, (u32)(s32)rds16(BP_MIRROR));
    CALL0(BP_GLOW_RESET);
    CALL0(SNDQ_CLEAR);
    CALL0(CMDQ_CLEAR);
    SP += 88;
}
static void bp_initRace_(void) { bp_initRace(A0, (s32)A1, A2, A3); }

/* 0x8005B7E4 : réserve la mémoire de la course (le rider, son bloc annexe et sa traînée, tables d'ordre, objets
 * placés) puis pose la couleur du ciel de la piste ; renvoie -1, ou 0 si la mémoire manque (free_alloc_race, avec
 * un seul rider) */
static u32 bp_alloc_race(void) {
    u32 course = rd32(BP_COURSE);
    s32 who0 = rds16(course);                         /* personnage du joueur */
    s32 track = rds16(course + 20);
    u32 ret = 0;
    SP -= 72;
    u32 color = SP + 24;                              /* copie de la couleur sur la pile */
    for (int k = 0; k < 4; k++) wr8(color + k, rd8(S_PPT + k));
    for (int i = 0; i < 1; i++) {
        u32 slot = BP_RIDERS + 4 * i;
        wr32(slot, CALL1(MALLOC, BP_RIDER_SIZE));
        u32 extra = CALL1(MALLOC, 440);
        wr32(BP_RIDER_EXTRA + 4 * i, extra);
        if (rd32(slot) == 0 || extra == 0) goto out;
        wr32(rd32(slot) + 18700, CALL2(BP_PARTICLES_NEW, 8, course_track() == 6 ? color : 0));
        CALL1(BP_PARTICLES_RESET, rd32(rd32(slot) + 18700));
        u32 pd = BP_PLAYER_DATA + 4744 * (u32)i;
        wr32(rd32(slot) + 500, pd + 128);
        wr32(rd32(slot) + 504, pd + 896);
        wr32(rd32(slot) + 508, pd + 3456);
        s32 who = i == 0 ? who0 : rds16(rd32(BP_COURSE) + 10);
        u32 r = rd32(slot);
        CALL4(BP_INIT_TRACK_OBJECTS, r + 484, r + 3160, i != 0, who == 6 ? (u32)-1 : 0);
    }
    for (int i = 0; i < 1; i++) {                     /* les deux tables d'ordre */
        u32 p = CALL1(MALLOC, 8384);
        wr32(BP_OT_TAGS + 8 * i, p);
        if (!p) goto out;
        p = CALL1(MALLOC, 8384);
        wr32(BP_OT_TAGS + 4 + 8 * i, p);
        if (!p) goto out;
    }
    u32 p = CALL1(MALLOC, 80);
    wr32(BP_PLACED, p);
    if (!p) goto out;
    wr16(BP_TRACK_COPY16, (u16)track);
    wr32(SP + 16, (u32)(s32)rds16(TRACK_SKY_PARAM + 4 * track + 2));
    CALL4(BP_DOME_INIT, rd8(TRACK_COLOR + 8 * track), rd8(TRACK_COLOR + 8 * track + 1),
          rd8(TRACK_COLOR + 8 * track + 2), (u32)(s32)rds16(TRACK_SKY_PARAM + 4 * track));
    ret = (u32)-1;
out:
    SP += 72;
    return ret;
}
static void bp_alloc_race_(void) { V0 = bp_alloc_race(); }

/* ================================================================== lueur (sprite clignotant) */

#define GLOW_LEVEL          0x8009FAE4u   /* s32 : intensité de la lueur */
#define GLOW_TICK           0x8009FAE8u   /* s32 : images (0..99) */
#define GLOW_PHASE          0x8009FAECu   /* s32 : centaines d'images (choisit les couleurs) */
#define GLOW_RAMP           0x8009FAF0u   /* s32 : montée de l'intensité (0..14) */
#define GLOW_SOUND          0x8009FAF4u   /* s32 : attente avant de rejouer le son 19 */

/* 0x800854B4 : remet la lueur à zéro */
static void bp_glow_reset(void) {
    wr32(GLOW_LEVEL, 0); wr32(GLOW_TICK, 0); wr32(GLOW_PHASE, 0); wr32(GLOW_RAMP, 0); wr32(GLOW_SOUND, 0);
}

/* ================================================================== effets du rider, jauge, lueur, texte */

#define PLAY_SFX            0x80015BFCu   /* sfx_play(n, volume) : bruitage */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT            0x80028BDCu   /* GetClut(x, y) */
#define STRLEN              0x80044CF0u   /* strlen(s) */
#define BP_DRAW_EXTRA_FX    0x80069D0Cu   /* effet supplémentaire des sous-modes 6 et 7 (ot, actif) */
#define BP_MARKER_SLIDE     0x80069D8Cu   /* bp_marker_slide (ot, gauche, x, dx ; y) : curseur de l'équilibre */
#define BP_DRAW_FX_B098     0x8006B098u   /* effet du bloc +2052 du rider (ot, bloc, actif, force ; +2056) */
#define BP_DRAW_GAUGE       0x8006B1ECu   /* bp_draw_gauge, plus bas */
#define BP_DRAW_GLOW        0x8006B320u   /* bp_draw_speed_glow, plus bas */
#define BP_DRAW_RACE_HUD    0x8006AD34u   /* bp_drawRaceHud : tableau de bord de la course */
#define BP_SORT_START_BANNER 0x8006AA40u  /* bp_sort_start_banner (écran, bloc, actif) */
#define BP_GLOW             0x80085BFCu   /* bp_glow, plus bas */
#define BP_DRAW_GAUGE_BAR   0x800854E4u   /* barre de la jauge (entrée, primitives, 8, 16 ; 8, 112, valeur, niveau) */
#define GAUGE_CLUT_RECT     0x8009669Cu   /* RECT : palette de la jauge en mémoire vidéo */
#define BP_GAUGE_ARG        0x8009DA34u   /* s32 : jauge affichée (posé par la boucle de la course) */
#define BP_MODE             0x8009DA38u   /* s32 : sous-mode de la course (6 ou 7 : effet supplémentaire) */
#define GAUGE_CLUT_OFF      0x800A00B0u   /* palette de la jauge éteinte (64 octets) */
#define GAUGE_CLUT_ON       0x800A00F0u   /* palette de la jauge allumée */
#define SPEED_RECORD        0x80098158u   /* s32 : vitesse à dépasser pour l'élan (0xE610 une fois atteinte) */
#define GLOW_ANIM           0x8009D9FCu   /* s32 : compteur de la pulsation de la lueur (0..767) */

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(e) & 0x00ffffff));
    wr32(e, (rd32(e) & 0xff000000) | (p & 0x00ffffff));
}

/* 0x8005ECA0 : effets d'un rider r (a2 != a3 : actif) : annonce du départ, puis jauge et lueur de vitesse ; mode 3 :
 * seulement l'effet des sous-modes 6 et 7 */
static void bp_rider_fx(u32 ot, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    SP -= 48;
    CALL3(BP_SORT_START_BANNER, ot, r + 1992, on);
    if (a3 != 3) {
        wr32(SP + 16, rd32(BP_GAUGE_ARG));
        CALL4(BP_DRAW_GAUGE, ot, (u32)(s32)rds16(r + 60), rd32(r + 1864), rd32(r + 1860));
        CALL3(BP_DRAW_GLOW, ot, r, on);
    } else {
        s32 m = rds32(BP_MODE);
        if (m < 8 && m >= 6) CALL2(BP_DRAW_EXTRA_FX, ot, on);
    }
    SP += 48;
}
static void bp_rider_fx_(void) { bp_rider_fx(A0, A1, A2, A3); }

/* 0x8005EB60 : autres effets du rider r : curseur de l'équilibre (vue subjective ou course de genre 6), effet du bloc
 * +2052 quand +1872 est non nul, tableau de bord (sauf a3 = 3) ; a2 != a3 : actif */
static void bp_rider_fx2(u32 ot, u32 r, u32 a2, u32 a3) {
    u32 on = a2 != a3 ? (u32)-1 : 0;
    u32 fx = r + 1992;
    u16 col = rd16(r + 1900);
    SP -= 72;
    if (rds16(rd32(r + 1752)) == 1 || rds32(rd32(BP_COURSE) + 24) == 6) {
        wr32(SP + 16, 0);
        wr16(r + 1978, (u16)CALL4(BP_MARKER_SLIDE, ot, (u32)(s32)rds16(r + 1984), (u32)(s32)rds16(r + 1978), 0));
    } else wr16(r + 1978, 200);
    if (a3 != 3) {
        s32 v = rds32(r + 1872);
        if (v != 0) {
            s32 f = v * 180;
            if (f < 0) f = -f;
            wr32(SP + 16, rd32(fx + 64));
            CALL4(BP_DRAW_FX_B098, ot, fx + 60, on, (u32)f);
        }
        wr32(SP + 16, (u32)(s32)rds16(r + 2178)); wr32(SP + 20, 0); wr32(SP + 24, 0);
        wr32(SP + 28, (u32)-1); wr32(SP + 32, col);
        CALL4(BP_DRAW_RACE_HUD, ot, r + 3592, (u32)(s32)rds16(r + 3246), rd32(r + 2120));
    }
    SP += 72;
}
static void bp_rider_fx2_(void) { bp_rider_fx2(A0, A1, A2, A3); }

/* 0x8006B1EC : jauge : si on, barre de niveau (|a| + |b|, au plus 255, ramené sur 100) et palette allumée, sinon
 * palette éteinte (envoyée en mémoire vidéo dans GAUGE_CLUT_RECT) */
static void bp_draw_gauge(u32 ot, u32 val, s32 a, s32 b, u32 on) {
    SP -= 48;
    u32 rect = SP + 32;
    for (int k = 0; k < 8; k++) wr8(rect + k, rd8(GAUGE_CLUT_RECT + k));
    u32 clut = GAUGE_CLUT_OFF;
    if (on != 0) {
        s32 lvl = (a < 0 ? -a : a) + (b < 0 ? -b : b);
        if (lvl >= 256) lvl = 255;
        wr32(SP + 16, 8); wr32(SP + 20, 112);
        wr32(SP + 24, (u32)(s32)(s16)val);
        wr32(SP + 28, (u32)(s32)(s16)(lvl * 100 / 255));
        wr32(GS_PACKET_P, CALL4(BP_DRAW_GAUGE_BAR, rd32(ot + 4) + 12, rd32(GS_PACKET_P), 8, 16));
        clut = GAUGE_CLUT_ON;
    }
    CALL2(LOAD_IMAGE, rect, clut);
    SP += 48;
}
static void bp_draw_gauge_(void) { bp_draw_gauge(A0, A1, (s32)A2, (s32)A3, game_arg(4)); }

/* 0x8006B320 : lueur de vitesse du rider r : niveau +2144 (remis à 0), +500 la première fois que le rider dépasse
 * SPEED_RECORD au sol en course (COL_FLAG3 = -1) ; forte au-delà de 0xE610 en état 3, remise à zéro à l'arrivée
 * (+1848 sans +1852) ; sprite à (250, 200) */
static void bp_draw_speed_glow(u32 ot, u32 r, u32 on) {
    s32 st = rds16(r + 150), contact = rds16(r + 238);
    s32 lvl = rds32(r + 2144);
    SP -= 40;
    if (rd32(r + 208) == 0) wr32(SPEED_RECORD, 0);
    if (rds32(COL_FLAG3) == -1 && st == 0 && contact != 0 && rds32(r + 328) == -1 &&
        !(rds32(r + 18672) < rds32(SPEED_RECORD))) {
        lvl += 500;
        wr32(SPEED_RECORD, 0xE610);
    }
    wr32(r + 2144, 0);
    s32 fast = 0xE610 < rds32(r + 18672) && rds16(r + 18686) == 3 ? -1 : 0;
    s32 stop = rd32(r + 1852) == 0 && rd32(r + 1848) != 0 ? -1 : 0;
    wr32(SP + 16, (u32)fast); wr32(SP + 20, (u32)stop); wr32(SP + 24, 250); wr32(SP + 28, 200);
    wr32(GS_PACKET_P, CALL4(BP_GLOW, rd32(ot + 4) + 12, rd32(GS_PACKET_P), (u32)(s32)(s16)on, (u32)(s32)(s16)lvl));
    SP += 40;
}
static void bp_draw_speed_glow_(void) { bp_draw_speed_glow(A0, A1, A2); }

/* 0x80085BFC : lueur (POLY_GT4 de 52 octets à p, chaînée dans l'entrée e) : l'intensité GLOW_LEVEL monte avec level
 * au-delà de 300 (de plus en plus vite), de 5 si boost, retombe de 5 par image (son 19 toutes les 6 images tant
 * qu'elle brille) ; reset l'éteint ; frozen (a2) fige tout. Taille pulsée par GLOW_ANIM, couleurs des deux sommets
 * du bas selon GLOW_PHASE ; centrée en (x, y). Rend la suite des primitives */
static u32 bp_glow(u32 e, u32 p, s16 frozen, s16 level, u16 boost, u16 reset, u16 x, u16 y) {
    SP -= 56;
    if (frozen == 0) {
        if (level >= 300) {
            s32 g = rds32(GLOW_LEVEL);
            if (g == 0) {
                wr32(GLOW_RAMP, 0);
                wr32(GLOW_LEVEL, (u32)(level - 300));
            } else {
                wr32(GLOW_RAMP, rd32(GLOW_RAMP) + 1);
                if (rds32(GLOW_RAMP) >= 15) wr32(GLOW_RAMP, 14);
                s32 ramp = rds32(GLOW_RAMP);
                wr32(GLOW_LEVEL, (u32)(g - 300 + level + 5 * (10 * ramp + 10)));
            }
        }
        if (boost != 0) wr32(GLOW_LEVEL, rd32(GLOW_LEVEL) + 5);
        if (reset != 0) { wr32(GLOW_RAMP, 0); wr32(GLOW_LEVEL, 0); }
        if (rd32(GLOW_LEVEL) != 0) {
            s32 g = rds32(GLOW_LEVEL) - 5;
            wr32(GLOW_LEVEL, (u32)(g < 0 ? 0 : g));
            wr32(GLOW_TICK, rd32(GLOW_TICK) + 1);
            if (rd32(GLOW_TICK) == 100) { wr32(GLOW_TICK, 0); wr32(GLOW_PHASE, rd32(GLOW_PHASE) + 1); }
            if (rds32(GLOW_SOUND) >= 6) { CALL2(PLAY_SFX, 19, 127); wr32(GLOW_SOUND, 0); }
            wr32(GLOW_SOUND, rd32(GLOW_SOUND) + 1);
        }
    }
    s32 anim = (rds32(GLOW_ANIM) + 1) % 768;
    wr32(GLOW_ANIM, (u32)anim);
    s32 base = 3 * rds32(GLOW_TICK) + 80;
    s32 pw = (anim % 32) - 16, ph = (anim % 24) - 12;
    s32 w = (64 * base / 250) * ((pw < 0 ? -pw : pw) + 48) / 48;
    s32 h = (24 * base / 250) * ((ph < 0 ? -ph : ph) + 48) / 48;
    wr8(p + 3, 12); wr8(p + 7, 0x3C);
    u16 tp = (u16)CALL4(GET_TPAGE, 0, 0, 320, 144);
    wr8(p + 13, 144); wr8(p + 25, 144); wr8(p + 12, 128); wr8(p + 24, 191);
    wr8(p + 36, 128); wr8(p + 37, 167); wr8(p + 48, 191); wr8(p + 49, 167);
    wr16(p + 26, tp);
    wr16(p + 14, 30010);
    u32 c = (u32)(rds32(GLOW_PHASE) % 6 + 1);              /* couleur : bits 0..2 = rouge, vert, bleu */
    for (int k = 0; k < 3; k++) wr8(p + 4 + k, 192);        /* (posés selon c puis repris en blanc) */
    for (int k = 0; k < 3; k++) wr8(p + 16 + k, 192);
    for (int k = 0; k < 3; k++) {
        u8 v = (c >> k) & 1 ? 192 : 0;
        wr8(p + 40 + k, v);
        wr8(p + 28 + k, v);
    }
    u16 x0 = (u16)(x - (w / 2 + 160)), y0 = (u16)(y - (h / 2 + 120));
    wr16(p + 8, x0);  wr16(p + 32, x0);
    wr16(p + 10, y0); wr16(p + 22, y0);
    wr16(p + 20, (u16)(x0 + w)); wr16(p + 44, (u16)(x0 + w));
    wr16(p + 34, (u16)(y0 + h)); wr16(p + 46, (u16)(y0 + h));
    ot_link(e, p);
    SP += 56;
    return p + 52;
}
static void bp_glow_(void) {
    V0 = bp_glow(A0, A1, (s16)A2, (s16)A3, (u16)game_arg(4), (u16)game_arg(5), (u16)game_arg(6), (u16)game_arg(7));
}

/* 0x80086F14 : écrit le texte str en petits caractères (SPRT de 8 x 12, police en (0, 0) de la page, palette
 * (992, 460)) à partir de (x, y) (écran centré : 160, 120 retranchés), chaînés dans l'entrée e ; un espace laisse
 * une primitive inutilisée. Rend la suite des primitives */
static u32 bp_print_small(u32 e, u32 p, u32 str, u16 x, u16 y) {
    SP -= 88;
    s16 n = (s16)CALL1(STRLEN, str);
    for (s16 i = 0; i < n; i++) {
        s32 c = (s32)rd8(str + i) - 32;
        u32 q = p;
        p += 20;
        if (c == 0) continue;
        wr8(q + 3, 4); wr8(q + 7, 100);
        wr8(q + 4, 128); wr8(q + 5, 128); wr8(q + 6, 128);
        wr16(q + 14, (u16)CALL2(GET_CLUT, 992, 460));
        s32 row = c / 16;
        wr8(q + 12, (u8)((c - row * 16) * 8));
        wr8(q + 13, (u8)(row * 12));
        wr16(q + 8, (u16)(8 * i + x - 160));
        wr16(q + 10, (u16)(y - 120));
        wr16(q + 16, 8); wr16(q + 18, 12);
        ot_link(e, q);
    }
    SP += 88;
    return p;
}
static void bp_print_small_(void) { V0 = bp_print_small(A0, A1, A2, (u16)A3, (u16)game_arg(4)); }

/* ---- collisions du rider avec les bords de son segment (free_collide adapté) ---- */
#define COL_VERTS           0x8009EE78u   /* u32 : sommets (8 octets : s32 x, s32 z) */
#define COL_FACES           0x8009EE7Cu   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_SEEN_N          0x8009EE9Cu   /* s32 : nombre de faces « point » déjà traitées cette image */
#define COL_SEEN            0x8009EEA0u   /* s32[] : faces « point » déjà traitées */
#define BP_COL_TRIGGER      0x80070308u   /* passage sur une face « point » (rider, pos, ancienne pos, point) */
#define BP_SEGMENT_CROSS    0x80070BC8u   /* croisement vu de dessus de deux segments (a, b, p, q ; &résultat) */
#define BP_COL_WALL         0x800711BCu   /* choc contre un bord (rider, déplacement, bord, type) */
#define BP_BUMP_SOFT        0x80071B24u   /* choc amorti des bords 6 et 76 (rider, déplacement, bord, type) */
#define BP_DIST2D           0x80093154u   /* bp_dist2d (dx, dz) : longueur arrondie */
#define BP_RIDER_STATS      0x80064EF4u   /* bp_riderStats (fiche, classe) : caractéristiques de conduite */
#define CMDQ_ADD            0x800168ECu   /* cmdq_add (son, paramètre) */
#define VOICE_EDGE          11            /* commande de son des bords 9 et 10 */

/* sommets a et b de la face (dans le sens de la course : inversés si la piste est en miroir) */
static u32 face_vertex(u32 face, int second) {
    int swap = rd32(BP_MIRROR) == (u32)-1;
    u32 v = rd16(face + ((second ^ swap) ? 2 : 0));
    return rd32(COL_VERTS) + v * 8;
}

/* le bord pa-pb (vu de dessus) croise-t-il le déplacement old -> pos ? -1 : traversé, -2 : dans l'autre sens */
static s32 edge_cross(u32 f, u32 pa, u32 pb, u32 pos, u32 old) {
    u32 ptA = f + 24, ptB = f + 40, hit = f + 56;
    wr32(ptA, rd32(pa)); wr32(ptA + 4, 0); wr32(ptA + 8, rd32(pa + 4));
    wr32(ptB, rd32(pb)); wr32(ptB + 4, 0); wr32(ptB + 8, rd32(pb + 4));
    wr32(f + 16, hit);
    return (s32)CALL4(BP_SEGMENT_CROSS, ptA, ptB, pos, old);
}

/* 0x8006F974 : collisions du déplacement du rider r de old à pos avec les faces de son segment (liste en +24,
 * nombre en +20). Faces « point » : déclencheurs, une fois par image. Bords : 1 à 5, 7, 11, 12, 17 : choc ;
 * 6, 76 : choc amorti ; 9 et 10 : seulement un son pour le joueur humain qui roule ; 11 et 12 : franchissables
 * par le haut (512 et 1024) ; 17 : traversé dans le bon sens, il lève un drapeau ; 18 et 19 : entrée et sortie
 * d'une zone. Renvoie le type du bord heurté (0 : aucun). */
static u32 bp_collide(u32 r, u32 pos, u32 old, u32 arg) {
    SP -= 184;
    u32 f = SP, ptA = f + 24, ptB = f + 40, mv = f + 72, edge = f + 80;
    u16 hit_flag = 0;
    u32 inside = rd32(r + 18608);
    u32 seg = rd32(r);
    u32 list = rd32(seg + 24);
    u16 cnt = rd16(seg + 20);
    s16 dir = rds8(r + 18710);
    u16 human = rd8(r + 18711);
    s32 dx = (s32)(rd32(old) - rd32(pos)), dz = (s32)(rd32(old + 8) - rd32(pos + 8));
    wr16(mv, (u16)dx); wr16(mv + 2, 0); wr16(mv + 4, (u16)dz);
    u32 trig = r + 1844;                                 /* dernier déclencheur : +46 délai, +48 face */
    if (rds16(r + 3148) == 0) CALL2(RATAN2, (u32)-(s32)(s16)dx, (u32)-(s32)(s16)dz);
    else CALL2(RATAN2, (u32)(s32)(s16)dx, (u32)(s32)(s16)dz);
    u32 len = CALL2(BP_DIST2D, (u32)(s32)rds16(mv), (u32)(s32)rds16(mv + 4));
    u32 x = len * 90000u;                                /* distance x 90000 / 170500 */
    s32 d = (s32)(((s64)(s32)x * 0x62666C8D) >> 48) - ((s32)x >> 31);
    if (d < rds32(COL_BEST) && dir <= 0) wr32(COL_BEST, (u32)d);
    u32 type_hit = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 pa = face_vertex(face, 0), pb = face_vertex(face, 1);
        u32 type = rd16(face + 4);
        if (type_hit == 0 && rd16(face) == rd16(face + 2)) {
            u32 v = rd16(face);
            if (rds16(trig + 46) != 0 && rd32(trig + 48) == rd16(fi)) continue;   /* même déclencheur, encore actif */
            s32 k = 0;
            while (k < rds32(COL_SEEN_N) && v != rd32(COL_SEEN + 4 * k)) k++;
            if (k < rds32(COL_SEEN_N)) continue;         /* déjà traité cette image */
            wr32(ptA + 4, arg);
            wr32(ptA, rd32(pa));
            wr32(ptA + 8, rd32(pa + 4));
            wr32(f + 16, type);
            u32 res = CALL4(BP_COL_TRIGGER, r, pos, old, ptA);
            s32 n = rds32(COL_SEEN_N);
            wr32(COL_SEEN_N, (u32)(n + 1));
            wr32(COL_SEEN + 4 * (u32)n, rd16(face));
            if (res) {
                wr16(trig + 46, 250);
                wr32(trig + 48, rd16(fi));
                type_hit = type;
            }
            continue;
        }
        if (type - 1 >= 76) continue;
        if (type == 18 || type == 19) { }
        else if ((type >= 1 && type <= 7) || (type >= 9 && type <= 12) || type == 17 || type == 76) {
            if (type_hit != 0) continue;
        } else continue;
        s32 side = edge_cross(f, pa, pb, pos, old);
        if (!(side == -1 || (side == -2 && type == 17))) continue;
        switch (type) {
        case 18: inside = (u32)-1; continue;             /* entrée */
        case 19: inside = 0; continue;                   /* sortie */
        case 9: case 10:                                 /* bord sans choc : un son pour le joueur qui roule */
            if (dir == 0 && human != 0) CALL2(CMDQ_ADD, VOICE_EDGE, human);
            continue;
        case 11: case 12:                                /* passe au-dessus ? */
            if ((s32)(rd32(r + 204) - rd32(pos + 4)) > (type == 11 ? 512 : 1024)) continue;
            break;
        case 17: if (side == -1) { hit_flag = 0xFFFF; continue; } break;
        default: break;
        }
        type_hit = type;
        s32 ex = (s32)(rd32(ptB) - rd32(ptA)), ez = (s32)(rd32(ptB + 8) - rd32(ptA + 8));
        wr32(ptA + 4, 0);
        wr16(edge + 2, 0);
        wr32(ptA, (u32)ex); wr32(ptA + 8, (u32)ez);
        wr16(edge, (u16)ex); wr16(edge + 4, (u16)ez);
        CALL4((type == 6 || type == 76) ? BP_BUMP_SOFT : BP_COL_WALL, r, mv, edge, type);
    }
    if (type_hit == 0) {
        wr16(r + 18616, hit_flag);
        wr32(r + 18608, inside);
        u32 t = rd32(COL_TIMER);
        if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    }
    SP += 184;
    return type_hit;
}
static void bp_collide_(void) { V0 = bp_collide(A0, A1, A2, A3); }

/* passage d'une porte de chronométrage (bord 51 ; code mort : la première table de sauts de l'original ne
 * l'envoie pas jusque-là) : non écrit. */

/* bord des zones traversé dans le sens de la course */
static void zone_enter(u32 r, u32 type) {
    if (type >= 25 && type <= 31) wr16(r + 1840, (u16)type);          /* zone A */
    else if (type >= 33 && type <= 36) wr16(r + 1842, (u16)type);     /* zone B */
    else if (type == 41) wr16(r + 1836, 2);                           /* classe de conduite */
    else if (type == 52) {
        if (rds16(r + 3246) == 3) wr16(r + 3246, 4);
        if (rds8(r + 18710) >= 0) wr16(rd32(r + 18712) + 102, 0);
    }
    else if (type == 53) wr32(COL_FLAG3, (u32)-1);                    /* en course */
    else if (type == 54) wr32(COL_FLAG3, 0);
}

/* bord des zones traversé à rebours */
static void zone_leave(u32 r, u32 type, s16 dir) {
    if (type >= 25 && type <= 31) wr16(r + 1840, (u16)rd32(COL_MODE_A));
    else if (type == 33 || type == 36) wr16(r + 1842, (u16)rd32(COL_MODE_B));
    else if (type == 41) wr16(r + 1836, 0);
    else if (type == 54 && dir <= 0) {
        s32 n = (s32)rd32(COL_FLAGS) - 1;
        wr32(COL_FLAGS, (u32)(n < 0 ? 0 : n));
    }
}

/* 0x8006FEE4 : bords de zones du segment du rider (liste en +28, nombre en +22) franchis par le déplacement
 * old -> pos : zones A (+1840) et B (+1842), classe de conduite (+1836), portes (+3246), course (COL_FLAG3).
 * Puis recalcule les caractéristiques de conduite si le rider roule, et fait avancer COL_TIMER. */
static void bp_zone_edges(u32 r, u32 pos, u32 old) {
    SP -= 168;
    u32 f = SP;
    s16 dir = rds8(r + 18710);
    u32 seg = rd32(r);
    u16 cnt = rd16(seg + 22);
    u32 list = rd32(seg + 28);
    for (u32 i = 0; i < cnt; i++) {
        u32 face = rd32(COL_FACES) + rd16(list + 2 * i) * 6;
        u32 pa = face_vertex(face, 0), pb = face_vertex(face, 1);
        u32 type = rd16(face + 4);
        int known = (type >= 25 && type <= 31) || (type >= 33 && type <= 36) || (type >= 41 && type <= 43)
                 || (type >= 52 && type <= 55);
        if (!known) continue;
        s32 side = edge_cross(f, pa, pb, pos, old);
        if (side == -1) zone_enter(r, type);
        else if (side == -2) zone_leave(r, type, dir);
    }
    if (rds16(r + 62) == 0)
        wr16(r + 1838, (u16)CALL2(BP_RIDER_STATS, r + 1756, (u32)(s32)rds16(r + 1836)));
    u32 t = rd32(COL_TIMER);
    if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    SP += 168;
}
static void bp_zone_edges_(void) { bp_zone_edges(A0, A1, A2); }

/* ---- réaction du rider à un choc contre un bord (sbc2_racerBumpResponse adapté) ---- */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define BP_SAY              0x80068F24u   /* bp_say (échantillon, couleur du rider) : voix de réaction */
#define BUMP_SLOW           0x80096B6Cu   /* s16[5][3] : freinage selon la classe de bord et la force du choc */
#define BUMP_LIMITS         0x80096B8Cu   /* s16[5][3] : seuils de violence du choc, selon la classe de bord */
#define BUMP_SPIN           COL_FLAG2     /* s32 : rotation imposée par le choc en cours (0 : selon l'angle) */
#define VOICE_BUMP          35            /* voix du rider qui vacille */

/* champs du rider pour les chocs (BP) */
#define R_HEADING       474     /* s16 : cap (12 bits) */
#define R_CAMERA        1752    /* u32 : caméra du rider (+0 s16 : mode, 3 = vue de loin) */
#define R_FALL          1844    /* u32 : chute (1 ou 2 : glissade, 3, 4 : chute) */
#define R_FALLING       1848    /* u32 : chute en cours */
#define R_WOBBLE        1856    /* s16 x 2 : déséquilibre */
#define R_BUMP_LOCK     1888    /* s16 : posé à 90 par un choc de face */
#define R_HEAD_LOCK     1902    /* s16 : non nul : le cap n'est pas changé par le choc */
#define R_BUMP_LAST     1904    /* s16 : -1 après un choc */
#define R_REVERSED      3148    /* s16 : rider à rebours */
#define R_FALLS         3278    /* u16 : nombre de chutes */
#define R_VX            18656   /* s32 : vitesse x */
#define R_VZ            18664   /* s32 : vitesse z */
#define R_SPEED         18672   /* s32 : vitesse au sol */
#define R_SPEED_FALL    18676   /* s32 : vitesse au moment de la chute */
#define R_COUNTS_FALLS  18704   /* s16 : non nul : les chutes sont comptées */
#define R_DIR           18710   /* s8 : > 0 : rider qui ne compte pas (sinon joueur) */
#define R_HUMAN         18711   /* u8 : paramètre des sons (non nul : joueur humain) */
#define R_PLAYER_DATA   18712   /* u32 : fiche du joueur (+3 : couleur) */

static s32 mul32(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }

/* classe de bord (ligne des tables de choc) et son du choc */
static int bump_class(s32 zone, s32 *snd) {
    switch (zone) {
    case 5: case 7: case 29: case 34: case 35: *snd = 29; return 1;
    case 3: case 9: case 10: case 27: *snd = 12; return 1;
    case 30: *snd = 11; return 1;
    case 4: *snd = 30; return 2;
    case 11: case 12: case 28: case 31: case 33: case 57: case 58: case 59: *snd = 30; return 3;
    case 70: *snd = 12; return 4;
    default: *snd = 10; return 0;
    }
}

/* son du choc (une fois tous les 12 tours de COL_TIMER), seulement pour le joueur hors de la vue de loin */
static void bump_sound(u32 r, s32 snd, s8 dir, s16 cam) {
    if (dir == 0 && cam != 3) {
        CALL2(CMDQ_ADD, (u32)snd, rd8(r + R_HUMAN));
        wr32(COL_TIMER, 12);
    }
}

/* chute (glissade 1 ou 2 selon le côté, chute 3 ou 4) si elle n'est pas déjà en cours */
static void bump_fall(u32 r, u32 falling, u32 fall) {
    if (rd32(r + R_FALLING) != 0) return;
    wr32(r + R_FALLING, falling);
    wr32(r + R_FALL, fall);
    wr32(r + R_SPEED_FALL, rd32(r + R_SPEED));
    if (rds16(r + R_COUNTS_FALLS) != 0 && rds16(rd32(r + R_CAMERA)) != 3)
        wr16(r + R_FALLS, (u16)(rd16(r + R_FALLS) + 1));
}

/* 0x800711BC : réaction du rider r à un choc contre un bord de zone zone (d : déplacement, edge : bord, vecteurs
 * s16 x en +0, z en +4) : selon la vitesse et l'angle d'attaque, rien, déséquilibre, glissade ou chute ; le rider
 * repart le long du bord (ou à rebours), freiné ; sons et voix */
static void bp_racerBumpResponse(u32 r, u32 d, u32 edge, s32 zone) {
    SP -= 168;
    s16 cam = rds16(rd32(r + R_CAMERA));
    u8 human = rd8(r + R_HUMAN);
    s8 dir = rds8(r + R_DIR);
    u8 color = rd8(rd32(r + R_PLAYER_DATA) + 3);
    s32 dx = rds16(d), dz = rds16(d + 4);
    s32 a = rds16(r + R_REVERSED) == 0 ? (s32)CALL2(RATAN2, (u32)-dx, (u32)-dz) : (s32)CALL2(RATAN2, (u32)dx, (u32)dz);
    a = (s32)((u32)(a - rds16(r + R_HEADING)) << 20) >> 20;
    int backward = (u32)(a + 1024) >= 2049;               /* choc vers l'arrière */
    s32 force = 400 * (s32)CALL1(SQUARE_ROOT_B, (u32)mul32(dx, dx) + (u32)mul32(dz, dz));
    s32 a_edge = (s32)CALL2(RATAN2, (u32)(s32)rds16(edge), (u32)(s32)rds16(edge + 4));
    s32 a_move = (s32)CALL2(RATAN2, (u32)dx, (u32)dz);
    s32 vx = rds32(r + R_VX) >> 6, vz = rds32(r + R_VZ) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)mul32(vx, vx) + (u32)mul32(vz, vz));
    s32 rel = (s32)((u32)(a_move - a_edge) << 20) >> 20;  /* angle d'attaque */
    s32 out_dir = a_edge - rel;                            /* direction de rebond */
    s32 arel = rel < 0 ? -rel : rel;
    s32 attack = arel <= 1024 ? arel : 2048 - arel;
    s32 snd;
    int cls = bump_class(zone, &snd);
    if (snd >= 0 && rd32(COL_TIMER) == 0) { bump_sound(r, snd, dir, cam); snd = -1; }
    s32 f = (36 * force / 10) * 17 / 45056;               /* violence : force et angle d'attaque */
    s32 ang = attack * 90 / 1024;
    s32 spin = rds32(BUMP_SPIN);
    if (spin == 0) spin = ang;
    s32 score = 75 * (f - 40) + 100 * (spin - 15);
    int lvl = 0;
    while (lvl < 3 && !(score < rds16(BUMP_LIMITS + 6 * (u32)cls + 2 * (u32)lvl))) lvl++;
    int react;
    switch (lvl) {
    case 0: react = 0; break;
    case 1: react = 1; break;
    case 2: react = 3; snd = 8; break;
    default:
        if (zone == 70) { react = 3; snd = 8; } else { react = 4; snd = 7; }
        break;
    }
    if (f >= 41 && ang >= 76 && zone != 70) { snd = 9; react = 5; }
    if (spin < 16 || f < 40) react = 0;
    s32 col = f / 40;                                      /* freinage */
    if (col >= 3) col = 2;
    s32 slow = 9000 - mul32(ang / 5, rds16(BUMP_SLOW + 6 * (u32)cls + 2 * (u32)col));
    if (slow < 100) slow = 100;
    /* nouveau cap : inchangé (1), le long du bord (2) ou à rebours (3) */
    int turn = col == 2 ? (ang < 45 ? 2 : 3) : ang >= 60 ? 3 : col != 0 ? 2 : 1;
    s32 head;
    if (turn == 1) head = rds16(r + R_HEADING);
    else {
        head = out_dir;
        if (turn == 3) { wr16(r + R_BUMP_LOCK, 90); head -= 2048; }
        if (rds16(r + R_REVERSED) == 0) head -= 2048;
        if (backward) head -= 2048;
    }
    if (rds16(r + R_HEAD_LOCK) == 0) wr16(r + R_HEADING, (u16)((s32)((u32)head << 20) >> 20));
    s32 voice = -1;
    switch (react) {
    case 1: case 2: {
        s16 w = react == 1 ? 30 : 15;
        if (arel > 1024) w = (s16)-w;
        wr16(r + R_WOBBLE + 2, (u16)w);
        wr16(r + R_WOBBLE, (u16)w);
        voice = VOICE_BUMP;
        break;
    }
    case 3:
        if (rd32(r + R_FALLING) == 0) bump_fall(r, 1, arel <= 1024 ? 2 : 1);
        if (human != 0) CALL2(CMDQ_ADD, 7, human);
        voice = VOICE_BUMP;
        break;
    case 4: case 5:
        bump_fall(r, 2, react == 4 ? 3 : 4);
        if (human != 0) CALL2(CMDQ_ADD, 8, human);
        break;
    default: break;
    }
    if (dir == 0 && human != 0 && cam != 3 && voice >= 0) CALL2(BP_SAY, (u32)voice, color);
    wr32(r + 1844 + 20, 0);
    wr32(r + 1844 + 16, 0);
    if (rds16(r + R_HEAD_LOCK) == 0) wr32(r + 1844 + 32, 0);
    speed = mul32(speed, slow) / 10000;                    /* vitesse après le choc, dans la direction de rebond */
    if (speed < 14724) speed = 14723;
    s32 s = speed >> 6;
    wr32(r + R_VX, (u32)mul32(s, (s32)CALL1(RSIN, (u32)out_dir) >> 6));
    s32 nvz = mul32(s, (s32)CALL1(RCOS, (u32)out_dir) >> 6);
    s32 qx = rds32(r + R_VX) >> 6, qz = nvz >> 6;
    wr32(r + R_VZ, (u32)nvz);
    wr32(r + R_SPEED, CALL1(SQUARE_ROOT12, (u32)mul32(qx, qx) + (u32)mul32(qz, qz)));
    if (snd >= 0 && rd32(COL_TIMER) == 0) bump_sound(r, snd, dir, cam);
    if (dir <= 0) wr32(COL_LAST, 0);
    wr16(r + R_BUMP_LAST, 0xFFFF);
    SP += 168;
}
static void bp_racerBumpResponse_(void) { bp_racerBumpResponse(A0, A1, A2, (s32)A3); }

/* ---- préparation de la course (sbc1_init_race adapté : pas d'adversaires, menu de pause à quatre lignes) ---- */
#define BP_COUNTER          0x8005BBBCu   /* bp_counter (mode, valeur) */
#define BP_SET_SETTING      0x8005BC5Cu   /* bp_set_setting (réglage) */
#define BP_SET_VIEWS        0x8005BE2Cu   /* bp_set_views (disposition) */
#define BP_INIT_RIDER       0x8005F49Cu   /* bp_init_rider (rider, fiche du joueur, place, départ) */
#define BP_RING_INIT        0x80063370u   /* bp_ringInit (tampon, base, décalage) */
#define BP_INIT_RACERS      0x80063880u   /* bp_initRacers (fiche, joueur, x, y ; -1, trois tampons de la fiche) */
#define BP_RIDER_SETUP      0x80063DC8u   /* bp_rider_setup (rider, bloc, a2, 6 ; 0, a5) */
#define SET_DRAW_MODE       0x8002A7C4u   /* SetDrawMode (p, dfe, dtd, tpage ; tw) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran (exe) */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define BP_RACE_FLAG54      0x8009DA3Cu
#define BP_RACE_FLAG58      0x8009DA40u
#define BP_RIDER_EXTRA0     0x8009DA4Cu   /* u32 : copie du bloc du premier rider */
#define BP_GS_OT            0x8009ECD8u   /* 2 x GsOT (20 octets chacune) par vue */
#define BP_SHOW_FX_D        0x8009ED24u   /* s16 : effets de la vue d (3e argument) */
#define BP_KIND_ENTRY       0x8009ED28u   /* u32 : entrée de BP_KIND_TABLE du genre de course */
#define BP_RACE_FLAG44      0x8009ED2Cu
#define BP_FADE_TILE        0x8009ED34u   /* 2 x TILE (16 octets) : voiles noirs plein écran */
#define BP_FADE_MODE        0x8009ED54u   /* 2 x DR_MODE (12 octets) des voiles */
#define BP_RACE_WORDS       0x8009ED70u   /* 5 mots remis à zéro */
#define BP_PLACE_ARG        0x800A0074u   /* s32 : 6 (genre 2), 10 (genre 8) ou 12 */
#define BP_PAUSE_MENU       0x800A0278u   /* 6 x u32 : lignes du menu de pause (adresses de textes) */
#define BP_KIND_TABLE       0x80097958u   /* 60 octets par genre de course : 10 x {s16, s16, s16 drapeau} */
#define S_CONTINUE          0x80095CB8u   /* texte (overlay) de la ligne 2 du menu de pause */
#define S_RESTART           0x80095CCCu   /* ligne 3 */
#define S_SELECT            0x80095CD4u   /* ligne 4 */
#define S_EXIT              0x80095CC4u   /* ligne 5 */
#define COLOR_BIG           5             /* couleur (fiche +3) du rider affiché aux trois quarts */

/* 0x8005B274 : prépare la course : compteurs, tables d'ordre, vues, joueur et rider, table du genre de course, voiles
 * de fondu, menu de pause, échelle de la vue et du rider */
static void bp_init_race(s32 kind, u32 a1, u32 fx_d, u32 snow) {
    u32 arg4 = game_arg(4);
    SP -= 88;
    wr32(BP_RACE_FLAG54, 0);
    CALL2(BP_COUNTER, 0, 0);
    wr32(BP_RACE_FLAG58, (u32)-1);
    CALL1(BP_SET_SETTING, 2);
    wr32(BP_SCRATCH_IDX, 0);
    for (int i = 0; i < 1; i++) {
        CALL3(BP_RING_INIT, BP_GS_OT + 40 * i, rd32(BP_OT_TAGS + 8 * i), 11);
        CALL3(BP_RING_INIT, BP_GS_OT + 20 + 40 * i, rd32(BP_OT_TAGS + 4 + 8 * i), 11);
    }
    CALL1(BP_SET_VIEWS, 0);
    for (u32 i = 0; i < 1; i++) {                       /* joueurs */
        u32 sel = i == 0 ? 0 : i != 2;
        u32 c = rd32(BP_COURSE) + 10 * sel;
        s32 x = rds16(c), y = rds16(c + 2);
        if (i != 0) x = ~x;
        u32 pd = BP_PLAYER_DATA + 4744 * i;
        wr32(SP + 16, (u32)-1); wr32(SP + 20, pd + 128); wr32(SP + 24, pd + 896); wr32(SP + 28, pd + 3456);
        CALL4(BP_INIT_RACERS, pd, i, (u32)x, (u32)y);
        if (i == 0) wr8(BP_PLAYER_DATA + 91, 128);
    }
    wr32(BP_RIDER_EXTRA0, rd32(BP_RIDER_EXTRA));
    for (u32 i = 0; i < 1; i++) {                       /* riders */
        wr32(SP + 16, 0); wr32(SP + 20, arg4);
        CALL4(BP_RIDER_SETUP, rd32(BP_RIDERS + 4 * i), rd32(BP_RIDER_EXTRA + 4 * i), a1, 6);
        CALL4(BP_INIT_RIDER, rd32(BP_RIDERS + 4 * i), BP_PLAYER_DATA + 4744 * i, 0, 0);
    }
    u32 kt = BP_KIND_TABLE + (u32)kind * 60;
    wr32(BP_KIND_ENTRY, kt);
    for (int k = 0; k < 10; k++) wr16(kt + 6 * k + 4, rds16(kt + 6 * k) >= 0 ? (u16)-1 : 0);
    wr32(BP_RACE_FLAG44, (u32)-1);
    static const u32 sb[2] = { 0x800A00A0u, 0x800A0068u };   /* octet remis à 0 avec chaque voile */
    for (u32 n = 0; n < 2; n++) {                       /* deux voiles noirs semi-transparents plein écran */
        s32 w = rds32(SCREEN_W), h = rds32(SCREEN_H);
        u32 t = BP_FADE_TILE + 16 * n;
        wr8(sb[n], 0);
        wr8(t + 3, 3); wr8(t + 4, 0); wr8(t + 5, 0); wr8(t + 6, 0); wr8(t + 7, 0x62);
        wr16(t + 8, (u16)(-w / 2)); wr16(t + 10, (u16)(-h / 2)); wr16(t + 12, (u16)w); wr16(t + 14, (u16)h);
        u32 tp = CALL4(GET_TPAGE, 0, n + 1, 0, 0);
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, BP_FADE_MODE + 12 * n, 0, 0, tp & 0xffff);
    }
    for (int i = 0; i < 6; i++) wr32(BP_PAUSE_MENU + 4 * i, 0);
    wr32(BP_PAUSE_MENU + 8, S_CONTINUE);
    wr32(BP_PAUSE_MENU + 20, S_EXIT);
    wr32(BP_PAUSE_MENU + 12, S_RESTART);
    wr32(BP_PAUSE_MENU + 16, S_SELECT);
    wr16(BP_SHOW_FX_D, (u16)fx_d);
    wr32(BP_SNOW_ON, snow);
    wr32(BP_PLACE_ARG, kind == 2 ? 6 : kind == 8 ? 10 : 12);
    u16 sc = (u16)(4096 >> (rd32(BP_OT_SHIFT) & 31));
    wr16(BP_VIEW_POINT, 4096); wr16(BP_VIEW_POINT + 2, 4096); wr16(BP_VIEW_POINT + 4, 4096);
    wr16(BP_VIEW_POINT + 8, sc); wr16(BP_VIEW_POINT + 10, sc); wr16(BP_VIEW_POINT + 12, sc);
    for (u32 i = 0; i < 1; i++)                         /* échelle du modèle : 3/4 pour la couleur 5 */
        wr32(BP_RIDER_SCALE + 4 * i, rd8(rd32(rd32(BP_RIDERS + 4 * i) + 18712) + 3) == COLOR_BIG ? 3072 : 4096);
    for (int i = 0; i < 5; i++) wr32(BP_RACE_WORDS + 4 * i, 0);
    wr32(BP_GAUGE_ARG, 0);
    SP += 88;
    P->cpu.r[1] = 0x800A0000u;                          /* at : laissé par le dernier accès du jeu */
}
static void bp_init_race_(void) { bp_init_race((s32)A0, A1, A2, A3); }

/* ---- fiche du joueur (free_initRacers adapté) ---- */
#define BP_TBL_GOAL         0x800960D0u   /* s16[16] par piste : dernier segment (+92 de la fiche) */
#define BP_TBL_SPEED        0x800960F0u   /* 2 x 16 pistes x 8 places : s32 vitesse de base */
#define BP_TBL_LEVEL        0x80096370u   /* 2 x 16 pistes x 8 places : s16 niveau (+94 de la fiche) */
#define BP_TBL_SPEED_PCT    0x800964B0u   /* s16[10] par piste : pourcentage de la vitesse de base */
#define BP_START_SLOTS      0x80097E90u   /* 16 octets par place de départ */
#define BP_RACER_SET        0x80097F80u   /* s32 : jeu de tables (1 si la course a son +36 non nul) */

/* 0x80063880 : prépare la fiche f d'un joueur (slot : place de départ, négative = rider de l'ordinateur n° -slot ;
 * id : numéro du personnage, remplacé par 12 et 13 aux places 5 et 6) : dernier segment, niveau, vitesse, attente
 * (a4, 0 : -1) ; modèles du rider (a5..a7), variante 0 ou 1 selon que le rider est joué ou non (variant n'est pas
 * lu, contrairement à FREE). */
static void bp_initRacers(u32 f, s32 variant, s32 slot, u32 id, u32 a4, u32 a5, u32 a6, u32 a7) {
    (void)variant;
    /* l'origine copie ses tables sur sa pile et lit les copies : de même */
    u32 ta = SP + 16, tsp = SP + 48, tb = SP + 688, tpct = SP + 1008;
    for (int k = 0; k < 32; k++) wr8(ta + k, rd8(BP_TBL_GOAL + k));
    for (int k = 0; k < 640; k += 4) wr32(tsp + k, rd32(BP_TBL_SPEED + k));
    for (int k = 0; k < 320; k++) wr8(tb + k, rd8(BP_TBL_LEVEL + k));
    for (int k = 0; k < 20; k++) wr8(tpct + k, rd8(BP_TBL_SPEED_PCT + k));
    s32 course = rds16(rd32(BP_COURSE) + 20);
    u32 objs = CALL1(MALLOC, 1268);
    wr32(SP + 1032, f + 4);
    s32 cpu = 0;
    if (slot < 0) { cpu = -slot; slot = ~slot; }
    s32 set = rds32(BP_RACER_SET);
    s16 level = rds16(tb + 160 * (u32)set + 16 * (u32)course + 2 * (u32)slot);
    u32 speed = rd32(tsp + 320 * (u32)set + 32 * (u32)course + 4 * (u32)slot);
    wr16(f + 0, 1);
    wr8(f + 2, 255);
    wr32(f + 84, BP_START_SLOTS + 16 * (u32)slot);
    wr16(f + 88, (u16)(cpu + 1));
    wr16(f + 102, 0xFFFF);
    wr8(f + 3, (u8)slot);
    wr8(f + 90, (u8)cpu);
    wr8(f + 91, 0);
    if (slot == 5) id = 12;
    if (slot == 6) id = 13;
    wr32(f + 4, id);
    wr32(f + 4 + 68, 0);
    wr32(f + 4 + 72, 0);
    CALL2(BP_RIDER_STATS, f + 4, 0);
    wr16(f + 94, (u16)level);
    wr16(f + 92, rd16(ta + 2 * (u32)course));
    s32 v = (s32)(speed * (u32)(s32)rds16(tpct + 2 * (u32)course));
    wr32(f + 108, 0);
    wr16(f + 98, 0);
    wr16(f + 96, 25);
    wr32(f + 104, (u32)(v / 100));
    wr16(f + 100, a4 ? (u16)a4 : 0xFFFF);
    wr32(objs + 16, a5);
    wr32(objs + 20, a6);
    wr32(objs + 24, a7);
    CALL4(BP_INIT_TRACK_OBJECTS, objs, 0, (u32)(cpu != 0), slot == 6 ? (u32)-1 : 0);
    for (int k = 0; k < 16; k += 4) wr32(f + 112 + k, rd32(objs + k));
    wr16(f + 4740, rd16(objs + 1260));
    wr32(f + 4736, rd32(objs + 1264));
    CALL1(HEAP_FREE, objs);
}
static void bp_initRacers_(void) {
    u32 a4 = game_arg(4), a5 = game_arg(5), a6 = game_arg(6), a7 = game_arg(7);
    SP -= 1080; bp_initRacers(A0, (s32)A1, (s32)A2, A3, a4, a5, a6, a7); SP += 1080;
}

/* ---- chargement des données de la course (free_load_race_data adapté : une seule image de rider) ---- */
#define UPLOAD_TIM          0x8001EE44u   /* envoie une image d'un paquet en VRAM (image, x et y de la palette, x ; y) */
#define UPLOAD_IMAGE        0x8001F0B4u   /* même chose pour une image seule */
#define DRAW_SYNC           0x800298B8u   /* DrawSync(mode) */
#define STORE_IMAGE         0x80029BE0u   /* StoreImage(rect, pixels) */
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* GsMapModelingData(p) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define BP_MIRROR_TEXTURES  0x800648E4u   /* bp_mirrorTextures (deux drapeaux de miroir) */
#define BP_COL_MESH_SET     0x8006F7D4u   /* bp_col_mesh_set (en-tête, maillage) */
#define BP_RELOC_TABLE      0x8008EFF0u   /* bp_reloc_table : rend absolus les pointeurs d'un paquet chargé */
#define BP_RELOC_OFFSETS    0x80095710u   /* bp_reloc_offsets : prépare un objet d'une liste */
#define BP_ALLOC_TRACK      0x80063030u   /* bp_allocTrackBuffers */
#define TRACK_OBJ_LIST      0x8009ED88u   /* u32 : liste d'objets (+3 u8 : nombre) */
#define TRACK_OBJ_LIST2     0x8009ED8Cu   /* u32 : seconde liste d'objets */
#define TRACK_PACK          0x8009ED90u   /* u32 : paquet de la piste (+4, +8, +12, +16, +20, +24, +108) */
#define TRACK_EXTRA         0x8009ED9Cu
#define OBJ_CTX_0           0x8009EDA0u   /* u32 : paquet des modèles du rider */
#define OBJ_LISTS_A         0x8009EDA4u
#define TRACK_MODEL         0x8009EDACu   /* u32 : modèle du décor (TMD) */
#define TRACK_DOBJ          0x8009EDB0u   /* GsDOBJ2 du décor */
#define TRACK_COORD         0x8009EDC0u   /* GsCOORDINATE2 du décor */
#define BP_FX_OBJ           0x800A003Cu   /* u32 : modèle particulier des pistes 9 et 13 */
#define SKY_MODEL           0x800A0244u   /* u32 : modèle du ciel */

/* envoie en VRAM l'image n du paquet pack (palette en (cx, cy), image en (x, y)) et attend la fin du transfert */
static void upload_tim(u32 pack, s32 n, u32 cx, u32 cy, u32 x, u32 y) {
    wr32(SP + 16, y);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * (u32)n), cx, cy, x);
    CALL1(DRAW_SYNC, 0);
}

/* textures du personnage who (planche, tenue) depuis le paquet pack, sauf pour le personnage 5 */
static void upload_rider(u32 pack, s32 who, s32 board, s32 outfit, u32 cy_b, u32 y_b, u32 cy_o, u32 x_o) {
    if (who == 5) return;
    upload_tim(pack, board, 768, cy_b, 512, y_b);
    if (outfit < 4) upload_tim(pack, outfit, 768, cy_o, x_o, 128);
}

/* 0x800629FC : charge les données de la course : image du rider, textures des planches et des tenues, listes
 * d'objets, paquet de la piste, modèles du décor ; garde la palette de la jauge ; réserve les tampons de la piste */
static void bp_load_race_data(u32 files, u32 prm) {
    SP -= 184;
    s32 course = rds16(prm + 20);
    s32 who1 = rds16(prm), who2 = rds16(prm + 10);
    s32 board1 = rds16(prm + 8) + 4, board2 = rds16(prm + 18) + 4;
    s32 outfit1 = (s16)(rds16(prm + 2) / 3) + 1, outfit2 = (s16)(rds16(prm + 12) / 3) + 1;
    u32 flip1 = rds16(RIDER_FLIPPED + 2 * who1) ? (u32)-1 : 0;
    u32 flip2 = rds16(RIDER_FLIPPED + 2 * who2) ? (u32)-1 : 0;
    wr32(SP + 16, 0);                                   /* image du rider */
    CALL4(UPLOAD_IMAGE, rd32(files + 32), 768, 493, 576);
    CALL1(DRAW_SYNC, 0);
    CALL1(HEAP_FREE, rd32(files + 32));
    u32 pack = rd32(files + 28);
    wr32(files + 32, 0);
    CALL1(BP_RELOC_TABLE, pack);
    upload_rider(pack, who1, board1, outfit1, 495, 0, 496, 512);    /* joueur 1 */
    upload_rider(pack, who2, board2, outfit2, 502, 64, 503, 544);   /* joueur 2 */
    CALL1(HEAP_FREE, rd32(files + 28));
    wr32(files + 28, 0);
    if (rds16(prm + 8) == 23) {                         /* planche 23 : palette et image prises en RAM */
        u32 rect = SP + 104;
        wr16(rect + 4, 256); wr16(rect + 6, 1); wr16(rect + 0, 768); wr16(rect + 2, 495);
        CALL2(LOAD_IMAGE, rect, 0x801F1E00u);
        wr16(rect + 4, 64); wr16(rect + 6, 64); wr16(rect + 0, 512); wr16(rect + 2, 0);
        CALL2(LOAD_IMAGE, rect, 0x801F2000u);
    }
    CALL2(BP_MIRROR_TEXTURES, flip1, flip2);
    wr32(OBJ_CTX_0, rd32(files + 16));
    CALL1(BP_RELOC_TABLE, rd32(files + 16));
    wr32(OBJ_LISTS_A, rd32(files + 20));
    if (rd32(files + 20) != 0) CALL1(BP_RELOC_TABLE, rd32(files + 20));
    wr32(TRACK_OBJ_LIST2, rd32(files + 24));
    if (rd32(files + 24) != 0) CALL1(BP_RELOC_TABLE, rd32(files + 24));
    wr32(TRACK_OBJ_LIST, rd32(OBJ_LISTS_A));
    static const u32 lists[2] = { TRACK_OBJ_LIST, TRACK_OBJ_LIST2 };
    for (int l = 0; l < 2; l++) {                       /* prépare chaque objet des deux listes (+3 : nombre) */
        u32 p = rd32(lists[l]);
        if (p == 0) continue;
        u32 n = rd8(p + 3);
        for (u32 k = 1; k <= n; k++) CALL1(BP_RELOC_OFFSETS, rd32(rd32(lists[l]) + 4 * k));
    }
    wr32(TRACK_PACK, rd32(files + 12));
    CALL1(BP_RELOC_TABLE, rd32(files + 12));
    u32 tp = rd32(TRACK_PACK);
    wr32(COURSE_INFO, rd32(tp + 4));
    wr32(RACE_INFO, rd32(tp + 8));
    wr32(TRACK_EXTRA, rd32(tp + 12));
    CALL2(BP_COL_MESH_SET, rd32(tp + 8), rd32(tp + 12));
    u32 model = rd32(rd32(TRACK_PACK) + 24);
    wr32(TRACK_MODEL, model);
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    CALL3(GS_LINK_OBJECT4, rd32(TRACK_MODEL) + 12, TRACK_DOBJ, 0);
    tp = rd32(TRACK_PACK);
    wr32(TRACK_DOBJ + 4, TRACK_COORD);
    wr32(TRACK_DOBJ, 0);
    u32 sky = rd32(tp + 20);
    wr32(SKY_MODEL, sky);
    CALL1(GS_MAP_MODELING_DATA, sky + 4);
    if (course == 9 || course == 13) {                  /* objet particulier dans BP_FX_OBJ */
        u32 m = rd32(rd32(TRACK_PACK) + (course == 9 ? 16 : 108));
        wr32(EXTRA_MODEL, 0);
        wr32(BP_FX_OBJ, m);
    } else if (course >= 3 && course < 5) {             /* ou dans EXTRA_MODEL */
        u32 m = rd32(rd32(TRACK_PACK) + 16);
        wr32(BP_FX_OBJ, 0);
        wr32(EXTRA_MODEL, m);
    } else {
        wr32(EXTRA_MODEL, 0);
        wr32(BP_FX_OBJ, 0);
    }
    if (rd32(EXTRA_MODEL) != 0) CALL1(GS_MAP_MODELING_DATA, rd32(EXTRA_MODEL) + 4);
    for (int i = 0; i < 16; i++) { wr32(GAUGE_CLUT_OFF + 4 * i, 0); wr32(GAUGE_CLUT_ON + 4 * i, 0); }
    u32 rect = SP + 104;                                /* palette allumée de la jauge lue en VRAM (784, 451) */
    wr16(rect + 0, 784); wr16(rect + 2, 451); wr16(rect + 4, 16); wr16(rect + 6, 1);
    CALL2(STORE_IMAGE, rect, GAUGE_CLUT_ON);
    CALL0(BP_ALLOC_TRACK);
    SP += 184;
}
static void bp_load_race_data_(void) { bp_load_race_data(A0, A1); }

const GameFn game_bp_a[] = {
    { 0x80064EEC,   2, 0xE723A58E, bp_nop,                "bp_nop",                0,      2 },
    { 0x80068F10,   5, 0xC406E199, bp_return_zero,        "bp_return_zero",        OUT_V0, 5 },
    { 0x8007920C,   8, 0x914DF690, bp_free_ptr,           "bp_free_ptr",           0,      33 },
    { 0x8007814C,  10, 0x597F28B6, bp_free_dome,          "bp_free_dome",          0,      45 },
    { 0x80078698,  10, 0xAD0E3C33, bp_free_snow,          "bp_free_snow",          0,      49 },
    { 0x800630A8,  14, 0xAEF67B97, bp_free_track_bufs,    "bp_free_track_bufs",    0,      81 },
    { 0x800748FC,  14, 0xD5D3A754, bp_free_bufs_a,        "bp_free_bufs_a",        0,      91 },
    { 0x80063030,  30, 0x9B76FB41, bp_allocTrackBuffers_, "bp_allocTrackBuffers",  OUT_V0 | OUT_AT, 194 },
    { 0x8006AA40,  15, 0x18D72333, bp_sort_start_banner,  "bp_sort_start_banner",  0,      50 },
    { 0x8007EEF4,  47, 0x1117A54A, bp_clut_restore_,      "bp_clut_restore",       OUT_V0, 792 },
    { 0x80093E6C,  92, 0x317F737C, bp_rotate_vector_l_,   "bp_rotate_vector_l",    0,      325 },
    { 0x80094CE8,  41, 0x2C8DA4C4, bp_anim_group_,        "bp_anim_group",         OUT_V0, 7170 },
    { 0x80095764,  41, 0xAB7312FD, bp_anim_group_undo_,   "bp_anim_group_undo",    OUT_V0, 6500 },
    { 0x8006217C, 105, 0x36BB92D5, bp_rider_nudge_,       "bp_rider_nudge",        0,      275 },
    { 0x80068B70,  75, 0x424D5F2C, bp_riderRotMatrices_,  "bp_riderRotMatrices",   0,      616 },
    { 0x8005D680, 265, 0x33C89F0C, bp_draw_player_view_,  "bp_draw_player_view",   OUT_V0, 179639 },
    { 0x8005E424, 143, 0x5B4ADEE2, bp_draw_objects_,      "bp_draw_objects",       0,      23129 },
    { 0x800607A8, 227, 0x5B95BE40, bp_camera_follow_,     "bp_camera_follow",      0,      602 },
    { 0x8006F820,  85, 0x21481407, bp_col_reset,          "bp_col_reset",          0,      334 },
    { 0x80062744, 174, 0xA1B93418, bp_initRace_,          "bp_initRace",           0,      113223 },
    { 0x8005B7E4, 159, 0xBF7FB234, bp_alloc_race_,        "bp_alloc_race",         OUT_V0, 63060 },
    { 0x800854B4,  12, 0xB217BB18, bp_glow_reset,         "bp_glow_reset",         0,      12 },
    { 0x8005ECA0,  50, 0xA29CB9ED, bp_rider_fx_,          "bp_rider_fx",           0,      841 },
    { 0x8005EB60,  80, 0x0F5A1B5C, bp_rider_fx2_,         "bp_rider_fx2",          0,      142 },
    { 0x8006B1EC,  77, 0x4B4AFBF6, bp_draw_gauge_,        "bp_draw_gauge",         0,      409 },
    { 0x8006B320,  80, 0x6B8A1468, bp_draw_speed_glow_,   "bp_draw_speed_glow",    0,      342 },
    { 0x80085BFC, 335, 0x968D46F4, bp_glow_,              "bp_glow",               OUT_V0, 288 },
    { 0x80086F14, 111, 0xA339DA06, bp_print_small_,       "bp_print_small",        OUT_V0, 1534 },
    { 0x8006F974, 348, 0x4ABA67D0, bp_collide_,           "bp_collide",            OUT_V0, 998 },
    { 0x8006FEE4, 265, 0x3C36ACA6, bp_zone_edges_,        "bp_zone_edges",         0,      641 },
    { 0x800711BC, 602, 0xD869E9C8, bp_racerBumpResponse_, "bp_racerBumpResponse",  0,      709 },
    { 0x8005B274, 348, 0xBDC5ACFE, bp_init_race_,         "bp_init_race",          OUT_AT, 47637 },
    { 0x80063880, 259, 0x7EC39E2A, bp_initRacers_,        "bp_initRacers",         0,      40628 },
    { 0x800629FC, 397, 0x823A96C9, bp_load_race_data_,    "bp_load_race_data",     0,      19189 },
    { 0 } };
