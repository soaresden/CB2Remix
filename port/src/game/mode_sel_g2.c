/* Écran de choix du mode de jeu (overlay MODE_SEL.BIN) : préparation des images d'aperçu, et cartes des lignes du
 * menu qui ont un choix gauche / droite (lignes 0, 1 et 3).
 *
 * État du curseur (s16) : bits 0-3 = ligne du menu, 0x10 / 0x20 = sous-option gauche / droite choisie (voir
 * mode_sel_a.c). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define GET_TPAGE          0x80028B0Cu   /* GetTPage(mode, abr, x, y) */
#define GET_CLUT           0x80028BDCu   /* GetClut(x, y) */
#define GS_GET_ACTIVE_BUFF 0x8002E228u   /* numéro du tampon actif (0/1) */

/* ---- fonctions de l'overlay ---- */
#define MODE_SEL_LOAD_TIM  0x80064AACu   /* (tim, img_x, img_y, clut_x, clut_y) : envoie une TIM en VRAM */

/* ---- variables de l'overlay ---- */
#define PRIM_CUR      0x80071B54u   /* adresse de la primitive en cours de remplissage */
#define CARD_PULSE    0x80070278u   /* 7 s16 : agrandissement de la carte allumée, image par image */
#define PREVIEW_TIMS  0x80071B58u   /* par ligne, 72 pointeurs (288 octets) vers les images TIM de l'aperçu */
#define PREVIEW_COUNT 0x80072218u   /* s16 par ligne : nombre d'images de l'aperçu */
#define PREVIEW_LINE  288u

/* les adaptateurs prennent le cadre de pile de la fonction d'origine (même taille) */
#define FRAME(n, stmt) SP -= (n); stmt SP += (n);

/* ================================================================== images de l'aperçu */

/* 0x8005D4A4 : range les adresses des images TIM de l'aperçu animé de chaque ligne, prises dans le paquet chargé du
 * CD (pack : mot 1 et suivants = position de chaque image, en mots depuis le début du paquet) ; la « ligne » 5 reçoit
 * les 3 images surprises. Puis envoie la 1re image de la ligne 0. */
static void mode_sel_preview_init(u32 pack) {
    /* par ligne : 1re image dans le paquet, nombre d'images */
    static const s16 first[6] = { 1, 28, 90, 55, 162, 212 }, count[6] = { 27, 27, 72, 35, 50, 3 };
    for (int line = 0; line < 6; line++) {
        for (int k = 0; k < count[line]; k++)
            wr32(PREVIEW_TIMS + PREVIEW_LINE * line + 4 * k, pack + 4 * rd32(pack + 4 * (first[line] + k)));
        wr16(PREVIEW_COUNT + 2 * line, (u16)count[line]);
    }
    wr32(SP + 16, 0);                                   /* clut_y (5e argument) */
    CALL4(MODE_SEL_LOAD_TIM, rd32(PREVIEW_TIMS), 0, 0, 0);
}
static void mode_sel_preview_init_(void) { FRAME(32, mode_sel_preview_init(A0);) }

/* ================================================================== cartes à choix gauche / droite */

/* chaîne la primitive p en tête de l'entrée « entry » (0..15) de la table d'ordre du tampon buf (ot_pair : 2 GsOT) */
static void ot_link(u32 ot_pair, s16 buf, int entry, u32 p) {
    u32 org = rd32(ot_pair + 20 * buf + 4);
    wr32(p, (rd32(p) & 0xff000000) | (rd32(org + 4 * entry) & 0x00ffffff));
    org = rd32(ot_pair + 20 * buf + 4);
    wr32(org + 4 * entry, (rd32(org + 4 * entry) & 0xff000000) | (p & 0x00ffffff));
}

/* morceau de carte : POLY_FT4 (texture 4 bits) ; rectangle à l'écran agrandi de « off » de chaque côté */
typedef struct {
    s16 tpx, tpy, clutx, cluty;       /* page de texture, CLUT */
    u8 u0, v0, u1, v1;                /* coins de la texture */
    s16 x0, y0, x1, y1;               /* rectangle à l'écran (avant agrandissement) */
} CardPiece;

/* carte d'une ligne : un panneau (le nom de la ligne) et deux boutons (sous-options gauche et droite) */
typedef struct {
    s16 item;                         /* ligne du menu */
    u32 last;                         /* s16 : état du curseur à l'image précédente */
    u32 frame;                        /* s16 : animation du panneau (0..6) */
    u32 frame_sub[2];                 /* s16 : animation des boutons (0, ou 7..13 : 7 + image) */
    s8 grow_entry, full_entry;        /* entrée de la table d'ordre du panneau allumé : pendant / après l'animation */
    s8 pick_entry;                    /* entrée d'un bouton choisi */
    CardPiece panel, button[2];
} SubCard;

static const SubCard CARD0 = { 0, 0x80071B0Cu, 0x80071B10u, { 0x80071B14u, 0x80071B16u }, 10, 10, 7,
    { 640, 0, 768, 449,     0, 0, 151, 23,      -128, -104, 24, -80 },
  { { 512, 256, 784, 456,   112, 208, 167, 239,  32, -99, 88, -67 },
    { 640, 256, 800, 456,   48, 112, 103, 143,   81, -99, 137, -67 } } };
static const SubCard CARD1 = { 1, 0x80071B18u, 0x80071B1Cu, { 0x80071B20u, 0x80071B22u }, 10, 10, 7,
    { 576, 256, 768, 450,   0, 96, 87, 119,     -128, -40, -40, -16 },
  { { 640, 0, 832, 456,     184, 144, 255, 167,  -10, -35, 62, -11 },
    { 512, 256, 848, 456,   168, 208, 239, 231,  68, -35, 140, -11 } } };
static const SubCard CARD3 = { 3, 0x80071B2Cu, 0x80071B30u, { 0x80071B32u, 0x80071B34u }, 6, 10, 6,
    { 512, 256, 768, 451,   0, 0, 127, 23,      -128, -72, 0, -48 },
  { { 576, 256, 896, 456,   208, 48, 231, 65,    33, -67, 57, -49 },
    { 640, 256, 912, 456,   0, 112, 23, 129,     59, -67, 83, -49 } } };

/* remplit le POLY_FT4 en p (gardé dans PRIM_CUR) pour le morceau k ; éclairage : lit = pleine lumière et opaque,
 * sinon sombre (très sombre sur la ligne 6) et semi-transparent quand la ligne n'est pas celle du curseur */
static u32 card_piece(u32 p, const CardPiece *k, u16 off, int on_item, int lit, u32 cursor) {
    wr32(PRIM_CUR, p);
    u32 q = rd32(PRIM_CUR);
    wr8(q + 3, 9); wr8(q + 7, 0x2C);
    wr16(q + 22, (u16)CALL4(GET_TPAGE, 0, 0, (u32)(s32)k->tpx, (u32)(s32)k->tpy));
    wr16(q + 14, (u16)CALL2(GET_CLUT, (u32)(s32)k->clutx, (u32)(s32)k->cluty));
    u8 shade;
    if (on_item) { shade = lit ? 127 : 63; wr8(q + 7, rd8(q + 7) & 0xfd); }
    else { shade = (cursor & 0xf) == 6 ? 19 : 63; wr8(q + 7, rd8(q + 7) | 2); }
    wr8(q + 4, shade); wr8(q + 5, shade); wr8(q + 6, shade);
    wr8(q + 12, k->u0); wr8(q + 13, k->v0); wr8(q + 20, k->u1); wr8(q + 21, k->v0);
    wr8(q + 28, k->u0); wr8(q + 29, k->v1); wr8(q + 36, k->u1); wr8(q + 37, k->v1);
    u16 x0 = (u16)(k->x0 - off), y0 = (u16)(k->y0 - off), x1 = (u16)(k->x1 + off), y1 = (u16)(k->y1 + off);
    wr16(q + 8, x0);  wr16(q + 10, y0); wr16(q + 16, x1); wr16(q + 18, y0);
    wr16(q + 24, x0); wr16(q + 26, y1); wr16(q + 32, x1); wr16(q + 34, y1);
    return q;
}

/* animation d'un bouton (mine : son bit, other : celui de l'autre bouton) : part de 7 quand on arrive sur le choix
 * gauche / droite, avance tant que le curseur ne bouge pas, et reste à 13 tant que le bouton est choisi (sinon 0) */
static void button_anim(const SubCard *c, u32 fr, u32 cursor, u32 mine, u32 other) {
    if (rds16(c->frame) && (cursor & 0xf0)) {
        s16 last = rds16(c->last);
        if ((s16)cursor == last) wr16(fr, (u16)(rd16(fr) + 1));
        else if ((last & other) || !(last & 0xf0)) wr16(fr, 7);
        else wr16(fr, 0);
        if (rds16(fr) >= 14) wr16(fr, (cursor & mine) ? 13 : 0);
        if (rds16(fr) < 7) wr16(fr, 0);
    } else wr16(fr, 0);
}

/* 0x8005EC04, 0x8005FD68, 0x800612E0 : carte de la ligne 0, 1 ou 3 : le panneau s'allume et « respire » quand la
 * ligne est sous le curseur, puis les deux boutons de la sous-option apparaissent ; trois POLY_FT4 */
static u32 draw_sub_card(const SubCard *c, u32 ot_pair, u32 p, u32 cursor) {
    int on_item = (cursor & 0xf) == (u32)c->item;
    if (on_item) {                                     /* animation du panneau */
        if ((rd16(c->last) & 0xf) == (u32)c->item) wr16(c->frame, (u16)(rd16(c->frame) + 1));
        else wr16(c->frame, 0);
        if (rds16(c->frame) >= 7) wr16(c->frame, 6);
    } else wr16(c->frame, 0);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);

    u32 q = card_piece(p, &c->panel, rd16(CARD_PULSE + 2 * rds16(c->frame)), on_item, 1, cursor);
    p += 40;
    ot_link(ot_pair, buf, on_item ? (rds16(c->frame) == 6 ? c->full_entry : c->grow_entry) : 13, q);

    for (int b = 0; b < 2; b++) {                      /* boutons gauche (0x10) et droit (0x20) */
        u32 mine = 0x10u << b, other = 0x20u >> b;
        button_anim(c, c->frame_sub[b], cursor, mine, other);
        u16 off = rd16(CARD_PULSE + 2 * (rds16(c->frame_sub[b]) % 7));
        q = card_piece(p, &c->button[b], off, on_item, (cursor & mine) != 0, cursor);
        p += 40;
        int entry;
        if (!on_item) entry = 12;
        else if (!(cursor & 0xf0)) entry = 11;
        else entry = (cursor & mine) ? c->pick_entry : 8;
        ot_link(ot_pair, buf, entry, q);
    }
    wr16(c->last, (u16)cursor);
    V1 = rd32(ot_pair + 20 * buf + 4);                 /* reste de l'origine : la table d'ordre du tampon */
    return p;
}
static void mode_sel_draw_card0_(void) { FRAME(72, V0 = draw_sub_card(&CARD0, A0, A1, A2);) }
static void mode_sel_draw_card1_(void) { FRAME(72, V0 = draw_sub_card(&CARD1, A0, A1, A2);) }
static void mode_sel_draw_card3_(void) { FRAME(72, V0 = draw_sub_card(&CARD3, A0, A1, A2);) }

const GameFn game_mode_sel_g2[] = {
    { 0x8005D4A4, 1305, 0x8E62CA49, mode_sel_preview_init_, "mode_sel_preview_init", 0,      2197 },
    { 0x8005EC04, 1113, 0xF912F5F9, mode_sel_draw_card0_,   "mode_sel_draw_card0",   OUT_V0 | OUT_V1, 963 },
    { 0x8005FD68, 1117, 0xC1DE3641, mode_sel_draw_card1_,   "mode_sel_draw_card1",   OUT_V0 | OUT_V1, 935 },
    { 0x800612E0, 1142, 0xA00500AF, mode_sel_draw_card3_,   "mode_sel_draw_card3",   OUT_V0 | OUT_V1, 933 },
    { 0 } };
