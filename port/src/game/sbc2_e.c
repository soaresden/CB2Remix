/* Overlay SBC2.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : annonces animées de
 * l'écran de course (bandes, lettres qui volent en éclats, logo qui tombe), écriture de texte avec les polices de
 * l'overlay, et conduite des riders de l'ordinateur le long des trajectoires de la piste (manette simulée).
 *
 * Trajectoires (table pointée par SBC2_PATHS) : un enregistrement de 144 octets par segment de piste, 8 couloirs :
 *   +0 s32 x[8], +32 s32 z[8] (point de passage), +64 s16 dx[8], +80 s16 dz[8] (décalage d'un point de contrôle),
 *   +96 s16 segment suivant[8], +112 s16 pourcentage de vitesse[8] (100 : sans limite), +128 u16 drapeaux[8]. */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions de l'exe */
#define TPAGE_ADD       0x80012BDCu   /* tpage_add(ot, p, page) : changement de page de texture ; renvoie la suite */
#define SPRITE_ROT_ADD  0x800133B0u   /* sprite_rot_add(ot, p, img, x ; y, angle, échelle, rgb) */
#define SPRITE_SKEW3    0x800136C4u   /* sprite_skew3_add(ot, p, pente, x ; y, img) : image en 3 bandes penchées */
#define RSIN            0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS            0x8001F778u   /* rcos(a) */
#define RATAN2          0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define GET_GRAPH_TYPE  0x800297A0u   /* GetGraphType (libgpu) */
#define RAND            0x80044D30u   /* rand() */

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define SBC2_BANNER_FLAGS 0x8007E264u /* élément de l'annonce dessiné par-dessus (ot, p, 0, y ; 1 mot de pile) */
#define SBC2_HEADING    0x8007FB78u   /* sbc2_heading_to, plus bas */
#define SBC2_TEXT_DRAW  0x8008AE58u   /* écrit un texte avec un SPRT de police (ot, sprt, texte, x ; 4 mots de pile) */
#define SBC2_ADD_MODE   0x8008BEB0u   /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */

/* ------------------------------------------------------------------ variables */
#define BANNER_DESC     0x8008E540u   /* image de l'annonce (10 octets : u, v, largeur, hauteur, CLUT, page) */
#define TITLE_DESC      0x8008E650u   /* image du logo qui tombe (10 octets) */
#define BANNER2_DESC    0x8008E65Cu   /* deux images de l'annonce à deux temps (2 x 10 octets) */
#define BANNER_WAVE     0x800912E8u   /* s16[11] : ondulation des bandes, images 5 à 15 */
#define SHARDS          0x8009BC48u   /* s16[4][16][2] : vitesse (dx, dy) des éclats de l'annonce */
#define FONTS           0x8009B9D0u   /* polices : 52 octets (SPRT 20, DR_MODE 12, +32 s16 pas, +34 s16 hauteur) */
#define FONT_SIZE       52u
#define AI_THRESHOLDS   0x8008E5C8u   /* s16[8] : chance (sur 100) de prendre l'autre côté, par couloir */
#define SBC2_PATHS      0x8009AC50u   /* u32 : trajectoires de la piste (144 octets par segment, voir plus haut) */
#define AI_PREV_X       0x8009AC54u   /* s32[8] : position x précédente du rider de chaque couloir */
#define AI_PREV_Z       0x8009AC74u   /* s32[8] : position z précédente */
#define AI_LAST_KEY     0x8009AC94u   /* s16[8] : dernière valeur du tirage (argument 10) */
#define AI_CHOICE       0x8009ACA4u   /* s16[8] : 1 = le rider force le virage (tirage au sort) */
#define PATH_REC        144u

/* boutons de la manette (pour la manette simulée des riders de l'ordinateur) */
#define PAD_UP          0x1000u
#define PAD_RIGHT       0x2000u
#define PAD_DOWN        0x4000u
#define PAD_LEFT        0x8000u
#define PAD_CROSS       0x0040u
#define PAD_SQUARE      0x0080u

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

/* 0x8007B818 : cadre de l'annonce (POLY_FT4 de 79 x 48), tourné de angle et agrandi de scale / 4096, centré un peu
 * au-dessus du milieu de l'écran ; renvoie la primitive suivante */
static u32 sbc2_banner_frame(u32 ot, u32 p, u32 angle, u32 scale) {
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

/* 0x8007B9F4 : l'annonce (128 x 32) qui vole en éclats : 4 rangées de 16 SPRT de 8 x 8, chacun parti avec sa vitesse
 * tirée au hasard à l'image 0, et qui retombe (frame² / 2) ; puis la page de texture. Renvoie la suite */
static u32 sbc2_banner_shatter(u32 ot, u32 p, s32 frame) {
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

/* 0x8007E078 : annonce à bandes, image *cnt de son animation ; flags & 1 : les bandes (arrivée, ondulation, pause,
 * départ, puis fin : -1) ; sans : fin après 41 images ; flags & 2 : élément ajouté par-dessus (paramètre extra).
 * cnt avance d'une image sauf en pause. Renvoie la primitive suivante */
static u32 sbc2_strip_banner_draw(u32 ot, u32 p, u32 flags, u32 cnt, u32 pause, u32 extra) {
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
            p = CALL4(SBC2_BANNER_FLAGS, ot, p, 0, (u32)-76);
        }
        t = rds32(cnt);
        if (t >= 0 && !pause) wr32(cnt, (u32)(t + 1));
    }
    SP += 64;
    return p;
}

/* 0x8007F368 : nouvelles trajectoires de la piste ; les positions précédentes des couloirs sont remises à zéro */
static void sbc2_paths_init(u32 paths) {
    for (u32 i = 0; i < 8; i++) {
        wr32(AI_PREV_X + 4 * i, 0);
        wr32(AI_PREV_Z + 4 * i, 0);
    }
    wr32(SBC2_PATHS, paths);
}

/* enregistrement de trajectoire du segment seg */
static u32 path_rec(s32 seg) { return rd32(SBC2_PATHS) + (u32)seg * PATH_REC; }

/* 0x8007FB78 : cap pour aller du point (x1, z1) au point (x2, z2) (4096 = un tour, 0 : vers -z) ; -1 si les deux
 * points sont confondus */
static s32 sbc2_heading_to(s32 x1, s32 z1, s32 x2, s32 z2) {
    SP -= 24;
    u32 dx = (u32)x2 - (u32)x1, dz = (u32)z1 - (u32)z2;
    s32 h;
    if (dx != 0) h = -(s32)CALL2(RATAN2, dx, dz);
    else if (dz == 0) h = -1;
    else h = (s32)dz >= 0 ? 0xF800 : 0;
    SP += 24;
    return (s16)h;
}

/* 0x8007FA2C (point de passage d'un couloir et cap vers le segment suivant) : plus appelée sur le parcours de test,
 * donc pas ici. */

/* |a| sur 32 bits */
static s32 iabs(s32 a) { return a < 0 ? (s32)(0u - (u32)a) : a; }

/* 0x8007F3C0 : manette simulée du rider de l'ordinateur du couloir lane, au point (x, z) du segment seg, cap heading :
 * virage à gauche ou à droite vers le point de passage, frein (carré) si le virage est fort ou la vitesse trop
 * grande, haut / bas selon les drapeaux du segment, saut (croix) près d'un point de contrôle. Renvoie les boutons */
static u32 sbc2_ai_pad(u32 lane, u32 seg_arg, s32 x, s32 z, s32 heading_arg, s32 speed, s32 speed_max, u32 off,
                       s32 key, u32 rev_arg) {
    SP -= 88;
    s32 seg = (s16)seg_arg, heading = (s16)heading_arg;
    int rev = (s16)rev_arg != 0;
    u32 buttons = 0;
    s32 moving = (s16)CALL4(SBC2_HEADING, rd32(AI_PREV_X + 4 * lane), rd32(AI_PREV_Z + 4 * lane), (u32)x, (u32)z);
    wr32(AI_PREV_X + 4 * lane, (u32)x);
    wr32(AI_PREV_Z + 4 * lane, (u32)z);
    if ((u16)off) { SP += 88; return 0; }

    /* tirage au sort, refait quand key change : le rider force son virage (vers la gauche si key > 0) */
    u32 last = AI_LAST_KEY + 2 * lane, choice = AI_CHOICE + 2 * lane;
    if (rds16(last) == key) {
        if (rds16(choice) != 0 && key != 0) { SP += 88; return key < 0 ? PAD_RIGHT : PAD_LEFT; }
    } else {
        wr16(last, (u16)key);
        s32 r = (s32)CALL0(RAND) % 100;
        wr16(choice, r < rds16(AI_THRESHOLDS + 2 * lane) ? 1 : 0);
    }

    u32 rec = path_rec(seg);
    s32 cdx = rds16(rec + 64 + 2 * lane), cdz = rds16(rec + 80 + 2 * lane);
    if (cdx != 0 || cdz != 0) {                               /* point de contrôle : saut à l'approche */
        u32 px = rd32(rec + 4 * lane);
        px = rev ? 0u - px - (u32)cdx : px + (u32)cdx;
        u32 dx = (u32)x - px, dz = (u32)z - (rd32(rec + 32 + 4 * lane) + (u32)cdz);
        s32 d2 = (s32)(dx * dx + dz * dz);
        if (d2 <= 0xB71AFF) { SP += 88; return d2 > 0xC34FF ? PAD_CROSS : 0; }
    }
    u16 fl = rd16(rec + 128 + 2 * lane);
    if (fl & 1) buttons |= PAD_UP;
    else if (fl & 2) buttons |= PAD_DOWN;
    if (iabs(heading - moving) >= 769) buttons |= PAD_SQUARE;     /* dérape : on freine */

    /* caps vers le point de passage de ce segment et du suivant */
    u32 a = rec + 4 * lane, b = path_rec(rds16(rec + 96 + 2 * lane)) + 4 * lane;
    u32 xa = rd32(a), xb = rd32(b);
    if (rev) { xa = 0u - xa; xb = 0u - xb; }
    s32 h1 = (s16)CALL4(SBC2_HEADING, (u32)x, (u32)z, xa, rd32(a + 32));
    s32 h2 = (s16)CALL4(SBC2_HEADING, (u32)x, (u32)z, xb, rd32(b + 32));
    s32 d1 = (s16)iabs(h1 - heading), turn;
    if (d1 >= 1537) turn = iabs(h2 - heading);
    else { u32 sum = (u32)(d1 + iabs(h2 - heading)); turn = (s32)((sum + (sum >> 31)) >> 1); }
    u32 dir;
    if (h2 > 0) dir = heading > 0 ? (heading < h2 ? PAD_RIGHT : PAD_LEFT) : ((s16)turn < 2049 ? PAD_RIGHT : PAD_LEFT);
    else dir = heading < 0 ? (heading < h2 ? PAD_RIGHT : PAD_LEFT) : ((s16)turn < 2049 ? PAD_LEFT : PAD_RIGHT);
    s32 tt = (s16)turn;
    if (tt >= 49) {
        if (tt >= 193) buttons &= ~PAD_DOWN;
        if (tt >= 769) buttons |= PAD_SQUARE;
        buttons |= dir;
    }

    /* vitesse limitée sur ce segment (en pour cent de speed_max) */
    s32 pct = rds16(rec + 112 + 2 * lane);
    if (pct != 100 && (s32)((u32)(speed_max / 100) * (u32)pct) < speed) buttons |= PAD_SQUARE;
    if ((buttons & PAD_SQUARE) && !(buttons & (PAD_LEFT | PAD_RIGHT))) buttons &= ~PAD_SQUARE;
    SP += 88;
    return buttons;
}

/* ================================================================== logo, annonce à deux temps */

/* 0x80081D14 : logo qui tombe en rétrécissant (15 images, rebond) puis reste au-dessus du milieu de l'écran, image
 * *cnt ; cnt avance d'une image sauf en pause. Renvoie la primitive suivante */
static u32 sbc2_title_drop(u32 ot, u32 p, u32 cnt, u32 pause) {
    SP -= 64;
    u32 f = SP, img = f + 32;
    copy_bytes(img, TITLE_DESC, 10);
    s32 t = rds32(cnt);
    if (t >= 0) {
        s32 y = -32, scale = 256;
        if (t < 15) {
            s32 d = 13 - t;
            y = (s32)((u32)-d * (u32)d) - 28;
            scale = (15 - t) * 32 + 256;
        }
        wr32(f + 16, (u32)y); wr32(f + 20, 0); wr32(f + 24, (u32)scale); wr32(f + 28, 0);
        p = CALL4(SPRITE_ROT_ADD, ot, p, img, 0);
        p = CALL3(TPAGE_ADD, ot, p, rd16(img + 8));
        if (!pause) wr32(cnt, rd32(cnt) + 1);
    }
    SP += 64;
    return p;
}

/* arrivée par la droite de l'image img (bandes penchées) à l'image t (0..4) */
static s32 arrive_x(u32 img, s32 t) {
    s32 half = rds16(img + 2) / 2;
    return ((5 - t) * (half + 160)) / 5 - half;
}

/* 0x80081E44 : annonce à deux temps (deux images à bandes) ; sans second temps (two == 0) la première reste ;
 * sinon elle part vers la gauche à l'image 31 et la seconde arrive. cnt avance sauf en pause. Renvoie la suite */
static u32 sbc2_strip_banner2_draw(u32 ot, u32 p, u32 cnt, u32 two, u32 pause) {
    SP -= 80;
    u32 f = SP, img0 = f + 24, img1 = f + 34;
    copy_bytes(img0, BANNER2_DESC, 20);
    s32 t = rds32(cnt);
    if (t >= 0) {
        u32 img = img0;
        s32 step = 0, x;
        if (t < 5) { step = 6; x = arrive_x(img0, t); goto draw; }
        if ((t -= 5) < 11) { step = rds16(BANNER_WAVE + 2 * t); goto center; }
        t -= 11;
        if (two == 0 || t < 20) goto center;
        if ((t -= 20) < 5) {                                  /* la première part, la seconde arrive */
            s32 half = rds16(img0 + 2) / 2;
            p = skew3(f, ot, p, 6, (-t * (half + 160)) / 5 - half, -32 - rds16(img0 + 4) / 2, img0);
            img = img1; step = 6; x = arrive_x(img1, t);
            goto draw;
        }
        img = img1;
        if ((t -= 5) < 11) step = rds16(BANNER_WAVE + 2 * t);
    center:
        x = -rds16(img + 2) / 2;
    draw:
        p = skew3(f, ot, p, step, x, -32 - rds16(img + 4) / 2, img);
        if (!pause) wr32(cnt, rd32(cnt) + 1);
    }
    SP += 80;
    return p;
}

/* ================================================================== texte */

/* 0x8008AFC8 : écrit le texte text en (x, y) avec la police font, dans l'entrée ot, puis son DR_MODE */
static void sbc2_print(u32 ot, u32 font, u32 text, u32 x, u32 y, u32 z) {
    SP -= 48;
    u32 fp = FONTS + font * FONT_SIZE;
    wr32(SP + 16, y);
    wr32(SP + 20, (u32)(s32)rds16(fp + 32));
    wr32(SP + 24, (u32)(s32)rds16(fp + 34));
    wr32(SP + 28, z);
    CALL4(SBC2_TEXT_DRAW, ot, fp, text, x);
    CALL2(SBC2_ADD_MODE, ot, fp + 20);
    SP += 48;
}

/* 0x8008B354 : couleur (r, v, b) de la police font */
static void sbc2_font_color(u32 font, u32 r, u32 g, u32 b) {
    u32 fp = FONTS + font * FONT_SIZE;
    wr8(fp + 4, (u8)r); wr8(fp + 5, (u8)g); wr8(fp + 6, (u8)b);
}

/* ------------------------------------------------------------------ registres -> C */
static void sbc2_banner_frame_(void)   { V0 = sbc2_banner_frame(A0, A1, A2, A3); }
static void sbc2_banner_shatter_(void) { V0 = sbc2_banner_shatter(A0, A1, (s32)A2); }
static void sbc2_strip_banner_draw_(void)    { V0 = sbc2_strip_banner_draw(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void sbc2_paths_init_(void)     { sbc2_paths_init(A0); }
static void sbc2_ai_pad_(void) {
    V0 = sbc2_ai_pad(A0, A1, (s32)A2, (s32)A3, (s32)game_arg(5), (s32)game_arg(6), (s32)game_arg(7), game_arg(8),
                     (s32)game_arg(10), game_arg(11));
}
static void sbc2_heading_to_(void)     { V0 = (u32)sbc2_heading_to((s32)A0, (s32)A1, (s32)A2, (s32)A3); }
static void sbc2_title_drop_(void)     { V0 = sbc2_title_drop(A0, A1, A2, A3); }
static void sbc2_strip_banner2_draw_(void)   { V0 = sbc2_strip_banner2_draw(A0, A1, A2, A3, game_arg(4)); }
static void sbc2_print_(void)          { sbc2_print(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void sbc2_font_color_(void)     { sbc2_font_color(A0, A1, A2, A3); }

const GameFn game_sbc2_e[] = {
    { 0x8007B818, 119, 0xFF306807, sbc2_banner_frame_,   "sbc2_banner_frame",   OUT_V0, 160 },
    { 0x8007B9F4, 171, 0x167A363B, sbc2_banner_shatter_, "sbc2_banner_shatter", OUT_V0, 3294 },
    { 0x8007E078, 123, 0x2288BE86, sbc2_strip_banner_draw_,  "sbc2_strip_banner_draw",  OUT_V0, 39 },
    { 0x8007F368,  22, 0xD8E1F34E, sbc2_paths_init_,     "sbc2_paths_init",     0,      106 },
    { 0x8007F3C0, 411, 0xDF13247C, sbc2_ai_pad_,         "sbc2_ai_pad",         OUT_V0, 358 },
    { 0x8007FB78,  21, 0x23AD4583, sbc2_heading_to_,     "sbc2_heading_to",     OUT_V0, 44 },
    { 0x80081D14,  76, 0x2C3A1F40, sbc2_title_drop_,     "sbc2_title_drop",     OUT_V0, 33 },
    { 0x80081E44, 215, 0xBA703D31, sbc2_strip_banner2_draw_, "sbc2_strip_banner2_draw", OUT_V0, 49 },
    { 0x8008AFC8,  37, 0xBA6974C2, sbc2_print_,          "sbc2_print",          0,      531 },
    { 0x8008B354,  12, 0x0926C752, sbc2_font_color_,     "sbc2_font_color",     0,      12 },
    { 0 } };
