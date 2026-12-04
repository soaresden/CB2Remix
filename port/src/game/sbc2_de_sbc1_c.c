/* Généré par tools/copies.py depuis sbc1_c.c (overlay SBC1 -> SBC2) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Course (overlay SBC2.BIN) : collisions avec le décor, manettes, effets (particules), images de l'écran de course.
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
#define SBC2_COLLISION_CLEAR 0x80072F8Cu

/* --- variables de l'overlay sbc1 --- */
/* maillage de collision de la piste (fichier chargé) */
#define COL_MESH_HEAD   0x8009B988u   /* u32 : début des données qui suivent l'en-tête (fichier + 8) */
#define COL_VERTS       0x8009AA50u   /* u32 : sommets (8 octets chacun) */
#define COL_FACES       0x8009AA54u   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_NB_A        0x8009AA58u   /* u16 : premier compte de l'en-tête (+4) */
#define COL_NB_B        0x8009AA5Cu   /* u16 : second compte de l'en-tête (+6) */
#define COL_TIMER       0x8009AA60u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST        0x8009AA64u   /* s32 : plus grande distance trouvée */
#define COL_LAST        0x8009AA68u   /* s32 : dernière face touchée (-1 : aucune) */
#define COL_FLAGS       0x8009AA6Cu
#define COL_START_PAIR  0x8009AA70u   /* u32 : paire de points de départ de la course (table 0x8008F678) */
#define COL_SEEN_N      0x8009AA74u   /* s32 : nombre de faces déjà traitées cette image */
#define COL_SEEN        0x8009AA78u   /* s32[64] : faces déjà traitées (-1 : libre) */
#define START_PAIRS     0x8008F678u   /* 12 octets par course : deux points {s16 x, s16 ?, s16 drapeau} */
#define COL_FLAG2       0x8009BBA8u
#define COL_MODE_A      0x8009BBB8u   /* dépend de la course (1, 3 ou 76) */
#define COL_MODE_B      0x8009BBC8u   /* dépend de la course (1, 3, 4 ou 76) */
#define SBC2_COURSE     0x8009BBFCu   /* u32 : description de la course (+20 s16 : numéro de piste) */
/* joueurs */
#define PLAYERS         0x8008F6F8u   /* joueurs, 696 octets chacun */
#define PLAYER_SIZE     696u
#define PLAYER_CUR      0x8009AB80u   /* u32 : joueur en cours */
#define PLAYER_AUX      0x80091228u   /* 12 octets par joueur */
#define PLAYER_AUX_CUR  0x8009B980u   /* u32 : entrée de PLAYER_AUX du joueur en cours */
#define MENU_CURSOR     0x8009AB78u   /* s32 : ligne choisie du menu de la course (sbc2_menu, sbc2_f.c) */
/* manettes */
#define PAD_BUTTONS     0x8009AB88u   /* u32 : boutons des deux manettes (manette 1 en bas, manette 2 en haut) */
#define PAD_BUF1        0x8009AB8Cu   /* tampon de la manette 1 (36 octets), puis celui de la manette 2 */
#define PAD_ERR1        0x8009BD4Cu   /* s32 : -1 si la manette 1 ne répond pas correctement */
#define PAD_ERR2        0x8009BD50u
/* images de l'écran de course (tampons en RAM pour la mémoire vidéo) */
#define BUF_360         0x8009ABD8u   /* u32 : tampon de 360 octets */
#define BUF_216         0x8009ABDCu   /* u32 : tampon de 216 octets */
#define BUF_180         0x8009ABE0u   /* u32 : tampon de 180 octets */
#define BUF_108         0x8009ABE4u   /* u32 : tampon de 108 octets */
#define BUF_36          0x8009ABE8u   /* u32 : tampon de 36 octets */
#define CLUT_SAVE       0x8009AF58u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */
/* particules */
#define PART_COLOR      0x8009BBF4u   /* 4 octets : couleur des particules (127,127,127 par défaut) */

/* ------------------------------------------------------------------------------------------------------------- */

/* 0x80071A94 : branche le maillage de collision d'un fichier (data = fichier, chargé en hdr) */
static void sbc2_col_mesh_set(u32 hdr, u32 data) {
    wr32(COL_MESH_HEAD, hdr + 8);
    wr32(COL_VERTS, data + rd32(data + 8));
    wr16(COL_NB_A, rd16(data + 4));
    wr16(COL_NB_B, rd16(data + 6));
    wr32(COL_FACES, data + rd32(data + 12));
}

/* 0x80072F8C : oublie les faces déjà traitées (liste remplie de -1) */
static void sbc2_col_seen_clear(void) {
    wr32(COL_SEEN_N, 0);
    for (int i = 63; i >= 0; i--) wr32(COL_SEEN + 4 * i, (u32)-1);
}

/* 0x80071AE0 : remet à zéro l'état des collisions au départ d'une course */
static void sbc2_col_reset(void) {
    SP -= 24;
    s16 track = rds16(rd32(SBC2_COURSE) + 20);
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
    CALL0(SBC2_COLLISION_CLEAR);
    SP += 24;
}

/* 0x80074D88 */
static void sbc2_menu_cursor_clear(void) { wr32(MENU_CURSOR, 0); }

/* 0x80075870 : choisit le joueur en cours */
static void sbc2_player_select(u32 n) {
    wr32(PLAYER_CUR, PLAYERS + n * PLAYER_SIZE);
    wr32(PLAYER_AUX_CUR, PLAYER_AUX + n * 12);
}

/* 0x80075AD0 : remet à zéro un emplacement de 52 octets (les champs +28, +30, +38 à -1) */
static void sbc2_slot_clear(u32 s) {
    wr8(s + 4, 0); wr8(s + 5, 0); wr8(s + 3, 0); wr8(s + 6, 0); wr8(s + 2, 0); wr8(s + 7, 0); wr8(s + 8, 0);
    wr16(s + 10, 0); wr16(s + 12, 0); wr16(s + 14, 0); wr16(s + 16, 0);
    wr32(s + 20, 0); wr32(s + 24, 0);
    wr16(s + 28, 0xFFFF); wr16(s + 30, 0xFFFF);
    wr16(s + 32, 0); wr16(s + 34, 0); wr16(s + 48, 0); wr16(s + 36, 0);
    wr16(s + 38, 0xFFFF);
    wr32(s + 40, 0); wr32(s + 44, 0);
    wr8(s + 1, 0);
}

/* 0x800765AC : oublie l'état des manettes */
static void sbc2_pads_clear(void) {
    wr32(PAD_BUTTONS, 0);
    wr32(PAD_ERR1, 0);
    wr32(PAD_ERR2, 0);
}

/* 0x800765CC : lit les deux manettes ; renvoie leurs boutons (manette 1 en bas, manette 2 en haut) */
static u32 sbc2_pads_read(void) {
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

/* 0x80076680 : crochet vide (renvoie 0) */
static u32 sbc2_pads_hook(void) { return 0; }

/* 0x80076BF0 : réserve deux tampons d'images ; renvoie -1 si tout va bien, 0 si le tas est plein */
static u32 sbc2_alloc_bufs_a(void) {
    u32 p = CALL1(MALLOC, 360);
    wr32(BUF_360, p);
    if (!p) return 0;
    p = CALL1(MALLOC, 216);
    wr32(BUF_216, p);
    return p ? (u32)-1 : 0;
}

/* 0x80077880 : même chose pour trois autres tampons */
static u32 sbc2_alloc_bufs_b(void) {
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

/* 0x8007B4C0 : remet à zéro un groupe de particules (e : +0 tableau, +4 nombre, 20 octets par particule) */
static void sbc2_particles_reset(u32 e) {
    wr32(e + 8, 0);
    wr16(e + 12, 0); wr16(e + 16, 0); wr16(e + 14, 0);
    wr16(e + 18, 1);
    for (s32 i = 0; i < rds32(e + 4); i++) {
        u32 p = rd32(e) + 20 * (u32)i;
        wr16(p + 4, 0); wr16(p + 2, 0); wr16(p, 0);
        wr32(p + 12, 0); wr32(p + 8, 0); wr32(p + 16, 0);
    }
}

/* 0x800811C0 : garde en RAM les deux palettes de 16 couleurs de (768,455) et (784,455) */
static void sbc2_clut_save(void) {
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
#define SCROLL_TIMER    0x800913A0u   /* s16 : compteur d'images du défilement de texture */
#define SCROLL_BUF      0x8009AE10u   /* colonne de 2 x 41 pixels gardée pendant le défilement */
/* points tirés au hasard */
#define RPOINTS_N       0x8009B990u   /* s32 : nombre de points */
#define RPOINTS         0x8009BBA0u   /* u32 : tableau de points (12 octets : 3 x s16 au hasard, puis 0x7FFF7FFF) */
/* sprites de l'écran (tampons réservés par sbc2_alloc_bufs_b) : SPRT 20 octets, DR_MODE 12, position 4 */
#define SPRITE_N        0x8009B9CCu   /* s32 : sprites posés dans SPRITES (8 au plus) */
#define SPRITES         0x8009B9D0u   /* 8 x 52 octets : SPRT, DR_MODE, puis position et taille */
/* jauges */
#define GAUGES          0x80091308u   /* 8 octets par jauge : s32 maximum, s32 paramètre (diviseur) */
#define GAUGE_5         0x8007E5D8u
#define GAUGE_6         0x8007E664u
#define GAUGE_8         0x8007E6FCu
#define GAUGE_9         0x8007E790u
/* bruit du vent (voix 22, bruit du SPU) */
#define WIND_SND_TYPE   0x8009AC38u   /* s32 : sorte de son (paramètre) */
#define WIND_PITCH      0x8009AC30u   /* s32 : hauteur (1486) */
#define WIND_STEP       0x8009AC34u   /* s32 : niveau lissé de la voix 21 (son de la neige) */
#define WIND_CLOCK      0x8009AC3Cu   /* s32 : horloge du bruit (50) */
#define WIND_VOL        0x8009AC40u   /* s32 : niveau lissé du bruit (voix 22) */
#define WIND_PITCHES    0x8008E550u   /* s32 par sorte : hauteur de la voix 21 */
#define WIND_SOUNDS     0x8008E564u   /* s32 par sorte : numéro du son de la voix 21 */

/* 0x80081100 : fait défiler de 2 pixels, une image sur deux, une bande de texture de 12 x 41 en (1010,267) */
static void sbc2_texture_scroll(void) {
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

/* 0x8007A4B0 : réserve n points et les tire au hasard */
static void sbc2_rpoints_init(s32 n) {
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

/* 0x8007A9FC : crée un groupe de n particules (couleur : 3 octets r, g, b ou 0 pour un gris moyen) ; renvoie le
 * groupe (en-tête de 20 octets suivi des particules) */
static u32 sbc2_particles_new(s32 n, u32 color) {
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

/* 0x8007E4B0 : niveau (0..255) de la valeur v de la jauge n : proportionnel, sauf les jauges 5, 6, 8 et 9 qui ont
 * leur propre calcul */
static u32 sbc2_gauge_level(s32 n, s32 v) {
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

/* 0x8007E940 : lance le bruit du vent (voix 22, bruit du SPU) et, sauf pour la sorte 2, un son sur la voix 21 */
static void sbc2_wind_start(s32 type) {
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

/* 0x80077474 : prépare le sprite n des tampons de l'écran : image (u, v) de la page de texture, palette (cx, cy),
 * taille w x h, position (x, y), transparence abr */
static void sbc2_screen_sprite_set(u32 n, u32 u, u32 v, u32 cx, u32 cy, u16 w, u16 h, u16 x, u16 y, u32 abr) {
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

/* 0x800775B4 : prépare un quadrilatère texturé (POLY_GT4) de w x h pixels de texture en (u, v), affiché de (0, 0)
 * à (x1, y1) ; les deux sommets du bas sont jaunes (bleu à 0) */
static void sbc2_quad_set(u32 p, u32 u, u32 v, u32 cx, u32 cy, u32 w, u32 h, u16 x1, u16 y1) {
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

/* 0x800776F0 : ajoute un sprite à la liste SPRITES (8 au plus) ; renvoie son numéro, -1 si la liste est pleine */
static u32 sbc2_sprite_add(s16 u, s16 v, s16 cx, s16 cy, u16 w, u16 h, u16 a, u16 b, u32 abr) {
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

/* 0x80076ABC : comme sbc2_screen_sprite_set, pour les autres tampons (BUF_360 / BUF_216) ; la position va dans le
 * sprite lui-même */
static void sbc2_screen_sprite2_set(u32 n, u32 u, u32 v, u32 cx, u32 cy, u16 w, u16 h, u16 x, u16 y, u32 abr) {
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

#define TEXT_SET_TEX    0x8001EC64u   /* exe : page de texture et palette de la police (u, v, cx, cy) */
#define TEXT_SET_PARAM  0x8001ED38u   /* exe : pose un réglage de la police (mot 0x8005836C) */
#define SBC2_SPRITE_COLOR 0x8008B384u /* couleur (r, g, b) et transparence d'un sprite de SPRITES */
#define SBC2_SPRITE_ADD   0x800776F0u
#define SBC2_SCREEN_SPRITE_SET 0x80077474u
#define SBC2_QUAD_SET     0x800775B4u
#define HUD_SPRITE_A    0x8009BBC0u   /* s32 : numéro du premier sprite de SPRITES */
#define HUD_SPRITE_B    0x8009BBCCu   /* s32 : numéro du second (transparent) */
#define HUD_QUAD        0x8009ABECu   /* POLY_GT4 de l'écran de course */

/* pose les arguments 5 et suivants d'un appel dans le cadre (même cadre pour tous les appels, comme l'origine :
 * les mots non reposés restent ceux de l'appel précédent) */
static void stack_args(u32 frame, int n, const u32 *v) { for (int i = 0; i < n; i++) wr32(frame + 16 + 4 * i, v[i]); }

/* 0x800771EC : prépare les sprites de l'écran de course (police, deux sprites de la liste, sprites 0 à 8 des
 * tampons, quadrilatère) ; positions dans la mémoire vidéo */
static void sbc2_hud_init(void) {
    SP -= 64;
    u32 f = SP;
    CALL4(TEXT_SET_TEX, 320, 336, 768, 460);
    CALL1(TEXT_SET_PARAM, 32);
    stack_args(f, 5, (const u32[]){ 8, 8, 8, 8, 0 });
    wr32(HUD_SPRITE_A, CALL4(SBC2_SPRITE_ADD, 320, 336, 768, 460));
    stack_args(f, 5, (const u32[]){ 8, 12, 8, 12, 1 });
    u32 b = CALL4(SBC2_SPRITE_ADD, 320, 256, 992, 460);
    wr32(HUD_SPRITE_B, b);
    stack_args(f, 1, (const u32[]){ 128 });
    CALL4(SBC2_SPRITE_COLOR, b, 0, 128, 128);
    /* sprite n : (u, v) dans la page, palette (cx, cy), taille, position, transparence */
    stack_args(f, 6, (const u32[]){ 461, 8, 16, 8, 16, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 0, 404, 316, 864);
    stack_args(f, 6, (const u32[]){ 460, 24, 24, 20, 24, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 1, 320, 464, 816);
    stack_args(f, 6, (const u32[]){ 460, 24, 24, 24, 24, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 3, 320, 488, 864);
    stack_args(f, 5, (const u32[]){ 460, 24, 24, 24, 24 });
    CALL4(SBC2_QUAD_SET, HUD_QUAD, 320, 488, 864);
    stack_args(f, 6, (const u32[]){ 460, 8, 12, 8, 12, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 4, 404, 332, 832);
    stack_args(f, 6, (const u32[]){ 460, 8, 16, 8, 16, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 5, 384, 336, 928);
    stack_args(f, 6, (const u32[]){ 460, 8, 16, 8, 16, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 6, 428, 332, 928);
    stack_args(f, 6, (const u32[]){ 464, 16, 16, 16, 16, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 7, 320, 400, 944);
    stack_args(f, 6, (const u32[]){ 464, 8, 8, 8, 8, 0 });
    CALL4(SBC2_SCREEN_SPRITE_SET, 8, 360, 416, 928);
    SP += 64;
}

#define RSIN            0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS            0x8001F778u   /* rcos(a) */
#define DOME_PTS        0x8009AC20u   /* u32 : 10 cercles de 16 points (8 octets : x, y, z en s16) */
#define DOME_RGB        0x8009AC24u   /* 3 octets : couleur */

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

/* 0x80079678 : calcule les points d'un dôme (ciel ?) de couleur (r, g, b) : 16 points par cercle à partir de
 * l'angle theta0 ; 3 cercles espacés de (h + 640) / 4, puis 7 cercles tous les 128 à partir de h + 3712 */
static void sbc2_dome_init(u8 r, u8 g, u8 b, s32 theta0, s32 h) {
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
#define BANNER_FRAME    0x8007B818u   /* cadre de l'annonce (ot, prim, angle, échelle) */
#define BANNER_SHARDS   0x8007B9F4u   /* éclats de l'annonce (ot, prim, image) */
#define BANNER_DESC     0x8008E418u   /* description des bandes (10 octets, recopiée sur la pile) */
#define BANNER_WAVE     0x800912E8u   /* s16[11] : ondulation des bandes, images 5 à 15 */

/* bandes de l'annonce : la description est passée par la pile (arguments 5 et 6) */
static u32 banner_strips(u32 f, u32 ot, u32 prim, u32 a2, u32 a3) {
    wr32(f + 16, (u32)-47);
    wr32(f + 20, f + 24);
    return CALL4(DRAW_STRIPS, ot, prim, a2, a3);
}

/* 0x8007B568 : dessine l'annonce du départ, image *cnt de son animation (arrivée des bandes, ondulation, lettres,
 * puis départ vers la gauche) ; cnt avance d'une image sauf en pause ; -1 : fini. Renvoie la primitive suivante */
static u32 sbc2_banner_draw(u32 ot, u32 prim, u32 cnt, u32 pause) {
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

/* 0x80073120 : croisement, vu de dessus (x en +0, z en +8 : vecteurs s32), du segment p1-p2 (déplacement) et du
 * segment q1-q2 (bord du décor). Renvoie 0 s'ils ne se croisent pas ; sinon pose le point de croisement dans out
 * (y = 0) et renvoie -1 ou -2 selon le côté du bord d'où l'on vient */
static u32 sbc2_segment_cross(u32 p1, u32 p2, u32 q1, u32 q2, u32 out) {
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
#define SQUARE_ROOT0    0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */

/* 0x8007AB10 : fait avancer la traînée de particules du groupe e (neige soulevée) d'un déplacement (dx, dy, dz) du
 * rider : à chaque image, la particule la plus ancienne est reposée sous le rider, les autres reculent du
 * déplacement (plus leur propre vitesse x 8). mode 0 : particule immobile ; 1, 2 : elle part à la vitesse du
 * changement de direction, de taille (+16) selon la vitesse (lissée, 768 au plus) */
static void sbc2_particles_emit(u32 e, s32 dx, s32 dy, s32 dz, s32 mode) {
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

/* 0x8007AF40 : dessine la traînée de particules du groupe e (repère coord) : un quadrilatère texturé transparent
 * (POLY_FT4, 40 octets) par particule visible, plus large près du rider et réduit avec la distance ; table d'ordre
 * ot (GsOT : +4 début) */
static void sbc2_particles_draw(u32 ot, u32 e, u32 coord) {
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

#define SOUND_VOLUME    0x800582FCu   /* u8 (exe) : volume des effets sonores (réglage) */
#define SOUND_MUTE      0x80047C08u   /* u16 (exe) : non nul : sons coupés */
#define SLIDE_VOL_K     0x8008E578u   /* s32 par sorte de son : coefficient de l'horloge du bruit (vitesse / 224) */
#define SLIDE_CLK_BASE  0x8008E58Cu   /* s32 par sorte : horloge du bruit de base */
#define SLIDE_NOISE_VOL 0x8008E5A0u   /* s32 par sorte : coefficient du volume du bruit */
#define SLIDE_VOICE_VOL 0x8008E5B4u   /* s32 par sorte : coefficient du volume de la voix 21 */

/* 0x8007EA90 : son de la glisse à chaque image (vitesse speed, angle de la planche angle, au sol ou non, sorte de
 * neige type ; boost : son plus fort) : volume de la voix 21 (son de la neige) et du bruit de la voix 22, horloge du
 * bruit, lissés d'une image à l'autre ; change le son de la voix 21 quand la sorte change. Renvoie le niveau calculé
 * (0 en l'air) */
static u32 sbc2_slide_sound(s32 speed, u32 angle, u32 on_ground, s32 type, u32 boost) {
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

#define FX_QUADS        0x8009ACC4u   /* 4 x 72 octets : deux quadrilatères (4 points x, y, z de 8 octets chacun), puis
                                       * +64 s16 128, +66 s16 (4, 4, 2, 2) */
#define FX_QUAD_PTS_A   0x8008E5D8u   /* 2 x 4 points (6 octets : x, y, z) du premier quadrilatère (pair, impair) */
#define FX_QUAD_PTS_B   0x8008E608u   /* même chose pour le second */

/* 0x800803B0 : prépare les 4 objets FX_QUADS à partir des points de FX_QUAD_PTS_A/B (objets pairs : premier jeu,
 * impairs : second) ; mirror (16 bits) non nul : retournés en x (et les points échangés deux à deux) */
static void sbc2_fx_quads_init(u32 mirror) {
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

static void sbc2_col_mesh_set_(void)    { sbc2_col_mesh_set(A0, A1); }
static void sbc2_col_seen_clear_(void)  { sbc2_col_seen_clear(); }
static void sbc2_col_reset_(void)       { sbc2_col_reset(); }
static void sbc2_menu_cursor_clear_(void) { sbc2_menu_cursor_clear(); }
static void sbc2_player_select_(void)   { sbc2_player_select(A0); }
static void sbc2_slot_clear_(void)      { sbc2_slot_clear(A0); }
static void sbc2_pads_clear_(void)      { sbc2_pads_clear(); }
static void sbc2_pads_read_(void)       { V0 = sbc2_pads_read(); }
static void sbc2_pads_hook_(void)       { V0 = sbc2_pads_hook(); }
static void sbc2_alloc_bufs_a_(void)    { SP -= 24; V0 = sbc2_alloc_bufs_a(); SP += 24; }   /* cadre de l'origine */
static void sbc2_alloc_bufs_b_(void)    { SP -= 24; V0 = sbc2_alloc_bufs_b(); SP += 24; }
static void sbc2_particles_reset_(void) { sbc2_particles_reset(A0); }
static void sbc2_clut_save_(void)       { sbc2_clut_save(); }
static void sbc2_texture_scroll_(void)    { sbc2_texture_scroll(); }
static void sbc2_rpoints_init_(void)      { sbc2_rpoints_init((s32)A0); }
static void sbc2_particles_new_(void)     { V0 = sbc2_particles_new((s32)A0, A1); }
static void sbc2_gauge_level_(void)       { SP -= 24; V0 = sbc2_gauge_level((s32)A0, (s32)A1); SP += 24; }
static void sbc2_wind_start_(void)        { sbc2_wind_start((s32)A1); }
static void sbc2_screen_sprite_set_(void) {
    sbc2_screen_sprite_set(A0, A1, A2, A3, game_arg(4), (u16)game_arg(5), (u16)game_arg(6), (u16)game_arg(7),
                           (u16)game_arg(8), game_arg(9));
}
static void sbc2_quad_set_(void) {
    sbc2_quad_set(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), (u16)game_arg(7), (u16)game_arg(8));
}
static void sbc2_sprite_add_(void) {
    V0 = sbc2_sprite_add((s16)A0, (s16)A1, (s16)A2, (s16)A3, (u16)game_arg(4), (u16)game_arg(5), (u16)game_arg(6),
                         (u16)game_arg(7), game_arg(8));
}
static void sbc2_screen_sprite2_set_(void) {
    sbc2_screen_sprite2_set(A0, A1, A2, A3, game_arg(4), (u16)game_arg(5), (u16)game_arg(6), (u16)game_arg(7),
                            (u16)game_arg(8), game_arg(9));
}
static void sbc2_hud_init_(void) { sbc2_hud_init(); }
static void sbc2_dome_init_(void) { sbc2_dome_init((u8)A0, (u8)A1, (u8)A2, (s32)A3, (s32)game_arg(4)); }
static void sbc2_banner_draw_(void) { V0 = sbc2_banner_draw(A0, A1, A2, A3); }
static void sbc2_segment_cross_(void) { V0 = sbc2_segment_cross(A0, A1, A2, A3, game_arg(4)); }
static void sbc2_particles_emit_(void) { sbc2_particles_emit(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }
static void sbc2_particles_draw_(void) { sbc2_particles_draw(A0, A1, A2); }
static void sbc2_slide_sound_(void) { V0 = sbc2_slide_sound((s32)A0, A1, A2, (s32)A3, game_arg(4)); }
static void sbc2_fx_quads_init_(void) { sbc2_fx_quads_init(A0); }

const GameFn game_sbc2_de_sbc1_c[] = {
    { 0x80071A94, 19, 0x16D16D1C, sbc2_col_mesh_set_,    "sbc2_col_mesh_set",    0,      19 },
    { 0x80071AE0, 83, 0x66355720, sbc2_col_reset_,       "sbc2_col_reset",       0,      328 },
    { 0x80072F8C, 12, 0x916171C5, sbc2_col_seen_clear_,  "sbc2_col_seen_clear",  0,      264 },
    { 0x80073120, 189, 0xF8633F87, sbc2_segment_cross_, "sbc2_segment_cross", OUT_V0, 68 },
    { 0x80074D88,  4, 0x699576A9, sbc2_menu_cursor_clear_, "sbc2_menu_cursor_clear", 0,      4 },
    { 0x80075870, 19, 0xB0D64029, sbc2_player_select_,   "sbc2_player_select",   0,      19 },
    { 0x80075AD0, 25, 0xB74E5DF8, sbc2_slot_clear_,      "sbc2_slot_clear",      0,      25 },
    { 0x800765AC,  8, 0x8B50F64A, sbc2_pads_clear_,      "sbc2_pads_clear",      0,      8 },
    { 0x800765CC, 45, 0x8B19EFDC, sbc2_pads_read_,       "sbc2_pads_read",       OUT_V0, 140 },
    { 0x80076680,  2, 0xE38BCEA5, sbc2_pads_hook_,       "sbc2_pads_hook",       OUT_V0, 2 },
    { 0x80076ABC, 77, 0x6AEEF234, sbc2_screen_sprite2_set_, "sbc2_screen_sprite2_set", 0,      179 },
    { 0x80076BF0, 18, 0x4941611C, sbc2_alloc_bufs_a_,    "sbc2_alloc_bufs_a",    OUT_V0, 484 },
    { 0x800771EC, 162, 0x8946AA3D, sbc2_hud_init_, "sbc2_hud_init", 0, 2226 },
    { 0x80077474, 80, 0x6A5C5123, sbc2_screen_sprite_set_, "sbc2_screen_sprite_set", 0,      182 },
    { 0x800775B4, 79, 0x7A4E662C, sbc2_quad_set_,          "sbc2_quad_set",          0,      139 },
    { 0x800776F0, 100, 0x2DB846EF, sbc2_sprite_add_,       "sbc2_sprite_add",        OUT_V0, 201 },
    { 0x80077880, 24, 0x3A37DCF8, sbc2_alloc_bufs_b_,    "sbc2_alloc_bufs_b",    OUT_V0, 798 },
    { 0x80079678, 139, 0x80E4605C, sbc2_dome_init_, "sbc2_dome_init", 0, 22600 },
    { 0x8007A4B0, 51, 0x99FF081A, sbc2_rpoints_init_,      "sbc2_rpoints_init",      0,      30606 },
    { 0x8007A9FC, 69, 0x0FBD947D, sbc2_particles_new_,     "sbc2_particles_new",     OUT_V0, 350 },
    { 0x8007AB10, 268, 0x3868DFB3, sbc2_particles_emit_, "sbc2_particles_emit", 0, 518 },
    { 0x8007AF40, 352, 0x06533F20, sbc2_particles_draw_, "sbc2_particles_draw", 0, 1626 },
    { 0x8007B4C0, 34, 0xB1BEA31E, sbc2_particles_reset_, "sbc2_particles_reset", 0,      174 },
    { 0x8007B568, 172, 0x4F4C822C, sbc2_banner_draw_, "sbc2_banner_draw", OUT_V0, 528 },
    { 0x8007E4B0, 74, 0x779F0FF9, sbc2_gauge_level_,       "sbc2_gauge_level",       OUT_V0, 37 },
    { 0x8007E940, 75, 0xE479DA89, sbc2_wind_start_,        "sbc2_wind_start",        0,      1324 },
    { 0x8007EA90, 335, 0x2CD1018D, sbc2_slide_sound_, "sbc2_slide_sound", OUT_V0, 1107 },
    { 0x800803B0, 364, 0xB5A4C464, sbc2_fx_quads_init_, "sbc2_fx_quads_init", 0, 870 },
    { 0x80081100, 48, 0x7CF02193, sbc2_texture_scroll_,    "sbc2_texture_scroll",    0,      552 },
    { 0x800811C0, 28, 0x441A3609, sbc2_clut_save_,       "sbc2_clut_save",       OUT_V0, 895 },
    { 0 } };
