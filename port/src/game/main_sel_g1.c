/* Overlay MAIN_SEL.BIN (menus de sélection), chargé à 0x8005AEA8 : affichage d'un texte avec les polices de la
 * mémoire vidéo, et préparation des modèles 3D de l'écran (archive de modèles, lumières, coordonnées).
 * Pas réécrite ici : main_sel_entry (0x8005AEAC) : elle charge des fichiers du CD et attend la VSync à chaque image. */
#include "../game.h"

/* --- fonctions de l'exe */
#define STRLEN               0x80044CF0u
#define GS_GET_ACTIVE_BUFF   0x8002E228u   /* côté actif du double tampon */
#define GET_TPAGE            0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT             0x80028BDCu   /* GetClut(x, y) */
#define GS_MAP_MODELING_DATA 0x8002EE98u   /* GsMapModelingData(tmd) : pointeurs relatifs du TMD -> adresses */
#define GS_INIT_COORD2       0x8002E628u   /* GsInitCoordinate2(super, coord) */

/* --- variables de l'overlay */
#define TEXT_PRIM        0x8007B2F8u   /* u32 : primitive (POLY_FT4) du dernier caractère dessiné */
#define TEXT_COLOR_JUMP  0x8007A29Cu   /* table de saut des 9 couleurs du texte (devenue le switch ci-dessous) */

/* ======================================================================================================== */
/* 0x8005E784 : dessine un texte, un POLY_FT4 de 40 octets par caractère (l'espace est sauté), chaîné dans l'entrée 5
 * de la table d'ordre du tampon actif. ots : les deux GsOT (20 octets) ; x, y : coin haut gauche (écran centré :
 * -160, -128) ; color : 0 gris, 1 blanc, 2 sombre, 3 à 8 teintes ; font : police 0 à 2 (page de texture, palette,
 * position de la grille de 16 caractères par ligne, taille d'un caractère). Renvoie la primitive suivante. */
static const s16 FONT_TP_X[3]   = { 320, 384, 320 };   /* page de texture (x, y) */
static const s16 FONT_TP_Y[3]   = { 0, 256, 0 };
static const s16 FONT_CLUT_X[3] = { 992, 928, 784 };   /* palette (x, y) */
static const s16 FONT_CLUT_Y[3] = { 455, 463, 468 };
static const s16 FONT_U[3]      = { 128, 128, 96 };    /* origine de la grille dans la page */
static const s16 FONT_V[3]      = { 0, 176, 128 };
static const s16 FONT_W[3]      = { 8, 8, 8 };         /* taille d'un caractère */
static const s16 FONT_H[3]      = { 12, 12, 8 };

static void set_rgb(u32 p, u8 r, u8 g, u8 b) { wr8(p + 4, r); wr8(p + 5, g); wr8(p + 6, b); }

static u32 main_sel_draw_text(u32 ots, u32 p, u32 text, u32 x, u16 y, s16 color, s16 font) {
    s16 len = (s16)CALL1(STRLEN, text);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    s16 w = FONT_W[font], h = FONT_H[font];
    u32 edge = font < 2 ? 1 : 0;          /* les polices 0 et 1 s'arrêtent un texel avant le bord */
    for (s16 i = 0; i < len; i++) {
        s32 c = (s32)rd8(text + i) - 32;
        if (c == 0) continue;             /* espace */
        u32 q = p;
        wr32(TEXT_PRIM, q);
        wr8(q + 3, 9); wr8(q + 7, 0x2C);  /* POLY_FT4 */
        wr16(q + 22, (u16)CALL4(GET_TPAGE, 0, 0, (u32)(s32)FONT_TP_X[font], (u32)(s32)FONT_TP_Y[font]));
        p += 40;
        wr16(q + 14, (u16)CALL2(GET_CLUT, (u32)(s32)FONT_CLUT_X[font], (u32)(s32)FONT_CLUT_Y[font]));

        s32 row = c / 16, col = c - row * 16;
        u8 u0 = (u8)(col * w + (u8)FONT_U[font]);
        u8 v0 = (u8)(row * h + (u8)FONT_V[font]);
        u8 u1 = (u8)(u0 + w - edge), v1 = (u8)(v0 + h - edge);
        wr8(q + 12, u0); wr8(q + 13, v0);
        wr8(q + 20, u1); wr8(q + 21, v0);
        wr8(q + 28, u0); wr8(q + 29, v1);
        wr8(q + 36, u1); wr8(q + 37, v1);

        u16 x0 = (u16)(x + (u32)i * (u16)w - 160), x1 = (u16)(x0 + (u16)w);
        u16 y0 = (u16)(y - 128), y1 = (u16)(y0 + (u16)h);
        wr16(q + 8, x0);  wr16(q + 10, y0);
        wr16(q + 16, x1); wr16(q + 18, y0);
        wr16(q + 24, x0); wr16(q + 26, y1);
        wr16(q + 32, x1); wr16(q + 34, y1);

        switch (color) {
        case 0: set_rgb(q, 76, 76, 76); break;
        case 1: set_rgb(q, 127, 127, 127); break;
        case 2: set_rgb(q, 50, 50, 50); break;
        case 3: set_rgb(q, 192, 96, 96); break;
        case 4: set_rgb(q, 96, 192, 96); break;
        case 5: set_rgb(q, 96, 96, 192); break;
        case 6: set_rgb(q, 192, 192, 96); break;
        case 7: set_rgb(q, 192, 96, 192); break;
        case 8: set_rgb(q, 96, 192, 192); break;
        default: break;                   /* couleur laissée telle quelle */
        }

        u32 tag = rd32(ots + 20 * buf + 4) + 5 * 4;   /* org de la GsOT, entrée 5 */
        wr32(q, (rd32(q) & 0xff000000u) | (rd32(tag) & 0x00ffffffu));
        wr32(tag, (rd32(tag) & 0xff000000u) | (q & 0x00ffffffu));
    }
    return p;
}
static void main_sel_draw_text_(void) {
    u16 y = (u16)game_arg(4); s16 color = (s16)game_arg(5), font = (s16)game_arg(6);
    SP -= 224;                            /* cadre d'origine */
    V0 = main_sel_draw_text(A0, A1, A2, A3, y, color, font);
    SP += 224;
}

/* ======================================================================================================== */
/* 0x800607A0 : prépare les 7 modèles de l'écran depuis l'archive pack (table de mots : décalages en mots depuis
 * pack). Chaque modèle m a un bloc dans la table : (pour les 4 premiers) trois paires de parties d'animation, puis
 * deux pointeurs (MS_PART_A / MS_PART_B) et le TMD. Pose aussi les réglages de la scène (tables recopiées, couleurs
 * des lumières) et le système de coordonnées des modèles. */
#define MS_SCENE_TABLE   0x8007B328u   /* 7 x 6 s16, recopiés de MS_SCENE_INIT */
#define MS_SCENE_INIT    0x8007A2C0u
#define MS_SCENE_PAIRS   0x8007B37Cu   /* 6 x 2 s16, recopiés de MS_PAIRS_INIT */
#define MS_PAIRS_INIT    0x8007A314u
#define MS_LIGHT_RGB     0x8007B394u   /* 6 x { r, g, b, - } : couleurs des lumières */
#define MS_ORDER         0x8007B31Cu   /* 6 s16 : 3, 4, 5, 6, 7, 0 */
#define MS_COORD         0x8007B3B4u   /* GsCOORDINATE2 des modèles */
#define MS_ANIM_A        0x8007C488u   /* u32[12] : 1re partie de chaque paire (modèles 0 à 3, 3 paires chacun) */
#define MS_ANIM_B        0x8007C4B8u   /* u32[12] : 2e partie */
#define MS_MODEL_TMD     0x8007C4E8u   /* u32[7] : TMD de chaque modèle */
#define MS_PART_A        0x8007C504u   /* u32[7] */
#define MS_PART_B        0x8007C520u   /* u32[7] */
#define MS_PARTS         0x8007C450u   /* 7 x { MS_PART_A, MS_PART_B } */
#define MS_PART_W1       0x8007C418u   /* 7 x 2 s16 : mot 1 de chaque partie */
#define MS_PART_W3       0x8007C434u   /* 7 x 2 s16 : mot 3 de chaque partie */

/* adresse de l'élément n de l'archive */
static u32 pack_item(u32 pack, u32 n) { return pack + 4 * rd32(pack + 4 * n); }
/* index du TMD du modèle m dans la table de l'archive (blocs de 9 mots pour les 4 premiers, puis de 3) */
static u32 model_tmd_index(u32 m) { return m < 4 ? 9 * m + 9 : 3 * m + 27; }

static void main_sel_setup_models(u32 pack) {
    for (u32 k = 0; k < 42; k++) wr16(MS_SCENE_TABLE + 2 * k, rd16(MS_SCENE_INIT + 2 * k));
    for (u32 k = 0; k < 12; k++) wr16(MS_SCENE_PAIRS + 2 * k, rd16(MS_PAIRS_INIT + 2 * k));
    static const u8 rgb[6][3] = { { 64, 127, 127 }, { 0, 0, 127 }, { 96, 127, 96 },
                                  { 0, 127, 0 }, { 192, 64, 64 }, { 127, 0, 0 } };
    for (u32 k = 0; k < 6; k++)
        for (u32 j = 0; j < 3; j++) wr8(MS_LIGHT_RGB + 4 * k + j, rgb[k][j]);
    for (u32 k = 0; k < 5; k++) wr16(MS_ORDER + 2 * k, (u16)(3 + k));
    wr16(MS_ORDER + 10, 0);

    for (u32 m = 0; m < 4; m++)
        for (u32 j = 0; j < 3; j++) {
            u32 n = 9 * m + 1 + 2 * j;
            wr32(MS_ANIM_A + 4 * (3 * m + j), pack_item(pack, n));
            wr32(MS_ANIM_B + 4 * (3 * m + j), pack_item(pack, n + 1));
        }
    for (u32 m = 0; m < 7; m++) wr32(MS_MODEL_TMD + 4 * m, pack_item(pack, model_tmd_index(m)));
    for (u32 m = 0; m < 7; m++) CALL1(GS_MAP_MODELING_DATA, rd32(MS_MODEL_TMD + 4 * m) + 4);
    for (u32 m = 0; m < 7; m++) {
        u32 t = model_tmd_index(m);
        wr32(MS_PART_A + 4 * m, pack_item(pack, t - 2));
        wr32(MS_PART_B + 4 * m, pack_item(pack, t - 1));
    }
    CALL2(GS_INIT_COORD2, 0, MS_COORD);

    for (u32 m = 0; m < 7; m++) {
        wr32(MS_PARTS + 8 * m, rd32(MS_PART_A + 4 * m));
        wr32(MS_PARTS + 8 * m + 4, rd32(MS_PART_B + 4 * m));
    }
    for (u32 m = 0; m < 7; m++)
        for (u32 j = 0; j < 2; j++) {
            u32 part = rd32(MS_PARTS + 8 * m + 4 * j);
            wr16(MS_PART_W1 + 4 * m + 2 * j, (u16)rd32(part + 4));
            wr16(MS_PART_W3 + 4 * m + 2 * j, (u16)rd32(part + 12));
        }
}
static void main_sel_setup_models_(void) { SP -= 152; main_sel_setup_models(A0); SP += 152; }   /* cadre d'origine */

const GameFn game_main_sel_g1[] = {
    { 0x8005E784, 457, 0x343B03EF, main_sel_draw_text_,    "main_sel_draw_text",    OUT_V0, 2501 },
    { 0x800607A0, 544, 0x4BAD0296, main_sel_setup_models_, "main_sel_setup_models", 0,      2506 },
    { 0 } };
