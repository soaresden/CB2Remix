/* Overlay du Board Park (BP.BIN, chargé à 0x8005AEA8) : tri des triangles des objets proches de la caméra (même
 * code que sbc1_sort_ft3_nl et sbc1_sort_gt3 de sbc1_g3.c, avec les adresses de BP). */
#include "../game.h"

/* ---- fonctions de l'exe */
#define CLIP_TRIANGLE_FT  0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) */
#define CLIP_TRIANGLE_GT  0x80023840u   /* même découpe avec UV et couleurs (v0..v2, uv0..uv2, rgb0..rgb2, tableau) ;
                                         * sommets rendus : +0 xyz, +16 z écran, +24 xy, +28 couleur, +32 UV */
#define TMD_DIV_GT3       0x80024B18u   /* triangles GT3 éclairés subdivisés (mêmes arguments + face de subdivision) */
#define SUBDIV_FT3_TOP    0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SUBDIV_GT3_TOP    0x80025190u   /* subdiv_gt3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SET_POLY_FT3      0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_GT3      0x80028E7Cu   /* libgpu SetPolyGT3(p) */
#define SET_POLY_FT4      0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define SET_POLY_GT4      0x80028ECCu   /* libgpu SetPolyGT4(p) */

/* ---- variables de l'exe */
#define SCREEN_W          0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H          0x80059158u   /* s32 : hauteur */
#define GS_DIV            0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */

/* ---- overlay */
#define BP_POINTS_CLOSE   0x8008FCC8u   /* bp_points_close : -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
#define BP_NEAR_Z         0x8009FE04u   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée
                                         * (VIEW_ARG0 : 1er argument de bp_set_view) */
#define VIEW_CLIP         0x8009FE30u   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */

/* adresses de retour des appels de subdivision récursive (rangées en RAM par l'appelée : adresse du jal + 8) */
#define RET_FT3_DIRECT    0x80090230u
#define RET_FT3_FAN       0x80090720u
#define RET_GT3_FAN       0x800922F0u

#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCT  0x4B18043Fu      /* éclairage de 3 normales */

/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* rejet d'une face d'après les codes de sortie de ses 3 sommets (bits 0-1 : à gauche / à droite, bits 2-3 : en
 * haut / en bas ; 0 : dans l'écran) : vrai si aucun sommet n'est dedans et si chaque côté reste du même côté de
 * l'écran en x ou en y */
static int face_outside(u32 c0, u32 c1, u32 c2) {
    if (c0 == 0 || c1 == 0 || c2 == 0) return 0;
    int out01 = (c0 & 3) == (c1 & 3) || (c0 & 12) == (c1 & 12);
    int out12 = (c1 & 3) == (c2 & 3) || (c1 & 12) == (c2 & 12);
    int out20 = (c2 & 3) == (c0 & 3) || (c2 & 12) == (c0 & 12);
    return out01 && out12 && out20;
}

/* code de sortie d'un point (x, y) de l'écran par rapport à VIEW_CLIP */
static u32 outcode(u32 xy) {
    s32 x = rds16(xy), y = rds16(xy + 2);
    u32 c = x < rds32(VIEW_CLIP) ? 1 : 0;
    if (rds32(VIEW_CLIP + 8) < x) c |= 2;
    if (y < rds32(VIEW_CLIP + 4)) c |= 4;
    if (rds32(VIEW_CLIP + 12) < y) c |= 8;
    return c;
}

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(e) & 0x00ffffff));
    wr32(e, (rd32(e) & 0xff000000) | (p & 0x00ffffff));
}

/* ================================================================== triangles ombrés texturés (GT3) */

/* sommet de la face de subdivision (24 octets : +0 xyz, +8 UV, +12 couleur, +16 xy écran, +20 z écran) à partir
 * d'un sommet rendu par CLIP_TRIANGLE_GT */
static void subdiv_vertex(u32 d, u32 a) {
    copy_bytes(d, a, 8);
    wr32(d + 8, rd32(a + 32));
    copy_bytes(d + 12, a + 28, 4);
    copy_bytes(d + 16, a + 24, 4);
    wr32(d + 20, rd32(a + 16));
}

/* sommet n d'un POLY_GT3 / POLY_GT4 (v = p + 4 + 12 n : couleur, xy, UV) à partir d'un sommet découpé */
static void gt_vertex(u32 v, u32 a) {
    wr32(v + 4, rd32(a + 24));
    wr32(v, rd32(a + 28));
    wr16(v + 8, rd16(a + 32));
}

/* une face GT3 du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16..+26 normale, sommet x 3) ;
 * frame : cadre de 248 octets de bp_sort_gt3 ; rend la suite des paquets */
static u32 sort_gt3_one(u32 prim, u32 vert, u32 norm, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 120, clip = frame + 40;
    wr8(rgbc, 128); wr8(rgbc + 1, 128); wr8(rgbc + 2, 128); wr8(rgbc + 3, 0x34);
    u32 v0 = vert + rd16(prim + 18) * 8u, v1 = vert + rd16(prim + 22) * 8u, v2 = vert + rd16(prim + 26) * 8u;
    u32 n0 = norm + rd16(prim + 16) * 8u, n1 = norm + rd16(prim + 20) * 8u, n2 = norm + rd16(prim + 24) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(BP_NEAR_Z)) return out;                     /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(BP_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            return CALL4(TMD_DIV_GT3, prim, vert, norm, out);
        }
        CALL1(SET_POLY_GT3, out);
        gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
        gte_load(6, rgbc);
        gte_command(GTE_NCCT);
        for (int i = 0; i < 3; i++) wr32(out + 4 + 12 * i, gte_read_data(20 + i));
        wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 12 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 24, rd16(prim + 8));
        wr8(out + 7, 0x34);
        wr16(out + 36, rd16(prim + 12));
        otz >>= shift & 31;
        ot_link(rd32(ot + 4) + (u32)otz * 4, out);
        return out + 40;
    }
    /* découpe par le plan proche : couleurs calculées d'abord (rangées dans scr) */
    gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
    gte_load(6, rgbc);
    gte_command(GTE_NCCT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(20 + i));
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12);
    wr32(SP + 24, scr); wr32(SP + 28, scr + 4); wr32(SP + 32, scr + 8); wr32(SP + 36, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_GT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            wr32(scr, rd32(GS_DIV)); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
            wr16(scr + 12, rd16(prim + 6)); wr16(scr + 14, rd16(prim + 10));
            copy_bytes(scr + 16, rgbc, 4);
            wr32(scr + 168, scr + 24); wr32(scr + 176, scr + 72); wr32(scr + 172, scr + 48);
            wr32(scr + 20, e);
            subdiv_vertex(scr + 24, rd32(clip + 4 * i));
            subdiv_vertex(scr + 48, rd32(clip + 4 * i + 4));
            subdiv_vertex(scr + 72, rd32(clip));
            out = CALLR2(RET_GT3_FAN, SUBDIV_GT3_TOP, out, scr);
        }
        return out;
    }
    for (s32 i = 1; i < nv - 1;) {                              /* éventail : deux triangles par quadrilatère */
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            CALL1(SET_POLY_GT4, out);
            wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            gt_vertex(out + 4, a); gt_vertex(out + 16, b); gt_vertex(out + 28, c);
            gt_vertex(out + 40, rd32(clip + 4 * i + 8));
            wr8(out + 7, 0x3C);
            ot_link(e, out);
            out += 52; i += 2;
        } else {
            CALL1(SET_POLY_GT3, out);
            wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            gt_vertex(out + 4, a); gt_vertex(out + 16, b); gt_vertex(out + 28, c);
            wr8(out + 7, 0x34);
            ot_link(e, out);
            out += 40; i++;
        }
    }
    return out;
}

/* 0x80091AEC : tri des triangles ombrés texturés éclairés d'un TMD (code 0x34) pour un objet proche : comme la
 * routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la couleur de
 * base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur place.
 * Rend la suite des paquets (sbc1_sort_gt3, free_sort_gt3). */
static u32 bp_sort_gt3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 28) {
        out = sort_gt3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void bp_sort_gt3_(void) {
    V0 = bp_sort_gt3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

/* ================================================================== triangles texturés plats sans éclairage (FT3) */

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

/* une face FT3 sans éclairage du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16 r, g, +20..+24
 * sommets) ; frame : cadre de 264 octets de bp_sort_ft3_nl ; rend la suite des paquets */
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
    if (otz < rds32(BP_NEAR_Z)) return out;                     /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(BP_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            return CALLR2(RET_FT3_DIRECT, SUBDIV_FT3_TOP, out, scr);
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
            out = CALLR2(RET_FT3_FAN, SUBDIV_FT3_TOP, out, scr);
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

/* 0x8008FE74 : tri des triangles texturés plats sans éclairage d'un TMD (code 0x25) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; rend la suite des paquets
 * (sbc1_sort_ft3_nl) */
static u32 bp_sort_ft3_nl(u32 prim, u32 vert, u32 out, u32 n, u32 shift, u32 ot, u32 scr) {
    SP -= 264;
    u32 frame = SP;
    for (; n != 0; n--, prim += 28) out = sort_ft3_nl_one(prim, vert, out, shift, ot, scr, frame);
    SP += 264;
    return out;
}
static void bp_sort_ft3_nl_(void) {
    V0 = bp_sort_ft3_nl(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}

/* ================================================================== contrôle du rider (bp_playerAirControl)
 *
 * Copie de free_playerAirControl (free_c.c) : le rider de BP a la disposition de SBC1, donc les champs de FREE
 * au-delà de +2012 y sont 8 octets plus bas (+2132 -> +2124, +3156 -> +3148, +18718 -> +18710…). Seule différence
 * de code : pas de voix (0x8006ADFC de FREE) pour le commentaire de la note à la réception d'un saut noté.
 *
 * Rider r : +26 s16 état du saut (0 rien, 1 accroupi, 2 élan, 3 en l'air, 4/5 réception), +40 état de l'image
 * (88 octets), +128 et +216 états précédents, +62 s16 0 : au sol, +472/+474/+476 s16 angles, +484 bloc d'animation
 * (+1244 s32 -1 : finie, +1248 animation, +1252 image, +1256 mode), +1752 caméra, +1756 caractéristiques de conduite,
 * +1844 chute, +1956/+1960 rotations accumulées, +1964 et +1992 effets, +2124 saut en cours (52 octets), +3120
 * réglages de la planche, +3124 s16 inclinaison, +3126 s16 temps en l'air, +3130 s16[2][2] figures enchaînées
 * (+3138 s16[2] place), +3142 s16 figure en cours, +3148 s16 sens inversé, +3156 s32 commande avant / arrière,
 * +3240/+3244 s16 angles de la planche, +3252 s32 boutons enregistrés (+3608 : u16 chacun), +3256 s32 images,
 * +18656..+18664 vitesse x, y, z, +18672 vitesse horizontale, +18676 vitesse au début de la chute, +18686 s16 grab,
 * +18690 s16 cap du grab, +18700 traînée de particules, +18704 s16 chutes comptées, +18706 s16 état du grab,
 * +18710 s8 sens, +18711 u8 joueur humain, +18712 fiche du joueur. */

/* ---- fonctions de l'exe ---- */
#define CMDQ_ADD             0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */
#define RAND                 0x80044D30u   /* rand() */
#define SQUARE_ROOT0         0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define RATAN2               0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
/* ---- fonctions de l'overlay BP ---- */
#define BP_SET_ROTATION      0x80094274u   /* bp_set_rotation : nouvelle rotation courante (angles) */
#define BP_READ_TRICKS       0x80069428u   /* bp_readTrickCombos(r) : figure faite (ou tenue), 0 sinon */
#define BP_JUMP_PUSH         0x8006217Cu   /* bp_rider_nudge (bp_a.c) : poussée du saut (r, 0) */
#define BP_JUMP_START        0x80061F74u   /* bp_jump_start (r, 0 : saut, 1 : petit saut) */
#define BP_APPLY_GRAVITY     0x80061620u   /* bp_apply_gravity(r) */
#define BP_LIMIT_SPEED       0x800619E8u   /* bp_limit_speed(r, ralentir, moitié, a3 ; 2 mots de pile) */
#define BP_RIDER_NUDGE       0x80061FD8u   /* poussée latérale (r, direction) */
#define BP_RIDER_STEP_RAIL   0x8006B674u   /* bp_rider_step_rail(r) : avance le rider */
#define BP_RIDER_AXES        0x80069698u   /* bp_riderAxes(r, joueur) : commandes analogiques */
#define BP_STEER_VELOCITY    0x80061C58u   /* bp_steer_velocity(r, virage maximal, diviseur) */
#define BP_JUMP_SCORE        0x80068FA0u   /* bp_jump_score : note du saut qui se termine (r, saut) */
#define BP_SAY               0x80068F24u   /* bp_say : voix du rider (numéro, jeu de voix) */
#define BP_SLOPE_AVERAGE     0x80061E0Cu   /* bp_slope_average(r) : (pente avant << 16) | pente de côté */
#define BP_ANIM_SET          0x80064CB4u   /* bp_anim_set : pose une animation (bloc r + 484, numéro, mode, vitesse) */
#define BP_GRAB_STEP         0x80069A14u   /* grab en cours (r) */
#define BP_RIDER_MATRICES    0x80068B70u   /* bp_riderRotMatrices(r), bp_a.c */
#define BP_CAMERA_PUSH       0x8005FF40u   /* bp_camera_push(caméra, position) */
#define BP_PARTICLES_EMIT    0x800787D4u   /* bp_particles_emit(groupe, dx, dy, dz ; 1 mot de pile) */
#define BP_PLAY_VOICE        0x80068F10u   /* bp_return_zero (bp_a.c) : la voix 17 de FREE n'existe pas dans BP */
#define BP_RIDER_STATS       0x80064EF4u   /* bp_riderStats (r + 1756, classe) */
/* ---- variables ---- */
#define KEYMAP          0x8009DA00u   /* u16[] : masque de boutons de chaque commande du rider (décalages ci-dessous) */
#define KEY_UP          0             /* avant (commande +3156 positive) */
#define KEY_DOWN        2             /* arrière */
#define KEY_LEFT        4
#define KEY_RIGHT       6
#define KEY_JUMP        10
#define KEY_CARVE       12            /* virage appuyé, probable */
#define KEY_DEBUG_A     20            /* avec KEY_DEBUG_B : remet à zéro trois variables de la course */
#define KEY_GRAB_B      22
#define KEY_GRAB_A      26
#define KEY_DEBUG_B     30
#define SPIN_MULT_X     0x80096524u   /* s32 : multiplicateur du virage sans KEY_CARVE (suivis d'autres tables) */
#define SPIN_MULT_Y     0x80096528u   /* s32 : multiplicateur du virage avec KEY_CARVE */
#define JUMP_VOICES     0x8009806Cu   /* s16[3] : voix au départ d'un saut */
#define TRICK_LINKS     0x80097FE8u   /* (s16 figure, s16 figure qui peut l'enchaîner), fini par 0 */
#define RACE_FLAGS      0x8009FDFCu   /* u32 : drapeaux d'état de la course */
#define RACE_VAR_3FD0   0x800A0050u   /* (nom repris de FREE) */
#define RACE_VAR_4030   0x800A0130u
#define R_GATES         3246          /* s16 : portes passées dans l'ordre (1 -> 2 -> 3 -> 4) */

/* variables locales de bp_playerAirControl (dans le code d'origine : registres s1..s7, fp et cadre de pile) */
typedef struct {
    u32 r, trig, ext, stats, jump;    /* rider, r + 1844, r + 484, r + 1756, r + 2124 */
    u32 arg1, arg2;
    u32 pad, prev;                    /* boutons tenus, boutons de l'image précédente */
    u32 cam, board;                   /* r + 1752, r + 3120 */
    s16 dir; u16 human, voice;        /* +18710, +18711, jeu de voix du joueur */
    s32 anim, anim_q, anim_r;         /* animation (ramenée sous 44), (anim - 38) / 2 et reste */
    s32 speed;                        /* +18672 à l'entrée */
    s32 slot;                         /* +3142 */
    s32 trick;                        /* figure lue aux boutons */
    s32 crashed;                      /* -1 : chute posée par cette image */
    s32 spin_x, spin_y;               /* +1824, +1828 : durée de l'appui à droite (> 0) ou à gauche (< 0) */
    s32 blend, anim_speed;            /* mode et vitesse de l'animation à poser */
    u16 save_ax;                      /* angle x gardé */
    s32 turn;                         /* virage de l'image, puis cap */
    s32 dang;                         /* écart d'angle */
    s32 anim_id;                      /* animation choisie */
    s32 zone30;                       /* -1 : zone A 30 */
    s32 slope_f, slope_s;             /* pentes avant et de côté */
} Air;

static u32 key(u32 k) { return rd16(KEYMAP + k); }
static u32 pressed(const Air *a, u32 k) { return (a->pad ^ a->prev) & a->pad & key(k); }
static s32 sign12(s32 v) { return (s32)((u32)v << 20) >> 20; }
static s32 iabs32(s32 v) { return v < 0 ? -v : v; }
/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }
static s32 mul(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }

/* chute : genre kind, sous-genre sub (si aucune n'est en cours), vitesse gardée, chutes comptées ; son 7 */
static void crash_start(u32 r, u32 kind, u32 sub) {
    if (rd32(r + 1848) == 0) {
        wr32(r + 1848, kind);
        wr32(r + 1844, sub);
        wr32(r + 18676, rd32(r + 18672));
        if (rds16(r + 18704) != 0 && rds16(rd32(r + 1752)) != 3) wr16(r + 3278, (u16)(rd16(r + 3278) + 1));
    }
    if (rd8(r + 18711) != 0) CALL2(CMDQ_ADD, 7, rd8(r + 18711));
}

/* vitesse (x, y, z et horizontale) ramenée à 35 % */
static void speed_cut(u32 r) {
    for (u32 o = 18656; o <= 18672; o += o == 18664 ? 8 : 4) wr32(r + o, (u32)(mul(rds32(r + o), 35) / 100));
}

/* entrée : variables locales, rotation, figure lue aux boutons */
static void air_begin(Air *a) {
    u32 r = a->r;
    a->save_ax = rd16(r + 472);
    a->slot = rds16(r + 3142);
    a->spin_x = rds32(r + 1824);
    a->dir = rds8(r + 18710);
    a->spin_y = rds32(r + 1828);
    a->zone30 = rds16(r + 1840) == 30 ? -1 : 0;
    a->cam = rd32(r + 1752);
    a->board = rd32(r + 3120);
    a->human = rd8(r + 18711);
    a->voice = rd8(rd32(r + 18712) + 3);
    a->speed = rds32(r + 18672);
    a->pad = rd32(r + 40);
    a->prev = rd32(r + 128);
    a->crashed = 0; a->blend = 1; a->anim_speed = 0; a->turn = 0; a->dang = 0; a->anim_id = 36;
    u16 gates = rd16(r + R_GATES), grab = rd16(r + 18686);
    wr32(r + 64, 0);
    wr16(r + 18616, 0);
    wr16(r + 3248, gates);                          /* état des portes et du grab de l'image précédente */
    wr16(r + 18688, grab);
    wr32(a->trig + 8, rd32(a->trig + 4));
    wr16(r + 472, 0); wr16(r + 476, 0);
    CALL1(BP_SET_ROTATION, r + 472);
    s32 an = rds32(a->ext + 1248);
    if (an >= 44) an -= 42;
    a->anim = an;
    a->anim_q = (an - 38) / 2;
    a->anim_r = (an - 38) % 2;
    a->trick = (s32)CALL2(BP_READ_TRICKS, r, (u32)(s32)rds16(r + 4 * (u32)a->slot + 3130));
    wr16(r + 1984, (u32)(s32)rds16(r + 3148) != rd32(r + 3152) ? 0xFFFF : 0);
}

/* commande avant / arrière (+3156 : durée de l'appui, signée) */
static void air_pitch_input(Air *a) {
    u32 r = a->r, st = rd16(r + 26);
    if ((a->pad & key(KEY_CARVE)) || st == 1 || st == 2) { wr32(r + 3156, 0); return; }
    if (rds16(r + 62) != 0) return;
    s32 v = rds32(r + 3156);
    if (a->pad & key(KEY_UP)) wr32(r + 3156, (u32)(v < 0 ? 1 : v + 1));
    else if (a->pad & key(KEY_DOWN)) wr32(r + 3156, (u32)(v > 0 ? -1 : v - 1));
    else wr32(r + 3156, 0);
}

/* poussées du saut (sauf zone A 30 ou trop vite) */
static void jump_push(Air *a) {
    if (a->zone30 == 0 && a->speed <= 0x8FC8) { CALL2(BP_JUMP_PUSH, a->r, 0); CALL2(BP_JUMP_PUSH, a->r, 0); }
}

/* état du saut (+26) : élan tenu, départ */
static void air_jump_state(Air *a) {
    u32 r = a->r, trig = a->trig;
    s16 st = rds16(r + 26);
    if (st == 2 && rd32(trig + 32) != 0 && !(a->pad & key(KEY_JUMP))) {
        wr16(r + 26, 3); wr16(r + 28, 0);
        st = rds16(r + 26);
    }
    switch (st) {
    case 2: {                                       /* élan : dure tant que le bouton est tenu */
        u32 v = rd32(trig + 32);
        if (v == 0) wr16(r + 26, 0);
        else if (a->pad & key(KEY_JUMP)) wr32(trig + 32, v + 1);
        else { wr16(r + 26, 3); wr16(r + 28, 0); }
        break;
    }
    case 3:                                         /* départ du saut */
        if (rds16(r + 150) != 0) break;
        jump_push(a);
        if (rds16(r + 28) == 0) {
            CALL2(BP_JUMP_START, r, 0);
            wr16(r + 28, 0xFFFF);
            if (a->dir <= 0) CALL2(CMDQ_ADD, 3, a->human);
        }
        wr16(r + 62, 2);
        if (rd32(trig + 20) != 0 || rd32(trig + 16) != 0) {
            s32 k = (s32)CALL0(RAND) % 3;
            s16 n = rds16(JUMP_VOICES + 2 * (u32)k);
            if (a->dir == 0 && a->human != 0) CALL2(BP_SAY, (u32)(s32)n, a->voice);
        }
        break;
    case 4:                                         /* petit saut */
        jump_push(a);
        CALL2(BP_JUMP_START, r, 1);
        wr16(r + 62, 1);
        wr16(r + 26, 0);
        if (a->dir <= 0) CALL2(CMDQ_ADD, 3, a->human);
        break;
    default: break;
    }
}

/* pesanteur, vitesse limitée, fin de grab trop penché (chute), pas du rider, commandes analogiques */
static void air_move(Air *a) {
    u32 r = a->r;
    CALL1(BP_APPLY_GRAVITY, r);
    u32 half = 0;
    if (rd32(a->stats + 64) != 0) half = rds16(r + 1984) != 0 ? (u32)-1 : 0;
    wr32(SP + 16, a->arg1); wr32(SP + 20, a->arg2);
    CALL4(BP_LIMIT_SPEED, r, (u32)(s32)rds16(r + 62), half, (a->pad ^ a->prev) & key(KEY_JUMP));
    if (rds16(r + 62) == 0 && rds16(r + 18686) == 3) {
        s32 deg = (s32)((u32)(s32)rds16(r + 18692) << 12) / 360;
        if (iabs32(deg) >= 854) {
            CALL2(BP_RIDER_NUDGE, r, 0);
            wr16(r + 18686, 0);
            crash_start(r, 3, 0);
        }
    }
    CALL1(BP_RIDER_STEP_RAIL, r);
    CALL2(BP_RIDER_AXES, r, 0);
}

/* rotation tenue pendant l'élan : compteur c augmenté (sens +1) ou diminué tant que la commande k reste tenue (et
 * que la vitesse dépasse le seuil), remis à zéro quand elle est lâchée */
static void spin_hold(Air *a, u32 c, u32 k, s32 sense) {
    u32 m = key(k);
    if ((a->pad & m) && (a->prev & m)) {
        if (rds32(a->stats + 40) < a->speed) wr32(c, rd32(c) + (u32)sense);
    } else {
        s32 v = rds32(c);
        if (sense > 0 ? v > 0 : v < 0) wr32(c, 0);
    }
}
static void air_spin_keys(Air *a) {
    if (rds16(a->r + 26) != 2 || !(a->pad & key(KEY_JUMP))) return;
    spin_hold(a, a->trig + 20, KEY_RIGHT, 1);
    spin_hold(a, a->trig + 20, KEY_LEFT, -1);
    spin_hold(a, a->trig + 16, KEY_UP, 1);
    spin_hold(a, a->trig + 16, KEY_DOWN, -1);
}

/* virage maximal selon la vitesse (KEY_CARVE lâché) */
static s32 turn_limit(Air *a) {
    s32 hi = rds32(a->stats + 40);
    if (a->speed < hi) return 136;
    s32 lo = rds32(a->stats + 36);
    if (a->speed >= lo) return rds32(a->stats + 44);
    s32 base = rds32(a->stats + 44);
    s32 k = 136 - base;
    if (k < 0) k = 0;
    k = mul(k, (lo - a->speed) >> 6);
    return sdiv(k, (lo - hi) >> 6) + base;
}

/* virage au sol par la croix (rider qui ne chute pas) */
static void air_turn_input(Air *a) {
    u32 r = a->r;
    if (a->pad & key(KEY_CARVE)) {
        if ((a->spin_x > 0 && (a->pad & key(KEY_RIGHT))) || (a->spin_x < 0 && (a->pad & key(KEY_LEFT))))
            a->anim_speed = 6;
        a->spin_x = 0;
        if (rds16(r + 3124) >= 0 && (a->pad & key(KEY_RIGHT)) && !(a->prev & key(KEY_LEFT))) {
            if (a->spin_y > 0) {
                s32 t = mul(a->spin_y, rds32(SPIN_MULT_Y));
                a->turn = t < 137 ? t : 136;
            }
            a->spin_y++;
        } else if (a->spin_y > 0) a->spin_y = 0;
        if (rds16(r + 3124) <= 0 && (a->pad & key(KEY_LEFT)) && !(a->prev & key(KEY_RIGHT))) {
            if (a->spin_y < 0) {
                s32 t = mul(a->spin_y, rds32(SPIN_MULT_Y));
                a->turn = t < -136 ? -136 : t;
            }
            a->spin_y--;
        } else if (a->spin_y < 0) a->spin_y = 0;
    } else {
        if ((a->spin_y > 0 && (a->pad & key(KEY_RIGHT))) || (a->spin_y < 0 && (a->pad & key(KEY_LEFT))))
            a->anim_speed = 6;
        a->spin_y = 0;
        if (rds16(r + 3124) >= 0 && (a->pad & key(KEY_RIGHT)) && !(a->prev & key(KEY_LEFT))) {
            if (a->spin_x > 0) {
                s32 t = mul(a->spin_x, rds32(SPIN_MULT_X));
                s32 lim = turn_limit(a);
                a->turn = lim < t ? lim : t;
            }
            a->spin_x++;
        } else if (a->spin_x > 0) a->spin_x = 0;
        if (rds16(r + 3124) <= 0 && (a->pad & key(KEY_LEFT)) && !(a->prev & key(KEY_RIGHT))) {
            if (a->spin_x < 0) {
                s32 t = mul(a->spin_x, rds32(SPIN_MULT_X));
                s32 lim = -turn_limit(a);
                a->turn = t < lim ? lim : t;
            }
            a->spin_x--;
        } else if (a->spin_x < 0) a->spin_x = 0;
    }
}

/* racine carrée signée */
static s32 ssqrt(s32 v) { return v >= 0 ? (s32)CALL1(SQUARE_ROOT0, (u32)v) : -(s32)CALL1(SQUARE_ROOT0, (u32)-v); }

/* virage et rotations : au sol, virage renforcé par la pente de côté ; en l'air, rotations de côté (+20) et avant
 * (+16) accumulées dans +1956 / +1960 */
static void air_turn(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rds16(r + 62) == 0) {
        s32 side = rds32(r + 36);
        if (rds16(r + 3148) == 0) side = -side;
        if ((side < 0 && a->turn < 0) || (side > 0 && a->turn > 0)) {
            s32 m = iabs32(side);
            if (m >= 513) m = 512;
            a->turn += mul(a->turn, m) >> 9;
        }
        if (rds32(r + 3156) < 0) a->turn >>= 2;
    } else {
        s32 v = rds32(trig + 20);
        if (v != 0) {
            s32 t = mul(v, 35) / 25;
            if ((u32)(t + 100) >= 201) t = ssqrt(t);
            else t /= 10;
            s32 p = mul(t, rds32(a->board + 4));
            t = (p < 0 ? p + 4095 : p) >> 12;
            a->turn += rds16(r + 3240) != 0 ? t * 12 : t * 28;
            v = rds32(trig + 20);
            if (v > 0 && a->turn < 0) a->turn = 1;
            else if (v <= 0 && a->turn > 0) a->turn = -1;
            s32 acc = (s32)(rd32(r + 1956) + (u32)a->turn);
            wr32(r + 1956, (u32)acc);
            wr32(trig + 28, (u32)((acc + 512) >> 11));
        }
    }
    if (rds16(r + 18686) == 0) wr16(r + 474, (u16)(rd16(r + 474) + (u32)a->turn));
    if (rds16(r + 62) != 0) {
        s32 v = rds32(trig + 16);
        if (v != 0) {
            s32 t = ssqrt(mul(v, 33) / 25);
            s16 rev = rds16(r + 3148);
            if (rev != 0) t = -t;
            s32 p = mul(t * 12, rds32(a->board + 4));
            a->dang = (p < 0 ? p + 4095 : p) >> 12;
            s32 acc = rds32(r + 1960);
            acc = rev != 0 ? acc - a->dang : acc + a->dang;
            wr32(r + 1960, (u32)acc);
            wr32(trig + 24, (u32)(acc >= 0 ? (acc + 1024) >> 12 : -((-(acc - 1024)) >> 12)));
        }
        wr16(r + 3240, (u16)(rd16(r + 3240) + (u32)a->dang));
    }
    wr16(r + 3240, (u16)sign12(rds16(r + 3240)));
    if (rds16(r + 62) == 0 && rds16(r + 18686) == 0) {
        if (a->pad & key(KEY_CARVE)) CALL3(BP_STEER_VELOCITY, r, rd32(a->stats + 52), rd32(a->stats + 56));
        else CALL3(BP_STEER_VELOCITY, r, rd32(a->stats + 44), rd32(a->stats + 48));
    }
}

/* virage interdit (chute, élan, grab…) : la vitesse suit le cap ; délai +44 */
static void air_no_turn(Air *a) {
    u32 r = a->r;
    a->spin_x = 0; a->spin_y = 0;
    if (rds16(r + 62) != 0) return;
    u32 fwd = (a->pad & key(KEY_CARVE)) ? CALL3(BP_STEER_VELOCITY, r, rd32(a->stats + 52), rd32(a->stats + 56))
                                         : CALL3(BP_STEER_VELOCITY, r, rd32(a->stats + 44), rd32(a->stats + 48));
    if ((rds16(r + 3148) != 0) == (fwd != 0)) wr16(a->trig + 44, (u16)(rd16(a->trig + 44) - 1));
    else wr16(a->trig + 44, 15);
}

/* inclinaison (+3124) par la croix, bornée par la planche */
static void air_lean(Air *a) {
    u32 r = a->r;
    s32 lean = rds16(r + 3124);
    if ((a->pad & key(KEY_LEFT)) && lean <= 0) lean--;
    else if (a->pad & key(KEY_RIGHT)) lean++;
    else if (lean != 0) lean += lean > 0 ? -1 : 1;
    s32 lim = rds16(a->board + 12);
    if (lim < lean) lean = lim;
    else if (lean < -lim) lean = -lim;
    wr16(r + 3124, (u16)lean);
}

/* échantillon commentant un saut noté selon sa note (5 sous 600, puis un de plus par centaine, 9 dès 900) */
static s32 jump_comment(s32 score) {
    if (score < 600) return 5;
    if (score < 700) return 6;
    if (score < 800) return 7;
    if (score < 900) return 8;
    return 9;
}

/* réception (contact avec le sol) : chute si la figure n'est pas finie, si le rider tourne trop ou si la planche
 * est en travers ; note du saut ; fin des rotations */
static void ground_land(Air *a) {
    u32 r = a->r, trig = a->trig, jump = a->jump;
    if (rd32(a->ext + 1256) != 3 && (u32)(a->anim - 23) < 13) {     /* figure pas finie */
        wr16(r + 474, (u16)a->turn);
        wr32(r + 2068, 60);
        if (a->crashed == 0) { crash_start(r, 3, 0); a->crashed = -1; }
    }
    s32 sp = rds32(r + 18672);
    if (rds16(r + 3126) >= 31 && rds32(a->stats + 40) < sp) {        /* long saut, rapide */
        s32 m = iabs32(a->dang);
        if (m >= 1025) m = 2048 - m;
        m += rds16(a->board + 8);
        if (m >= rds32(a->stats + 60)) {                            /* reçu de travers */
            wr32(r + 2068, 60);
            if (a->crashed == 0) { crash_start(r, 3, 0); a->crashed = -1; }
            wr16(r + 474, (u16)a->turn);
            speed_cut(r);
        }
        wr16(r + 3128, 0);
    } else wr16(r + 3128, 0xFFFF);
    if (rds16(trig + 12) != 0 || (u16)(rd16(r + 3240) + 1024) >= 2049) {   /* bascule, ou planche à l'envers */
        wr32(r + 2068, 60);
        if (a->crashed == 0) {
            s16 tip = rds16(trig + 12);
            if (tip != 0) crash_start(r, 1, tip > 0 ? 2 : 1);
            else crash_start(r, 3, 0);
            a->crashed = -1;
        }
        wr16(r + 474, (u16)a->turn);
        speed_cut(r);
    }
    wr32(jump + 20, CALL2(BP_JUMP_SCORE, r, jump));
    if (rd32(r + 2180) != 0) {
        s32 say = -1;                                               /* commentaire selon la note */
        if (rd32(trig + 4) != 0) wr32(r + 2012, (u32)-1);
        else if (rd8(jump + 4) != 0 || rds16(jump + 10) != 0 || rds16(jump + 12) != 0) {
            say = jump_comment(rds32(jump + 20));
            wr32(r + 2012, 1);
        } else { say = 10; wr32(r + 2012, 0); wr32(jump + 20, 0); wr16(jump + 38, 0); }
        (void)say;                                                  /* BP ne joue pas ce commentaire */
        wr32(r + 1968, 90);
        wr16(r + 1972, 0xFC00);
        s16 n = rds16(r + 2178);
        if (n < rds16(r + 2176) && rd32(r + 2120) != 0) {
            if (a->dir >= 0) {                                       /* saut noté dans la table */
                u32 dst = rd32(r + 2120) + 52 * (u32)(s32)n;
                for (u32 k = 0; k < 52; k += 4) wr32(dst + k, rd32(jump + k));
                wr16(trig + 56, (u16)(rd16(trig + 56) + rd32(jump + 20)));
            }
            wr16(r + 2178, (u16)(rd16(r + 2178) + 1));
            wr32(r + 2008, 0); wr32(r + 2060, 0);
        }
        wr32(r + 2180, 0);
    }
    wr16(r + 1986, 0);
    wr32(trig + 32, 0); wr32(trig + 20, 0); wr32(trig + 16, 0);
    wr16(r + 3240, 0);
    wr32(r + 1956, 0); wr32(r + 1960, 0);
    wr16(r + 26, 0);
    wr16(trig + 42, 0xFFFF); wr16(trig + 40, 0xFFFF);
    for (u32 i = 0; i < 2; i++)
        for (u32 j = 0; j < 2; j++) wr16(r + 1918 + 24 * i + 12 * j, 0);
    wr16(r + 18684, 0);
    if (rds16(r + 150) == 2) wr32(a->cam + 400, 30);
    wr16(r + 1838, (u16)CALL2(BP_RIDER_STATS, a->stats, (u32)(s32)rds16(r + 1836)));
    s32 vol = rds16(r + 3126) * 4 + 48;
    if (vol >= 256) vol = 255;
    if (a->dir <= 0 && a->human != 0) CALL2(CMDQ_ADD, rd32(a->stats + 76), (u32)vol);
}

/* au sol : figures et temps en l'air remis à zéro */
static void ground_reset(Air *a) {
    u32 r = a->r;
    if (rd32(r + 18608) != 0 && rd32(r + 328) == 0) wr16(r + 18616, 0xFFFF);
    a->slot = 0;
    wr32(r + 2056, 0);
    wr16(r + 3126, 0);
    wr16(r + 3144, 0);
    for (u32 i = 0; i < 2; i++) { wr16(r + 3130 + 4 * i, 0); wr16(r + 3132 + 4 * i, 0); wr16(r + 3138 + 2 * i, 0); }
    wr16(r + 3244, rd16(r + 474));
}

/* au sol : saut demandé, rider à rebours (le sens s'inverse), réception d'un saut */
static void air_ground(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rds16(r + 18706) == 0 && pressed(a, KEY_JUMP)) wr16(r + 26, 1);
    if ((u32)(a->dang + 1024) < 2049) wr16(trig + 44, 15);
    else if (rds16(r + 150) == 0) wr16(trig + 44, (u16)(rd16(trig + 44) - 1));
    else if (rd32(trig) != 4) {
        wr16(r + 3148, rds16(r + 3148) == 0 ? 42 : 0);
        a->turn -= 2048;
        wr16(r + 1984, (u16)~rd16(r + 1984));
    }
    if (rds16(trig + 44) <= 0 && rds32(a->stats + 40) / 2 < a->speed && rd32(a->ext + 1256) != 3) {
        wr16(r + 3148, rds16(r + 3148) == 0 ? 42 : 0);
        wr32(a->ext + 1256, 1);
    }
    if (rds16(r + 150) != 0 && rds16(r + 62) == 0) ground_land(a);
    ground_reset(a);
}

/* tours demandés pendant l'élan : au moins 25 (en valeur absolue), et nombre de tours + 1 (-1 : aucun) */
static void spin_count(u32 c, u32 turns) {
    s32 v = rds32(c);
    if (v > 0) { if (v < 25) v = 25; }
    else if (v >= -24) v = -25;
    wr32(c, (u32)v);
    s32 m = iabs32(v);
    wr16(turns, (u16)(m != 0 ? m / 10 + 1 : -1));
}

/* en l'air : décollage (rotations demandées, nouveau saut), temps en l'air */
static void air_airborne(Air *a) {
    u32 r = a->r, trig = a->trig, jump = a->jump;
    if (rds16(r + 150) == 0) {
        wr16(r + 1974, 60); wr16(r + 1976, 1024); wr16(r + 1988, 0);
        wr32(trig + 28, 0); wr32(trig + 24, 0); wr32(trig + 36, 0);
        s16 spun = 0;
        if (rds16(r + 1918) != 0 || rds16(r + 1930) != 0) { spin_count(trig + 20, trig + 42); spun = -1; }
        if (rds16(r + 1942) != 0 || rds16(r + 1954) != 0) { spin_count(trig + 16, trig + 40); spun = -1; }
        wr32(a->ext + 1256, 1);
        if (rds16(r + 18706) == 0) { wr16(r + 26, 3); wr16(r + 28, 0xFFFF); }
        /* nouveau saut */
        wr8(jump + 4, 0); wr8(jump + 5, 0); wr8(jump + 3, 0); wr8(jump + 6, 0);
        wr8(jump + 2, 0); wr8(jump + 7, 0); wr8(jump + 8, 0);
        wr16(jump + 10, 0); wr16(jump + 12, 0); wr16(jump + 14, 0); wr16(jump + 16, 0);
        wr32(jump + 20, 0);
        wr16(jump + 28, 0xFFFF); wr16(jump + 30, 0xFFFF);
        wr16(jump + 32, 0); wr16(jump + 34, 0); wr16(jump + 48, 0);
        wr16(jump + 36, (u16)spun);
        wr16(jump + 38, 0xFFFF);
        wr32(jump + 24, (u32)a->speed);
        wr32(jump + 40, rd32(r + 44));
        wr32(jump + 44, rd32(r + 52));
        wr8(jump + 1, (u32)(s32)rds16(r + 3148) != rd32(r + 3152) ? 0x28 : 0);
    }
    if (a->dir < 0 && rd32(r + 2180) != 0) {
        s16 n = rds16(r + 2178);
        if (n < rds16(r + 2176) && rd32(r + 2120) != 0) {
            wr16(r + 2178, (u16)(n + 1));
            wr32(r + 2008, 0); wr32(r + 2060, 0);
        }
        wr32(r + 2180, 0);
    }
    if (rds16(r + 26) != 3) wr16(r + 26, 0);
    if (a->anim == 6) { wr16(trig + 42, 0xFFFF); wr16(trig + 40, 0xFFFF); }
    wr32(r + 2056, (u32)-1);
    if (rds16(r + 18686) == 0) wr16(r + 3126, (u16)(rd16(r + 3126) + 1));
}

/* animation de rotation selon les rotations demandées (+20 de côté, +16 avant) */
static void spin_anim(Air *a, int keep_blend) {
    u32 trig = a->trig;
    s32 v = rds32(trig + 20);
    if (v != 0 && rds16(trig + 42) >= 0) {
        a->anim_id = v > 0 ? 17 : 16;
        if (!keep_blend) { a->blend = rds32(a->ext + 1256); if (a->blend == 0 || a->blend == 2) a->blend = 1; }
    }
    v = rds32(trig + 16);
    if (v != 0 && rds16(trig + 40) >= 0) {
        a->anim_id = v > 0 ? 18 : 19;
        if (!keep_blend) { a->blend = rds32(a->ext + 1256); if (a->blend == 0 || a->blend == 2) a->blend = 1; }
    }
}

/* chute en cours : animation selon le genre (+1844), voix */
static void anim_crash(Air *a) {
    u32 r = a->r, trig = a->trig;
    int talk = a->dir == 0 && a->human != 0;
    switch (rd32(trig)) {
    case 1:
        a->anim_id = 10;
        if (talk && a->anim == 10 && rd32(a->ext + 1252) == 20) CALL2(BP_SAY, 34, a->voice);
        break;
    case 2:
        a->anim_id = 11;
        if (talk && a->anim == 11 && rd32(a->ext + 1252) == 20) CALL2(BP_SAY, 34, a->voice);
        break;
    case 3: case 4:
        if (rds16(r + 62) == 0 && rd32(trig + 4) == 1) {
            a->anim_id = 15;
            if (talk && rd32(a->ext + 1252) == 1) CALL2(BP_SAY, 37, a->voice);
        } else a->anim_id = rd32(trig) == 3 ? 9 : 14;
        break;
    default:
        if (rds16(r + 62) == 0 && rd32(trig + 4) == 1) a->anim_id = 8;
        else { a->anim_id = 7; a->blend = 2; }
        break;
    }
    wr32(trig + 32, 0); wr32(trig + 20, 0); wr32(trig + 16, 0);
    wr16(trig + 12, 0); wr16(trig + 14, 0);
}

/* bascule (+12) : se rattraper par la croix, sinon chute à la fin du délai */
static void anim_tip(Air *a, s16 tip) {
    u32 r = a->r, trig = a->trig;
    if (pressed(a, tip > 0 ? KEY_LEFT : KEY_RIGHT)) {           /* rattrapé */
        wr16(trig + 12, 0); wr16(trig + 14, 0);
        if (rds16(r + 62) == 0) return;
        if (rds16(r + 4 * (u32)a->slot + 3130) != 0) { a->anim_id = 6; wr16(r + 3146, 0); wr16(r + 3144, 1); }
        return;
    }
    s16 t = (s16)(tip > 0 ? tip - 1 : tip + 1);
    wr16(trig + 12, (u16)t);
    if (t != 0) { a->anim_id = tip > 0 ? 13 : 12; return; }
    wr32(r + 2068, 60);
    a->anim_id = tip > 0 ? 11 : 10;
    if (a->crashed != 0) return;
    crash_start(r, 1, tip > 0 ? 2 : 1);
}

/* cherche dans TRICK_LINKS l'enchaînement de prev vers trick (la recherche s'arrête à la première entrée dont la
 * seconde figure est trick) */
static int trick_link(s32 prev, s32 trick) {
    for (u32 i = 0; ; i += 4) {
        if (rds16(TRICK_LINKS + i + 2) == trick) return rds16(TRICK_LINKS + i) == prev;
        if (rds16(TRICK_LINKS + i + 4) == 0) return 0;
    }
}

/* figure lue aux boutons pendant le saut : enchaînement de la première, seconde figure (et son enchaînement) */
static void anim_trick_input(Air *a, s16 cur) {
    u32 r = a->r, e = r + 4 * (u32)a->slot;
    int talk = a->dir == 0 && a->human != 0;
    if (a->trick == 0 || rds16(r + 3144) != 0) return;
    if (rds16(e + 3132) == 0 && rds16(TRICK_LINKS) != 0 && trick_link(cur, a->trick)) {
        wr16(e + 3132, (u16)a->trick);
        if (talk) CALL2(BP_SAY, (u32)((s32)CALL0(RAND) % 2 + 32), a->voice);
        return;
    }
    if (a->slot != 0) return;
    if (a->trick == rds16(r + 3130) || a->trick == rds16(r + 3132)) return;
    s16 b = rds16(r + 3134);
    if (b == 0) {
        wr16(r + 3134, (u16)a->trick);
        if (talk) CALL2(BP_SAY, (u32)((s32)CALL0(RAND) % 3 + 29), a->voice);
    } else if (rds16(r + 3136) == 0 && rds16(TRICK_LINKS) != 0 && trick_link(b, a->trick)) {
        wr16(r + 3136, (u16)a->trick);
        if (talk) CALL2(BP_SAY, (u32)((s32)CALL0(RAND) % 2 + 32), a->voice);
    }
}

/* figures du saut : animation de la figure en cours, passage à la suivante quand elle est finie */
static void anim_tricks(Air *a) {
    u32 r = a->r, trig = a->trig;
    u32 e = r + 4 * (u32)a->slot;
    s16 cur = rds16(e + 3130);
    if (cur == 0) {
        if (a->trick != 0) {                                    /* première figure */
            a->anim_id = a->trick;
            wr16(e + 3130, (u16)a->trick);
            wr16(r + 3146, 0xFFFF);
            if (a->dir == 0 && a->human != 0)
                CALL2(BP_SAY, (u32)((s32)CALL0(RAND) % 3 + 29), a->voice);
            return;
        }
        a->anim_id = 6;
        spin_anim(a, 0);
        return;
    }
    if (rds16(r + 3146) != 0) {                                 /* figure tenue */
        if (a->trick != cur) wr16(r + 3146, 0);
        a->anim_id = rds32(a->ext + 1244);
        if (a->anim_id < 0) wr32(trig + 36, rd32(trig + 36) + 1);
        return;
    }
    anim_trick_input(a, cur);
    u32 place = r + 2 * (u32)a->slot + 3138;
    s32 i = rds16(place);
    if (a->anim == rds16(e + 2 * (u32)i + 3130) && rds32(a->ext + 1244) == -1) {   /* figure finie */
        if (rds16(r + 3144) == 0) {
            if (i == 0 && rds16(e + 3132) != 0) { wr16(place, 1); wr32(trig + 36, 0); }
            else if (a->slot == 0 && rds16(r + 3134) != 0) { a->slot = 1; wr16(r + 3138, 0); wr32(trig + 36, 0); }
            else if (a->trick != rds16(e + 2 * (u32)i + 3130)) wr16(r + 3144, 1);
        } else if (i != 0) wr16(place, 0);
        else wr16(r + 3144, (u16)(rd16(r + 3144) + 1));
    }
    if (rds16(r + 3144) == 0 && rds32(a->ext + 1244) < 0) wr32(trig + 36, rd32(trig + 36) + 1);
    if (rd32(a->ext + 1256) == 3 && a->anim == 24 && rd32(a->ext + 1252) == 4) wr16(r + 3144, 2);
    s16 f = rds16(r + 3144);
    if (f == 0 || f == 1) {
        if (f == 1) a->blend = 3;
        u32 e2 = r + 4 * (u32)a->slot;
        a->anim_id = rds16(e2 + 2 * (u32)(s32)rds16(r + 2 * (u32)a->slot + 3138) + 3130);
    } else { a->anim_id = 6; wr16(r + 1986, 0); }
}

/* au sol, sans bascule : glisse, virage, freinage, grab demandé */
static void anim_ground(Air *a) {
    u32 r = a->r;
    if (rds16(r + 150) != 0) { a->anim_id = 2; return; }
    if (a->anim != 2 || rds16(r + 3128) != 0) {
        if (a->spin_x != 0) { a->anim_id = 40 + (a->spin_x >= 0); return; }
        if (a->spin_y != 0) { a->anim_id = 38 + (a->spin_y >= 0); return; }
    }
    if (a->anim == 2) { a->anim_id = 2 + (rds32(a->ext + 1244) == -1); return; }
    if (a->anim == 3 && rds32(a->ext + 1244) != -1) { a->anim_id = 3; return; }
    s32 p = rds32(r + 3156);
    if (p != 0) { a->anim_id = p > 0 ? 42 : 43; a->blend = 1; return; }
    if (a->anim_r >= 0 && a->anim_q >= 0) {                     /* animations 38 et suivantes en cours */
        if (rds32(a->ext + 1244) == -1 && (rd32(a->ext + 1256) == 3 || a->anim == 3)) return;
        a->anim_id = a->anim; a->blend = 3;
        return;
    }
    u32 g = rd16(r + 18686);
    if (g == 1 || g == 2) return;
    switch (rds16(r + 18706)) {                                 /* grab demandé */
    case 0: case 3: case 4:
        if (pressed(a, KEY_GRAB_A) && rds16(r + 18706) != 4) wr16(r + 18706, 1);
        if (pressed(a, KEY_GRAB_B) && rds16(r + 18706) != 3) wr16(r + 18706, 2);
        break;
    case 1:
        if (pressed(a, KEY_GRAB_B)) wr16(r + 18706, 3);
        break;
    default:
        if (pressed(a, KEY_GRAB_A)) wr16(r + 18706, 4);
        break;
    }
}

/* choix de l'animation du rider (a->anim_id, a->blend) */
static void air_anim_select(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rd32(trig + 4) != 0 || rds16(trig + 12) != 0) {
        wr16(r + 26, 0); wr32(trig + 32, 0); wr32(r + 1956, 0); wr32(r + 1960, 0);
    }
    s16 st = rds16(r + 26);
    if (st == 3 && rds16(r + 62) != 0 && a->trick != 0 && rd32(trig + 4) == 0 && rds16(trig + 12) == 0) {
        wr16(r + 26, rds16(r + 62) == 1 ? 4 : 5);
        st = rds16(r + 26);
    }
    switch (st) {
    case 1: a->anim_id = 4; break;
    case 2: a->anim_id = -1; break;
    case 3:
        a->anim_id = 5;
        spin_anim(a, 1);
        a->blend = rds32(a->ext + 1256);
        break;
    case 0: case 4: case 5: {
        if (rd32(trig + 4) != 0) { anim_crash(a); break; }
        s16 tip = rds16(trig + 12);
        if (tip != 0) anim_tip(a, tip);
        else if (rds16(r + 62) != 0) anim_tricks(a);
        else anim_ground(a);
        break;
    }
    default: break;
    }
}

/* chute qui commence : voix selon son genre (genre 5 et plus : jamais posé ; le code d'origine reprendrait alors
 * des registres de travail) */
static void crash_voice(Air *a) {
    u32 trig = a->trig;
    if (rd32(trig + 8) != 0 || rd32(trig + 4) == 0 || a->dir != 0 || a->human == 0) return;
    u32 k = rd32(trig);
    if (k >= 5) return;
    u32 n = k == 0 ? 34 : k <= 2 ? 0 : 36;                      /* cri du rider */
    u32 smp = k == 0 ? 24 : k <= 2 ? 25 : 14;                   /* échantillon de la voix 17 */
    if (n != 0) CALL2(BP_SAY, n, a->voice);
    CALL1(BP_PLAY_VOICE, smp);
}

/* grab possible (+18686 = 3) au sol : départ d'un grab par KEY_GRAB_A ou KEY_GRAB_B */
static void grab_start(Air *a) {
    u32 r = a->r, ext = a->ext;
    s32 grab = 0;
    if (pressed(a, KEY_GRAB_A)) {
        wr32(ext + 1248, 1);
        s16 st;
        if (rds16(r + 18694) == 0) {
            grab = 86; a->anim_id = 20; a->anim_speed = 8; a->blend = 1;
            wr16(r + 3148, 0);
            st = 1;
        } else {
            grab = 88; a->anim_id = 22; a->anim_speed = 0;
            wr16(r + 3148, 42);
            a->blend = 3;
            CALL4(BP_ANIM_SET, ext, 22, 1, rd32(ext + 524));
            wr32(ext + 1248, 22);
            st = 4;
        }
        wr16(r + 18706, (u16)st);
        wr16(r + 18686, 1);
    }
    if (pressed(a, KEY_GRAB_B)) {
        wr32(ext + 1248, 1);
        s16 st;
        if (rds16(r + 18694) == 0) {
            grab = 87; a->anim_id = 63; a->anim_speed = 8; a->blend = 1;
            wr16(r + 3148, 42);
            st = 2;
        } else {
            grab = 89; a->anim_id = 64; a->anim_speed = 0;
            wr16(r + 3148, 0);
            a->blend = 3;
            CALL4(BP_ANIM_SET, ext, 64, 1, rd32(ext + 692));
            wr32(ext + 1248, 64);
            st = 3;
        }
        wr16(r + 18706, (u16)st);
        wr16(r + 18686, 2);
    }
    if (grab != 0) {
        s32 h = rds16(r + 18690);
        if ((rds16(r + 18694) == 0) == (rds16(r + 3148) == 0)) h += 2048;
        wr16(r + 474, (u16)sign12(h));
    }
}

/* grab en cours : animation */
static void grab_anim(Air *a) {
    u32 r = a->r;
    s16 st = rds16(r + 18706);
    if (st == 0) return;
    if (st == 1) {
        a->anim_id = rds16(r + 18686) != 0 && rds16(r + 3148) != 0 ? 64 : 20;
        a->blend = 1;
    } else if (st == 2) {
        a->anim_id = rds16(r + 18686) != 0 && rds16(r + 3148) == 0 ? 22 : 21;
        a->blend = 1;
    } else {
        a->anim_id = rds32(a->ext + 1248);
        a->blend = 3;
    }
    a->slope_f = 0;
    CALL1(BP_GRAB_STEP, r);
}

/* animation choisie : réglages, sens, grab tenu au sol */
static void anim_adjust(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (a->anim_id == 6) a->blend = 2;
    else if (a->anim_id == 36) { a->blend = 2; a->anim_id = 36 + (rds32(a->stats + 36) < a->speed); }
    u32 g = rd16(r + 18686);
    if ((u32)(a->anim_id - 38) >= 4 && g != 1 && g != 2) a->anim_speed = 0;
    if ((u32)(a->anim_id - 2) < 42 && (a->blend != 3 || (a->anim_id != 22 && a->anim_id != 64)))
        a->anim_id += rds16(r + 3148);                      /* animations du sens inversé : + 42 */
    if (rds16(r + 26) != 0 || rds16(r + 62) != 0 || rds16(r + 18686) != 3 || rd32(trig + 4) != 0 ||
        rds16(trig + 12) != 0)
        return;
    /* grab possible, au sol : animation tenue selon le côté */
    if (rds16(r + 18694) == 0) {
        if (rds16(r + 18692) >= 0) { wr16(r + 3148, 42); a->anim_id = 86; }
        else { wr16(r + 3148, 0); a->anim_id = 87; }
    } else {
        if (rds16(r + 18692) >= 0) { wr16(r + 3148, 0); a->anim_id = 88; }
        else { wr16(r + 3148, 42); a->anim_id = 89; }
    }
    u32 k = rds16(r + 18692) >= 0 ? key(KEY_LEFT) : key(KEY_RIGHT);
    if ((a->pad & k) || rds16(r + 18696) == 0) {
        u32 mode = rd32(a->ext + 1256);
        s32 left = rds32(a->ext + 1244);
        if ((mode == 3 && left > 0) || (mode == 1 && left < 0)) a->blend = 3;
        else { a->blend = 1; wr16(r + 18696, 0xFFFF); }
        if (a->anim_id != rds32(a->ext + 1248)) { wr32(a->ext + 1244, (u32)-1); a->blend = 1; }
    } else a->blend = 0;
    a->anim_speed = 0;
}

/* fin d'un grab (animation finie) ou grab tenu jusqu'à la bonne image : nouveau cap */
static void grab_end(Air *a) {
    u32 r = a->r;
    s32 g = rds16(r + 18706);
    s32 n = a->anim_id;
    if (g == 0 || !((u32)(n - 20) < 2 || (u32)(n - 62) < 2 || n == 22 || n == 64)) { wr16(r + 18706, 0); return; }
    if (rds32(a->ext + 1244) == -1) {
        if ((u32)(g - 1) < 2 || n == 22 || n == 64) {
            wr16(r + 3148, rds16(r + 3148) == 0 ? 42 : 0);
            if ((u32)(g - 1) < 2) wr16(r + 474, (u16)sign12(rds16(r + 474) + 2048));
            if (rds16(r + 62) != 0) wr16(r + 3244, rd16(r + 474));
        }
        wr16(r + 18706, 0);
        wr16(r + 18686, 0);
        return;
    }
    u32 h = rd16(r + 18686);
    if ((h == 1 || h == 2) && rd32(a->ext + 1256) == 1 && rd32(a->ext + 1252) == 7) {
        s32 d = (n == 20 || n == 63) ? 1024 : (n == 22 || n == 64) ? -1024 : g;
        wr16(r + 18686, 3);
        wr16(r + 18706, 0);
        wr16(r + 18696, 0);
        wr16(r + 474, (u16)sign12(rds16(r + 18690) + d));
    }
}

/* fin : animation posée, matrices, chute qui se termine, état du saut, caméra, traînée, enregistrement des
 * boutons, historique des états */
static void air_finish(Air *a) {
    u32 r = a->r, trig = a->trig;
    CALL4(BP_ANIM_SET, a->ext, (u32)a->anim_id, (u32)a->blend, (u32)a->anim_speed);
    if (a->anim_id != -1 && a->blend != 0) wr32(a->ext + 1248, (u32)a->anim_id);
    /* angles x et z du rider : au sol, ceux de la pente (x : inclinaison du grab tenu, en degrés ramenés à 4096 par
     * tour), en l'air x gardé et z nul ; les matrices sont faites avec la moitié des angles */
    s16 ax = (s16)a->save_ax, az = 0;
    if (rds16(r + 62) == 0) {
        if (rds16(r + 18686) == 3) {
            s32 d = (s32)((u32)(s32)rds16(r + 18692) << 12) / 360;
            ax = (s16)(rds16(r + 18694) == 0 ? -d : d);
        } else ax = (s16)a->slope_f;
        az = (s16)a->slope_s;
    }
    wr16(r + 472, (u16)(ax / 2)); wr16(r + 476, (u16)(az / 2));
    CALL1(BP_RIDER_MATRICES, r);
    wr16(r + 472, (u16)ax); wr16(r + 476, (u16)az);
    grab_end(a);
    if (rds16(r + 62) == 0 && rds32(a->ext + 1244) == -1) {         /* chute : délai */
        s32 c = rds32(trig + 4);
        if (c != 0) {
            if (rd32(trig) == 3 && c >= 2) { if (rds32(r + 18672) < 14723) wr32(trig + 4, (u32)(c - 1)); }
            else wr32(trig + 4, rd32(trig + 4) - 1);
        }
    }
    s16 st = rds16(r + 26);
    if (st == 1) {                                                  /* accroupi */
        if (rds32(a->ext + 1244) == -1) { wr16(r + 26, 2); wr32(trig + 32, 1); }
        else if ((a->prev ^ a->pad) & a->prev & key(KEY_JUMP)) wr16(r + 26, 4);
    } else if (st == 3) {                                           /* en l'air */
        if (rds32(a->ext + 1244) == -1 && rds16(r + 18706) == 0) {
            if (rd32(a->ext + 1256) == 1 && a->anim != 5) {
                if (rds16(trig + 42) > 0) wr16(trig + 42, (u16)(rd16(trig + 42) - 1));
                if (rds16(trig + 40) > 0) wr16(trig + 40, (u16)(rd16(trig + 40) - 1));
                if (rds16(trig + 42) <= 0 && rds16(trig + 40) <= 0) wr32(a->ext + 1256, 3);
            } else wr16(r + 26, 5);
        }
    }
    if ((a->pad & key(KEY_DEBUG_A)) && (a->pad & key(KEY_DEBUG_B))) {
        wr32(RACE_FLAGS, 0); wr32(RACE_VAR_3FD0, 0); wr32(RACE_VAR_4030, 0);
    }
    CALL2(BP_CAMERA_PUSH, rd32(r + 1752), r + 44);
    wr32(r + 32, (u32)a->slope_f);
    wr32(r + 36, (u32)a->slope_s);
    wr16(r + 3142, (u16)a->slot);
    wr32(a->stats + 68, (u32)a->spin_x);
    wr32(a->stats + 72, (u32)a->spin_y);
    if (rds16(trig + 46) != 0) wr16(trig + 46, (u16)(rd16(trig + 46) - 1));
    s16 air = rds16(r + 62);
    wr32(SP + 16, (air == 0 || air < 0 || air >= 3) ? 1 : 0);
    CALL4(BP_PARTICLES_EMIT, rd32(r + 18700), rd32(r + 44) - rd32(r + 132), rd32(r + 48) - rd32(r + 136),
          rd32(r + 52) - rd32(r + 140));
    wr32(r + 3256, rd32(r + 3256) + 1);
    s32 n = rds32(r + 3252);
    if (n < 7500) { wr32(r + 3252, (u32)(n + 1)); wr16(r + 3608 + 2 * (u32)n, (u16)a->pad); }
    for (u32 k = 0; k < 88; k += 4) wr32(r + 216 + k, rd32(r + 128 + k));   /* états des deux images précédentes */
    for (u32 k = 0; k < 88; k += 4) wr32(r + 128 + k, rd32(r + 40 + k));
}

/* 0x800671A8 : commande du rider par le joueur, à chaque image : saut (élan, départ, réception), virages et
 * rotations, figures et grabs, chutes, choix de l'animation. Même code que sbc1_playerAirControl (sbc1_g2.c), sauf :
 * pas de délai +1906, commentaire de la note à la réception d'un saut noté, cris et échantillons de chute propres
 * à FREE, angles x / z des matrices (moitié de ceux de la pente au sol, inclinaison du grab tenu, z nul en l'air). */
static void bp_playerAirControl(u32 r, u32 arg1, u32 arg2) {
    SP -= 352;
    Air a = { 0 };
    a.r = r; a.trig = r + 1844; a.ext = r + 484; a.stats = r + 1756; a.jump = r + 2124;
    a.arg1 = arg1; a.arg2 = arg2;
    air_begin(&a);
    air_pitch_input(&a);
    air_jump_state(&a);
    air_move(&a);
    air_spin_keys(&a);
    u32 trig = a.trig;
    if (rd32(trig + 4) != 0 || (rds16(r + 3128) == 0 && a.anim == 2) || rds16(r + 26) == 2 ||
        rds16(r + 18706) != 0)
        air_no_turn(&a);
    else { air_turn_input(&a); air_turn(&a); }
    air_lean(&a);
    /* cap de la vitesse */
    s32 vx = rds32(r + 18656), vz = rds32(r + 18664);
    if (rds16(r + 3148) != 0) a.turn = (s32)CALL2(RATAN2, (u32)vx, (u32)vz);
    else a.turn = (s32)CALL2(RATAN2, 0u - (u32)vx, 0u - (u32)vz);
    a.dang = sign12(a.turn - rds16(r + 474));
    if (rds16(r + 62) == 0) air_ground(&a);
    else air_airborne(&a);
    air_anim_select(&a);
    crash_voice(&a);
    if ((u32)a.anim_id < 2) a.anim_id = 2;
    u32 slope = CALL1(BP_SLOPE_AVERAGE, r);
    a.slope_f = (s32)slope >> 16;
    a.slope_s = (s16)slope;
    if (rds16(r + 62) == 0 && rds16(r + 18686) == 3) grab_start(&a);
    grab_anim(&a);
    anim_adjust(&a);
    air_finish(&a);
    SP += 352;
}
static void bp_playerAirControl_(void) { bp_playerAirControl(A0, A1, A2); }

const GameFn game_bp_b[] = {
    { 0x8008FE74, 713, 0x5DE395D3, bp_sort_ft3_nl_, "bp_sort_ft3_nl", OUT_V0, 1931 },
    { 0x80091AEC, 708, 0x356FD8BF, bp_sort_gt3_,    "bp_sort_gt3",    OUT_V0, 4644 },
    { 0x800652F0, 3517, 0x1F514B04, bp_playerAirControl_, "bp_playerAirControl", 0, 15771 },
    { 0 } };
