/* Overlay FREE.BIN (descente libre, chargé à la même adresse que SBC1) : tableau de bord (sprites de l'interface,
 * chiffres, score), animations à l'écran (ouverture, bannière, valeur notée, annonces), flocons de neige, fantôme de
 * la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). Mêmes fonctions qu'en SBC1 et SBC2 (sbc2_d.c), aux
 * adresses près. */
#include "../game.h"

/* ------------------------------------------------------------------ variables */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre (GsOUT_PACKET_P) */
#define HUD_SPRT        0x800A2F98u   /* u32 : modèles de SPRT de l'interface (20 octets chacun) */
#define HUD_MODE        0x800A2F9Cu   /* u32 : modèles de DR_MODE de l'interface (12 octets chacun) */
#define DIGIT_SPRT      0x800A2FA0u   /* u32 : SPRT des chiffres (u du chiffre 0 ; u += chiffre * largeur) */
#define DIGIT_MODE      0x800A2FA4u   /* u32 : DR_MODE des chiffres */
#define DIGIT_DIM       0x800A2FA8u   /* u32 : s16[] : pas entre deux chiffres de chaque sprite… */
#define SNOW_N          0x800A3D80u   /* s32 : nombre de flocons */
#define SNOW_POINTS     0x800A3F98u   /* u32 : flocons (12 octets : s16 x, y, z ; +8 position à l'écran de l'image
                                         précédente, 0x7FFF7FFF : aucune) */
#define CDDA_TICK       0x80058100u   /* u16 (exe) : avance de 2 à chaque image de l'animation d'ouverture */
#define FONTS           0x800A3DC8u   /* polices de 52 octets : +0 SPRT d'un glyphe, +20 DR_MODE, +32 s16 pas */
#define HUD_FONT        0x800A3FB8u   /* s32 : police du tableau de bord (indice dans FONTS) */
#define FREE_COURSE     0x800A3FECu   /* u32 : description de la course (+20 s16 : numéro de piste) */
#define GHOST_TABLE     0x8009E170u   /* 8 octets par piste : deux pointeurs (données du fantôme) */
#define GHOST_RUNS      0x8009E1F0u   /* u16 : nombre de descentes lancées */
#define GHOST_DATA_A    0x800A3A58u   /* u32 : premier pointeur du fantôme de la piste */
#define GHOST_DATA_B    0x800A3A5Cu   /* u32 : second pointeur */
#define GHOST_POS_A     0x800A3A60u   /* u32 : remis à zéro au départ */
#define GHOST_POS_B     0x800A3A64u   /* u32 : remis à zéro au départ */
#define GHOST_MODE      0x800A3A68u   /* s16 : mode du fantôme (0 : seul ; 1 ou -1 à deux joueurs) */
#define S_BANNER_IMG    0x800976C8u   /* 2 x 10 octets : images de la bannière (u, v, largeur, hauteur, CLUT,
                                         page) */
#define S_BANNER_IMG2   0x800976DCu   /* 20 octets copiés à la suite (pas affichés) */
#define INTRO_IMG       0x80098000u   /* image de 10 octets de l'animation d'ouverture */
#define VALUE_IMGS      0x800976F0u   /* 7 x 10 octets : image de chaque niveau de valeur */
#define VALUE_TIMES     0x80097738u   /* 7 x 3 s16 : durées des trois phases de chaque niveau */
#define VALUE_LEVEL     0x8009A7D4u   /* s32 : niveau de la valeur affichée (0 : nulle, 1 à 5 : < 600, 700, 800,
                                         900, au-delà ; 6 : négative) */
#define VALUE_SHOWN     0x8009A7D8u   /* s32 : valeur affichée */
#define ANN_IMGS        0x80097780u   /* 6 x 10 octets : images de l'annonce (mot, sous-titre, figures…) */
#define ANN_IMGS2       0x800977BCu   /* 3 x 10 octets : images choisies par FREE_GAUGE_ARG (annonce 13) */
#define ANN_BOUNCE      0x800977DCu   /* s16[4] : images des rebonds */
#define ANN_WAVE        0x8009A7BCu   /* s16[11] : ondulation des bandes, images 5 à 15 */
#define ANN_BOUNCE_N    0x800A2FE8u   /* s16 : rebonds restants (3 au départ) */
#define ANN_BOUNCE_T    0x800A2FECu   /* s16 : image du prochain rebond */
#define FREE_GAUGE_ARG  0x800A4138u   /* s32 : image de l'annonce 13 (dans ANN_IMGS2) */
#define S_PTS           0x800976B8u   /* "pts" */

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define FREE_ADD_SPRT       0x80095148u   /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define FREE_ADD_MODE       0x800951CCu   /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define FREE_FONT_ADD_MODE  0x800940D8u   /* free_font_add_mode */
#define FREE_PRINT          0x800942E4u   /* écrit un texte (entrée de table d'ordre, police, texte, x, y, 0) */
#define FREE_DRAW_TIME_TEXT 0x80078944u   /* temps en texte (écran, x, y, ms) */
#define FREE_DRAW_NUMBER    0x80077DBCu   /* free_draw_number */

/* ------------------------------------------------------------------ fonctions de l'exe */
#define PUSH_MATRIX     0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX      0x8001FF4Cu   /* PopMatrix() */
#define GET_GRAPH_TYPE  0x800297A0u   /* GetGraphType (libgpu) */
#define RSIN            0x8001F6ACu   /* rsin(angle) (4096 = un tour, résultat sur 4096) */
#define RCOS            0x8001F778u   /* rcos(angle) */
#define SPRITE_ADD      0x800129C0u   /* sprite_add (prims.c) : (ot, p, x, y, image, gris) ; renvoie la suite */
#define TPAGE_ADD       0x80012BDCu   /* tpage_add (prims.c) : (ot, p, page) ; renvoie la suite */
#define CDDA_PLAY       0x800171B4u   /* joue une plage du CD (plage, mode) */
#define PLAY_SFX        0x80015BFCu   /* sfx_play(n, volume) : bruitage */
#define DRAW_IMAGE_EXE  0x8001DEECu   /* dessin d'une image de l'exe (ot, p, dx, dy ; 2 mots de pile) ; renvoie la suite */
#define FREE_DRAW_INTRO_TEXT 0x8008D2D0u /* dessin de l'overlay (ot, p, dx, dy ; 4 mots de pile) ; renvoie la suite */
#define FREE_SPRITE_ROT 0x8007C984u   /* free_sprite_rot */
#define FREE_DRAW_POINTS 0x8007CD5Cu  /* points de la valeur (e, p, x, y ; valeur, x limite) ; renvoie la suite */
#define FREE_VALUE_FX_A 0x8007CFB0u   /* effet des niveaux 3 et 4 (e, p, valeur, temps) ; renvoie la suite */
#define SPRITE_SKEW3    0x800136C4u   /* sprite_skew3_add (main_h.c) : (ot, p, pente, x ; y, image) */
#define FREE_ANNOUNCE_SUB 0x8007E0BCu /* second élément de l'annonce (e, p, y, image ; x) ; renvoie la suite */
#define FREE_VALUE_FX_B 0x8007D348u   /* effet du niveau 5 (e, p, valeur, temps) ; renvoie la suite */

/* entrée 3 de la table d'ordre du GsOT ot (celle de l'interface) */
static u32 hud_entry(u32 ot) { return rd32(ot + 4) + 12; }
static u32 hud_sprt(int i) { return rd32(HUD_SPRT) + 20 * i; }
static u32 hud_mode(int i) { return rd32(HUD_MODE) + 12 * i; }

/* affiche le sprite i de l'interface puis son mode i */
static void hud_draw(u32 e, int i) {
    CALL2(FREE_ADD_SPRT, e, hud_sprt(i));
    CALL2(FREE_ADD_MODE, e, hud_mode(i));
}
/* même chose après avoir placé le sprite en (x, y) */
static void hud_draw_at(u32 e, int i, u32 x, u32 y) {
    u32 s = hud_sprt(i);
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    hud_draw(e, i);
}

/* ================================================================== éléments de l'interface */

/* 0x80076DDC : panneau du mode de jeu ; kind 0 : le fond (sprites 9, 5, 6, 7) puis le sprite 10 à sa place ;
 * 2, 3, 4 : un sprite (11, 10, 12) posé en (x, y) ; 5 : sprites 9, 14, 15 l'un sous l'autre ; sinon le sprite 9 */
static void free_hud_draw_panel(u32 ot, u32 x, u32 y, u32 kind) {
    SP -= 40;
    u32 e = hud_entry(ot);
    if (kind == 0) {
        hud_draw(e, 9); hud_draw(e, 5); hud_draw(e, 6); hud_draw(e, 7);
    }
    switch (kind) {
    case 0: hud_draw(e, 10); break;
    case 2: hud_draw_at(e, 11, x, y); break;
    case 3: hud_draw_at(e, 10, x, y); break;
    case 4: hud_draw_at(e, 12, x, y); break;
    case 5:
        hud_draw_at(e, 9, x, y);
        hud_draw_at(e, 14, x, y + 16);
        hud_draw_at(e, 15, x, y + 32);
        break;
    default: hud_draw_at(e, 9, x, y); break;
    }
    SP += 40;
}

/* 0x80077074 : sprites 3 et 4, puis un sprite selon le genre (2 : 6 ; < 0 ou >= 3 : 7 ; sinon 5) affiché en
 * (60, -90) le temps de le copier, puis le sprite 8 */
static void free_hud_draw_kind(u32 ot, s32 kind) {
    SP -= 40;
    u32 e = hud_entry(ot);
    hud_draw(e, 3);
    hud_draw(e, 4);
    int i = kind == 2 ? 6 : (kind < 0 || kind >= 3) ? 7 : 5;
    u32 s = hud_sprt(i);
    s16 x = rds16(s + 8), y = rds16(s + 10);
    wr16(s + 8, 60); wr16(s + 10, (u16)-90);
    CALL2(FREE_ADD_SPRT, e, s);
    CALL2(FREE_ADD_MODE, e, hud_mode(i));
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    hud_draw(e, 8);
    SP += 40;
}

/* ================================================================== chiffres */

/* 0x800940D8 : copie le DR_MODE de la police font à GS_PACKET_P et le chaîne en tête de l'entrée e */
static void free_font_add_mode(u32 e, u32 font) {
    u32 m = FONTS + 52 * font + 20, p = rd32(GS_PACKET_P);
    for (int k = 0; k < 3; k++) wr32(p + 4 * k, rd32(m + 4 * k));
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(e) & 0x00ffffffu));
    wr32(GS_PACKET_P, p + 12);
    wr32(e, (rd32(e) & 0xff000000u) | (p & 0x00ffffffu));
}

/* découpe value (valeur absolue) en chiffres, poids faible d'abord, au plus width ; au moins un chiffre (0) ; les
 * places restantes jusqu'à width reçoivent pad */
static void split_digits(s16 *d, s32 value, s32 width, s16 pad) {
    s32 n = value < 0 ? (s32)(0u - (u32)value) : value;
    s32 i = 0;
    while (n > 0 && i < width) { d[i++] = (s16)(n % 10); n /= 10; }
    if (i == 0) { i = 1; d[0] = 0; }
    for (; i < width; i++) d[i] = pad;
}

/* affiche les width chiffres de d (poids fort d'abord) avec le sprite spr placé en (x, y) : chaque chiffre décale u
 * de chiffre * largeur ; une place vide (< 0) avance aussi quand blank >= 0. Renvoie le nombre de places occupées */
static u32 draw_digits(u32 e, u32 spr, u32 x, u32 y, const s16 *d, s32 width, s32 blank, s32 step) {
    u32 count = 0;
    wr16(spr + 8, (u16)x); wr16(spr + 10, (u16)y);
    for (s32 i = width - 1; i >= 0; i--) {
        s16 c = d[i];
        if (c >= 0) {
            u8 u = rd8(spr + 12);
            wr8(spr + 12, (u8)(u + rds16(spr + 16) * c));
            CALL2(FREE_ADD_SPRT, e, spr);
            wr8(spr + 12, u);
        } else if (blank < 0) continue;
        wr16(spr + 8, (u16)(rd16(spr + 8) + step));
        count++;
    }
    return count;
}

/* nombre complet : découpe puis affiche */
static u32 draw_number(u32 e, u32 spr, u32 x, u32 y, s32 value, s32 width, s16 pad, s32 blank, s32 step) {
    s16 d[32];
    split_digits(d, value, width, pad);
    return draw_digits(e, spr, x, y, d, width, blank, step);
}

/* 0x80077DBC : nombre écrit avec la 2e rangée de glyphes de la police du tableau de bord (v décalé d'une hauteur),
 * en (x, y), sur width places (5e argument ; < 0 : 16 places, sans avancer sur les places vides) ; les places au-delà
 * des chiffres reçoivent pad (6e argument : < 0 = vide). Renvoie le nombre de places occupées */
static u32 free_draw_number(u32 e, s32 value, u32 x, u32 y) {
    s32 width = (s32)game_arg(4);
    s16 pad = (s16)game_arg(5);
    SP -= 88;
    u32 spr = FONTS + 52 * rd32(HUD_FONT);
    u8 v = rd8(spr + 13);
    wr8(spr + 13, (u8)(v + rd8(spr + 18)));
    s32 step = rds16(spr + 32);
    s32 blank = width;
    if (width < 0) { blank = -1; width = 16; pad = -1; }
    u32 count = draw_number(e, spr, x, y, value, width, pad, blank, step);
    CALL2(FREE_FONT_ADD_MODE, e, rd32(HUD_FONT));
    wr8(spr + 13, v);
    SP += 88;
    return count;
}

/* 0x80078AB4 : score en 6 chiffres (6e sprite des chiffres) suivi des deux glyphes de l'unité (7e sprite, glyphes 0
 * et 1) ; le DR_MODE des chiffres est ajouté si le 5e argument est non nul */
static void free_hud_draw_score(u32 ot, u32 x, u32 y, s32 value) {
    u32 with_mode = game_arg(4);
    SP -= 88;
    u32 e = hud_entry(ot), digits = rd32(DIGIT_SPRT);
    s32 step = rds16(rd32(DIGIT_DIM) + 20);
    draw_number(e, digits + 100, x, y, value, 6, -1, 6, step);
    x += (u32)(6 * step);
    draw_number(e, digits + 120, x, y, 0, 1, -1, 1, step);
    draw_number(e, digits + 120, x + step, y, 1, 1, -1, 1, step);
    if (with_mode) CALL2(FREE_ADD_MODE, e, rd32(DIGIT_MODE) + 60);
    SP += 88;
}

/* 0x80078ED0 : deux temps l'un sous l'autre (y et y + 9 : t1, 5e argument), puis un nombre de points (6e argument,
 * 5 places) suivi de « pts » en y + 18 */
static void free_hud_records(u32 ot, u32 x, u32 y, u32 t1) {
    u32 t2 = game_arg(4), points = game_arg(5);
    SP -= 64;
    u32 txt = SP + 24;
    wr32(txt, rd32(S_PTS));                          /* copie du texte sur la pile */
    u32 e = hud_entry(ot);
    CALL4(FREE_DRAW_TIME_TEXT, ot, x, y, t1);
    CALL4(FREE_DRAW_TIME_TEXT, ot, x, y + 9, t2);
    wr32(SP + 16, 5);
    wr32(SP + 20, (u32)-1);
    CALL4(FREE_DRAW_NUMBER, e, points, x, y + 18);
    wr32(SP + 16, y + 18);
    wr32(SP + 20, 0);
    CALL4(FREE_PRINT, hud_entry(ot), rd32(HUD_FONT), txt, x + 40);
    SP += 64;
}

/* ================================================================== sprites */

/* 0x8007C984 : sprite tourné et mis à l'échelle (POLY_FT4, 10 mots en p) centré en (cx, cy) dans l'entrée e ; img
 * (5e argument) : u8 u, u8 v, s16 largeur, s16 hauteur, u16 CLUT, u16 page ; scale (6e) : 4096 = 1 ; angle (7e) :
 * 4096 = un tour. Renvoie la primitive suivante */
/* (a / 4096) mis à l'échelle (4096 = 1) */
static s32 rot_scale(s32 a, s32 scale) { return (s32)((u32)(a >> 12) * (u32)scale) >> 12; }
static u32 free_sprite_rot(u32 e, u32 p, s32 cx, s32 cy) {
    u32 img = game_arg(4);
    s32 scale = (s32)game_arg(5), angle = (s32)game_arg(6);
    SP -= 56;
    wr8(p + 3, 9);
    wr8(p + 7, 0x2C);
    s32 w = rds16(img + 2), h = rds16(img + 4);
    s32 xl = -w / 2, xr = (w + 1) / 2, yt = -h / 2, yb = (h + 1) / 2;
    if (angle != 0) {
        s32 sn = (s32)CALL1(RSIN, (u32)angle), cs = (s32)CALL1(RCOS, (u32)angle);
        /* coins : (x, y) tourné = (cos x - sin y, sin x + cos y), puis mis à l'échelle */
        s32 cx_l = (s32)((u32)cs * (u32)xl), sx_l = (s32)((u32)sn * (u32)xl);
        s32 cx_r = (s32)((u32)cs * (u32)xr), sx_r = (s32)((u32)sn * (u32)xr);
        s32 sy_t = (s32)((u32)sn * (u32)yt), cy_t = (s32)((u32)cs * (u32)yt);
        s32 sy_b = (s32)((u32)sn * (u32)yb), cy_b = (s32)((u32)cs * (u32)yb);
        wr16(p + 8,  (u16)(rot_scale((s32)((u32)cx_l - (u32)sy_t), scale) + cx));
        wr16(p + 10, (u16)(rot_scale((s32)((u32)sx_l + (u32)cy_t), scale) + cy));
        wr16(p + 16, (u16)(rot_scale((s32)((u32)cx_r - (u32)sy_t), scale) + cx));
        wr16(p + 18, (u16)(rot_scale((s32)((u32)sx_r + (u32)cy_t), scale) + cy));
        wr16(p + 24, (u16)(rot_scale((s32)((u32)cx_l - (u32)sy_b), scale) + cx));
        wr16(p + 26, (u16)(rot_scale((s32)((u32)sx_l + (u32)cy_b), scale) + cy));
        wr16(p + 32, (u16)(rot_scale((s32)((u32)cx_r - (u32)sy_b), scale) + cx));
        wr16(p + 34, (u16)(rot_scale((s32)((u32)sx_r + (u32)cy_b), scale) + cy));
    } else {
        u16 x0 = (u16)(((s32)((u32)xl * (u32)scale) >> 12) + cx);
        u16 x1 = (u16)(((s32)((u32)xr * (u32)scale) >> 12) + cx);
        u16 y0 = (u16)(((s32)((u32)yt * (u32)scale) >> 12) + cy);
        u16 y1 = (u16)(((s32)((u32)yb * (u32)scale) >> 12) + cy);
        wr16(p + 8, x0);  wr16(p + 24, x0);
        wr16(p + 16, x1); wr16(p + 32, x1);
        wr16(p + 10, y0); wr16(p + 18, y0);
        wr16(p + 26, y1); wr16(p + 34, y1);
    }
    /* coordonnées de texture : u, u + largeur, v, v + hauteur (un texel de moins quand le sprite est agrandi) */
    u8 u0 = rd8(img), v0 = rd8(img + 1);
    u8 u1 = (u8)(u0 + rd8(img + 2)), v1 = (u8)(v0 + rd8(img + 4));
    wr8(p + 12, u0); wr8(p + 28, u0);
    wr8(p + 20, u1); wr8(p + 36, u1);
    wr8(p + 13, v0); wr8(p + 21, v0);
    wr8(p + 29, v1); wr8(p + 37, v1);
    if (scale > 4096) {
        wr8(p + 20, (u8)(u1 - 1)); wr8(p + 36, (u8)(u1 - 1));
        wr8(p + 29, (u8)(v1 - 1)); wr8(p + 37, (u8)(v1 - 1));
    }
    wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128);
    wr16(p + 22, rd16(img + 8));
    wr16(p + 14, rd16(img + 6));
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(e) & 0x00ffffffu));
    wr32(e, (rd32(e) & 0xff000000u) | (p & 0x00ffffffu));
    SP += 56;
    return p + 40;
}

/* 0x8007BE08 : bannière en deux images (l'une sous l'autre, 52 points plus bas) qui entre par la droite pendant les
 * 10 premières images du compteur *cnt, reste, puis sort par la gauche de 31 à 39 ; *cnt passe alors à -1 (fini) ;
 * *cnt avance d'une image sauf si hold. Renvoie la primitive suivante */
static u32 free_draw_banner(u32 ot, u32 p, u32 cnt, u32 hold) {
    SP -= 104;
    u32 img = SP + 24;
    for (int k = 0; k < 20; k++) wr8(img + k, rd8(S_BANNER_IMG + k));     /* images copiées sur la pile */
    for (int k = 0; k < 20; k++) wr8(img + 24 + k, rd8(S_BANNER_IMG2 + k));
    s32 t = rds32(cnt);
    if (t >= 0) {
        s32 x = -50;
        if (t < 10) x = 2 * (10 - t) * (10 - t) - 50;
        else if (t >= 31) {
            if (t < 40) x = -50 - 2 * (t - 30) * (t - 30);
            else wr32(cnt, (u32)-1);
        }
        if (t < 40)
            for (int k = 0; k < 2; k++) {
                u32 im = img + 10 * k;
                wr32(SP + 16, im);
                wr32(SP + 20, 128);
                p = CALL4(SPRITE_ADD, ot, p, (u32)(x + 52 * k), (u32)(-32 - rds16(im + 4) / 2));
                p = CALL3(TPAGE_ADD, ot, p, rd16(im + 8));
            }
        t = rds32(cnt);
        if (t >= 0 && hold == 0) wr32(cnt, (u32)(t + 1));
    }
    SP += 104;
    return p;
}

/* 0x8008D004 : animation d'ouverture de la descente (compteur *cnt, en images) : à 0, la musique (plage 16) ; jusqu'à
 * 15, une image qui rétrécit jusqu'à sa taille ; à 240, un bruitage, puis deux dessins (overlay et exe) qui arrivent
 * en glissant et rebondissent ; à 253 c'est fini (*cnt = -2). *cnt avance sauf si hold. Renvoie la primitive
 * suivante */
static u32 free_draw_intro(u32 e, u32 p, u32 cnt, u32 hold) {
    SP -= 88;
    u32 img = SP + 32;
    for (int k = 0; k < 10; k++) wr8(img + k, rd8(INTRO_IMG + k));        /* image copiée sur la pile */
    s32 t = rds32(cnt), dx = 0, dy = 0;
    int done = 0;
    if (t == 0) CALL2(CDDA_PLAY, 16, 1);
    if (t < 0) { SP += 88; return p; }
    s32 s = t - 240;
    if (s == 0) CALL2(PLAY_SFX, 15, 200);
    if (s >= 0) {
        if (s < 9) {                                  /* glissement */
            s32 k = 9 - s;
            dx = (s32)(0u - (u32)(k << 8)) / 10;
            dy = (s32)(0u - (u32)(k * 240)) / 10;
        } else if (s < 12) {                          /* rebond */
            dx = dy = 2 * ((1 - (s - 9)) * (1 - (s - 9)) - 4);
        } else if (s == 12) {
            dx = dy = -2;
        } else {
            done = 1;
            hold = 1;
        }
        if (rds32(cnt) >= 0) {
            wr32(SP + 16, (u32)-160);
            wr32(SP + 20, (u32)-128);
            wr32(SP + 24, (u32)-1);
            wr32(SP + 28, rd16(CDDA_TICK));
            p = CALL4(FREE_DRAW_INTRO_TEXT, e, p, (u32)dx, (u32)dy);
            wr32(SP + 16, (u32)-160);
            wr32(SP + 20, (u32)-128);
            p = CALL4(DRAW_IMAGE_EXE, e, p, (u32)dx, (u32)dy);
        }
    }
    t = rds32(cnt);
    wr32(SP + 16, img);
    wr32(SP + 24, 0);
    if (t < 15) {                                     /* image qui rétrécit */
        wr32(SP + 20, (u32)((15 - t) * 368 + 4096));
        p = CALL4(FREE_SPRITE_ROT, e, p, 0, (u32)(-(13 - t) * (13 - t) - 28));
    } else {
        wr32(SP + 20, 4096);
        p = CALL4(FREE_SPRITE_ROT, e, p, 0, (u32)-32);
    }
    if (done) wr32(cnt, (u32)-2);
    else if (hold == 0) {
        wr32(cnt, rd32(cnt) + 1);
        wr16(CDDA_TICK, (u16)(rd16(CDDA_TICK) + 2));
    }
    SP += 88;
    return p;
}

/* ================================================================== valeur notée */

/* sprite tourné (free_sprite_rot) avec ses trois arguments de pile */
static u32 rot_add(u32 e, u32 p, s32 x, s32 y, u32 img, s32 scale, s32 angle) {
    wr32(SP + 16, img);
    wr32(SP + 20, (u32)scale);
    wr32(SP + 24, (u32)angle);
    return CALL4(FREE_SPRITE_ROT, e, p, (u32)x, (u32)y);
}
/* points de la valeur v en (x, -32) */
static u32 points_add(u32 e, u32 p, s32 x, u32 v) {
    wr32(SP + 16, v);
    wr32(SP + 20, (u32)-104);
    return CALL4(FREE_DRAW_POINTS, e, p, (u32)x, (u32)-32);
}

/* 0x8007C020 : affichage d'une valeur notée (figure, saut) en trois phases selon le compteur *cnt (images) : au
 * départ (*cnt = 0), value fixe le niveau, donc l'image et les durées ; phase 1 : l'image arrive (zoom, rotation,
 * chute selon le niveau) avec les points ; phase 2 : elle reste ; phase 3 : elle sort par le côté ; puis *cnt = -1.
 * *cnt avance sauf si hold (5e argument). Renvoie la primitive suivante */
static u32 free_draw_value(u32 e, u32 p, s32 value, u32 cnt) {
    u32 hold = game_arg(4);
    SP -= 184;
    u32 imgs = SP + 32, times = SP + 104;
    for (int k = 0; k < 70; k++) wr8(imgs + k, rd8(VALUE_IMGS + k));     /* tables copiées sur la pile */
    for (int k = 0; k < 42; k++) wr8(times + k, rd8(VALUE_TIMES + k));
    s32 t = rds32(cnt);
    if (t < 0) { SP += 184; return p; }
    if (t == 0) {
        wr32(VALUE_SHOWN, (u32)value);
        s32 lv;
        if (value < 0) lv = 6;
        else if (value == 0) lv = 0;
        else if (value < 600) lv = 1;
        else if (value < 700) lv = 2;
        else if (value < 800) lv = 3;
        else if (value < 900) lv = 4;
        else lv = 5;
        wr32(VALUE_LEVEL, (u32)lv);
    }
#define IMG()  (imgs + 10 * rd32(VALUE_LEVEL))
#define DUR(i) rds16(times + 6 * rd32(VALUE_LEVEL) + 2 * (i))
    s32 lv = rds32(VALUE_LEVEL), d0 = DUR(0);
    if (t < d0) {                                     /* phase 1 : arrivée */
        switch (lv) {
        case 0:                                       /* zoom avant puis léger retour */
            p = rot_add(e, p, 0, -40, IMG(), t < 5 ? t << 11 : (8 - t) * 8192 / 3 + 4096, 0);
            break;
        case 1: case 2: {                             /* points qui glissent, image qui grandit en tombant */
            s32 k = d0 - t;
            p = points_add(e, p, k * k, rd32(VALUE_SHOWN));
            s32 d = DUR(0), f = d - t - 4;
            p = rot_add(e, p, 0, -f * f - 24, IMG(), (t << 12) / d, 0);
            break;
        }
        case 3: case 4: {                             /* effet, image qui grandit en tournant */
            p = CALL4(FREE_VALUE_FX_A, e, p, rd32(VALUE_SHOWN), (u32)t);
            s32 d = DUR(0);
            p = rot_add(e, p, 0, -40, IMG(), (t << 12) / d, (d - t) * 386);
            break;
        }
        case 5: {                                     /* effet, image qui rétrécit en tombant */
            p = CALL4(FREE_VALUE_FX_B, e, p, rd32(VALUE_SHOWN), (u32)t);
            s32 d = DUR(0), f = d - t - 2;
            p = rot_add(e, p, 0, -f * f - 36, IMG(), (d - t) * 368 + 4096, 0);
            break;
        }
        case 6: {                                     /* valeur négative : points et image qui descendent */
            s32 k = d0 - t;
            p = points_add(e, p, k * k, 0u - rd32(VALUE_SHOWN));
            s32 d = DUR(0) - 1;
            p = rot_add(e, p, 0, t * t - d * d - 40, IMG(), 4096, 0);
            break;
        }
        }
    } else {
        s32 s = t - d0;
        if (lv >= 1 && lv <= 5) {
            s32 d1 = DUR(1);
            if (s < d1) {                             /* phase 2 : image et points en place */
                p = rot_add(e, p, 0, -40, imgs + 10 * lv, 4096, 0);
                p = points_add(e, p, 0, rd32(VALUE_SHOWN));
            } else if ((s -= d1) < DUR(2)) {          /* phase 3 : sortie (image à droite, points à gauche) */
                s32 x = s * s;
                p = rot_add(e, p, x, -40, imgs + 10 * lv, 4096, 0);
                p = points_add(e, p, -x, rd32(VALUE_SHOWN));
            } else wr32(cnt, (u32)-1);
        } else if (lv == 0) {
            s32 d1 = rds16(times + 2);
            if (s < d1) p = rot_add(e, p, 0, -40, imgs, 4096, 0);
            else if ((s -= d1) < rds16(times + 4)) p = rot_add(e, p, s * s, -40, imgs, 4096, 0);
            else wr32(cnt, (u32)-1);
        } else if (lv == 6) {
            s32 d1 = rds16(times + 36 + 2);
            if (s < d1) {                             /* l'image rebondit, les points restent */
                p = rot_add(e, p, 0, s < 8 ? (s - 3) * (s - 3) - 56 : -40, imgs + 60, 4096, 0);
                p = points_add(e, p, 0, 0u - rd32(VALUE_SHOWN));
            } else {
                s32 d2 = rds16(times + 36 + 4);
                s -= d1;
                if (s < d2) p = points_add(e, p, -s * s, 0u - rd32(VALUE_SHOWN));
                if (s < 30) p = rot_add(e, p, 0, s * s - 40, IMG(), 4096, 0);    /* l'image tombe */
                else wr32(cnt, (u32)-1);
            }
        }
    }
#undef IMG
#undef DUR
    t = rds32(cnt);
    if (t >= 0 && hold == 0) wr32(cnt, (u32)(t + 1));
    SP += 184;
    return p;
}

/* ================================================================== annonces */

/* image en trois bandes penchées (sprite_skew3_add) */
static u32 skew_add(u32 e, u32 p, s32 step, s32 x, s32 y, u32 img) {
    wr32(SP + 16, (u32)y);
    wr32(SP + 20, img);
    return CALL4(SPRITE_SKEW3, e, p, (u32)step, (u32)x);
}
/* position x d'une bande qui glisse : k images avant (ou après) sa place, -63 */
static s32 slide_x(s32 k) { return (s32)((u32)k * 223u) / 5 - 63; }
/* second élément de l'annonce, en x (au moins -31) */
static u32 sub_add(u32 e, u32 p, u32 img, s32 x) {
    wr32(SP + 16, (u32)(x < -31 ? -31 : x));
    return CALL4(FREE_ANNOUNCE_SUB, e, p, (u32)-32, img);
}

/* 0x8007D77C : annonce animée (compteur *cnt, en images) : kind / 4 choisit le mot (1 : la 2e image, sinon la 1re ;
 * 2 : on saute l'arrivée), kind % 4 la suite : 0 le mot repart ; 1 une image tombe en grandissant (annonce 13 :
 * image FREE_GAUGE_ARG) ; 2 une image tombe et rebondit trois fois en poussant le mot ; 3 une seconde bande arrive. Le
 * mot arrive en glissant (5 images), ondule (11), reste (20). *cnt = -1 à la fin ; il avance sauf si hold (5e
 * argument). Renvoie la primitive suivante */
static u32 free_draw_announce(u32 e, u32 p, s32 kind, u32 cnt) {
    u32 hold = game_arg(4);
    SP -= 176;
    u32 imgs = SP + 32, imgs2 = SP + 96, bounce = SP + 128;
    for (int k = 0; k < 60; k++) wr8(imgs + k, rd8(ANN_IMGS + k));        /* tables copiées sur la pile */
    for (int k = 0; k < 30; k++) wr8(imgs2 + k, rd8(ANN_IMGS2 + k));
    for (int k = 0; k < 8; k++) wr8(bounce + k, rd8(ANN_BOUNCE + k));
    s32 t = rds32(cnt);
    if (t < 0) { SP += 176; return p; }
    if (t == 0) {
        wr16(ANN_BOUNCE_N, 3);
        wr16(ANN_BOUNCE_T, rd16(bounce + 6));
    }
    s32 q = kind / 4, r = kind % 4;
    u32 word = imgs + (q == 1 ? 10 : 0);
    if (t == 0 && q == 2) { t = 36; wr32(cnt, 36); }
    int end = 0;
    if (t < 5) p = skew_add(e, p, 6, slide_x(5 - t), -47, word);                /* le mot arrive */
    else if ((t -= 5) < 11) p = skew_add(e, p, rds16(ANN_WAVE + 2 * t), -63, -47, word);  /* ondule */
    else if ((t -= 11) < 20) p = skew_add(e, p, 0, -63, -47, word);             /* reste */
    else {
        t -= 20;
        switch (r) {
        case 0:                                       /* le mot repart */
            if (t < 5) p = skew_add(e, p, 6, slide_x(-t), -47, word);
            else end = 1;
            break;
        case 1:
            if (t < 17) {                             /* une image tombe en grandissant */
                if (t < 5 && q != 2) p = skew_add(e, p, 6, slide_x(-t), -47, word);
                s32 f = 12 - t;
                u32 img = kind == 13 ? imgs2 + 10 * rd32(FREE_GAUGE_ARG) : imgs + 20;
                p = rot_add(e, p, 0, 3 * -(f * f) / 4 - 5, img, (t << 12) / 17, 0);
            } else if ((t -= 17) < 193) {
                if (kind != 13) p = skew_add(e, p, 0, -63, -44, imgs + 20);
                else {
                    u32 img = imgs2 + 10 * rd32(FREE_GAUGE_ARG);
                    p = skew_add(e, p, 0, -rds16(img + 2) / 2, -44, img);
                }
            } else end = 1;
            break;
        case 2:
            if (t < 11) {                             /* une image tombe */
                s32 sq = t * t;
                p = skew_add(e, p, 0, -63, sq - 144, imgs + 30);
                if (q != 2) p = sub_add(e, p, word, sq - 100);
            } else if ((t -= 11) < 34) {              /* et rebondit */
                s32 k = t - rds16(ANN_BOUNCE_T) + 1, h = rds16(bounce + 2 * rds16(ANN_BOUNCE_N));
                s32 y = k * k - h * h;
                p = skew_add(e, p, 0, -63, y - 44, imgs + 30);
                if (q < 2) p = sub_add(e, p, word, y);
                if (y >= 0) {                         /* au sol : rebond suivant */
                    u16 n = (u16)(rd16(ANN_BOUNCE_N) - 1);
                    wr16(ANN_BOUNCE_N, n);
                    wr16(ANN_BOUNCE_T, (u16)(rd16(bounce + 2 * (s32)(s16)n) + t));
                }
            } else if ((t -= 34) < 165) p = skew_add(e, p, 0, -63, -44, imgs + 30);
            else end = 1;
            break;
        case 3:                                       /* une seconde bande arrive, le mot repart */
            if (t < 5) {
                p = skew_add(e, p, 6, slide_x(5 - t), -44, imgs + 40);
                if (q != 2) p = skew_add(e, p, 6, slide_x(-t), -47, word);
            } else if ((t -= 5) < 11) {
                p = skew_add(e, p, rds16(ANN_WAVE + 2 * t), -63, -44, imgs + 40);
                if (q != 2) p = skew_add(e, p, 6, slide_x(-(t + 5)), -47, word);
            } else if ((t -= 11) < 194) p = skew_add(e, p, 0, -63, -44, imgs + 40);
            else end = 1;
            break;
        default:
            end = 1;
            break;
        }
    }
    if (end) wr32(cnt, (u32)-1);
    t = rds32(cnt);
    if (t >= 0 && hold == 0) wr32(cnt, (u32)(t + 1));
    SP += 176;
    return p;
}

/* ================================================================== particules */

/* 0x8007A6E4 : flocons de neige : chaque flocon (SNOW_POINTS) est déplacé de -8 x (vx, vy, vz) (et descendu de 200
 * si still est nul), projeté, et tracé en ligne dégradée (LINE_G2 semi-transparente, du noir à un gris qui dépend
 * de la profondeur) depuis sa position à l'écran de l'image précédente ; still (7e argument) : le flocon reprend sa
 * place après le tracé. w (6e argument) : zone de travail (+0 indice, +4 position à l'écran, +8 profondeur, +12
 * drapeaux du GTE, +16 DR_TPAGE modèle, +24 ligne, +28 DR_TPAGE, +32 entrée, +36 décalage de la profondeur, +40
 * vitesse, +56 prochaine primitive) */
/* déplace le flocon pt de sign x 8 x (vitesse de w) */
static void snow_move(u32 pt, u32 w, s32 sign) {
    for (int k = 0; k < 3; k++)
        wr16(pt + 2 * k, (u16)(rd16(pt + 2 * k) + (u32)sign * (rd32(w + 40 + 4 * k) << 3)));
}
static void link_prim(u32 e, u32 prim) {
    wr32(prim, (rd32(prim) & 0xff000000u) | (rd32(e) & 0x00ffffffu));
    wr32(e, (rd32(e) & 0xff000000u) | (prim & 0x00ffffffu));
}
static void free_draw_snow(u32 ot, u32 vx, u32 vy, u32 vz) {
    u32 w = game_arg(5), still = game_arg(6);
    SP -= 80;
    CALL0(PUSH_MATRIX);
    /* translation nulle (le code d'origine copie GS_WSMATRIX dans son cadre et met sa translation à zéro) */
    gte_write_ctrl(5, 0); gte_write_ctrl(6, 0); gte_write_ctrl(7, 0);
    wr32(w + 40, vx); wr32(w + 44, vy); wr32(w + 48, vz);
    wr32(w + 36, 12 - rd32(ot));
    wr32(w + 56, rd32(GS_PACKET_P));
    wr8(w + 19, 1);
    u32 tpage = (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2) ? 0xE1000820u : 0xE1000220u;
    u32 pts = rd32(SNOW_POINTS);
    wr32(w + 20, tpage);
    wr32(w, 0);
    for (; rds32(w) < rds32(SNOW_N); wr32(w, rd32(w) + 1)) {
        u32 pt = pts + 12 * rd32(w);
        snow_move(pt, w, -1);
        if (!still) wr16(pt + 2, (u16)(rd16(pt + 2) + 200));
        gte_write_data(0, (((u32)(s32)rds16(pt + 2) << 12) & 0xffff0000u) | ((u32)(rds16(pt) >> 4) & 0xffffu));
        gte_write_data(1, (u32)(rds16(pt + 4) >> 4));
        wr32(w + 24, rd32(w + 56));
        gte_command(0x4A180001);                      /* RTPS */
        u32 line = rd32(w + 24);
        wr8(line + 3, 4);
        wr8(line + 7, 0x52);                          /* LINE_G2 semi-transparente */
        wr8(line + 6, 0); wr8(line + 5, 0); wr8(line + 4, 0);
        wr32(w + 12, gte_read_ctrl(31));
        if (rds32(w + 12) < 0) wr32(pt + 8, 0x7FFF7FFFu);    /* hors de l'écran */
        else {
            wr32(w + 4, gte_read_data(14));
            s32 dxs = rds16(pt + 8) - rds16(w + 4), dys = rds16(pt + 10) - rds16(w + 6);
            if (rd32(pt + 8) != 0x7FFF7FFFu && (dxs < 0 ? -dxs : dxs) < 128 && (dys < 0 ? -dys : dys) < 128) {
                wr32(w + 8, (u32)((s32)gte_read_data(19) >> 2));
                wr32(w + 56, rd32(w + 56) + 20);
                wr32(line + 8, rd32(pt + 8));
                wr32(line + 16, rd32(w + 4));
                u8 c = (u8)~(u32)(rds32(w + 8) >> 2);
                wr8(line + 14, c); wr8(line + 13, c); wr8(line + 12, c);
                u32 tp = rd32(w + 56);
                wr32(w + 56, tp + 8);
                wr32(w + 28, tp);
                wr32(tp, rd32(w + 16));
                wr32(tp + 4, rd32(w + 20));
                wr32(w + 32, rd32(ot + 4) + ((u32)(rds32(w + 8) >> (rd32(w + 36) & 31)) << 2));
                link_prim(rd32(w + 32), rd32(w + 24));
                link_prim(rd32(w + 32), rd32(w + 28));
            }
            if (!still) wr32(pt + 8, rd32(w + 4));
        }
        if (still) snow_move(pt, w, 1);              /* le flocon reprend sa place */
    }
    wr32(GS_PACKET_P, rd32(w + 56));
    CALL0(POP_MATRIX);
    SP += 80;
}

/* ================================================================== course */

/* 0x80081CD0 : prépare le fantôme de la course (mode : 0 seul, 1 ou -1 à deux joueurs) : pointeurs de la piste,
 * positions remises à zéro, une descente de plus */
static void free_set_ghost(u32 mode) {
    u32 track = (u32)(s32)rds16(rd32(FREE_COURSE) + 20);
    wr32(GHOST_POS_A, 0);
    wr32(GHOST_POS_B, 0);
    wr16(GHOST_MODE, (u16)mode);
    wr16(GHOST_RUNS, (u16)(rd16(GHOST_RUNS) + 1));
    wr32(GHOST_DATA_B, rd32(GHOST_TABLE + 8 * track + 4));
    wr32(GHOST_DATA_A, rd32(GHOST_TABLE + 8 * track));
}

static void free_hud_draw_panel_(void) { free_hud_draw_panel(A0, A1, A2, A3); }
static void free_hud_draw_kind_(void)  { free_hud_draw_kind(A0, (s32)A1); }
static void free_font_add_mode_(void)  { free_font_add_mode(A0, A1); }
static void free_draw_number_(void)    { V0 = free_draw_number(A0, (s32)A1, A2, A3); }
static void free_hud_records_(void)    { free_hud_records(A0, A1, A2, A3); }
static void free_hud_draw_score_(void) { free_hud_draw_score(A0, A1, A2, (s32)A3); }
static void free_sprite_rot_(void)     { V0 = free_sprite_rot(A0, A1, (s32)A2, (s32)A3); }
static void free_draw_banner_(void)    { V0 = free_draw_banner(A0, A1, A2, A3); }
static void free_draw_intro_(void)     { V0 = free_draw_intro(A0, A1, A2, A3); }
static void free_draw_value_(void)     { V0 = free_draw_value(A0, A1, (s32)A2, A3); }
static void free_draw_announce_(void)  { V0 = free_draw_announce(A0, A1, (s32)A2, A3); }
static void free_draw_snow_(void)      { free_draw_snow(A0, A1, A2, A3); }
static void free_set_ghost_(void)      { free_set_ghost(A0); }

const GameFn game_free_d[] = {
    { 0x80076DDC, 166, 0xC589E52C, free_hud_draw_panel_, "free_hud_draw_panel", 0,      386 },
    { 0x80077074,  86, 0x670D218C, free_hud_draw_kind_,  "free_hud_draw_kind",  0,      326 },
    { 0x800940D8,  39, 0x89F5CCBF, free_font_add_mode_,  "free_font_add_mode",  0,      39 },
    { 0x80077DBC, 123, 0x927707A4, free_draw_number_,    "free_draw_number",    OUT_V0, 414 },
    { 0x80078ED0,  60, 0x2CFECAA2, free_hud_records_,    "free_hud_records",    0,      2256 },
    { 0x80078AB4, 263, 0x3206306C, free_hud_draw_score_, "free_hud_draw_score", 0,      382 },
    { 0x8007C984, 246, 0x846E0653, free_sprite_rot_,     "free_sprite_rot",     OUT_V0, 127 },
    { 0x8007BE08, 134, 0x523F2ECE, free_draw_banner_,    "free_draw_banner",    OUT_V0, 72 },
    { 0x8008D004, 179, 0x910F3AD4, free_draw_intro_,     "free_draw_intro",     OUT_V0, 47 },
    { 0x8007C020, 601, 0x883C2D3D, free_draw_value_,     "free_draw_value",     OUT_V0, 300 },
    { 0x8007D77C, 592, 0x2BC62F50, free_draw_announce_,  "free_draw_announce",  OUT_V0, 125 },
    { 0x8007A6E4, 278, 0x634503DC, free_draw_snow_,      "free_draw_snow",      0,      32600 },
    { 0x80081CD0,  29, 0x3812D0EF, free_set_ghost_,      "free_set_ghost",      0,      29 },
    { 0 } };
