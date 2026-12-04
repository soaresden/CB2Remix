/* Généré par tools/copies.py depuis sbc2_d.c (overlay SBC2 -> BP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay BP.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : affichage du tableau de
 * bord (sprites de l'interface, chiffres, temps, jauge), et quelques routines de la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). */
#include "../game.h"

/* division du MIPS (div, quotient dans LO) ; le diviseur n'est jamais nul ici (testé avant) */
static s32 mips_div(s32 a, s32 b) { return b == -1 ? (s32)(0u - (u32)a) : a / b; }
static s32 mul32(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }
static s32 min32(s32 a, s32 b) { return b < a ? b : a; }
static s32 max32(s32 a, s32 b) { return b < a ? a : b; }

/* 0x80070EBC : croisement, vu de dessus (x en +0, z en +4 : vecteurs s16), du segment p1-p2 et du segment q1-q2.
 * Renvoie 0 s'ils ne se croisent pas ; sinon pose le point de croisement (s16, y = 0) dans out et renvoie -1 ou -2
 * selon le côté de q1-q2 d'où vient p1 (même calcul que sbc1_segment_cross, en s16) */
static u32 bp_segment_cross16(u32 p1, u32 p2, u32 q1, u32 q2, u32 out) {
    s32 p1x = rds16(p1), p1z = rds16(p1 + 4), p2x = rds16(p2), p2z = rds16(p2 + 4);
    s32 q1x = rds16(q1), q1z = rds16(q1 + 4), q2x = rds16(q2), q2z = rds16(q2 + 4);
    s32 ax0 = min32(p1x, p2x), ax1 = max32(p1x, p2x), az0 = min32(p1z, p2z), az1 = max32(p1z, p2z);
    s32 bx0 = min32(q1x, q2x), bx1 = max32(q1x, q2x), bz0 = min32(q1z, q2z), bz1 = max32(q1z, q2z);
    if (bx1 < ax0 || ax1 < bx0 || bz1 < az0 || az1 < bz0) return 0;       /* boîtes disjointes */
    s32 dza = p2z - p1z, ndxa = p1x - p2x, dxb = q2x - q1x, dzb = q2z - q1z;
    s32 num = (s32)((u32)mul32(dza, p1x - q1x) + (u32)mul32(ndxa, p1z - q1z));
    s32 den = (s32)((u32)mul32(dza, dxb) + (u32)mul32(ndxa, dzb));
    if (den == 0) return 0;                                                 /* parallèles */
    s32 ix = mips_div(mul32(dxb, num), den), iz = mips_div(mul32(dzb, num), den);
    wr16(out + 2, 0);
    wr16(out, (u16)(q1x + ix));
    s32 x = rds16(out);
    s32 z = (s16)(u16)(rd16(q1 + 4) + (u32)iz);
    wr16(out + 4, (u16)z);
    if (x < ax0 || ax1 < x || z < az0 || az1 < z) return 0;
    if (x < bx0 || bx1 < x || z < bz0 || bz1 < z) return 0;
    s32 s1 = (s32)(0u - (u32)num);
    s32 s2 = (s32)((u32)mul32(dza, q2x - p1x) + (u32)mul32(ndxa, q2z - p1z));
    if (s1 > 0 && s2 <= 0) return (u32)-1;
    if (s1 < 0 || s2 >= 0) return (u32)-2;
    return (u32)-1;
}

#define BP_SEGMENT_CROSS16 0x80070EBCu /* bp_segment_cross16 */
#define BP_MODEL_EDGE_HIT  0x8006DFF4u
#define BP_BUMP_SOFT   0x80071B24u   /* réaction au choc contre un objet des zones 6, 30 et 76 (rider, d, bord, zone) */
#define BP_BUMP        0x800711BCu   /* bp_racerBumpResponse : réaction à un choc (rider, d, bord, zone) */
#define BP_OBJECTS     0x8009FE00u   /* u32 : objets du décor (56 octets : +0 s32 x, y, z ; +12 s16[3] voisins ;
                                          +32 u32 objet affiché (+8 modèle) ; +44 u32 objet de collision (+8 modèle)) */

/* copie de 8 octets (lwl/lwr : adresses pas forcément alignées) */
static void copy8(u32 dst, u32 src) { for (int i = 0; i < 8; i++) wr8(dst + i, rd8(src + i)); }

/* sommets des triangles des primitives de modèle (type en +3, de 32 à 61) : places des trois numéros de sommets
 * (u16) et taille de la primitive ; taille 0 : type sans triangle (la primitive n'est pas passée) */
static const u8 prim_tri[30][4] = {
    { 10, 12, 14, 16 }, {  8, 10, 12, 16 }, { 0 }, { 0 },
    { 18, 20, 22, 24 }, { 20, 22, 24, 28 }, { 0 }, { 0 },
    { 10, 12, 14, 20 }, {  8, 10, 12, 16 }, { 0 }, { 0 },
    { 22, 24, 26, 32 }, { 24, 26, 28, 32 }, { 0 }, { 0 },
    { 10, 14, 18, 20 }, { 16, 18, 20, 24 }, { 0 }, { 0 },
    { 18, 22, 26, 28 }, { 28, 30, 32, 36 }, { 0 }, { 0 },
    { 10, 14, 18, 24 }, { 20, 22, 24, 28 }, { 0 }, { 0 },
    { 18, 22, 26, 36 }, { 36, 38, 40, 44 } };

/* 0x8006DFF4 : côtés des triangles du modèle m (+0 sommets de 8 octets, +16 primitives, +20 leur nombre) coupés
 * par le déplacement p1-p2 (vecteurs s16) ; garde le côté le plus long (longest = 1) ou le plus court (0, pris à
 * l'envers) : ses deux sommets sont copiés dans outA et outB. Renvoie le carré de sa longueur (vue de dessus), -1
 * si aucun */
static s32 bp_model_edge_hit(u32 m, u32 p1, u32 p2, u32 outA, u32 outB, s32 longest) {
    SP -= 136;
    u32 hit = SP + 24;                      /* point de croisement (écrit par bp_segment_cross16) */
    s32 best = -1;
    u32 prim = rd32(m + 16), n = rd32(m + 20), verts = rd32(m);
    u32 v[4] = { 0, 0, 0, 0 };
    for (u32 k = 0; k < n; k++) {
        u32 type = rd8(prim + 3) - 32u;
        if (type < 30 && prim_tri[type][3] != 0) {
            const u8 *t = prim_tri[type];
            for (int j = 0; j < 3; j++) v[j] = verts + 8 * rd16(prim + t[j]);
            prim += t[3];
        }
        v[3] = v[0];
        for (int j = 0; j < 3; j++) {
            u32 a = longest == 1 ? v[j] : v[j + 1], b = longest == 1 ? v[j + 1] : v[j];
            wr32(SP + 16, hit);
            if ((s32)CALL4(BP_SEGMENT_CROSS16, a, b, p1, p2) != -1) continue;
            s32 dx = rds16(v[j]) - rds16(v[j + 1]), dz = rds16(v[j] + 4) - rds16(v[j + 1] + 4);
            s32 d = (s32)((u32)mul32(dx, dx) + (u32)mul32(dz, dz));
            if (longest == 1 ? (best < d || best < 0) : (d < best || best < 0)) {
                copy8(outA, a);
                copy8(outB, b);
                best = d;
            }
        }
    }
    SP += 136;
    return best;
}

/* 0x8006DC9C : chocs du rider r (déplacement de old à pos, vecteurs s32) contre l'objet du décor idx et ses trois
 * voisins : modèles affichés (mode 0 : côté le plus long, zone A du rider) ou de collision (mode 1 : le plus court,
 * zone B) ; le côté retenu fait réagir le rider. Renvoie la zone (0 : pas de choc) */
static s32 bp_object_collide(u32 r, u32 pos, u32 old, s32 idx, u32 mode) {
    SP -= 176;
    u32 d1 = SP + 40, d2 = SP + 48, outA = SP + 56, outB = SP + 88, dv = SP + 120, edge = SP + 128;
    s32 best = -1, which = -1, zone = 0;
    u32 objs = rd32(BP_OBJECTS);
    s32 list[4] = { idx, rds16(objs + (u32)idx * 56 + 12), rds16(objs + (u32)idx * 56 + 14),
                    rds16(objs + (u32)idx * 56 + 16) };
    for (int k = 0; k < 4; k++) {
        if (list[k] < 0) continue;
        u32 e = rd32(BP_OBJECTS) + (u32)list[k] * 56;
        for (int c = 0; c < 3; c++) {
            wr16(d1 + 2 * c, (u16)(rd32(pos + 4 * c) - rd32(e + 4 * c)));
            wr16(d2 + 2 * c, (u16)(rd32(old + 4 * c) - rd32(e + 4 * c)));
        }
        if (mode == 0) {
            wr32(SP + 16, outB + 8 * k); wr32(SP + 20, 1);
            s32 h = (s32)CALL4(BP_MODEL_EDGE_HIT, rd32(rd32(e + 32) + 8), d1, d2, outA + 8 * k);
            if (h >= 0 && best < h) { best = h; which = k; }
            zone = rds16(r + 1840);
        } else if (mode == 1) {
            u32 o = rd32(e + 44), model = o ? rd32(o + 8) : 0;
            if (model == 0) continue;
            wr32(SP + 16, outB + 8 * k); wr32(SP + 20, 0);
            s32 h = (s32)CALL4(BP_MODEL_EDGE_HIT, model, d1, d2, outA + 8 * k);
            if (h >= 0 && (best < 0 || h < best)) { best = h; which = k; }
            zone = rds16(r + 1842);
        }
    }
    if (which < 0) { SP += 176; return 0; }
    for (int c = 0; c < 3; c++) {
        wr16(dv + 2 * c, (u16)(rd32(old + 4 * c) - rd32(pos + 4 * c)));
        wr16(edge + 2 * c, (u16)(rd16(outB + 8 * which + 2 * c) - rd16(outA + 8 * which + 2 * c)));
    }
    if (zone == 30 || zone == 6 || zone == 76) CALL4(BP_BUMP_SOFT, r, dv, edge, (u32)zone);
    else CALL4(BP_BUMP, r, dv, edge, (u32)zone);
    SP += 176;
    return zone;
}
static void bp_segment_cross16_(void) { V0 = bp_segment_cross16(A0, A1, A2, A3, game_arg(4)); }
static void bp_model_edge_hit_(void)  { V0 = (u32)bp_model_edge_hit(A0, A1, A2, A3, game_arg(4), (s32)game_arg(5)); }
static void bp_object_collide_(void)  { V0 = (u32)bp_object_collide(A0, A1, A2, (s32)A3, game_arg(4)); }

const GameFn game_bp_de_sbc2_d[] = {
    { 0x8006DC9C, 214, 0x34A2D814, bp_object_collide_,    "bp_object_collide",    OUT_V0, 13123 },
    { 0x8006DFF4, 390, 0xA80D8FF1, bp_model_edge_hit_,    "bp_model_edge_hit",    OUT_V0, 4008 },
    { 0x80070EBC, 192, 0xF706A742, bp_segment_cross16_,   "bp_segment_cross16",   OUT_V0, 68 },
    { 0 } };
