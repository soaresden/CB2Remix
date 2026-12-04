/* Généré par tools/copies.py depuis sbc2_d.c (overlay SBC2 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay FREE.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : affichage du tableau de
 * bord (sprites de l'interface, chiffres, temps, jauge), et quelques routines de la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). */
#include "../game.h"
#define HUD_SPRT        0x800A2F98u   /* u32 : modèles de SPRT de l'interface (20 octets chacun) */
#define HUD_MODE        0x800A2F9Cu   /* u32 : modèles de DR_MODE de l'interface (12 octets chacun) */
#define DIGIT_SPRT      0x800A2FA0u   /* u32 : SPRT des chiffres (u du chiffre 0 ; u += chiffre * largeur) */
#define DIGIT_MODE      0x800A2FA4u   /* u32 : DR_MODE des chiffres */
#define DIGIT_DIM       0x800A2FA8u   /* u32 : s16[] : pas entre deux chiffres, tailles de la jauge… */
#define HUD_FONT        0x800A3FB8u   /* u32 : police du texte de l'interface */

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define FREE_PRINT       0x800942E4u  /* écrit un texte (entrée de table d'ordre, police, texte, x, y, 0) */
#define FREE_ADD_SPRT    0x80095148u  /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define FREE_ADD_MODE    0x800951CCu  /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */


/* entrée 3 de la table d'ordre du GsOT ot (celle de l'interface) */
static u32 hud_entry(u32 ot) { return rd32(ot + 4) + 12; }
static u32 hud_sprt(int i) { return rd32(HUD_SPRT) + 20 * i; }
static u32 hud_mode(int i) { return rd32(HUD_MODE) + 12 * i; }

/* ================================================================== chiffres */

/* découpe value (valeur absolue) en chiffres, poids faible d'abord, au plus width ; au moins un chiffre (0) ; les
 * places restantes jusqu'à width reçoivent pad */
static void split_digits(s16 *d, s32 value, s32 width, s16 pad) {
    s32 n = value < 0 ? (s32)(0u - (u32)value) : value;
    s32 i = 0;
    while (n > 0 && i < width) { d[i++] = (s16)(n % 10); n /= 10; }
    if (i == 0) { i = 1; d[0] = 0; }
    for (; i < width; i++) d[i] = pad;
}

/* affiche les width chiffres de d (poids fort d'abord) avec le sprite spr placé en (x, y) : chaque chiffre décale u
 * de chiffre * largeur ; une place vide (< 0) avance aussi quand blank >= 0. Renvoie le nombre de places occupées */
static u32 draw_digits(u32 e, u32 spr, u32 x, u32 y, const s16 *d, s32 width, s32 blank, s32 step) {
    u32 count = 0;
    wr16(spr + 8, (u16)x); wr16(spr + 10, (u16)y);
    for (s32 i = width - 1; i >= 0; i--) {
        s16 v = d[i];
        if (v >= 0) {
            u8 u = rd8(spr + 12);
            wr8(spr + 12, (u8)(u + rds16(spr + 16) * v));
            CALL2(FREE_ADD_SPRT, e, spr);
            wr8(spr + 12, u);
        } else if (blank < 0) continue;
        wr16(spr + 8, (u16)(rd16(spr + 8) + step));
        count++;
    }
    return count;
}

/* nombre complet : découpe puis affiche */
static u32 draw_number(u32 e, u32 spr, u32 x, u32 y, s32 value, s32 width, s16 pad, s32 blank, s32 step) {
    s16 d[32];
    split_digits(d, value, width, pad);
    return draw_digits(e, spr, x, y, d, width, blank, step);
}

/* 0x80076D20 : place le sprite 0 en (x, y) et l'affiche dans l'entrée e */
static void free_hud_draw_at(u32 e, u32 x, u32 y) {
    SP -= 24;
    u32 s = hud_sprt(0);
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    CALL2(FREE_ADD_SPRT, e, s);
    CALL2(FREE_ADD_MODE, e, hud_mode(0));
    SP += 24;
}

/* 0x80077A00 : nombre avec le 2e sprite des chiffres, en (x - 24, y), sur width places (5e argument ; < 0 : 16
 * places, sans avancer sur les places vides) ; renvoie le nombre de places occupées */
static u32 free_draw_number(u32 e, s32 value, u32 x, u32 y, s32 width) {
    SP -= 80;
    s32 blank = width;
    if (width < 0) { blank = -1; width = 16; }
    u32 n = draw_number(e, rd32(DIGIT_SPRT) + 20, x - 24, y, value, width, -1, blank,
                        rds16(rd32(DIGIT_DIM) + 4));
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE) + 12);
    SP += 80;
    return n;
}

/* 0x80077BBC : nombre de 3 chiffres en rouge (couleur 128, 64, 64 le temps de l'affichage) ; renvoie le nombre de
 * places occupées */
static u32 free_draw_number3_red(u32 e, s32 value, u32 x, u32 y) {
    SP -= 80;
    u32 s = rd32(DIGIT_SPRT);
    wr8(s + 4, 128); wr8(s + 5, 64); wr8(s + 6, 64);
    u32 n = draw_number(e, s, x, y, value, 3, -1, 3, rds16(rd32(DIGIT_DIM)));
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE));
    wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
    SP += 80;
    return n;
}

/* 0x800781C4 : temps (ms) en chiffres : M:SS.mmm (le deux-points et le point sont les glyphes 10 et 11), en vert
 * pâle (96, 128, 96), en (x, y - 4) */
static void free_draw_time(u32 ot, u32 x, u32 y, u32 ms) {
    SP -= 104;
    u32 e = hud_entry(ot), s = rd32(DIGIT_SPRT);
    s32 step = rds16(rd32(DIGIT_DIM));
    wr8(s + 4, 96); wr8(s + 5, 128); wr8(s + 6, 96);
    u8 u = rd8(s + 12);
    u8 usep = (u8)(u + rds16(s + 16) * 10);          /* glyphes après le 9 : « : » puis « . » */
    y -= 4;
    draw_number(e, s, x, y, (s32)(ms / 60000 % 10), 1, -1, 1, step);
    x += step;
    wr8(s + 12, usep);
    draw_number(e, s, x, y, 0, 1, -1, 1, step);
    x += step;
    wr8(s + 12, u);
    draw_number(e, s, x, y, (s32)(ms / 1000 % 60), 2, 0, 2, step);
    x += 2 * step;
    wr8(s + 12, usep);
    draw_number(e, s, x, y, 1, 1, -1, 1, step);
    x += step;
    wr8(s + 12, u);
    draw_number(e, s, x, y, (s32)(ms % 1000), 3, 0, 3, step);
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE));
    wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
    SP += 104;
}

/* 0x80078944 : temps (ms) en texte M'SS"mmm écrit avec la police de l'interface en (x, y) */
static void free_draw_time_text(u32 ot, u32 x, u32 y, u32 ms) {
    SP -= 48;
    u32 str = SP + 24, sec = ms / 1000 % 60, m = ms % 1000;
    wr8(str + 0, (u8)('0' + ms / 60000 % 10));
    wr8(str + 1, '\'');
    wr8(str + 2, (u8)('0' + sec / 10));
    wr8(str + 3, (u8)('0' + sec % 10));
    wr8(str + 4, '"');
    wr8(str + 5, (u8)('0' + m / 100));
    wr8(str + 6, (u8)('0' + m / 10 % 10));
    wr8(str + 7, (u8)('0' + m % 10));
    wr8(str + 8, 0);
    wr32(SP + 16, y);
    wr32(SP + 20, 0);
    CALL4(FREE_PRINT, hud_entry(ot), rd32(HUD_FONT), str, x);
    SP += 48;
}

/* 0x80078FC0 : valeur affichée deux fois avec deux sprites de chiffres (14e et 16e modèles : +140, +160) ; layout :
 * dizaines = places du 1er affichage, unités = places du 2nd (< 0 : 16 places sans avance sur les vides) ; une
 * place vide reçoit la valeur elle-même. Le 2nd est décalé de (places * pas, dimensions +30 - +34) */
static void free_draw_value_pair(u32 ot, u32 x, u32 y, s32 layout, s32 value) {
    SP -= 136;
    u32 e = hud_entry(ot), dim = rd32(DIGIT_DIM), base = rd32(DIGIT_SPRT);
    s32 step1 = rds16(dim + 28), dy1 = rds16(dim + 30), step2 = rds16(dim + 32), dy2 = rds16(dim + 34);
    s32 w1 = layout / 10, w2 = layout - 10 * w1;
    s32 width = w1, blank = w1; s16 pad = (s16)value;
    if (w1 < 0) { blank = -1; width = 16; pad = -1; }
    draw_number(e, base + 140, x, y, value, width, pad, blank, step1);
    x += (u32)(w1 * step1);
    y += (u32)(dy1 - dy2);
    width = w2; blank = w2; pad = (s16)value;
    if (w2 < 0) { blank = -1; width = 16; pad = -1; }
    draw_number(e, base + 160, x, y, value, width, pad, blank, step2);
    CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE) + 96);
    SP += 136;
}

/* division du MIPS (div, quotient dans LO) ; le diviseur n'est jamais nul ici (testé avant) */
static s32 mips_div(s32 a, s32 b) { return b == -1 ? (s32)(0u - (u32)a) : a / b; }
static s32 mul32(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }
static s32 min32(s32 a, s32 b) { return b < a ? b : a; }
static s32 max32(s32 a, s32 b) { return b < a ? a : b; }

/* 0x80073174 : croisement, vu de dessus (x en +0, z en +4 : vecteurs s16), du segment p1-p2 et du segment q1-q2.
 * Renvoie 0 s'ils ne se croisent pas ; sinon pose le point de croisement (s16, y = 0) dans out et renvoie -1 ou -2
 * selon le côté de q1-q2 d'où vient p1 (même calcul que sbc1_segment_cross, en s16) */
static u32 free_segment_cross16(u32 p1, u32 p2, u32 q1, u32 q2, u32 out) {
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

#define FREE_SEGMENT_CROSS16 0x80073174u /* free_segment_cross16 */
#define FREE_MODEL_EDGE_HIT  0x8006FFECu
#define FREE_BUMP_SOFT   0x80073DE8u   /* réaction au choc contre un objet des zones 6, 30 et 76 (rider, d, bord, zone) */
#define FREE_BUMP        0x80073474u   /* free_racerBumpResponse : réaction à un choc (rider, d, bord, zone) */
#define FREE_OBJECTS     0x800A3D78u   /* u32 : objets du décor (56 octets : +0 s32 x, y, z ; +12 s16[3] voisins ;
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

/* 0x8006FFEC : côtés des triangles du modèle m (+0 sommets de 8 octets, +16 primitives, +20 leur nombre) coupés
 * par le déplacement p1-p2 (vecteurs s16) ; garde le côté le plus long (longest = 1) ou le plus court (0, pris à
 * l'envers) : ses deux sommets sont copiés dans outA et outB. Renvoie le carré de sa longueur (vue de dessus), -1
 * si aucun */
static s32 free_model_edge_hit(u32 m, u32 p1, u32 p2, u32 outA, u32 outB, s32 longest) {
    SP -= 136;
    u32 hit = SP + 24;                      /* point de croisement (écrit par free_segment_cross16) */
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
            if ((s32)CALL4(FREE_SEGMENT_CROSS16, a, b, p1, p2) != -1) continue;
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

/* 0x8006FC94 : chocs du rider r (déplacement de old à pos, vecteurs s32) contre l'objet du décor idx et ses trois
 * voisins : modèles affichés (mode 0 : côté le plus long, zone A du rider) ou de collision (mode 1 : le plus court,
 * zone B) ; le côté retenu fait réagir le rider. Renvoie la zone (0 : pas de choc) */
static s32 free_object_collide(u32 r, u32 pos, u32 old, s32 idx, u32 mode) {
    SP -= 176;
    u32 d1 = SP + 40, d2 = SP + 48, outA = SP + 56, outB = SP + 88, dv = SP + 120, edge = SP + 128;
    s32 best = -1, which = -1, zone = 0;
    u32 objs = rd32(FREE_OBJECTS);
    s32 list[4] = { idx, rds16(objs + (u32)idx * 56 + 12), rds16(objs + (u32)idx * 56 + 14),
                    rds16(objs + (u32)idx * 56 + 16) };
    for (int k = 0; k < 4; k++) {
        if (list[k] < 0) continue;
        u32 e = rd32(FREE_OBJECTS) + (u32)list[k] * 56;
        for (int c = 0; c < 3; c++) {
            wr16(d1 + 2 * c, (u16)(rd32(pos + 4 * c) - rd32(e + 4 * c)));
            wr16(d2 + 2 * c, (u16)(rd32(old + 4 * c) - rd32(e + 4 * c)));
        }
        if (mode == 0) {
            wr32(SP + 16, outB + 8 * k); wr32(SP + 20, 1);
            s32 h = (s32)CALL4(FREE_MODEL_EDGE_HIT, rd32(rd32(e + 32) + 8), d1, d2, outA + 8 * k);
            if (h >= 0 && best < h) { best = h; which = k; }
            zone = rds16(r + 1840);
        } else if (mode == 1) {
            u32 o = rd32(e + 44), model = o ? rd32(o + 8) : 0;
            if (model == 0) continue;
            wr32(SP + 16, outB + 8 * k); wr32(SP + 20, 0);
            s32 h = (s32)CALL4(FREE_MODEL_EDGE_HIT, model, d1, d2, outA + 8 * k);
            if (h >= 0 && (best < 0 || h < best)) { best = h; which = k; }
            zone = rds16(r + 1842);
        }
    }
    if (which < 0) { SP += 176; return 0; }
    for (int c = 0; c < 3; c++) {
        wr16(dv + 2 * c, (u16)(rd32(old + 4 * c) - rd32(pos + 4 * c)));
        wr16(edge + 2 * c, (u16)(rd16(outB + 8 * which + 2 * c) - rd16(outA + 8 * which + 2 * c)));
    }
    if (zone == 30 || zone == 6 || zone == 76) CALL4(FREE_BUMP_SOFT, r, dv, edge, (u32)zone);
    else CALL4(FREE_BUMP, r, dv, edge, (u32)zone);
    SP += 176;
    return zone;
}
static void free_hud_draw_at_(void)       { free_hud_draw_at(A0, A1, A2); }
static void free_draw_number_(void)       { V0 = free_draw_number(A0, (s32)A1, A2, A3, (s32)game_arg(4)); }
static void free_draw_number3_red_(void)  { V0 = free_draw_number3_red(A0, (s32)A1, A2, A3); }
static void free_draw_time_(void)         { free_draw_time(A0, A1, A2, A3); }
static void free_draw_time_text_(void)    { free_draw_time_text(A0, A1, A2, A3); }
static void free_draw_value_pair_(void)   { free_draw_value_pair(A0, A1, A2, (s32)A3, (s32)game_arg(4)); }
static void free_segment_cross16_(void) { V0 = free_segment_cross16(A0, A1, A2, A3, game_arg(4)); }
static void free_model_edge_hit_(void)  { V0 = (u32)free_model_edge_hit(A0, A1, A2, A3, game_arg(4), (s32)game_arg(5)); }
static void free_object_collide_(void)  { V0 = (u32)free_object_collide(A0, A1, A2, (s32)A3, game_arg(4)); }

const GameFn game_free_de_sbc2_d[] = {
    { 0x8006FC94, 214, 0x6C647B7B, free_object_collide_,    "free_object_collide",    OUT_V0, 14420 },
    { 0x8006FFEC, 390, 0x5D350E43, free_model_edge_hit_,    "free_model_edge_hit",    OUT_V0, 4487 },
    { 0x80073174, 192, 0xD31AD4DE, free_segment_cross16_,   "free_segment_cross16",   OUT_V0, 61 },
    { 0x80076D20,  19, 0x51B8E947, free_hud_draw_at_,       "free_hud_draw_at",       0,      80 },
    { 0x80077A00, 111, 0xC9EAB565, free_draw_number_,       "free_draw_number",       OUT_V0, 226 },
    { 0x80077BBC, 128, 0x93BBA7AF, free_draw_number3_red_,  "free_draw_number3_red",  OUT_V0, 267 },
    { 0x800781C4, 480, 0xD169123E, free_draw_time_,         "free_draw_time",         0,      773 },
    { 0x80078944,  92, 0xF695C657, free_draw_time_text_,    "free_draw_time_text",    0,      738 },
    { 0x80078FC0, 239, 0x9882CD22, free_draw_value_pair_,   "free_draw_value_pair",   0,      218 },
    { 0 } };
