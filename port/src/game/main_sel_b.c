/* Overlay MAIN_SEL.BIN (programme « main_sel », chargé à 0x8005AEA8) : écrans de sélection (rider, planche, réglages).
 * Ici : petites vignettes du rider, modèles TMD convertis en primitives, ligne de réglage à flèches (choix 0 à 10
 * changé à gauche / droite) avec son cadre pulsant et son nom. Primitives : POLY_FT4 (10 mots), POLY_FT3 (8 mots). */
#include "../game.h"

/* exe */
#define PLAYER_RIDER(i) (0x80057408u + 10u * (i))   /* s16 : rider du joueur i (g_rider ; fiche de 10 octets) */
#define GAME_MODE       0x80057420u   /* s32 : mode de jeu choisi */
#define CHOICE_DEFAULT  0x8005741Cu   /* s16 : valeur de départ du choix à flèches (mode 0) */
#define CHOICE          0x8005741Eu   /* s16 : choix courant de la ligne à flèches (0 à 10) */
#define GET_DB          0x8002E228u   /* renvoie le côté du double tampon (s16 à 0x8005AE7C) */
#define GET_TPAGE       0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT        0x80028BDCu   /* GetClut(x, y) */
#define OPEN_TMD        0x8002C504u   /* OpenTMD(tmd, obj) : nombre de primitives du modèle */
#define READ_TMD        0x8002C544u   /* ReadTMD(prim) : primitive suivante (TMD_PRIM), 0 à la fin */
#define SPRINTF         0x80044D60u
#define PLAY_SFX        0x80015BFCu   /* joue un bruitage (numéro, volume) */
/* overlay main_sel */
#define PRIM_CUR        0x8007CFA8u   /* primitive en cours de remplissage (vignettes) */
#define PRIM_CUR2       0x8007D10Cu   /* primitive en cours de remplissage (ligne à flèches) */
#define PULSE_TABLE     0x8007A6E0u   /* 8 x u16 : agrandissement du cadre pulsant, par étape */
#define GLOW_STEP       0x8007D0F0u   /* s16 : étape du cadre pulsant (flèches) */
#define GLOW_TIMER      0x8007D0F4u   /* s16 : compteur d'images du cadre (flèches) */
#define NAME_STEP       0x8007D0F8u   /* s16 : étape du cadre pulsant (nom du choix) */
#define NAME_TIMER      0x8007D0FCu   /* s16 : compteur d'images du cadre (nom) */
#define PAD1_STATE      0x8007D17Eu   /* u16 : état de la manette 1 (bit 3 testé avant de lire les flèches) */
#define PAD2_STATE      0x8007D180u   /* u16 : état de la manette 2 */
#define PAD1_PRESSED    0x8007D186u   /* u16 : boutons tout juste appuyés, manette 1 (0x2000 droite, 0x8000 gauche) */
#define PAD2_PRESSED    0x8007D188u   /* u16 : idem, manette 2 */
#define S_NAME_FMT      0x8007A6F0u   /* format d'affichage du nom du choix */
#define CHOICE_NAMES    0x8007B080u   /* 11 x 26 octets : nom du choix sur deux lignes de 13 octets */
#define DRAW_LINE_LABEL 0x80072024u   /* dessine le libellé de la ligne de réglage */
#define DRAW_TEXT       0x8005E784u   /* dessine un texte (ot, prim, texte, x, y, surligné, ?) ; renvoie la suite */

/* chaîne la primitive p en tête de l'entrée de table d'ordre ot_entry (en gardant les octets de poids fort) */
static void ot_link(u32 ot_entry, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot_entry) & 0x00ffffff));
    wr32(ot_entry, (rd32(ot_entry) & 0xff000000) | (p & 0x00ffffff));
}
/* table d'ordre du côté courant du double tampon : tables = tableau de fiches de 20 octets (+4 : adresse de l'OT) */
static u32 ot_base(u32 tables, u32 db) { return rd32(tables + 20 * (u32)(s32)(s16)db + 4); }

/* en-tête POLY_FT4 + page et palette */
static void ft4_head(u32 p, u32 tpx, u32 tpy, u32 cx, u32 cy) {
    wr8(p + 3, 9); wr8(p + 7, 0x2C);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, tpx, tpy));
    wr16(p + 14, (u16)CALL2(GET_CLUT, cx, cy));
}
static void ft4_uv(u32 p, u8 u0, u8 v0, u8 u1, u8 v1) {
    wr8(p + 12, u0); wr8(p + 13, v0); wr8(p + 20, u1); wr8(p + 21, v0);
    wr8(p + 28, u0); wr8(p + 29, v1); wr8(p + 36, u1); wr8(p + 37, v1);
}
static void ft4_xy(u32 p, u32 x0, u32 y0, u32 x1, u32 y1) {
    wr16(p + 8, (u16)x0); wr16(p + 10, (u16)y0); wr16(p + 16, (u16)x1); wr16(p + 18, (u16)y0);
    wr16(p + 24, (u16)x0); wr16(p + 26, (u16)y1); wr16(p + 32, (u16)x1); wr16(p + 34, (u16)y1);
}
static void set_gray(u32 p, u8 c) { wr8(p + 4, c); wr8(p + 5, c); wr8(p + 6, c); }

/* 0x8006FC6C : vignette 32 x 16 du joueur `player` (image `frame` 0..3 ; 3 pour les riders cachés), centrée sur
 * (x, y) - (160, 128) ; claire quand `mode` vaut 3 ou 10 ; dans l'entrée 8186 de l'OT ; renvoie la primitive suivante */
static u32 main_sel_draw_rider_icon(u32 tables, u32 p, s16 player, u32 x, u32 y, s16 mode, s16 frame) {
    static const u8 U[4] = { 96, 0, 32, 64 }, V[4] = { 112, 128, 128, 128 };
    if (rds16(PLAYER_RIDER(player)) >= 5) frame = 3;
    u32 db = CALL0(GET_DB);
    wr32(PRIM_CUR, p);
    ft4_head(p, 320, 0, 880, 463);
    ft4_uv(p, U[frame], V[frame], (u8)(U[frame] + 32), (u8)(V[frame] + 16));
    ft4_xy(p, x - 160, y - 128, x - 128, y - 112);
    set_gray(p, (mode == 3 || mode == 10) ? 127 : 76);
    ot_link(ot_base(tables, db) + 0x7FE8, p);
    return p + 40;
}

/* 0x8006FF30 : autre vignette 32 x 16 du joueur (image `frame` 0..4 ; 3 pour le rider 5, 4 pour le rider 6) ;
 * claire (mode 3 ou 10), sombre (11) ou normale ; dans l'entrée 15 de l'OT */
static u32 main_sel_draw_rider_label(u32 tables, u32 p, s16 player, u32 x, u32 y, s16 mode, s16 frame) {
    static const u8 U[5] = { 0, 64, 32, 224, 224 }, V[5] = { 112, 112, 112, 176, 192 };
    s16 r = rds16(PLAYER_RIDER(player));
    if (r == 5) frame = 3;
    if (r == 6) frame = 4;
    u32 db = CALL0(GET_DB);
    wr32(PRIM_CUR, p);
    ft4_head(p, 320, 0, 880, 463);
    ft4_uv(p, U[frame], V[frame], (u8)(U[frame] + 31), (u8)(V[frame] + 15));
    ft4_xy(p, x - 160, y - 128, x - 128, y - 112);
    set_gray(p, (mode == 3 || mode == 10) ? 127 : mode == 11 ? 50 : 76);
    ot_link(ot_base(tables, db) + 60, p);
    return p + 40;
}

/* 0x80070928 : convertit les primitives d'un modèle TMD (80 au plus) en paires de POLY_FT4 (bloc de 112 octets :
 * deux quadrilatères puis les 4 sommets x, y, z) ; la texture dépend de `design` (page 768 ou 896, palette ligne
 * 491 + design, décalage dans la page) ; renvoie le nombre de primitives */
static s16 main_sel_tmd_to_ft4(u32 tmd, u32 out, s16 design) {
    SP -= 176;
    u32 prim = SP + 16;                         /* TMD_PRIM : +24 uv, +32 4 sommets (SVECTOR) */
    s32 n = (s32)CALL2(OPEN_TMD, tmd, 0);
    if (n > 80) n = 80;
    s32 d = design;
    u32 clut_y = (u32)(d + 491);
    s32 tpx = (d % 4 >= 2) ? 896 : 768;
    s32 dd = d < 16 ? d : d - 16;               /* au-delà de 15 : deuxième moitié de la page (y = 256) */
    u8 du = (u8)((dd % 2) << 7), dv = (u8)((dd / 4) << 6);
    for (s32 i = 0; i < n; i++, out += 112) {
        if (!CALL1(READ_TMD, prim)) break;
        wr8(out + 7, 0x2C); wr8(out + 47, 0x2C); wr8(out + 3, 9); wr8(out + 43, 9);
        u32 tpy = d < 16 ? 0 : 256;
        wr16(out + 22, (u16)CALL4(GET_TPAGE, 1, 0, (u32)tpx, tpy));
        wr16(out + 62, (u16)CALL4(GET_TPAGE, 1, 0, (u32)tpx, tpy));
        wr16(out + 14, (u16)CALL2(GET_CLUT, 768, clut_y));
        wr16(out + 54, (u16)CALL2(GET_CLUT, 768, clut_y));
        for (int q = 0; q < 2; q++)
            for (int k = 0; k < 4; k++) {
                wr8(out + 40 * q + 12 + 8 * k, (u8)(rd8(prim + 24 + 2 * k) + du));
                wr8(out + 40 * q + 13 + 8 * k, (u8)(rd8(prim + 25 + 2 * k) + dv));
            }
        for (int k = 0; k < 4; k++)
            for (int c = 0; c < 3; c++) wr16(out + 80 + 8 * k + 2 * c, rd16(prim + 32 + 8 * k + 2 * c));
    }
    SP += 176;
    return (s16)n;
}

/* 0x80070DF0 : convertit les primitives d'un modèle TMD (80 au plus) en paires de POLY_FT3 (bloc de 88 octets :
 * deux triangles puis les 3 sommets x, y, z), avec la page et la palette du modèle ; renvoie le nombre */
static s16 main_sel_tmd_to_ft3(u32 tmd, u32 out) {
    SP -= 168;
    u32 prim = SP + 16;                         /* TMD_PRIM : +20 page, +22 palette, +24 uv, +32 sommets */
    s32 n = (s32)CALL2(OPEN_TMD, tmd, 0);
    if (n > 80) n = 80;
    for (s32 i = 0; i < n; i++, out += 88) {
        if (!CALL1(READ_TMD, prim)) break;
        wr8(out + 3, 7); wr8(out + 7, 0x24); wr8(out + 35, 7); wr8(out + 39, 0x24);
        wr16(out + 22, rd16(prim + 20)); wr16(out + 54, rd16(prim + 20));
        wr16(out + 14, rd16(prim + 22)); wr16(out + 46, rd16(prim + 22));
        for (int q = 0; q < 2; q++)
            for (int k = 0; k < 3; k++) {
                wr8(out + 32 * q + 12 + 8 * k, rd8(prim + 24 + 2 * k));
                wr8(out + 32 * q + 13 + 8 * k, rd8(prim + 25 + 2 * k));
            }
        for (int k = 0; k < 3; k++)
            for (int c = 0; c < 3; c++) wr16(out + 64 + 8 * k + 2 * c, rd16(prim + 32 + 8 * k + 2 * c));
    }
    SP += 168;
    return (s16)n;
}

/* fait avancer un cadre pulsant (étape 0..7, remise à zéro toutes les 31 images) s'il est actif, sinon le remet à 0 */
static void pulse_step(u32 step, u32 timer, int active) {
    if (!active) { wr16(step, 0); wr16(timer, 0); return; }
    wr16(step, (u16)(rd16(step) + 1));
    if (rds16(step) >= 8) wr16(step, 7);
    wr16(timer, (u16)(rd16(timer) + 1));
    if (rds16(timer) >= 31) { wr16(timer, 0); wr16(step, 0); }
}

/* change le choix de +1 (droite) ou -1 (gauche) entre 0 et 10, avec un bruitage */
static void choice_move(u16 pressed) {
    s16 c = rds16(CHOICE);
    if (pressed & 0x2000) {
        if (c >= 10) return;
        c++;
    } else if (pressed & 0x8000) {
        if (c <= 0) return;
        c--;
    } else return;
    wr16(CHOICE, (u16)c);
    CALL2(PLAY_SFX, 3, 127);
}

/* 0x80071BE8 : ligne de réglage à flèches (ligne active quand line & 15 = 5) : dans les modes 2, 3 et 4, gauche /
 * droite changent le choix (mode 3 : manettes 1 et 2) ; puis dessine le libellé, le cadre et le nom du choix */
static u32 main_sel_choice_line(u32 tables, u32 p, u32 line) {
    s32 mode = rds32(GAME_MODE);
    if (mode == 3) {
        if (((rd16(PAD1_STATE) & 8) || (rd16(PAD2_STATE) & 8)) && (line & 15) == 5)
            choice_move(rd16(PAD1_PRESSED) | rd16(PAD2_PRESSED));
    } else if (mode == 2 || mode == 4) {
        if ((rd16(PAD1_STATE) & 8) && (line & 15) == 5) choice_move(rd16(PAD1_PRESSED));
    }
    if ((line & 15) == 13) line = 5;
    u32 sel = (u32)(s32)(s16)line;
    SP -= 72;
    p = CALL3(DRAW_LINE_LABEL, tables, p, sel);
    wr32(SP + 16, 8);
    p = CALL4(0x800726A0u, tables, p, sel, 205);
    p = CALL3(0x80072AD8u, tables, p, sel);
    SP += 72;
    return p;
}

/* 0x800726A0 : cadre pulsant 112 x 48 autour de (x, y) (modes 2, 3 et 4 seulement) ; il pulse quand sel = 1 ;
 * clair (sel 1 ou 9, entrée 8186 de l'OT), sombre (11) ou normal (entrée 8190) ; renvoie la primitive suivante */
static u32 main_sel_draw_glow(u32 tables, u32 p, s16 sel, u32 x, u32 y) {
    s32 mode = rds32(GAME_MODE);
    if (!(mode == 2 || mode == 3 || mode == 4)) return p;
    pulse_step(GLOW_STEP, GLOW_TIMER, sel == 1);
    u32 db = CALL0(GET_DB);
    wr32(PRIM_CUR2, p);
    ft4_head(p, 448, 256, 784, 455);
    ft4_uv(p, 144, 144, 255, 191);
    u32 g = rd16(PULSE_TABLE + 2 * (s32)rds16(GLOW_STEP));
    ft4_xy(p, x - (g + 160), y - (g + 128), x + (g - 48), y + (g - 80));
    u32 entry;
    if (sel == 1 || sel == 9) { set_gray(p, 127); entry = 0x7FE8; }
    else { set_gray(p, sel == 11 ? 50 : 76); entry = 0x7FF8; }
    ot_link(ot_base(tables, db) + entry, p);
    return p + 40;
}

/* 0x80072AD8 : nom du choix courant (une ou deux lignes de texte) sur un cadre pulsant (quand sel = 5) ; certains
 * modes imposent le choix (0 : valeur de départ, 5 : 11, 7 : 13, 8 : 12) ; renvoie la primitive suivante */
static u32 main_sel_draw_choice_name(u32 tables, u32 p, s16 sel) {
    switch (rds32(GAME_MODE)) {
    case 0: wr16(CHOICE, rd16(CHOICE_DEFAULT)); break;
    case 5: wr16(CHOICE, 11); break;
    case 7: wr16(CHOICE, 13); break;
    case 8: wr16(CHOICE, 12); break;
    }
    pulse_step(NAME_STEP, NAME_TIMER, sel == 5);
    u32 db = CALL0(GET_DB);
    wr32(PRIM_CUR2, p);
    ft4_head(p, 448, 256, 768, 455);
    ft4_uv(p, 0, 144, 143, 191);
    u32 g = rd16(PULSE_TABLE + 2 * (s32)rds16(NAME_STEP));
    ft4_xy(p, (u32)-60 - g, 60 - g, g + 84, g + 108);
    u32 hi, entry;
    if (sel == 5) { set_gray(p, 127); entry = 0x7FEC; hi = 1; }
    else { set_gray(p, sel == 11 ? 50 : 76); entry = 0x7FF0; hi = 0; }
    ot_link(ot_base(tables, db) + entry, p);
    p += 40;
    SP -= 112;
    u32 buf = SP + 48;
    wr32(SP + 20, hi); wr32(SP + 24, 0);
    u32 name = CHOICE_NAMES + 26 * (u32)(s32)rds16(CHOICE);
    CALL3(SPRINTF, buf, S_NAME_FMT, name);
    if (rd8(CHOICE_NAMES + 13 + 26 * (u32)(s32)rds16(CHOICE)) == 0) {        /* une seule ligne */
        wr32(SP + 16, 206);
        p = CALL4(DRAW_TEXT, tables, p, buf, 112);
    } else {
        wr32(SP + 16, 198);
        p = CALL4(DRAW_TEXT, tables, p, buf, 112);
        CALL3(SPRINTF, buf, S_NAME_FMT, CHOICE_NAMES + 26 * (u32)(s32)rds16(CHOICE) + 13);
        wr32(SP + 16, 214); wr32(SP + 20, hi); wr32(SP + 24, 0);
        p = CALL4(DRAW_TEXT, tables, p, buf, 112);
    }
    SP += 112;
    return p;
}

static void main_sel_draw_rider_icon_(void)  { V0 = main_sel_draw_rider_icon(A0, A1, (s16)A2, A3, game_arg(4), (s16)game_arg(5), (s16)game_arg(6)); }
static void main_sel_draw_rider_label_(void) { V0 = main_sel_draw_rider_label(A0, A1, (s16)A2, A3, game_arg(4), (s16)game_arg(5), (s16)game_arg(6)); }
static void main_sel_tmd_to_ft4_(void)       { V0 = (u32)(s32)main_sel_tmd_to_ft4(A0, A1, (s16)A2); }
static void main_sel_tmd_to_ft3_(void)       { V0 = (u32)(s32)main_sel_tmd_to_ft3(A0, A1); }
static void main_sel_choice_line_(void)      { V0 = main_sel_choice_line(A0, A1, A2); }
static void main_sel_draw_glow_(void)        { V0 = main_sel_draw_glow(A0, A1, (s16)A2, A3, game_arg(4) & 0xffff); }
static void main_sel_draw_choice_name_(void) { V0 = main_sel_draw_choice_name(A0, A1, (s16)A2); }

const GameFn game_main_sel_b[] = {
    { 0x8006FC6C, 177, 0x3206FD7C, main_sel_draw_rider_icon_,  "main_sel_draw_rider_icon",  OUT_V0, 234 },
    { 0x8006FF30, 187, 0x8830EDAE, main_sel_draw_rider_label_, "main_sel_draw_rider_label", OUT_V0, 241 },
    { 0x80070928, 306, 0x4B250A83, main_sel_tmd_to_ft4_,       "main_sel_tmd_to_ft4",       OUT_V0, 12564 },
    { 0x80070DF0, 117, 0x1AC34BFB, main_sel_tmd_to_ft3_,       "main_sel_tmd_to_ft3",       OUT_V0, 41077 },
    { 0x80071BE8, 121, 0x5E36C6C1, main_sel_choice_line_,      "main_sel_choice_line",      OUT_V0, 3601 },
    { 0x800726A0, 270, 0x955265A6, main_sel_draw_glow_,        "main_sel_draw_glow",        OUT_V0, 51 },
    { 0x80072AD8, 344, 0xC14CBD57, main_sel_draw_choice_name_, "main_sel_draw_choice_name", OUT_V0, 3092 },
    { 0 } };
