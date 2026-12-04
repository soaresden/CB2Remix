/* Overlay de la course OMT (OMT.BIN, chargé à 0x8005AEA8) : tri des triangles des objets proches de la caméra
 * (texturés plats sans éclairage, ombrés texturés éclairés), avec découpe par le plan proche. Même code que
 * sbc1_sort_ft3_nl (sbc1_g3.c) et free_sort_gt3 (free_e.c), avec les adresses d'OMT. */
#include "../game.h"

#define CLIP_TRIANGLE_FT  0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) */
#define CLIP_TRIANGLE_GT  0x80023840u   /* même découpe avec UV et couleurs (v0..v2, uv0..uv2, rgb0..rgb2, tableau) ;
                                         * sommets rendus : +0 xyz, +16 z écran, +24 xy, +28 couleur, +32 UV */
#define TMD_DIV_GT3       0x80024B18u   /* triangles GT3 éclairés subdivisés (mêmes arguments + face de subdivision) */
#define SUBDIV_FT3_TOP    0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SUBDIV_GT3_TOP    0x80025190u   /* subdiv_gt3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SET_POLY_FT3      0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_FT4      0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define SET_POLY_GT3      0x80028E7Cu   /* libgpu SetPolyGT3(p) */
#define SET_POLY_GT4      0x80028ECCu   /* libgpu SetPolyGT4(p) */
#define OMT_POINTS_CLOSE  0x8008C06Cu   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */

#define GS_DIV          0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */
#define SCREEN_W        0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H        0x80059158u   /* s32 : hauteur */
#define OMT_NEAR_Z      0x8009C10Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée */
#define OMT_VIEW_CLIP   0x8009C134u   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */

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

/* code de sortie d'un point (x, y) de l'écran par rapport à OMT_VIEW_CLIP */
static u32 outcode(u32 xy) {
    s32 x = rds16(xy), y = rds16(xy + 2);
    u32 c = x < rds32(OMT_VIEW_CLIP) ? 1 : 0;
    if (rds32(OMT_VIEW_CLIP + 8) < x) c |= 2;
    if (y < rds32(OMT_VIEW_CLIP + 4)) c |= 4;
    if (rds32(OMT_VIEW_CLIP + 12) < y) c |= 8;
    return c;
}

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xFF000000) | (rd32(e) & 0x00FFFFFF));
    wr32(e, (rd32(e) & 0xFF000000) | (p & 0x00FFFFFF));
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
 * sommets) ; frame : cadre de 264 octets de omt_sort_ft3_nl ; rend la suite des paquets */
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
    if (otz < rds32(OMT_NEAR_Z)) return out;                    /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(OMT_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            return CALLR2(0x8008C5D4u, SUBDIV_FT3_TOP, out, scr);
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
            out = CALLR2(0x8008CAC4u, SUBDIV_FT3_TOP, out, scr);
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

/* 0x8008C218 : tri des triangles texturés plats sans éclairage d'un TMD (code 0x25) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; rend la suite des paquets */
static u32 omt_sort_ft3_nl(u32 prim, u32 vert, u32 out, u32 n, u32 shift, u32 ot, u32 scr) {
    SP -= 264;
    u32 frame = SP;
    for (; n != 0; n--, prim += 28) out = sort_ft3_nl_one(prim, vert, out, shift, ot, scr, frame);
    SP += 264;
    return out;
}
static void omt_sort_ft3_nl_(void) {
    V0 = omt_sort_ft3_nl(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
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
 * frame : cadre de 248 octets de omt_sort_gt3 ; rend la suite des paquets */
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
    if (otz < rds32(OMT_NEAR_Z)) return out;                    /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(OMT_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            out = CALLR2(0x8008E694u, SUBDIV_GT3_TOP, out, scr);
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

/* 0x8008DE90 : tri des triangles ombrés texturés éclairés d'un TMD (code 0x34) pour un objet proche : comme la
 * routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la couleur de
 * base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur place.
 * Rend la suite des paquets. */
static u32 omt_sort_gt3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 28) {
        out = sort_gt3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void omt_sort_gt3_(void) {
    V0 = omt_sort_gt3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

const GameFn game_omt_b[] = {
    { 0x8008C218, 713, 0x5BC0C88D, omt_sort_ft3_nl_, "omt_sort_ft3_nl", OUT_V0, 4399 },
    { 0x8008DE90, 708, 0xCA3F0500, omt_sort_gt3_,    "omt_sort_gt3",    OUT_V0, 6955 },
    { 0 } };
