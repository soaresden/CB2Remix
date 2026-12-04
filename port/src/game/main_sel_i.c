/* Overlay MAIN_SEL.BIN (menus de sélection), chargé à 0x8005AEA8 : recherche d'un objet de la réserve et groupe de
 * commandes d'animation des modèles, puis les deux écrans de records des épreuves de figures :
 *  - records d'une épreuve de figures (exe TRICK_RECORDS, 3 fiches de 104 octets : classement de 3 entrées de 12
 *    octets, puis nom de la meilleure figure sur deux lignes de 34 octets) ;
 *  - meilleur classement (exe BEST_RANKING : 3 entrées de 12 octets, puis nom de la meilleure figure).
 * Ces écrans reprennent les fonctions de l'écran des records d'une piste (main_sel_f.c) avec leurs propres tables
 * (images, police, couleurs) : entrée de classement, score en points, texte.
 *
 * Les descripteurs d'images (10 octets : u8 u, u8 v, u16 largeur, u16 hauteur, u16 CLUT, u16 page), polices et
 * couleurs sont des tables de l'overlay recopiées sur la pile par le code d'origine : ici elles sont lues sur place ;
 * seules les couleurs modifiées et le texte tronqué vivent sur la pile du jeu. */
#include "../game.h"
#include <stdarg.h>

/* --- fonctions de l'exe */
#define SPRITE_ADD          0x800129C0u   /* sprite_add(ot, p, x, y, image, gris) */
#define SPRITE16_ADD        0x80012B58u   /* sprite16_add(ot, p, x, y, image (u, v, CLUT), gris) */
#define TPAGE_ADD           0x80012BDCu   /* tpage_add(ot, p, page) */
#define TEXT_ADD            0x80012CA0u   /* text_add(ot, p, police, clut, x, y, chaîne, rgb, mode) */
#define DRAW_WINDOW         0x8001E09Cu   /* draw_window(ot, p, x, y, l, h, bord, couleur, luminosité, drapeaux) */

/* --- fonctions de l'overlay */
#define MS_ANIM_COMMAND     0x80075264u   /* main_sel_anim_command (commande, réserve, ids, modèle, mode) */
#define TR_PANEL            0x800781BCu   /* main_sel_trick_rec_panel (plus bas) */
#define TR_ENTRY            0x8007875Cu   /* main_sel_trick_rec_entry */
#define TR_LABEL            0x80078B80u   /* main_sel_trick_rec_label */
#define TR_POINTS           0x80078C08u   /* main_sel_trick_rec_points */
#define BR_PANEL            0x800791B0u   /* main_sel_best_rec_panel */
#define BR_ENTRY            0x8007960Cu   /* main_sel_best_rec_entry */
#define BR_LABEL            0x80079A30u   /* main_sel_best_rec_label */
#define BR_SCORE            0x80079AF8u   /* main_sel_best_rec_score */

/* --- variables de l'exe */
#define FRAME_TICK          0x80048100u   /* u16 : compteur d'images (fait pulser les couleurs) */
#define TRICK_EVENT_NAMES   0x8004812Cu   /* u32[3] : nom de chaque épreuve de figures (suite de COURSE_NAMES) */
#define TRICK_RECORDS       0x80058124u   /* 3 fiches de 104 octets (voir en tête) */
#define TRICK_REC_SIZE      104
#define TRICK_REC_NAME      36            /* nom de la meilleure figure : 2 lignes de 34 octets */
#define BEST_RANKING        0x8005825Cu   /* 3 entrées de 12 octets (u32 score, 4 initiales, rider, planche) */
#define BEST_TRICK_NAME     0x80058284u   /* 34 octets, puis une seconde ligne de 34 octets */

/* --- tables de l'overlay : écran des records d'une épreuve de figures */
#define TR_BANNER           0x8007ADDCu   /* image du bandeau */
#define TR_FONT             0x8007ADE8u   /* police (8 octets) */
#define TR_TEXT_RGB         0x8007ADF0u   /* couleur du texte (4e octet gardé) */
#define TR_COLORS           0x8007ADF4u   /* 2 couleurs : titre et classement, lignes du nom de la figure */
#define TR_TITLE_IMGS       0x8007ADFCu   /* 2 images côte à côte : titre du panneau */
#define TR_RANK_IMGS        0x8007AE10u   /* 3 images : 1er, 2e, 3e */
#define TR_RIDER_ICONS      0x8007AE30u   /* 7 x { u, v, CLUT } : icône 16 x 16 de chaque rider */
#define TR_RIDER_TPAGES     0x8007AE4Cu   /* u16[7] : page de chaque icône */
#define TR_BOARD_IMGS       0x8007AE5Cu   /* 12 images : chaque planche */
#define TR_POINTS_IMG       0x8007AED4u   /* suffixe des points (3 caractères de 8 pixels) */
/* --- tables de l'overlay : écran du meilleur classement */
#define BR_BANNER           0x8007AEE0u
#define BR_COLORS           0x8007AEECu   /* 2 couleurs : titre et classement, meilleure figure */
#define BR_IMGS             0x8007AEF4u   /* 2 images : titre du classement, titre de la meilleure figure */
#define BR_RANK_IMGS        0x8007AF08u
#define BR_RIDER_ICONS      0x8007AF28u
#define BR_RIDER_TPAGES     0x8007AF44u
#define BR_BOARD_IMGS       0x8007AF54u
#define BR_FONT             0x8007AFCCu
#define BR_TEXT_RGB         0x8007AFD4u
#define BR_SUFFIX_IMG       0x8007AFD8u   /* suffixe du score (3 caractères de 8 pixels) */
#define BR_POINT_IMG        0x8007AFE4u   /* virgule entre les dixièmes et les unités */

/* boutons qui quittent l'écran : START, TRIANGLE, CIRCLE, CROSS */
#define PAD_QUIT            0x0870

/* appel à n arguments (les suivants le 4e dans le cadre déjà réservé : SP + 16, 20…) */
static u32 calln(u32 fn, int n, ...) {
    u32 a[10] = { 0 };
    va_list ap;
    va_start(ap, n);
    for (int i = 0; i < n; i++) a[i] = va_arg(ap, u32);
    va_end(ap);
    for (int i = 4; i < n; i++) wr32(SP + 4 * (u32)i, a[i]);
    return game_call(fn, n < 4 ? n : 4, a[0], a[1], a[2], a[3]);
}
static u32 sprite(u32 ot, u32 p, u32 x, u32 y, u32 img) { return calln(SPRITE_ADD, 6, ot, p, x, y, img, 128u); }
static u32 tpage(u32 ot, u32 p, u32 page) { return CALL3(TPAGE_ADD, ot, p, page); }
/* image (descripteur de 10 octets, +8 : page) suivie de son changement de page */
static u32 image(u32 ot, u32 p, u32 x, u32 y, u32 img) { return tpage(ot, sprite(ot, p, x, y, img), rd16(img + 8)); }
static u32 window(u32 ot, u32 p, u32 x, u32 y, u32 w, u32 h, u32 col) {
    return calln(DRAW_WINDOW, 10, ot, p, x, y, w, h, 3u, col, 128u, 0u);
}
static u32 img_w(u32 img) { return (u32)(s32)rds16(img + 2); }
static u32 img_h(u32 img) { return (u32)(s32)rds16(img + 4); }
static u32 tick(void) { return rd16(FRAME_TICK); }

/* chaîne la primitive prim en tête de l'entrée ot */
static void link_prim(u32 ot, u32 prim) {
    wr32(prim, (rd32(prim) & 0xff000000u) | (rd32(ot) & 0x00ffffffu));
    wr32(ot, (rd32(ot) & 0xff000000u) | (prim & 0x00ffffffu));
}

/* ======================================================================================================== */
/* 0x80074E80 : objet (16 octets, +12 : id) de la réserve pool (+0 tableau, +4 nombre) qui porte l'id, 0 s'il n'y
 * en a pas */
static u32 main_sel_obj_find(u32 pool, u32 id) {
    u32 o = rd32(pool);
    s32 i = 0, n = rds32(pool + 4);
    for (; i < n; i++, o += 16) if (rd32(o + 12) == id) break;
    return i == rds32(pool + 4) ? 0 : o;
}

/* 0x800751C0 : si l'instant time a atteint celui du groupe keys (+2 : nombre de commandes, +4 : instant), exécute
 * ses commandes d'animation l'une après l'autre ; renvoie la suite des données */
static u32 main_sel_anim_group(u32 time, u32 keys, u32 pool, u32 ids, u32 model, u32 mode) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, mode);
        keys = CALL4(MS_ANIM_COMMAND, keys, pool, ids, model);
    }
    SP += 64;
    return keys;
}

/* ======================================================================================================== */
/* Pièces communes aux deux écrans (copies de celles de l'écran des records d'une piste, autres tables) */

/* une entrée de classement en (x, y) : image du rang, initiales (4 lettres en sprites 16 x 16), icône du rider et,
 * pour les 5 premiers riders, image de la planche ; renvoie la primitive suivante */
static u32 record_entry(u32 ot, u32 p, u32 x, u32 y, u32 rank, u32 entry,
                        u32 rank_imgs, u32 icons, u32 tpages, u32 boards) {
    SP -= 248;
    p = image(ot, p, x, y, rank_imgs + 10 * rank);
    for (u32 i = 0; i < 4; i++, p += 16) {
        u8 c = (u8)(rd8(entry + 4 + i) - '0');        /* caractère dans la police 16 x 16 */
        wr8(p + 3, 3); wr8(p + 7, 0x7C);
        wr16(p + 8, (u16)(x + 96 + 16 * i)); wr16(p + 10, (u16)y);
        wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128);
        wr8(p + 12, (u8)((c & 15) << 4)); wr8(p + 13, (u8)((c & 0xf0) - 128));
        wr16(p + 14, 29812);
        link_prim(ot, p);
    }
    p = tpage(ot, p, 28);
    u32 rider = rd8(entry + 8);
    p = calln(SPRITE16_ADD, 6, ot, p, x + 162, y, icons + 4 * rider, 128u);
    p = tpage(ot, p, rd16(tpages + 2 * rider));
    if (rd8(entry + 8) < 5)
        p = image(ot, p, x + 182, y - 3, boards + 10 * rd8(entry + 9));
    SP += 248;
    return p;
}

/* couleur d'un caractère : en surbrillance, vert (mode 1) ou bleu qui pulse, sinon gris */
static void glyph_color(u32 prim, u32 hl, u32 mode, s32 *phase) {
    if (!hl) { wr8(prim + 4, 128); wr8(prim + 5, 128); wr8(prim + 6, 128); return; }
    if (mode == 1) {
        u8 c = (u8)(-64 - 5 * *phase);
        wr8(prim + 4, c); wr8(prim + 5, 192); wr8(prim + 6, c);
    } else {
        u8 c = (u8)(-64 - 144 * *phase / 32);
        wr8(prim + 4, c); wr8(prim + 5, c); wr8(prim + 6, 192);
    }
    *phase = (*phase + 2) % 32;
}
/* SPRT de w x h en (x, y), chaîné dans l'entrée ot */
static void glyph(u32 ot, u32 prim, u32 x, u32 y, u8 u, u8 v, u16 clut, u16 w, u16 h, u32 hl, u32 mode,
                  s32 *phase) {
    wr8(prim + 3, 4); wr8(prim + 7, 0x64);
    glyph_color(prim, hl, mode, phase);
    wr16(prim + 16, w); wr16(prim + 18, h);
    wr16(prim + 8, (u16)x); wr16(prim + 10, (u16)y);
    wr8(prim + 12, u); wr8(prim + 13, v);
    wr16(prim + 14, clut);
    link_prim(ot, prim);
}
/* les 3 caractères du suffixe (image suffix), alignés à droite sur x ; renvoie la primitive suivante */
static u32 suffix(u32 ot, u32 p, u32 *x, u32 y, u32 sfx, u32 hl, u32 mode, s32 *phase) {
    for (s32 k = 2; k >= 0; k--, p += 20) {
        *x -= 8;
        glyph(ot, p, *x, y, (u8)(rd8(sfx) + 8 * k), rd8(sfx + 1), rd16(sfx + 6), 8, 16, hl, mode, phase);
    }
    return tpage(ot, p, 30);
}

/* score (nombre suivi du suffixe des points), aligné à droite sur x + 56 ; renvoie la primitive suivante */
static u32 draw_points(u32 ot, u32 p, u32 x, u32 y, u32 value, u32 hl, u32 mode, u32 sfx) {
    SP -= 64;
    s32 phase = (s32)(tick() + 20) % 32;
    x += 56;
    p = suffix(ot, p, &x, y, sfx, hl, mode, &phase);
    x -= 2;
    do {                                              /* chiffres, des unités vers la gauche */
        x -= 8;
        u32 digit = value % 10;
        value /= 10;
        glyph(ot, p, x, y, (u8)(digit << 3), 176, 29690, 8, 16, hl, mode, &phase);
        p += 20;
    } while (value != 0);
    p = tpage(ot, p, 28);
    SP += 64;
    return p;
}

/* texte (ot, p, x, y + 2, chaîne) avec la police font et la couleur rgb */
static u32 label(u32 ot, u32 p, u32 x, u32 y, u32 str, u32 font, u32 rgb) {
    return calln(TEXT_ADD, 9, ot, p, font, 29690u, x, y + 2, str, rgb, 0u);
}

/* cadre d'une ligne de classement, couleur colors ; en surbrillance : vers le blanc de k / 255 (couleur de travail
 * à SP + 48 du cadre de l'appelant) */
static u32 row_window(u32 ot, u32 p, u32 x, u32 y, u32 colors, int hl, s32 k) {
    wr32(SP + 48, rd32(colors));
    if (hl)
        for (u32 i = 0; i < 3; i++) {
            s32 c = rd8(SP + 48 + i);
            wr8(SP + 48 + i, (u8)(c + (s32)((u32)(255 - c) * (u32)k) / 255));
        }
    return window(ot, p, x, y, 272, 16, SP + 48);
}

/* ======================================================================================================== */
/* Écran des records d'une épreuve de figures */

/* 0x8007875C */
static u32 main_sel_trick_rec_entry(u32 ot, u32 p, u32 x, u32 y, u32 rank, u32 entry) {
    return record_entry(ot, p, x, y, rank, entry, TR_RANK_IMGS, TR_RIDER_ICONS, TR_RIDER_TPAGES, TR_BOARD_IMGS);
}
/* 0x80078C08 */
static u32 main_sel_trick_rec_points(u32 ot, u32 p, u32 x, u32 y, u32 value, u32 hl, u32 mode) {
    return draw_points(ot, p, x, y, value, hl, mode, TR_POINTS_IMG);
}
/* 0x80078B80 */
static u32 main_sel_trick_rec_label(u32 ot, u32 p, u32 x, u32 y, u32 str) {
    SP -= 64;
    p = label(ot, p, x, y, str, TR_FONT, TR_TEXT_RGB);
    SP += 64;
    return p;
}

/* 0x800781BC : panneau des records de l'épreuve ev en (x, y) : titre, 1re entrée du classement et le nom de sa
 * figure (deux lignes), puis 2e et 3e entrées ; la ligne mark (0..2, -1 : aucune) est mise en avant, son cadre
 * éclairci de k / 255 (la 1re entrée et l'image du rang ne suivent que mark == 0) ; renvoie la primitive suivante */
static u32 main_sel_trick_rec_panel(u32 ot, u32 p, u32 ev, u32 x, u32 y, u32 mark, s32 k) {
    SP -= 136;
    u32 rec = TRICK_RECORDS + TRICK_REC_SIZE * ev;
    u32 lx = x + 24, row = y + 76;
    u32 t1 = TR_TITLE_IMGS, t2 = TR_TITLE_IMGS + 10;
    p = image(ot, p, lx, row, t1);
    p = image(ot, p, lx + img_w(t1), row, t2);
    p = window(ot, p, lx, row, img_w(t1) + img_w(t2), img_h(t1), TR_COLORS);
    row = y + 98;
    p = calln(TR_ENTRY, 7, ot, p, lx, row, 0u, rec, (u32)(mark == 0));
    p = calln(TR_POINTS, 7, ot, p, x + 60, row, rd32(rec), (u32)(mark == 0), 0u);
    p = row_window(ot, p, lx, row, TR_COLORS, mark == 0, k);
    row = y + 120;
    for (u32 i = 0; i < 2; i++, row += 22) {          /* nom de la meilleure figure */
        p = calln(TR_LABEL, 5, ot, p, lx, row, rec + TRICK_REC_NAME + 34 * i);
        p = window(ot, p, lx, row, 272, 16, TR_COLORS + 4);
    }
    for (u32 i = 1; i < 3; i++, row += 22) {
        p = calln(TR_ENTRY, 7, ot, p, lx, row, i, rec + 12 * i, (u32)(mark == 0));
        p = calln(TR_POINTS, 7, ot, p, x + 60, row, rd32(rec + 12 * i), (u32)(mark == i), 0u);
        p = row_window(ot, p, lx, row, TR_COLORS, mark == i, k);
    }
    SP += 136;
    return p;
}

/* 0x80077FA8 : écran des records d'une épreuve de figures (état st : +0 épreuve, +8 état (-1 : sortie), +12 ligne
 * mise en avant, +16 et +20 compteurs qui descendent jusqu'à 0) ; un bouton de sortie (pad, -1 : aucun) fait
 * passer l'état à -1 ; dessine le bandeau, le nom de l'épreuve et le panneau ; renvoie la primitive suivante */
static u32 main_sel_trick_rec_screen(u32 ot, u32 p, u32 pad, u32 st, u32 x, u32 y) {
    SP -= 112;
    u32 state = rd32(st + 8);
    if (pad != 0xffffffffu && (pad & PAD_QUIT)) state = 0xffffffffu;
    p = image(ot, p, x + 16, y + 16, TR_BANNER);
    wr32(SP + 64, (rd32(TR_TEXT_RGB) & 0xff000000u) | 0x808080u);
    u32 ev = rd32(st);
    p = calln(TEXT_ADD, 9, ot, p, TR_FONT, 29690u, x + 128, y + 24, rd32(TRICK_EVENT_NAMES + 4 * ev), SP + 64, 129u);
    p = calln(TR_PANEL, 7, ot, p, rd32(st), x, y, rd32(st + 12), 0u);
    if (rds32(st + 16) > 0) wr32(st + 16, rd32(st + 16) - 1);
    if (rds32(st + 20) > 0) wr32(st + 20, rd32(st + 20) - 1);
    wr32(st + 8, state);
    SP += 112;
    return p;
}

/* ======================================================================================================== */
/* Écran du meilleur classement */

/* 0x8007960C */
static u32 main_sel_best_rec_entry(u32 ot, u32 p, u32 x, u32 y, u32 rank, u32 entry) {
    return record_entry(ot, p, x, y, rank, entry, BR_RANK_IMGS, BR_RIDER_ICONS, BR_RIDER_TPAGES, BR_BOARD_IMGS);
}

/* 0x80079A30 : texte d'au plus 34 caractères (copié et terminé sur la pile) en (x, y + 2) */
static u32 main_sel_best_rec_label(u32 ot, u32 p, u32 x, u32 y, u32 str) {
    SP -= 104;
    for (u32 i = 0; i < 34; i++) wr8(SP + 56 + i, rd8(str + i));
    wr8(SP + 90, 0);
    p = label(ot, p, x, y, SP + 56, BR_FONT, BR_TEXT_RGB);
    SP += 104;
    return p;
}

/* 0x80079AF8 : score en dixièmes (au moins « 0,0 ») suivi de son suffixe, aligné à droite sur x + 56 ; même
 * surbrillance que les points ; chaque chiffre est suivi de son changement de page ; renvoie la primitive suivante */
static u32 main_sel_best_rec_score(u32 ot, u32 p, u32 x, u32 y, u32 value, u32 hl, u32 mode) {
    SP -= 88;
    s32 phase = (s32)(tick() + 20) % 32;
    x += 56;
    p = suffix(ot, p, &x, y, BR_SUFFIX_IMG, hl, mode, &phase);
    x -= 2;
    u32 n = 0;
    do {
        x -= 8;
        u32 prim = p;
        p += 20;
        if (n == 1) {                                 /* virgule */
            u32 im = BR_POINT_IMG;
            glyph(ot, prim, x, y + 3, rd8(im), rd8(im + 1), rd16(im + 6), rd16(im + 2), rd16(im + 4), hl, mode,
                  &phase);
            p = tpage(ot, p, rd16(im + 8));
        } else {
            u32 digit = value % 10;
            value /= 10;
            glyph(ot, prim, x, y, (u8)(digit << 3), 176, 29690, 8, 16, hl, mode, &phase);
            p = tpage(ot, p, 28);
        }
        n++;
    } while (value != 0 || n < 3);
    SP += 88;
    return p;
}

/* 0x800791B0 : panneau du meilleur classement en (x, y) : titre, 3 entrées (score en dixièmes), puis le nom de la
 * meilleure figure (une ou deux lignes) ; la ligne mark (-1 : aucune) est mise en avant, son cadre éclairci de
 * k / 255 ; renvoie la primitive suivante */
static u32 main_sel_best_rec_panel(u32 ot, u32 p, u32 x, u32 y, u32 mark, s32 k) {
    SP -= 152;
    u32 lx = x + 24, row = y + 76;
    u32 lines = 1 + (rd8(BEST_TRICK_NAME + 34) != 0);
    u32 t1 = BR_IMGS, t2 = BR_IMGS + 10;
    p = image(ot, p, lx, row, t1);
    p = window(ot, p, lx, row, img_w(t1), img_h(t1), BR_COLORS);
    row = y + 98;
    for (u32 i = 0; i < 3; i++, row += 22) {
        u32 e = BEST_RANKING + 12 * i;
        p = calln(BR_ENTRY, 7, ot, p, lx, row, i, e, (u32)(mark == i));
        p = calln(BR_SCORE, 7, ot, p, x + 60, row, rd32(e), (u32)(mark == i), 0u);
        p = row_window(ot, p, lx, row, BR_COLORS, mark == i, k);
    }
    row += 4;
    p = image(ot, p, lx, row, t2);
    p = window(ot, p, lx, row, img_w(t2), img_h(t2), BR_COLORS + 4);
    for (u32 i = 0; i < lines; i++) {
        row += 22;
        p = calln(BR_LABEL, 5, ot, p, lx, row, BEST_TRICK_NAME + 34 * i);
        p = window(ot, p, lx, row, 272, 16, BR_COLORS + 4);
    }
    SP += 152;
    return p;
}

/* 0x800790B8 : écran du meilleur classement (état st : +0 état (-1 : sortie), +4 ligne mise en avant) ; un bouton
 * de sortie (pad, -1 : aucun) fait passer l'état à -1 ; renvoie la primitive suivante */
static u32 main_sel_best_rec_screen(u32 ot, u32 p, u32 pad, u32 st, u32 x, u32 y) {
    SP -= 64;
    u32 state = rd32(st);
    if (pad != 0xffffffffu && (pad & PAD_QUIT)) state = 0xffffffffu;
    p = image(ot, p, x + 16, y + 16, BR_BANNER);
    p = calln(BR_PANEL, 6, ot, p, x, y, rd32(st + 4), 0u);
    wr32(st, state);
    SP += 64;
    return p;
}

/* ======================================================================================================== */
static void main_sel_obj_find_(void) { V0 = main_sel_obj_find(A0, A1); }
static void main_sel_anim_group_(void) { V0 = main_sel_anim_group(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void main_sel_trick_rec_screen_(void) {
    V0 = main_sel_trick_rec_screen(A0, A1, A2, A3, game_arg(4), game_arg(5));
}
static void main_sel_trick_rec_panel_(void) {
    V0 = main_sel_trick_rec_panel(A0, A1, A2, A3, game_arg(4), game_arg(5), rds32(SP + 24));
}
static void main_sel_trick_rec_entry_(void) {
    V0 = main_sel_trick_rec_entry(A0, A1, A2, A3, game_arg(4), game_arg(5));
}
static void main_sel_trick_rec_label_(void) { V0 = main_sel_trick_rec_label(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_trick_rec_points_(void) {
    V0 = main_sel_trick_rec_points(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}
static void main_sel_best_rec_screen_(void) {
    V0 = main_sel_best_rec_screen(A0, A1, A2, A3, game_arg(4), game_arg(5));
}
static void main_sel_best_rec_panel_(void) {
    V0 = main_sel_best_rec_panel(A0, A1, A2, A3, game_arg(4), rds32(SP + 20));
}
static void main_sel_best_rec_entry_(void) {
    V0 = main_sel_best_rec_entry(A0, A1, A2, A3, game_arg(4), game_arg(5));
}
static void main_sel_best_rec_label_(void) { V0 = main_sel_best_rec_label(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_best_rec_score_(void) {
    V0 = main_sel_best_rec_score(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}

const GameFn game_main_sel_i[] = {
    { 0x80074E80,  22, 0x5ABA5A64, main_sel_obj_find_,         "main_sel_obj_find",         OUT_V0, 73 },
    { 0x800751C0,  41, 0x3AB6F2E4, main_sel_anim_group_,       "main_sel_anim_group",       OUT_V0, 10538 },
    { 0x80077FA8, 133, 0xA87D93AD, main_sel_trick_rec_screen_, "main_sel_trick_rec_screen", OUT_V0, 8481 },
    { 0x800781BC, 360, 0xFBEE7C67, main_sel_trick_rec_panel_,  "main_sel_trick_rec_panel",  OUT_V0, 7290 },
    { 0x8007875C, 265, 0xA6BC0A78, main_sel_trick_rec_entry_,  "main_sel_trick_rec_entry",  OUT_V0, 751 },
    { 0x80078B80,  34, 0xF7B30CFA, main_sel_trick_rec_label_,  "main_sel_trick_rec_label",  OUT_V0, 722 },
    { 0x80078C08, 211, 0x7F6E2E76, main_sel_trick_rec_points_, "main_sel_trick_rec_points", OUT_V0, 442 },
    { 0x800790B8,  62, 0xD141AAD1, main_sel_best_rec_screen_,  "main_sel_best_rec_screen",  OUT_V0, 8272 },
    { 0x800791B0, 279, 0x635F6D64, main_sel_best_rec_panel_,   "main_sel_best_rec_panel",   OUT_V0, 8119 },
    { 0x8007960C, 265, 0x54064718, main_sel_best_rec_entry_,   "main_sel_best_rec_entry",   OUT_V0, 751 },
    { 0x80079A30,  50, 0x438C9129, main_sel_best_rec_label_,   "main_sel_best_rec_label",   OUT_V0, 1478 },
    { 0x80079AF8, 273, 0x5CD5E749, main_sel_best_rec_score_,   "main_sel_best_rec_score",   OUT_V0, 713 },
    { 0 } };
