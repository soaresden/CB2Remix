/* Course à plusieurs riders (overlay SBC2.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après les
 * copies depuis SBC1 (structures décalées) : libération des tampons, caméra (mode suivant, vue subjective), saut
 * (départ, note), rotation d'un vecteur, tri des triangles FT3 d'un objet proche, fin d'une image (VSync, envoi de
 * la table d'ordre). Restent en code d'origine : la pause (0x80061CD8, 0x80061D10 : CdlPause / reprise du CD, trop
 * longues), le chargement des voix (0x80066BE0, 0x80066CE4 : attente de la lecture en continu) et les boucles de la
 * course (0x8005AEAC, 0x8005C278, 0x800645C0, 0x80061914).
 *
 * Même code que les fonctions de SBC1 (sbc1_e.c, sbc1_f.c) aux adresses près : le rider de SBC2 a 16 octets de plus
 * insérés vers +2044 (sbc2_a.c), d'où +3164 sens inversé (SBC1 : +3148), +3136 réglages de la planche (+3120),
 * +18660 poussée verticale (+18644), +18672/+18680 vitesse x/z (+18656/+18664), +2206 figures connues (+2190),
 * +3146 figures enchaînées (+3130), +3256/+3260 angles de la planche (+3240/+3244). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define CORDIC_ATAN         0x8001F818u   /* arc tangente de y / 4096 (CORDIC) */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */
#define APPLY_MATRIX_LV     0x8001FD4Cu   /* ApplyMatrixLV(m, VECTOR *v, VECTOR *out) */
#define ROT_MATRIX          0x8002077Cu   /* RotMatrix(SVECTOR *rotation, MATRIX *m) */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define GS_IDMATRIX         0x80059160u   /* MATRIX : matrice unité */
/* ---- fonctions de l'overlay SBC2 ---- */
#define SBC2_RUN_MISSED     0x8006B380u   /* saut raté : remet le saut à zéro (sbc2_8006A1EC) */
#define SBC2_RUN_SCORE      0x8006B410u   /* note totale d'un saut (sbc2_checksum) */
#define SBC2_LENGTH_2D      0x8008A668u   /* longueur de (x, y) pris sur 16 bits signés */
#define SBC2_ROTATE_VECTOR_L 0x8008B3D8u  /* tourne un VECTOR par l'inverse de la rotation courante (ci-dessous) */
/* ---- variables de l'overlay SBC2 ---- */
#define JUMP_FORCE          0x8008D4FCu   /* s32 : force du saut (multipliée par celle de la planche) */
#define JUMP_FORCE_SMALL    0x8008D500u   /* s32 : force du petit saut */
#define TRICK_POINTS        0x8008F2ECu   /* s32[14] : points de chaque figure du rider (14e : inconnue) */
#define SPEED_POINTS        0x8008F320u   /* u16[16] : note de vitesse (pourcentage de la vitesse maximale) */
#define DRIFT_POINTS        0x8008F340u   /* u16[9] : note de l'écart entre cap et mouvement (par 128 d'angle) */
#define ROT_CACHED          0x8009B998u   /* SVECTOR : rotation (inversée) de ROT_MATRIX_2, refaite au changement */
#define ROT_CUR             0x8009BC38u   /* SVECTOR : rotation courante (angles sur 12 bits) */
#define ROT_MATRIX_2        0x8009BD58u   /* MATRIX : matrice de la rotation inverse de ROT_CUR */
#define SEG_BUF             0x8009B9A4u   /* u32 : tampon réservé, 16 octets par segment de piste */
#define SEG_BUF2            0x8009BBB0u   /* u32 : tampon réservé, 80 octets par … */
#define BUF_360             0x8009ABD8u   /* u32 : 18 SPRT (20 octets) des images de l'écran de course */
#define BUF_216             0x8009ABDCu   /* u32 : 18 DR_MODE (12 octets) qui vont avec */
#define DOME_PTS            0x8009AC20u   /* u32 : points du dôme du ciel */
#define RPOINTS             0x8009BBA0u   /* u32 : tableau de points au hasard (flocons) */
/* ---- champs du rider (SBC2) ---- */
#define R_POS_X             44            /* s32 : position x (+52 : z) */
#define R_POS_Z             52
#define R_HEADING           474           /* s16 : cap */
#define R_CAMERA            1752          /* u32 : caméra du rider */
#define R_STATS             1756          /* caractéristiques de conduite (+32 s32 vitesse maximale) */
#define R_FALL              1844          /* chute / saut (+4 en chute, +24/+28 rotations, +36) */
#define R_SPINNING          1864          /* u32 : rotation de côté en cours */
#define R_TRICKS            2206          /* s16 : figures connues du rider (13, une toutes les 72 octets) */
#define R_COMBOS            3146          /* s16[2][2] : figures enchaînées */
#define R_BOARD             3136          /* u32 : réglages de la planche (+0 s32 force du saut) */
#define R_REVERSED          3164          /* s16 : sens inversé */
#define R_BOARD_PITCH       3256          /* s16 : angle de la planche (tangage) */
#define R_BOARD_YAW         3260          /* s16 : angle de la planche (cap) */
#define R_PUSH_Y            18660         /* s32 : poussée verticale de l'image */
#define R_SPEED_X           18672         /* s32 : vitesse x (+18680 : z) */
#define R_SPEED_Z           18680

/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }

/* ================================================================== libération des tampons */

/* 0x8007B548 : rend un bloc au tas (simple relais de HEAP_FREE ; sert aux groupes de particules) */
static void sbc2_free_ptr(void) {
    SP -= 24;
    CALL1(HEAP_FREE, A0);
    SP += 24;
}

/* 0x8007A488 : rend au tas les points du dôme du ciel */
static void sbc2_free_dome(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(DOME_PTS));
    SP += 24;
}

/* 0x8007A9D4 : rend au tas le tableau des points au hasard (flocons) */
static void sbc2_free_rpoints(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(RPOINTS));
    SP += 24;
}

/* 0x80076C38 : rend au tas les SPRT et DR_MODE de l'écran de course */
static void sbc2_free_hud_bufs(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(BUF_360));
    CALL1(HEAP_FREE, rd32(BUF_216));
    SP += 24;
}

/* 0x8006516C : rend au tas les deux tampons de la piste */
static void sbc2_free_track_bufs(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(SEG_BUF));
    CALL1(HEAP_FREE, rd32(SEG_BUF2));
    SP += 24;
}

/* ================================================================== caméra */

/* 0x80061EBC : passe au mode de caméra suivant (0 -> 1, 1/5/6 -> 0, 2 -> 6) et recale son cap sur celui du rider */
static void sbc2_next_camera(u32 r) {
    u32 cam = rd32(r + R_CAMERA);
    s16 mode = rds16(cam);
    switch (mode) {
    case 0: mode = 1; break;
    case 1: case 5: case 6: mode = 0; break;
    case 2: mode = 6; break;
    default: break;
    }
    wr16(cam, (u16)mode);
    s32 heading = rds16(r + R_HEADING);
    if (rds16(r + R_REVERSED) != 0) heading += 2048;
    wr32(cam + 280, (u32)heading);
    wr16(cam + 8, 0);
}
static void sbc2_next_camera_(void) { sbc2_next_camera(A0); }

/* 0x8008B3D8 : tourne le VECTOR (32 bits) in par l'inverse de la rotation courante ROT_CUR (out = ROT_MATRIX_2 . in) ;
 * la matrice n'est refaite que si ROT_CUR a changé depuis la dernière fois */
static void sbc2_rotate_vector_l(u32 in, u32 out) {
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
static void sbc2_rotate_vector_l_(void) { sbc2_rotate_vector_l(A0, A1); }

/* tangage de la vue subjective (en dixièmes de degré) : l'historique de 4 valeurs (cam + 272) n'est changé que
 * quand il va dans un seul sens ; renvoie la valeur cible (dixièmes de degré) */
static s32 first_pitch_target(u32 r, u32 cam, u32 hist, u32 pitch) {
    s32 k = rds32(cam + 396) + 1;
    u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);      /* position suivante de l'historique de la caméra */
    u32 v = SP + 16;                                     /* VECTOR sur la pile : écart rider - caméra */
    wr32(v, rd32(r + 44) - rd32(e));
    wr32(v + 4, rd32(r + 48) - rd32(e + 4));
    wr32(v + 8, rd32(r + 52) - rd32(e + 8));
    CALL2(SBC2_ROTATE_VECTOR_L, v, v);
    s32 len = (s32)CALL2(SBC2_LENGTH_2D, (u32)(s32)rds16(v), (u32)(s32)rds16(v + 8));
    if (rds32(v + 8) > 0) len = -len;
    s32 a = 0;
    if (len != 0) a = (s32)CALL1(CORDIC_ATAN, (u32)sdiv((s32)(rd32(v + 4) << 12), len));
    if (rds16(r + R_REVERSED) != 0) a = -a;
    s32 target = (s32)((u32)a * 3600) >> 12;
    /* sens de l'historique : +1 montant, -1 descendant, 0 plat ou changeant */
    s16 p = (s16)pitch;
    s32 trend = 0, i = 1;
    if (rds16(hist) != p) trend = p < rds16(hist) ? 1 : -1;
    for (; i < 4; i++) {
        s16 h = rds16(hist + 2 * (u32)i);
        if (h == p) continue;
        s32 t = p < h ? 1 : -1;
        if (trend == 0) trend = t;
        else if (trend * t < 0) { trend = 0; break; }
    }
    if (trend != 0) {
        if (i != 4) {                                    /* jamais : la boucle n'est interrompue qu'avec trend = 0 */
            for (int j = 3; j >= 0; j--) wr16(hist + 2 * (u32)j, (u16)pitch);
        } else if (trend > 0) {
            for (u32 j = 0; j < 4; j++)
                if (target < rds16(hist + 2 * j)) { for (; j < 4; j++) wr16(hist + 2 * j, (u16)target); break; }
        } else {
            for (u32 j = 0; j < 4; j++)
                if (rds16(hist + 2 * j) < target) { for (; j < 4; j++) wr16(hist + 2 * j, (u16)target); break; }
        }
    }
    return target;
}

/* 0x800623FC : caméra subjective (mode 1) du rider r : tangage (dixièmes de degré, cam + 276) qui suit la pente vers
 * la position suivante de l'historique, secousse de shake images (réception), cap (cam + 280) qui suit celui du
 * rider (au plus 170 par image, sauf en rotation), puis matrice de la vue ; hold : garder tangage et cap. Renvoie
 * le compte de la secousse */
static u32 sbc2_camera_first(u32 r, s32 shake, u32 hold) {
    u32 cam = rd32(r + R_CAMERA);
    u32 pitch = rd16(cam + 276);                         /* registre de 32 bits : comparé sur ses 16 bits bas */
    u32 yaw = rd32(cam + 280);
    u32 hist = rd32(cam + 272);
    SP -= 64;
    if (hold == 0) {
        s32 target = first_pitch_target(r, cam, hist, pitch);
        s32 old = rds16(hist);
        for (u32 j = 0; j < 3; j++) wr16(hist + 2 * j, rd16(hist + 2 * j + 2));
        wr16(hist + 6, (u16)target);
        /* rapprochement du tangage vers la plus ancienne valeur : par pas de 5 (15 pendant la secousse) */
        s32 tol = 5, step = 5;
        if (rd32(cam + 416) != 0 && shake != 0 && rds32(cam + 412) < 9) { tol = 15; step = shake > 0 ? 15 : 5; }
        s32 p = (s16)pitch;
        if (old >= p) {
            if (rds32(cam + 416) == -2) wr32(cam + 416, 0);
            pitch = old - p > tol ? pitch + (u32)step : (u32)old;
        } else {
            if (rds32(cam + 416) == -1) wr32(cam + 416, (u32)-2);
            pitch = p - old > tol ? pitch - (u32)step : (u32)old;
        }
        /* secousse : +404 en cours, +408 amplitude, +412 compte à rebours, +416 sens */
        if (shake > 0) {
            if (rd32(cam + 404) == 0) {
                wr32(cam + 408, 100);
                wr32(cam + 412, 10);
                wr32(cam + 416, (u32)-1);
                wr32(cam + 404, ~rd32(cam + 404));
            } else if (rd32(cam + 412) != 0) {
                wr32(cam + 412, rd32(cam + 412) - 1);
            } else {
                s32 d = rds32(cam + 408);
                if (d >= 11) d = 10;
                wr32(cam + 408, rd32(cam + 408) - (u32)d);
            }
            u32 n = rd32(cam + 412);
            if (n - 7 < 2) pitch += 60;                  /* images 7 et 8 : à-coup */
            if (n == 0) shake--;
        } else {
            shake = 0;
            wr32(cam + 404, 0); wr32(cam + 408, 0); wr32(cam + 412, 0); wr32(cam + 416, 0);
        }
        if ((s16)pitch > 800) pitch = 800;
        if ((s16)pitch < -800) pitch = (u32)-800;
        /* cap */
        s32 want = rds16(r + R_HEADING) - (rds16(r + R_REVERSED) != 0 ? 2048 : 0);
        s32 d = (s32)((u32)(want - (s32)yaw) << 20) >> 20;
        if ((rds16(r + 62) != 0 && rd32(r + R_SPINNING) != 0) || (u32)(d + 169) < 339) yaw = (u32)want;
        else yaw += d > 0 ? 170 : (u32)-170;
        yaw = (u32)((s32)(yaw << 20) >> 20);
    }
    s32 rx = (s32)(pitch << 16) >> 4;
    rx /= 3600;                                          /* dixièmes de degré -> angle (4096 = un tour) */
    u32 m = cam + 56;
    for (u32 k = 0; k < 32; k += 4) wr32(m + k, rd32(GS_IDMATRIX + k));
    s32 tilt = rds16(r + R_BOARD_PITCH);
    if (rds16(r + R_REVERSED) != 0) tilt = -tilt;
    wr16(cam + 44, (u16)(rx + tilt));
    wr16(cam + 46, 0);
    wr16(cam + 48, 0);
    CALL2(ROT_MATRIX_X, (u32)rx, m);
    CALL2(ROT_MATRIX_Y, yaw - (u32)(s32)rds16(r + R_BOARD_YAW), m);
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + R_BOARD_PITCH), m);
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + R_BOARD_YAW), m);
    s32 eye = rds16(cam + 132);
    u32 base = rd32(cam + 16);
    wr32(cam + 124, 0);
    wr32(cam + 52, 0);
    wr16(cam + 276, (u16)pitch);
    wr32(cam + 280, yaw);
    wr32(cam + 80, (u32)(-eye) - base);                  /* hauteur de l'œil */
    wr32(cam + 420, (u32)(s32)rds16(r + 60));
    SP += 64;
    return (u32)shake;
}
static void sbc2_camera_first_(void) { V0 = sbc2_camera_first(A0, (s32)A1, A2); }

/* ================================================================== saut */

/* 0x80064214 : départ du saut (small : petit saut) : poussée vers le haut = force du saut x force de la planche */
static void sbc2_jump_start(u32 r, u32 small) {
    s32 force = -(s32)rd32(small ? JUMP_FORCE_SMALL : JUMP_FORCE);
    s32 v = (s32)((u32)force * (u32)(rds32(rd32(r + R_BOARD)) >> 6));
    if (v < 0) v += 63;
    wr32(r + R_PUSH_Y, rd32(r + R_PUSH_Y) + (u32)(v >> 6));
}
static void sbc2_jump_start_(void) { sbc2_jump_start(A0, A1); }

/* 0x8006AFE0 : note d'un saut qui se termine (r, saut s : 52 octets). Le saut reçoit : +0 note de vitesse, +2 sens
 * de la rotation, +3 note de la chute, +4/+5 notes des deux figures enchaînées, +6 note de l'écart entre le cap et
 * la direction du mouvement (si le rider tourne sur lui-même), +7 0, +10/+12 points des rotations, +14 bonus de
 * double rotation, +16 longueur du saut (depuis le départ en +40/+44), +28 s16[2] place de chaque figure dans la
 * table du rider (-1 : aucune), +32/+34 rotations ; renvoie la note totale */
static u32 sbc2_jump_score(u32 r, u32 s) {
    u32 stats = r + R_STATS, fall = r + R_FALL;
    SP -= 40;
    if (rd32(r + R_SPINNING) != 0) {
        s32 ang = (s32)CALL2(RATAN2, rd32(r + R_SPEED_X), rd32(r + R_SPEED_Z));
        s32 d = (s32)((u32)(rds16(r + R_HEADING) - ang) << 20) >> 20;
        if (d < 0) d = -d;
        if (d > 1024) d = 2048 - d;                    /* écart ramené à un quart de tour */
        wr8(s + 6, (u8)rd16(DRIFT_POINTS + 2 * (u32)(d >> 7)));
    } else {
        wr8(s + 6, 0);
    }
    /* deux figures enchaînées : la seconde si elle existe, sinon la première */
    for (u32 i = 0; i < 2; i++) {
        s32 trick = rds16(r + R_COMBOS + 2 + 4 * i);
        if (trick == 0) trick = rds16(r + R_COMBOS + 4 * i);
        wr16(s + 28 + 2 * i, 0xFFFF);
        if (trick < 0) continue;
        u32 k = 0;
        for (; k < 13; k++)
            if (trick == rds16(r + R_TRICKS + 72 * k)) { wr16(s + 28 + 2 * i, (u16)k); break; }
        s32 pts = rds32(TRICK_POINTS + 4 * k);         /* k = 13 : figure inconnue */
        if (i == 0) wr8(s + 4, (u8)pts);
        else        wr8(s + 4 + i, (u8)(pts + pts / 2));
    }
    wr8(s + 3, rd8(s + 4) != 0 ? (u8)(rd32(fall + 36) + 20) : 0);
    /* longueur du saut */
    u32 dx = rd32(r + R_POS_X) - rd32(s + 40), dz = rd32(r + R_POS_Z) - rd32(s + 44);
    wr16(s + 16, (u16)(CALL1(SQUARE_ROOT0, dx * dx + dz * dz) >> 8));
    /* vitesse en pour cent de la vitesse maximale du rider -> note */
    s32 pct = sdiv((s32)(rd32(s + 24) * 100), rds32(stats + 32));
    if (pct < 50) pct /= 10;
    else {
        if (pct >= 99) pct = 100;
        pct = (pct - 50) / 5 + 5;
    }
    wr8(s, (u8)rd16(SPEED_POINTS + 2 * (u32)pct));
    /* rotations avant et de côté */
    s32 rot = rds32(fall + 28);
    wr16(s + 32, (u16)rot);
    wr16(s + 10, (u16)((rot < 0 ? 0u - (u32)rot : (u32)rot) * 50));
    u32 sense = rd8(s + 1) == 0 ? 0u - (u32)(rot > 0) : (u32)(rot >> 31);
    wr8(s + 2, (u8)(sense & 0x1e));
    wr8(s + 7, 0);
    s32 rot2 = rds32(fall + 24);
    wr16(s + 34, (u16)rot2);
    wr16(s + 12, (u16)((rot2 < 0 ? 0u - (u32)rot2 : (u32)rot2) * 200));
    if (rd32(fall + 28) != 0 && rd32(fall + 24) != 0) wr16(s + 14, rds16(s + 36) != 0 ? 100 : 50);
    if (rd32(fall + 4) != 0) CALL1(SBC2_RUN_MISSED, s);
    u32 total = CALL1(SBC2_RUN_SCORE, s);
    SP += 40;
    return total;
}
static void sbc2_jump_score_(void) { V0 = sbc2_jump_score(A0, A1); }

/* ================================================================== triangles texturés plats éclairés (FT3) */

#define GS_DIV              0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut de l'objet) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define CLIP_TRIANGLE_FT    0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) : découpe par le plan
                                           * proche ; rend le nombre de sommets */
#define TMD_DIV_FT3         0x800246D0u   /* draw_mesh_ft3 : triangles FT3 éclairés subdivisés (mêmes arguments) */
#define SUBDIV_FT3_TOP      0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SET_POLY_FT3        0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_FT4        0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define POINTS_CLOSE        0x80087234u   /* sbc2_points_close : -1 si les trois points tiennent dans 1024 x 512 */
#define NEAR_Z              0x8009B98Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée */
#define VIEW_CLIP           0x8009B9BCu   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */
#define SUBDIV_RET          0x8008A2DCu   /* adresse de retour de l'appel de SUBDIV_FT3_TOP (rangée en RAM) */

/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* commandes du GTE (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */

/* code de sortie d'un point (x, y) de l'écran par rapport à VIEW_CLIP (bits 0-1 : à gauche / à droite, bits 2-3 :
 * en haut / en bas) */
static u32 outcode(u32 xy) {
    s32 x = rds16(xy), y = rds16(xy + 2);
    u32 c = x < rds32(VIEW_CLIP) ? 1 : 0;
    if (rds32(VIEW_CLIP + 8) < x) c |= 2;
    if (y < rds32(VIEW_CLIP + 4)) c |= 4;
    if (rds32(VIEW_CLIP + 12) < y) c |= 8;
    return c;
}

/* rejet d'une face : aucun sommet dans l'écran et chaque côté reste du même côté de l'écran en x ou en y */
static int face_outside(u32 c0, u32 c1, u32 c2) {
    if (c0 == 0 || c1 == 0 || c2 == 0) return 0;
    int out01 = (c0 & 3) == (c1 & 3) || (c0 & 12) == (c1 & 12);
    int out12 = (c1 & 3) == (c2 & 3) || (c1 & 12) == (c2 & 12);
    int out20 = (c2 & 3) == (c0 & 3) || (c2 & 12) == (c0 & 12);
    return out01 && out12 && out20;
}

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(e) & 0x00ffffff));
    wr32(e, (rd32(e) & 0xff000000) | (p & 0x00ffffff));
}

/* sommet de la face de subdivision à partir d'un sommet découpé, avec la couleur rgb (4 octets) de la face */
static void subdiv_vertex_rgb(u32 d, u32 a, u32 rgb) {
    copy_bytes(d, a, 8);
    wr32(d + 8, rd32(a + 32));
    copy_bytes(d + 12, rgb, 4);
    copy_bytes(d + 16, a + 24, 4);
    wr32(d + 20, rd32(a + 16));
}

/* en-tête de la face de subdivision (scr) : profondeur, taille de l'écran, CLUT et page, couleur, entrée de la
 * table d'ordre, adresses des trois sommets (+24, +48, +72) */
static void subdiv_face(u32 scr, u32 prim, u32 rgbc, u32 e) {
    wr32(scr, rd32(GS_DIV)); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
    wr16(scr + 12, rd16(prim + 6)); wr16(scr + 14, rd16(prim + 10));
    copy_bytes(scr + 16, rgbc, 4);
    wr32(scr + 168, scr + 24); wr32(scr + 172, scr + 48); wr32(scr + 20, e); wr32(scr + 176, scr + 72);
}

/* UV et xy d'un sommet découpé dans le sommet n d'un POLY_FT3 / POLY_FT4 (8 octets par sommet dès +8) */
static void ft_vertex(u32 out, int n, u32 a) {
    wr32(out + 8 + 8 * n, rd32(a + 24));
    wr16(out + 12 + 8 * n, rd16(a + 32));
}

/* une face FT3 éclairée du TMD (24 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16 normale, +18..+22
 * sommets), couleur de base gris moyen ; frame : cadre de 232 octets de sbc2_sort_ft3 ; rend la suite des paquets */
static u32 sort_ft3_one(u32 prim, u32 vert, u32 norm, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 112, clip = frame + 32;
    wr8(rgbc, 128); wr8(rgbc + 1, 128); wr8(rgbc + 2, 128); wr8(rgbc + 3, 0x24);
    u32 v0 = vert + rd16(prim + 18) * 8u, v1 = vert + rd16(prim + 20) * 8u, v2 = vert + rd16(prim + 22) * 8u;
    u32 n = norm + rd16(prim + 16) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
    else {
        if (face_outside(outcode(scr), outcode(scr + 4), outcode(scr + 8))) return out;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return out;            /* face de dos */
        u32 div = rd32(GS_DIV);
        if (div) {                                              /* subdivision de libgs */
            wr32(scr, div); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
            wr32(SP + 16, 1); wr32(SP + 20, shift); wr32(SP + 24, ot); wr32(SP + 28, scr);
            return CALL4(TMD_DIV_FT3, prim, vert, norm, out);
        }
        CALL1(SET_POLY_FT3, out);
        gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
        gte_command(GTE_NCCS);
        wr32(out + 4, gte_read_data(22));
        wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 8 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 20, rd16(prim + 8));
        wr8(out + 7, 0x24);
        wr16(out + 28, rd16(prim + 12));
        otz >>= shift & 31;
        ot_link(rd32(ot + 4) + (u32)otz * 4, out);
        return out + 32;
    }
    /* découpe par le plan proche */
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12); wr32(SP + 24, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_FT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
    gte_command(GTE_NCCS);
    wr32(rgbc, gte_read_data(22));                              /* couleur éclairée de la face */
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            subdiv_face(scr, prim, rgbc, e);
            subdiv_vertex_rgb(scr + 24, rd32(clip + 4 * i), rgbc);
            subdiv_vertex_rgb(scr + 48, rd32(clip + 4 * i + 4), rgbc);
            subdiv_vertex_rgb(scr + 72, rd32(clip), rgbc);
            out = CALLR2(SUBDIV_RET, SUBDIV_FT3_TOP, out, scr);
        }
        return out;
    }
    for (s32 i = 1; i < nv - 1;) {                              /* éventail : deux triangles par quadrilatère */
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            CALL1(SET_POLY_FT4, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            ft_vertex(out, 0, a); ft_vertex(out, 1, b); ft_vertex(out, 2, c);
            ft_vertex(out, 3, rd32(clip + 4 * i + 8));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x2C);
            ot_link(e, out);
            out += 40; i += 2;
        } else {
            CALL1(SET_POLY_FT3, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            ft_vertex(out, 0, a); ft_vertex(out, 1, b); ft_vertex(out, 2, c);
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x24);
            ot_link(e, out);
            out += 32; i++;
        }
    }
    return out;
}

/* 0x80089B68 : tri des triangles texturés plats éclairés d'un TMD (code 0x24) pour un objet proche de la caméra :
 * comme la routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la
 * couleur de base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur
 * place. Rend la suite des paquets. */
static u32 sbc2_sort_ft3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 232;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 24) {
        out = sort_ft3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 232;
    return out;
}
static void sbc2_sort_ft3_(void) {
    V0 = sbc2_sort_ft3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

/* ================================================================== image de la course */

#define VSYNC               0x8003BE30u   /* VSync(n) : attend n VBlank depuis le précédent */
#define RESET_GRAPH         0x800293F8u   /* ResetGraph(mode) */
#define DRAW_OTAG           0x80029EB8u   /* DrawOTag(ot) */
#define GS_SORT_CLEAR       0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_SET_OFFSET       0x8002E3FCu   /* GsSetOffset(x, y) */
#define GS_SET_CLIP         0x8002E4F4u   /* GsSetClip(rect) */
#define GS_SWAP_DISP_BUFF   0x8002E574u   /* GsSwapDispBuff() */
#define SNDQ_UPDATE         0x800167D4u   /* sndq_update (main_a.c) : file des sons de la voix 17 */
#define CMDQ_PROCESS        0x80016B78u   /* cmdq_process (main_a.c) : lance les sons de la file CMDQ */
#define SBC2_DRAW_HUD_A     0x8005F4D8u   /* sbc2_draw_hud_a (ot, rider du joueur, vue, nombre de vues) */
#define SBC2_DRAW_PLAYER_VIEW 0x8005DC38u /* sbc2_draw_player_view (ot, 0, vue, nombre ; 1 argument sur la pile) :
                                           * -1 si rien n'a été dessiné (fond à effacer) */
#define SBC2_TEXTURE_SCROLL 0x80081100u   /* sbc2_texture_scroll : défilement des textures animées */
#define SBC2_FILL_VIEW      0x8005E1F0u   /* TILE de couleur (r ; v, b sur la pile) qui couvre le rectangle de la vue,
                                           * au fond de la table d'ordre (ot, -, rect, r) */
#define SBC2_CUR_OT         0x8009BBA4u   /* u32 : GsOT de l'image en cours */
#define SBC2_RIDERS         0x8009B9A8u   /* u32[3] : riders (le 1er : joueur) */
#define SBC2_SETTING        0x80091458u   /* s32 : réglage (nombre de VBlank par image) */
#define SBC2_VIEW           0x8009A8DCu   /* s16[2] décalage de la vue, puis RECT (8 octets) de sa découpe */
#define SBC2_ROUND_COPY     0x8009A904u   /* s16 : manche (copie) : choisit la couleur du fond */
#define SBC2_CLEAR_RGB      0x8008F010u   /* 8 octets par manche : r, v, b du fond quand rien n'est dessiné */

/* 0x8005DA9C : une image de la course : interface, vue du joueur, défilement des textures (dernière vue), attente
 * de la VBlank (SBC2_SETTING), échange des tampons, puis pour la vue : décalage, découpe, fond (effacé à la couleur
 * de la manche si la vue n'a rien dessiné, sinon TILE de couleur 0), envoi de la table d'ordre ; enfin les sons */
static void sbc2_end_frame(u32 view, u32 nviews, u32 arg) {
    SP -= 56;
    u32 drawn = SP + 24;                               /* résultat de chaque vue (une seule ici) */
    CALL4(SBC2_DRAW_HUD_A, rd32(SBC2_CUR_OT), rd32(SBC2_RIDERS), view, nviews);
    wr32(SP + 16, arg);
    wr32(drawn, CALL4(SBC2_DRAW_PLAYER_VIEW, rd32(SBC2_CUR_OT), 0, view, nviews));
    if (view == nviews) CALL0(SBC2_TEXTURE_SCROLL);
    CALL1(VSYNC, rd32(SBC2_SETTING));
    CALL1(RESET_GRAPH, 1);
    CALL0(GS_SWAP_DISP_BUFF);
    for (u32 i = 0; i < 1; i++) {
        u32 ot = SBC2_CUR_OT + 4 * i;
        CALL2(GS_SET_OFFSET, (u32)(s32)rds16(SBC2_VIEW + 4 * i), (u32)(s32)rds16(SBC2_VIEW + 2 + 4 * i));
        u32 rect = SBC2_VIEW + 4 + 8 * i;
        CALL1(GS_SET_CLIP, rect);
        if (rd32(drawn + 4 * i) == 0xFFFFFFFFu) {
            u32 rgb = SBC2_CLEAR_RGB + 8 * (u32)rds16(SBC2_ROUND_COPY);
            CALL4(GS_SORT_CLEAR, rd8(rgb), rd8(rgb + 1), rd8(rgb + 2), rd32(SBC2_CUR_OT));
        } else {
            wr32(SP + 16, 0); wr32(SP + 20, 0);
            CALL4(SBC2_FILL_VIEW, rd32(ot), i, rect, 0);
        }
        CALL1(DRAW_OTAG, rd32(rd32(ot) + 4) + 8188);     /* dernière entrée de la table (2048 entrées) */
    }
    CALL0(SNDQ_UPDATE);
    CALL0(CMDQ_PROCESS);
    SP += 56;
}
static void sbc2_end_frame_(void) { sbc2_end_frame(A0, A1, A2); }

const GameFn game_sbc2_g[] = {
    { 0x8007B548,   8, 0x914DF690, sbc2_free_ptr,          "sbc2_free_ptr",          0,      33 },
    { 0x8007A488,  10, 0xEA767F12, sbc2_free_dome,         "sbc2_free_dome",         0,      45 },
    { 0x8007A9D4,  10, 0xC10A5D06, sbc2_free_rpoints,      "sbc2_free_rpoints",      0,      49 },
    { 0x80076C38,  14, 0x2A848C59, sbc2_free_hud_bufs,     "sbc2_free_hud_bufs",     0,      91 },
    { 0x8006516C,  14, 0x2D133B98, sbc2_free_track_bufs,   "sbc2_free_track_bufs",   0,      81 },
    { 0x80061EBC,  27, 0xAB470A1D, sbc2_next_camera_,      "sbc2_next_camera",       0,      23 },
    { 0x8008B3D8,  92, 0xFEFD76C3, sbc2_rotate_vector_l_,  "sbc2_rotate_vector_l",   0,      300 },
    { 0x800623FC, 395, 0x98B394D8, sbc2_camera_first_,     "sbc2_camera_first",      OUT_V0, 1170 },
    { 0x80064214,  25, 0x7253A050, sbc2_jump_start_,       "sbc2_jump_start",        0,      21 },
    { 0x8006AFE0, 232, 0x5D4E4F9E, sbc2_jump_score_,       "sbc2_jump_score",        OUT_V0, 420 },
    { 0x80089B68, 646, 0x6C10DA8A, sbc2_sort_ft3_,         "sbc2_sort_ft3",          OUT_V0, 1450 },
    { 0x8005DA9C, 103, 0xB9D3F3CF, sbc2_end_frame_,        "sbc2_end_frame",         0,      300 },
    { 0 } };
