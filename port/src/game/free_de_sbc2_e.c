/* Généré par tools/copies.py depuis sbc2_e.c (overlay SBC2 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay FREE.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : annonces animées de
 * l'écran de course (bandes, lettres qui volent en éclats, logo qui tombe), écriture de texte avec les polices de
 * l'overlay, et conduite des riders de l'ordinateur le long des trajectoires de la piste (manette simulée).
 *
 * Trajectoires (table pointée par FREE_PATHS) : un enregistrement de 144 octets par segment de piste, 8 couloirs :
 *   +0 s32 x[8], +32 s32 z[8] (point de passage), +64 s16 dx[8], +80 s16 dz[8] (décalage d'un point de contrôle),
 *   +96 s16 segment suivant[8], +112 s16 pourcentage de vitesse[8] (100 : sans limite), +128 u16 drapeaux[8]. */
#include "../game.h"
#define SPRITE_SKEW3    0x800136C4u   /* sprite_skew3_add(ot, p, pente, x ; y, img) : image en 3 bandes penchées */
#define RSIN            0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS            0x8001F778u   /* rcos(a) */
#define GET_GRAPH_TYPE  0x800297A0u   /* GetGraphType (libgpu) */
#define RAND            0x80044D30u   /* rand() */

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define FREE_BANNER_FLAGS 0x8007E3CCu /* élément de l'annonce dessiné par-dessus (ot, p, 0, y ; 1 mot de pile) */
#define FREE_TEXT_DRAW  0x80094174u   /* écrit un texte avec un SPRT de police (ot, sprt, texte, x ; 4 mots de pile) */
#define FREE_ADD_MODE   0x800951CCu   /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */

/* ------------------------------------------------------------------ variables */
#define BANNER_DESC     0x800977E4u   /* image de l'annonce (10 octets : u, v, largeur, hauteur, CLUT, page) */
#define BANNER_WAVE     0x8009A7BCu   /* s16[11] : ondulation des bandes, images 5 à 15 */
#define SHARDS          0x800A4038u   /* s16[4][16][2] : vitesse (dx, dy) des éclats de l'annonce */
#define FONTS           0x800A3DC8u   /* polices : 52 octets (SPRT 20, DR_MODE 12, +32 s16 pas, +34 s16 hauteur) */
#define FONT_SIZE       52u

/* chaîne la primitive p dans l'entrée ot (la longueur déjà écrite en p + 3 est gardée) */
static void ot_link(u32 ot, u32 p) {
    wr32(p, (rd32(p) & 0xFF000000u) | (rd32(ot) & 0x00FFFFFFu));
    wr32(ot, (rd32(ot) & 0xFF000000u) | (p & 0x00FFFFFFu));
}

/* copie n octets de la RAM du jeu */
static void copy_bytes(u32 dst, u32 src, u32 n) {
    for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i));
}

/* ================================================================== annonces de l'écran de course */

/* 0x8007B980 : cadre de l'annonce (POLY_FT4 de 79 x 48), tourné de angle et agrandi de scale / 4096, centré un peu
 * au-dessus du milieu de l'écran ; renvoie la primitive suivante */
static u32 free_banner_frame(u32 ot, u32 p, u32 angle, u32 scale) {
    SP -= 40;
    s32 s = (s32)CALL1(RSIN, angle), c = (s32)CALL1(RCOS, angle);
    s32 l = (s32)(scale - 40u * scale) >> 12, r = (s32)(40u * scale) >> 12;   /* gauche, droite */
    s32 t = (s32)(scale - 16u * scale) >> 12, b = (s32)(16u * scale) >> 12;   /* haut, bas */
    wr8(p + 3, 9); wr8(p + 7, 44);
    wr8(p + 12, 0); wr8(p + 13, 48); wr16(p + 14, 29552);     /* u, v, CLUT */
    wr8(p + 20, 79); wr8(p + 21, 48); wr16(p + 22, 22);       /* page */
    wr8(p + 28, 0); wr8(p + 29, 79);
    wr8(p + 36, 79); wr8(p + 37, 79);
    wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128);
    const s32 cx[4] = { l, r, l, r }, cy[4] = { t, t, b, b };
    for (int k = 0; k < 4; k++) {                             /* x' = X cos - Y sin, y' = X sin + Y cos */
        u32 X = (u32)cx[k], Y = (u32)cy[k];
        wr16(p + 8 + 8 * k, (u16)((s32)(X * (u32)c - Y * (u32)s) >> 12));
        wr16(p + 10 + 8 * k, (u16)(((s32)(X * (u32)s + Y * (u32)c) >> 12) - 32));
    }
    ot_link(ot, p);
    SP += 40;
    return p + 40;
}

/* 0x8007BB5C : l'annonce (128 x 32) qui vole en éclats : 4 rangées de 16 SPRT de 8 x 8, chacun parti avec sa vitesse
 * tirée au hasard à l'image 0, et qui retombe (frame² / 2) ; puis la page de texture. Renvoie la suite */
static u32 free_banner_shatter(u32 ot, u32 p, s32 frame) {
    SP -= 48;
    if (frame == 0) {
        for (u32 row = 0; row < 4; row++)
            for (u32 col = 0; col < 16; col++) {
                u32 e = SHARDS + row * 64 + col * 4;
                wr16(e, (u16)((s32)CALL0(RAND) % 48 - 24));
                wr16(e + 2, (u16)((s32)CALL0(RAND) % 48 - 32));
            }
    }
    s32 fall = (s32)((u32)frame * (u32)frame) / 2;
    for (u32 row = 0; row < 4; row++)
        for (u32 col = 0; col < 16; col++, p += 16) {
            u32 e = SHARDS + row * 64 + col * 4;
            wr8(p + 3, 3); wr8(p + 7, 116);                   /* SPRT_8 texturé */
            wr16(p + 8, (u16)(-63 + 8 * (s32)col + (s32)((u32)(s32)rds16(e) * (u32)frame)));
            wr16(p + 10, (u16)(-47 + 8 * (s32)row + (s32)((u32)(s32)rds16(e + 2) * (u32)frame) + fall));
            wr8(p + 12, (u8)(128 + 8 * col)); wr8(p + 13, (u8)(8 * row));
            wr16(p + 14, 29503);
            wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128);
            ot_link(ot, p);
        }
    u32 tp = p;                                               /* DR_TPAGE */
    wr8(tp + 3, 1);
    u32 mode = CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2 ? 0xE1000815u : 0xE1000215u;
    wr32(tp + 4, mode);
    ot_link(ot, tp);
    SP += 48;
    return tp + 8;
}

/* appel de sprite_skew3_add avec ses deux arguments de pile (y, image) dans le cadre f */
static u32 skew3(u32 f, u32 ot, u32 p, s32 step, s32 x, s32 y, u32 img) {
    wr32(f + 16, (u32)y);
    wr32(f + 20, img);
    return CALL4(SPRITE_SKEW3, ot, p, (u32)step, (u32)x);
}

/* 0x8007E1E0 : annonce à bandes, image *cnt de son animation ; flags & 1 : les bandes (arrivée, ondulation, pause,
 * départ, puis fin : -1) ; sans : fin après 41 images ; flags & 2 : élément ajouté par-dessus (paramètre extra).
 * cnt avance d'une image sauf en pause. Renvoie la primitive suivante */
static u32 free_strip_banner_draw(u32 ot, u32 p, u32 flags, u32 cnt, u32 pause, u32 extra) {
    SP -= 64;
    u32 f = SP, img = f + 24;
    copy_bytes(img, BANNER_DESC, 10);
    s32 t = rds32(cnt);
    if (t >= 0) {
        if (flags & 1) {
            if (t < 5) p = skew3(f, ot, p, 6, (223 * (5 - t)) / 5 - 63, -64, img);                 /* arrivée */
            else if ((t -= 5) < 11) p = skew3(f, ot, p, rds16(BANNER_WAVE + 2 * t), -63, -64, img);
            else if ((t -= 11) < 20) p = skew3(f, ot, p, 0, -63, -64, img);
            else if ((t -= 20) < 5) p = skew3(f, ot, p, 6, (223 * -t) / 5 - 63, -64, img);         /* départ */
            else wr32(cnt, (u32)-1);
        } else if (t >= 41) wr32(cnt, (u32)-1);
        if (flags & 2) {
            if (rds32(cnt) < 0) { SP += 64; return p; }
            wr32(f + 16, extra);
            p = CALL4(FREE_BANNER_FLAGS, ot, p, 0, (u32)-76);
        }
        t = rds32(cnt);
        if (t >= 0 && !pause) wr32(cnt, (u32)(t + 1));
    }
    SP += 64;
    return p;
}

/* ================================================================== texte */

/* 0x800942E4 : écrit le texte text en (x, y) avec la police font, dans l'entrée ot, puis son DR_MODE */
static void free_print(u32 ot, u32 font, u32 text, u32 x, u32 y, u32 z) {
    SP -= 48;
    u32 fp = FONTS + font * FONT_SIZE;
    wr32(SP + 16, y);
    wr32(SP + 20, (u32)(s32)rds16(fp + 32));
    wr32(SP + 24, (u32)(s32)rds16(fp + 34));
    wr32(SP + 28, z);
    CALL4(FREE_TEXT_DRAW, ot, fp, text, x);
    CALL2(FREE_ADD_MODE, ot, fp + 20);
    SP += 48;
}

/* ------------------------------------------------------------------ registres -> C */
static void free_banner_frame_(void)   { V0 = free_banner_frame(A0, A1, A2, A3); }
static void free_banner_shatter_(void) { V0 = free_banner_shatter(A0, A1, (s32)A2); }
static void free_strip_banner_draw_(void)    { V0 = free_strip_banner_draw(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void free_print_(void)          { free_print(A0, A1, A2, A3, game_arg(4), game_arg(5)); }

const GameFn game_free_de_sbc2_e[] = {
    { 0x8007B980, 119, 0xFF306807, free_banner_frame_,   "free_banner_frame",   OUT_V0, 161 },
    { 0x8007BB5C, 171, 0xE529EAB6, free_banner_shatter_, "free_banner_shatter", OUT_V0, 3391 },
    { 0x8007E1E0, 123, 0xCD590404, free_strip_banner_draw_,  "free_strip_banner_draw",  OUT_V0, 39 },
    { 0x800942E4,  37, 0x6AFE96F6, free_print_,          "free_print",          0,      646 },
    { 0 } };
