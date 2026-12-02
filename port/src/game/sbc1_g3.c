/* Overlay SBC1.BIN (la course) : grosses fonctions d'affichage (fond, tableaux de résultats, écrans de la course).
 * Les tableaux de descriptions d'images que le code d'origine recopie sur sa pile (données de l'overlay) sont
 * recopiés de la même façon sur la pile du jeu, par leur adresse. */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions de l'exe */
#define SPRITE_ADD        0x800129C0u   /* sprite_add(ot, p, x, y, img, gris) */
#define SPRITE_ADD_RGB    0x80012A58u   /* sprite_add_rgb(ot, p, x, y, img, rgb, semi) */
#define TPAGE_ADD         0x80012BDCu   /* tpage_add(ot, p, tpage) */
#define TEXT_ADD          0x80012CA0u   /* text_add(ot, p, police, clut, x, y, chaîne, rgb, mode) */
#define NUMBER_ADD        0x80012F10u   /* number_add(ot, p, police, clut, x, y, n, rgb) */
#define NUMBER_ADD_RIGHT  0x80013160u   /* number_add_right(ot, p, police, clut, x, y, n, chiffres, rgb) */
#define PLAY_SFX          0x80015BFCu   /* sfx_play(n, volume) : bruitage */
#define VOICE_QUEUE       0x80016768u   /* met une annonce vocale dans la file (64 places) */
#define DRAW_WINDOW       0x8001E09Cu   /* draw_window(ot, p, x, y, l, h, bord, couleur, luminosité, drapeaux) */
#define PUSH_MATRIX       0x8001FEACu
#define POP_MATRIX        0x8001FF4Cu
#define CLIP_TRIANGLE     0x80020FF4u   /* découpe un triangle (3 sommets) par le plan proche : rend le nombre de
                                         * sommets et leurs adresses dans le tableau (sommet : +24 x, y à l'écran) */
#define READ_GEOM_SCREEN  0x8002021Cu   /* ReadGeomScreen() : distance de projection */
#define GS_SET_PROJECTION 0x8002EF10u   /* GsSetProjection(h) */
#define GET_TPAGE         0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_POLY_F3       0x80028E40u   /* libgpu SetPolyF3(p) */
#define SET_POLY_FT3      0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_FT4      0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define SET_POLY_GT3      0x80028E7Cu   /* libgpu SetPolyGT3(p) */
#define SET_POLY_GT4      0x80028ECCu   /* libgpu SetPolyGT4(p) */
#define CLIP_TRIANGLE_FT  0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) */
#define CLIP_TRIANGLE_GT  0x80023840u   /* même découpe avec UV et couleurs (v0..v2, uv0..uv2, rgb0..rgb2, tableau) ;
                                         * sommets rendus : +0 xyz, +16 z écran, +24 xy, +28 couleur, +32 UV */
#define TMD_DIV_GT3       0x80024B18u   /* triangles GT3 éclairés subdivisés (mêmes arguments + face de subdivision) */
#define SUBDIV_FT3_TOP    0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SUBDIV_GT3_TOP    0x80025190u   /* subdiv_gt3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SET_DRAW_MODE     0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
#define RAND              0x80044D30u   /* rand() */
/* tri des primitives d'un TMD (libgs, assembleur) : « _NL » = sans éclairage (bit 0 du code du TMD).
 * Éclairées : (prims, sommets, normales, paquets, n, décalage, ot[, scratch]) ;
 * sans éclairage : (prims, sommets, paquets, n, décalage, ot[, scratch]) ; rendent la fin des paquets */
#define TMD_SORT_F3_NL    0x80025850u
#define TMD_SORT_F4       0x80026034u
#define TMD_SORT_F4_NL    0x80025D60u
#define TMD_SORT_FT4      0x800272DCu
#define TMD_SORT_FT4_NL   0x80026FA0u   /* « tmd_sort_ft4 » de main_c.c */
#define TMD_SORT_G3_NL    0x80026330u
#define TMD_SORT_G4       0x80026BD4u   /* tmd_sort_g4 */
#define TMD_SORT_G4_NL    0x800268E0u
#define TMD_SORT_GT4      0x80027994u   /* tmd_sort_gt4 */
#define TMD_SORT_GT4_NL   0x80027640u

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define SBC1_DRAW_RESULT_ROW 0x800831F0u /* une ligne du tableau des résultats (ci-dessous) */
#define SBC1_DRAW_TOTAL_BOX 0x80083888u /* (ot, p, x, y, valeur) : case du total à droite d'une ligne */
#define SBC1_OUTCODE      0x80084A20u   /* code de sortie de l'écran d'un point (x, y) : bits 0-1 en x, 2-3 en y */
#define SBC1_POINTS_CLOSE 0x80084A98u   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
#define SBC1_ADD_PRIM     0x80089714u   /* chaîne une primitive (DR_MODE…) dans une entrée de table d'ordre */
/* tri des primitives propres à l'overlay (mêmes arguments que les TMD_SORT, avec le scratch en plus) */
#define SBC1_SORT_FT3     0x800873CCu
#define SBC1_SORT_FT3_NL  0x80084C44u
#define SBC1_SORT_G3      0x80086230u
#define SBC1_SORT_GT3     0x800868BCu
#define SBC1_SORT_GT3_NL  0x80085768u

/* ------------------------------------------------------------------ variables */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define MAT_CAMERA      0x80059220u   /* matrice de rotation de la caméra (exe) */
#define DOME_PTS        0x80090068u   /* u32 : points du dôme du ciel (8 octets : x, y, z en s16), 16 par anneau */
#define DOME_RGB        0x8009006Cu   /* 3 octets : couleur des anneaux unis du dôme */
#define GS_LMODE        0x8005837Cu   /* u32 : mode d'éclairage (bits 3-4 de l'attribut de l'objet) */
#define GS_LLMOD        0x80058380u   /* u32 : bit 5 de l'attribut */
#define GS_LOFF         0x80058378u   /* u32 : bit 6 de l'attribut (éclairage coupé) */
#define GS_ATTR_B8      0x80058364u   /* u32 : bit 8 de l'attribut */
#define GS_DIV          0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */
#define GS_TMD_SEMI     0x8005AAE8u   /* u32 : semi-transparence (bit 30 de l'attribut) */
#define SBC1_SEMI_MODE  0x80090AC8u   /* DR_MODE des faces semi-transparentes de l'overlay */
#define SCREEN_W        0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H        0x80059158u   /* s32 : hauteur */
#define VIEW_CLIP       0x80090DFCu   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */
#define SBC1_NEAR_Z     0x80090DD4u   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée
                                       * (VIEW_ARG0 : 1er argument de sbc1_set_view) */
#define FONT_TEXT       0x8008E9C8u   /* police du texte (u, v, s16 largeur en +4, s16 hauteur en +6) */
#define FONT_TEXT_W     0x8008E9CCu   /* s16 : largeur d'un caractère de FONT_TEXT */
#define FONT_TEXT_H     0x8008E9CEu   /* s16 : hauteur d'un caractère de FONT_TEXT */
#define FONT_DIGITS     0x8008E9D0u   /* police des chiffres */
#define FONT_RGB        0x8008E9D8u   /* couleur du texte (3 octets et décalage des codes) */
#define FONT_CLUT       29502         /* palette des polices (GetClut(960, 460)) */
#define FONT_CLUT2      29810         /* palette des chiffres du numéro de manche */
#define ANIM_TICK       0x80048100u   /* u16 (exe) : compteur d'images de la boucle des résultats (clignotements) */

/* données de l'overlay recopiées sur la pile par la ligne de résultats */
#define ROW_IMGS_A      0x8008C118u   /* 8 descriptions d'image (10 octets) : selon le numéro de la ligne */
#define ROW_IMG_SEP     0x8008C168u   /* 1 description d'image : séparateur après chaque nombre */
#define ROW_IMGS_B      0x8008C174u   /* 3 descriptions d'image : selon la valeur +0 / 4 */
#define ROW_NAMES       0x8008C1A4u   /* 4 pointeurs de chaînes : selon la valeur +0 % 4 */
#define ROW_RGBS        0x8008C1B8u   /* 2 couleurs (4 octets) : séparateurs, puis numéro */
/* données de l'overlay recopiées sur la pile par le tableau des résultats */
#define RB_IMGS         0x8008C004u   /* 12 descriptions d'image : titre, genres (2), colonnes (5), total, ... */
#define RB_BANNERS      0x8008C07Cu   /* 2 descriptions d'image : bandeau de chaque genre de course */
#define RB_FONT         0x8008C090u   /* police du numéro de manche (8 octets) */
#define RB_GREY         0x8008C098u   /* couleur du fond des fenêtres (gris 64) */
#define RB_COLX         0x8008C09Cu   /* s32[7] : x des titres des colonnes */
#define S_NO_SCORE      0x8008C1B4u   /* "___" : pas de note */

/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* ================================================================== ligne d'un tableau de résultats */

/* 0x800831F0 : une ligne du tableau des résultats (disque d'origine seulement : le Remix l'a modifiée) :
 * numéro (num + 1), image selon idx, nom selon v[0] % 4 et image selon v[0] / 4, puis (si wide == 0) les deux notes
 * v[1] et v[2] (« ___ » si négatives), leur somme décalée de wide, et si wide > 0 la case du total (v[71]).
 * Renvoie l'adresse qui suit les primitives. */
static u32 sbc1_draw_result_row(u32 ot, u32 p, u32 x, u32 y, s32 num, u32 v, s32 idx, s32 wide) {
    SP -= 232;
    u32 imgs_a = SP + 40, img_sep = SP + 120, imgs_b = SP + 136, names = SP + 168, rgbs = SP + 184;
    copy_bytes(imgs_a, ROW_IMGS_A, 80);
    copy_bytes(img_sep, ROW_IMG_SEP, 10);
    copy_bytes(imgs_b, ROW_IMGS_B, 30);
    copy_bytes(names, ROW_NAMES, 16);
    copy_bytes(rgbs, ROW_RGBS, 8);

    /* numéro de la ligne, puis son image */
    wr32(SP + 16, x + 28); wr32(SP + 20, y); wr32(SP + 24, (u32)(num + 1)); wr32(SP + 28, rgbs + 4);
    p = CALL4(NUMBER_ADD, ot, p, FONT_DIGITS, FONT_CLUT);
    u32 img = imgs_a + (u32)idx * 10;
    wr32(SP + 16, img); wr32(SP + 20, 128);
    p = CALL4(SPRITE_ADD, ot, p, x - (u32)(rds16(img + 2) / 2 - 72), y);
    p = CALL3(TPAGE_ADD, ot, p, rd16(img + 8));

    /* nom (centré d'un demi-caractère pour le 4e) et image selon v[0] */
    s16 kind = rds16(v);
    s16 sub = (s16)(kind % 4);
    u32 shift = sub == 3 ? (u32)(rds16(FONT_TEXT_W) / 2) : 0;
    wr32(SP + 16, shift + x + 112); wr32(SP + 20, y); wr32(SP + 24, rd32(names + (u32)(s32)sub * 4));
    wr32(SP + 28, FONT_RGB); wr32(SP + 32, 0);
    p = CALL4(TEXT_ADD, ot, p, FONT_TEXT, FONT_CLUT);
    img = imgs_b + (u32)(rds16(v) / 4) * 10;
    wr32(SP + 16, img); wr32(SP + 20, 128);
    p = CALL4(SPRITE_ADD, ot, p, x + 100, y);
    p = CALL3(TPAGE_ADD, ot, p, rd16(img + 8));

    if (wide == 0) {                                   /* les deux notes, chacune suivie du séparateur */
        static const u32 num_x[2] = { 153, 204 }, none_x[2] = { 161, 212 }, sep_x[2] = { 185, 236 };
        for (int i = 0; i < 2; i++) {
            s16 n = rds16(v + 2 + 2 * i);
            if (n >= 0) {
                wr32(SP + 16, x + num_x[i]); wr32(SP + 20, y); wr32(SP + 24, (u32)(s32)n);
                wr32(SP + 28, 4); wr32(SP + 32, 0);
                p = CALL4(NUMBER_ADD_RIGHT, ot, p, FONT_DIGITS, FONT_CLUT);
            } else {
                wr32(SP + 16, x + none_x[i]); wr32(SP + 20, y); wr32(SP + 24, S_NO_SCORE);
                wr32(SP + 28, FONT_RGB); wr32(SP + 32, 0);
                p = CALL4(TEXT_ADD, ot, p, FONT_TEXT, FONT_CLUT);
            }
            wr32(SP + 16, img_sep); wr32(SP + 20, rgbs); wr32(SP + 24, 0);
            p = CALL4(SPRITE_ADD_RGB, ot, p, x + sep_x[i], y);
            p = CALL3(TPAGE_ADD, ot, p, rd16(img_sep + 8));
        }
    }

    /* somme des deux notes (« ___ » s'il en manque une) */
    if (rds16(v + 2) >= 0 && rds16(v + 4) >= 0) {
        wr32(SP + 16, x - (u32)(wide - 255)); wr32(SP + 20, y);
        wr32(SP + 24, (u32)((s32)rds16(v + 2) + rds16(v + 4)));
        wr32(SP + 28, 4); wr32(SP + 32, 0);
        p = CALL4(NUMBER_ADD_RIGHT, ot, p, FONT_DIGITS, FONT_CLUT);
    } else {
        wr32(SP + 16, x - (u32)(wide - 263)); wr32(SP + 20, y); wr32(SP + 24, S_NO_SCORE);
        wr32(SP + 28, FONT_RGB); wr32(SP + 32, 0);
        p = CALL4(TEXT_ADD, ot, p, FONT_TEXT, FONT_CLUT);
    }
    wr32(SP + 16, img_sep); wr32(SP + 20, rgbs); wr32(SP + 24, 0);
    p = CALL4(SPRITE_ADD_RGB, ot, p, x - (u32)(wide - 287), y);
    p = CALL3(TPAGE_ADD, ot, p, rd16(img_sep + 8));

    if (wide > 0) {
        wr32(SP + 16, (u32)(s32)rds16(v + 142));
        p = CALL4(SBC1_DRAW_TOTAL_BOX, ot, p, x - (u32)(wide - 336), y);
    }
    SP += 232;
    return p;
}
static void sbc1_draw_result_row_(void) {
    V0 = sbc1_draw_result_row(A0, A1, A2, A3, (s32)game_arg(4), game_arg(5), (s32)game_arg(6), (s32)game_arg(7));
}

/* ================================================================== tri d'un objet proche de la caméra */

/* commandes du GTE (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */
#define GTE_NCCT  0x4B18043Fu      /* éclairage de 3 normales */

/* rejet d'une face d'après les codes de sortie de ses 3 sommets (bits 0-1 : à gauche / à droite, bits 2-3 : en
 * haut / en bas ; 0 : dans l'écran) : vrai si aucun sommet n'est dedans et si chaque côté reste du même côté de
 * l'écran en x ou en y */
static int face_outside(u32 c0, u32 c1, u32 c2) {
    if (c0 == 0 || c1 == 0 || c2 == 0) return 0;
    int out01 = (c0 & 3) == (c1 & 3) || (c0 & 12) == (c1 & 12);
    int out12 = (c1 & 3) == (c2 & 3) || (c1 & 12) == (c2 & 12);
    int out20 = (c2 & 3) == (c0 & 3) || (c2 & 12) == (c0 & 12);
    return out01 && out12 && out20;
}

/* code de sortie d'un point (x, y) de l'écran par rapport à VIEW_CLIP */
static u32 outcode(u32 xy) {
    s32 x = rds16(xy), y = rds16(xy + 2);
    u32 c = x < rds32(VIEW_CLIP) ? 1 : 0;
    if (rds32(VIEW_CLIP + 8) < x) c |= 2;
    if (y < rds32(VIEW_CLIP + 4)) c |= 4;
    if (rds32(VIEW_CLIP + 12) < y) c |= 8;
    return c;
}

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(e) & 0x00ffffff));
    wr32(e, (rd32(e) & 0xff000000) | (p & 0x00ffffff));
}

/* chaîne le POLY_F3 p dans l'entrée de profondeur otz de la table d'ordre (GsOT : +4 table) et avance
 * GS_PACKET_P ; une face semi-transparente reçoit en plus le DR_MODE de l'overlay */
static void link_f3(u32 ot, u32 p, u32 otz, int semi) {
    u32 e = rd32(ot + 4) + otz * 4;
    wr32(p, (rd32(p) & 0xff000000) | (rd32(e) & 0x00ffffff));
    wr32(GS_PACKET_P, rd32(GS_PACKET_P) + 20);
    wr32(e, (rd32(e) & 0xff000000) | (p & 0x00ffffff));
    if (semi) CALL2(SBC1_ADD_PRIM, rd32(ot + 4) + otz * 4, SBC1_SEMI_MODE);
}

/* triangle plat éclairé (code 0x20, 16 octets : +4 r, g, b, +8 normale, +10..+14 sommets), avec découpe par le
 * plan proche et rejet des faces hors de l'écran (frame : cadre de 240 octets de sbc1_sort_obj_near) */
static void sort_f3_clipped(u32 prim, u32 vert, u32 norm, u32 ot, u32 shift, u32 scr, u32 frame, u8 code, int semi) {
    u32 rgbc = frame + 112, clip = frame + 32;
    wr8(rgbc, rd8(prim + 4)); wr8(rgbc + 1, rd8(prim + 5)); wr8(rgbc + 2, rd8(prim + 6)); wr8(rgbc + 3, code);
    u32 v0 = vert + rd16(prim + 10) * 8u, v1 = vert + rd16(prim + 12) * 8u, v2 = vert + rd16(prim + 14) * 8u;
    u32 n = norm + rd16(prim + 8) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(SBC1_NEAR_Z)) return;                       /* trop proche */
    if (semi) {
        s32 r = (s32)CALL0(RAND);
        u32 tp = CALL4(GET_TPAGE, 0, r % 60 == 0, 0, 0);        /* une fois sur 60 : autre mode de transparence */
        wr32(SP + 16, 0);
        CALL4(SET_DRAW_MODE, SBC1_SEMI_MODE, 0, 0, tp & 0xffff);
    }
    int clipped;                                                /* un sommet hors des limites du GTE ou de l'écran */
    if (flag >= 0 && (s32)CALL3(SBC1_POINTS_CLOSE, scr, scr + 4, scr + 8) == -1) clipped = 0;
    else if (flag >= 0) clipped = 1;
    else {
        u32 c0 = CALL2(SBC1_OUTCODE, (u32)(s32)rds16(scr), (u32)(s32)rds16(scr + 2));
        u32 c1 = CALL2(SBC1_OUTCODE, (u32)(s32)rds16(scr + 4), (u32)(s32)rds16(scr + 6));
        u32 c2 = CALL2(SBC1_OUTCODE, (u32)(s32)rds16(scr + 8), (u32)(s32)rds16(scr + 10));
        if (face_outside(c0 & 0xffff, c1 & 0xffff, c2 & 0xffff)) return;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return;                /* face de dos */
        u32 p = rd32(GS_PACKET_P);
        CALL1(SET_POLY_F3, p);
        gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
        gte_command(GTE_NCCS);
        wr32(p + 4, gte_read_data(22));
        for (int i = 0; i < 3; i++) wr32(p + 8 + 4 * i, rd32(scr + 4 * i));
        wr8(p + 7, 0x20);
        otz >>= shift & 31;
        if (semi) wr8(p + 7, rd8(p + 7) | 2);
        link_f3(ot, p, (u32)otz, semi);
        return;
    }
    /* découpe par le plan proche : éventail de triangles */
    s32 nv = (s32)CALL4(CLIP_TRIANGLE, v0, v1, v2, clip);
    if (nv < 3) return;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return;
    gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
    gte_command(GTE_NCCS);
    wr32(rgbc, gte_read_data(22));
    otz >>= shift & 31;
    for (s32 i = 1; i < nv - 1; i++) {
        u32 p = rd32(GS_PACKET_P);
        CALL1(SET_POLY_F3, p);
        wr32(p + 8, rd32(rd32(clip + 4 * i) + 24));
        wr32(p + 12, rd32(rd32(clip + 4 * i + 4) + 24));
        wr32(p + 16, rd32(rd32(clip) + 24));
        wr32(p + 4, rd32(rgbc));
        wr8(p + 7, 0x20);
        if (semi) wr8(p + 7, rd8(p + 7) | 2);
        link_f3(ot, p, (u32)otz, semi);
    }
}

/* 0x80083F4C : GsSortObject4J de l'overlay pour les objets proches de la caméra : pose les réglages de libgs
 * d'après l'attribut de l'objet (GsDOBJ2 : +0 attribut, +8 objet du TMD : +0 sommets, +8 normales, +16 primitives,
 * +20 nombre), puis trie chaque bloc de primitives selon son code ; les triangles plats éclairés (0x20) sont
 * découpés ici, les autres passent par les routines de libgs ou de l'overlay. scr : 3 mots de travail (scratch). */
static void sbc1_sort_obj_near(u32 obj, u32 ot, u32 shift, u32 scr) {
    SP -= 240;
    u32 frame = SP;
    CALL0(PUSH_MATRIX);
    u32 attr = rd32(obj), tmd = rd32(obj + 8);
    u32 prim = rd32(tmd + 16), count = rd32(tmd + 20), vert = rd32(tmd), norm = rd32(tmd + 8);
    wr32(GS_LMODE, attr >> 3 & 3);
    wr32(GS_LLMOD, attr >> 5 & 1);
    wr32(GS_DIV, attr >> 9 & 7);
    wr32(GS_LOFF, attr >> 6 & 1);
    wr32(GS_ATTR_B8, attr >> 8 & 1);
    wr32(GS_TMD_SEMI, attr >> 30 & 1);
    while (count != 0) {
        u8 mode = rd8(prim + 3);
        int semi = (mode & 2) != 0;
        u8 code = mode & 0xFD;
        u32 n = rd16(prim);
        u32 size = 0, f = 0;
        int lit = 0, with_scr = 0;
        switch (code) {
        case 0x20:
            sort_f3_clipped(prim, vert, norm, ot, shift, scr, frame, code, semi);
            count--; prim += 16;
            continue;
        case 0x21: f = TMD_SORT_F3_NL;   size = 16; break;
        case 0x24: f = SBC1_SORT_FT3;    size = 24; lit = 1; with_scr = 1; break;
        case 0x25: f = SBC1_SORT_FT3_NL; size = 28; with_scr = 1; break;
        case 0x28: f = TMD_SORT_F4;      size = 20; lit = 1; break;
        case 0x29: f = TMD_SORT_F4_NL;   size = 16; break;
        case 0x2C: f = TMD_SORT_FT4;     size = 32; lit = 1; break;
        case 0x2D: f = TMD_SORT_FT4_NL;  size = 32; break;
        case 0x30: f = SBC1_SORT_G3;     size = 20; lit = 1; with_scr = 1; break;
        case 0x31: f = TMD_SORT_G3_NL;   size = 24; break;
        case 0x34: f = SBC1_SORT_GT3;    size = 28; lit = 1; with_scr = 1; break;
        case 0x35: f = SBC1_SORT_GT3_NL; size = 36; with_scr = 1; break;
        case 0x38: f = TMD_SORT_G4;      size = 24; lit = 1; break;
        case 0x39: f = TMD_SORT_G4_NL;   size = 28; break;
        case 0x3C: f = TMD_SORT_GT4;     size = 36; lit = 1; break;
        case 0x3D: f = TMD_SORT_GT4_NL;  size = 44; break;
        default:                                       /* code inconnu : compté, sans avancer */
            count--;
            continue;
        }
        if (lit) {
            wr32(SP + 16, n); wr32(SP + 20, shift); wr32(SP + 24, ot);
            if (with_scr) wr32(SP + 28, scr);
            wr32(GS_PACKET_P, CALL4(f, prim, vert, norm, rd32(GS_PACKET_P)));
        } else {
            wr32(SP + 16, shift); wr32(SP + 20, ot);
            if (with_scr) wr32(SP + 24, scr);
            wr32(GS_PACKET_P, CALL4(f, prim, vert, rd32(GS_PACKET_P), n));
        }
        n = rd16(prim);
        count -= n;
        prim += n * size;
    }
    CALL0(POP_MATRIX);
    SP += 240;
}
static void sbc1_sort_obj_near_(void) { sbc1_sort_obj_near(A0, A1, A2, A3); }

/* ================================================================== triangles ombrés texturés (GT3) */

/* sommet de la face de subdivision (24 octets : +0 xyz, +8 UV, +12 couleur, +16 xy écran, +20 z écran) à partir
 * d'un sommet rendu par CLIP_TRIANGLE_GT */
static void subdiv_vertex(u32 d, u32 a) {
    copy_bytes(d, a, 8);
    wr32(d + 8, rd32(a + 32));
    copy_bytes(d + 12, a + 28, 4);
    copy_bytes(d + 16, a + 24, 4);
    wr32(d + 20, rd32(a + 16));
}

/* sommet n d'un POLY_GT3 / POLY_GT4 (v = p + 4 + 12 n : couleur, xy, UV) à partir d'un sommet découpé */
static void gt_vertex(u32 v, u32 a) {
    wr32(v + 4, rd32(a + 24));
    wr32(v, rd32(a + 28));
    wr16(v + 8, rd16(a + 32));
}

/* une face GT3 du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16..+26 normale, sommet x 3) ;
 * frame : cadre de 248 octets de sbc1_sort_gt3 ; rend la suite des paquets */
static u32 sort_gt3_one(u32 prim, u32 vert, u32 norm, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 120, clip = frame + 40;
    wr8(rgbc, 128); wr8(rgbc + 1, 128); wr8(rgbc + 2, 128); wr8(rgbc + 3, 0x34);
    u32 v0 = vert + rd16(prim + 18) * 8u, v1 = vert + rd16(prim + 22) * 8u, v2 = vert + rd16(prim + 26) * 8u;
    u32 n0 = norm + rd16(prim + 16) * 8u, n1 = norm + rd16(prim + 20) * 8u, n2 = norm + rd16(prim + 24) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(SBC1_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(SBC1_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
    else {
        if (face_outside(outcode(scr), outcode(scr + 4), outcode(scr + 8))) return out;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return out;            /* face de dos */
        u32 div = rd32(GS_DIV);
        if (div) {                                              /* subdivision de libgs */
            wr32(scr, div); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
            wr32(SP + 16, 1); wr32(SP + 20, shift); wr32(SP + 24, ot); wr32(SP + 28, scr);
            return CALL4(TMD_DIV_GT3, prim, vert, norm, out);
        }
        CALL1(SET_POLY_GT3, out);
        gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
        gte_load(6, rgbc);
        gte_command(GTE_NCCT);
        for (int i = 0; i < 3; i++) wr32(out + 4 + 12 * i, gte_read_data(20 + i));
        wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 12 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 24, rd16(prim + 8));
        wr8(out + 7, 0x34);
        wr16(out + 36, rd16(prim + 12));
        otz >>= shift & 31;
        ot_link(rd32(ot + 4) + (u32)otz * 4, out);
        return out + 40;
    }
    /* découpe par le plan proche : couleurs calculées d'abord (rangées dans scr) */
    gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
    gte_load(6, rgbc);
    gte_command(GTE_NCCT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(20 + i));
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12);
    wr32(SP + 24, scr); wr32(SP + 28, scr + 4); wr32(SP + 32, scr + 8); wr32(SP + 36, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_GT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            wr32(scr, rd32(GS_DIV)); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
            wr16(scr + 12, rd16(prim + 6)); wr16(scr + 14, rd16(prim + 10));
            copy_bytes(scr + 16, rgbc, 4);
            wr32(scr + 168, scr + 24); wr32(scr + 176, scr + 72); wr32(scr + 172, scr + 48);
            wr32(scr + 20, e);
            subdiv_vertex(scr + 24, rd32(clip + 4 * i));
            subdiv_vertex(scr + 48, rd32(clip + 4 * i + 4));
            subdiv_vertex(scr + 72, rd32(clip));
            out = CALLR2(0x800870C0u, SUBDIV_GT3_TOP, out, scr);
        }
        return out;
    }
    for (s32 i = 1; i < nv - 1;) {                              /* éventail : deux triangles par quadrilatère */
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            CALL1(SET_POLY_GT4, out);
            wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            gt_vertex(out + 4, a); gt_vertex(out + 16, b); gt_vertex(out + 28, c);
            gt_vertex(out + 40, rd32(clip + 4 * i + 8));
            wr8(out + 7, 0x3C);
            ot_link(e, out);
            out += 52; i += 2;
        } else {
            CALL1(SET_POLY_GT3, out);
            wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            gt_vertex(out + 4, a); gt_vertex(out + 16, b); gt_vertex(out + 28, c);
            wr8(out + 7, 0x34);
            ot_link(e, out);
            out += 40; i++;
        }
    }
    return out;
}

/* 0x800868BC : tri des triangles ombrés texturés éclairés d'un TMD (code 0x34) pour un objet proche : comme la
 * routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la couleur de
 * base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur place.
 * Rend la suite des paquets. */
static u32 sbc1_sort_gt3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 28) {
        out = sort_gt3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void sbc1_sort_gt3_(void) {
    V0 = sbc1_sort_gt3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

/* ================================================================== triangles texturés plats sans éclairage (FT3) */

/* sommet de la face de subdivision à partir d'un sommet découpé, avec la couleur rgb (4 octets) de la face */
static void subdiv_vertex_rgb(u32 d, u32 a, u32 rgb) {
    copy_bytes(d, a, 8);
    wr32(d + 8, rd32(a + 32));
    copy_bytes(d + 12, rgb, 4);
    copy_bytes(d + 16, a + 24, 4);
    wr32(d + 20, rd32(a + 16));
}

/* en-tête de la face de subdivision (scr) : profondeur, taille de l'écran, CLUT et page, couleur, entrée de la
 * table d'ordre, adresses des trois sommets (+24, +48, +72) */
static void subdiv_face(u32 scr, u32 prim, u32 rgbc, u32 e) {
    wr32(scr, rd32(GS_DIV)); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
    wr16(scr + 12, rd16(prim + 6)); wr16(scr + 14, rd16(prim + 10));
    copy_bytes(scr + 16, rgbc, 4);
    wr32(scr + 168, scr + 24); wr32(scr + 172, scr + 48); wr32(scr + 20, e); wr32(scr + 176, scr + 72);
}

/* une face FT3 sans éclairage du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16 r, g, +20..+24
 * sommets) ; frame : cadre de 264 octets de sbc1_sort_ft3_nl ; rend la suite des paquets */
static u32 sort_ft3_nl_one(u32 prim, u32 vert, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 112, sxy = frame + 120, sz = frame + 156, clip = frame + 32;
    wr8(rgbc, rd8(prim + 16));
    wr8(rgbc + 1, rd8(prim + 17));
    wr8(rgbc + 3, 0x24);
    wr8(rgbc + 2, rd8(prim + 17));                              /* (le bleu reprend le vert, comme à l'origine) */
    u32 v0 = vert + rd16(prim + 20) * 8u, v1 = vert + rd16(prim + 22) * 8u, v2 = vert + rd16(prim + 24) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    for (int i = 0; i < 3; i++) wr32(sz + 4 * i, gte_read_data(17 + i));
    if (otz < rds32(SBC1_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(SBC1_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
    else {
        if (face_outside(outcode(scr), outcode(scr + 4), outcode(scr + 8))) return out;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return out;            /* face de dos */
        otz >>= shift & 31;
        u32 e = rd32(ot + 4) + (u32)otz * 4;
        if (rd32(GS_DIV)) {                                     /* subdivision : les xy sont gardés dans le cadre */
            for (int i = 0; i < 3; i++) copy_bytes(sxy + 8 * i, scr + 4 * i, 4);
            subdiv_face(scr, prim, rgbc, e);
            for (int i = 0; i < 3; i++) {
                u32 d = scr + 24 + 24 * i, v = i == 0 ? v0 : i == 1 ? v1 : v2;
                copy_bytes(d, v, 8);
                wr32(d + 8, rd32(prim + 4 + 4 * i));        /* UV et CLUT / page */
                copy_bytes(d + 12, rgbc, 4);
                copy_bytes(d + 16, sxy + 8 * i, 4);
                wr32(d + 20, rd32(sz + 4 * i));
            }
            return CALLR2(0x80085000u, SUBDIV_FT3_TOP, out, scr);
        }
        CALL1(SET_POLY_FT3, out);
        copy_bytes(out + 4, rgbc, 4);
        wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 8 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 20, rd16(prim + 8));
        wr8(out + 7, 0x24);
        wr16(out + 28, rd16(prim + 12));
        ot_link(e, out);
        return out + 32;
    }
    /* découpe par le plan proche */
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12); wr32(SP + 24, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_FT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            subdiv_face(scr, prim, rgbc, e);
            subdiv_vertex_rgb(scr + 24, rd32(clip + 4 * i), rgbc);
            subdiv_vertex_rgb(scr + 48, rd32(clip + 4 * i + 4), rgbc);
            subdiv_vertex_rgb(scr + 72, rd32(clip), rgbc);
            out = CALLR2(0x800854F0u, SUBDIV_FT3_TOP, out, scr);
        }
        return out;
    }
    /* éventail : deux triangles par quadrilatère. Le code d'origine chaîne dans la table d'ordre l'adresse qui
     * suit chaque paquet (et non le paquet lui-même) : reproduit tel quel. */
    for (s32 i = 1; i < nv - 1;) {
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            u32 d = rd32(clip + 4 * i + 8);
            CALL1(SET_POLY_FT4, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            wr32(out + 8, rd32(a + 24));  wr16(out + 12, rd16(a + 32));
            wr32(out + 16, rd32(b + 24)); wr16(out + 20, rd16(b + 32));
            wr32(out + 24, rd32(c + 24)); wr16(out + 28, rd16(c + 32));
            wr32(out + 32, rd32(d + 24)); wr16(out + 36, rd16(d + 32));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x2C);
            out += 40; i += 2;
        } else {
            CALL1(SET_POLY_FT3, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            wr32(out + 8, rd32(a + 24));  wr16(out + 12, rd16(a + 32));
            wr32(out + 16, rd32(b + 24)); wr16(out + 20, rd16(b + 32));
            wr32(out + 24, rd32(c + 24)); wr16(out + 28, rd16(c + 32));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x24);
            out += 32; i++;
        }
        ot_link(e, out);
    }
    return out;
}

/* 0x80084C44 : tri des triangles texturés plats sans éclairage d'un TMD (code 0x25) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; rend la suite des paquets */
static u32 sbc1_sort_ft3_nl(u32 prim, u32 vert, u32 out, u32 n, u32 shift, u32 ot, u32 scr) {
    SP -= 264;
    u32 frame = SP;
    for (; n != 0; n--, prim += 28) out = sort_ft3_nl_one(prim, vert, out, shift, ot, scr, frame);
    SP += 264;
    return out;
}
static void sbc1_sort_ft3_nl_(void) {
    V0 = sbc1_sort_ft3_nl(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}

/* ================================================================== dôme du ciel */

#define GTE_RTPS  0x4A180001u      /* projette 1 sommet */
#define NO_XY     0x7FFF7FFFu      /* point non projeté (hors des limites du GTE) */

/* zone de travail du dôme (a1, dans le scratchpad) :
 *   +0    s32[16] xy à l'écran des points de l'anneau précédent
 *   +64   s16[16] u de chaque colonne (47 i), +128 s16[16] u & 127
 *   +192  état : +0 i, +4 anneau, +8 FLAG du GTE, +12 xy du point, +16 xy du point précédent, +20 xy du premier
 *         point de l'anneau, +24 xy du sommet du dôme, +28 numéro du point, +32/+36/+40 dernier POLY_F3 / F4 / FT4,
 *         +44 s16 v de l'anneau précédent, +46 s16 v de l'anneau, +48 entrée de la table d'ordre, +52 paquets */
enum { DS_I = 0, DS_RING = 4, DS_FLAG = 8, DS_CUR = 12, DS_PREV = 16, DS_FIRST = 20, DS_TOP = 24, DS_PT = 28,
       DS_F3 = 32, DS_F4 = 36, DS_FT4 = 40, DS_V0 = 44, DS_V1 = 46, DS_OT = 48, DS_PKT = 52 };

/* charge dans le GTE le point suivant du dôme (SVECTOR) */
static void dome_load_point(u32 st) {
    u32 pt = rd32(DOME_PTS) + rd32(st + DS_PT) * 8;
    gte_load(0, pt); gte_load(1, pt + 4);
}
/* réserve un paquet de size octets ; rend son adresse */
static u32 dome_alloc(u32 st, u32 size) {
    u32 p = rd32(st + DS_PKT);
    wr32(st + DS_PKT, p + size);
    return p;
}
/* en-tête d'un POLY_F3 (4 mots) ou POLY_F4 (5 mots) de la couleur du dôme */
static void dome_flat_header(u32 p, u8 len, u8 code) {
    wr32(p + 4, rd32(DOME_RGB));
    wr8(p + 3, len);
    wr8(p + 7, code);
}
/* page de texture du quadrilatère texturé d'après le u de sa colonne */
static u16 dome_tpage(u32 u) { return (u16)(((((s32)(s16)u >> 1) + 640) & 0x3C0) >> 6 | 0x80); }

/* quadrilatère texturé (POLY_FT4) d'une colonne du dôme : u0, du (largeur en u), sommets a..d */
static void dome_ft4(u32 st, u32 p, u32 tp_u, u8 u0, u8 u1, u32 a, u32 b, u32 c, u32 d) {
    wr8(p + 6, 128); wr8(p + 5, 128); wr8(p + 4, 128);
    wr16(p + 22, dome_tpage(tp_u));
    wr8(p + 28, u0); wr8(p + 12, u0);
    wr8(p + 21, rd8(st + DS_V0)); wr8(p + 13, rd8(st + DS_V0));
    wr8(p + 36, u1); wr8(p + 20, u1);
    wr8(p + 37, rd8(st + DS_V1)); wr8(p + 29, rd8(st + DS_V1));
    wr32(p + 8, a); wr32(p + 16, b); wr32(p + 24, c); wr32(p + 32, d);
    ot_link(rd32(st + DS_OT), p);
}

/* 0x800789BC : dôme du ciel autour de la caméra (rotation de la caméra seule) : un éventail de 16 triangles au
 * sommet, 2 anneaux de 16 quadrilatères unis (couleur DOME_RGB), puis 5 anneaux de quadrilatères texturés ; tout
 * dans la dernière entrée de la table d'ordre ot. w : zone de travail (voir plus haut) ; h > 0 : distance de
 * projection à prendre le temps du dessin. */
static void sbc1_draw_sky(u32 ot, u32 w, s32 h) {
    SP -= 80;
    u32 st = w + 192, col_u = w + 64, col_u7 = w + 128;
    s32 saved_h = 0;
    CALL0(PUSH_MATRIX);
    if (h > 0) { saved_h = (s32)CALL0(READ_GEOM_SCREEN); CALL1(GS_SET_PROJECTION, (u32)h); }
    for (int i = 0; i < 8; i++) wr32(SP + 16 + 4 * i, rd32(MAT_CAMERA + 4 * i));   /* matrice sans translation */
    wr32(SP + 44, 0); wr32(SP + 40, 0); wr32(SP + 36, 0);
    for (int i = 0; i < 3; i++) gte_write_ctrl(5 + i, rd32(SP + 36 + 4 * i));
    wr16(SP + 50, (u16)-4096); wr16(SP + 52, 0); wr16(SP + 48, 0);               /* sommet du dôme (0, -4096, 0) */
    gte_load(0, SP + 48); gte_load(1, SP + 52);
    gte_command(GTE_RTPS);
    wr32(st + DS_TOP, NO_XY);
    wr32(st + DS_OT, rd32(ot + 4) + (4u << (rd32(ot) & 31)) - 4);                /* dernière entrée */
    wr32(st + DS_PKT, rd32(GS_PACKET_P));
    wr32(st + DS_FLAG, gte_read_ctrl(31));
    if (rds32(st + DS_FLAG) >= 0) wr32(st + DS_TOP, gte_read_data(14));
    wr32(st + DS_PT, 0);

    /* anneau 0 : triangles entre le sommet et les 16 premiers points */
    for (s32 i = 0; i < 16; i++) {
        wr32(st + DS_I, (u32)i);
        dome_load_point(st);
        wr32(w + 4 * i, NO_XY);
        gte_command(GTE_RTPS);
        wr16(col_u + 2 * i, (u16)(47 * i));
        wr16(col_u7 + 2 * i, rd16(col_u + 2 * i) & 0x7f);
        wr32(st + DS_FLAG, gte_read_ctrl(31));
        if (rds32(st + DS_FLAG) >= 0) wr32(w + 4 * i, gte_read_data(14));
        if (i > 0 && rd32(st + DS_TOP) != NO_XY && rd32(w + 4 * i) != NO_XY && rd32(w + 4 * i - 4) != NO_XY) {
            u32 p = dome_alloc(st, 20);
            wr32(st + DS_F3, p);
            dome_flat_header(p, 4, 0x20);
            wr32(p + 8, rd32(st + DS_TOP)); wr32(p + 12, rd32(w + 4 * i)); wr32(p + 16, rd32(w + 4 * i - 4));
            ot_link(rd32(st + DS_OT), p);
        }
        wr32(st + DS_PT, rd32(st + DS_PT) + 1);
    }
    wr32(st + DS_I, 16);
    if (rd32(st + DS_TOP) != NO_XY && rd32(w) != NO_XY && rd32(w + 60) != NO_XY) {   /* triangle qui ferme */
        u32 p = dome_alloc(st, 20);
        wr32(st + DS_F3, p);
        wr32(p + 8, rd32(st + DS_TOP)); wr32(p + 12, rd32(w)); wr32(p + 16, rd32(w + 60));
        dome_flat_header(p, 4, 0x20);
        ot_link(rd32(st + DS_OT), p);
    }

    /* anneaux 1 et 2 : quadrilatères unis */
    for (s32 ring = 1; ring < 3; ring++) {
        wr32(st + DS_RING, (u32)ring);
        for (s32 i = 0; i < 16; i++) {
            wr32(st + DS_I, (u32)i);
            dome_load_point(st);
            wr32(st + DS_CUR, NO_XY);
            gte_command(GTE_RTPS);
            u32 p = rd32(st + DS_PKT);
            wr32(st + DS_F4, p);
            dome_flat_header(p, 5, 0x28);
            wr32(st + DS_FLAG, gte_read_ctrl(31));
            if (rds32(st + DS_FLAG) >= 0) wr32(st + DS_CUR, gte_read_data(14));
            if (i == 0) wr32(st + DS_FIRST, rd32(w));
            else {
                u32 cur = rd32(st + DS_CUR), prev = rd32(st + DS_PREV);
                if (cur != NO_XY && prev != NO_XY && rd32(w + 4 * i) != NO_XY && rd32(w + 4 * i - 4) != NO_XY) {
                    wr32(st + DS_PKT, p + 24);
                    wr32(p + 8, prev); wr32(p + 12, cur); wr32(p + 16, rd32(w + 4 * i - 4)); wr32(p + 20, rd32(w + 4 * i));
                    ot_link(rd32(st + DS_OT), p);
                }
                wr32(w + 4 * i - 4, prev);
            }
            wr32(st + DS_PREV, rd32(st + DS_CUR));
            wr32(st + DS_PT, rd32(st + DS_PT) + 1);
        }
        wr32(st + DS_I, 16);
        /* quadrilatère qui ferme l'anneau (le code d'origine y reprend le point 0 du nouvel anneau deux fois) */
        if (rd32(w + 60) != NO_XY && rd32(st + DS_FIRST) != NO_XY && rd32(st + DS_PREV) != NO_XY && rd32(w) != NO_XY) {
            u32 p = dome_alloc(st, 24);
            wr32(st + DS_F4, p);
            wr32(p + 8, rd32(w + 60)); wr32(p + 12, rd32(st + DS_FIRST));
            wr32(p + 16, rd32(st + DS_PREV)); wr32(p + 20, rd32(w));
            dome_flat_header(p, 5, 0x28);
            ot_link(rd32(st + DS_OT), p);
        }
        wr32(w + 60, rd32(st + DS_PREV));
    }

    /* anneaux 1 à 6 : quadrilatères texturés, v de 0 à 255 en 7 pas */
    wr16(st + DS_V0, 0);
    for (s32 ring = 1; ring < 7; ring++) {
        wr32(st + DS_RING, (u32)ring);
        wr16(st + DS_V1, (u16)((ring + 1) * 255 / 7));
        for (s32 i = 0; i < 16; i++) {
            wr32(st + DS_I, (u32)i);
            dome_load_point(st);
            u32 p = rd32(st + DS_PKT);
            wr32(st + DS_FT4, p);
            gte_command(GTE_RTPS);
            wr8(p + 3, 9); wr8(p + 7, 0x2C);
            wr16(p + 14, 0x7FF0);
            wr32(st + DS_CUR, NO_XY);
            wr32(st + DS_FLAG, gte_read_ctrl(31));
            if (rds32(st + DS_FLAG) >= 0) wr32(st + DS_CUR, gte_read_data(14));
            if (i == 0) wr32(st + DS_FIRST, rd32(w));
            else {
                u32 cur = rd32(st + DS_CUR), prev = rd32(st + DS_PREV);
                if (prev != NO_XY && cur != NO_XY && rd32(w + 4 * i - 4) != NO_XY && rd32(w + 4 * i) != NO_XY) {
                    wr32(st + DS_PKT, p + 40);
                    u8 u0 = rd8(col_u7 + 2 * i - 2);
                    u8 u1 = (u8)(u0 + rd8(col_u + 2 * i) - rd8(col_u + 2 * i - 2));
                    dome_ft4(st, p, rd16(col_u + 2 * i - 2), u0, u1, rd32(w + 4 * i - 4), rd32(w + 4 * i), prev, cur);
                }
                wr32(w + 4 * i - 4, prev);
            }
            wr32(st + DS_PREV, rd32(st + DS_CUR));
            wr32(st + DS_PT, rd32(st + DS_PT) + 1);
        }
        wr32(st + DS_I, 16);
        if (rd32(w + 60) != NO_XY && rd32(st + DS_FIRST) != NO_XY && rd32(st + DS_PREV) != NO_XY && rd32(w) != NO_XY) {
            u32 p = dome_alloc(st, 40);
            wr8(p + 3, 9);
            wr32(st + DS_FT4, p);
            wr8(p + 7, 0x2C);
            wr16(p + 14, 0x7FF0);
            u8 u0 = rd8(col_u7 + 30);
            dome_ft4(st, p, rd16(col_u + 30), u0, (u8)(u0 - 1 - rd8(col_u + 30)),
                     rd32(w + 60), rd32(st + DS_FIRST), rd32(st + DS_PREV), rd32(w));
        }
        wr32(w + 60, rd32(st + DS_PREV));
        wr16(st + DS_V0, rd16(st + DS_V1));
    }
    wr32(st + DS_RING, 7);
    wr32(GS_PACKET_P, rd32(st + DS_PKT));
    if (saved_h > 0) CALL1(GS_SET_PROJECTION, (u32)saved_h);
    CALL0(POP_MATRIX);
    SP += 80;
}
static void sbc1_draw_sky_(void) { sbc1_draw_sky(A0, A1, (s32)A2); }

/* ================================================================== tableau des résultats */

/* état du tableau (a3) */
enum { RB_STATE = 0,    /* s32 : étape (0..11, -1 : fini) */
       RB_INFO = 4,     /* u32 : description de la course (+0 s32 manche, +4 s32 genre 0/1, +12 riders de 168 octets) */
       RB_PLAYER = 8,   /* s32 : rider du joueur */
       RB_ROW = 16,     /* s32 : ligne choisie */
       RB_SCROLL = 20,  /* s32 : défilement visé (1025 et plus : à recalculer) */
       RB_SCROLL0 = 24, /* s32 : défilement de départ */
       RB_ANIM_N = 28, RB_ANIM = 32,     /* s32 : durée et compte à rebours du défilement */
       RB_TIMER = 36, RB_TIMER_N = 40,   /* s32 : compte à rebours de l'étape et sa durée */
       RB_FADE = 44, RB_FADE_N = 48 };   /* s32 : compte à rebours et durée du bandeau */

/* rider du rang i : fiche de 168 octets (+6 nom selon le genre, +18 octet : deuxième ligne, +40 deuxième ligne) */
static u32 rb_rider(u32 info, u32 r) { return info + r * 168; }
static u32 rb_kind(u32 info) { return rd32(info + 4); }

/* fenêtre de menu (draw_window) : fond col, luminosité k */
static u32 rb_window(u32 ot, u32 p, s32 x, s32 y, s32 w, s32 h, u32 col, u32 k) {
    wr32(SP + 16, (u32)w); wr32(SP + 20, (u32)h); wr32(SP + 24, 2); wr32(SP + 28, col); wr32(SP + 32, k);
    wr32(SP + 36, 0);
    return CALL4(DRAW_WINDOW, ot, p, (u32)x, (u32)y);
}
/* sprite d'une description d'image (u, v, l, h, CLUT, page) puis sa page de texture */
static u32 rb_sprite(u32 ot, u32 p, s32 x, s32 y, u32 img, u32 shade) {
    wr32(SP + 16, img); wr32(SP + 20, shade & 0xff);
    p = CALL4(SPRITE_ADD, ot, p, (u32)x, (u32)y);
    return CALL3(TPAGE_ADD, ot, p, rd16(img + 8));
}

/* bandeau du genre de course (POLY_FT4 semi-transparent centré, luminosité k) */
static u32 rb_banner(u32 ot, u32 q, u32 d, s32 x, s32 y, u8 k) {
    wr8(q + 3, 9); wr8(q + 7, 0x2C);
    u16 w = rd16(d + 2), h = rd16(d + 4);
    u16 x0 = (u16)(x - (rds16(d + 2) / 2 - 160)), y0 = (u16)(y + 80);
    wr16(q + 10, y0); wr16(q + 8, x0);
    wr16(q + 18, y0); wr16(q + 16, (u16)(w + x0));
    wr16(q + 24, x0); wr16(q + 26, (u16)(h + y0));
    wr16(q + 32, (u16)(w + x0)); wr16(q + 34, (u16)(h + y0));
    u8 u = rd8(d), v = rd8(d + 1), u1 = (u8)(u + rd8(d + 2) - 1), v1 = (u8)(v + rd8(d + 4) - 1);
    wr8(q + 12, u); wr8(q + 13, v); wr8(q + 20, u1); wr8(q + 21, v);
    wr8(q + 28, u); wr8(q + 29, v1); wr8(q + 36, u1); wr8(q + 37, v1);
    wr16(q + 14, rd16(d + 6)); wr16(q + 22, rd16(d + 8));
    wr8(q + 6, k); wr8(q + 5, k); wr8(q + 4, k);
    wr8(q + 7, rd8(q + 7) | 2);
    ot_link(ot, q);
    return q + 40;
}

/* quotient a * b / c en arithmétique 32 bits du jeu */
static s32 rb_muldiv(u32 a, u32 b, s32 c) { return (s32)(a * b) / c; }

/* 0x80081A4C : tableau des résultats de la course (8 lignes défilantes, en-têtes, bandeau) et ses étapes :
 * réagit aux boutons (pad : 0x840 valider, 0x1000 / 0x4000 haut / bas), anime l'entrée et la sortie (glissement,
 * luminosité, colonne du total), annonce la place du joueur. ot : entrée de la table d'ordre ; p : primitives ;
 * st : état (voir plus haut) ; order : u32[8] rider à chaque rang, puis u32[8] rang de chaque rider ; x, y : coin.
 * Rend l'adresse qui suit les primitives. */
static u32 sbc1_results_board(u32 ot, u32 p, u32 pad, u32 st, u32 order, s32 x, s32 y) {
    SP -= 400;
    u32 f = SP;
    u32 rowy = f + 40, rgb = f + 72, imgs = f + 80, banners = f + 200, font = f + 224, grey = f + 232, colx = f + 240;
    s32 timer = -1, anim = -1, target = 0, bright = 128, slide = 0, narrow = 0, blink = 0, spacing;
    copy_bytes(imgs, RB_IMGS, 120);
    copy_bytes(banners, RB_BANNERS, 20);
    copy_bytes(font, RB_FONT, 8);
    copy_bytes(grey, RB_GREY, 4);
    copy_bytes(colx, RB_COLX, 28);

    /* hauteur des lignes : 20, plus la place de deux lignes de texte (repliées pendant les étapes 8 à 11) */
    s32 state = rds32(st + RB_STATE);
    if (state == 8)
        spacing = rb_muldiv((u32)(rds16(FONT_TEXT_H) * 2 + 6), rd32(st + RB_TIMER), rds32(st + RB_TIMER_N));
    else if (state > 8 && state < 12) spacing = 0;
    else spacing = rds16(FONT_TEXT_H) * 2 + 6;
    s32 total = 0;
    for (u32 i = 0; i < 8; i++) {
        wr32(rowy + 4 * i, (u32)total);
        u32 info = rd32(st + RB_INFO);
        total += 20;
        if (rd8(rb_rider(info + rb_kind(info) * 68, rd32(order + 4 * i)) + 18)) total += spacing;
    }
    total -= 180;
    s32 last = -1;                                            /* première ligne qui dépasse le bas */
    for (s32 i = 7; i >= 0; i--) if (total < rds32(rowy + 4 * (u32)i)) last = i;
    if (rds32(st + RB_SCROLL) > 1024) {                       /* défilement à recalculer */
        s32 cur = rds32(rowy + 4 * rd32(st + RB_ROW));
        if (cur < 160) { wr32(st + RB_ROW, 0); wr32(st + RB_SCROLL, rd32(rowy)); }
        else {
            u32 i = 0;
            while (i < 8 && cur - rds32(rowy + 4 * i) >= 140) i++;
            wr32(st + RB_ROW, i); wr32(st + RB_SCROLL, rd32(rowy + 4 * i));
        }
        if (rd32(st + RB_STATE) == 0) wr32(st + RB_SCROLL0, rd32(st + RB_SCROLL));
    }

    s32 next = state;
    if ((u32)state < 12) {
        s32 t = rds32(st + RB_TIMER);
        switch (state) {                                      /* boutons et fin des étapes */
        case 0: case 7:
            if (pad & 0x840) {
                CALL2(PLAY_SFX, 5, 128);
                if (rd32(st + RB_STATE) == 0) { next = 5; timer = 25; }
                else { next = 8; timer = 15; anim = 15; target = rds32(rowy); }
            } else if (rds32(st + RB_ANIM) < 3) {
                if ((pad & 0x1000) && rds32(st + RB_ROW) > 0) {
                    CALL2(PLAY_SFX, 1, 128);
                    anim = 12;
                    s32 row = rds32(st + RB_ROW) - 1;
                    wr32(st + RB_ROW, (u32)row); target = rds32(rowy + 4 * (u32)row);
                } else if ((pad & 0x4000) && rds32(st + RB_ROW) < last) {
                    CALL2(PLAY_SFX, 1, 128);
                    anim = 12;
                    s32 row = rds32(st + RB_ROW) + 1;
                    wr32(st + RB_ROW, (u32)row); target = rds32(rowy + 4 * (u32)row);
                }
            }
            break;
        case 1:
            if (t == 0 || (t < 50 && (pad & 0x840))) {
                next = 3; timer = 25; target = 4096; anim = 60;
                wr32(st + RB_FADE, 76);
            }
            break;
        case 2: case 3:
            if (t == 0) { next = 0; timer = 0; }
            break;
        case 4: case 6:                                       /* fin de l'entrée : annonce de la place */
            if (t == 0) {
                next = state == 4 ? 0 : 7; timer = 0;
                CALL1(VOICE_QUEUE, rd32(order + 32 + 4 * rd32(st + RB_PLAYER)) + 17);
            }
            break;
        case 5: case 11:
            if (t == 0) { next = -1; timer = 0; }
            break;
        case 8:
            if (t == 0) { next = 9; timer = 17; }
            break;
        case 9:
            if (t == 0) {
                next = 10; timer = 0;
                u32 place = rd32(order + 32 + 4 * rd32(st + RB_PLAYER));
                if (place == 0) CALL1(VOICE_QUEUE, 25);
                else if (place == 7) CALL1(VOICE_QUEUE, 31);
                CALL1(VOICE_QUEUE, 32);
            }
            break;
        case 10:
            if (pad & 0x840) { CALL2(PLAY_SFX, 5, 128); next = 11; timer = 25; }
            break;
        }
        s32 tn = rds32(st + RB_TIMER_N);
        t = rds32(st + RB_TIMER);
        switch (state) {                                      /* animation de l'étape */
        case 0: case 7: blink = 128; break;
        case 1: bright = 0; break;
        case 2: case 3: bright = (s32)((u32)(tn - t) << 7) / tn; break;
        case 4: case 6: slide = rb_muldiv((u32)t * (u32)t, 320, (s32)((u32)tn * (u32)tn)); break;
        case 5: slide = rb_muldiv((u32)(tn - t + 1) * (u32)(tn - t + 1), 320, (s32)((u32)tn * (u32)tn)); break;
        case 9: narrow = 100 - rb_muldiv((u32)t * (u32)t, 100, (s32)((u32)tn * (u32)tn)); break;
        case 10: narrow = 100; blink = 128; break;
        case 11:
            narrow = 100;
            slide = rb_muldiv((u32)(tn - t + 1) * (u32)(tn - t + 1), 320, (s32)((u32)tn * (u32)tn));
            break;
        }
    }

    /* bandeau du genre de course, en fondu */
    s32 fade = rds32(st + RB_FADE);
    if (fade > 0) {
        s32 rest = rds32(st + RB_FADE_N) - fade, k;
        if (rest < 25) k = rest * 128 / 25;
        else if (fade < 25) k = fade * 128 / 25;
        else k = 128;
        p = rb_banner(ot, p, banners + rb_kind(rd32(st + RB_INFO)) * 10, x, y, (u8)k);
    }

    /* en-têtes : titre, genre, manche */
    u32 info = rd32(st + RB_INFO);
    s32 sx = x + 16 + slide;
    p = rb_sprite(ot, p, sx, y + 16, imgs, (u32)bright);
    p = rb_window(ot, p, sx, y + 16, rds16(imgs + 2), rds16(imgs + 4), grey, (u32)bright);
    s32 sx2 = x + 16 - slide;
    p = rb_sprite(ot, p, sx2, y + 39, imgs + 10 + rb_kind(info) * 10, (u32)bright);
    p = rb_window(ot, p, sx2, y + 39, rds16(imgs + 12), rds16(imgs + 14), grey, (u32)bright);
    s32 sx3 = slide + x + 176;
    p = rb_sprite(ot, p, sx3, y + 16, imgs + 100, (u32)bright);
    wr8(rgb + 2, (u8)bright); wr8(rgb + 1, (u8)bright); wr8(rgb, (u8)bright);
    wr32(SP + 16, (u32)(slide + x + 228)); wr32(SP + 20, (u32)(y + 16));
    wr32(SP + 24, rd32(rd32(st + RB_INFO)) + 1); wr32(SP + 28, rgb);
    p = CALL4(NUMBER_ADD, ot, p, font, FONT_CLUT2);
    s32 digits = rds32(rd32(st + RB_INFO)) < 9 ? 8 : 16;
    p = rb_window(ot, p, sx3, y + 16, rds16(imgs + 102) + digits + 4, rds16(imgs + 104), grey, (u32)bright);
    if (blink) {                                              /* invite qui clignote */
        s32 t = (s32)(rd16(ANIM_TICK) & 0x1f) - 16;
        if (t < 0) t = -t;
        blink = t * 9 + 48;
        p = rb_sprite(ot, p, x + 208, y + 43, imgs + 110, (u32)blink);
    }

    /* titres des colonnes (les deux dernières remplacées par le total quand la colonne se replie) */
    for (u32 i = 0; i < 5; i++)
        if (i < 3 || narrow == 0)
            p = rb_sprite(ot, p, rds32(colx + 4 * i) + slide + 16 + x, y + 64, imgs + 30 + 10 * i, (u32)bright);
    p = rb_sprite(ot, p, rds32(colx + 20) + slide + 16 + x - narrow, y + 64, imgs + 80, (u32)bright);
    p = rb_window(ot, p, x + 16 + slide, y + 62, 288 - narrow, 16, grey, (u32)bright);
    if (narrow) {
        p = rb_sprite(ot, p, rds32(colx + 24) + slide + 16 + x - narrow, y + 64, imgs + 90, 128);
        p = rb_window(ot, p, slide + x + 328 - narrow, y + 62, 64, 16, grey, (u32)bright);
    }

    /* position du défilement */
    s32 a = rds32(st + RB_ANIM), pos;
    s32 to = rds32(st + RB_SCROLL), from = rds32(st + RB_SCROLL0), an = rds32(st + RB_ANIM_N);
    if (a < 0) pos = to;
    else if (rds32(st + RB_STATE) == 8) pos = to - (s32)((u32)(to - from) * (u32)a) / an;
    else if (rds32(st + RB_STATE) == 5 || rds32(st + RB_STATE) == 11) pos = to;
    else pos = to - (s32)((u32)(to - from) * ((u32)a * (u32)a)) / (s32)((u32)an * (u32)an);

    /* lignes des riders (glissant alternativement à gauche et à droite) */
    for (u32 i = 0; i < 8; i++) {
        if (82 - pos > 256) break;
        u32 r = rd32(order + 4 * i);
        if (pos < 20) {
            slide = -slide;
            wr32(SP + 16, i); wr32(SP + 20, rd32(st + RB_INFO) + 12 + r * 168); wr32(SP + 24, r);
            wr32(SP + 28, (u32)narrow);
            p = CALL4(SBC1_DRAW_RESULT_ROW, ot, p, (u32)(x + slide), (u32)(y + 82 - pos + 2));
            s32 cr = (s32)(i * 64) / 7 + 64, cg = (s32)((7 - i) * 128) / 7 + 32;   /* dégradé selon le rang */
            wr8(rgb + 2, 24); wr8(rgb, (u8)cr); wr8(rgb + 1, (u8)cg);
            if (rd32(order + 4 * i) == rd32(st + RB_PLAYER)) {                    /* ligne du joueur : pulsation */
                s32 t = (s32)(~(u32)rd16(ANIM_TICK) & 0x1f), v;
                v = (192 - (cr & 0xff)) * t; if (v < 0) v += 31; wr8(rgb, (u8)(cr + (v >> 5)));
                v = (192 - (cg & 0xff)) * t; if (v < 0) v += 31; wr8(rgb + 1, (u8)(cg + (v >> 5)));
                v = t * 168; if (v < 0) v += 31; wr8(rgb + 2, (u8)((v >> 5) + 24));
            }
            s32 ry = y + 82 - pos;
            p = rb_window(ot, p, slide + x + 16, ry, 288 - narrow, 16, rgb, 128);
            if (narrow > 0) p = rb_window(ot, p, slide + x + 328 - narrow, ry, 64, 16, rgb, 128);
        }
        pos -= 20;
        info = rd32(st + RB_INFO);
        u32 rider = rb_rider(info + rb_kind(info) * 68, r);
        if (rd8(rider + 18)) {                                /* deux lignes de texte sous la ligne */
            s32 lh = rds16(FONT_TEXT_H);
            s32 ty = pos - spacing + lh * 2 + 6;
            if (ty < 20 && lh < spacing) {
                wr32(SP + 16, (u32)(slide + x + 16)); wr32(SP + 20, (u32)(y + 82 - ty));
                wr32(SP + 24, rider + 12 + 6); wr32(SP + 28, FONT_RGB); wr32(SP + 32, 0);
                p = CALL4(TEXT_ADD, ot, p, FONT_TEXT, FONT_CLUT);
            }
            ty -= rds16(FONT_TEXT_H);
            if (ty < 20 && spacing > 0) {
                wr32(SP + 16, (u32)(slide + x + 16)); wr32(SP + 20, (u32)(y + 82 - ty));
                wr32(SP + 24, rider + 12 + 40); wr32(SP + 28, FONT_RGB); wr32(SP + 32, 0);
                p = CALL4(TEXT_ADD, ot, p, FONT_TEXT, FONT_CLUT);
            }
            pos -= spacing;
        }
    }

    /* comptes à rebours et passage à l'étape suivante */
    if (rds32(st + RB_ANIM) > 0) wr32(st + RB_ANIM, rd32(st + RB_ANIM) - 1);
    if (rds32(st + RB_TIMER) > 0) wr32(st + RB_TIMER, rd32(st + RB_TIMER) - 1);
    if (rds32(st + RB_FADE) > 0) wr32(st + RB_FADE, rd32(st + RB_FADE) - 1);
    if (timer >= 0) { wr32(st + RB_TIMER, (u32)timer); wr32(st + RB_TIMER_N, (u32)timer); }
    if (anim >= 0) {
        wr32(st + RB_ANIM, (u32)anim); wr32(st + RB_ANIM_N, (u32)anim);
        u32 old = rd32(st + RB_SCROLL);
        wr32(st + RB_SCROLL, (u32)target); wr32(st + RB_SCROLL0, old);
    }
    wr32(st + RB_STATE, (u32)next);
    SP += 400;
    return p;
}
static void sbc1_results_board_(void) {
    V0 = sbc1_results_board(A0, A1, A2, A3, game_arg(4), (s32)game_arg(5), (s32)game_arg(6));
}

const GameFn game_sbc1_g3[] = {
    { 0x800831F0, 422, 0x0C315EE2, sbc1_draw_result_row_, "sbc1_draw_result_row", OUT_V0, 2146 },
    { 0x80083F4C, 693, 0x765B7B4B, sbc1_sort_obj_near_,   "sbc1_sort_obj_near",   0,      10096 },
    { 0x800868BC, 708, 0x58340F40, sbc1_sort_gt3_,        "sbc1_sort_gt3",        OUT_V0, 6932 },
    { 0x80084C44, 713, 0x06DFCD50, sbc1_sort_ft3_nl_,     "sbc1_sort_ft3_nl",     OUT_V0, 5429 },
    { 0x800789BC, 761, 0xBBD9F30F, sbc1_draw_sky_,        "sbc1_draw_sky",        0,      12629 },
    { 0x80081A4C, 1513, 0x3C2C060A, sbc1_results_board_,  "sbc1_results_board",   OUT_V0, 3959 },
    { 0 } };
