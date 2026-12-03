/* Généré par tools/copies.py depuis sbc1_e.c (overlay SBC1 -> SBC2) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (SBC2.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après la première
 * campagne : libération des tampons de la course, voile de fondu, table des adversaires, son coupé / repris (pause),
 * caméra, départ du saut, voix des riders, curseur de l'équilibre.
 *
 * Rider r (bloc de 18716 octets, voir sbc2_a.c et sbc2_g2.c) : +474 s16 cap, +1752 caméra, +3120 réglages de la
 * planche (+0 s32 force du saut), +3148 s16 sens inversé, +18640.. poussée x, y, z, +18700 traînée de particules. */
#include "../game.h"
#define CMDQ_ADD_BANK1      0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */
#define SBC2_DRAW_MARKER    0x800770F4u   /* sprite du curseur (ot, x, y) dans la première entrée de la table */
#define SBC2_OPPONENTS      0x8009BBACu   /* u32 : table des adversaires (+0, +4 s32, puis 8 x 168 octets) */
#define R_CAMERA            1752          /* u32 : caméra du rider */
#define VECTOR_NORMAL       0x8001FAACu   /* VectorNormal(VECTOR *v, VECTOR *out) : vecteur unité (4096) */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */

/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }

/* ================================================================== adversaires */

/* 0x80061C24 : remet à zéro la table des adversaires : 8 entrées de 168 octets (+12 s16 0, +14 s16[2] -1, +18 et
 * +52 u8 par jeu de données (68 octets), +154 s16 0, +156 s32 0, +160 s16[10] -1) */
static void sbc2_opponents_reset(void) {
    wr32(rd32(SBC2_OPPONENTS), 0);
    wr32(rd32(SBC2_OPPONENTS) + 4, 0);
    for (u32 e = 0; e < 8 * 168; e += 168) {
        wr16(rd32(SBC2_OPPONENTS) + e + 12, 0);
        for (u32 j = 0; j < 2; j++) {
            wr16(rd32(SBC2_OPPONENTS) + e + 14 + 2 * j, 0xFFFF);
            wr8(rd32(SBC2_OPPONENTS) + e + 18 + 68 * j, 0);
            wr8(rd32(SBC2_OPPONENTS) + e + 52 + 68 * j, 0);
        }
        u32 o = rd32(SBC2_OPPONENTS) + e;
        wr16(o + 154, 0);
        wr32(o + 156, 0);
        for (int k = 9; k >= 0; k--) wr16(o + 160 + 2 * (u32)k, 0xFFFF);
    }
}

/* 0x8006BA54 : efface les deux tableaux de 16 mots de la caméra du rider (+136 et +200) */
static void sbc2_camera_clear_trail(u32 r) {
    u32 cam = rd32(r + R_CAMERA);
    for (u32 i = 0; i < 16; i++) { wr32(cam + 136 + 4 * i, 0); wr32(cam + 200 + 4 * i, 0); }
}
static void sbc2_camera_clear_trail_(void) { sbc2_camera_clear_trail(A0); }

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

/* 0x8006F354 : hauteur du sol au point pt (SVECTOR : x en +0, z en +4) d'après le sous-découpage obj d'un segment
 * (modèle TMD : +0 sommets, +16 primitives, +20 nombre) : cherche le triangle qui contient le point (copié dans la
 * sonde out + 28, 4 coins), range la normale de son plan en out + 60 et renvoie (hauteur << 16) | numéro du
 * triangle ; s'il n'y en a pas : normale nulle et (0 << 16) | 0xFFFF */
static u32 sbc2_seg_subdiv(u32 obj, u32 pt, u32 out) {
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
static void sbc2_seg_subdiv_(void) { V0 = sbc2_seg_subdiv(A0, A1, A2); }

/* ================================================================== voix */

/* 0x8006AF74 : joue l'échantillon n (n >= 0) sur la voix 17 ; renvoie toujours -1 */
static u32 sbc2_play_voice(s32 n) {
    SP -= 24;
    if (n >= 0) CALL2(CMDQ_ADD_BANK1, 0x20000, (u32)n);
    SP += 24;
    return (u32)-1;
}
static void sbc2_play_voice_(void) { V0 = sbc2_play_voice((s32)A0); }

/* 0x8006AFB8 : voix du rider : joue l'échantillon n (n >= 0) sur la voix 16 */
static void sbc2_say(s32 n) {
    SP -= 24;
    if (n >= 0) CALL2(CMDQ_ADD_BANK1, 0x10000, (u32)n);
    SP += 24;
}
static void sbc2_say_(void) { sbc2_say((s32)A0); }

/* ================================================================== curseur */

/* 0x8006BDCC : déplace le curseur de 4 points vers la gauche (left) ou la droite, entre 80 et 160, et le dessine à
 * (x + dx, y - 52) ; renvoie sa nouvelle position */
static u32 sbc2_marker_slide(u32 ot, u32 left, s32 x, s32 dx, s32 y) {
    SP -= 24;
    x += left ? -4 : 4;
    if (x < 80) x = 80;
    if (x > 160) x = 160;
    CALL4(SBC2_DRAW_MARKER, ot, (u32)(x + dx), (u32)(y - 52), (u32)dx);
    SP += 24;
    return (u32)x;
}
static void sbc2_marker_slide_(void) { V0 = sbc2_marker_slide(A0, A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }

const GameFn game_sbc2_de_sbc1_e[] = {
    { 0x80061C24,  45, 0x6816DACD, sbc2_opponents_reset,     "sbc2_opponents_reset",    0,      720 },
    { 0x8006AF74, 17, 0x2D5F2E80, sbc2_play_voice_,         "sbc2_play_voice",         OUT_V0, 64 },
    { 0x8006AFB8,  10, 0xA12ABC11, sbc2_say_,                "sbc2_say",                0,      57 },
    { 0x8006BA54,  13, 0xD5CA5B37, sbc2_camera_clear_trail_, "sbc2_camera_clear_trail", 0,      118 },
    { 0x8006BDCC,  26, 0x8685E310, sbc2_marker_slide_,       "sbc2_marker_slide",       OUT_V0, 105 },
    { 0x8006F354, 770, 0x38B65425, sbc2_seg_subdiv_,         "sbc2_seg_subdiv",         OUT_V0, 1038 },
    { 0 } };
