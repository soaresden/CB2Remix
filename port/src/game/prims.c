/* Primitives graphiques du jeu (exe) : remplissage des polygones à partir des sommets projetés, et sprites.
 *
 * Les trois routines « poly_*_set » sont en assembleur dans le jeu, appelées par les routines de rendu 3D avec des
 * registres à elles : a0 = primitive à remplir (rendue avancée dans a0), a1 = face du modèle, t0/t1/t2 = les trois
 * sommets déjà projetés. Face : +12 u16 CLUT, +14 u16 page de texture, +16 u32 couleur et code (faces plates),
 * +19 s8 code, +20 u32 adresse de l'entrée de la table d'ordre. Sommet : +8 u16 UV, +12 u32 couleur, +16 u32 XY. */
#include "../game.h"

/* chaîne la primitive p (len mots après l'en-tête) en tête de l'entrée ot */
static void link_prim(u32 ot_entry, u32 p, u32 len) {
    u32 next = rd32(ot_entry);
    wr32(ot_entry, p & 0x00ffffff);
    wr32(p, next | len << 24);
}

/* 0x8002510C : triangle texturé plat (POLY_FT3, 8 mots) */
static void poly_ft3_set(void) {
    u32 p = A0, f = A1, v0 = T0, v1 = T1, v2 = T2;
    wr32(p + 12, rd16(v0 + 8) | (u32)rd16(f + 12) << 16);   /* UV0 + CLUT */
    wr32(p + 20, rd16(v1 + 8) | (u32)rd16(f + 14) << 16);   /* UV1 + page */
    wr32(p + 28, rd16(v2 + 8));                             /* UV2 */
    wr32(p + 4, rd32(f + 16));                              /* couleur + code */
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 16, rd32(v1 + 16)); wr32(p + 24, rd32(v2 + 16));
    link_prim(rd32(f + 20), p, 7);
    A0 = p + 32;
}

/* 0x8002559C : triangle texturé ombré (POLY_GT3, 10 mots) ; le code est posé dans la couleur du 1er sommet */
static void poly_gt3_set(void) {
    u32 p = A0, f = A1, v0 = T0, v1 = T1, v2 = T2;
    wr32(p + 12, rd16(v0 + 8) | (u32)rd16(f + 12) << 16);
    wr32(p + 24, rd16(v1 + 8) | (u32)rd16(f + 14) << 16);
    wr32(p + 36, rd16(v2 + 8));
    wr8(v0 + 15, rd8(f + 19));
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 20, rd32(v1 + 16)); wr32(p + 32, rd32(v2 + 16));
    u32 ot = rd32(f + 20), next = rd32(ot);
    wr32(ot, p & 0x00ffffff);
    wr32(p + 4, rd32(v0 + 12)); wr32(p + 16, rd32(v1 + 12)); wr32(p + 28, rd32(v2 + 12));
    wr32(p, next | 9u << 24);
    A0 = p + 40;
}

/* 0x800383E4 : triangle ombré sans texture (POLY_G3, 7 mots) */
static void poly_g3_set(void) {
    u32 p = A0, f = A1, v0 = T0, v1 = T1, v2 = T2;
    wr8(v0 + 15, rd8(f + 19));
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 16, rd32(v1 + 16)); wr32(p + 24, rd32(v2 + 16));
    u32 ot = rd32(f + 20), next = rd32(ot);
    wr32(ot, p & 0x00ffffff);
    wr32(p + 4, rd32(v0 + 12)); wr32(p + 12, rd32(v1 + 12)); wr32(p + 20, rd32(v2 + 12));
    wr32(p, next | 6u << 24);
    A0 = p + 28;
}

/* 0x80038D58 : quadrilatère texturé plat (POLY_FT4, 10 mots) */
static void poly_ft4_set(void) {
    u32 p = A0, f = A1, v0 = T0, v1 = T1, v2 = T2, v3 = P->cpu.r[11];
    wr32(p + 12, rd16(v0 + 8) | (u32)rd16(f + 12) << 16);
    wr32(p + 20, rd16(v1 + 8) | (u32)rd16(f + 14) << 16);
    wr32(p + 28, rd16(v2 + 8));
    wr32(p + 36, rd16(v3 + 8));
    wr32(p + 4, rd32(f + 16));
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 16, rd32(v1 + 16)); wr32(p + 24, rd32(v2 + 16)); wr32(p + 32, rd32(v3 + 16));
    link_prim(rd32(f + 20), p, 9);
    A0 = p + 40;
}

/* 0x800398A4 : quadrilatère texturé ombré (POLY_GT4, 13 mots) */
static void poly_gt4_set(void) {
    u32 p = A0, f = A1, v0 = T0, v1 = T1, v2 = T2, v3 = P->cpu.r[11];
    u8 code = rd8(f + 19);
    wr32(p + 12, rd16(v0 + 8) | (u32)rd16(f + 12) << 16);
    wr32(p + 24, rd16(v1 + 8) | (u32)rd16(f + 14) << 16);
    wr32(p + 36, rd16(v2 + 8));
    wr32(p + 48, rd16(v3 + 8));
    wr8(v0 + 15, code);
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 20, rd32(v1 + 16)); wr32(p + 32, rd32(v2 + 16)); wr32(p + 44, rd32(v3 + 16));
    u32 ot = rd32(f + 20), next = rd32(ot);
    wr32(ot, p & 0x00ffffff);
    wr32(p + 4, rd32(v0 + 12)); wr32(p + 16, rd32(v1 + 12)); wr32(p + 28, rd32(v2 + 12)); wr32(p + 40, rd32(v3 + 12));
    wr32(p, next | 12u << 24);
    A0 = p + 52;
}

/* 0x80012BDC : ajoute un changement de page de texture (commande E1 du GPU) dans l'entrée ot ; les bits gardés
 * dépendent du type de GPU ; renvoie l'adresse qui suit */
#define GET_GRAPH_TYPE 0x800297A0u
static u32 tpage_add(u32 ot, u32 p, u32 tpage) {
    wr8(p + 3, 1);
    u32 mask = (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2) ? 0x27ff : 0x9ff;
    wr32(p + 4, 0xE1000000u | (tpage & mask));
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
    return p + 8;
}
static void tpage_add_(void) { V0 = tpage_add(A0, A1, A2); }

/* 0x800129C0 : ajoute un sprite 16 bits (SPRT) dans l'entrée ot ; img : u8 u, u8 v, u16 largeur, u16 hauteur,
 * u16 CLUT ; shade : gris (r = v = b) ; renvoie l'adresse qui suit le sprite */
static u32 sprite_add(u32 ot, u32 p, s16 x, s16 y, u32 img, u8 shade) {
    wr8(p + 3, 4); wr8(p + 7, 0x64);
    wr16(p + 16, rd16(img + 2)); wr16(p + 18, rd16(img + 4));
    wr8(p + 4, shade); wr8(p + 5, shade); wr8(p + 6, shade);
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y);
    wr8(p + 12, rd8(img)); wr8(p + 13, rd8(img + 1)); wr16(p + 14, rd16(img + 6));
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
    return p + 20;
}
static void sprite_add_(void) { V0 = sprite_add(A0, A1, (s16)A2, (s16)A3, game_arg(4), (u8)game_arg(5)); }

const GameFn game_prims[] = {
    { 0x8002510C, 31, 0x796A8A2C, poly_ft3_set, "poly_ft3_set", OUT_A0, 31 },
    { 0x8002559C, 37, 0x7E588D7B, poly_gt3_set, "poly_gt3_set", OUT_A0, 37 },
    { 0x800383E4, 25, 0x31CD36F9, poly_g3_set,  "poly_g3_set",  OUT_A0, 25 },
    { 0x80038D58, 35, 0xE4D42466, poly_ft4_set, "poly_ft4_set", OUT_A0, 35 },
    { 0x800398A4, 43, 0x9C3AC3AC, poly_gt4_set, "poly_gt4_set", OUT_A0, 43 },
    { 0x800129C0, 38, 0x02D698DE, sprite_add_,  "sprite_add",   OUT_V0, 38 },
    { 0x80012BDC, 49, 0x068A4C3D, tpage_add_,   "tpage_add",    OUT_V0, 56 },
    { 0 } };
