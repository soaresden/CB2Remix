/* Généré par tools/copies.py depuis free_d.c (overlay FREE -> HP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay HP.BIN (descente libre, chargé à la même adresse que SBC1) : tableau de bord (sprites de l'interface,
 * chiffres, score), animations à l'écran (ouverture, bannière, valeur notée, annonces), flocons de neige, fantôme de
 * la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). Mêmes fonctions qu'en SBC1 et SBC2 (sbc2_d.c), aux
 * adresses près. */
#include "../game.h"
#define CDDA_TICK       0x80058100u   /* u16 (exe) : avance de 2 à chaque image de l'animation d'ouverture */
#define HP_COURSE     0x8009BE9Cu   /* u32 : description de la course (+20 s16 : numéro de piste) */
#define GHOST_TABLE     0x800997A8u   /* 8 octets par piste : deux pointeurs (données du fantôme) */
#define GHOST_RUNS      0x80099828u   /* u16 : nombre de descentes lancées */
#define GHOST_DATA_A    0x8009B910u   /* u32 : premier pointeur du fantôme de la piste */
#define GHOST_DATA_B    0x8009B914u   /* u32 : second pointeur */
#define GHOST_POS_A     0x8009B918u   /* u32 : remis à zéro au départ */
#define GHOST_POS_B     0x8009B91Cu   /* u32 : remis à zéro au départ */
#define GHOST_MODE      0x8009B920u   /* s16 : mode du fantôme (0 : seul ; 1 ou -1 à deux joueurs) */
#define S_BANNER_IMG    0x80092E60u   /* 2 x 10 octets : images de la bannière (u, v, largeur, hauteur, CLUT,
                                         page) */
#define S_BANNER_IMG2   0x80092E74u   /* 20 octets copiés à la suite (pas affichés) */
#define INTRO_IMG       0x80093474u   /* image de 10 octets de l'animation d'ouverture */
#define SPRITE_ADD      0x800129C0u   /* sprite_add (prims.c) : (ot, p, x, y, image, gris) ; renvoie la suite */
#define TPAGE_ADD       0x80012BDCu   /* tpage_add (prims.c) : (ot, p, page) ; renvoie la suite */
#define CDDA_PLAY       0x800171B4u   /* joue une plage du CD (plage, mode) */
#define PLAY_SFX        0x80015BFCu   /* sfx_play(n, volume) : bruitage */
#define DRAW_IMAGE_EXE  0x8001DEECu   /* dessin d'une image de l'exe (ot, p, dx, dy ; 2 mots de pile) ; renvoie la suite */
#define HP_DRAW_INTRO_TEXT 0x800878D8u /* dessin de l'overlay (ot, p, dx, dy ; 4 mots de pile) ; renvoie la suite */
#define HP_SPRITE_ROT 0x8007BAC8u   /* hp_sprite_rot */

/* 0x8007AF4C : bannière en deux images (l'une sous l'autre, 52 points plus bas) qui entre par la droite pendant les
 * 10 premières images du compteur *cnt, reste, puis sort par la gauche de 31 à 39 ; *cnt passe alors à -1 (fini) ;
 * *cnt avance d'une image sauf si hold. Renvoie la primitive suivante */
static u32 hp_draw_banner(u32 ot, u32 p, u32 cnt, u32 hold) {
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

/* 0x8008760C : animation d'ouverture de la descente (compteur *cnt, en images) : à 0, la musique (plage 16) ; jusqu'à
 * 15, une image qui rétrécit jusqu'à sa taille ; à 240, un bruitage, puis deux dessins (overlay et exe) qui arrivent
 * en glissant et rebondissent ; à 253 c'est fini (*cnt = -2). *cnt avance sauf si hold. Renvoie la primitive
 * suivante */
static u32 hp_draw_intro(u32 e, u32 p, u32 cnt, u32 hold) {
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
            p = CALL4(HP_DRAW_INTRO_TEXT, e, p, (u32)dx, (u32)dy);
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
        p = CALL4(HP_SPRITE_ROT, e, p, 0, (u32)(-(13 - t) * (13 - t) - 28));
    } else {
        wr32(SP + 20, 4096);
        p = CALL4(HP_SPRITE_ROT, e, p, 0, (u32)-32);
    }
    if (done) wr32(cnt, (u32)-2);
    else if (hold == 0) {
        wr32(cnt, rd32(cnt) + 1);
        wr16(CDDA_TICK, (u16)(rd16(CDDA_TICK) + 2));
    }
    SP += 88;
    return p;
}

/* ================================================================== course */

/* 0x80080E14 : prépare le fantôme de la course (mode : 0 seul, 1 ou -1 à deux joueurs) : pointeurs de la piste,
 * positions remises à zéro, une descente de plus */
static void hp_set_ghost(u32 mode) {
    u32 track = (u32)(s32)rds16(rd32(HP_COURSE) + 20);
    wr32(GHOST_POS_A, 0);
    wr32(GHOST_POS_B, 0);
    wr16(GHOST_MODE, (u16)mode);
    wr16(GHOST_RUNS, (u16)(rd16(GHOST_RUNS) + 1));
    wr32(GHOST_DATA_B, rd32(GHOST_TABLE + 8 * track + 4));
    wr32(GHOST_DATA_A, rd32(GHOST_TABLE + 8 * track));
}
static void hp_draw_banner_(void)    { V0 = hp_draw_banner(A0, A1, A2, A3); }
static void hp_draw_intro_(void)     { V0 = hp_draw_intro(A0, A1, A2, A3); }
static void hp_set_ghost_(void)      { hp_set_ghost(A0); }

const GameFn game_hp_de_free_d[] = {
    { 0x8007AF4C, 134, 0x9B01E7A0, hp_draw_banner_,    "hp_draw_banner",    OUT_V0, 72 },
    { 0x80080E14,  29, 0x9BB86343, hp_set_ghost_,      "hp_set_ghost",      0,      29 },
    { 0x8008760C, 179, 0x320C5DEB, hp_draw_intro_,     "hp_draw_intro",     OUT_V0, 47 },
    { 0 } };
