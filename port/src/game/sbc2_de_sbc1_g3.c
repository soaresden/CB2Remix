/* Généré par tools/copies.py depuis sbc1_g3.c (overlay SBC1 -> SBC2) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay SBC2.BIN (la course) : grosses fonctions d'affichage (fond, tableaux de résultats, écrans de la course).
 * Les tableaux de descriptions d'images que le code d'origine recopie sur sa pile (données de l'overlay) sont
 * recopiés de la même façon sur la pile du jeu, par leur adresse. */
#include "../game.h"
#define PUSH_MATRIX       0x8001FEACu
#define POP_MATRIX        0x8001FF4Cu
#define CLIP_TRIANGLE     0x80020FF4u   /* découpe un triangle (3 sommets) par le plan proche : rend le nombre de
                                         * sommets et leurs adresses dans le tableau (sommet : +24 x, y à l'écran) */
#define READ_GEOM_SCREEN  0x8002021Cu   /* ReadGeomScreen() : distance de projection */
#define GS_SET_PROJECTION 0x8002EF10u   /* GsSetProjection(h) */
#define GET_TPAGE         0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_POLY_F3       0x80028E40u   /* libgpu SetPolyF3(p) */
#define SET_DRAW_MODE     0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
#define RAND              0x80044D30u   /* rand() */
/* tri des primitives d'un TMD (libgs, assembleur) : « _NL » = sans éclairage (bit 0 du code du TMD).
 * Éclairées : (prims, sommets, normales, paquets, n, décalage, ot[, scratch]) ;
 * sans éclairage : (prims, sommets, paquets, n, décalage, ot[, scratch]) ; rendent la fin des paquets */
#define TMD_SORT_F3_NL    0x80025850u
#define TMD_SORT_F4       0x80026034u
#define TMD_SORT_F4_NL    0x80025D60u
#define TMD_SORT_FT4      0x800272DCu
#define TMD_SORT_FT4_NL   0x80026FA0u   /* « tmd_sort_ft4 » de main_c.c */
#define TMD_SORT_G3_NL    0x80026330u
#define TMD_SORT_G4       0x80026BD4u   /* tmd_sort_g4 */
#define TMD_SORT_G4_NL    0x800268E0u
#define TMD_SORT_GT4      0x80027994u   /* tmd_sort_gt4 */
#define TMD_SORT_GT4_NL   0x80027640u
#define SBC2_OUTCODE      0x800871BCu   /* code de sortie de l'écran d'un point (x, y) : bits 0-1 en x, 2-3 en y */
#define SBC2_POINTS_CLOSE 0x80087234u   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
#define SBC2_ADD_PRIM     0x8008BEB0u   /* chaîne une primitive (DR_MODE…) dans une entrée de table d'ordre */
/* tri des primitives propres à l'overlay (mêmes arguments que les TMD_SORT, avec le scratch en plus) */
#define SBC2_SORT_FT3     0x80089B68u
#define SBC2_SORT_FT3_NL  0x800873E0u
#define SBC2_SORT_G3      0x800889CCu
#define SBC2_SORT_GT3     0x80089058u
#define SBC2_SORT_GT3_NL  0x80087F04u

/* ------------------------------------------------------------------ variables */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define MAT_CAMERA      0x80059220u   /* matrice de rotation de la caméra (exe) */
#define DOME_PTS        0x8009AC20u   /* u32 : points du dôme du ciel (8 octets : x, y, z en s16), 16 par anneau */
#define DOME_RGB        0x8009AC24u   /* 3 octets : couleur des anneaux unis du dôme */
#define GS_LMODE        0x8005837Cu   /* u32 : mode d'éclairage (bits 3-4 de l'attribut de l'objet) */
#define GS_LLMOD        0x80058380u   /* u32 : bit 5 de l'attribut */
#define GS_LOFF         0x80058378u   /* u32 : bit 6 de l'attribut (éclairage coupé) */
#define GS_ATTR_B8      0x80058364u   /* u32 : bit 8 de l'attribut */
#define GS_DIV          0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */
#define GS_TMD_SEMI     0x8005AAE8u   /* u32 : semi-transparence (bit 30 de l'attribut) */
#define SBC2_SEMI_MODE  0x8009B680u   /* DR_MODE des faces semi-transparentes de l'overlay */
#define SBC2_NEAR_Z     0x8009B98Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée
                                       * (VIEW_ARG0 : 1er argument de sbc2_set_view) */

/* ================================================================== tri d'un objet proche de la caméra */

/* commandes du GTE (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */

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

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xFF000000) | (rd32(e) & 0x00FFFFFF));
    wr32(e, (rd32(e) & 0xFF000000) | (p & 0x00FFFFFF));
}

/* chaîne le POLY_F3 p dans l'entrée de profondeur otz de la table d'ordre (GsOT : +4 table) et avance
 * GS_PACKET_P ; une face semi-transparente reçoit en plus le DR_MODE de l'overlay */
static void link_f3(u32 ot, u32 p, u32 otz, int semi) {
    u32 e = rd32(ot + 4) + otz * 4;
    wr32(p, (rd32(p) & 0xFF000000) | (rd32(e) & 0x00FFFFFF));
    wr32(GS_PACKET_P, rd32(GS_PACKET_P) + 20);
    wr32(e, (rd32(e) & 0xFF000000) | (p & 0x00FFFFFF));
    if (semi) CALL2(SBC2_ADD_PRIM, rd32(ot + 4) + otz * 4, SBC2_SEMI_MODE);
}

/* triangle plat éclairé (code 0x20, 16 octets : +4 r, g, b, +8 normale, +10..+14 sommets), avec découpe par le
 * plan proche et rejet des faces hors de l'écran (frame : cadre de 240 octets de sbc2_sort_obj_near) */
static void sort_f3_clipped(u32 prim, u32 vert, u32 norm, u32 ot, u32 shift, u32 scr, u32 frame, u8 code, int semi) {
    u32 rgbc = frame + 112, clip = frame + 32;
    wr8(rgbc, rd8(prim + 4)); wr8(rgbc + 1, rd8(prim + 5)); wr8(rgbc + 2, rd8(prim + 6)); wr8(rgbc + 3, code);
    u32 v0 = vert + rd16(prim + 10) * 8u, v1 = vert + rd16(prim + 12) * 8u, v2 = vert + rd16(prim + 14) * 8u;
    u32 n = norm + rd16(prim + 8) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(SBC2_NEAR_Z)) return;                       /* trop proche */
    if (semi) {
        s32 r = (s32)CALL0(RAND);
        u32 tp = CALL4(GET_TPAGE, 0, r % 60 == 0, 0, 0);        /* une fois sur 60 : autre mode de transparence */
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, SBC2_SEMI_MODE, 0, 0, tp & 0xffff);
    }
    int clipped;                                                /* un sommet hors des limites du GTE ou de l'écran */
    if (flag >= 0 && (s32)CALL3(SBC2_POINTS_CLOSE, scr, scr + 4, scr + 8) == -1) clipped = 0;
    else if (flag >= 0) clipped = 1;
    else {
        u32 c0 = CALL2(SBC2_OUTCODE, (u32)(s32)rds16(scr), (u32)(s32)rds16(scr + 2));
        u32 c1 = CALL2(SBC2_OUTCODE, (u32)(s32)rds16(scr + 4), (u32)(s32)rds16(scr + 6));
        u32 c2 = CALL2(SBC2_OUTCODE, (u32)(s32)rds16(scr + 8), (u32)(s32)rds16(scr + 10));
        if (face_outside(c0 & 0xffff, c1 & 0xffff, c2 & 0xffff)) return;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return;                /* face de dos */
        u32 p = rd32(GS_PACKET_P);
        CALL1(SET_POLY_F3, p);
        gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
        gte_command(GTE_NCCS);
        wr32(p + 4, gte_read_data(22));
        for (int i = 0; i < 3; i++) wr32(p + 8 + 4 * i, rd32(scr + 4 * i));
        wr8(p + 7, 0x20);
        otz >>= shift & 31;
        if (semi) wr8(p + 7, rd8(p + 7) | 2);
        link_f3(ot, p, (u32)otz, semi);
        return;
    }
    /* découpe par le plan proche : éventail de triangles */
    s32 nv = (s32)CALL4(CLIP_TRIANGLE, v0, v1, v2, clip);
    if (nv < 3) return;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return;
    gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
    gte_command(GTE_NCCS);
    wr32(rgbc, gte_read_data(22));
    otz >>= shift & 31;
    for (s32 i = 1; i < nv - 1; i++) {
        u32 p = rd32(GS_PACKET_P);
        CALL1(SET_POLY_F3, p);
        wr32(p + 8, rd32(rd32(clip + 4 * i) + 24));
        wr32(p + 12, rd32(rd32(clip + 4 * i + 4) + 24));
        wr32(p + 16, rd32(rd32(clip) + 24));
        wr32(p + 4, rd32(rgbc));
        wr8(p + 7, 0x20);
        if (semi) wr8(p + 7, rd8(p + 7) | 2);
        link_f3(ot, p, (u32)otz, semi);
    }
}

/* 0x800866E8 : GsSortObject4J de l'overlay pour les objets proches de la caméra : pose les réglages de libgs
 * d'après l'attribut de l'objet (GsDOBJ2 : +0 attribut, +8 objet du TMD : +0 sommets, +8 normales, +16 primitives,
 * +20 nombre), puis trie chaque bloc de primitives selon son code ; les triangles plats éclairés (0x20) sont
 * découpés ici, les autres passent par les routines de libgs ou de l'overlay. scr : 3 mots de travail (scratch). */
static void sbc2_sort_obj_near(u32 obj, u32 ot, u32 shift, u32 scr) {
    SP -= 240;
    u32 frame = SP;
    CALL0(PUSH_MATRIX);
    u32 attr = rd32(obj), tmd = rd32(obj + 8);
    u32 prim = rd32(tmd + 16), count = rd32(tmd + 20), vert = rd32(tmd), norm = rd32(tmd + 8);
    wr32(GS_LMODE, attr >> 3 & 3);
    wr32(GS_LLMOD, attr >> 5 & 1);
    wr32(GS_DIV, attr >> 9 & 7);
    wr32(GS_LOFF, attr >> 6 & 1);
    wr32(GS_ATTR_B8, attr >> 8 & 1);
    wr32(GS_TMD_SEMI, attr >> 30 & 1);
    while (count != 0) {
        u8 mode = rd8(prim + 3);
        int semi = (mode & 2) != 0;
        u8 code = mode & 0xFD;
        u32 n = rd16(prim);
        u32 size = 0, f = 0;
        int lit = 0, with_scr = 0;
        switch (code) {
        case 0x20:
            sort_f3_clipped(prim, vert, norm, ot, shift, scr, frame, code, semi);
            count--; prim += 16;
            continue;
        case 0x21: f = TMD_SORT_F3_NL;   size = 16; break;
        case 0x24: f = SBC2_SORT_FT3;    size = 24; lit = 1; with_scr = 1; break;
        case 0x25: f = SBC2_SORT_FT3_NL; size = 28; with_scr = 1; break;
        case 0x28: f = TMD_SORT_F4;      size = 20; lit = 1; break;
        case 0x29: f = TMD_SORT_F4_NL;   size = 16; break;
        case 0x2C: f = TMD_SORT_FT4;     size = 32; lit = 1; break;
        case 0x2D: f = TMD_SORT_FT4_NL;  size = 32; break;
        case 0x30: f = SBC2_SORT_G3;     size = 20; lit = 1; with_scr = 1; break;
        case 0x31: f = TMD_SORT_G3_NL;   size = 24; break;
        case 0x34: f = SBC2_SORT_GT3;    size = 28; lit = 1; with_scr = 1; break;
        case 0x35: f = SBC2_SORT_GT3_NL; size = 36; with_scr = 1; break;
        case 0x38: f = TMD_SORT_G4;      size = 24; lit = 1; break;
        case 0x39: f = TMD_SORT_G4_NL;   size = 28; break;
        case 0x3C: f = TMD_SORT_GT4;     size = 36; lit = 1; break;
        case 0x3D: f = TMD_SORT_GT4_NL;  size = 44; break;
        default:                                       /* code inconnu : compté, sans avancer */
            count--;
            continue;
        }
        if (lit) {
            wr32(SP + 16, n); wr32(SP + 20, shift); wr32(SP + 24, ot);
            if (with_scr) wr32(SP + 28, scr);
            wr32(GS_PACKET_P, CALL4(f, prim, vert, norm, rd32(GS_PACKET_P)));
        } else {
            wr32(SP + 16, shift); wr32(SP + 20, ot);
            if (with_scr) wr32(SP + 24, scr);
            wr32(GS_PACKET_P, CALL4(f, prim, vert, rd32(GS_PACKET_P), n));
        }
        n = rd16(prim);
        count -= n;
        prim += n * size;
    }
    CALL0(POP_MATRIX);
    SP += 240;
}
static void sbc2_sort_obj_near_(void) { sbc2_sort_obj_near(A0, A1, A2, A3); }

/* ================================================================== dôme du ciel */

#define GTE_RTPS  0x4A180001u      /* projette 1 sommet */
#define NO_XY     0x7FFF7FFFu      /* point non projeté (hors des limites du GTE) */

/* zone de travail du dôme (a1, dans le scratchpad) :
 *   +0    s32[16] xy à l'écran des points de l'anneau précédent
 *   +64   s16[16] u de chaque colonne (47 i), +128 s16[16] u & 127
 *   +192  état : +0 i, +4 anneau, +8 FLAG du GTE, +12 xy du point, +16 xy du point précédent, +20 xy du premier
 *         point de l'anneau, +24 xy du sommet du dôme, +28 numéro du point, +32/+36/+40 dernier POLY_F3 / F4 / FT4,
 *         +44 s16 v de l'anneau précédent, +46 s16 v de l'anneau, +48 entrée de la table d'ordre, +52 paquets */
enum { DS_I = 0, DS_RING = 4, DS_FLAG = 8, DS_CUR = 12, DS_PREV = 16, DS_FIRST = 20, DS_TOP = 24, DS_PT = 28,
       DS_F3 = 32, DS_F4 = 36, DS_FT4 = 40, DS_V0 = 44, DS_V1 = 46, DS_OT = 48, DS_PKT = 52 };

/* charge dans le GTE le point suivant du dôme (SVECTOR) */
static void dome_load_point(u32 st) {
    u32 pt = rd32(DOME_PTS) + rd32(st + DS_PT) * 8;
    gte_load(0, pt); gte_load(1, pt + 4);
}
/* réserve un paquet de size octets ; rend son adresse */
static u32 dome_alloc(u32 st, u32 size) {
    u32 p = rd32(st + DS_PKT);
    wr32(st + DS_PKT, p + size);
    return p;
}
/* en-tête d'un POLY_F3 (4 mots) ou POLY_F4 (5 mots) de la couleur du dôme */
static void dome_flat_header(u32 p, u8 len, u8 code) {
    wr32(p + 4, rd32(DOME_RGB));
    wr8(p + 3, len);
    wr8(p + 7, code);
}
/* page de texture du quadrilatère texturé d'après le u de sa colonne */
static u16 dome_tpage(u32 u) { return (u16)(((((s32)(s16)u >> 1) + 640) & 0x3C0) >> 6 | 0x80); }

/* quadrilatère texturé (POLY_FT4) d'une colonne du dôme : u0, du (largeur en u), sommets a..d */
static void dome_ft4(u32 st, u32 p, u32 tp_u, u8 u0, u8 u1, u32 a, u32 b, u32 c, u32 d) {
    wr8(p + 6, 128); wr8(p + 5, 128); wr8(p + 4, 128);
    wr16(p + 22, dome_tpage(tp_u));
    wr8(p + 28, u0); wr8(p + 12, u0);
    wr8(p + 21, rd8(st + DS_V0)); wr8(p + 13, rd8(st + DS_V0));
    wr8(p + 36, u1); wr8(p + 20, u1);
    wr8(p + 37, rd8(st + DS_V1)); wr8(p + 29, rd8(st + DS_V1));
    wr32(p + 8, a); wr32(p + 16, b); wr32(p + 24, c); wr32(p + 32, d);
    ot_link(rd32(st + DS_OT), p);
}

/* 0x800798A4 : dôme du ciel autour de la caméra (rotation de la caméra seule) : un éventail de 16 triangles au
 * sommet, 2 anneaux de 16 quadrilatères unis (couleur DOME_RGB), puis 5 anneaux de quadrilatères texturés ; tout
 * dans la dernière entrée de la table d'ordre ot. w : zone de travail (voir plus haut) ; h > 0 : distance de
 * projection à prendre le temps du dessin. */
static void sbc2_draw_sky(u32 ot, u32 w, s32 h) {
    SP -= 80;
    u32 st = w + 192, col_u = w + 64, col_u7 = w + 128;
    s32 saved_h = 0;
    CALL0(PUSH_MATRIX);
    if (h > 0) { saved_h = (s32)CALL0(READ_GEOM_SCREEN); CALL1(GS_SET_PROJECTION, (u32)h); }
    for (int i = 0; i < 8; i++) wr32(SP + 16 + 4 * i, rd32(MAT_CAMERA + 4 * i));   /* matrice sans translation */
    wr32(SP + 44, 0); wr32(SP + 40, 0); wr32(SP + 36, 0);
    for (int i = 0; i < 3; i++) gte_write_ctrl(5 + i, rd32(SP + 36 + 4 * i));
    wr16(SP + 50, (u16)-4096); wr16(SP + 52, 0); wr16(SP + 48, 0);               /* sommet du dôme (0, -4096, 0) */
    gte_load(0, SP + 48); gte_load(1, SP + 52);
    gte_command(GTE_RTPS);
    wr32(st + DS_TOP, NO_XY);
    wr32(st + DS_OT, rd32(ot + 4) + (4u << (rd32(ot) & 31)) - 4);                /* dernière entrée */
    wr32(st + DS_PKT, rd32(GS_PACKET_P));
    wr32(st + DS_FLAG, gte_read_ctrl(31));
    if (rds32(st + DS_FLAG) >= 0) wr32(st + DS_TOP, gte_read_data(14));
    wr32(st + DS_PT, 0);

    /* anneau 0 : triangles entre le sommet et les 16 premiers points */
    for (s32 i = 0; i < 16; i++) {
        wr32(st + DS_I, (u32)i);
        dome_load_point(st);
        wr32(w + 4 * i, NO_XY);
        gte_command(GTE_RTPS);
        wr16(col_u + 2 * i, (u16)(47 * i));
        wr16(col_u7 + 2 * i, rd16(col_u + 2 * i) & 0x7f);
        wr32(st + DS_FLAG, gte_read_ctrl(31));
        if (rds32(st + DS_FLAG) >= 0) wr32(w + 4 * i, gte_read_data(14));
        if (i > 0 && rd32(st + DS_TOP) != NO_XY && rd32(w + 4 * i) != NO_XY && rd32(w + 4 * i - 4) != NO_XY) {
            u32 p = dome_alloc(st, 20);
            wr32(st + DS_F3, p);
            dome_flat_header(p, 4, 0x20);
            wr32(p + 8, rd32(st + DS_TOP)); wr32(p + 12, rd32(w + 4 * i)); wr32(p + 16, rd32(w + 4 * i - 4));
            ot_link(rd32(st + DS_OT), p);
        }
        wr32(st + DS_PT, rd32(st + DS_PT) + 1);
    }
    wr32(st + DS_I, 16);
    if (rd32(st + DS_TOP) != NO_XY && rd32(w) != NO_XY && rd32(w + 60) != NO_XY) {   /* triangle qui ferme */
        u32 p = dome_alloc(st, 20);
        wr32(st + DS_F3, p);
        wr32(p + 8, rd32(st + DS_TOP)); wr32(p + 12, rd32(w)); wr32(p + 16, rd32(w + 60));
        dome_flat_header(p, 4, 0x20);
        ot_link(rd32(st + DS_OT), p);
    }

    /* anneaux 1 et 2 : quadrilatères unis */
    for (s32 ring = 1; ring < 3; ring++) {
        wr32(st + DS_RING, (u32)ring);
        for (s32 i = 0; i < 16; i++) {
            wr32(st + DS_I, (u32)i);
            dome_load_point(st);
            wr32(st + DS_CUR, NO_XY);
            gte_command(GTE_RTPS);
            u32 p = rd32(st + DS_PKT);
            wr32(st + DS_F4, p);
            dome_flat_header(p, 5, 0x28);
            wr32(st + DS_FLAG, gte_read_ctrl(31));
            if (rds32(st + DS_FLAG) >= 0) wr32(st + DS_CUR, gte_read_data(14));
            if (i == 0) wr32(st + DS_FIRST, rd32(w));
            else {
                u32 cur = rd32(st + DS_CUR), prev = rd32(st + DS_PREV);
                if (cur != NO_XY && prev != NO_XY && rd32(w + 4 * i) != NO_XY && rd32(w + 4 * i - 4) != NO_XY) {
                    wr32(st + DS_PKT, p + 24);
                    wr32(p + 8, prev); wr32(p + 12, cur); wr32(p + 16, rd32(w + 4 * i - 4)); wr32(p + 20, rd32(w + 4 * i));
                    ot_link(rd32(st + DS_OT), p);
                }
                wr32(w + 4 * i - 4, prev);
            }
            wr32(st + DS_PREV, rd32(st + DS_CUR));
            wr32(st + DS_PT, rd32(st + DS_PT) + 1);
        }
        wr32(st + DS_I, 16);
        /* quadrilatère qui ferme l'anneau (le code d'origine y reprend le point 0 du nouvel anneau deux fois) */
        if (rd32(w + 60) != NO_XY && rd32(st + DS_FIRST) != NO_XY && rd32(st + DS_PREV) != NO_XY && rd32(w) != NO_XY) {
            u32 p = dome_alloc(st, 24);
            wr32(st + DS_F4, p);
            wr32(p + 8, rd32(w + 60)); wr32(p + 12, rd32(st + DS_FIRST));
            wr32(p + 16, rd32(st + DS_PREV)); wr32(p + 20, rd32(w));
            dome_flat_header(p, 5, 0x28);
            ot_link(rd32(st + DS_OT), p);
        }
        wr32(w + 60, rd32(st + DS_PREV));
    }

    /* anneaux 1 à 6 : quadrilatères texturés, v de 0 à 255 en 7 pas */
    wr16(st + DS_V0, 0);
    for (s32 ring = 1; ring < 7; ring++) {
        wr32(st + DS_RING, (u32)ring);
        wr16(st + DS_V1, (u16)((ring + 1) * 255 / 7));
        for (s32 i = 0; i < 16; i++) {
            wr32(st + DS_I, (u32)i);
            dome_load_point(st);
            u32 p = rd32(st + DS_PKT);
            wr32(st + DS_FT4, p);
            gte_command(GTE_RTPS);
            wr8(p + 3, 9); wr8(p + 7, 0x2C);
            wr16(p + 14, 0x7FF0);
            wr32(st + DS_CUR, NO_XY);
            wr32(st + DS_FLAG, gte_read_ctrl(31));
            if (rds32(st + DS_FLAG) >= 0) wr32(st + DS_CUR, gte_read_data(14));
            if (i == 0) wr32(st + DS_FIRST, rd32(w));
            else {
                u32 cur = rd32(st + DS_CUR), prev = rd32(st + DS_PREV);
                if (prev != NO_XY && cur != NO_XY && rd32(w + 4 * i - 4) != NO_XY && rd32(w + 4 * i) != NO_XY) {
                    wr32(st + DS_PKT, p + 40);
                    u8 u0 = rd8(col_u7 + 2 * i - 2);
                    u8 u1 = (u8)(u0 + rd8(col_u + 2 * i) - rd8(col_u + 2 * i - 2));
                    dome_ft4(st, p, rd16(col_u + 2 * i - 2), u0, u1, rd32(w + 4 * i - 4), rd32(w + 4 * i), prev, cur);
                }
                wr32(w + 4 * i - 4, prev);
            }
            wr32(st + DS_PREV, rd32(st + DS_CUR));
            wr32(st + DS_PT, rd32(st + DS_PT) + 1);
        }
        wr32(st + DS_I, 16);
        if (rd32(w + 60) != NO_XY && rd32(st + DS_FIRST) != NO_XY && rd32(st + DS_PREV) != NO_XY && rd32(w) != NO_XY) {
            u32 p = dome_alloc(st, 40);
            wr8(p + 3, 9);
            wr32(st + DS_FT4, p);
            wr8(p + 7, 0x2C);
            wr16(p + 14, 0x7FF0);
            u8 u0 = rd8(col_u7 + 30);
            dome_ft4(st, p, rd16(col_u + 30), u0, (u8)(u0 - 1 - rd8(col_u + 30)),
                     rd32(w + 60), rd32(st + DS_FIRST), rd32(st + DS_PREV), rd32(w));
        }
        wr32(w + 60, rd32(st + DS_PREV));
        wr16(st + DS_V0, rd16(st + DS_V1));
    }
    wr32(st + DS_RING, 7);
    wr32(GS_PACKET_P, rd32(st + DS_PKT));
    if (saved_h > 0) CALL1(GS_SET_PROJECTION, (u32)saved_h);
    CALL0(POP_MATRIX);
    SP += 80;
}
static void sbc2_draw_sky_(void) { sbc2_draw_sky(A0, A1, (s32)A2); }

const GameFn game_sbc2_de_sbc1_g3[] = {
    { 0x800798A4, 761, 0xA62AB979, sbc2_draw_sky_,        "sbc2_draw_sky",        0,      12629 },
    { 0x800866E8, 693, 0xB82887CD, sbc2_sort_obj_near_,   "sbc2_sort_obj_near",   0,      10096 },
    { 0 } };
