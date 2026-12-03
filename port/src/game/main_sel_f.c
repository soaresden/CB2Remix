/* Overlay MAIN_SEL.BIN (menus de sélection), chargé à 0x8005AEA8 : commandes d'animation des modèles (réserve
 * d'objets GsDOBJ2 de main_sel_e.c) et écran des records d'une piste (trois panneaux qui se déplient : classement
 * aux temps et meilleurs temps partiels, classement aux points de figure et meilleure figure, troisième classement).
 *
 * Fiche des records d'une piste (exe, 192 octets, voir init_g.c) : +0 trois u32 (meilleurs temps partiels), +12 /
 * +48 / +84 trois classements de 3 entrées de 12 octets (u32 temps ou score, 4 lettres des initiales, u8 rider,
 * u8 planche), +120 u32 score de la meilleure figure, +124 son nom (34 octets) et une seconde ligne (34 octets).
 *
 * Les dessins passent par les fonctions de primitives de l'exe (sprite_add, tpage_add, text_add, draw_window) et
 * renvoient l'adresse de la primitive suivante. Les descripteurs d'images (10 octets : u8 u, u8 v, u16 largeur,
 * u16 hauteur, u16 CLUT, u16 page) sont des tables de l'overlay, recopiées sur la pile par le code d'origine : ici
 * elles sont lues sur place ; seules les couleurs modifiées vivent sur la pile du jeu. */
#include "../game.h"
#include <stdarg.h>

/* --- fonctions de l'exe */
#define SPRITE_ADD          0x800129C0u   /* sprite_add(ot, p, x, y, image, gris) */
#define SPRITE16_ADD        0x80012B58u   /* sprite16_add(ot, p, x, y, image (u, v, CLUT), gris) */
#define TPAGE_ADD           0x80012BDCu   /* tpage_add(ot, p, page) */
#define TEXT_ADD            0x80012CA0u   /* text_add(ot, p, police, clut, x, y, chaîne, rgb, mode) */
#define PLAY_SFX            0x80015BFCu   /* joue un bruitage (numéro, volume) */
#define DRAW_WINDOW         0x8001E09Cu   /* draw_window(ot, p, x, y, l, h, bord, couleur, luminosité, drapeaux) */
#define TRANS_MATRIX        0x8002004Cu   /* TransMatrix(m, v) */
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, v) */
#define ROT_MATRIX          0x8002077Cu   /* RotMatrix(rotation, m) */
#define GS_SET_FLAT_LIGHT   0x8002EF40u   /* GsSetFlatLight(id, &GsF_LIGHT) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* GsLinkObject4(adresse, GsDOBJ2 *, n) */

/* --- fonctions de l'overlay */
#define MS_OBJ_FIND         0x80074E80u   /* objet de la réserve qui porte l'id (0 : aucun) */
#define MS_OBJ_ALLOC        0x80074ED8u   /* main_sel_obj_alloc (réserve, id) */
#define MS_OBJ_FREE         0x80074FC8u   /* libère l'objet de l'id (réserve, id) */
#define MS_FIND_OBJECT      0x80075068u   /* main_sel_find_object (modèle TMD, ids, id) */
#define MS_RECORDS_SLIDE    0x80075FA8u   /* panneau qui glisse (ot, p, ligne, piste, étape, marques, x, y) */
#define MS_TIME_PANEL       0x80076218u   /* main_sel_time_panel (plus bas) */
#define MS_TRICK_PANEL      0x80076874u   /* main_sel_trick_panel (plus bas) */
#define MS_SCORE_PANEL      0x80076F00u   /* main_sel_score_panel (plus bas) */
#define MS_RECORD_ENTRY     0x80077360u   /* main_sel_record_entry (plus bas) */
#define MS_DRAW_TIME        0x80077784u   /* main_sel_draw_time (plus bas) */
#define MS_DRAW_LABEL       0x8007796Cu   /* texte (ot, p, x, y, chaîne) avec la police MS_FONT */
#define MS_DRAW_POINTS      0x800779F4u   /* main_sel_draw_points (plus bas) */
#define MS_CURSOR           0x80077D40u   /* flèches du curseur (ot, p, x, y, écart) */

/* --- variables de l'exe */
#define FRAME_TICK      0x80048100u   /* u16 : compteur d'images (ANIM_TICK de sbc1_g3.c : fait pulser les couleurs) */
#define COURSE_NAMES    0x80048104u   /* u32[] (exe) : nom de chaque piste */
#define COURSE_RECORDS  0x800579A4u   /* fiches de 192 octets par piste (voir en tête) */
#define REC_SIZE        192
#define REC_SPLITS      0             /* u32[3] : meilleurs temps partiels */
#define REC_RANK_TIME   12            /* classement aux temps */
#define REC_RANK_TRICK  48            /* classement aux points de figure */
#define REC_RANK_SCORE  84            /* troisième classement (points) */
#define REC_BEST_TRICK  120           /* u32 : score de la meilleure figure */
#define REC_TRICK_NAME  124           /* 2 lignes de 34 octets : nom de la meilleure figure */
#define REC_TRICK_LINE2 158

/* --- variables et tables de l'overlay */
#define FLAT_LIGHTS     0x8007D140u   /* GsF_LIGHT[] (16 octets : vx, vy, vz, r, g, b) des lumières des modèles */
#define IMG_TITLE       0x8007ACA0u   /* image du bandeau de l'écran des records */
#define MS_FONT         0x8007ACACu   /* police du texte (8 octets) */
#define MS_TEXT_RGB     0x8007ACB4u   /* couleur du texte (le 4e octet est retranché aux caractères) */
#define TIME_COLORS     0x8007ACB8u   /* 2 couleurs : lignes du classement, lignes des temps partiels */
#define TIME_IMGS       0x8007ACC0u   /* 2 images : titre du classement, titre des temps partiels */
#define SPLIT_LABEL     0x8007ACD4u   /* texte « S? » : le chiffre (octet 1) est posé avant chaque temps partiel */
#define TRICK_COLORS    0x8007ACD8u   /* idem, panneau des figures */
#define TRICK_IMGS      0x8007ACE0u
#define SCORE_COLOR     0x8007ACF4u   /* couleur, panneau du 3e classement */
#define SCORE_IMG       0x8007ACF8u
#define RANK_IMGS       0x8007AD04u   /* 3 images : 1er, 2e, 3e */
#define RIDER_ICONS     0x8007AD24u   /* 7 x { u, v, CLUT } : icône 16 x 16 de chaque rider */
#define RIDER_TPAGES    0x8007AD40u   /* u16[7] : page de chaque icône */
#define BOARD_IMGS      0x8007AD50u   /* 12 images : chaque planche */
#define POINTS_IMG      0x8007ADC8u   /* image du suffixe des points (3 caractères de 8 pixels) */

/* état de l'écran des records (a3 de main_sel_records_screen) */
#define ST_COURSE       0             /* s32 : piste */
#define ST_STATE        8             /* s32 : 0 choix d'un panneau, 1 et 2 glissements, 3 panneau ouvert, -1 sortie */
#define ST_ROW          12            /* s32 : panneau choisi (0..2) */
#define ST_TIMER        16            /* s32 : images restantes du glissement */
#define ST_DELAY        20            /* s32 : images avant de remontrer le curseur */
#define ST_MARKS        24            /* u32 : nouveaux records à faire clignoter (0 : aucun) : +12 / +16 / +20 rang dans
                                         chaque classement (-1 : aucun), +24..+32 temps partiels, +36 meilleure figure */

/* boutons */
#define PAD_TRIANGLE 0x0010
#define PAD_CIRCLE   0x0020
#define PAD_CROSS    0x0040
#define PAD_START    0x0800
#define PAD_UP       0x1000
#define PAD_DOWN     0x4000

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
static u32 tick(void) { return rd16(FRAME_TICK); }

/* rapproche la couleur col (3 octets) de target, de k / div */
static void blend(u32 col, s32 target, s32 k, s32 div) {
    for (u32 i = 0; i < 3; i++) {
        s32 c = rd8(col + i);
        wr8(col + i, (u8)(c + (s32)((u32)(target - c) * (u32)k) / div));
    }
}

/* le rideau qui se déplie : avance la ligne y d'au plus step pixels pris sur le reste à déplier */
static void unfold(u32 *y, s32 *left, s32 step) {
    if (*left < step) { *y += (u32)*left; *left = 0; }
    else { *y += (u32)step; *left -= step; }
}

/* ======================================================================================================== */
/* 0x80075264 : exécute une commande d'animation (mot d'en-tête : id de l'objet sur 16 bits, type sur 4, options sur
 * 4, longueur en mots sur 8 ; données ensuite) sur l'objet de la réserve pool qui porte l'id ; renvoie la commande
 * suivante. Types : 0 attribut (et, ou), 1 coordonnées (rotation en 360es, échelle, translation ; option 1 :
 * relatives), 2 modèle (objet du TMD model trouvé par ids), 3 repère parent (sauf en mode 2), 6 lumière (direction,
 * couleur ; option 1 : relatives), 8 création (option 0) ou libération (option 1) de l'objet. */
static u32 main_sel_anim_command(u32 cmd, u32 pool, u32 ids, u32 model, u32 mode) {
    SP -= 168;                        /* cadre du code d'origine */
    u32 w = rd32(cmd);
    u32 id = w & 0xffff, type = (w >> 16) & 15, opt = (w >> 20) & 15, len = w >> 24;
    u32 d = cmd + 4;
    u32 obj = CALL2(MS_OBJ_FIND, pool, id);
    u32 o, mat, prm;                  /* objet, matrice de son repère, ses paramètres (GsCOORD2PARAM) */
    if (obj) {
        u32 coord = rd32(obj + 4);
        prm = rd32(coord + 68);
        mat = coord + 4;
        wr32(coord, 0);               /* repère à recalculer */
        o = obj;
    } else {                          /* pas d'objet : le code d'origine travaille dans son cadre */
        o = SP + 16; mat = SP + 32; prm = SP + 64;
    }
    u32 scl = prm, rot = prm + 16, trs = prm + 24;
    switch (type) {
    case 0:                           /* attribut */
        wr32(o, (rd32(o) & rd32(d)) | rd32(d + 4));
        break;
    case 1:                           /* coordonnées */
        if (opt & 1) {
            if (opt & 2) {
                for (u32 i = 0; i < 3; i++) wr16(rot + 2 * i, (u16)(rd16(rot + 2 * i) + rds32(d + 4 * i) / 360));
                d += 12;
            }
            if (opt & 4) {
                for (u32 i = 0; i < 3; i++)
                    wr32(scl + 4 * i, (u32)((s32)(rd32(scl + 4 * i) * (u32)(s32)rds16(d + 2 * i)) >> 12));
                d += 8;
            }
            if (opt & 8)
                for (u32 i = 0; i < 3; i++) wr32(trs + 4 * i, rd32(trs + 4 * i) + rd32(d + 4 * i));
            CALL2(ROT_MATRIX, rot, mat);
            CALL2(SCALE_MATRIX, mat, scl);
            CALL2(TRANS_MATRIX, mat, trs);
        } else {
            if (opt & 2) {
                for (u32 i = 0; i < 3; i++) wr16(rot + 2 * i, (u16)(rds32(d + 4 * i) / 360));
                d += 12;
                CALL2(ROT_MATRIX, rot, mat);
            }
            if (opt & 4) {
                for (u32 i = 0; i < 3; i++) wr32(scl + 4 * i, (u32)(s32)rds16(d + 2 * i));
                d += 8;
                if (!(opt & 2)) CALL2(ROT_MATRIX, rot, mat);
                CALL2(SCALE_MATRIX, mat, scl);
            }
            if (opt & 8) {
                for (u32 i = 0; i < 3; i++) wr32(trs + 4 * i, rd32(d + 4 * i));
                CALL2(TRANS_MATRIX, mat, trs);
            }
        }
        break;
    case 2:                           /* modèle : objet du TMD, s'il n'en a pas encore */
        if (rd32(o + 8) == 0)
            CALL3(GS_LINK_OBJECT4, CALL3(MS_FIND_OBJECT, model, ids, rd16(d)), o, 0);
        break;
    case 3:                           /* repère parent : celui d'un autre objet, ou aucun (id 0 ou 0xFFFF) */
        if (mode != 2) {
            u32 parent = rd32(d);
            if (parent == 0 || parent == 0xffff) wr32(rd32(o + 4) + 72, 0);
            else {
                u32 po = CALL2(MS_OBJ_FIND, pool, parent);
                wr32(rd32(o + 4) + 72, rd32(po + 4));
            }
        }
        break;
    case 6: {                         /* lumière id */
        u32 l = FLAT_LIGHTS + 16 * id;
        if (opt & 2) {
            for (u32 i = 0; i < 3; i++)
                wr32(l + 4 * i, (opt & 1 ? rd32(l + 4 * i) : 0) + rd32(d + 4 * i));
            d += 12;
        }
        if (opt & 4)
            for (u32 i = 0; i < 3; i++) wr8(l + 12 + i, (u8)((opt & 1 ? rd8(l + 12 + i) : 0) + rd8(d + i)));
        CALL2(GS_SET_FLAT_LIGHT, id, l);
        break;
    }
    case 8:                           /* création / libération de l'objet */
        if (opt == 0) { if (!obj) CALL2(MS_OBJ_ALLOC, pool, id); }
        else if (opt == 1) { if (obj) CALL2(MS_OBJ_FREE, pool, id); }
        break;
    }
    SP += 168;
    return cmd + 4 * len;
}

/* ======================================================================================================== */
/* 0x80077784 : temps (millièmes) au format m'ss"mmm, 8 caractères de 8 x 16 (SPRT) à partir de (x, y) ; en
 * surbrillance (nouveau record) : rouge qui pulse ; renvoie la primitive suivante */
static u32 main_sel_draw_time(u32 ot, u32 p, u32 x, u32 y, s32 t, u32 hl) {
    SP -= 32;
    s32 phase = (s32)(tick() + 18) % 32;
    x += 56;
    for (s32 k = 7; k >= 0; k--, p += 20, x -= 8) {
        u32 ch;                       /* numéro du caractère dans la rangée des chiffres */
        if (k == 1) ch = 10;          /* ' */
        else if (k == 4) ch = 11;     /* " */
        else { s32 base = k == 2 ? 6 : 10; ch = (u32)(t % base); t /= base; }
        wr8(p + 3, 4); wr8(p + 7, 0x64);
        wr16(p + 8, (u16)x); wr16(p + 10, (u16)y);
        wr8(p + 12, (u8)(ch << 3)); wr8(p + 13, 176); wr16(p + 14, 29818);
        wr16(p + 16, 8); wr16(p + 18, 16);
        if (hl) {
            u8 c = (u8)(-64 - 144 * phase / 32);
            wr8(p + 4, 192); wr8(p + 5, c); wr8(p + 6, c);
            phase = (phase + 2) % 32;
        } else { wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128); }
        wr32(p, (rd32(p) & 0xff000000u) | (rd32(ot) & 0x00ffffffu));
        wr32(ot, (rd32(ot) & 0xff000000u) | (p & 0x00ffffffu));
    }
    p = tpage(ot, p, 28);
    SP += 32;
    return p;
}

/* couleur d'un caractère des points : en surbrillance, vert (mode 1) ou bleu qui pulse, sinon gris */
static void points_color(u32 prim, u32 hl, u32 mode, s32 *phase) {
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
/* SPRT de 8 x 16 en (x, y), chaîné dans l'entrée ot */
static void char_sprite(u32 ot, u32 prim, u32 x, u32 y, u8 u, u8 v, u16 clut, u32 hl, u32 mode, s32 *phase) {
    wr8(prim + 3, 4); wr8(prim + 7, 0x64);
    wr16(prim + 16, 8); wr16(prim + 18, 16);
    wr16(prim + 8, (u16)x); wr16(prim + 10, (u16)y);
    wr8(prim + 12, u); wr8(prim + 13, v);
    points_color(prim, hl, mode, phase);
    wr16(prim + 14, clut);
    wr32(prim, (rd32(prim) & 0xff000000u) | (rd32(ot) & 0x00ffffffu));
    wr32(ot, (rd32(ot) & 0xff000000u) | (prim & 0x00ffffffu));
}

/* 0x800779F4 : score (nombre suivi du suffixe des points), aligné à droite sur x + 56 ; renvoie la primitive
 * suivante */
static u32 main_sel_draw_points(u32 ot, u32 p, u32 x, u32 y, u32 value, u32 hl, u32 mode) {
    SP -= 64;
    s32 phase = (s32)(tick() + 20) % 32;
    x += 56;
    for (s32 k = 2; k >= 0; k--, p += 20) {           /* suffixe : 3 caractères de l'image POINTS_IMG */
        x -= 8;
        char_sprite(ot, p, x, y, (u8)(rd8(POINTS_IMG) + 8 * k), rd8(POINTS_IMG + 1), rd16(POINTS_IMG + 6),
                    hl, mode, &phase);
    }
    p = tpage(ot, p, 30);
    x -= 2;
    do {                                              /* chiffres, des unités vers la gauche */
        x -= 8;
        u32 digit = value % 10;
        value /= 10;
        char_sprite(ot, p, x, y, (u8)(digit << 3), 176, 29690, hl, mode, &phase);
        p += 20;
    } while (value != 0);
    p = tpage(ot, p, 28);
    SP += 64;
    return p;
}

/* 0x80077360 : une entrée de classement en (x, y) : image du rang, initiales (4 lettres en sprites 16 x 16), icône
 * du rider et, pour les 5 premiers riders, image de la planche ; renvoie la primitive suivante */
static u32 main_sel_record_entry(u32 ot, u32 p, u32 x, u32 y, u32 rank, u32 entry) {
    SP -= 248;
    p = image(ot, p, x, y, RANK_IMGS + 10 * rank);
    for (u32 i = 0; i < 4; i++, p += 16) {
        u8 c = (u8)(rd8(entry + 4 + i) - '0');        /* caractère dans la police 16 x 16 */
        wr8(p + 3, 3); wr8(p + 7, 0x7C);
        wr16(p + 8, (u16)(x + 96 + 16 * i)); wr16(p + 10, (u16)y);
        wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128);
        wr8(p + 12, (u8)((c & 15) << 4)); wr8(p + 13, (u8)((c & 0xf0) - 128));
        wr16(p + 14, 29812);
        wr32(p, (rd32(p) & 0xff000000u) | (rd32(ot) & 0x00ffffffu));
        wr32(ot, (rd32(ot) & 0xff000000u) | (p & 0x00ffffffu));
    }
    p = tpage(ot, p, 28);
    u32 rider = rd8(entry + 8);
    p = calln(SPRITE16_ADD, 6, ot, p, x + 162, y, RIDER_ICONS + 4 * rider, 128u);
    p = tpage(ot, p, rd16(RIDER_TPAGES + 2 * rider));
    if (rd8(entry + 8) < 5)
        p = image(ot, p, x + 182, y - 3, BOARD_IMGS + 10 * rd8(entry + 9));
    SP += 248;
    return p;
}

/* ======================================================================================================== */
/* Les trois panneaux des records de la piste item, en (x, y) ; unfold (0..256) : part dépliée du panneau (0 : le
 * titre et la première ligne) ; marks : nouveaux records (0 : aucun) ; k : force de la surbrillance (sur 255) de
 * la ligne d'un nouveau record. Couleur de travail à SP + 48. */

/* titre du panneau : image, puis cadre de sa taille, couleur qui pulse vers le blanc si `glow` */
static u32 panel_title(u32 ot, u32 p, u32 x, u32 y, u32 img, u32 colors, int glow) {
    p = image(ot, p, x, y, img);
    wr32(SP + 48, rd32(colors));
    if (glow) blend(SP + 48, 200, (s32)(32 - (tick() & 31)), 32);
    return window(ot, p, x, y, (u32)(s32)rds16(img + 2), (u32)(s32)rds16(img + 4), SP + 48);
}
/* cadre d'une ligne de classement (surbrillance : vers le blanc de k / 255) */
static u32 row_window(u32 ot, u32 p, u32 x, u32 y, u32 colors, int hl, s32 k) {
    wr32(SP + 48, rd32(colors));
    if (hl) blend(SP + 48, 255, k, 255);
    return window(ot, p, x, y, 272, 16, SP + 48);
}
static int mark_is(u32 marks, u32 off, s32 i) { return marks != 0 && rds32(marks + off) == i; }

/* 0x80076218 : classement aux temps, puis les trois meilleurs temps partiels (S1, S2, S3) */
static u32 main_sel_time_panel(u32 ot, u32 p, u32 item, u32 x, u32 y, s32 unf, u32 marks, s32 k) {
    SP -= 144;
    s32 left = 92 * unf / 256;
    u32 rec = COURSE_RECORDS + REC_SIZE * item;
    u32 row = y + 76;
    int glow = marks != 0 && (rds32(marks + 12) >= 0 || rd32(marks + 24) || rd32(marks + 28) || rd32(marks + 32));
    p = panel_title(ot, p, x + 24, row, TIME_IMGS, TIME_COLORS, glow);
    row += 22;
    for (s32 i = 0; i < 3; i++) {
        u32 e = rec + REC_RANK_TIME + 12 * (u32)i;
        p = calln(MS_RECORD_ENTRY, 7, ot, p, x + 24, row, (u32)i, e, (u32)mark_is(marks, 12, i));
        p = calln(MS_DRAW_TIME, 6, ot, p, x + 52, row, rd32(e), (u32)mark_is(marks, 12, i));
        p = row_window(ot, p, x + 24, row, TIME_COLORS, mark_is(marks, 12, i), k);
        if (left == 0) goto done;
        unfold(&row, &left, 22);
    }
    unfold(&row, &left, 4);
    p = image(ot, p, x + 24, row, TIME_IMGS + 10);
    p = window(ot, p, x + 24, row, (u32)(s32)rds16(TIME_IMGS + 12), (u32)(s32)rds16(TIME_IMGS + 14), TIME_COLORS + 4);
    row += (u32)(left < 22 ? left : 22);
    for (u32 i = 0, lx = x + 24; i < 3; i++, lx += 94) {
        wr8(SPLIT_LABEL + 1, (u8)('1' + i));
        p = calln(MS_DRAW_LABEL, 5, ot, p, lx, row, SPLIT_LABEL);
        u32 hl = marks != 0 && rd32(marks + 24 + 4 * i) != 0;
        p = calln(MS_DRAW_TIME, 6, ot, p, lx + 20, row, rd32(rec + REC_SPLITS + 4 * i), hl);
    }
    p = window(ot, p, x + 24, row, 272, 16, TIME_COLORS + 4);
done:
    SP += 144;
    return p;
}

/* 0x80076874 : classement aux points de figure, puis la meilleure figure (score et nom sur une ou deux lignes) */
static u32 main_sel_trick_panel(u32 ot, u32 p, u32 item, u32 x, u32 y, s32 unf, u32 marks, s32 k) {
    SP -= 160;
    u32 rec = COURSE_RECORDS + REC_SIZE * item;
    s32 two_lines = rd8(rec + REC_TRICK_LINE2) != 0;
    s32 left = (22 * (two_lines + 4) + 4) * unf / 256;
    u32 row = y + 76;
    int glow = marks != 0 && (rds32(marks + 16) >= 0 || rd32(marks + 36) != 0);
    p = panel_title(ot, p, x + 24, row, TRICK_IMGS, TRICK_COLORS, glow);
    row += 22;
    for (s32 i = 0; i < 3; i++) {
        u32 e = rec + REC_RANK_TRICK + 12 * (u32)i;
        p = calln(MS_RECORD_ENTRY, 7, ot, p, x + 24, row, (u32)i, e, (u32)mark_is(marks, 16, i));
        p = calln(MS_DRAW_POINTS, 7, ot, p, x + 60, row, rd32(e), (u32)mark_is(marks, 16, i), 2u);
        p = row_window(ot, p, x + 24, row, TRICK_COLORS, mark_is(marks, 16, i), k);
        if (left == 0) goto done;
        unfold(&row, &left, 22);
    }
    unfold(&row, &left, 4);
    p = image(ot, p, x + 24, row, TRICK_IMGS + 10);
    u32 hl = marks != 0 && rd32(marks + 36) != 0;
    p = calln(MS_DRAW_POINTS, 7, ot, p, x + 120, row, rd32(rec + REC_BEST_TRICK), hl, 2u);
    p = window(ot, p, x + 24, row, (u32)(s32)rds16(TRICK_IMGS + 12) + 56, (u32)(s32)rds16(TRICK_IMGS + 14),
               TRICK_COLORS + 4);
    for (s32 i = 0; i < two_lines + 1; i++) {
        unfold(&row, &left, 22);
        p = calln(MS_DRAW_LABEL, 5, ot, p, x + 24, row, rec + REC_TRICK_NAME + 34 * (u32)i);
        p = window(ot, p, x + 24, row, 272, 16, TRICK_COLORS + 4);
    }
done:
    SP += 160;
    return p;
}

/* 0x80076F00 : troisième classement (points, en vert) */
static u32 main_sel_score_panel(u32 ot, u32 p, u32 item, u32 x, u32 y, s32 unf, u32 marks, s32 k) {
    SP -= 136;
    s32 left = 92 * unf / 256;
    u32 rec = COURSE_RECORDS + REC_SIZE * item;
    u32 row = y + 76;
    p = panel_title(ot, p, x + 24, row, SCORE_IMG, SCORE_COLOR, marks != 0 && rds32(marks + 20) >= 0);
    row += 22;
    for (s32 i = 0; i < 3; i++) {
        u32 e = rec + REC_RANK_SCORE + 12 * (u32)i;
        p = calln(MS_RECORD_ENTRY, 7, ot, p, x + 24, row, (u32)i, e, (u32)mark_is(marks, 20, i));
        p = calln(MS_DRAW_POINTS, 7, ot, p, x + 60, row, rd32(e), (u32)mark_is(marks, 20, i), 1u);
        p = row_window(ot, p, x + 24, row, SCORE_COLOR, mark_is(marks, 20, i), k);
        if (left == 0) break;
        unfold(&row, &left, 22);
    }
    SP += 136;
    return p;
}

/* 0x80075A28 : écran des records de la piste (état st, voir ST_*) : lit les boutons appuyés pad (-1 : aucun) puis
 * dessine le bandeau, le nom de la piste et les panneaux (les trois repliés avec le curseur, l'un d'eux qui
 * glisse, ou le panneau choisi déplié) ; renvoie la primitive suivante */
static u32 main_sel_records_screen(u32 ot, u32 p, u32 pad, u32 st, u32 x, u32 y) {
    SP -= 112;
    s32 state = rds32(st + ST_STATE);
    s32 timer = -1, delay = -1;       /* nouvelles valeurs de ST_TIMER et ST_DELAY (-1 : inchangées) */
    switch (state) {
    case 0:                           /* choix d'un panneau */
        if (pad == 0xffffffffu) break;
        if (pad & (PAD_START | PAD_TRIANGLE | PAD_CIRCLE)) state = -1;
        else if (pad & PAD_CROSS) { CALL2(PLAY_SFX, 4, 128); state = 2; timer = 20; }
        else if ((pad & PAD_UP) && rds32(st + ST_ROW) > 0) {
            CALL2(PLAY_SFX, 1, 128);
            wr32(st + ST_DELAY, 0); wr32(st + ST_ROW, rd32(st + ST_ROW) - 1);
        } else if ((pad & PAD_DOWN) && rds32(st + ST_ROW) < 2) {
            CALL2(PLAY_SFX, 1, 128);
            wr32(st + ST_DELAY, 0); wr32(st + ST_ROW, rd32(st + ST_ROW) + 1);
        }
        break;
    case 1: if (rd32(st + ST_TIMER) == 0) state = 0; break;
    case 2: if (rd32(st + ST_TIMER) == 0) state = 3; break;
    case 3:
        if (pad & (PAD_TRIANGLE | PAD_CIRCLE | PAD_CROSS)) { CALL2(PLAY_SFX, 4, 128); state = 1; timer = 20; delay = 0; }
        break;
    }
    /* bandeau et nom de la piste */
    p = sprite(ot, p, x + 16, y + 24, IMG_TITLE);
    p = tpage(ot, p, rd16(IMG_TITLE + 8));
    wr32(SP + 64, (rd32(MS_TEXT_RGB) & 0xff000000u) | 0x808080u);
    u32 course = rd32(st + ST_COURSE), marks = rd32(st + ST_MARKS);
    p = calln(TEXT_ADD, 9, ot, p, MS_FONT, 29690u, x + 128, y + 24, rd32(COURSE_NAMES + 4 * course), SP + 64, 129u);
    switch (rds32(st + ST_STATE)) {
    case 0:                           /* les trois panneaux repliés, et le curseur */
        p = calln(MS_TIME_PANEL, 8, ot, p, course, x, y, 0u, marks, 0u);
        p = calln(MS_TRICK_PANEL, 8, ot, p, course, x, y + 48, 0u, marks, 0u);
        p = calln(MS_SCORE_PANEL, 8, ot, p, course, x, y + 96, 0u, marks, 0u);
        if (pad != 0xffffffffu && rd32(st + ST_DELAY) == 0)
            p = calln(MS_CURSOR, 5, ot, p, x + 56, y + 76 + 48 * rd32(st + ST_ROW), 100 - ((tick() & 15) >> 1));
        break;
    case 1:                           /* retour du panneau */
        p = calln(MS_RECORDS_SLIDE, 8, ot, p, rd32(st + ST_ROW), course, rd32(st + ST_TIMER), marks, x, y);
        break;
    case 2:                           /* départ du panneau */
        p = calln(MS_RECORDS_SLIDE, 8, ot, p, rd32(st + ST_ROW), course, 20 - rd32(st + ST_TIMER), marks, x, y);
        break;
    case 3: {                         /* panneau choisi, déplié */
        static const u32 panel[3] = { MS_TIME_PANEL, MS_TRICK_PANEL, MS_SCORE_PANEL };
        u32 r = rd32(st + ST_ROW);
        if (r < 3) p = calln(panel[r], 8, ot, p, course, x, y, 256u, marks, 0u);
        break;
    }
    }
    if (timer >= 0) wr32(st + ST_TIMER, (u32)timer);
    if (delay >= 0) wr32(st + ST_DELAY, (u32)delay);
    if (rds32(st + ST_TIMER) > 0) wr32(st + ST_TIMER, rd32(st + ST_TIMER) - 1);
    if (rds32(st + ST_DELAY) > 0) wr32(st + ST_DELAY, rd32(st + ST_DELAY) - 1);
    wr32(st + ST_STATE, (u32)state);
    SP += 112;
    return p;
}

/* ======================================================================================================== */
static void main_sel_anim_command_(void) { V0 = main_sel_anim_command(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_records_screen_(void) { V0 = main_sel_records_screen(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void main_sel_time_panel_(void) {
    V0 = main_sel_time_panel(A0, A1, A2, A3, game_arg(4), rds32(SP + 20), game_arg(6), rds32(SP + 28));
}
static void main_sel_trick_panel_(void) {
    V0 = main_sel_trick_panel(A0, A1, A2, A3, game_arg(4), rds32(SP + 20), game_arg(6), rds32(SP + 28));
}
static void main_sel_score_panel_(void) {
    V0 = main_sel_score_panel(A0, A1, A2, A3, game_arg(4), rds32(SP + 20), game_arg(6), rds32(SP + 28));
}
static void main_sel_record_entry_(void) { V0 = main_sel_record_entry(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void main_sel_draw_time_(void) { V0 = main_sel_draw_time(A0, A1, A2, A3, rds32(SP + 16), game_arg(5)); }
static void main_sel_draw_points_(void) {
    V0 = main_sel_draw_points(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}

const GameFn game_main_sel_f[] = {
    { 0x80075264, 386, 0xD1807631, main_sel_anim_command_,   "main_sel_anim_command",   OUT_V0, 400 },
    { 0x80075A28, 352, 0xB63D8C6B, main_sel_records_screen_, "main_sel_records_screen", OUT_V0, 7620 },
    { 0x80076218, 407, 0x38B3A990, main_sel_time_panel_,     "main_sel_time_panel",     OUT_V0, 2098 },
    { 0x80076874, 419, 0xAE22FE52, main_sel_trick_panel_,    "main_sel_trick_panel",    OUT_V0, 2094 },
    { 0x80076F00, 280, 0xA5AB7FAA, main_sel_score_panel_,    "main_sel_score_panel",    OUT_V0, 2065 },
    { 0x80077360, 265, 0xDAD19B1B, main_sel_record_entry_,   "main_sel_record_entry",   OUT_V0, 751 },
    { 0x80077784, 122, 0x02275028, main_sel_draw_time_,      "main_sel_draw_time",      OUT_V0, 509 },
    { 0x800779F4, 211, 0xE2CD58D1, main_sel_draw_points_,    "main_sel_draw_points",    OUT_V0, 489 },
    { 0 } };
