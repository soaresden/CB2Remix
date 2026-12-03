/* Généré par tools/copies.py depuis sbc1_e.c (overlay SBC1 -> OMT) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (OMT.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après la première
 * campagne : libération des tampons de la course, voile de fondu, table des adversaires, son coupé / repris (pause),
 * caméra, départ du saut, voix des riders, curseur de l'équilibre.
 *
 * Rider r (bloc de 18716 octets, voir omt_a.c et omt_g2.c) : +474 s16 cap, +1752 caméra, +3120 réglages de la
 * planche (+0 s32 force du saut), +3148 s16 sens inversé, +18640.. poussée x, y, z, +18700 traînée de particules. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define CMDQ_ADD_BANK1      0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */
#define OMT_FREE_PTR       0x8007987Cu   /* rend un bloc au tas (simple relais de HEAP_FREE) */
#define OMT_FREE_FX_BUF    0x800787BCu   /* rend le tampon des effets (0x8009B370) */
/* ---- variables de l'overlay ---- */
#define JUMP_FORCE          0x80092184u   /* s32 : force du saut (multipliée par celle de la planche) */
#define JUMP_FORCE_SMALL    0x80092188u   /* s32 : force du petit saut */
#define OMT_RIDER_EXTRA    0x80099D74u   /* u32[] : bloc de 440 octets par rider */
#define OMT_OT_TAGS        0x8009B02Cu   /* 2 x u32 : tableaux des tables d'ordre (8384 octets chacun) */
#define OMT_PLACED         0x8009B04Cu   /* u32 : tableau des objets affichés (réservé au tas) */
#define OMT_RIDERS         0x8009C128u   /* u32[] : riders (le 1er : joueur) */
/* ---- champs du rider ---- */
#define R_HEADING           474           /* s16 : cap */
#define R_CAMERA            1752          /* u32 : caméra du rider */
#define R_BOARD             3120          /* u32 : réglages de la planche */
#define R_PUSH_Y            18644         /* s32 : poussée verticale de l'image */
#define R_TRAIL             18700         /* u32 : traînée de particules */
#define R_POS_X             44            /* s32 : position x (+52 : z) */
#define R_POS_Z             52
#define R_STATS             1756          /* caractéristiques de conduite (+32 s32 vitesse maximale) */
#define R_FALL              1844          /* chute / saut (+4 en chute, +24/+28 rotations, +36) */
#define R_SPINNING          1864          /* u32 : rotation de côté en cours (R_FALL + 20) */
#define R_TRICKS            2190          /* s16 : figures connues du rider (13, une toutes les 72 octets) */
#define R_COMBOS            3130          /* s16[2][2] : figures enchaînées */
#define R_SPEED_X           18656         /* s32 : vitesse x (+18664 : z) */
#define R_SPEED_Z           18664
/* ---- fonctions de l'exe (suite) ---- */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define VECTOR_NORMAL       0x8001FAACu   /* VectorNormal(VECTOR *v, VECTOR *out) : vecteur unité (4096) */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
/* ---- fonctions de l'overlay (suite) ---- */
#define OMT_RUN_MISSED     0x80069480u   /* saut raté : remet le saut à zéro */
#define OMT_RUN_SCORE      0x80069510u   /* note totale d'un saut */
/* ---- tables de points (overlay) ---- */
#define TRICK_POINTS        0x800942E4u   /* s32[14] : points de chaque figure du rider (14e : inconnue) */
#define SPEED_POINTS        0x80094318u   /* u16[16] : note de vitesse (selon le pourcentage de la vitesse maximale) */
#define DRIFT_POINTS        0x80094338u   /* u16[9] : note de l'écart entre cap et mouvement (par 128 d'angle) */

/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }

/* 0x8005BA34 : fin de la course : rend au tas la traînée, le bloc annexe et le rider du joueur, les deux tableaux
 * des tables d'ordre, le tableau des objets affichés et le tampon des effets */
static void omt_free_race(void) {
    SP -= 32;
    CALL1(OMT_FREE_PTR, rd32(rd32(OMT_RIDERS) + R_TRAIL));
    CALL1(HEAP_FREE, rd32(OMT_RIDER_EXTRA));
    CALL1(HEAP_FREE, rd32(OMT_RIDERS));
    CALL1(HEAP_FREE, rd32(OMT_OT_TAGS));
    CALL1(HEAP_FREE, rd32(OMT_OT_TAGS + 4));
    CALL1(HEAP_FREE, rd32(OMT_PLACED));
    CALL0(OMT_FREE_FX_BUF);
    SP += 32;
}

/* 0x80069B54 : efface les deux tableaux de 16 mots de la caméra du rider (+136 et +200) */
static void omt_camera_clear_trail(u32 r) {
    u32 cam = rd32(r + R_CAMERA);
    for (u32 i = 0; i < 16; i++) { wr32(cam + 136 + 4 * i, 0); wr32(cam + 200 + 4 * i, 0); }
}
static void omt_camera_clear_trail_(void) { omt_camera_clear_trail(A0); }

/* ================================================================== saut */

/* 0x800620E8 : départ du saut (small : petit saut) : poussée vers le haut = force du saut x force de la planche */
static void omt_jump_start(u32 r, u32 small) {
    s32 force = -(s32)rd32(small ? JUMP_FORCE_SMALL : JUMP_FORCE);
    s32 v = (s32)((u32)force * (u32)(rds32(rd32(r + R_BOARD)) >> 6));
    if (v < 0) v += 63;
    wr32(r + R_PUSH_Y, rd32(r + R_PUSH_Y) + (u32)(v >> 6));
}
static void omt_jump_start_(void) { omt_jump_start(A0, A1); }

/* 0x800690E0 : note d'un saut qui se termine (r, saut s : 52 octets, voir R_SPLITS de omt_g2.c). Le saut reçoit :
 * +0 note de vitesse, +2 sens de la rotation, +3 note de la chute, +4/+5 notes des deux figures enchaînées, +6 note
 * de l'écart entre le cap et la direction du mouvement (si le rider tourne sur lui-même), +7 0, +10/+12 points des
 * rotations, +14 bonus de double rotation, +16 longueur du saut (depuis le départ en +40/+44), +28 s16[2] place de
 * chaque figure dans la table du rider (-1 : aucune), +32/+34 rotations ; renvoie la note totale */
static u32 omt_jump_score(u32 r, u32 s) {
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
    if (rd32(fall + 4) != 0) CALL1(OMT_RUN_MISSED, s);
    u32 total = CALL1(OMT_RUN_SCORE, s);
    SP += 40;
    return total;
}
static void omt_jump_score_(void) { V0 = omt_jump_score(A0, A1); }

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

/* 0x8006D224 : hauteur du sol au point pt (SVECTOR : x en +0, z en +4) d'après le sous-découpage obj d'un segment
 * (modèle TMD : +0 sommets, +16 primitives, +20 nombre) : cherche le triangle qui contient le point (copié dans la
 * sonde out + 28, 4 coins), range la normale de son plan en out + 60 et renvoie (hauteur << 16) | numéro du
 * triangle ; s'il n'y en a pas : normale nulle et (0 << 16) | 0xFFFF */
static u32 omt_seg_subdiv(u32 obj, u32 pt, u32 out) {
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
static void omt_seg_subdiv_(void) { V0 = omt_seg_subdiv(A0, A1, A2); }

/* ================================================================== voix */

/* 0x80069020 : joue l'échantillon n (n >= 0) sur la voix 17 ; renvoie toujours -1 */
static u32 omt_play_voice(s32 n) {
    SP -= 24;
    if (n >= 0) CALL2(CMDQ_ADD_BANK1, 0x20000, (u32)n);
    SP += 24;
    return (u32)-1;
}
static void omt_play_voice_(void) { V0 = omt_play_voice((s32)A0); }

const GameFn game_omt_de_sbc1_e[] = {
    { 0x8005BA34,  49, 0xA63ADBCC, omt_free_race,           "omt_free_race",          0,      310 },
    { 0x800620E8,  25, 0xCF1C45BE, omt_jump_start_,         "omt_jump_start",         0,      21 },
    { 0x80069020, 17, 0x2D5F2E80, omt_play_voice_,         "omt_play_voice",         OUT_V0, 14 },
    { 0x800690E0, 232, 0xAB2D81C4, omt_jump_score_,         "omt_jump_score",         OUT_V0, 389 },
    { 0x80069B54,  13, 0xD5CA5B37, omt_camera_clear_trail_, "omt_camera_clear_trail", 0,      118 },
    { 0x8006D224, 770, 0x5C926B9D, omt_seg_subdiv_,         "omt_seg_subdiv",         OUT_V0, 1159 },
    { 0 } };
