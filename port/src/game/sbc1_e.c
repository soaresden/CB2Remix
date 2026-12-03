/* Overlay de la course (SBC1.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après la première
 * campagne : libération des tampons de la course, voile de fondu, table des adversaires, son coupé / repris (pause),
 * caméra, départ du saut, voix des riders, curseur de l'équilibre.
 *
 * Rider r (bloc de 18716 octets, voir sbc1_a.c et sbc1_g2.c) : +474 s16 cap, +1752 caméra, +3120 réglages de la
 * planche (+0 s32 force du saut), +3148 s16 sens inversé, +18640.. poussée x, y, z, +18700 traînée de particules. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define SOUND_MUTE_ON       0x80015FF4u   /* coupe les sons (SOUND_MUTE = 1) ; -1 s'ils l'étaient déjà */
#define SOUND_MUTE_OFF      0x80016024u   /* rend les sons (SOUND_MUTE = 0) ; -1 s'ils ne l'étaient pas */
#define CDDA_PAUSE          0x800173F0u   /* met en pause la musique du CD (CdlPause), garde sa position */
#define CDDA_RESUME         0x800174F8u   /* reprend la musique du CD là où elle était (CdlPlay) */
#define SPU_SET_KEY         0x8003F4E4u   /* SpuSetKey(marche, voix) */
#define STRCAT              0x80044CB0u   /* strcat(dst, src) */
#define STRCPY              0x80044CE0u   /* strcpy(dst, src) */
#define CDDA_PLAY           0x800171B4u   /* joue une plage du CD (plage, mode) */
#define CMDQ_ADD_BANK1      0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */
/* ---- fonctions de l'overlay ---- */
#define SBC1_ADD_PRIM       0x80089714u   /* chaîne une primitive (DR_MODE…) dans une entrée de table d'ordre */
#define SBC1_FREE_PTR       0x8007A660u   /* rend un bloc au tas (simple relais de HEAP_FREE) */
#define SBC1_FREE_FX_BUF    0x800795A0u   /* rend le tampon des effets (0x80090068) */
#define SBC1_TRICK_NAME     0x8006B944u   /* écrit le nom d'une figure du saut (saut, texte, n° 0 ou 1) ; renvoie sa longueur */
#define SBC1_UPDATE_OPPONENTS 0x8005F90Cu /* adversaires mis à jour (-1 : tous, 0 : les proches) */
#define SBC1_RANK_RIDERS    0x80081464u   /* classement des riders (mode, liste, table) */
#define SBC1_OPP_SORT       0x800815ECu   /* tri des adversaires (table, liste) */
#define SBC1_OPP_SHOW       0x80081758u   /* tableau des adversaires (n, table, liste, course) */
#define SBC1_DRAW_MARKER    0x8007617Cu   /* sprite du curseur (ot, x, y) dans la première entrée de la table */
/* ---- variables de l'exe ---- */
#define GAME_MODE           0x80057420u   /* s32 : mode de jeu choisi */
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
/* ---- variables de l'overlay ---- */
#define JUMP_FORCE          0x8008ABC0u   /* s32 : force du saut (multipliée par celle de la planche) */
#define JUMP_FORCE_SMALL    0x8008ABC4u   /* s32 : force du petit saut */
#define SBC1_RIDER_EXTRA    0x8008EA60u   /* u32[] : bloc de 440 octets par rider */
#define SBC1_OT_TAGS        0x8008FD18u   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define SBC1_PLACED         0x8008FD38u   /* u32 : tableau des objets affichés (réservé au tas) */
#define SBC1_FADE_TILE      0x8008FD4Cu   /* TILE (16 octets) semi-transparent plein écran : +4..+6 couleur */
#define SBC1_FADE_MODE      0x8008FD6Cu   /* DR_MODE (12 octets) qui règle la transparence du voile */
#define S_NO_TRICK          0x8008AB38u   /* texte par défaut du saut (7 octets avec le zéro) */
#define S_TRICK_SEP         0x8008AB40u   /* séparateur entre deux noms de figures */
#define S_EMPTY             0x8008AB44u   /* texte vide */
#define SBC1_OPP_NEAR       0x8008EA10u   /* u32[8] : indices des adversaires (classement) */
#define SBC1_OPP_COUNT      0x8008EA30u   /* u32 par course (+32 de SBC1_OPP_NEAR) */
#define SBC1_COURSE         0x80091034u   /* u32 : description de la course (+0 s16 numéro de la course) */
#define SEG_BUF             0x80090DECu   /* tampon réservé : 16 octets par segment de piste */
#define SBC1_RIDERS         0x80090DF0u   /* u32[] : riders (le 1er : joueur) */
#define SEG_BUF2            0x80090FF0u   /* tampon réservé : 80 octets par … */
#define SBC1_OPPONENTS      0x80090FECu   /* u32 : table des adversaires (+0, +4 s32, puis 8 x 168 octets) */
/* ---- champs du rider ---- */
#define R_HEADING           474           /* s16 : cap */
#define R_CAMERA            1752          /* u32 : caméra du rider */
#define R_BOARD             3120          /* u32 : réglages de la planche */
#define R_REVERSED          3148          /* s16 : sens inversé */
#define R_PUSH_Y            18644         /* s32 : poussée verticale de l'image */
#define R_TRAIL             18700         /* u32 : traînée de particules */
#define R_POS_X             44            /* s32 : position x (+52 : z) */
#define R_POS_Z             52
#define R_STATS             1756          /* caractéristiques de conduite (+32 s32 vitesse maximale) */
#define R_FALL              1844          /* chute / saut (+4 en chute, +24/+28 rotations, +36) */
#define R_SPINNING          1864          /* u32 : rotation de côté en cours (R_FALL + 20) */
#define R_TRICKS            2190          /* s16 : figures connues du rider (13, une toutes les 72 octets) */
#define R_SPLITS            2120          /* u32 : table des sauts notés du rider (+20 note) */
#define R_COMBOS            3130          /* s16[2][2] : figures enchaînées */
#define R_SPEED_X           18656         /* s32 : vitesse x (+18664 : z) */
#define R_SPEED_Z           18664
#define R_BOARD_PITCH       3240          /* s16 : angle de la planche (tangage) */
#define R_BOARD_YAW         3244          /* s16 : angle de la planche (cap) */
/* ---- fonctions de l'exe (suite) ---- */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define VECTOR_NORMAL       0x8001FAACu   /* VectorNormal(VECTOR *v, VECTOR *out) : vecteur unité (4096) */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define CORDIC_ATAN         0x8001F818u   /* arc tangente de y / 4096 (CORDIC) */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) */
#define GS_IDMATRIX         0x80059160u   /* MATRIX : matrice unité */
/* ---- fonctions de l'overlay (suite) ---- */
#define SBC1_RUN_MISSED     0x8006A1ECu   /* saut raté : remet le saut à zéro */
#define SBC1_RUN_SCORE      0x8006A27Cu   /* note totale d'un saut */
#define SBC1_LENGTH_2D      0x80087ECCu   /* longueur de (x, y) pris sur 16 bits signés */
#define SBC1_ROTATE_VECTOR_L 0x80088C3Cu  /* tourne un VECTOR (entrée, sortie) par la rotation courante (ROT_CUR) */
/* ---- tables de points (overlay) ---- */
#define TRICK_POINTS        0x8008C90Cu   /* s32[14] : points de chaque figure du rider (14e : inconnue) */
#define SPEED_POINTS        0x8008C940u   /* u16[16] : note de vitesse (selon le pourcentage de la vitesse maximale) */
#define DRIFT_POINTS        0x8008C960u   /* u16[9] : note de l'écart entre cap et mouvement (par 128 d'angle) */

/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }

/* ================================================================== libération des tampons */

/* 0x8005B1F4 : rend au tas les blocs 2 à 15 d'une liste (pointeurs dès +8) qui sont sous la limite +4 ; seulement
 * dans les modes de jeu 0 et 1 */
static void sbc1_free_blocks(u32 list) {
    SP -= 32;
    s32 mode = rds32(GAME_MODE);
    if (mode < 2 && mode >= 0) {
        for (int i = 2; i < 16; i++) {
            u32 p = rd32(list + 8 + 4 * (u32)(i - 2));
            if (p != 0 && p < rd32(list + 4)) CALL1(HEAP_FREE, p);
        }
    }
    SP += 32;
}
static void sbc1_free_blocks_(void) { sbc1_free_blocks(A0); }

/* 0x8005B9F8 : fin de la course : rend au tas la traînée, le bloc annexe et le rider du joueur, les deux tableaux
 * des tables d'ordre, le tableau des objets affichés et le tampon des effets */
static void sbc1_free_race(void) {
    SP -= 32;
    CALL1(SBC1_FREE_PTR, rd32(rd32(SBC1_RIDERS) + R_TRAIL));
    CALL1(HEAP_FREE, rd32(SBC1_RIDER_EXTRA));
    CALL1(HEAP_FREE, rd32(SBC1_RIDERS));
    CALL1(HEAP_FREE, rd32(SBC1_OT_TAGS));
    CALL1(HEAP_FREE, rd32(SBC1_OT_TAGS + 4));
    CALL1(HEAP_FREE, rd32(SBC1_PLACED));
    CALL0(SBC1_FREE_FX_BUF);
    SP += 32;
}

/* 0x80063490 : rend au tas les deux tampons de la piste */
static void sbc1_free_track_bufs(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(SEG_BUF));
    CALL1(HEAP_FREE, rd32(SEG_BUF2));
    SP += 24;
}

/* ================================================================== voile de fondu */

/* 0x8005BC14 : couvre l'écran d'un voile gris de niveau level (0 : rien) : copie du TILE dans le tampon de
 * primitives, chaîné en tête de la première entrée de la table d'ordre ot (GsOT), puis son DR_MODE */
static void sbc1_draw_fade(u32 ot, u32 level) {
    SP -= 24;
    if ((u8)level != 0) {
        u32 p = rd32(GS_PACKET_P);
        wr8(SBC1_FADE_TILE + 4, (u8)level); wr8(SBC1_FADE_TILE + 5, (u8)level); wr8(SBC1_FADE_TILE + 6, (u8)level);
        for (u32 k = 0; k < 16; k += 4) wr32(p + k, rd32(SBC1_FADE_TILE + k));
        p = rd32(GS_PACKET_P);
        u32 tag = rd32(ot + 4) + 12;                   /* première entrée de la table */
        wr32(p, (rd32(p) & 0xff000000u) | (rd32(tag) & 0x00ffffffu));
        wr32(GS_PACKET_P, p + 16);
        tag = rd32(ot + 4) + 12;
        wr32(tag, (rd32(tag) & 0xff000000u) | (p & 0x00ffffffu));
        CALL2(SBC1_ADD_PRIM, rd32(ot + 4) + 12, SBC1_FADE_MODE);
    }
    SP += 24;
}
static void sbc1_draw_fade_(void) { sbc1_draw_fade(A0, A1); }

/* ================================================================== adversaires */

/* 0x8005FEF4 : remet à zéro la table des adversaires : 8 entrées de 168 octets (+12 s16 0, +14 s16[2] -1, +18 et
 * +52 u8 par jeu de données (68 octets), +154 s16 0, +156 s32 0, +160 s16[10] -1) */
static void sbc1_opponents_reset(void) {
    wr32(rd32(SBC1_OPPONENTS), 0);
    wr32(rd32(SBC1_OPPONENTS) + 4, 0);
    for (u32 e = 0; e < 8 * 168; e += 168) {
        wr16(rd32(SBC1_OPPONENTS) + e + 12, 0);
        for (u32 j = 0; j < 2; j++) {
            wr16(rd32(SBC1_OPPONENTS) + e + 14 + 2 * j, 0xFFFF);
            wr8(rd32(SBC1_OPPONENTS) + e + 18 + 68 * j, 0);
            wr8(rd32(SBC1_OPPONENTS) + e + 52 + 68 * j, 0);
        }
        u32 o = rd32(SBC1_OPPONENTS) + e;
        wr16(o + 154, 0);
        wr32(o + 156, 0);
        for (int k = 9; k >= 0; k--) wr16(o + 160 + 2 * (u32)k, 0xFFFF);
    }
}

/* Non faite : 0x8005FBB4 (fin de la course d'un rider : nom de son meilleur saut, note, classement des adversaires) :
 * elle lance la musique du CD et attend le lecteur, « trop longue » à vérifier.
 * Non faites (pause) : 0x8005FFA8 (coupe les sons et met la musique du CD en pause) et 0x8005FFE0 (la reprend) :
 * elles attendent la réponse du lecteur de CD (CdControl), « trop longues » à vérifier. */

/* ================================================================== caméra */

/* 0x80060174 : caméra suivante (mode 0 -> 1, 1 -> 0, 2 -> 6, 5 et 6 -> 0 ; 3, 4 et les autres ne changent pas) ;
 * la caméra reprend le cap du rider (retourné d'un demi-tour s'il va à l'envers) */
static void sbc1_next_camera(u32 r) {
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
static void sbc1_next_camera_(void) { sbc1_next_camera(A0); }

/* tangage de la vue subjective (en dixièmes de degré) : l'historique de 4 valeurs (cam + 272) n'est changé que
 * quand il va dans un seul sens ; renvoie la valeur cible (dixièmes de degré) */
static s32 first_pitch_target(u32 r, u32 cam, u32 hist, u32 pitch) {
    s32 k = rds32(cam + 396) + 1;
    u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);      /* position suivante de l'historique de la caméra */
    u32 v = SP + 16;                                     /* VECTOR sur la pile : écart rider - caméra */
    wr32(v, rd32(r + 44) - rd32(e));
    wr32(v + 4, rd32(r + 48) - rd32(e + 4));
    wr32(v + 8, rd32(r + 52) - rd32(e + 8));
    CALL2(SBC1_ROTATE_VECTOR_L, v, v);
    s32 len = (s32)CALL2(SBC1_LENGTH_2D, (u32)(s32)rds16(v), (u32)(s32)rds16(v + 8));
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

/* 0x800606B4 : caméra subjective (mode 1) du rider r : tangage (dixièmes de degré, cam + 276) qui suit la pente vers
 * la position suivante de l'historique, secousse de shake images (réception), cap (cam + 280) qui suit celui du
 * rider (au plus 170 par image, sauf en rotation), puis matrice de la vue ; hold : garder tangage et cap. Renvoie
 * le compte de la secousse */
static u32 sbc1_camera_first(u32 r, s32 shake, u32 hold) {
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
static void sbc1_camera_first_(void) { V0 = sbc1_camera_first(A0, (s32)A1, A2); }

/* 0x8006A8C0 : efface les deux tableaux de 16 mots de la caméra du rider (+136 et +200) */
static void sbc1_camera_clear_trail(u32 r) {
    u32 cam = rd32(r + R_CAMERA);
    for (u32 i = 0; i < 16; i++) { wr32(cam + 136 + 4 * i, 0); wr32(cam + 200 + 4 * i, 0); }
}
static void sbc1_camera_clear_trail_(void) { sbc1_camera_clear_trail(A0); }

/* ================================================================== saut */

/* 0x80062458 : départ du saut (small : petit saut) : poussée vers le haut = force du saut x force de la planche */
static void sbc1_jump_start(u32 r, u32 small) {
    s32 force = -(s32)rd32(small ? JUMP_FORCE_SMALL : JUMP_FORCE);
    s32 v = (s32)((u32)force * (u32)(rds32(rd32(r + R_BOARD)) >> 6));
    if (v < 0) v += 63;
    wr32(r + R_PUSH_Y, rd32(r + R_PUSH_Y) + (u32)(v >> 6));
}
static void sbc1_jump_start_(void) { sbc1_jump_start(A0, A1); }

/* 0x80069E4C : note d'un saut qui se termine (r, saut s : 52 octets, voir R_SPLITS de sbc1_g2.c). Le saut reçoit :
 * +0 note de vitesse, +2 sens de la rotation, +3 note de la chute, +4/+5 notes des deux figures enchaînées, +6 note
 * de l'écart entre le cap et la direction du mouvement (si le rider tourne sur lui-même), +7 0, +10/+12 points des
 * rotations, +14 bonus de double rotation, +16 longueur du saut (depuis le départ en +40/+44), +28 s16[2] place de
 * chaque figure dans la table du rider (-1 : aucune), +32/+34 rotations ; renvoie la note totale */
static u32 sbc1_jump_score(u32 r, u32 s) {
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
    if (rd32(fall + 4) != 0) CALL1(SBC1_RUN_MISSED, s);
    u32 total = CALL1(SBC1_RUN_SCORE, s);
    SP += 40;
    return total;
}
static void sbc1_jump_score_(void) { V0 = sbc1_jump_score(A0, A1); }

/* ================================================================== sol */

/* Triangles d'un modèle TMD (sous-découpage d'un segment de piste) : code de la primitive (octet +3), place des
 * trois numéros de sommets (u16) et taille de la primitive. Constantes du format TMD de Sony. Les autres codes
 * (quadrilatères, lignes…) ne sont ni lus ni sautés. */
static const struct { u8 code, i0, i1, i2, size; } TMD_TRIS[] = {
    { 32, 10, 12, 14, 16 }, { 33,  8, 10, 12, 16 }, { 36, 18, 20, 22, 24 }, { 37, 20, 22, 24, 28 },
    { 40, 10, 12, 14, 20 }, { 41,  8, 10, 12, 16 }, { 44, 22, 24, 26, 32 }, { 45, 24, 26, 28, 32 },
    { 48, 10, 14, 18, 20 }, { 49, 16, 18, 20, 24 }, { 52, 18, 22, 26, 28 }, { 53, 28, 30, 32, 36 },
    { 56, 10, 14, 18, 24 }, { 57, 20, 22, 24, 28 }, { 60, 18, 22, 26, 36 }, { 61, 36, 38, 40, 44 },
};

/* copie d'un SVECTOR (8 octets, lwl/lwr dans le code d'origine) */
static void copy_svec(u32 dst, u32 src) {
    if (((dst | src) & 3) == 0) { wr32(dst, rd32(src)); wr32(dst + 4, rd32(src + 4)); }
    else for (u32 k = 0; k < 8; k++) wr8(dst + k, rd8(src + k));
}

/* produit vectoriel par le GTE (OP) des VECTOR a (matrice de rotation) et b (IR) ; résultat (MAC1..3) en out */
static void gte_outer(u32 a, u32 b, u32 out) {
    gte_write_ctrl(0, rd32(a)); gte_write_ctrl(2, rd32(a + 4)); gte_write_ctrl(4, rd32(a + 8));
    gte_load(11, b + 8); gte_load(9, b); gte_load(10, b + 4);
    gte_command(0x4B70000C);
    wr32(out, gte_read_data(25)); wr32(out + 4, gte_read_data(26)); wr32(out + 8, gte_read_data(27));
}

/* le point (x, z) est-il dans le triangle tri (4 coins, le 4e = le 1er), vu de dessus ? Côté du point par rapport à
 * chaque arête : aucun négatif et pas tous nuls */
static int point_in_tri(u32 tri, u32 pt, u32 res, u32 edge, u32 rel) {
    int zeros = 3;
    wr32(edge + 4, 0);
    wr32(rel + 4, 0);
    for (u32 i = 0; i < 3; i++) {
        u32 c = tri + 8 * i;
        wr32(edge, (u32)(rds16(c + 8) - rds16(c)));
        wr32(edge + 8, (u32)(rds16(c + 12) - rds16(c + 4)));
        wr32(rel, (u32)(rds16(pt) - rds16(c)));
        wr32(rel + 8, (u32)(rds16(pt + 4) - rds16(c + 4)));
        gte_outer(edge, rel, res);
        s32 side = rds32(res + 4);
        if (side < 0) return 0;
        if (side == 0 && --zeros == 0) return 0;
    }
    return 1;
}

/* 0x8006DF90 : hauteur du sol au point pt (SVECTOR : x en +0, z en +4) d'après le sous-découpage obj d'un segment
 * (modèle TMD : +0 sommets, +16 primitives, +20 nombre) : cherche le triangle qui contient le point (copié dans la
 * sonde out + 28, 4 coins), range la normale de son plan en out + 60 et renvoie (hauteur << 16) | numéro du
 * triangle ; s'il n'y en a pas : normale nulle et (0 << 16) | 0xFFFF */
static u32 sbc1_seg_subdiv(u32 obj, u32 pt, u32 out) {
    u32 p = rd32(obj + 16), verts = rd32(obj), n = rd32(obj + 20);
    u32 tri = out + 28, normal = out + 60;
    SP -= 104;
    u32 res = SP + 16, e1 = SP + 32, e2 = SP + 48;      /* VECTOR sur la pile */
    CALL0(PUSH_MATRIX);
    s32 h = 0, found = -1;
    u32 i = 0;
    int inside = 0;
    for (; i < n; i++) {
        u8 code = rd8(p + 3);
        for (u32 k = 0; k < sizeof TMD_TRIS / sizeof TMD_TRIS[0]; k++) {
            if (TMD_TRIS[k].code != code) continue;
            copy_svec(tri,      verts + 8 * (u32)rd16(p + TMD_TRIS[k].i0));
            copy_svec(tri + 8,  verts + 8 * (u32)rd16(p + TMD_TRIS[k].i1));
            copy_svec(tri + 16, verts + 8 * (u32)rd16(p + TMD_TRIS[k].i2));
            p += TMD_TRIS[k].size;
            break;
        }
        /* boîte englobante en x puis en z */
        int out_box = 0;
        for (u32 ax = 0; ax <= 4 && !out_box; ax += 4) {
            s16 a = rds16(tri + ax), b = rds16(tri + 8 + ax), c = rds16(tri + 16 + ax);
            s16 lo = b < a ? b : a, hi = a < b ? b : a;
            if (c < lo) lo = c;
            if (hi < c) hi = c;
            s16 v = rds16(pt + ax);
            if (v < lo || hi < v) out_box = 1;
        }
        if (out_box) continue;
        copy_svec(tri + 24, tri);                        /* ferme le triangle */
        if (point_in_tri(tri, pt, res, e1, e2)) { inside = 1; break; }
    }
    if (inside) {
        /* normale : (c1 - c0) ^ (c2 - c1), ramenée sous 2^14 puis normalisée */
        for (u32 k = 0; k < 6; k += 2) {
            wr32(e1 + 2 * k, (u32)(rds16(tri + 8 + k) - rds16(tri + k)));
            wr32(e2 + 2 * k, (u32)(rds16(tri + 16 + k) - rds16(tri + 8 + k)));
        }
        gte_outer(e1, e2, res);
        s32 ax = rds32(res), ay = rds32(res + 4), az = rds32(res + 8);
        if (ax < 0) ax = (s32)(0u - (u32)ax);
        if (ay < 0) ay = (s32)(0u - (u32)ay);
        if (az < 0) az = (s32)(0u - (u32)az);
        s32 m = ax < ay ? ay : ax;
        if (m < az) m = az;
        if (m >= 16384) {
            s32 v = m >> 14;
            for (int k = 0; ; ) {
                if (v == 0) {
                    for (u32 j = 0; j < 12; j += 4) wr32(res + j, (u32)(rds32(res + j) >> k));
                    break;
                }
                k++;
                v >>= 1;
                if (k >= 16) break;
            }
        }
        CALL2(VECTOR_NORMAL, res, res);
        u32 nx = rd32(res), ny = rd32(res + 4), nz = rd32(res + 8);
        wr32(normal, nx); wr32(normal + 4, ny); wr32(normal + 8, nz);
        s32 div = ny != 0 ? (s32)ny : 1;
        u32 num = nx * (u32)(rds16(tri) - rds16(pt)) + (u32)div * (u32)(s32)rds16(tri + 2)
                + nz * (u32)(rds16(tri + 4) - rds16(pt + 4));
        h = sdiv((s32)num, div);
        found = (s32)i;
    } else {
        for (u32 k = 0; k < 16; k += 4) wr32(normal + k, 0);
    }
    if (h > 32767) h = 32767;
    else if (h < -32768) h = -32768;
    CALL0(POP_MATRIX);
    SP += 104;
    return (u32)h << 16 | ((u32)found & 0xffff);
}
static void sbc1_seg_subdiv_(void) { V0 = sbc1_seg_subdiv(A0, A1, A2); }

/* ================================================================== voix */

/* 0x80069284 : joue l'échantillon n (n >= 0) sur la voix 17 ; renvoie toujours -1 */
static u32 sbc1_play_voice(s32 n) {
    SP -= 24;
    if (n >= 0) CALL2(CMDQ_ADD_BANK1, 0x20000, (u32)n);
    SP += 24;
    return (u32)-1;
}
static void sbc1_play_voice_(void) { V0 = sbc1_play_voice((s32)A0); }

/* 0x800692C8 : voix du rider : joue l'échantillon n (n >= 0) sur la voix 16 */
static void sbc1_say(s32 n) {
    SP -= 24;
    if (n >= 0) CALL2(CMDQ_ADD_BANK1, 0x10000, (u32)n);
    SP += 24;
}
static void sbc1_say_(void) { sbc1_say((s32)A0); }

/* ================================================================== curseur */

/* 0x8006AC38 : déplace le curseur de 4 points vers la gauche (left) ou la droite, entre 80 et 160, et le dessine à
 * (x + dx, y - 52) ; renvoie sa nouvelle position */
static u32 sbc1_marker_slide(u32 ot, u32 left, s32 x, s32 dx, s32 y) {
    SP -= 24;
    x += left ? -4 : 4;
    if (x < 80) x = 80;
    if (x > 160) x = 160;
    CALL4(SBC1_DRAW_MARKER, ot, (u32)(x + dx), (u32)(y - 52), (u32)dx);
    SP += 24;
    return (u32)x;
}
static void sbc1_marker_slide_(void) { V0 = sbc1_marker_slide(A0, A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }

const GameFn game_sbc1_e[] = {
    { 0x8005B1F4,  35, 0x738FBDC9, sbc1_free_blocks_,        "sbc1_free_blocks",        0,      219 },
    { 0x8005B9F8,  49, 0x19BAFF25, sbc1_free_race,           "sbc1_free_race",          0,      310 },
    { 0x8005BC14,  54, 0x940ED526, sbc1_draw_fade_,          "sbc1_draw_fade",          0,      14 },
    { 0x8005FEF4,  45, 0x9966606F, sbc1_opponents_reset,     "sbc1_opponents_reset",    0,      720 },
    { 0x80060174,  27, 0x670A0FB0, sbc1_next_camera_,        "sbc1_next_camera",        0,      23 },
    { 0x800606B4, 395, 0x3F7790E8, sbc1_camera_first_,       "sbc1_camera_first",       OUT_V0, 1166 },
    { 0x80062458,  25, 0xF91F116D, sbc1_jump_start_,         "sbc1_jump_start",         0,      21 },
    { 0x80063490,  14, 0xECEDDB6A, sbc1_free_track_bufs,     "sbc1_free_track_bufs",    0,      81 },
    { 0x80069E4C, 232, 0x9CB02051, sbc1_jump_score_,         "sbc1_jump_score",         OUT_V0, 408 },
    { 0x80069284, 17, 0x2D5F2E80, sbc1_play_voice_,         "sbc1_play_voice",         OUT_V0, 14 },
    { 0x800692C8,  10, 0xA12ABC11, sbc1_say_,                "sbc1_say",                0,      57 },
    { 0x8006DF90, 770, 0xAF3FC2D9, sbc1_seg_subdiv_,         "sbc1_seg_subdiv",         OUT_V0, 1128 },
    { 0x8006A8C0,  13, 0xD5CA5B37, sbc1_camera_clear_trail_, "sbc1_camera_clear_trail", 0,      118 },
    { 0x8006AC38,  26, 0xADFB8AC3, sbc1_marker_slide_,       "sbc1_marker_slide",       OUT_V0, 105 },
    { 0 } };
