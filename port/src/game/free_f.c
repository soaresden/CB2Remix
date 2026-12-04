/* Descente libre (overlay FREE.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après les copies
 * depuis SBC1 et SBC2 (structures décalées) : libération des tampons, caméra (mode suivant, vue subjective, suivi),
 * saut (départ, note), rotation d'un vecteur, ombres, matrices du rider, flèche de direction, choc contre un bord
 * court, couleur d'une police, tri des triangles FT3 d'un objet proche, fin d'une image et fin de la descente.
 *
 * Même code que les fonctions de SBC1 (sbc1_e.c, sbc1_f.c) et de SBC2 (sbc2_g.c) aux adresses près : le rider de FREE
 * a 8 octets de plus insérés entre +1960 et +2120, d'où +3156 sens inversé (SBC1 : +3148), +3128 réglages de la
 * planche (+3120), +18652 poussée verticale (+18644), +18664/+18672 vitesse x/z (+18656/+18664), +2198 figures connues
 * (+2190), +3138 figures enchaînées (+3130), +3248/+3252 angles de la planche (+3240/+3244). */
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
#define FREE_RUN_MISSED     0x8006B25Cu   /* saut raté : remet le saut à zéro (free_8006A1EC) */
#define FREE_RUN_SCORE      0x8006B2ECu   /* note totale d'un saut (free_checksum) */
#define FREE_LENGTH_2D      0x80093984u   /* longueur de (x, y) pris sur 16 bits signés */
#define FREE_ROTATE_VECTOR_L 0x800946F4u  /* tourne un VECTOR par l'inverse de la rotation courante (ci-dessous) */
/* ---- variables de l'overlay SBC2 ---- */
#define JUMP_FORCE          0x80096668u   /* s32 : force du saut (multipliée par celle de la planche) */
#define JUMP_FORCE_SMALL    0x8009666Cu   /* s32 : force du petit saut */
#define TRICK_POINTS        0x800987C0u   /* s32[14] : points de chaque figure du rider (14e : inconnue) */
#define SPEED_POINTS        0x800987F4u   /* u16[16] : note de vitesse (pourcentage de la vitesse maximale) */
#define DRIFT_POINTS        0x80098814u   /* u16[9] : note de l'écart entre cap et mouvement (par 128 d'angle) */
#define ROT_CACHED          0x800A3D88u   /* SVECTOR : rotation (inversée) de ROT_MATRIX_2, refaite au changement */
#define ROT_CUR             0x800A4028u   /* SVECTOR : rotation courante (angles sur 12 bits) */
#define ROT_MATRIX_2        0x800A4148u   /* MATRIX : matrice de la rotation inverse de ROT_CUR */
#define BUF_360             0x800A2F98u   /* u32 : 18 SPRT (20 octets) des images de l'écran de course */
#define BUF_216             0x800A2F9Cu   /* u32 : 18 DR_MODE (12 octets) qui vont avec */
#define DOME_PTS            0x800A2FE0u   /* u32 : points du dôme du ciel */
#define RPOINTS             0x800A3F98u   /* u32 : tableau de points au hasard (flocons) */
/* ---- champs du rider (SBC2) ---- */
#define R_POS_X             44            /* s32 : position x (+52 : z) */
#define R_POS_Z             52
#define R_HEADING           474           /* s16 : cap */
#define R_CAMERA            1752          /* u32 : caméra du rider */
#define R_STATS             1756          /* caractéristiques de conduite (+32 s32 vitesse maximale) */
#define R_FALL              1844          /* chute / saut (+4 en chute, +24/+28 rotations, +36) */
#define R_SPINNING          1864          /* u32 : rotation de côté en cours */
#define R_TRICKS            2198          /* s16 : figures connues du rider (13, une toutes les 72 octets) */
#define R_COMBOS            3138          /* s16[2][2] : figures enchaînées */
#define R_BOARD             3128          /* u32 : réglages de la planche (+0 s32 force du saut) */
#define R_REVERSED          3156          /* s16 : sens inversé */
#define R_BOARD_PITCH       3248          /* s16 : angle de la planche (tangage) */
#define R_BOARD_YAW         3252          /* s16 : angle de la planche (cap) */
#define R_PUSH_Y            18652         /* s32 : poussée verticale de l'image */
#define R_SPEED_X           18664         /* s32 : vitesse x (+18672 : z) */
#define R_SPEED_Z           18672

/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }

/* ================================================================== libération des tampons */

/* 0x8007B6B0 : rend un bloc au tas (simple relais de HEAP_FREE ; sert aux groupes de particules) */
static void free_release_ptr(void) {
    SP -= 24;
    CALL1(HEAP_FREE, A0);
    SP += 24;
}

/* 0x8007A5F0 : rend au tas les points du dôme du ciel */
static void free_release_dome(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(DOME_PTS));
    SP += 24;
}

/* 0x8007AB3C : rend au tas le tableau des points au hasard (flocons) */
static void free_release_rpoints(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(RPOINTS));
    SP += 24;
}

/* 0x80076C60 : rend au tas les SPRT et DR_MODE de l'écran de course */
static void free_release_hud_bufs(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(BUF_360));
    CALL1(HEAP_FREE, rd32(BUF_216));
    SP += 24;
}

/* ================================================================== caméra */

/* 0x8006051C : passe au mode de caméra suivant (0 -> 1, 1/5/6 -> 0, 2 -> 6) et recale son cap sur celui du rider */
static void free_next_camera(u32 r) {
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
static void free_next_camera_(void) { free_next_camera(A0); }

/* 0x800946F4 : tourne le VECTOR (32 bits) in par l'inverse de la rotation courante ROT_CUR (out = ROT_MATRIX_2 . in) ;
 * la matrice n'est refaite que si ROT_CUR a changé depuis la dernière fois */
static void free_rotate_vector_l(u32 in, u32 out) {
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
static void free_rotate_vector_l_(void) { free_rotate_vector_l(A0, A1); }

/* tangage de la vue subjective (en dixièmes de degré) : l'historique de 4 valeurs (cam + 272) n'est changé que
 * quand il va dans un seul sens ; renvoie la valeur cible (dixièmes de degré) */
static s32 first_pitch_target(u32 r, u32 cam, u32 hist, u32 pitch) {
    s32 k = rds32(cam + 396) + 1;
    u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);      /* position suivante de l'historique de la caméra */
    u32 v = SP + 16;                                     /* VECTOR sur la pile : écart rider - caméra */
    wr32(v, rd32(r + 44) - rd32(e));
    wr32(v + 4, rd32(r + 48) - rd32(e + 4));
    wr32(v + 8, rd32(r + 52) - rd32(e + 8));
    CALL2(FREE_ROTATE_VECTOR_L, v, v);
    s32 len = (s32)CALL2(FREE_LENGTH_2D, (u32)(s32)rds16(v), (u32)(s32)rds16(v + 8));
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

/* 0x80060A5C : caméra subjective (mode 1) du rider r : tangage (dixièmes de degré, cam + 276) qui suit la pente vers
 * la position suivante de l'historique, secousse de shake images (réception), cap (cam + 280) qui suit celui du
 * rider (au plus 170 par image, sauf en rotation), puis matrice de la vue ; hold : garder tangage et cap. Renvoie
 * le compte de la secousse */
static u32 free_camera_first(u32 r, s32 shake, u32 hold) {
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
static void free_camera_first_(void) { V0 = free_camera_first(A0, (s32)A1, A2); }

/* ================================================================== saut */

/* 0x80062888 : départ du saut (small : petit saut) : poussée vers le haut = force du saut x force de la planche */
static void free_jump_start(u32 r, u32 small) {
    s32 force = -(s32)rd32(small ? JUMP_FORCE_SMALL : JUMP_FORCE);
    s32 v = (s32)((u32)force * (u32)(rds32(rd32(r + R_BOARD)) >> 6));
    if (v < 0) v += 63;
    wr32(r + R_PUSH_Y, rd32(r + R_PUSH_Y) + (u32)(v >> 6));
}
static void free_jump_start_(void) { free_jump_start(A0, A1); }

/* 0x8006AEBC : note d'un saut qui se termine (r, saut s : 52 octets). Le saut reçoit : +0 note de vitesse, +2 sens
 * de la rotation, +3 note de la chute, +4/+5 notes des deux figures enchaînées, +6 note de l'écart entre le cap et
 * la direction du mouvement (si le rider tourne sur lui-même), +7 0, +10/+12 points des rotations, +14 bonus de
 * double rotation, +16 longueur du saut (depuis le départ en +40/+44), +28 s16[2] place de chaque figure dans la
 * table du rider (-1 : aucune), +32/+34 rotations ; renvoie la note totale */
static u32 free_jump_score(u32 r, u32 s) {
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
    if (rd32(fall + 4) != 0) CALL1(FREE_RUN_MISSED, s);
    u32 total = CALL1(FREE_RUN_SCORE, s);
    SP += 40;
    return total;
}
static void free_jump_score_(void) { V0 = free_jump_score(A0, A1); }

/* ================================================================== mémoire de la course, ombres */

#define FREE_PARTICLES_FREE 0x8007B6B0u   /* free_release_ptr : rend la mémoire d'un groupe de particules */
#define FREE_FREE_SKY       0x8007A5F0u   /* free_release_dome : libère le fond (dôme) */
#define FREE_RIDER_SPEED    0x8006BAA8u   /* vitesse du rider, affichée ou non ; renvoie un pointeur gardé en +480 */
#define FREE_RIDERS         0x800A3DA0u   /* u32[2] : riders (pointeurs) */
#define FREE_RIDER_EXTRA    0x8009E240u   /* u32[2] : bloc annexe de 440 octets par rider */
#define FREE_OT_TAGS        0x800A2C94u   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define FREE_PLACED         0x800A2CB4u   /* u32 : 20 numéros d'objets affichés */
#define FREE_CUR_OT         0x800A3F9Cu   /* u32 : GsOT de l'image en cours */
#define N_RIDERS            2             /* le joueur et un autre rider (SBC2 : 3) */
#define R_MODEL             18708         /* u32 : groupe de particules du rider (SBC2 : +18716) */

static u32 rider(int i) { return rd32(FREE_RIDERS + 4 * (u32)i); }

/* 0x8005BC04 : rend la mémoire de la course (particules, blocs annexes et riders, tables d'ordre, objets placés,
 * fond) ; comme sbc2_free_race (sbc2_a.c) avec deux riders */
static void free_free_race(void) {
    SP -= 32;
    for (int i = 0; i < N_RIDERS; i++) {
        CALL1(FREE_PARTICLES_FREE, rd32(rider(i) + R_MODEL));
        CALL1(HEAP_FREE, rd32(FREE_RIDER_EXTRA + 4 * (u32)i));
        CALL1(HEAP_FREE, rider(i));
    }
    CALL1(HEAP_FREE, rd32(FREE_OT_TAGS));
    CALL1(HEAP_FREE, rd32(FREE_OT_TAGS + 4));
    CALL1(HEAP_FREE, rd32(FREE_PLACED));
    CALL0(FREE_FREE_SKY);
    SP += 32;
}

/* 0x8005F88C : ombres (et vitesse) des deux riders ; en mode 2, show n'est passé au joueur que si sa caméra n'est
 * pas en mode 3 */
static void free_draw_shadows(s32 mode, u32 show) {
    SP -= 56;
    for (int i = 0; i < N_RIDERS; i++) {
        u32 r = rider(i);
        u32 arg = 0;
        if (i == 0 && mode == 2) arg = rds16(rd32(r + R_CAMERA)) != 3 ? show : 0;
        wr32(SP + 16, 0);
        wr32(r + 480, CALL4(FREE_RIDER_SPEED, rd32(FREE_CUR_OT), r, arg, 0));
    }
    SP += 56;
}
static void free_draw_shadows_(void) { free_draw_shadows((s32)A0, A1); }

/* ================================================================== caméra qui suit */

#define SQUARE_ROOT_B       0x8001F97Cu   /* racine carrée (même routine que SQUARE_ROOT0) */
#define FREE_CAMERA_FILTER  0x8006086Cu   /* filtre du tangage de la caméra (cam, tangage, précédent) */

/* division par 3600 telle que le compilateur l'écrit (multiplication par l'inverse) */
static s32 div3600(s32 x) {
    u32 hi = (u32)(((s64)x * (s32)0x91A2B3C5u) >> 32);
    return ((s32)(hi + (u32)x) >> 11) - (x >> 31);
}

/* 0x80061088 : caméra qui suit le rider r (modes 0 et 6), comme sbc2_camera_follow (sbc2_b.c) : tangage d'après la
 * pente de l'historique, cap vers le rider seulement quand il est à moins de dist (+1796), sinon celui du rider
 * (+474, retourné à l'envers), hauteur qui monte en l'air.
 * on : garder les valeurs de l'image précédente */
static void free_camera_follow(u32 r, s32 dist, u32 on) {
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
        pitch = (s32)CALL3(FREE_CAMERA_FILTER, cam, (u32)p, (u32)(s32)(s16)pitch);
        s32 k = rds32(cam + 396) + 1;
        u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);
        wr32(SP + 16, rd32(e) - rd32(pos));
        wr32(SP + 20, rd32(e + 4) - rd32(pos + 4));
        wr32(SP + 24, rd32(e + 8) - rd32(pos + 8));
        s32 to;
        if (rds32(r + 1796) < dist) to = (s32)CALL2(RATAN2, rd32(SP + 16), rd32(SP + 24));
        else to = rds16(r + 3156) == 0 ? rds16(r + 474) : rds16(r + 474) - 2048;
        s32 d = (s32)((u32)(to - yaw) << 20) >> 20;
        if ((u32)(d + 91) < 183) yaw = to;
        else yaw += d > 0 ? 91 : -91;
        yaw = (s32)((u32)yaw << 20) >> 20;
        if (rds32(r + 18668) < 0 && jump != 0) {      /* en l'air : la caméra monte */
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

static void free_camera_follow_(void) { SP -= 88; free_camera_follow(A0, (s32)A1, A2); SP += 88; }

/* ================================================================== matrices du rider, flèche de direction */

#define ROT_MATRIX_Z        0x80020D4Cu   /* RotMatrixZ(angle, m) */
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_SET_LIGHT_MATRIX 0x8002E700u   /* GsSetLightMatrix(m) */
#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) */
#define GS_SET_REF_VIEW2    0x8002F830u   /* GsSetRefView2(GsRVIEW2 *) */
#define GS_GET_LW           0x8002FFA4u   /* GsGetLw(coord, m) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, m) */
#define GS_SORT_OBJECT4J    0x800329D8u   /* GsSortObject4J(objet, ot, décalage, scratch) */
#define TRACK_SEGS          0x800A3D78u   /* pointeur : segments de la piste (56 octets : +0 x, +8 z, +12 s16[3]
                                           * suivants) */
#define FREE_SCRATCH_IDX    0x80098190u   /* s32 : indice d'un mot du scratchpad passé au tri des objets */

/* 0x8006AA5C : matrices de rotation du rider (r + 396 : angles x, z, y) et de sa planche (r + 3172 : inclinaison
 * +3248 autour de l'axe tourné de +3252) ; garde la translation y de la planche */
static void free_rider_rot_matrices(u32 r) {
    u32 keep_ty = rd32(r + 3196);
    for (u32 k = 0; k < 32; k += 4) wr32(r + 3172 + k, rd32(GS_IDMATRIX + k));
    for (u32 k = 0; k < 32; k += 4) wr32(r + 396 + k, rd32(GS_IDMATRIX + k));
    u32 m = r + 396;
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 472), m);
    CALL2(ROT_MATRIX_Z, (u32)(s32)rds16(r + 476), m);
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), m);
    m = r + 3172;
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 474) - rds16(r + 3252)), m);
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3248), m);
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 3252) - rds16(r + 474)), m);
    wr32(r + 3196, keep_ty);
    wr32(r + 3168, 0);
    wr32(r + 392, 0);
}
static void free_rider_rot_matrices_(void) { SP -= 32; free_rider_rot_matrices(A0); SP += 32; }


/* 0x8006BF80 : dessine la flèche qui montre la direction du segment de piste visé par le rider r (le plus avancé
 * de ses segments +148 et +20..+24, puis deux pas en avant dans la piste), vue de la caméra r + 1752 ; elle grandit
 * avec *grow (0 à 4096 en 12 images) ; angle borné à ±91 autour de prev quand la caméra garde son mode. Renvoie
 * l'angle affiché (12 bits). obj : objet à trier (+4 : sa GsCOORDINATE2). */
static u32 free_draw_arrow(u32 ot, u32 grow, u32 frozen, u32 r, u32 obj, s32 prev, s32 mode, u32 shift) {
    u32 view = SP + 16, m = SP + 48, scale = SP + 80;
    u32 cam = rd32(r + 1752);
    s32 cam_mode = rds16(cam), cam_mode2 = rds16(cam + 2);
    /* GsRVIEW2 : point de vue (0, 0, 512) vers l'origine */
    wr32(view + 0, 0); wr32(view + 4, 0); wr32(view + 8, 512);
    for (u32 k = 12; k < 32; k += 4) wr32(view + k, 0);
    wr32(0, 0);                                    /* l'origine écrit à l'adresse 0 (registre encore nul) */
    CALL1(GS_SET_PROJECTION, 400);
    CALL1(GS_SET_REF_VIEW2, view);
    /* segment visé */
    s32 seg = rds16(r + 148);
    for (u32 k = 0; k < 3; k++) { s32 v = rds16(r + 20 + 2 * k); if (seg < v) seg = v; }
    for (int pass = 0; pass < 2; pass++) {
        u32 s = rd32(TRACK_SEGS) + 56 * (u32)seg;
        for (u32 k = 0; k < 3; k++) { s32 v = rds16(s + 12 + 2 * k); if (seg < v) seg = v; }
    }
    u32 s = rd32(TRACK_SEGS) + 56 * (u32)seg;
    s32 ang = (s32)CALL2(RATAN2, rd32(r + 132) - rd32(s), rd32(r + 140) - rd32(s + 8));
    ang -= rds16(cam + 46);
    if (cam_mode == 1 || cam_mode == 5) {
        if (rds16(r + 3156) != 0) ang += 2048;
        ang -= rds16(r + 474);
    }
    s32 a = (s32)((u32)(-ang) << 20) >> 20;
    if (cam_mode != cam_mode2) prev = a;
    s32 d = (s32)((u32)(a - prev) << 20) >> 20;
    if (d > 91) a = prev + 91;
    else if (d < -91) a = prev - 91;
    a = (s32)((u32)a << 20) >> 20;
    /* matrices de l'objet */
    u32 coord = rd32(obj + 4);
    for (u32 k = 0; k < 32; k += 4) wr32(coord + 4 + k, rd32(GS_IDMATRIX + k));
    CALL2(ROT_MATRIX_Z, (u32)a, coord + 4);
    CALL2(ROT_MATRIX_X, 648, coord + 4);
    wr32(coord, 0);
    CALL2(GS_GET_LW, coord, m);
    CALL1(GS_SET_LIGHT_MATRIX, m);
    s32 g = rds32(grow), sc;
    s32 full = 0;
    if (g > 0) {
        sc = (s32)((u32)g * 352);
        if (sc >= 4097) { sc = 4096; full = -1; }
    } else {
        wr32(grow, 0);
        sc = 0;
    }
    wr32(scale, (u32)sc); wr32(scale + 4, (u32)sc); wr32(scale + 8, (u32)sc);
    CALL2(SCALE_MATRIX, coord + 4, scale);
    wr32(coord + 24, 3);
    wr32(coord + 28, (u32)-80);
    wr32(coord, 0);
    CALL2(GS_GET_LS, coord, m);
    CALL1(GS_SET_LS_MATRIX, m);
    CALL4(GS_SORT_OBJECT4J, obj, ot, shift, 0x1F800000u + 4 * rd32(FREE_SCRATCH_IDX));
    if (frozen == 0) {
        if (mode != -1) wr32(grow, rd32(grow) - 1);          /* rétrécit */
        else if (full == -1) wr32(grow, 25);
        else if (rds32(grow) < 25) wr32(grow, rd32(grow) + 1);
    }
    CALL1(GS_SET_PROJECTION, rd16(cam + 10));
    return (u32)a;
}
static void free_draw_arrow_(void) {
    u32 obj = game_arg(4), prev = game_arg(5), mode = game_arg(6), shift = game_arg(7);
    SP -= 144;
    V0 = free_draw_arrow(A0, A1, A2, A3, obj, (s32)prev, (s32)mode, shift);
    SP += 144;
}


/* ================================================================== choc contre un bord court */

#define MEMSET              0x80044D20u
#define CMDQ_ADD            0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */
#define FREE_BUMP           0x80073474u   /* réaction à un choc (rider, d, bord, zone) (SBC2 : sbc2_racerBumpResponse) */
#define FREE_COURSE         0x800A3FECu   /* u32 : description de la course (+20 s16 piste, +22 s16 plage du CD) */
#define BUMP_SPIN           0x800A3FA0u   /* s32 : rotation imposée par le choc en cours (lue par FREE_BUMP) */
#define R_DIR               18718         /* s8 : > 0 : rider qui ne compte pas les passages (sinon joueur) */
#define R_HUMAN             18719         /* u8 : paramètre des sons (non nul : joueur humain) */

static s32 mips_div(s32 a, s32 b) { return b == -1 ? (s32)(0u - (u32)a) : a / b; }
static s32 mul32(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }
static s32 max32(s32 a, s32 b) { return b < a ? a : b; }

/* SQR du GTE sur le VECTOR (3 x s32) v du jeu, carrés rendus en place ; renvoie la racine de x² + z² */
static s32 gte_len_xz(u32 v) {
    gte_load(9, v); gte_load(10, v + 4); gte_load(11, v + 8);
    gte_command(0x4AA00428);                        /* SQR : carrés des composantes */
    wr32(v, gte_read_data(25)); wr32(v + 4, gte_read_data(26)); wr32(v + 8, gte_read_data(27));
    return (s32)CALL1(SQUARE_ROOT0, rd32(v) + rd32(v + 8));
}

/* 0x800725C0 : choc du rider r (position pos, vecteurs s32) contre un bord court du décor de s à e (genre kind 57
 * à 60 : rayons d'approche et de choc, hauteur), vu de dessus. Si le rider est assez près du bord (et pas trop
 * près de s), il est repoussé (FREE_BUMP, sauf genre 60) ; renvoie -1 (choc de côté), -2 (de face) ou
 * 0. Un frôlement fait un bruit (31) */
static s32 free_short_edge_hit(u32 r, u32 s, u32 e, u32 pos, s32 kind) {
    SP -= 176;
    u32 edge = SP + 48, push = SP + 56, v = SP + 64;
    s32 result = 0, side = -1, sound = -1, near, hit;
    s8 dir = rds8(r + R_DIR);
    s32 y = rds32(pos + 4);
    s16 track = rds16(rd32(FREE_COURSE) + 20);
    /* bord (s16 x, 0, z) et sa normale vue de dessus (s32 z, 0, -x) */
    s16 ex = (s16)(rd32(e) - rd32(s)), ez = (s16)(rd32(e + 8) - rd32(s + 8));
    wr16(edge, (u16)ex); wr16(edge + 2, 0); wr16(edge + 4, (u16)ez); wr16(edge + 6, 0);
    wr32(push, rd32(edge)); wr32(push + 4, rd32(edge + 4));
    switch (kind) {
    case 57:
        if (track == 9) { near = 512; hit = 512; kind = 1; } else { near = 768; hit = 256; }
        y -= 3328;
        break;
    case 58: near = 256; hit = 256; y -= 3328; if (track == 9) kind = 1; break;
    case 59: near = 1536; hit = 768; y -= 10240; if (track == 9) kind = 1; break;
    case 60: near = 128; hit = 128; y -= 3328; break;
    default: SP += 176; return 0;
    }
    if (max32(rds32(s + 4), rds32(e + 4)) < y) { SP += 176; return 0; }   /* rider au-dessus du bord */
    /* distance à la droite du bord */
    s32 nx = ez, nz = -ex;
    s32 dist = (s32)((u32)mul32(nx, (s32)(rd32(pos) - rd32(s))) + (u32)mul32(nz, (s32)(rd32(pos + 8) - rd32(s + 8))));
    if (dist < 0) { side = 1; dist = -dist; }
    wr32(v, (u32)nx); wr32(v + 4, 0); wr32(v + 8, (u32)nz);
    s32 len = gte_len_xz(v);
    if (len == 0) { SP += 176; return 0; }
    dist = mips_div(dist, len);
    if (near < dist) { SP += 176; return 0; }
    /* au-delà d'un bout : distance à e */
    s32 ds = (s32)((u32)mul32(ex, (s32)(rd32(pos) - rd32(s))) + (u32)mul32(ez, (s32)(rd32(pos + 8) - rd32(s + 8))));
    s32 de = (s32)((u32)mul32(ex, (s32)(rd32(pos) - rd32(e))) + (u32)mul32(ez, (s32)(rd32(pos + 8) - rd32(e + 8))));
    s32 dline = dist;
    if ((ds > 0 && de > 0) || (ds < 0 && de < 0)) {
        s32 dx = (s32)(rd32(pos) - rd32(e)), dz = (s32)(rd32(pos + 8) - rd32(e + 8));
        s32 d = (s32)((u32)mul32(dx, dx) + (u32)mul32(dz, dz));
        dist = d < 0 ? (s32)(0u - (u32)d) : d;
        wr32(v, (u32)dx); wr32(v + 8, (u32)dz);
        len = gte_len_xz(v);
        if (len != 0) dist = mips_div(dist, len);
        if (near < dist) { SP += 176; return 0; }
    }
    /* distance à s */
    s32 dx = (s32)(rd32(pos) - rd32(s)), dz = (s32)(rd32(pos + 8) - rd32(s + 8));
    s32 d = (s32)((u32)mul32(dx, dx) + (u32)mul32(dz, dz));
    s32 dist_s = d < 0 ? (s32)(0u - (u32)d) : d;
    wr32(v, (u32)dx); wr32(v + 8, (u32)dz);
    len = gte_len_xz(v);
    if (len != 0) dist_s = mips_div(dist_s, len);
    if (hit < dist_s && dist <= hit) {
        s32 spin;
        if (dline < hit / 4) {                        /* de face : repoussé selon la normale */
            result = -2;
            spin = 0;
            wr16(push, (u16)ez); wr16(push + 2, 0); wr16(push + 4, (u16)(0u - (u32)(u16)ex));
        } else {                                      /* de côté : le long du bord, un peu vers l'extérieur */
            result = -1;
            s32 px = (s32)((u32)ex + (u32)mul32((s16)(ez / 3), side));
            s32 pz = (s32)((u32)(u16)ez + (u32)mul32(-ex / 3, side));
            if (side < 0) { px = (s32)(0u - (u32)px); pz = (s32)(0u - (u32)pz); }
            wr16(push, (u16)px); wr16(push + 2, 0); wr16(push + 4, (u16)pz);
            s32 a = (s32)CALL2(RATAN2, (u32)(hit - dline), (u32)hit);
            if (a < 0) a = -a;
            s32 k = a <= 1024 ? 3 * a : 3 * (2048 - a);
            spin = k * 30 / 1024 + 15;
        }
        if (kind != 60) {
            wr32(BUMP_SPIN, (u32)spin);
            CALL4(FREE_BUMP, r, edge, push, (u32)kind);
            wr32(BUMP_SPIN, 0);
        }
    } else if (near < dist_s && track != 8) {
        sound = 31;
    }
    if (sound >= 0 && dir == 0) CALL2(CMDQ_ADD, (u32)sound, rd8(r + R_HUMAN));
    SP += 176;
    return result;
}
static void free_short_edge_hit_(void)  { V0 = (u32)free_short_edge_hit(A0, A1, A2, A3, (s32)game_arg(4)); }

/* ================================================================== police */

#define FONTS               0x800A3DC8u   /* polices : 52 octets (SPRT 20, DR_MODE 12, +32 s16 pas, +34 s16 hauteur) */
#define FONT_SIZE           52u

/* 0x80094670 : couleur (r, v, b) de la police font */
static void free_font_color(u32 font, u32 r, u32 g, u32 b) {
    u32 fp = FONTS + font * FONT_SIZE;
    wr8(fp + 4, (u8)r); wr8(fp + 5, (u8)g); wr8(fp + 6, (u8)b);
}
static void free_font_color_(void) { free_font_color(A0, A1, A2, A3); }

/* ================================================================== triangles texturés plats (FT3) d'un objet proche */

#define GS_DIV              0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut de l'objet) */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
#define CLIP_TRIANGLE_FT    0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) : découpe par le plan
                                           * proche ; rend le nombre de sommets */
#define TMD_DIV_FT3         0x800246D0u   /* draw_mesh_ft3 : triangles FT3 éclairés subdivisés (mêmes arguments) */
#define SUBDIV_FT3_TOP      0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM ;
                                           * appelée avec l'adresse de retour du code d'origine) */
#define SET_POLY_FT3        0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_FT4        0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define POINTS_CLOSE        0x80090550u   /* free_points_close : -1 si les trois points tiennent dans 1024 x 512 */
#define NEAR_Z              0x800A3D7Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée */
#define VIEW_CLIP           0x800A3DB0u   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */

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
 * sommets), couleur de base gris moyen ; frame : cadre de 232 octets de free_sort_ft3 ; rend la suite des paquets */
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
            out = CALLR2(0x800935F8u, SUBDIV_FT3_TOP, out, scr);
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

/* 0x80092E84 : tri des triangles texturés plats éclairés d'un TMD (code 0x24) pour un objet proche de la caméra :
 * comme la routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la
 * couleur de base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur
 * place. Rend la suite des paquets. */
static u32 free_sort_ft3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 232;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 24) {
        out = sort_ft3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 232;
    return out;
}
static void free_sort_ft3_(void) {
    V0 = free_sort_ft3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

/* une face FT3 sans éclairage du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16 r, g, +20..+24
 * sommets) ; frame : cadre de 264 octets de free_sort_ft3_nl ; rend la suite des paquets */
static u32 sort_ft3_nl_one(u32 prim, u32 vert, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 112, sxy = frame + 120, sz = frame + 156, clip = frame + 32;
    wr8(rgbc, rd8(prim + 16));
    wr8(rgbc + 1, rd8(prim + 17));
    wr8(rgbc + 3, 0x24);
    wr8(rgbc + 2, rd8(prim + 17));                              /* (le bleu reprend le vert, comme à l'origine) */
    u32 v0 = vert + rd16(prim + 20) * 8u, v1 = vert + rd16(prim + 22) * 8u, v2 = vert + rd16(prim + 24) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    for (int i = 0; i < 3; i++) wr32(sz + 4 * i, gte_read_data(17 + i));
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
        otz >>= shift & 31;
        u32 e = rd32(ot + 4) + (u32)otz * 4;
        if (rd32(GS_DIV)) {                                     /* subdivision : les xy sont gardés dans le cadre */
            for (int i = 0; i < 3; i++) copy_bytes(sxy + 8 * i, scr + 4 * i, 4);
            subdiv_face(scr, prim, rgbc, e);
            for (int i = 0; i < 3; i++) {
                u32 d = scr + 24 + 24 * i, v = i == 0 ? v0 : i == 1 ? v1 : v2;
                copy_bytes(d, v, 8);
                wr32(d + 8, rd32(prim + 4 + 4 * i));        /* UV et CLUT / page */
                copy_bytes(d + 12, rgbc, 4);
                copy_bytes(d + 16, sxy + 8 * i, 4);
                wr32(d + 20, rd32(sz + 4 * i));
            }
            return CALLR2(0x80090AB8u, SUBDIV_FT3_TOP, out, scr);
        }
        CALL1(SET_POLY_FT3, out);
        copy_bytes(out + 4, rgbc, 4);
        wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 8 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 20, rd16(prim + 8));
        wr8(out + 7, 0x24);
        wr16(out + 28, rd16(prim + 12));
        ot_link(e, out);
        return out + 32;
    }
    /* découpe par le plan proche */
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12); wr32(SP + 24, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_FT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            subdiv_face(scr, prim, rgbc, e);
            subdiv_vertex_rgb(scr + 24, rd32(clip + 4 * i), rgbc);
            subdiv_vertex_rgb(scr + 48, rd32(clip + 4 * i + 4), rgbc);
            subdiv_vertex_rgb(scr + 72, rd32(clip), rgbc);
            out = CALLR2(0x80090FA8u, SUBDIV_FT3_TOP, out, scr);
        }
        return out;
    }
    /* éventail : deux triangles par quadrilatère. Le code d'origine chaîne dans la table d'ordre l'adresse qui
     * suit chaque paquet (et non le paquet lui-même) : reproduit tel quel. */
    for (s32 i = 1; i < nv - 1;) {
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            u32 d = rd32(clip + 4 * i + 8);
            CALL1(SET_POLY_FT4, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            wr32(out + 8, rd32(a + 24));  wr16(out + 12, rd16(a + 32));
            wr32(out + 16, rd32(b + 24)); wr16(out + 20, rd16(b + 32));
            wr32(out + 24, rd32(c + 24)); wr16(out + 28, rd16(c + 32));
            wr32(out + 32, rd32(d + 24)); wr16(out + 36, rd16(d + 32));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x2C);
            out += 40; i += 2;
        } else {
            CALL1(SET_POLY_FT3, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            wr32(out + 8, rd32(a + 24));  wr16(out + 12, rd16(a + 32));
            wr32(out + 16, rd32(b + 24)); wr16(out + 20, rd16(b + 32));
            wr32(out + 24, rd32(c + 24)); wr16(out + 28, rd16(c + 32));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x24);
            out += 32; i++;
        }
        ot_link(e, out);
    }
    return out;
}

/* 0x800906FC : tri des triangles texturés plats sans éclairage d'un TMD (code 0x25) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; rend la suite des paquets */
static u32 free_sort_ft3_nl(u32 prim, u32 vert, u32 out, u32 n, u32 shift, u32 ot, u32 scr) {
    SP -= 264;
    u32 frame = SP;
    for (; n != 0; n--, prim += 28) out = sort_ft3_nl_one(prim, vert, out, shift, ot, scr, frame);
    SP += 264;
    return out;
}
static void free_sort_ft3_nl_(void) {
    V0 = free_sort_ft3_nl(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}

/* ================================================================== image de la descente */

#define VSYNC               0x8003BE30u   /* VSync(n) : attend n VBlank depuis le précédent */
#define RESET_GRAPH         0x800293F8u   /* ResetGraph(mode) */
#define DRAW_OTAG           0x80029EB8u   /* DrawOTag(ot) */
#define GS_SORT_CLEAR       0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_SET_OFFSET       0x8002E3FCu   /* GsSetOffset(x, y) */
#define GS_SET_CLIP         0x8002E4F4u   /* GsSetClip(rect) */
#define GS_SWAP_DISP_BUFF   0x8002E574u   /* GsSwapDispBuff() */
#define SNDQ_UPDATE         0x800167D4u   /* sndq_update (main_a.c) : file des sons de la voix 17 */
#define CMDQ_PROCESS        0x80016B78u   /* cmdq_process (main_a.c) : lance les sons de la file CMDQ */
#define FREE_RIDER_FX       0x8005F1ACu   /* free_rider_fx (ot, rider du joueur, vue, nombre de vues) */
#define FREE_DRAW_PLAYER_VIEW 0x8005D9C8u /* free_draw_player_view (ot, 0, vue, nombre ; 1 argument sur la pile) :
                                           * -1 si rien n'a été dessiné (fond à effacer) */
#define FREE_TEXTURE_SCROLL 0x80081268u   /* free_texture_scroll : défilement des textures animées */
#define FREE_END_FRAME      0x8005D800u   /* free_end_frame (plus bas)  */
#define FREE_FILL_VIEW      0x8005DDF4u   /* TILE de couleur (r ; v, b sur la pile) qui couvre le rectangle de la vue,
                                           * au fond de la table d'ordre (ot, -, rect, r) */
#define FREE_SETTING        0x8009E23Cu   /* s32 : réglage (nombre de VBlank par image) */
#define FREE_VIEW           0x800A2C9Cu   /* s16[2] décalage de la vue, puis RECT (8 octets) de sa découpe */
#define FREE_TRACK_COPY16   0x800A2CC4u   /* s16 : piste (copie) : choisit la couleur du fond */
#define FREE_CLEAR_RGB      0x80098594u   /* 8 octets par piste : r, v, b du fond quand rien n'est dessiné */

/* 0x8005D800 : une image de la descente (comme sbc2_frame, sbc2_g.c) : interface, vue du joueur, défilement des
 * textures (dernière vue) ; si nviews vaut 3 et que le s16 +150 du joueur est nul, FREE_SETTING passe à 2 (une
 * image toutes les 2 VBlank) ; attente de la VBlank (FREE_SETTING), échange des tampons, puis pour la vue : décalage, découpe, fond, envoi de la table
 * d'ordre ; enfin les sons */
static void free_end_frame(u32 view, u32 nviews, u32 arg) {
    SP -= 56;
    u32 drawn = SP + 24;                               /* résultat de chaque vue (une seule ici) */
    CALL4(FREE_RIDER_FX, rd32(FREE_CUR_OT), rd32(FREE_RIDERS), view, nviews);
    wr32(SP + 16, arg);
    wr32(drawn, CALL4(FREE_DRAW_PLAYER_VIEW, rd32(FREE_CUR_OT), 0, view, nviews));
    if (view == nviews) CALL0(FREE_TEXTURE_SCROLL);
    if (nviews == 3 && rds16(rd32(FREE_RIDERS) + 150) == 0) wr32(FREE_SETTING, 2);
    CALL1(VSYNC, rd32(FREE_SETTING));
    CALL1(RESET_GRAPH, 1);
    CALL0(GS_SWAP_DISP_BUFF);
    for (u32 i = 0; i < 1; i++) {
        u32 ot = FREE_CUR_OT + 4 * i;
        CALL2(GS_SET_OFFSET, (u32)(s32)rds16(FREE_VIEW + 4 * i), (u32)(s32)rds16(FREE_VIEW + 2 + 4 * i));
        u32 rect = FREE_VIEW + 4 + 8 * i;
        CALL1(GS_SET_CLIP, rect);
        if (rd32(drawn + 4 * i) == 0xFFFFFFFFu) {
            u32 rgb = FREE_CLEAR_RGB + 8 * (u32)rds16(FREE_TRACK_COPY16);
            CALL4(GS_SORT_CLEAR, rd8(rgb), rd8(rgb + 1), rd8(rgb + 2), rd32(FREE_CUR_OT));
        } else {
            wr32(SP + 16, 0); wr32(SP + 20, 0);
            CALL4(FREE_FILL_VIEW, rd32(ot), i, rect, 0);
        }
        CALL1(DRAW_OTAG, rd32(rd32(ot) + 4) + 8188);     /* dernière entrée de la table (2048 entrées) */
    }
    CALL0(SNDQ_UPDATE);
    CALL0(CMDQ_PROCESS);
    SP += 56;
}
static void free_end_frame_(void) { free_end_frame(A0, A1, A2); }

/* ================================================================== fin de la descente */

#define SQRT_GTE            0x8001FCACu   /* SquareRoot0(x) : racine carrée entière (par le GTE) */
#define FREE_BEGIN_FRAME    0x8005BCCCu   /* free_begin_frame : début d'une image */
#define FREE_PADS_READ      0x800765F4u   /* free_pads_read : boutons des deux manettes (2e : bits 16-31) */
#define FREE_PADS_HOOK      0x800766A8u   /* free_pads_hook(boutons) : rend les boutons */
#define FREE_PADS_CLEAR     0x800765D4u   /* free_pads_clear */
#define FREE_PARTICLES_RESET 0x8007B628u  /* free_particles_reset(groupe) : remet à zéro un groupe de particules */
#define FREE_RIDER_UPDATE   0x80074410u   /* free_rider_update(r, animation, mode, en l'air) */
#define FREE_PLAY_VOICE     0x8006ADFCu   /* free_play_voice(n) : joue l'échantillon n sur la voix 17 */
#define FREE_CLUT_RESTORE2  0x80081454u   /* free_clut_restore2(mode) : remet les palettes des riders */
#define FREE_SET_ROTATION   0x80094AFCu   /* free_set_rotation(angles) : rotation courante tirée des angles */
#define FREE_RIDER_NUDGE    0x800628ECu   /* free_rider_nudge(r, direction) */
#define FREE_SLIDE_SOUND    0x8005ED94u   /* free_rider_slide_sound(r, vitesse) : bruit de glisse */
#define FREE_KEYMAP         0x8009E1F4u   /* u16[] : masque de boutons de chaque commande du rider */
#define FREE_FLAG_3DA8      0x800A3DA8u   /* s16 : passé à free_clut_restore2 */
#define FREE_TOGGLE_3FCC    0x800A3FCCu   /* u32 : basculé (~) par la commande +22 de la 2e manette */
#define R_PADS              40            /* u32 : boutons de l'image */
#define R_SPEED_X_          18664         /* s32 : vitesse x (+18672 : z) */
#define R_ANIM_BASE         3156          /* s16 : sens inversé (animation de base + 36 à la fin) */
#define R_FLAG_C58          3160          /* u32 : choisit l'animation de fin (99/100 au lieu de 97/98) */

/* boutons de l'image (prev : ceux de l'image précédente) ; la commande +22 de la 2e manette bascule FREE_TOGGLE_3FCC ;
 * renvoie les boutons qui viennent d'être enfoncés */
static u32 end_pads(u32 r, u32 *pads, u32 *pads2) {
    u32 prev = *pads;
    CALL0(FREE_BEGIN_FRAME);
    *pads = CALL0(FREE_PADS_READ);
    u32 h = CALL1(FREE_PADS_HOOK, *pads);
    if (pads2) *pads2 = h;
    u32 pressed = (*pads ^ prev) & *pads;
    wr32(r + R_PADS, *pads);
    return pressed;
}
static void end_toggle(u32 pressed) {
    if (pressed & ((u32)rd16(FREE_KEYMAP + 22) << 16)) wr32(FREE_TOGGLE_3FCC, ~rd32(FREE_TOGGLE_3FCC));
}
/* animation de fin du rider : a (b si +3160 est nul ou si la course n'est pas du genre 3) */
static u32 end_anim(u32 r, u32 a, u32 b) {
    u32 n = rd32(r + R_FLAG_C58) != 0 ? a : b;
    if (rds32(rd32(FREE_COURSE) + 24) != 3) n = b;
    return n;
}
/* vitesse du rider pour le bruit de glisse : racine de la somme des carrés de (v / 16 / 25) >> 6 */
static s32 end_speed(u32 r) {
    s32 qx = (rds32(r + R_SPEED_X_) >> 4) / 25 >> 6, qz = (rds32(r + R_SPEED_X_ + 8) >> 4) / 25 >> 6;
    return (s32)CALL1(SQRT_GTE, (u32)qx * (u32)qx + (u32)qz * (u32)qz);
}

/* 0x80073F48 : fin de la descente (r : joueur, r2 : second rider ou 0 ; mode : nombre de vues, 4 : arrivée) : à
 * l'arrivée, 60 images de glisse (abrégées par la commande +30), le cri (son 16, voix 1), 30 images d'animation
 * d'arrivée, 8 images, son 25 et voix 2 ; puis dans tous les cas palettes, rotation, petit écart des riders et 30
 * images d'animation de fin (bruit de glisse selon la vitesse) ; manettes remises à zéro */
static void free_run_end(u32 r, u32 r2, u32 mode) {
    SP -= 56;
    u32 pads = 0, pads2 = 0;
    CALL1(FREE_PARTICLES_RESET, rd32(r + R_MODEL));
    if (r2) CALL1(FREE_PARTICLES_RESET, rd32(r2 + R_MODEL));
    if (mode == 4) {
        u32 skip = rd16(FREE_KEYMAP + 30);
        for (int i = 0; i < 60; i++) {
            u32 prev2 = pads2;
            u32 pressed = end_pads(r, &pads, &pads2);
            if (pressed & skip) break;
            if ((pads2 ^ prev2) & pads2 & skip) break;
            end_toggle(pressed);
            CALL4(FREE_RIDER_UPDATE, r, 96, 1, 0);
            if (r2) CALL4(FREE_RIDER_UPDATE, r2, 96, 1, 0);
            CALL3(FREE_END_FRAME, mode, mode, 0);
        }
        CALL2(CMDQ_ADD, 16, 128);
        CALL1(FREE_PLAY_VOICE, 1);
        wr32(r + 1992, 0);
        for (int i = 0; i < 30; i++) {
            end_toggle(end_pads(r, &pads, 0));
            CALL4(FREE_RIDER_UPDATE, r, end_anim(r, 99, 97), 1, 0);
            if (r2) CALL4(FREE_RIDER_UPDATE, r2, end_anim(r2, 99, 97), 1, 0);
            CALL3(FREE_END_FRAME, mode, mode, 0);
        }
        for (int i = 0; i < 8; i++) {
            CALL0(FREE_BEGIN_FRAME);
            CALL3(FREE_END_FRAME, mode, mode, 0);
        }
        CALL2(CMDQ_ADD, 25, 128);
        CALL1(FREE_PLAY_VOICE, 2);
    }
    CALL1(FREE_CLUT_RESTORE2, (u32)(s32)rds16(FREE_FLAG_3DA8));
    CALL1(FREE_SET_ROTATION, r + 472);
    CALL2(FREE_RIDER_NUDGE, r, 0);
    if (r2) CALL2(FREE_RIDER_NUDGE, r2, 0);
    for (int i = 0; i < 30; i++) {
        end_toggle(end_pads(r, &pads, 0));
        if (i < 20) {
            CALL4(FREE_RIDER_UPDATE, r, end_anim(r, 100, 98), 1, (u32)-1);
            if (r2) CALL4(FREE_RIDER_UPDATE, r2, end_anim(r2, 100, 98), 1, (u32)-1);
        } else {
            CALL4(FREE_RIDER_UPDATE, r, (u32)(rds16(r + R_ANIM_BASE) + 36), 1, (u32)-1);
            if (r2) CALL4(FREE_RIDER_UPDATE, r2, (u32)(rds16(r2 + R_ANIM_BASE) + 36), 1, (u32)-1);
        }
        CALL2(FREE_SLIDE_SOUND, r, (u32)(end_speed(r) >> 12));
        CALL3(FREE_END_FRAME, mode, mode, 0);
    }
    CALL0(FREE_PADS_CLEAR);
    SP += 56;
}
static void free_run_end_(void) { free_run_end(A0, A1, A2); }

const GameFn game_free_f[] = {
    { 0x8007B6B0,   8, 0x914DF690, free_release_ptr,       "free_release_ptr",       0,      33 },
    { 0x8007A5F0,  10, 0x27CCE786, free_release_dome,      "free_release_dome",      0,      45 },
    { 0x8007AB3C,  10, 0xD3C337B4, free_release_rpoints,   "free_release_rpoints",   0,      49 },
    { 0x80076C60,  14, 0x20DE4375, free_release_hud_bufs,  "free_release_hud_bufs",  0,      91 },
    { 0x8006051C,  27, 0xDE8553DE, free_next_camera_,      "free_next_camera",       0,      22 },
    { 0x800946F4,  92, 0x9A350F77, free_rotate_vector_l_,  "free_rotate_vector_l",   0,      330 },
    { 0x80060A5C, 395, 0x1D319EEE, free_camera_first_,     "free_camera_first",      OUT_V0, 1300 },
    { 0x80062888,  25, 0x8F24E867, free_jump_start_,       "free_jump_start",        0,      21 },
    { 0x8006AEBC, 232, 0x811C8E0F, free_jump_score_,       "free_jump_score",        OUT_V0, 420 },
    { 0x8005BC04,  50, 0x321DC3BF, free_free_race,         "free_free_race",         0,      439 },
    { 0x8005F88C,  53, 0xBB9812EA, free_draw_shadows_,     "free_draw_shadows",      0,      666 },
    { 0x80061088, 227, 0xF9E7E5B4, free_camera_follow_,    "free_camera_follow",     0,      451 },
    { 0x8006AA5C,  75, 0x4197FCC4, free_rider_rot_matrices_, "free_rider_rot_matrices", 0,    614 },
    { 0x8006BF80, 249, 0xA6DD8641, free_draw_arrow_,       "free_draw_arrow",        OUT_V0, 2745 },
    { 0x800725C0, 459, 0x54AA50A9, free_short_edge_hit_,   "free_short_edge_hit",    OUT_V0, 465 },
    { 0x80094670,  12, 0xDBA4913A, free_font_color_,       "free_font_color",        0,      12 },
    { 0x80092E84, 646, 0xD7482C15, free_sort_ft3_,         "free_sort_ft3",          OUT_V0, 1110 },
    { 0x800906FC, 713, 0xE853ABB9, free_sort_ft3_nl_,      "free_sort_ft3_nl",       OUT_V0, 2600 },
    { 0x8005D800, 114, 0x36E1D40F, free_end_frame_,        "free_end_frame",         0,      300 },
    { 0x80073F48, 306, 0x283C342C, free_run_end_,          "free_run_end",           0,      5000 },
    { 0 } };
