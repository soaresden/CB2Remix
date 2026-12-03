/* Overlay MAIN_SEL.BIN (menus de sélection), suite : fiche du rider (portrait, nom, six barres de caractéristiques
 * avec leurs étiquettes), petites icônes, pièces de menu, quadrilatère qui s'envole en tournant (transition entre
 * deux écrans), tremblement de l'écran et rotation d'une palette.
 *
 * Mêmes conventions que main_sel_a.c : deux GsOT de 20 octets indexées par le tampon actif, primitives remplies à la
 * main (POLY_FT4 de 40 octets, POLY_F4 de 24 octets), coordonnées d'écran centrées (-160, -128).
 *
 * Pas traduites : 0x8005BFD0 (fin d'image : attend le GPU et la VSync), et les boucles d'écran qui l'appellent à
 * chaque image : 0x80060200, 0x80061020 (sel_drawBoarderStats), 0x8006198C. */
#include "../game.h"

/* --- fonctions de l'exe */
#define GET_TPAGE          0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT           0x80028BDCu   /* GetClut(x, y) */
#define DRAW_SYNC          0x800298B8u
#define LOAD_IMAGE         0x80029B7Cu   /* LoadImage(rect, pixels) */
#define STORE_IMAGE        0x80029BE0u   /* StoreImage(rect, pixels) */
#define MOVE_IMAGE         0x80029C44u   /* MoveImage(rect, x, y) */
#define GS_GET_ACTIVE_BUFF 0x8002E228u   /* tampon actif (0 ou 1) */
#define ROT_MATRIX         0x8002077Cu   /* RotMatrix(rotation, m) */
#define APPLY_MATRIX_SV    0x8001FFECu   /* ApplyMatrixSV(m, v, r) */
#define PLAY_SFX           0x80015BFCu   /* joue un bruitage (numéro, volume) */

/* --- fonctions de l'overlay */
#define MS_RIDER_FRAME     0x80062D30u   /* main_sel_rider_frame (ots, p, x, y, mode) */
#define MS_RIDER_PORTRAIT  0x80063324u   /* main_sel_rider_portrait (ots, p, x, y, mode, rider) */
#define MS_RIDER_NAME      0x800637A4u   /* main_sel_rider_name (ots, p, x, y, mode, rider) */
#define MS_STAT_LABEL      0x8005CC78u   /* main_sel_stat_label (plus bas) */
#define MS_STAT_BAR        0x8005C6F4u   /* main_sel_stat_bar (plus bas) */
#define MS_TITLE_SPRITE    0x80063164u   /* main_sel_title_sprite (plus bas) */
#define MS_RIDER_MODEL     0x80064BC4u   /* inconnue : modèle 3D du rider (ots, perso, 0, 1, a, b) ; avance GS_PACKET_P */

/* --- variables */
#define GS_PACKET_P     0x80058E0Cu  /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define GS_DISPENV      0x80058F40u  /* DISPENV de la libgs : +10 = screen.y */
#define SEL_PRIM        0x8007B230u  /* u32 : primitive en cours (icônes, étiquettes, pièces du menu) */
#define BAR_PRIM        0x8007B234u  /* u32 : primitive en cours (tranches des barres de caractéristiques) */
#define CLUT_SAVE       0x8007B238u  /* 1 pixel : couleur gardée pendant la rotation de palette */
#define RIDER_PRIM      0x8007B30Cu  /* u32 : primitive en cours (panneau du rider) */
#define RIDER_CHAR      0x8007B310u  /* s16[] : personnage (portrait, nom, caractéristiques) de chaque rider */
#define MS_ORDER        0x8007B31Cu  /* s16[6] : étiquette de chaque caractéristique (3, 4, 5, 6, 7, 0) */
#define CHAR_STATS      0x8007B328u  /* s16[7][6] : caractéristiques de chaque personnage (MS_SCENE_TABLE) */
#define STAT_POS        0x8007B37Cu  /* s16[6][2] : position (x, y) de chaque caractéristique (MS_SCENE_PAIRS) */
#define STAT_COLORS     0x8007B394u  /* 3 x { r, g, b, -, r, g, b, - } : couleurs de début et de fin des barres */
#define MODEL_ARG_A     0x8007C400u  /* passés au modèle du rider */
#define MODEL_ARG_B     0x8007C410u
#define BAR_HEIGHTS     0x8007A260u  /* s16[10] : hauteur de chaque tranche d'une barre */
#define SHAKE_STEP      0x8007AFF0u  /* s16 : étape du tremblement de l'écran (0..15) */
#define SHAKE_TABLE     0x8007A27Cu  /* s16[16] : décalage vertical de l'écran à chaque étape */
/* quadrilatère qui s'envole : un état par emplacement k (0..5) */
#define FLY_STEP        0x8007B268u  /* s16[6] : étape (0..9 en vol ; 10 = fini, repart au prochain appel) */
#define FLY_X           0x8007B274u  /* s16[6] : coin gauche + 160 */
#define FLY_Y           0x8007B280u  /* s16[6] : coin haut + 128 */
#define FLY_DX          0x8007B28Cu  /* s16[6] : pas horizontal vers le centre (160, 120), sur 10 étapes */
#define FLY_DY          0x8007B298u  /* s16[6] : pas vertical */
#define FLY_W           0x8007B2A4u  /* s16[6] : largeur */
#define FLY_H           0x8007B2B0u  /* s16[6] : hauteur */
#define FLY_GROW        0x8007B2BCu  /* s16[6] : agrandissement (0 ou 140 au départ, +-14 par étape) */
#define FLY_ROT         0x8007B2C8u  /* SVECTOR[6] : rotation (z tourne de +-410 par étape) */

/* chaîne la primitive p en tête de l'entrée (off = octets) de la table d'ordre du tampon buf */
static void ot_add(u32 ots, s16 buf, u32 off, u32 p) {
    u32 ot = ots + (u32)(s32)buf * 20;
    u32 tag = rd32(ot + 4) + off;
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(tag) & 0x00ffffffu));
    tag = rd32(ot + 4) + off;
    wr32(tag, (rd32(tag) & 0xff000000u) | (p & 0x00ffffffu));
}

/* commence une POLY_FT4 (9 mots après l'en-tête, code 0x2C) et la note comme primitive en cours */
static void ft4_begin(u32 cur, u32 p) {
    wr32(cur, p);
    wr8(p + 3, 9);
    wr8(p + 7, 0x2C);
}
static void ft4_rgb(u32 p, u8 c) { wr8(p + 4, c); wr8(p + 5, c); wr8(p + 6, c); }
static void ft4_uv(u32 p, int k, u32 u, u32 v) { wr8(p + 12 + 8 * k, (u8)u); wr8(p + 13 + 8 * k, (u8)v); }
static void ft4_xy(u32 p, int k, u32 x, u32 y) { wr16(p + 8 + 8 * k, (u16)x); wr16(p + 10 + 8 * k, (u16)y); }
/* rectangle (u, v, largeur, hauteur) de la texture et (x, y, largeur, hauteur) de l'écran */
static void ft4_rect(u32 p, u32 u, u32 v, u32 tw, u32 th, u32 x, u32 y, u32 w, u32 h) {
    ft4_uv(p, 0, u, v); ft4_uv(p, 1, u + tw, v); ft4_uv(p, 2, u, v + th); ft4_uv(p, 3, u + tw, v + th);
    ft4_xy(p, 0, x, y); ft4_xy(p, 1, x + w, y); ft4_xy(p, 2, x, y + h); ft4_xy(p, 3, x + w, y + h);
}

/* appel avec des arguments 5 à 7 posés dans le cadre de pile déjà réservé (SP + 16…) */
static u32 call_stack(u32 fn, u32 a, u32 b, u32 c, u32 d, int n, u32 e, u32 f, u32 g) {
    if (n > 4) wr32(SP + 16, e);
    if (n > 5) wr32(SP + 20, f);
    if (n > 6) wr32(SP + 24, g);
    return CALL4(fn, a, b, c, d);
}

/* 0x8005C490 : petite icône 16 x 16 (page 576,256, palette 976,455) en (x, y) ; deux images (alt : la première),
 * entrée 10 de la table d'ordre ; renvoie la primitive suivante */
static u32 main_sel_icon(u32 ots, u32 p, u32 x, u32 y, u32 alt) {
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(SEL_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 576, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 976, 455));
    ft4_rgb(p, 127);
    u32 v = (alt & 0xffff) ? 0 : 16;
    ft4_uv(p, 0, 240, v); ft4_uv(p, 1, 255, v); ft4_uv(p, 2, 240, v + 15); ft4_uv(p, 3, 255, v + 15);
    ft4_xy(p, 0, x - 160, y - 128); ft4_xy(p, 1, x - 144, y - 128);
    ft4_xy(p, 2, x - 160, y - 112); ft4_xy(p, 3, x - 144, y - 112);
    ot_add(ots, buf, 40, p);
    return p + 40;
}

/* une tranche de barre (POLY_F4 semi-transparente, 24 octets) : couleur c0 + i * d, de x0 à x1, hauteur h au-dessus
 * de y ; entrée 14 de la table d'ordre */
static void bar_slice(u32 ots, s16 buf, u32 p, u32 cols, s32 i, s16 dr, s16 dg, s16 db,
                      u32 x0, u32 x1, u32 y, u32 h) {
    wr32(BAR_PRIM, p);
    wr8(p + 3, 5);
    wr8(p + 7, 0x28);
    wr8(p + 7, rd8(p + 7) | 2);
    wr8(p + 4, (u8)(rd8(cols) + (u32)(i * dr)));
    wr8(p + 5, (u8)(rd8(cols + 1) + (u32)(i * dg)));
    wr8(p + 6, (u8)(rd8(cols + 2) + (u32)(i * db)));
    u32 top = y - (h + 128);
    wr16(p + 8, (u16)x0);  wr16(p + 10, (u16)top);
    wr16(p + 12, (u16)x1); wr16(p + 14, (u16)top);
    wr16(p + 16, (u16)x0); wr16(p + 18, (u16)(y - 128));
    wr16(p + 20, (u16)x1); wr16(p + 22, (u16)(y - 128));
    ot_add(ots, buf, 56, p);
}

/* 0x8005C6F4 : barre de caractéristique de longueur n pixels, partant de (x, y) vers la gauche (vers la droite si
 * right) : tranches de 8 pixels tous les 9 pixels, de plus en plus hautes (BAR_HEIGHTS), en dégradé de la couleur
 * cols[0..2] vers cols[4..6] en 10 pas ; la dernière tranche, incomplète, fait le reste ; renvoie la suite */
static u32 main_sel_stat_bar(u32 ots, u32 p, u32 x, u32 y, u32 n_, u32 right, u32 cols) {
    SP -= 128;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    s32 lo, hi, dir;                     /* bord gauche / droit de la tranche (en pas de 1), sens de la barre */
    if (right & 0xffff) { lo = 0; hi = 1; dir = 1; }
    else { lo = -1; hi = 0; dir = -1; }
    s16 dr = (s16)(((s32)rd8(cols + 4) - (s32)rd8(cols)) / 10);
    s16 dg = (s16)(((s32)rd8(cols + 5) - (s32)rd8(cols + 1)) / 10);
    s16 db = (s16)(((s32)rd8(cols + 6) - (s32)rd8(cols + 2)) / 10);
    s16 n = (s16)n_;
    s16 full = (s16)(n / 9);
    s32 i;
    for (i = 0; i < full; i++) {
        u32 off = (u32)(i * dir * 9);
        bar_slice(ots, buf, p, cols, i, dr, dg, db, x + (u32)(lo * 8) - 160 + off, x + (u32)(hi * 8) - 160 + off,
                  y, rd16(BAR_HEIGHTS + 2 * i));
        p += 24;
    }
    s32 rest = n - full * 9;
    if ((s16)rest != 0) {
        i = full;
        u32 off = (u32)(i * dir * 9);
        bar_slice(ots, buf, p, cols, i, dr, dg, db, x + (u32)(lo * rest) - 160 + off,
                  x + (u32)(hi * rest) - 160 + off, y, rd16(BAR_HEIGHTS + 2 * i));
        p += 24;
    }
    SP += 128;
    return p;
}

/* 0x8005CC78 : étiquette d'une caractéristique (80 x 12, page 576,256, palette 1008,455), image n (0..7) ;
 * entrée 13 de la table d'ordre ; renvoie la primitive suivante */
static u32 main_sel_stat_label(u32 ots, u32 p, u32 x, u32 y, u32 n) {
    static const u16 u[8] = { 160, 160, 160, 160, 160, 160, 112, 112 };
    static const u16 v[8] = { 0, 12, 24, 36, 48, 60, 232, 244 };
    s32 k = (s16)n;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(SEL_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 576, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 1008, 455));
    ft4_rgb(p, 127);
    ft4_rect(p, u[k], v[k], 79, 11, x - 160, y - 128, 80, 12);
    ot_add(ots, buf, 52, p);
    return p + 40;
}

/* 0x8005D6C4 : trois pièces de menu (page 384,0) ; celle de numéro sel est sombre (76), les autres claires ;
 * la première dans l'entrée 2 de la table d'ordre, les autres dans l'entrée 1 ; renvoie la primitive suivante */
static u32 main_sel_menu_pieces(u32 ots, u32 p, u32 sel) {
    static const s16 cx[3] = { 992, 1008, 1008 };
    static const s16 u[3] = { 200, 136, 168 }, v[3] = { 192, 208, 208 }, w[3] = { 56, 32, 32 }, h[3] = { 64, 32, 32 };
    static const s16 x[3] = { -28, -32, 0 }, y[3] = { -40, -8, -8 };
    SP -= 136;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (s32 i = 0; i < 3; i++) {
        ft4_begin(SEL_PRIM, p);
        wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 384, 0));
        wr16(p + 14, (u16)CALL2(GET_CLUT, (u32)(s32)cx[i], 464));
        ft4_uv(p, 0, (u32)u[i], (u32)v[i]);
        ft4_uv(p, 1, (u32)(u[i] + w[i] - 1), (u32)v[i]);
        ft4_uv(p, 2, (u32)u[i], (u32)(v[i] + h[i] - 1));
        ft4_uv(p, 3, (u32)(u[i] + w[i] - 1), (u32)(v[i] + h[i] - 1));
        ft4_xy(p, 0, (u32)x[i], (u32)y[i]); ft4_xy(p, 1, (u32)(x[i] + w[i]), (u32)y[i]);
        ft4_xy(p, 2, (u32)x[i], (u32)(y[i] + h[i])); ft4_xy(p, 3, (u32)(x[i] + w[i]), (u32)(y[i] + h[i]));
        ft4_rgb(p, i == (s16)sel ? 76 : 127);
        ot_add(ots, buf, i != 0 ? 4 : 8, p);
        p += 40;
    }
    SP += 136;
    return p;
}

/* 0x8005DAC4 : fait tourner d'un cran 12 couleurs de palette en mémoire vidéo (ligne 455, x 977..988) : la dernière
 * est gardée, les 11 autres glissent d'un pixel à droite, puis la gardée revient en tête */
static void main_sel_cycle_palette(void) {
    SP -= 40;
    u32 rect = SP + 16;
    wr16(rect, 988); wr16(rect + 2, 455); wr16(rect + 4, 1); wr16(rect + 6, 1);
    CALL2(STORE_IMAGE, rect, CLUT_SAVE);
    wr16(rect, 977); wr16(rect + 4, 11);
    CALL3(MOVE_IMAGE, rect, 978, 455);
    wr16(rect, 977); wr16(rect + 4, 1);
    CALL2(LOAD_IMAGE, rect, CLUT_SAVE);
    CALL1(DRAW_SYNC, 0);
    SP += 40;
}

/* 0x8005DC54 : une étape du tremblement de l'écran (15 étapes : décalage vertical de l'affichage) ; renvoie 1 à la
 * dernière */
static u32 main_sel_shake_screen(void) {
    if (rds16(SHAKE_STEP) == 15) wr16(SHAKE_STEP, 0);
    s16 i = rds16(SHAKE_STEP);
    wr16(SHAKE_STEP, (u16)(i + 1));
    wr16(GS_DISPENV + 10, (u16)(rd16(SHAKE_TABLE + 2 * i) + 16));
    return (s16)(i + 1) == 15;
}

/* 0x8005DD48 : quadrilatère (POLY_FT4 déjà prêt, p) qui s'envole en tournant (emplacement k) : au premier appel, il
 * part du rectangle rect (x, y, largeur, hauteur) ; en 10 étapes il glisse vers le centre de l'écran en tournant et
 * grandit (dir = 0 : il s'éloigne du rectangle) ou rapetisse (dir != 0 : il revient s'y poser) ; entrée 1 de la
 * table d'ordre. Renvoie 1 à la fin du vol (bruitage 7 quand dir = 1, pour les emplacements 0 à 3) */
static u32 main_sel_fly_quad(u32 ots, u32 rect, u32 dir_, u32 slot, u32 p) {
    SP -= 136;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    s32 k = (s16)slot;
    s16 dir = (s16)dir_;
    u32 o = 2 * (u32)k;
    if (rds16(FLY_STEP + o) == 10) {                        /* départ */
        wr16(FLY_ROT + 8 * k, 0); wr16(FLY_ROT + 8 * k + 2, 0); wr16(FLY_ROT + 8 * k + 4, 0);
        wr16(FLY_STEP + o, 0);
        wr16(FLY_W + o, rd16(rect + 4));
        wr16(FLY_H + o, rd16(rect + 6));
        wr16(FLY_X + o, (u16)(rd16(rect) + 160));
        wr16(FLY_Y + o, (u16)(rd16(rect + 2) + 128));
        wr16(FLY_DX + o, (u16)((160 - (rds16(FLY_X + o) + rds16(FLY_W + o) / 2)) / 10));
        wr16(FLY_DY + o, (u16)((120 - (rds16(FLY_Y + o) + rds16(FLY_H + o) / 2)) / 10));
        wr16(FLY_GROW + o, dir ? 140 : 0);
    }
    if (dir == 0) {
        wr16(FLY_ROT + 8 * k + 4, (u16)(rd16(FLY_ROT + 8 * k + 4) + 410));
        wr16(FLY_GROW + o, (u16)(rd16(FLY_GROW + o) + 14));
    } else {
        wr16(FLY_ROT + 8 * k + 4, (u16)(rd16(FLY_ROT + 8 * k + 4) - 410));
        wr16(FLY_GROW + o, (u16)(rd16(FLY_GROW + o) - 14));
    }
    u32 m = SP + 16, out = SP + 48, sv = SP + 80;           /* MATRIX, 4 SVECTOR tournés, SVECTOR d'entrée */
    CALL2(ROT_MATRIX, FLY_ROT + 8 * k, m);
    u32 hw = (u32)(rds16(FLY_W + o) / 2), hh = (u32)(rds16(FLY_H + o) / 2), g = rd16(FLY_GROW + o);
    for (int c = 0; c < 4; c++) {                           /* coins agrandis de g, autour du centre */
        u32 cx = (c & 1) ? g + hw : 0 - hw - g;
        u32 cy = (c & 2) ? g + hh : 0 - hh - g;
        wr16(sv, (u16)cx); wr16(sv + 2, (u16)cy); wr16(sv + 4, 0);
        CALL3(APPLY_MATRIX_SV, m, sv, out + 8 * c);
    }
    ft4_rgb(p, 127);
    u32 t = dir == 0 ? (u32)rds16(FLY_STEP + o) : (u32)(10 - rds16(FLY_STEP + o));
    u32 ox = rd16(FLY_X + o) - 160 + hw + t * (u32)rds16(FLY_DX + o);
    u32 oy = rd16(FLY_Y + o) - 128 + hh + t * (u32)rds16(FLY_DY + o);
    for (int c = 0; c < 4; c++)
        ft4_xy(p, c, rd16(out + 8 * c) + ox, rd16(out + 8 * c + 2) + oy);
    ot_add(ots, buf, 4, p);
    u16 step = (u16)(rd16(FLY_STEP + o) + 1);
    wr16(FLY_STEP + o, step);
    u32 r = 0;
    if ((s16)step == 10) {
        if (dir == 1 && k < 4) CALL2(PLAY_SFX, 7, 127);
        r = 1;
    }
    SP += 136;
    return r;
}

/* fiche du rider (commune à 0x800625E4 et 0x8006283C) : portrait, nom, puis les six caractéristiques (étiquette et
 * barre : les trois premières à gauche, vers la gauche ; les trois autres vers la droite), puis le modèle 3D ;
 * stat(i) donne la longueur de la barre i */
static u32 boarder_info(u32 ots, u32 p, s16 rider, s32 (*stat)(u32, s32), u32 ctx) {
    s16 ch = rds16(RIDER_CHAR + 2 * rider);
    p = call_stack(MS_RIDER_PORTRAIT, ots, p, 220, 16, 6, 10, (u32)(s32)ch, 0);
    p = call_stack(MS_RIDER_NAME, ots, p, 257, 58, 6, 10, (u32)(s32)rds16(RIDER_CHAR + 2 * rider), 0);
    for (s32 i = 0; i < 6; i++) {
        s16 x = rds16(STAT_POS + 4 * i), y = rds16(STAT_POS + 4 * i + 2);
        p = call_stack(MS_STAT_LABEL, ots, p, (u32)(s32)x, (u32)(s32)y, 5, (u32)(s32)rds16(MS_ORDER + 2 * i), 0, 0);
        u32 cols = STAT_COLORS + 8 * (u32)(i % 3);
        if (i < 3)
            p = call_stack(MS_STAT_BAR, ots, p, (u32)(s32)(s16)(x + 80), (u32)(s32)y, 7, (u32)stat(ctx, i), 0, cols);
        else
            p = call_stack(MS_STAT_BAR, ots, p, (u32)(s32)x, (u32)(s32)y, 7, (u32)stat(ctx, i), 1, cols);
    }
    wr32(GS_PACKET_P, p);
    call_stack(MS_RIDER_MODEL, ots, (u32)(s32)rds16(RIDER_CHAR + 2 * rider), 0, 1, 6, MODEL_ARG_A, MODEL_ARG_B, 0);
    return rd32(GS_PACKET_P);
}

static s32 stat_from_array(u32 stats, s32 i) { return rds16(stats + 2 * i); }
static s32 stat_from_table(u32 rider_slot, s32 i) {
    s32 ch = rds16(rider_slot);
    return (s16)(rds16(CHAR_STATS + 12 * ch + 2 * i) * 9);
}

/* 0x800625E4 (sel_drawBoarderInfo) : fiche du rider avec les caractéristiques stats[6] (en pixels) ; framed : avec
 * le cadre du panneau du rider ; renvoie la primitive suivante */
static u32 main_sel_draw_boarder_info(u32 ots, u32 p, u32 rider, u32 stats, u32 framed) {
    SP -= 80;
    if ((s16)framed != 0) p = call_stack(MS_RIDER_FRAME, ots, p, 4, 16, 5, 10, 0, 0);
    p = boarder_info(ots, p, (s16)rider, stat_from_array, stats);
    SP += 80;
    return p;
}

/* 0x8006283C : même fiche, caractéristiques du personnage (CHAR_STATS, 9 pixels par point) ; framed : avec le cadre
 * et le titre */
static u32 main_sel_draw_boarder_card(u32 ots, u32 p, u32 rider, u32 framed) {
    SP -= 72;
    if (framed & 0xffff) {
        p = call_stack(MS_RIDER_FRAME, ots, p, 4, 16, 5, 10, 0, 0);
        p = CALL2(MS_TITLE_SPRITE, ots, p);
    }
    s16 r = (s16)rider;
    p = boarder_info(ots, p, r, stat_from_table, RIDER_CHAR + 2 * r);
    SP += 72;
    return p;
}

/* 0x80063164 : titre du panneau du rider (80 x 24, page 576,256, palette 1008,463) en (-80, -104), au fond de la
 * table d'ordre (entrée 8184) ; renvoie la primitive suivante */
static u32 main_sel_title_sprite(u32 ots, u32 p) {
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(RIDER_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 576, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 1008, 463));
    ft4_rect(p, 80, 24, 80, 24, (u32)-80, (u32)-104, 80, 24);
    ft4_rgb(p, 127);
    ot_add(ots, buf, 32736, p);
    return p + 40;
}

/* 0x80063AEC : trois pièces du panneau du rider (page 320,0) ; layout choisit la disposition des deux premières
 * (et l'image de la troisième) ; entrée 1 de la table d'ordre ; renvoie la primitive suivante */
static u32 main_sel_rider_pieces(u32 ots, u32 p, u32 layout) {
    static const s16 cx[3] = { 944, 944, 784 }, cy[3] = { 463, 463, 464 };
    static const s16 u[3] = { 0, 48, 64 }, w[3] = { 48, 48, 16 };
    s32 alt = (layout & 0xffff) != 0;
    s16 v[3] = { 144, 144, (s16)(alt ? 224 : 208) };
    s16 x[3] = { (s16)(alt ? 0 : -24), (s16)(alt ? -24 : 0), 48 };
    s16 y[3] = { (s16)(alt ? -104 : 8), (s16)(alt ? -40 : -104), -104 };
    SP -= 128;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (s32 i = 0; i < 3; i++) {
        ft4_begin(RIDER_PRIM, p);
        wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 320, 0));
        wr16(p + 14, (u16)CALL2(GET_CLUT, (u32)(s32)cx[i], (u32)(s32)cy[i]));
        ft4_rect(p, (u32)u[i], (u32)v[i], (u32)w[i], 16, (u32)x[i], (u32)y[i], (u32)w[i], 16);
        ft4_rgb(p, 127);
        ot_add(ots, buf, 4, p);
        p += 40;
    }
    SP += 128;
    return p;
}

static void main_sel_icon_(void)           { V0 = main_sel_icon(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_stat_bar_(void)       { V0 = main_sel_stat_bar(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void main_sel_stat_label_(void)     { V0 = main_sel_stat_label(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_menu_pieces_(void)    { V0 = main_sel_menu_pieces(A0, A1, A2); }
static void main_sel_cycle_palette_(void)  { main_sel_cycle_palette(); }
static void main_sel_shake_screen_(void)   { V0 = main_sel_shake_screen(); }
static void main_sel_fly_quad_(void)       { V0 = main_sel_fly_quad(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_draw_boarder_info_(void) { V0 = main_sel_draw_boarder_info(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_draw_boarder_card_(void) { V0 = main_sel_draw_boarder_card(A0, A1, A2, A3); }
static void main_sel_title_sprite_(void)   { V0 = main_sel_title_sprite(A0, A1); }
static void main_sel_rider_pieces_(void)   { V0 = main_sel_rider_pieces(A0, A1, A2); }

const GameFn game_main_sel_c[] = {
    { 0x8005C490, 153, 0x4833C2B7, main_sel_icon_,              "main_sel_icon",              OUT_V0, 188 },
    { 0x8005C6F4, 353, 0xE921AE34, main_sel_stat_bar_,          "main_sel_stat_bar",          OUT_V0, 707 },
    { 0x8005CC78, 160, 0x892ED38C, main_sel_stat_label_,        "main_sel_stat_label",        OUT_V0, 219 },
    { 0x8005D6C4, 256, 0x47D34B69, main_sel_menu_pieces_,       "main_sel_menu_pieces",       OUT_V0, 718 },
    { 0x8005DAC4,  39, 0x370E327F, main_sel_cycle_palette_,     "main_sel_cycle_palette",     0,      1010 },
    { 0x8005DC54,  61, 0x03982376, main_sel_shake_screen_,      "main_sel_shake_screen",      OUT_V0, 59 },
    { 0x8005DD48, 638, 0x00EDDEB6, main_sel_fly_quad_,          "main_sel_fly_quad",          OUT_V0, 636 },
    { 0x800625E4, 150, 0xF4C5C1E1, main_sel_draw_boarder_info_, "main_sel_draw_boarder_info", OUT_V0, 70418 },
    { 0x8006283C, 168, 0x95B5314F, main_sel_draw_boarder_card_, "main_sel_draw_boarder_card", OUT_V0, 71056 },
    { 0x80063164, 112, 0xC818D0F7, main_sel_title_sprite_,      "main_sel_title_sprite",      OUT_V0, 171 },
    { 0x80063AEC, 228, 0x980BB3D6, main_sel_rider_pieces_,      "main_sel_rider_pieces",      OUT_V0, 663 },
    { 0 } };
