/* Course (overlay SBC1.BIN) : collisions avec le décor, manettes, effets (particules), images de l'écran de course.
 * Les fonctions viennent de l'overlay sbc1 ; adresses dans 0x8005xxxx..0x8008xxxx (code) et 0x8008C000.. (données). */
#include "../game.h"

/* --- fonctions de l'exe --- */
#define READ_PADS     0x8001B51Cu   /* ReadPads(port, tampon) : état d'une manette */
#define MALLOC        0x8001F270u   /* réserve n octets dans le tas du jeu (0 si plein) */
#define LOAD_IMAGE    0x80029B7Cu   /* LoadImage(rect, pixels) */
#define STORE_IMAGE   0x80029BE0u   /* StoreImage(rect, pixels) */
#define MOVE_IMAGE    0x80029C44u   /* MoveImage(rect, x, y) */
#define DRAW_SYNC     0x800298B8u   /* DrawSync(mode) */
#define RAND          0x80044D30u   /* rand() */

/* --- fonctions de l'overlay --- */
#define SBC1_COLLISION_CLEAR 0x80071BA4u
#define SBC1_SLOT_CLEAR      0x80074AA8u

/* --- variables de l'overlay sbc1 --- */
/* maillage de collision de la piste (fichier chargé) */
#define COL_MESH_HEAD   0x80090DD0u   /* u32 : début des données qui suivent l'en-tête (fichier + 8) */
#define COL_VERTS       0x8008FE98u   /* u32 : sommets (8 octets chacun) */
#define COL_FACES       0x8008FE9Cu   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_NB_A        0x8008FEA0u   /* u16 : premier compte de l'en-tête (+4) */
#define COL_NB_B        0x8008FEA4u   /* u16 : second compte de l'en-tête (+6) */
#define COL_TIMER       0x8008FEA8u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST        0x8008FEACu   /* s32 : plus grande distance trouvée */
#define COL_LAST        0x8008FEB0u   /* s32 : dernière face touchée (-1 : aucune) */
#define COL_FLAGS       0x8008FEB4u
#define COL_START_PAIR  0x8008FEB8u   /* u32 : paire de points de départ de la course (table 0x8008CC98) */
#define COL_SEEN_N      0x8008FEBCu   /* s32 : nombre de faces déjà traitées cette image */
#define COL_SEEN        0x8008FEC0u   /* s32[64] : faces déjà traitées (-1 : libre) */
#define START_PAIRS     0x8008CC98u   /* 12 octets par course : deux points {s16 x, s16 ?, s16 drapeau} */
#define COL_FLAG2       0x80090FE8u
#define COL_MODE_A      0x80090FF8u   /* dépend de la course (1, 3 ou 76) */
#define COL_MODE_B      0x80091008u   /* dépend de la course (1, 3, 4 ou 76) */
#define SBC1_COURSE     0x80091034u   /* u32 : description de la course (+20 s16 : numéro de piste) */
/* joueurs */
#define PLAYERS         0x8008CD18u   /* joueurs, 696 octets chacun */
#define PLAYER_SIZE     696u
#define PLAYER_CUR      0x8008FFC8u   /* u32 : joueur en cours */
#define PLAYER_AUX      0x8008E848u   /* 12 octets par joueur */
#define PLAYER_AUX_CUR  0x80090DC8u   /* u32 : entrée de PLAYER_AUX du joueur en cours */
#define MENU_CURSOR     0x8008FFC0u   /* s32 : ligne choisie du menu de la course (sbc1_menu, sbc1_f.c) */
/* manettes */
#define PAD_BUTTONS     0x8008FFD0u   /* u32 : boutons des deux manettes (manette 1 en bas, manette 2 en haut) */
#define PAD_BUF1        0x8008FFD4u   /* tampon de la manette 1 (36 octets), puis celui de la manette 2 */
#define PAD_ERR1        0x80091184u   /* s32 : -1 si la manette 1 ne répond pas correctement */
#define PAD_ERR2        0x80091188u
/* images de l'écran de course (tampons en RAM pour la mémoire vidéo) */
#define BUF_360         0x80090020u   /* u32 : tampon de 360 octets */
#define BUF_216         0x80090024u   /* u32 : tampon de 216 octets */
#define BUF_180         0x80090028u   /* u32 : tampon de 180 octets */
#define BUF_108         0x8009002Cu   /* u32 : tampon de 108 octets */
#define BUF_36          0x80090030u   /* u32 : tampon de 36 octets */
#define CLUT_SAVE       0x800903A0u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */
/* particules */
#define PART_COLOR      0x8009102Cu   /* 4 octets : couleur des particules (127,127,127 par défaut) */

/* ------------------------------------------------------------------------------------------------------------- */

/* 0x800706D0 : branche le maillage de collision d'un fichier (data = fichier, chargé en hdr) */
static void sbc1_col_mesh_set(u32 hdr, u32 data) {
    wr32(COL_MESH_HEAD, hdr + 8);
    wr32(COL_VERTS, data + rd32(data + 8));
    wr16(COL_NB_A, rd16(data + 4));
    wr16(COL_NB_B, rd16(data + 6));
    wr32(COL_FACES, data + rd32(data + 12));
}

/* 0x80071BA4 : oublie les faces déjà traitées (liste remplie de -1) */
static void sbc1_col_seen_clear(void) {
    wr32(COL_SEEN_N, 0);
    for (int i = 63; i >= 0; i--) wr32(COL_SEEN + 4 * i, (u32)-1);
}

/* 0x8007071C : remet à zéro l'état des collisions au départ d'une course */
static void sbc1_col_reset(void) {
    SP -= 24;
    s16 track = rds16(rd32(SBC1_COURSE) + 20);
    wr32(COL_TIMER, 0);
    u32 pair = START_PAIRS + (u32)(s32)track * 12;
    wr32(COL_START_PAIR, pair);
    for (int i = 0; i < 2; i++) {
        u32 pt = pair + 6 * i;
        wr16(pt + 4, rds16(pt) >= 0 ? 0xFFFF : 0);   /* point valable */
    }
    wr32(COL_BEST, 0);
    wr32(COL_LAST, (u32)-1);
    wr32(COL_FLAGS, 0);
    wr32(COL_FLAG2, 0);
    u32 a, b;
    switch (track) {
    case 0:  a = 1;  b = 1;  break;
    case 10: a = 3;  b = 3;  break;
    case 14: a = 76; b = 76; break;
    default: a = 1;  b = 4;  break;
    }
    wr32(COL_MODE_A, a);
    wr32(COL_MODE_B, b);
    CALL0(SBC1_COLLISION_CLEAR);
    SP += 24;
}

/* 0x80073D60 */
static void sbc1_menu_cursor_clear(void) { wr32(MENU_CURSOR, 0); }

/* 0x80074848 : choisit le joueur en cours */
static void sbc1_player_select(u32 n) {
    wr32(PLAYER_CUR, PLAYERS + n * PLAYER_SIZE);
    wr32(PLAYER_AUX_CUR, PLAYER_AUX + n * 12);
}

/* 0x80074AA8 : remet à zéro un emplacement de 52 octets (les champs +28, +30, +38 à -1) */
static void sbc1_slot_clear(u32 s) {
    wr8(s + 4, 0); wr8(s + 5, 0); wr8(s + 3, 0); wr8(s + 6, 0); wr8(s + 2, 0); wr8(s + 7, 0); wr8(s + 8, 0);
    wr16(s + 10, 0); wr16(s + 12, 0); wr16(s + 14, 0); wr16(s + 16, 0);
    wr32(s + 20, 0); wr32(s + 24, 0);
    wr16(s + 28, 0xFFFF); wr16(s + 30, 0xFFFF);
    wr16(s + 32, 0); wr16(s + 34, 0); wr16(s + 48, 0); wr16(s + 36, 0);
    wr16(s + 38, 0xFFFF);
    wr32(s + 40, 0); wr32(s + 44, 0);
    wr8(s + 1, 0);
}

/* 0x80075584 : oublie l'état des manettes */
static void sbc1_pads_clear(void) {
    wr32(PAD_BUTTONS, 0);
    wr32(PAD_ERR1, 0);
    wr32(PAD_ERR2, 0);
}

/* 0x800755A4 : lit les deux manettes ; renvoie leurs boutons (manette 1 en bas, manette 2 en haut) */
static u32 sbc1_pads_read(void) {
    SP -= 32;
    u32 p1 = CALL2(READ_PADS, 0, PAD_BUF1);
    u32 p2 = CALL2(READ_PADS, 1, PAD_BUF1 + 36);
    wr32(PAD_ERR1, (p1 & 0xFFFF0000u) ? (u32)-1 : 0);
    wr32(PAD_ERR2, (p2 & 0xFFFF0000u) ? (u32)-1 : 0);
    u32 b = (p1 & 0xFFFF) | p2 << 16;
    wr32(PAD_BUTTONS, b);
    SP += 32;
    return b;
}

/* 0x80075658 : crochet vide (renvoie 0) */
static u32 sbc1_pads_hook(void) { return 0; }

/* 0x80075BC8 : réserve deux tampons d'images ; renvoie -1 si tout va bien, 0 si le tas est plein */
static u32 sbc1_alloc_bufs_a(void) {
    u32 p = CALL1(MALLOC, 360);
    wr32(BUF_360, p);
    if (!p) return 0;
    p = CALL1(MALLOC, 216);
    wr32(BUF_216, p);
    return p ? (u32)-1 : 0;
}

/* 0x80076908 : même chose pour trois autres tampons */
static u32 sbc1_alloc_bufs_b(void) {
    u32 p = CALL1(MALLOC, 180);
    wr32(BUF_180, p);
    if (!p) return 0;
    p = CALL1(MALLOC, 108);
    wr32(BUF_108, p);
    if (!p) return 0;
    p = CALL1(MALLOC, 36);
    wr32(BUF_36, p);
    return p ? (u32)-1 : 0;
}

/* 0x8007A5D8 : remet à zéro un groupe de particules (e : +0 tableau, +4 nombre, 20 octets par particule) */
static void sbc1_particles_reset(u32 e) {
    wr32(e + 8, 0);
    wr16(e + 12, 0); wr16(e + 16, 0); wr16(e + 14, 0);
    wr16(e + 18, 1);
    for (s32 i = 0; i < rds32(e + 4); i++) {
        u32 p = rd32(e) + 20 * (u32)i;
        wr16(p + 4, 0); wr16(p + 2, 0); wr16(p, 0);
        wr32(p + 12, 0); wr32(p + 8, 0); wr32(p + 16, 0);
    }
}

/* 0x800802D8 : garde en RAM les deux palettes de 16 couleurs de (768,455) et (784,455) */
static void sbc1_clut_save(void) {
    SP -= 32;
    u32 r = SP + 16;
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    CALL2(STORE_IMAGE, r, CLUT_SAVE);
    wr16(r, 784);
    CALL2(STORE_IMAGE, r, CLUT_SAVE + 64);
    V0 = CALL1(DRAW_SYNC, 0);
    SP += 32;
}

/* --- primitives (libgpu de l'exe) --- */
#define SET_SPRT        0x80028F08u   /* SetSprt(p) */
#define SET_POLY_GT4    0x80028ECCu   /* SetPolyGT4(p) */
#define GET_CLUT        0x80028BDCu   /* GetClut(x, y) */
#define GET_TPAGE       0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_DRAW_MODE   0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
/* --- son (libspu de l'exe) --- */
#define SPU_KEY_ON_ATTR 0x8003F6E0u   /* SpuSetKeyOnWithAttr(attr) */
#define SPU_VOICE_ATTR  0x8003FD5Cu   /* SpuSetVoiceAttr(attr) */
#define SPU_NOISE_VOICE 0x8003F268u   /* SpuSetNoiseVoice(on, voix) */
#define SPU_NOISE_CLOCK 0x8003F494u   /* SpuSetNoiseClock(n) */
#define SPU_SET_KEY     0x8003F4E4u   /* SpuSetKey(on, voix) */
#define SND_BANK_BASE   0x800592C4u   /* u32 : adresse des sons dans la mémoire du SPU */
#define SND_BANK_OFFS   0x800592CCu   /* u32 : table des positions des sons */

/* images animées de l'écran de course */
#define SCROLL_TIMER    0x8008E9C0u   /* s16 : compteur d'images du défilement de texture */
#define SCROLL_BUF      0x80090258u   /* colonne de 2 x 41 pixels gardée pendant le défilement */
/* points tirés au hasard */
#define RPOINTS_N       0x80090DD8u   /* s32 : nombre de points */
#define RPOINTS         0x80090FE0u   /* u32 : tableau de points (12 octets : 3 x s16 au hasard, puis 0x7FFF7FFF) */
/* sprites de l'écran (tampons réservés par sbc1_alloc_bufs_b) : SPRT 20 octets, DR_MODE 12, position 4 */
#define SPRITE_N        0x80090E0Cu   /* s32 : sprites posés dans SPRITES (8 au plus) */
#define SPRITES         0x80090E10u   /* 8 x 52 octets : SPRT, DR_MODE, puis position et taille */
/* jauges */
#define GAUGES          0x8008E928u   /* 8 octets par jauge : s32 maximum, s32 paramètre (diviseur) */
#define GAUGE_5         0x8007D6F0u
#define GAUGE_6         0x8007D77Cu
#define GAUGE_8         0x8007D814u
#define GAUGE_9         0x8007D8A8u
/* bruit du vent (voix 22, bruit du SPU) */
#define WIND_SND_TYPE   0x80090080u   /* s32 : sorte de son (paramètre) */
#define WIND_PITCH      0x80090078u   /* s32 : hauteur (1486) */
#define WIND_STEP       0x8009007Cu   /* s32 : niveau lissé de la voix 21 (son de la neige) */
#define WIND_CLOCK      0x80090084u   /* s32 : horloge du bruit (50) */
#define WIND_VOL        0x80090088u   /* s32 : niveau lissé du bruit (voix 22) */
#define WIND_PITCHES    0x8008BE80u   /* s32 par sorte : hauteur de la voix 21 */
#define WIND_SOUNDS     0x8008BE94u   /* s32 par sorte : numéro du son de la voix 21 */

/* 0x80080218 : fait défiler de 2 pixels, une image sur deux, une bande de texture de 12 x 41 en (1010,267) */
static void sbc1_texture_scroll(void) {
    SP -= 40;
    s16 t = (s16)(rd16(SCROLL_TIMER) + 1);
    wr16(SCROLL_TIMER, (u16)t);
    if (t < 2) { SP += 40; return; }
    u32 r = SP + 16;
    wr16(r, 1010); wr16(r + 2, 267); wr16(r + 4, 2); wr16(r + 6, 41);
    CALL2(STORE_IMAGE, r, SCROLL_BUF);            /* garde la colonne de gauche */
    wr16(r, 1012); wr16(r + 4, 10);
    CALL3(MOVE_IMAGE, r, 1010, 267);              /* décale le reste de 2 pixels vers la gauche */
    wr16(r, 1020); wr16(r + 4, 2);
    CALL2(LOAD_IMAGE, r, SCROLL_BUF);             /* et remet la colonne à droite */
    wr16(SCROLL_TIMER, 0);
    SP += 40;
}

/* 0x80080348 : remet les deux palettes gardées par sbc1_clut_save : 1 = échangées, 2 = chacune à sa place, autre :
 * la première aux deux places */
static u32 sbc1_clut_restore(s16 mode) {
    SP -= 32;
    u32 r = SP + 16;
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    u32 a = CLUT_SAVE, b = CLUT_SAVE;
    if (mode == 1) a = CLUT_SAVE + 64;
    else if (mode == 2) b = CLUT_SAVE + 64;
    CALL2(LOAD_IMAGE, r, a);
    wr16(r, 784);
    u32 v = CALL2(LOAD_IMAGE, r, b);
    SP += 32;
    return v;
}

/* 0x800795C8 : réserve n points et les tire au hasard */
static void sbc1_rpoints_init(s32 n) {
    SP -= 48;
    wr32(RPOINTS_N, (u32)n);
    wr32(RPOINTS, CALL1(MALLOC, (u32)n * 12));
    for (s32 i = 0; i < n; i++) {
        wr16(rd32(RPOINTS) + 12 * i, (u16)(CALL0(RAND) << 1));
        wr16(rd32(RPOINTS) + 12 * i + 2, (u16)(CALL0(RAND) << 1));
        u32 p = rd32(RPOINTS) + 12 * i;
        wr16(p + 4, (u16)(CALL0(RAND) << 1));
        wr32(p + 8, 0x7FFF7FFFu);
    }
    SP += 48;
}

/* 0x80079B14 : crée un groupe de n particules (couleur : 3 octets r, g, b ou 0 pour un gris moyen) ; renvoie le
 * groupe (en-tête de 20 octets suivi des particules) */
static u32 sbc1_particles_new(s32 n, u32 color) {
    SP -= 40;
    u32 e = CALL1(MALLOC, (u32)n * 20 + 20);
    wr32(e, e + 20);
    wr32(e + 4, (u32)n);
    wr32(e + 8, 0);
    wr16(e + 16, 0); wr16(e + 14, 0);
    wr16(e + 18, 1);
    if (!color) {
        wr8(PART_COLOR + 2, 127); wr8(PART_COLOR + 1, 127); wr8(PART_COLOR, 127);
    } else {
        wr32(PART_COLOR, rd8(color) | rd8(color + 1) << 8 | rd8(color + 2) << 16 | (u32)rd8(color + 3) << 24);
    }
    for (s32 i = 0; i < rds32(e + 4); i++) {
        u32 p = rd32(e) + 20 * (u32)i;
        wr16(p + 4, 0); wr16(p + 2, 0); wr16(p, 0);
        wr32(p + 12, 0); wr32(p + 8, 0); wr32(p + 16, 0);
    }
    SP += 40;
    return e;
}

/* 0x8007D5C8 : niveau (0..255) de la valeur v de la jauge n : proportionnel, sauf les jauges 5, 6, 8 et 9 qui ont
 * leur propre calcul */
static u32 sbc1_gauge_level(s32 n, s32 v) {
    if (v < 0) return 0;
    u32 g = GAUGES + 8 * (u32)n;
    if (rds32(g) < v) return 255;
    switch (n) {
    case 5: return CALL2(GAUGE_5, (u32)v, rd32(g + 4));
    case 6: return CALL2(GAUGE_6, (u32)v, rd32(g + 4));
    case 8: return CALL2(GAUGE_8, (u32)v, rd32(g + 4));
    case 9: return CALL2(GAUGE_9, (u32)v, rd32(g + 4));
    default: return (u32)((s32)((u32)v * 255) / rds32(g + 4));
    }
}

/* 0x8007DA58 : lance le bruit du vent (voix 22, bruit du SPU) et, sauf pour la sorte 2, un son sur la voix 21 */
static void sbc1_wind_start(s32 type) {
    SP -= 88;
    u32 at = SP + 16;                               /* SpuVoiceAttr */
    if (type != 2) {
        u32 pitch = rd32(WIND_PITCHES + 4 * type);
        wr32(at + 4, 0xFF9F);
        wr32(at, 1u << 21);
        wr32(at + 36, 1); wr32(at + 40, 1); wr32(at + 44, 3);   /* modes des enveloppes */
        wr16(at + 56, 15);
        u32 snd = rd32(WIND_SOUNDS + 4 * type);
        wr16(at + 8, 0); wr16(at + 10, 0); wr16(at + 12, 0); wr16(at + 14, 0);   /* volumes */
        wr16(at + 48, 0); wr16(at + 50, 0); wr16(at + 52, 0); wr16(at + 54, 0);
        wr16(at + 20, (u16)pitch);
        wr32(at + 28, rd32(SND_BANK_BASE) + rd32(rd32(SND_BANK_OFFS) + 4 * snd));
        CALL1(SPU_KEY_ON_ATTR, at);
    }
    wr32(at + 4, 0xFF0F);
    wr32(at, 1u << 22);
    CALL1(SPU_VOICE_ATTR, at);
    CALL2(SPU_NOISE_VOICE, 1, 1u << 22);
    wr32(WIND_CLOCK, 50);
    CALL1(SPU_NOISE_CLOCK, 50);
    wr32(WIND_VOL, 0);
    CALL2(SPU_SET_KEY, 1, 1u << 22);
    wr32(WIND_PITCH, 1486);
    wr32(WIND_STEP, 0);
    wr32(WIND_SND_TYPE, (u32)type);
    SP += 88;
}

/* 0x800764FC : prépare le sprite n des tampons de l'écran : image (u, v) de la page de texture, palette (cx, cy),
 * taille w x h, position (x, y), transparence abr */
static void sbc1_screen_sprite_set(u32 n, u32 u, u32 v, u32 cx, u32 cy, u16 w, u16 h, u16 x, u16 y, u32 abr) {
    SP -= 64;
    u32 sp = rd32(BUF_180) + n * 20;
    u32 dm = rd32(BUF_108) + n * 12;
    u32 pos = rd32(BUF_36) + n * 4;
    CALL1(SET_SPRT, sp);
    wr8(sp + 4, 128); wr8(sp + 5, 128); wr8(sp + 6, 128);
    u32 clut = CALL2(GET_CLUT, cx, cy);
    u32 px = u & 0xFFC0, py = v & 0xFF00;          /* page de texture */
    wr16(sp + 14, (u16)clut);
    wr8(sp + 12, (u8)((u - px) << 2));
    wr8(sp + 13, (u8)v);
    wr16(sp + 16, w); wr16(sp + 18, h);
    u32 tpage = CALL4(GET_TPAGE, 0, abr, px, py);
    wr32(SP + 16, 0);
    CALL4(SET_DRAW_MODE, dm, 0, 0, tpage & 0xFFFF);
    wr16(pos, x); wr16(pos + 2, y);
    SP += 64;
}

/* 0x8007663C : prépare un quadrilatère texturé (POLY_GT4) de w x h pixels de texture en (u, v), affiché de (0, 0)
 * à (x1, y1) ; les deux sommets du bas sont jaunes (bleu à 0) */
static void sbc1_quad_set(u32 p, u32 u, u32 v, u32 cx, u32 cy, u32 w, u32 h, u16 x1, u16 y1) {
    SP -= 56;
    CALL1(SET_POLY_GT4, p);
    wr16(p + 14, (u16)CALL2(GET_CLUT, cx, cy));
    u32 px = u & 0xFFC0;
    wr16(p + 26, (u16)CALL4(GET_TPAGE, 0, 0, px, v & 0xFF00));
    u32 u0 = (u - px) << 2, u1 = u0 + w, v1 = v + h - 1;
    wr8(p + 13, (u8)v); wr8(p + 25, (u8)v);
    wr8(p + 4, 128);  wr8(p + 5, 128);  wr8(p + 6, 128);
    wr8(p + 16, 128); wr8(p + 17, 128); wr8(p + 18, 128);
    wr8(p + 28, 128); wr8(p + 29, 128); wr8(p + 30, 0);
    wr8(p + 40, 128); wr8(p + 41, 128); wr8(p + 42, 0);
    wr8(p + 12, (u8)u0); wr8(p + 24, (u8)u1);
    wr8(p + 36, (u8)u0); wr8(p + 37, (u8)v1);
    wr8(p + 48, (u8)u1); wr8(p + 49, (u8)v1);
    wr16(p + 8, 0);  wr16(p + 10, 0);
    wr16(p + 20, x1); wr16(p + 22, 0);
    wr16(p + 32, 0);  wr16(p + 34, y1);
    wr16(p + 44, x1); wr16(p + 46, y1);
    SP += 56;
}

/* 0x80076778 : ajoute un sprite à la liste SPRITES (8 au plus) ; renvoie son numéro, -1 si la liste est pleine */
static u32 sbc1_sprite_add(s16 u, s16 v, s16 cx, s16 cy, u16 w, u16 h, u16 a, u16 b, u32 abr) {
    SP -= 80;
    s32 n = rds32(SPRITE_N);
    if (n >= 8) { SP += 80; return (u32)-1; }
    u32 e = SPRITES + 52 * (u32)n;
    CALL1(SET_SPRT, e);
    wr8(e + 4, 128); wr8(e + 5, 128); wr8(e + 6, 128);
    u32 clut = CALL2(GET_CLUT, (u32)(s32)cx, (u32)(s32)cy);
    u32 px = (u32)(s32)u & 0xFFC0, py = (u32)(s32)v & 0xFF00;
    wr16(e + 14, (u16)clut);
    wr8(e + 12, (u8)(((u32)(s32)u - px) << 2));
    wr8(e + 13, (u8)v);
    wr16(e + 16, w); wr16(e + 18, h);
    u32 tpage = CALL4(GET_TPAGE, 0, abr, px, py);
    wr32(SP + 16, 0);
    CALL4(SET_DRAW_MODE, e + 20, 0, 0, tpage & 0xFFFF);
    n = rds32(SPRITE_N);
    wr32(e + 44, (u32)(s32)cx); wr32(e + 48, (u32)(s32)cy);
    wr32(e + 36, (u32)(s32)u);  wr32(e + 40, (u32)(s32)v);
    wr16(e + 32, a); wr16(e + 34, b);
    wr32(SPRITE_N, (u32)(n + 1));
    SP += 80;
    return (u32)n;
}

#define BZERO           0x80044D00u   /* bzero(p, n) */
#define SBC1_FX_PARAM   0x8008C904u   /* s32 : paramètre de la course (mode ? -1 : aucun), gardé dans l'enregistrement */
#define REC_SIZE        15348u        /* enregistrement de la descente (dans le joueur, en +3260) */

/* 0x80075A94 : comme sbc1_screen_sprite_set, pour les autres tampons (BUF_360 / BUF_216) ; la position va dans le
 * sprite lui-même */
static void sbc1_screen_sprite2_set(u32 n, u32 u, u32 v, u32 cx, u32 cy, u16 w, u16 h, u16 x, u16 y, u32 abr) {
    SP -= 64;
    u32 sp = rd32(BUF_360) + n * 20;
    u32 dm = rd32(BUF_216) + n * 12;
    CALL1(SET_SPRT, sp);
    wr8(sp + 4, 128); wr8(sp + 5, 128); wr8(sp + 6, 128);
    u32 clut = CALL2(GET_CLUT, cx, cy);
    u32 px = u & 0xFFC0, py = v & 0xFF00;
    wr16(sp + 14, (u16)clut);
    wr8(sp + 12, (u8)((u - px) << 2));
    wr8(sp + 13, (u8)v);
    wr16(sp + 16, w); wr16(sp + 18, h);
    u32 tpage = CALL4(GET_TPAGE, 0, abr, px, py);
    wr32(SP + 16, 0);
    CALL4(SET_DRAW_MODE, dm, 0, 0, tpage & 0xFFFF);
    wr16(sp + 8, x); wr16(sp + 10, y);
    SP += 64;
}

/* 0x800748F0 : prépare l'enregistrement de la descente du joueur p (REC_SIZE octets en p+3260, position de départ
 * start : 2 x s16) ; si src contient un enregistrement de la même piste avec le même paramètre, il est repris */
static void sbc1_record_init(u32 p, u32 start, u32 src) {
    SP -= 48;
    u32 rec = p + 3260;
    s16 track = rds16(rd32(SBC1_COURSE) + 20);
    wr32(p + 3256, 0);
    wr32(p + 3252, 0);
    CALL2(BZERO, rec, REC_SIZE);
    wr32(rec, 0);
    wr8(rec + 8, (u8)rd32(SBC1_FX_PARAM));
    wr8(rec + 9, (u8)track);
    wr16(rec + 10, rd16(start));
    wr16(rec + 14, 0); wr16(rec + 16, 0); wr16(rec + 18, 0);
    wr32(rec + 4, 0);
    wr16(rec + 12, rd16(start + 2));
    for (int i = 0; i < 6; i++) CALL1(SBC1_SLOT_CLEAR, rec + 20 + 52 * i);
    CALL1(SBC1_SLOT_CLEAR, p + 2124);
    wr32(p + 2120, rec + 20);
    /* rec + 332 + 4 i : somme des i premières valeurs de l'entrée du joueur dans PLAYER_AUX */
    u32 aux = rd32(PLAYER_AUX_CUR);
    for (int i = 0; i < 4; i++) {
        u32 e = rec + 4 * i;
        wr32(e + 332, 0);
        for (int j = 0; j < i; j++) wr32(e + 332, rd32(e + 332) + rd32(aux + 4 * j));
    }
    if (src && rd32(src) && (u32)rd8(src + 9) == (u32)(s32)rds16(rd32(SBC1_COURSE) + 20)
        && (u32)(s32)rds8(src + 8) == rd32(SBC1_FX_PARAM)) {
        for (u32 k = 0; k < REC_SIZE; k += 4) wr32(rec + k, rd32(src + k));
    }
    SP += 48;
}

#define TEXT_SET_TEX    0x8001EC64u   /* exe : page de texture et palette de la police (u, v, cx, cy) */
#define TEXT_SET_PARAM  0x8001ED38u   /* exe : pose un réglage de la police (mot 0x8005836C) */
#define SBC1_SPRITE_COLOR 0x80088BE8u /* couleur (r, g, b) et transparence d'un sprite de SPRITES */
#define SBC1_SPRITE_ADD   0x80076778u
#define SBC1_SCREEN_SPRITE_SET 0x800764FCu
#define SBC1_QUAD_SET     0x8007663Cu
#define HUD_SPRITE_A    0x80091000u   /* s32 : numéro du premier sprite de SPRITES */
#define HUD_SPRITE_B    0x8009100Cu   /* s32 : numéro du second (transparent) */
#define HUD_QUAD        0x80090034u   /* POLY_GT4 de l'écran de course */

/* pose les arguments 5 et suivants d'un appel dans le cadre (même cadre pour tous les appels, comme l'origine :
 * les mots non reposés restent ceux de l'appel précédent) */
static void stack_args(u32 frame, int n, const u32 *v) { for (int i = 0; i < n; i++) wr32(frame + 16 + 4 * i, v[i]); }

/* 0x80076274 : prépare les sprites de l'écran de course (police, deux sprites de la liste, sprites 0 à 8 des
 * tampons, quadrilatère) ; positions dans la mémoire vidéo */
static void sbc1_hud_init(void) {
    SP -= 64;
    u32 f = SP;
    CALL4(TEXT_SET_TEX, 320, 336, 768, 460);
    CALL1(TEXT_SET_PARAM, 32);
    stack_args(f, 5, (const u32[]){ 8, 8, 8, 8, 0 });
    wr32(HUD_SPRITE_A, CALL4(SBC1_SPRITE_ADD, 320, 336, 768, 460));
    stack_args(f, 5, (const u32[]){ 8, 12, 8, 12, 1 });
    u32 b = CALL4(SBC1_SPRITE_ADD, 320, 256, 992, 460);
    wr32(HUD_SPRITE_B, b);
    stack_args(f, 1, (const u32[]){ 128 });
    CALL4(SBC1_SPRITE_COLOR, b, 0, 128, 128);
    /* sprite n : (u, v) dans la page, palette (cx, cy), taille, position, transparence */
    stack_args(f, 6, (const u32[]){ 461, 8, 16, 8, 16, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 0, 404, 316, 864);
    stack_args(f, 6, (const u32[]){ 460, 24, 24, 20, 24, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 1, 320, 464, 816);
    stack_args(f, 6, (const u32[]){ 460, 24, 24, 24, 24, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 3, 320, 488, 864);
    stack_args(f, 5, (const u32[]){ 460, 24, 24, 24, 24 });
    CALL4(SBC1_QUAD_SET, HUD_QUAD, 320, 488, 864);
    stack_args(f, 6, (const u32[]){ 460, 8, 12, 8, 12, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 4, 404, 332, 832);
    stack_args(f, 6, (const u32[]){ 460, 8, 16, 8, 16, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 5, 384, 336, 928);
    stack_args(f, 6, (const u32[]){ 460, 8, 16, 8, 16, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 6, 428, 332, 928);
    stack_args(f, 6, (const u32[]){ 464, 16, 16, 16, 16, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 7, 320, 400, 944);
    stack_args(f, 6, (const u32[]){ 464, 8, 8, 8, 8, 0 });
    CALL4(SBC1_SCREEN_SPRITE_SET, 8, 360, 416, 928);
    SP += 64;
}

#define RSIN            0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS            0x8001F778u   /* rcos(a) */
#define DOME_PTS        0x80090068u   /* u32 : 10 cercles de 16 points (8 octets : x, y, z en s16) */
#define DOME_RGB        0x8009006Cu   /* 3 octets : couleur */

/* un point du dôme : angle theta autour de l'axe vertical, hauteur phi */
static void dome_point(u32 off, s32 theta, s32 phi) {
    s32 s = (s32)CALL1(RSIN, (u32)theta);
    s32 c = (s32)CALL1(RCOS, (u32)phi);
    wr16(rd32(DOME_PTS) + off, (u16)((s32)((u32)s * (u32)c) >> 12));
    wr16(rd32(DOME_PTS) + off + 2, (u16)CALL1(RSIN, (u32)phi));
    s = (s32)CALL1(RCOS, (u32)theta);
    c = (s32)CALL1(RCOS, (u32)phi);
    wr16(rd32(DOME_PTS) + off + 4, (u16)((s32)((u32)s * (u32)c) >> 12));
}

/* 0x80078790 : calcule les points d'un dôme (ciel ?) de couleur (r, g, b) : 16 points par cercle à partir de
 * l'angle theta0 ; 3 cercles espacés de (h + 640) / 4, puis 7 cercles tous les 128 à partir de h + 3712 */
static void sbc1_dome_init(u8 r, u8 g, u8 b, s32 theta0, s32 h) {
    SP -= 64;
    wr32(DOME_PTS, CALL1(MALLOC, 1280));
    wr8(DOME_RGB, r); wr8(DOME_RGB + 1, g); wr8(DOME_RGB + 2, b);
    s32 step = h + 640;
    for (s32 k = 0; k < 3; k++) {
        s32 phi = (step * (k + 1)) / 4 + 3072;
        for (s32 i = 0; i < 16; i++) dome_point((u32)(k * 16 + i) * 8, theta0 + 256 * i, phi);
    }
    for (s32 k = 0; k < 7; k++) {
        s32 phi = h + 3712 + 128 * k;
        for (s32 i = 0; i < 16; i++) dome_point(384 + (u32)(k * 16 + i) * 8, theta0 + 256 * i, phi);
    }
    SP += 64;
}

#define DRAW_STRIPS     0x800136C4u   /* exe : bandes texturées (ot, prim, a2, a3, arg5, arg6 = description) */
#define BANNER_FRAME    0x8007A930u   /* cadre de l'annonce (ot, prim, angle, échelle) */
#define BANNER_SHARDS   0x8007AB0Cu   /* éclats de l'annonce (ot, prim, image) */
#define BANNER_DESC     0x8008BD48u   /* description des bandes (10 octets, recopiée sur la pile) */
#define BANNER_WAVE     0x8008E908u   /* s16[11] : ondulation des bandes, images 5 à 15 */

/* bandes de l'annonce : la description est passée par la pile (arguments 5 et 6) */
static u32 banner_strips(u32 f, u32 ot, u32 prim, u32 a2, u32 a3) {
    wr32(f + 16, (u32)-47);
    wr32(f + 20, f + 24);
    return CALL4(DRAW_STRIPS, ot, prim, a2, a3);
}

/* 0x8007A680 : dessine l'annonce du départ, image *cnt de son animation (arrivée des bandes, ondulation, lettres,
 * puis départ vers la gauche) ; cnt avance d'une image sauf en pause ; -1 : fini. Renvoie la primitive suivante */
static u32 sbc1_banner_draw(u32 ot, u32 prim, u32 cnt, u32 pause) {
    SP -= 64;
    u32 f = SP;
    for (int i = 0; i < 8; i++) wr8(f + 24 + i, rd8(BANNER_DESC + i));
    wr16(f + 32, rd16(BANNER_DESC + 8));
    s32 t = rds32(cnt);
    if (t >= 0) {
        if (t < 5) prim = banner_strips(f, ot, prim, 6, (u32)((223 * (5 - t)) / 5 - 63));       /* arrivée */
        else if ((t -= 5) < 11) prim = banner_strips(f, ot, prim, (u32)(s32)rds16(BANNER_WAVE + 2 * t), (u32)-63);
        else if ((t -= 11) < 20) prim = banner_strips(f, ot, prim, 0, (u32)-63);
        else if ((t -= 20) < 10) {
            u32 p = banner_strips(f, ot, prim, 0, (u32)-63);
            prim = CALL4(BANNER_FRAME, ot, p, (u32)((t - 10) * 768), (u32)(t << 10));
        } else if ((t -= 10) < 4) {
            u32 p = CALL3(BANNER_SHARDS, ot, prim, (u32)t);
            prim = CALL4(BANNER_FRAME, ot, p, 0, (u32)(((4 - t) << 10) + 6144));
        } else if ((t -= 4) < 20) {
            u32 p = CALL3(BANNER_SHARDS, ot, prim, (u32)(t + 4));
            prim = CALL4(BANNER_FRAME, ot, p, 0, 6144);
        } else if ((t -= 20) < 10) {                                                              /* départ */
            u32 p = CALL3(BANNER_SHARDS, ot, prim, (u32)(t + 24));
            prim = CALL4(BANNER_FRAME, ot, p, (u32)(-t * 768), (u32)((10 - t) * 3 * 2048 / 10));
        } else wr32(cnt, (u32)-1);
        t = rds32(cnt);
        if (t >= 0 && !pause) wr32(cnt, (u32)(t + 1));
    }
    SP += 64;
    return prim;
}

/* division du MIPS (div, quotient dans LO) ; le diviseur n'est jamais nul ici (testé avant) */
static s32 mips_div(s32 a, s32 b) { return b == -1 ? (s32)(0u - (u32)a) : a / b; }
/* produit du MIPS (mult, 32 bits bas dans LO) */
static s32 mul32(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }
static s32 min32(s32 a, s32 b) { return b < a ? b : a; }
static s32 max32(s32 a, s32 b) { return b < a ? a : b; }

/* 0x80071D38 : croisement, vu de dessus (x en +0, z en +8 : vecteurs s32), du segment p1-p2 (déplacement) et du
 * segment q1-q2 (bord du décor). Renvoie 0 s'ils ne se croisent pas ; sinon pose le point de croisement dans out
 * (y = 0) et renvoie -1 ou -2 selon le côté du bord d'où l'on vient */
static u32 sbc1_segment_cross(u32 p1, u32 p2, u32 q1, u32 q2, u32 out) {
    s32 ax0 = min32(rds32(p1), rds32(p2)), ax1 = max32(rds32(p1), rds32(p2));
    s32 az0 = min32(rds32(p1 + 8), rds32(p2 + 8)), az1 = max32(rds32(p1 + 8), rds32(p2 + 8));
    s32 bx0 = min32(rds32(q1), rds32(q2)), bx1 = max32(rds32(q1), rds32(q2));
    s32 bz0 = min32(rds32(q1 + 8), rds32(q2 + 8)), bz1 = max32(rds32(q1 + 8), rds32(q2 + 8));
    if (bx1 < ax0 || ax1 < bx0 || bz1 < az0 || az1 < bz0) return 0;       /* boîtes disjointes */
    s32 dza = (s32)(rd32(p2 + 8) - rd32(p1 + 8));
    s32 ndxa = (s32)(rd32(p1) - rd32(p2));
    s32 dxb = (s32)(rd32(q2) - rd32(q1)), dzb = (s32)(rd32(q2 + 8) - rd32(q1 + 8));
    s32 num = (s32)((u32)mul32(dza, (s32)(rd32(p1) - rd32(q1))) + (u32)mul32(ndxa, (s32)(rd32(p1 + 8) - rd32(q1 + 8))));
    s32 den = (s32)((u32)mul32(dza, dxb) + (u32)mul32(ndxa, dzb));
    if (den == 0) return 0;                                                 /* parallèles */
    s32 ix = mips_div(mul32(dxb, num), den), iz = mips_div(mul32(dzb, num), den);
    wr32(out + 4, 0);
    wr32(out, rd32(q1) + (u32)ix);
    s32 x = rds32(out), z = (s32)(rd32(q1 + 8) + (u32)iz);
    wr32(out + 8, (u32)z);
    if (x < ax0 || ax1 < x || z < az0 || az1 < z) return 0;
    if (x < bx0 || bx1 < x || z < bz0 || bz1 < z) return 0;
    /* côté : signe de -num (p1 par rapport au bord) et de la position de q2 par rapport au déplacement */
    s32 s1 = (s32)(0u - (u32)num);
    s32 t = mul32(ndxa, (s32)(rd32(q2 + 8) - rd32(p1 + 8)));
    s32 s2 = (s32)((u32)mul32(dza, (s32)(rd32(q2) - rd32(p1))) + (u32)t);
    if (s1 > 0 && s2 <= 0) return (u32)-1;
    if (s1 < 0 || s2 >= 0) return (u32)-2;
    return (u32)-1;
}

#define SQUARE_ROOT12   0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */
#define SQUARE_ROOT0    0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define ROT_MATRIX_X    0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y    0x80020BACu   /* RotMatrixY(angle, m) */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets, exe) : matrice unité */
#define SBC1_GROUND_HEIGHT  0x8006DC8Cu   /* sbc1_groundHeight(pos, seg, sonde, sub) */
#define SBC1_FIND_SEGMENT   0x8006F508u   /* sbc1_findSegment(o) */
#define SBC1_ANIM_SET 0x8006500Cu   /* sbc1_anim_set(m, n, mode, upto), sbc1_b.c */
#define SBC1_CAMERA_PUSH    0x80060478u   /* sbc1_camera_push(cam, pos) */
#define SBC1_RIDER_STEP_A   0x80089044u
#define SBC1_RIDER_STEP_B   0x80061B04u
#define SBC1_RIDER_STEP_C   0x8006C570u
#define SBC1_PARTICLES_EMIT 0x80079C28u

/* sonde du sol sur la pile (cadre de l'appelant, 96 octets en f+24) : remise à l'état « rien trouvé » */
static void probe_reset(u32 f) {
    wr32(f + 28, 0); wr32(f + 32, 2048); wr32(f + 36, 0);
    wr16(f + 44, 0xFFFF); wr16(f + 46, 2);
    wr32(f + 100, 0); wr32(f + 48, 0); wr32(f + 108, 0); wr32(f + 104, 0);
}

/* 0x800732D0 : mise à jour d'un rider à chaque image (r : rider ; seg, mode : passage aux objets du segment ;
 * flying = -1 : en l'air, la hauteur n'est pas reprise du sol). Position en r+44 (x, y, z), position précédente en
 * r+132 ; les trois dernières positions (88 octets chacune, r+40, r+128, r+216) sont décalées à la fin */
static void sbc1_rider_update(u32 r, u32 seg, u32 mode, s32 flying) {
    SP -= 160;
    u32 f = SP;
    u32 cam = rd32(r + 1752);
    wr32(r + 18640, 0); wr32(r + 18644, 0); wr32(r + 18648, 0);
    probe_reset(f);
    CALL1(SBC1_RIDER_STEP_A, r + 472);
    CALL1(SBC1_FIND_SEGMENT, r);
    u32 pos = r + 44, prev = r + 132;
    if (flying == -1) {
        /* vitesse horizontale : racine de la somme des carrés (composantes / 16 / 25 / 64) */
        s32 vx = ((rds32(r + 18656) >> 4) / 25) >> 6, vz = ((rds32(r + 18664) >> 4) / 25) >> 6;
        wr32(r + 18672, CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz));
        CALL1(SBC1_RIDER_STEP_B, r);
        CALL1(SBC1_RIDER_STEP_C, r);
    } else {
        /* au sol : hauteur du sol sous le rider, par les deux sous-découpages ; la seconde est prise si elle est
         * plus basse que la première mais pas sous la hauteur actuelle */
        s32 h = (s32)CALL4(SBC1_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 24, 0);
        probe_reset(f);
        s32 h2 = (s32)CALL4(SBC1_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 24, 1);
        if (rds16(f + 44) >= 0 && h2 < h && !(h2 < rds32(r + 48))) h = h2;
        wr32(pos + 4, (u32)h);
    }
    CALL2(SBC1_CAMERA_PUSH, cam, pos);
    CALL4(SBC1_ANIM_SET, r + 484, seg, mode, 0);
    u32 keep = rd32(r + 3188);
    wr32(r + 1732, seg);
    for (int i = 0; i < 32; i += 4) wr32(r + 396 + i, rd32(GS_IDMATRIX + i));
    for (int i = 0; i < 32; i += 4) wr32(r + 3164 + i, rd32(GS_IDMATRIX + i));
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), r + 396);      /* orientation du rider */
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3240), r + 3164);
    wr32(r + 3188, keep);
    wr32(r + 392, 0);
    wr32(r + 3160, 0);
    s16 st = rds16(r + 62);
    wr32(f + 16, (st <= 0 || st >= 3) ? 1 : 0);
    CALL4(SBC1_PARTICLES_EMIT, rd32(r + 18700), rd32(pos) - rd32(prev), rd32(pos + 4) - rd32(prev + 4),
          rd32(pos + 8) - rd32(prev + 8));
    for (int k = 0; k < 2; k++) {                                 /* historique : r+128 -> r+216, r+40 -> r+128 */
        u32 src = r + 128 - 88 * k, dst = src + 88;
        for (int i = 0; i < 88; i += 4) wr32(dst + i, rd32(src + i));
    }
    SP += 160;
}

/* 0x80079C28 : fait avancer la traînée de particules du groupe e (neige soulevée) d'un déplacement (dx, dy, dz) du
 * rider : à chaque image, la particule la plus ancienne est reposée sous le rider, les autres reculent du
 * déplacement (plus leur propre vitesse x 8). mode 0 : particule immobile ; 1, 2 : elle part à la vitesse du
 * changement de direction, de taille (+16) selon la vitesse (lissée, 768 au plus) */
static void sbc1_particles_emit(u32 e, s32 dx, s32 dy, s32 dz, s32 mode) {
    SP -= 88;
    s32 ax, az;                                     /* changement de déplacement depuis l'image précédente */
    if (rds16(e + 18) == 0 && mode != 0) { ax = dx; az = dz; }
    else { ax = dx - rds16(e + 14); az = dz - rds16(e + 16); }
    s32 old = rds32(e + 8);
    wr32(e + 8, (u32)((old + 1) % rds32(e + 4)));
    u32 sq = (u32)mul32(dx, dx) + (u32)mul32(dy, dy);
    for (s32 i = 0; i < rds32(e + 4); i++) {
        s32 cur = rds32(e + 8);
        if ((cur + i) % rds32(e + 4) != 0) {
            u32 p = rd32(e) + 20 * (u32)i;
            wr16(p, (u16)(rd16(p) - ((u32)dx + (rd32(p + 8) << 3))));
            wr16(p + 2, (u16)(rd16(p + 2) - (u32)dy));
            wr16(p + 4, (u16)(rd16(p + 4) - ((u32)dz + (rd32(p + 12) << 3))));
            continue;
        }
        /* nouvelle particule */
        u32 q = rd32(e) + 20 * (u32)cur;
        wr16(q, (u16)ax); wr16(q + 2, 0); wr16(q + 4, (u16)az);
        s32 size = 0;
        if (mode == 0) {
            wr32(q + 8, 0); wr32(q + 12, 0);
            size = rds32(rd32(e) + 20 * (u32)old + 16) >> 1;
        } else if (mode == 1 || mode == 2) {
            wr32(q + 8, (u32)ax); wr32(q + 12, (u32)az);
            s32 s = (s32)CALL1(SQUARE_ROOT0, sq + (u32)mul32(dz, dz));
            s32 t = (s32)CALL1(SQUARE_ROOT0, (u32)mul32(ax, ax) + (u32)mul32(az, az));
            size = (mode == 2 ? s << 1 : s) + (t << 3);
        }
        s32 last = rds16(e + 12);
        if (size < last) size = (size + last * 3) / 4;      /* décroît lentement */
        if (size > 768) size = 768;
        wr16(e + 12, (u16)size);
        wr32(q + 16, (u32)(s32)(s16)size);
    }
    wr16(e + 14, (u16)dx); wr16(e + 16, (u16)dz); wr16(e + 18, (u16)mode);
    SP += 88;
}

#define PUSH_MATRIX     0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX      0x8001FF4Cu   /* PopMatrix() */
#define GS_GET_LS       0x80030268u   /* GsGetLs(coord, ls) */
#define SET_ROT_MATRIX  0x800201ACu   /* SetRotMatrix(m) */
#define SET_TRANS_MATRIX 0x800201DCu  /* SetTransMatrix(m) */
#define READ_GEOM_SCREEN 0x8002021Cu  /* ReadGeomScreen() : distance de l'écran H */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define PART_ROT_MATRIX 0x80059220u   /* MATRIX (exe) : rotation posée pour la traînée */

/* 0x8007A058 : dessine la traînée de particules du groupe e (repère coord) : un quadrilatère texturé transparent
 * (POLY_FT4, 40 octets) par particule visible, plus large près du rider et réduit avec la distance ; table d'ordre
 * ot (GsOT : +4 début) */
static void sbc1_particles_draw(u32 ot, u32 e, u32 coord) {
    SP -= 120;
    u32 f = SP, ls = f + 16, v = f + 56, sxy = f + 48, z = f + 64;
    CALL0(PUSH_MATRIX);
    CALL2(GS_GET_LS, coord, ls);
    CALL1(SET_ROT_MATRIX, PART_ROT_MATRIX);
    CALL1(SET_TRANS_MATRIX, ls);
    s32 third = (2 * rds32(e + 4)) / 3;           /* les deux premiers tiers grossissent, le dernier se réduit */
    u32 prim = rd32(GS_PACKET_P);
    for (s32 i = 0; i < rds32(e + 4) - 1; i++) {
        s32 n = rds32(e + 4), t = rds32(e + 8);
        u32 parts = rd32(e);
        u32 p1 = parts + 20 * (u32)((t + i + 1) % n);
        u32 p2off = 20 * (u32)((t + i + 2) % n);
        if (rds32(p1 + 16) <= 0) continue;
        s32 s;
        if (t & 1) {                               /* images impaires : point au milieu de deux particules */
            u32 p2 = parts + p2off;
            for (int k = 0; k < 6; k += 2) wr16(v + k, (u16)((rds16(p1 + k) + rds16(p2 + k)) / 2));
            s = 2 * i + 1;
        } else {
            for (int k = 0; k < 8; k++) wr8(v + k, rd8(p1 + k));
            s = 2 * i;
        }
        gte_load(0, v); gte_load(1, v + 4);
        gte_command(0x4A180001);                   /* RTPS : projection du point */
        wr8(prim + 3, 9); wr8(prim + 7, 0x2E);     /* POLY_FT4 transparent */
        wr8(prim + 13, 188); wr8(prim + 21, 188); wr8(prim + 29, 251); wr8(prim + 37, 251);
        wr8(prim + 12, 0); wr8(prim + 20, 63); wr8(prim + 28, 0); wr8(prim + 36, 63);
        wr32(sxy, gte_read_data(14));              /* SXY2 */
        wr32(z, (u32)((s32)gte_read_data(19) >> 2));   /* SZ3 / 4 */
        if (rds32(z) < 101) continue;              /* trop près */
        s32 sw;                                    /* largeur avant mise à l'échelle */
        if (i < third) {
            s32 h = (s32)CALL0(READ_GEOM_SCREEN);
            sw = mul32(mips_div((s + 2) * 80, rds32(e + 4) - third), h);
        } else {
            s32 h = (s32)CALL0(READ_GEOM_SCREEN);
            sw = mul32(mips_div((2 * rds32(e + 4) - s) * 50, third) + 120, h);
        }
        s32 sh = mips_div(sw, rds32(z)) / 4;
        s32 h = (s32)CALL0(READ_GEOM_SCREEN);
        s32 w = mips_div(mul32((2 * rds32(e + 4) - s) * 35 + 120, h), rds32(z)) / 4;
        s32 size = rds32(rd32(e) + 20 * (u32)i + 16);
        s32 wfull = mul32(w, size) >> 8, whalf = wfull / 2, ht = mul32(sh, size) >> 8;
        u16 sx = rd16(sxy), sy = rd16(sxy + 2);
        wr16(prim + 8, (u16)(sx - whalf));          wr16(prim + 10, (u16)(sy - ht));
        wr16(prim + 16, (u16)(sx - whalf + wfull)); wr16(prim + 18, (u16)(sy - ht));
        wr16(prim + 24, (u16)(sx - whalf));         wr16(prim + 26, sy);
        wr16(prim + 32, (u16)(sx - whalf + wfull)); wr16(prim + 34, sy);
        wr8(prim + 6, 64); wr8(prim + 5, 64); wr8(prim + 4, 64);
        wr16(prim + 14, 0x7435);                    /* palette */
        wr16(prim + 22, 54);                        /* page de texture */
        u32 ent = rd32(ot + 4) + (u32)((rds32(z) >> 4) << 2);
        wr32(prim, (rd32(prim) & 0xFF000000u) | (rd32(ent) & 0x00FFFFFFu));
        wr32(ent, (rd32(ent) & 0xFF000000u) | (prim & 0x00FFFFFFu));
        prim += 40;
    }
    wr32(GS_PACKET_P, prim);
    CALL0(POP_MATRIX);
    SP += 120;
}

#define SBC1_SCREEN_SPRITE2_SET 0x80075A94u

/* 0x80075660 : prépare les 18 sprites de l'écran de course (tampons BUF_360 / BUF_216) : image (u, v), palette
 * (cx, cy), taille, position à l'écran (par rapport au centre) ; le sprite 0 est teinté */
static void sbc1_hud2_init(void) {
    static const s16 s[18][9] = {
        /* u,   v,   cx,  cy,  w,   h,   x,    y */
        { 362, 400, 784, 460,  24, 16,  112,   96 }, { 372, 400, 880, 460,  16, 16, -112,   80 },
        { 428, 400, 976, 460,  16, 16, -132,  104 }, { 420, 256, 944, 460,  48, 12,   84, -112 },
        { 426, 292, 960, 460,  24,  8,   60,  -99 }, { 426, 300, 960, 460,  24,  8, -152,  -87 },
        { 426, 308, 960, 460,  24,  8, -152,  -78 }, { 412, 308, 960, 460,  24,  8, -152,  -69 },
        { 420, 292, 960, 460,  24,  8,   60,  -81 }, { 404, 304, 848, 460,  32, 12, -152, -100 },
        { 400, 388, 912, 460,  64, 12, -144,  -60 }, { 320, 176, 848, 467,  64, 12, -144, -100 },
        { 320, 228, 912, 467,  64, 12, -144, -100 }, { 352, 400, 832, 464,  40, 12,    0,    0 },
        { 320,   0, 768, 466,  40, 12, -152,  -87 }, { 330,   0, 784, 466,  64, 12, -152,  -74 },
        { 330, 112, 944, 466,  88, 24,   64, -120 }, { 336, 228, 928, 467, 108, 20,  -54,   24 } };
    SP -= 80;
    for (u32 n = 0; n < 18; n++) {
        const s16 *a = s[n];
        stack_args(SP, 6, (const u32[]){ (u32)a[3], (u32)a[4], (u32)a[5], (u32)(s32)a[6], (u32)(s32)a[7], 0 });
        CALL4(SBC1_SCREEN_SPRITE2_SET, n, (u32)a[0], (u32)a[1], (u32)a[2]);
        if (n == 0) {
            wr8(rd32(BUF_360) + 4, 44); wr8(rd32(BUF_360) + 5, 100); wr8(rd32(BUF_360) + 6, 60);
        }
    }
    SP += 80;
}

#define SOUND_VOLUME    0x800582FCu   /* u8 (exe) : volume des effets sonores (réglage) */
#define SOUND_MUTE      0x80047C08u   /* u16 (exe) : non nul : sons coupés */
#define SLIDE_VOL_K     0x8008BEA8u   /* s32 par sorte de son : coefficient de l'horloge du bruit (vitesse / 224) */
#define SLIDE_CLK_BASE  0x8008BEBCu   /* s32 par sorte : horloge du bruit de base */
#define SLIDE_NOISE_VOL 0x8008BED0u   /* s32 par sorte : coefficient du volume du bruit */
#define SLIDE_VOICE_VOL 0x8008BEE4u   /* s32 par sorte : coefficient du volume de la voix 21 */

/* 0x8007DBA8 : son de la glisse à chaque image (vitesse speed, angle de la planche angle, au sol ou non, sorte de
 * neige type ; boost : son plus fort) : volume de la voix 21 (son de la neige) et du bruit de la voix 22, horloge du
 * bruit, lissés d'une image à l'autre ; change le son de la voix 21 quand la sorte change. Renvoie le niveau calculé
 * (0 en l'air) */
static u32 sbc1_slide_sound(s32 speed, u32 angle, u32 on_ground, s32 type, u32 boost) {
    SP -= 216;
    u32 at = SP + 16;                               /* SpuVoiceAttr */
    if (speed > 224) speed = 224;
    s32 a = (s16)angle;
    s32 aa = a < 0 ? -a : a, ang = aa;              /* |angle| */
    s32 vol = rd8(SOUND_VOLUME);
    s32 level = 0;
    if (on_ground) {
        s32 s = (s16)aa;
        s32 k = ((s32)CALL1(RSIN, (u32)s) >> 5) + 32;
        s32 l;
        if (type == 1) {
            if (s >= 1024) ang = 2048 - aa;
            s32 v = (s16)ang, m;
            if (v < 768) m = v * 3 / 4;
            else if (v < 819) m = (v - 819) * 5 / 3 + 614;
            else m = v * 2 - 1024;
            l = (mul32(m, speed) >> 5) + speed * 2;
        } else l = speed * 6 + (mul32(k, speed) >> 4);
        if (boost) l = l * 7 / 4;
        level = l;
        wr32(WIND_STEP, (u32)((rds32(WIND_STEP) + level) / 2));
    } else {
        s32 v = rds32(WIND_STEP) - rds32(WIND_STEP) / 4;
        wr32(WIND_STEP, (u32)v);
        if (v < 0) wr32(WIND_STEP, 0);
    }
    /* voix 21 : son de la neige */
    wr16(at + 20, (u16)rd32(WIND_PITCHES + 4 * type));
    wr32(at, 1u << 21);
    s32 v21 = rd16(SOUND_MUTE) ? 0 : mul32(vol, mul32(rds32(WIND_STEP), rds32(SLIDE_VOICE_VOL + 4 * type))) >> 12;
    if (v21 >= 16384) v21 = 16383;
    wr16(at + 8, (u16)v21); wr16(at + 10, (u16)v21);
    if (type == rds32(WIND_SND_TYPE)) {
        wr32(at + 4, 19);                           /* volumes et hauteur */
        CALL1(SPU_VOICE_ATTR, at);
    } else {
        CALL2(SPU_SET_KEY, 0, 1u << 21);
        if (type != 2) {
            wr32(at + 4, 147);                      /* volumes, hauteur et son */
            wr32(at + 28, rd32(SND_BANK_BASE) + rd32(rd32(SND_BANK_OFFS) + 4 * rd32(WIND_SOUNDS + 4 * type)));
            CALL1(SPU_KEY_ON_ATTR, at);
        }
        wr32(WIND_SND_TYPE, (u32)type);
    }
    /* voix 22 : bruit */
    s32 nv;
    if (on_ground) {
        s32 k = ((s32)CALL1(RSIN, (u32)(s32)(s16)ang) >> 5) + 16;
        s32 l = speed * 4 + (mul32(k, speed) >> 4);
        if (boost) l = l * 7 / 4;
        nv = (rds32(WIND_VOL) * 3 + l) / 4;
    } else nv = rds32(WIND_VOL) - rds32(WIND_VOL) / 4;
    wr32(WIND_VOL, (u32)nv);
    s32 clk = rds32(SLIDE_CLK_BASE + 4 * type) + mul32(speed, rds32(SLIDE_VOL_K + 4 * type)) / 224;
    wr32(at + 4, 3);                                /* volumes */
    wr32(at, 1u << 22);
    wr32(WIND_CLOCK, (u32)((rds32(WIND_CLOCK) + clk) / 2));
    s32 v22 = rd16(SOUND_MUTE) ? 0 : mul32(vol, mul32(rds32(WIND_VOL), rds32(SLIDE_NOISE_VOL + 4 * type))) >> 13;
    if (v22 >= 16384) v22 = 16383;
    wr16(at + 8, (u16)v22); wr16(at + 10, (u16)v22);
    CALL1(SPU_VOICE_ATTR, at);
    CALL1(SPU_NOISE_CLOCK, rd32(WIND_CLOCK));
    SP += 216;
    return (u32)level;
}

#define FX_QUADS        0x8009010Cu   /* 4 x 72 octets : deux quadrilatères (4 points x, y, z de 8 octets chacun), puis
                                       * +64 s16 128, +66 s16 (4, 4, 2, 2) */
#define FX_QUAD_PTS_A   0x8008BF08u   /* 2 x 4 points (6 octets : x, y, z) du premier quadrilatère (pair, impair) */
#define FX_QUAD_PTS_B   0x8008BF38u   /* même chose pour le second */

/* 0x8007F4C8 : prépare les 4 objets FX_QUADS à partir des points de FX_QUAD_PTS_A/B (objets pairs : premier jeu,
 * impairs : second) ; mirror (16 bits) non nul : retournés en x (et les points échangés deux à deux) */
static void sbc1_fx_quads_init(u32 mirror) {
    wr16(FX_QUADS + 66, 4); wr16(FX_QUADS + 72 + 66, 4);
    wr16(FX_QUADS + 144 + 66, 2); wr16(FX_QUADS + 216 + 66, 2);
    for (u32 k = 0; k < 4; k++) {
        u32 o = FX_QUADS + 72 * k;
        wr16(o + 64, 128);
        for (u32 j = 0; j < 4; j++) {
            u32 src = 24 * (k & 1) + 6 * j;
            for (u32 c = 0; c < 6; c += 2) {
                wr16(o + 8 * j + c, rd16(FX_QUAD_PTS_A + src + c));
                wr16(o + 32 + 8 * j + c, rd16(FX_QUAD_PTS_B + src + c));
            }
        }
    }
    if ((u16)mirror == 0) return;
    for (u32 k = 0; k < 4; k++) {
        u32 o = FX_QUADS + 72 * k;
        for (u32 a = o; a < o + 64; a += 16) {     /* échange les points a et a+8, x changé de signe */
            u16 x = (u16)-rd16(a), y = rd16(a + 2), z = rd16(a + 4);
            wr16(a, (u16)-rd16(a + 8)); wr16(a + 2, rd16(a + 10)); wr16(a + 4, rd16(a + 12));
            wr16(a + 8, x); wr16(a + 10, y); wr16(a + 12, z);
        }
    }
}

#define RATAN2          0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define SBC1_DIST2D     0x80087F24u   /* sbc1_dist2d(dx, dz) : longueur arrondie du vecteur */
#define SBC1_SEGMENT_CROSS 0x80071D38u
#define SBC1_COL_TRIGGER   0x80071478u /* passage sur une face « point » (rider, pos, ancienne pos, point) */
#define SBC1_COL_WALL      0x8007232Cu /* choc contre un bord (rider, déplacement, bord, type) */
#define SBC1_COL_WALL2     0x80072CA0u /* choc contre un bord des types 6 et 76 */

/* 0x80070868 : collisions du déplacement du rider r de old à pos (vecteurs s32 x, y, z) avec les faces de son
 * segment de piste (liste de numéros de faces en +24 de la description du segment, nombre en +20) : faces
 * « point » (deux sommets égaux) : déclencheurs, une seule fois par image ; bords (types 1 à 19, 76) : choc,
 * passages (18 : entrée, 19 : sortie). Renvoie le type du bord heurté (0 : aucun). */
static u32 sbc1_collide(u32 r, u32 pos, u32 old, u32 arg) {
    SP -= 176;
    u32 f = SP, ptA = f + 24, ptB = f + 40, hit = f + 56, mv = f + 72, edge = f + 80;
    u16 hit_flag = 0;                                   /* bord de type 17 traversé dans le mauvais sens */
    u32 inside = rd32(r + 18608);
    u32 seg = rd32(r);
    u32 list = rd32(seg + 24);
    u16 cnt = rd16(seg + 20);
    s32 dx = (s32)(rd32(old) - rd32(pos)), dz = (s32)(rd32(old + 8) - rd32(pos + 8));
    wr16(mv, (u16)dx); wr16(mv + 2, 0);
    s16 dir = rds8(r + 18710);
    wr16(mv + 4, (u16)dz);
    u32 trig = r + 1844;                                /* dernier déclencheur : +46 délai, +48 face */
    if (rds16(r + 3148) == 0) CALL2(RATAN2, (u32)-(s32)(s16)dx, (u32)-(s32)(s16)dz);
    else CALL2(RATAN2, (u32)(s32)(s16)dx, (u32)(s32)(s16)dz);
    u32 len = CALL2(SBC1_DIST2D, (u32)(s32)rds16(mv), (u32)(s32)rds16(mv + 4));
    u32 x = len * 90000u;                               /* distance x 90000 / 170500 (division du compilateur) */
    s32 d = (s32)(((s64)(s32)x * 0x62666C8D) >> 48) - ((s32)x >> 31);
    if (d < rds32(COL_BEST) && dir <= 0) wr32(COL_BEST, (u32)d);
    u32 type_hit = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 va, vb;                                     /* sommets du bord, dans le sens de la course */
        if (rd32(SBC1_FX_PARAM) == (u32)-1) { va = rd16(face + 2); vb = rd16(face); }
        else { va = rd16(face); vb = rd16(face + 2); }
        u32 pa = rd32(COL_VERTS) + va * 8, pb = rd32(COL_VERTS) + vb * 8;
        u32 type = rd16(face + 4);
        if (type_hit == 0 && rd16(face) == rd16(face + 2)) {
            /* face « point » : déclencheur */
            u32 v = rd16(face);
            if (rds16(trig + 46) != 0 && rd32(trig + 48) == rd16(fi)) continue;   /* même déclencheur, encore actif */
            s32 k = 0;
            while (k < rds32(COL_SEEN_N) && v != rd32(COL_SEEN + 4 * k)) k++;
            if (k < rds32(COL_SEEN_N)) continue;        /* déjà traité cette image */
            wr32(ptA + 4, arg);
            wr32(ptA, rd32(pa));
            wr32(ptA + 8, rd32(pa + 4));
            wr32(f + 16, type);
            u32 res = CALL4(SBC1_COL_TRIGGER, r, pos, old, ptA);
            s32 n = rds32(COL_SEEN_N);
            wr32(COL_SEEN_N, (u32)(n + 1));
            wr32(COL_SEEN + 4 * (u32)n, rd16(face));
            if (res) {
                wr16(trig + 46, 250);
                wr32(trig + 48, rd16(fi));
                type_hit = type;
            }
            continue;
        }
        /* bord : croise-t-il le déplacement ? (table de sauts sur type - 1) */
        if (type - 1 >= 76) continue;
        if (type == 18 || type == 19) { }
        else if ((type >= 1 && type <= 7) || (type >= 9 && type <= 12) || type == 17 || type == 76) {
            if (type_hit != 0) continue;
        } else continue;
        wr32(ptA, rd32(pa)); wr32(ptA + 4, 0); wr32(ptA + 8, rd32(pa + 4));
        wr32(ptB, rd32(pb)); wr32(ptB + 4, 0); wr32(ptB + 8, rd32(pb + 4));
        wr32(f + 16, hit);
        s32 side = (s32)CALL4(SBC1_SEGMENT_CROSS, ptA, ptB, pos, old);
        if (!(side == -1 || (side == -2 && type == 17))) continue;
        s32 limit = 0;
        switch (type) {
        case 18: inside = (u32)-1; continue;            /* entrée */
        case 19: inside = 0; continue;                  /* sortie */
        case 9:  limit = 256;  break;                   /* bords franchissables par le haut */
        case 10: case 11: limit = 512; break;
        case 12: limit = 1024; break;
        case 17: if (side == -1) { hit_flag = 0xFFFF; continue; } break;
        default: break;
        }
        if (type >= 9 && type <= 12) {
            if ((s32)(rd32(r + 204) - rd32(pos + 4)) > limit) continue;   /* passe au-dessus */
        }
        type_hit = type;
        s32 ex = (s32)(rd32(ptB) - rd32(ptA)), ez = (s32)(rd32(ptB + 8) - rd32(ptA + 8));
        wr32(ptA + 4, 0);
        wr16(edge + 2, 0);
        wr32(ptA, (u32)ex); wr32(ptA + 8, (u32)ez);
        wr16(edge, (u16)ex); wr16(edge + 4, (u16)ez);
        CALL4((type == 6 || type == 76) ? SBC1_COL_WALL2 : SBC1_COL_WALL, r, mv, edge, type);
    }
    if (type_hit == 0) {
        wr16(r + 18616, hit_flag);
        wr32(r + 18608, inside);
        u32 t = rd32(COL_TIMER);
        if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    }
    SP += 176;
    return type_hit;
}

static void sbc1_col_mesh_set_(void)    { sbc1_col_mesh_set(A0, A1); }
static void sbc1_col_seen_clear_(void)  { sbc1_col_seen_clear(); }
static void sbc1_col_reset_(void)       { sbc1_col_reset(); }
static void sbc1_menu_cursor_clear_(void) { sbc1_menu_cursor_clear(); }
static void sbc1_player_select_(void)   { sbc1_player_select(A0); }
static void sbc1_slot_clear_(void)      { sbc1_slot_clear(A0); }
static void sbc1_pads_clear_(void)      { sbc1_pads_clear(); }
static void sbc1_pads_read_(void)       { V0 = sbc1_pads_read(); }
static void sbc1_pads_hook_(void)       { V0 = sbc1_pads_hook(); }
static void sbc1_alloc_bufs_a_(void)    { SP -= 24; V0 = sbc1_alloc_bufs_a(); SP += 24; }   /* cadre de l'origine */
static void sbc1_alloc_bufs_b_(void)    { SP -= 24; V0 = sbc1_alloc_bufs_b(); SP += 24; }
static void sbc1_particles_reset_(void) { sbc1_particles_reset(A0); }
static void sbc1_clut_save_(void)       { sbc1_clut_save(); }
static void sbc1_texture_scroll_(void)    { sbc1_texture_scroll(); }
static void sbc1_clut_restore_(void)      { V0 = sbc1_clut_restore((s16)A0); }
static void sbc1_rpoints_init_(void)      { sbc1_rpoints_init((s32)A0); }
static void sbc1_particles_new_(void)     { V0 = sbc1_particles_new((s32)A0, A1); }
static void sbc1_gauge_level_(void)       { SP -= 24; V0 = sbc1_gauge_level((s32)A0, (s32)A1); SP += 24; }
static void sbc1_wind_start_(void)        { sbc1_wind_start((s32)A1); }
static void sbc1_screen_sprite_set_(void) {
    sbc1_screen_sprite_set(A0, A1, A2, A3, game_arg(4), (u16)game_arg(5), (u16)game_arg(6), (u16)game_arg(7),
                           (u16)game_arg(8), game_arg(9));
}
static void sbc1_quad_set_(void) {
    sbc1_quad_set(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), (u16)game_arg(7), (u16)game_arg(8));
}
static void sbc1_sprite_add_(void) {
    V0 = sbc1_sprite_add((s16)A0, (s16)A1, (s16)A2, (s16)A3, (u16)game_arg(4), (u16)game_arg(5), (u16)game_arg(6),
                         (u16)game_arg(7), game_arg(8));
}
static void sbc1_screen_sprite2_set_(void) {
    sbc1_screen_sprite2_set(A0, A1, A2, A3, game_arg(4), (u16)game_arg(5), (u16)game_arg(6), (u16)game_arg(7),
                            (u16)game_arg(8), game_arg(9));
}
static void sbc1_record_init_(void) { sbc1_record_init(A0, A1, A2); }
static void sbc1_hud_init_(void) { sbc1_hud_init(); }
static void sbc1_dome_init_(void) { sbc1_dome_init((u8)A0, (u8)A1, (u8)A2, (s32)A3, (s32)game_arg(4)); }
static void sbc1_banner_draw_(void) { V0 = sbc1_banner_draw(A0, A1, A2, A3); }
static void sbc1_segment_cross_(void) { V0 = sbc1_segment_cross(A0, A1, A2, A3, game_arg(4)); }
static void sbc1_rider_update_(void) { sbc1_rider_update(A0, A1, A2, (s32)A3); }
static void sbc1_particles_emit_(void) { sbc1_particles_emit(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }
static void sbc1_particles_draw_(void) { sbc1_particles_draw(A0, A1, A2); }
static void sbc1_hud2_init_(void) { sbc1_hud2_init(); }
static void sbc1_slide_sound_(void) { V0 = sbc1_slide_sound((s32)A0, A1, A2, (s32)A3, game_arg(4)); }
static void sbc1_fx_quads_init_(void) { sbc1_fx_quads_init(A0); }
static void sbc1_collide_(void) { V0 = sbc1_collide(A0, A1, A2, A3); }

const GameFn game_sbc1_c[] = {
    { 0x800706D0, 19, 0x577DD8C2, sbc1_col_mesh_set_,    "sbc1_col_mesh_set",    0,      19 },
    { 0x80071BA4, 12, 0x5F64C1B1, sbc1_col_seen_clear_,  "sbc1_col_seen_clear",  0,      264 },
    { 0x8007071C, 83, 0x713BC154, sbc1_col_reset_,       "sbc1_col_reset",       0,      330 },
    { 0x80073D60,  4, 0xFAD843E7, sbc1_menu_cursor_clear_, "sbc1_menu_cursor_clear", 0,      4 },
    { 0x80074848, 19, 0xE8049911, sbc1_player_select_,   "sbc1_player_select",   0,      19 },
    { 0x80074AA8, 25, 0xB74E5DF8, sbc1_slot_clear_,      "sbc1_slot_clear",      0,      25 },
    { 0x80075584,  8, 0xEBD91564, sbc1_pads_clear_,      "sbc1_pads_clear",      0,      8 },
    { 0x800755A4, 45, 0x8356A34E, sbc1_pads_read_,       "sbc1_pads_read",       OUT_V0, 106 },
    { 0x80075658,  2, 0xE38BCEA5, sbc1_pads_hook_,       "sbc1_pads_hook",       OUT_V0, 2 },
    { 0x80075BC8, 18, 0x239866E5, sbc1_alloc_bufs_a_,    "sbc1_alloc_bufs_a",    OUT_V0, 344 },
    { 0x80076908, 24, 0xD03DB93A, sbc1_alloc_bufs_b_,    "sbc1_alloc_bufs_b",    OUT_V0, 588 },
    { 0x8007A5D8, 34, 0xB1BEA31E, sbc1_particles_reset_, "sbc1_particles_reset", 0,      174 },
    { 0x800802D8, 28, 0x4DA992CC, sbc1_clut_save_,       "sbc1_clut_save",       OUT_V0, 895 },
    { 0x80080218, 48, 0x5E82D1B6, sbc1_texture_scroll_,    "sbc1_texture_scroll",    0,      552 },
    { 0x80080348, 47, 0x187809F6, sbc1_clut_restore_,      "sbc1_clut_restore",      OUT_V0, 792 },
    { 0x800795C8, 51, 0x003A0405, sbc1_rpoints_init_,      "sbc1_rpoints_init",      0,      30536 },
    { 0x80079B14, 69, 0xA1EC3BDA, sbc1_particles_new_,     "sbc1_particles_new",     OUT_V0, 310 },
    { 0x8007D5C8, 74, 0x62181B40, sbc1_gauge_level_,       "sbc1_gauge_level",       OUT_V0, 16 },
    { 0x8007DA58, 75, 0xCF1D8685, sbc1_wind_start_,        "sbc1_wind_start",        0,      1324 },
    { 0x800764FC, 80, 0x00FA46F0, sbc1_screen_sprite_set_, "sbc1_screen_sprite_set", 0,      182 },
    { 0x8007663C, 79, 0x7A4E662C, sbc1_quad_set_,          "sbc1_quad_set",          0,      139 },
    { 0x80076778, 100, 0xB0D17DA1, sbc1_sprite_add_,       "sbc1_sprite_add",        OUT_V0, 201 },
    { 0x80075A94, 77, 0xBB40BE5A, sbc1_screen_sprite2_set_, "sbc1_screen_sprite2_set", 0,      179 },
    { 0x800748F0, 110, 0x42314FBE, sbc1_record_init_,       "sbc1_record_init",        0,      61762 },
    { 0x80076274, 162, 0xDFDB30FC, sbc1_hud_init_, "sbc1_hud_init", 0, 2226 },
    { 0x80078790, 139, 0x0C81C58B, sbc1_dome_init_, "sbc1_dome_init", 0, 22530 },
    { 0x8007A680, 172, 0xA99A7BB6, sbc1_banner_draw_, "sbc1_banner_draw", OUT_V0, 35 },
    { 0x80071D38, 189, 0x5292D63E, sbc1_segment_cross_, "sbc1_segment_cross", OUT_V0, 68 },
    { 0x800732D0, 214, 0x71617785, sbc1_rider_update_, "sbc1_rider_update", 0, 7882 },
    { 0x80079C28, 268, 0x83754390, sbc1_particles_emit_, "sbc1_particles_emit", 0, 476 },
    { 0x8007A058, 352, 0x93BB7B16, sbc1_particles_draw_, "sbc1_particles_draw", 0, 601 },
    { 0x80075660, 269, 0xAF9D8DD2, sbc1_hud2_init_, "sbc1_hud2_init", 0, 3491 },
    { 0x8007DBA8, 335, 0x51515B94, sbc1_slide_sound_, "sbc1_slide_sound", OUT_V0, 1107 },
    { 0x8007F4C8, 364, 0xBF25519B, sbc1_fx_quads_init_, "sbc1_fx_quads_init", 0, 870 },
    { 0x80070868, 336, 0x2A06D366, sbc1_collide_, "sbc1_collide", OUT_V0, 323 },
    { 0 } };
