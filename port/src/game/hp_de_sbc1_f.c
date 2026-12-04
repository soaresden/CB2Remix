/* Généré par tools/copies.py depuis sbc1_f.c (overlay SBC1 -> HP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (HP.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après la première
 * campagne (deuxième campagne, lot f) : ajout de primitives toutes faites au tampon de dessin, libération des
 * tampons de l'écran de course, curseur, longueur d'un vecteur 2D, tableau des points (chiffres et barres). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
/* ---- fonctions de l'overlay ---- */
#define HP_ADD_SPRT       0x8009085Cu   /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define HP_ADD_MODE       0x800908E0u   /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */
/* ---- variables de l'exe ---- */
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
/* ---- variables de l'overlay ---- */
#define BUF_360             0x8009AE50u   /* u32 : 18 SPRT (20 octets) des images de l'écran de course */
#define BUF_216             0x8009AE54u   /* u32 : 18 DR_MODE (12 octets) qui vont avec */
#define BUF_180             0x8009AE58u   /* u32 : 9 SPRT */
#define BUF_108             0x8009AE5Cu   /* u32 : 9 DR_MODE */
#define BUF_36              0x8009AE60u   /* u32 : tampon de 36 octets */
#define CMDQ_ADD            0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_DRAW_MODE       0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
#define STRLEN              0x80044CF0u   /* strlen(s) */
#define PUSH_MATRIX         0x8001FEACu
#define POP_MATRIX          0x8001FF4Cu
#define APPLY_MATRIX_LV     0x8001FD4Cu   /* ApplyMatrixLV(m, VECTOR *v, VECTOR *out) */
#define ROT_MATRIX          0x8002077Cu   /* RotMatrix(SVECTOR *rotation, MATRIX *m) */
#define TRANS_MATRIX        0x8002004Cu   /* libgte : TransMatrix(m, v) */
#define SCALE_MATRIX        0x8002007Cu   /* libgte : ScaleMatrix(m, v) */
#define GS_ID_MATRIX        0x80059160u   /* MATRIX (32 octets) : matrice unité */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
/* ---- fonctions de l'overlay (suite) ---- */
#define HP_TEXT_SPRT      0x8008F888u   /* texte en sprites (ot, sprite, chaîne, x, y, pas x, pas y, retour) */
#define HP_FIND_OBJECT    0x80091310u   /* objet d'identifiant id dans la table (ou 0) */
#define HP_ALLOC_OBJECT   0x80091418u   /* crée l'objet id */
#define HP_FREE_OBJECT    0x800914E4u   /* libère l'objet id */
#define HP_SWAP_OBJECTS   0x80091580u   /* échange deux objets (table, liste, id, autre id) */
#define HP_SPRITE_RGB     0x8008FDB4u   /* couleur du sprite n de SPRITES (n, semi-transparent, r, g, b) */
#define HP_PRINT          0x8008FA8Cu   /* texte avec un sprite de SPRITES (ot, n, chaîne, colonne, ligne, retour) */
#define HUD_SPRITE_B        0x8009BE74u   /* s32 : numéro du sprite de SPRITES (police) des menus */
#define MENU_CURSOR         0x8009ADF0u   /* s32 : ligne choisie du menu de la course */
#define MENU_BLINK_DIR      0x800941FCu   /* s16 : sens du clignotement du cadre (non nul : s'allume) */
#define MENU_BLINK          0x800941FEu   /* s16 : niveau du clignotement (0..255) */
#define S_MENU_ARROW        0x80092E34u   /* marque devant la ligne choisie */
#define SPRITES             0x8009BC78u   /* 8 x 52 octets : SPRT, DR_MODE, s16 pas x, s16 pas y */
#define ROT_CACHED          0x8009BC48u   /* SVECTOR : rotation de ROT_MATRIX_2 (refaite seulement au changement) */
#define ROT_CUR             0x8009BED8u   /* SVECTOR : rotation courante (angles sur 12 bits) */
#define ROT_MATRIX_2        0x8009C000u   /* MATRIX : matrice de la rotation inverse de ROT_CUR */

/* ================================================================== primitives toutes faites */

/* copie n mots de src à la prochaine primitive libre et la chaîne dans l'entrée ot de la table d'ordre */
static void add_prim_copy(u32 ot, u32 src, u32 nwords) {
    u32 p = rd32(GS_PACKET_P);
    for (u32 i = 0; i < nwords; i++) wr32(p + 4 * i, rd32(src + 4 * i));
    wr32(p, (rd32(p) & 0xFF000000u) | (rd32(ot) & 0x00FFFFFFu));
    wr32(GS_PACKET_P, p + 4 * nwords);
    wr32(ot, (rd32(ot) & 0xFF000000u) | (p & 0x00FFFFFFu));
}

/* 0x8009085C : copie un SPRT (20 octets) et le chaîne dans l'entrée ot */
static void hp_add_sprt(u32 ot, u32 sprt) { add_prim_copy(ot, sprt, 5); }
static void hp_add_sprt_(void) { hp_add_sprt(A0, A1); }

/* 0x800908E0 : copie un DR_MODE (12 octets) et le chaîne dans l'entrée ot */
static void hp_add_mode(u32 ot, u32 mode) { add_prim_copy(ot, mode, 3); }
static void hp_add_mode_(void) { hp_add_mode(A0, A1); }

/* 0x80076310 : curseur (14e sprite de BUF_360, placé en x, y) dans la 4e entrée de la table d'ordre de db */
static void hp_draw_marker(u32 db, u32 x, u32 y) {
    SP -= 24;
    u32 ot = rd32(db + 4) + 12;
    u32 sprt = rd32(BUF_360) + 13 * 20;
    wr16(sprt + 8, (u16)x);
    wr16(sprt + 10, (u16)y);
    CALL2(HP_ADD_SPRT, ot, sprt);
    CALL2(HP_ADD_MODE, ot, rd32(BUF_216) + 13 * 12);
    SP += 24;
}
static void hp_draw_marker_(void) { hp_draw_marker(A0, A1, A2); }

/* ================================================================== libérations */

/* 0x80076AFC : rend au tas les trois petits tampons d'images (BUF_180, BUF_108, BUF_36) */
static void hp_free_bufs_b(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(BUF_180));
    CALL1(HEAP_FREE, rd32(BUF_108));
    CALL1(HEAP_FREE, rd32(BUF_36));
    SP += 24;
}

/* ================================================================== textes en sprites */

/* 0x8008F888 : écrit la chaîne str avec le sprite modèle sprt (+8 x, +10 y, +12 u, +13 v, +16 s16 largeur et
 * +18 s16 hauteur d'un caractère sur la planche : le code c prend la case (c & 15, c / 16 - 2)), à partir de (x, y),
 * en avançant de dx par caractère ; si wrap : retour à la ligne (x, y + dy) au bord droit de l'écran, et en haut
 * passé le bas. Renvoie le nombre de caractères. */
static u32 hp_text_sprt(u32 ot, u32 sprt, u32 str, u32 x, u32 y, u32 dx, u32 dy, u32 wrap) {
    SP -= 56;
    wr16(sprt + 8, (u16)x);
    wr16(sprt + 10, (u16)y);
    u32 n = 0;
    for (u8 c; (c = rd8(str)) != 0; str++, n++) {
        u8 u = rd8(sprt + 12), v = rd8(sprt + 13);
        wr8(sprt + 12, (u8)(u + (u32)rds16(sprt + 16) * (c & 15)));
        wr8(sprt + 13, (u8)(rd8(sprt + 13) + (u32)rds16(sprt + 18) * (u32)(s32)(s16)((c >> 4) - 2)));
        CALL2(HP_ADD_SPRT, ot, sprt);
        wr8(sprt + 12, u);
        wr8(sprt + 13, v);
        wr16(sprt + 8, (u16)(rd16(sprt + 8) + dx));
        if (wrap != 0 && rds16(sprt + 8) >= rds32(SCREEN_W) >> 1) {
            wr16(sprt + 8, (u16)x);
            u16 ny = (u16)(rd16(sprt + 10) + dy);
            wr16(sprt + 10, ny);
            s32 half = rds32(SCREEN_H) >> 1;
            if ((s16)ny >= half) wr16(sprt + 10, (u16)(0u - (u32)half));
        }
    }
    SP += 56;
    return n;
}
static void hp_text_sprt_(void) {
    V0 = hp_text_sprt(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7));
}

/* 0x8008FA8C : écrit str avec le sprite n de SPRITES, en colonne col et ligne row (en caractères, depuis le coin
 * haut gauche de l'écran) ; col < 0 : centré en x ; row < 0 : au milieu en y ; puis le DR_MODE du sprite */
static void hp_print(u32 ot, u32 n, u32 str, s32 col, s32 row, u32 wrap) {
    SP -= 72;
    u32 slot = SPRITES + n * 52;
    s16 dx = rds16(slot + 32), dy = rds16(slot + 34);
    u32 x, y;
    if (col < 0) x = (0u - (u32)((s32)CALL1(STRLEN, str) >> 1)) * (u32)rds16(slot + 16);
    else         x = (u32)col * (u32)rds16(slot + 16) - (u32)(rds32(SCREEN_W) >> 1);
    if (row < 0) y = 0;
    else         y = (u32)row * (u32)rds16(slot + 18) - (u32)(rds32(SCREEN_H) >> 1);
    wr32(SP + 16, y); wr32(SP + 20, (u32)(s32)dx); wr32(SP + 24, (u32)(s32)dy); wr32(SP + 28, wrap);
    CALL4(HP_TEXT_SPRT, ot, slot, str, x);
    CALL2(HP_ADD_MODE, ot, slot + 20);
    SP += 72;
}
static void hp_print_(void) { hp_print(A0, A1, A2, (s32)A3, (s32)game_arg(4), game_arg(5)); }

/* ================================================================== calculs */

/* 0x8008FE08 : tourne le VECTOR (32 bits) in par l'inverse de la rotation courante ROT_CUR (out = ROT_MATRIX_2 . in) ; la
 * matrice n'est refaite que si ROT_CUR a changé depuis la dernière fois */
static void hp_rotate_vector_l(u32 in, u32 out) {
    SP -= 40;
    if (rds16(ROT_CACHED) != rds16(ROT_CUR) || rds16(ROT_CACHED + 2) != rds16(ROT_CUR + 2) ||
        rds16(ROT_CACHED + 4) != rds16(ROT_CUR + 4)) {
        for (u32 i = 0; i < 32; i += 4) wr32(ROT_MATRIX_2 + i, rd32(GS_ID_MATRIX + i));
        for (u32 i = 0; i < 6; i += 2) wr16(ROT_CACHED + i, (u16)(0u - rd16(ROT_CUR + i)));
        CALL2(ROT_MATRIX, ROT_CACHED, ROT_MATRIX_2);
        wr32(ROT_CACHED, rd32(ROT_CUR));
        wr32(ROT_CACHED + 4, rd32(ROT_CUR + 4));
    }
    CALL0(PUSH_MATRIX);
    CALL3(APPLY_MATRIX_LV, ROT_MATRIX_2, in, out);
    CALL0(POP_MATRIX);
    SP += 40;
}
static void hp_rotate_vector_l_(void) { hp_rotate_vector_l(A0, A1); }

/* ================================================================== objets animés (voir hp_d.c) */

/* 0x800917A4 : défait une commande d'animation (pendant de hp_anim_command, hp_d.c : mot de commande =
 * identifiant sur 16 bits, opération sur 4, options sur 4, longueur en mots sur 8). Seules les transformations
 * relatives du repère (opération 1, option 1) changent de sens : rotation et translation retranchées (l'échelle
 * est multipliée comme à l'aller) ; le reste est rejoué tel quel (attribut, échange, repère parent, création ou
 * libération) ; pas de lumière. Renvoie la commande suivante. */
static u32 hp_anim_command_undo(u32 cmd, u32 tbl, u32 list) {
    u32 w = rd32(cmd), args = cmd + 4;
    u32 id = w & 0xffff, op = (w >> 16) & 0xf, fl = (w >> 20) & 0xf;
    SP -= 168;
    u32 obj = CALL2(HP_FIND_OBJECT, tbl, id), o = obj, m, par;
    if (!obj) { o = SP + 16; m = SP + 40; par = SP + 72; }   /* objet absent : travail dans un brouillon sur la pile */
    else {
        u32 coord = rd32(obj + 4);
        par = rd32(coord + 68); m = coord + 4;
        wr32(coord, 0);                               /* repère à recalculer */
    }
    switch (op) {
    case 0:
        wr32(o, (rd32(o) & rd32(args)) | rd32(args + 4));
        break;
    case 1:
        if (fl & 1) {                                 /* relative : retranchée */
            if (fl & 2) {
                for (int k = 0; k < 3; k++)
                    wr16(par + 16 + 2 * k, (u16)(rd16(par + 16 + 2 * k) - (u32)(rds32(args + 4 * k) / 360)));
                args += 12;
            }
            if (fl & 4) {
                for (int k = 0; k < 3; k++)
                    wr32(par + 4 * k, (u32)((s32)(rd32(par + 4 * k) * (u32)(s32)rds16(args + 2 * k)) >> 12));
                args += 8;
            }
            if (fl & 8) for (int k = 0; k < 3; k++) wr32(par + 24 + 4 * k, rd32(par + 24 + 4 * k) - rd32(args + 4 * k));
            CALL2(ROT_MATRIX, par + 16, m);
            CALL2(SCALE_MATRIX, m, par);
            CALL2(TRANS_MATRIX, m, par + 24);
        } else {                                      /* absolue : comme à l'aller */
            if (fl & 2) {
                for (int k = 0; k < 3; k++) wr16(par + 16 + 2 * k, (u16)(rds32(args + 4 * k) / 360));
                args += 12;
                CALL2(ROT_MATRIX, par + 16, m);
            }
            if (fl & 4) {
                for (int k = 0; k < 3; k++) wr32(par + 4 * k, (u32)(s32)rds16(args + 2 * k));
                args += 8;
                if (!(fl & 2)) CALL2(ROT_MATRIX, par + 16, m);
                CALL2(SCALE_MATRIX, m, par);
            }
            if (fl & 8) {
                for (int k = 0; k < 3; k++) wr32(par + 24 + 4 * k, rd32(args + 4 * k));
                CALL2(TRANS_MATRIX, m, par + 24);
            }
        }
        break;
    case 2:
        CALL4(HP_SWAP_OBJECTS, tbl, list, id, rd16(args));
        break;
    case 3:
        if (rd32(SP + 168 + 16) == 2) break;          /* 5e argument */
        {
            u32 sup = rd32(args);
            if (sup == 0 || sup == 0xffff) wr32(rd32(o + 4) + 72, 0);
            else {
                u32 s = CALL2(HP_FIND_OBJECT, tbl, sup);
                wr32(rd32(o + 4) + 72, rd32(s + 4));
            }
        }
        break;
    case 8:
        if (fl == 0) { if (!obj) CALL2(HP_ALLOC_OBJECT, tbl, id); }
        else if (fl == 1) { if (obj) CALL2(HP_FREE_OBJECT, tbl, id); }
        break;
    }
    SP += 168;
    return cmd + (w >> 24) * 4;
}
static void hp_anim_command_undo_(void) { V0 = hp_anim_command_undo(A0, A1, A2); }

/* ================================================================== menu de la course */

/* première ligne non vide du menu (count si aucune) */
static u32 menu_first_item(u32 items, s16 count) {
    s32 i = 0;
    while (i < count && rd32(items + 4 * (u32)i) == 0) i++;
    return (u32)i;
}

/* cadre clignotant (TILE semi-transparent) derrière la ligne row du menu centré, dans la première entrée de la table
 * d'ordre, avec son DR_MODE */
static void menu_draw_highlight(u32 db, s32 row, s16 width, s16 ch) {
    u16 x = (u16)(-(s32)width / 2);
    u16 y = (u16)((u32)row * (u32)(s32)ch - (u32)(rds32(SCREEN_H) >> 1));
    if (rds16(MENU_BLINK_DIR) != 0) {
        u16 l = (u16)(rd16(MENU_BLINK) + 10);
        wr16(MENU_BLINK, l);
        if ((s16)l >= 256) { wr16(MENU_BLINK, 255); wr16(MENU_BLINK_DIR, 0); }
    } else {
        u16 l = (u16)(rd16(MENU_BLINK) - 10);
        wr16(MENU_BLINK, l);
        if ((s16)l < 0) { wr16(MENU_BLINK, 0); wr16(MENU_BLINK_DIR, 0xFFFF); }
    }
    u32 tile = SP + 24, mode = SP + 40;
    u8 lvl = (u8)rd16(MENU_BLINK);
    wr32(tile, 3u << 24);                          /* TILE : 3 mots, code 0x62 (semi-transparent) */
    wr8(tile + 4, lvl); wr8(tile + 5, lvl); wr8(tile + 6, lvl); wr8(tile + 7, 0x62);
    wr16(tile + 8, x); wr16(tile + 10, y);
    wr16(tile + 12, (u16)width); wr16(tile + 14, (u16)ch);
    u32 p = rd32(GS_PACKET_P);
    for (u32 i = 0; i < 16; i += 4) wr32(p + i, rd32(tile + i));
    u32 ot = rd32(db + 4);
    wr32(p, (rd32(p) & 0xFF000000u) | (rd32(ot) & 0x00FFFFFFu));
    wr32(GS_PACKET_P, p + 16);
    wr32(ot, (rd32(ot) & 0xFF000000u) | (p & 0x00FFFFFFu));
    u32 tp = CALL4(GET_TPAGE, 0, 1, 0, 0);
    wr32(SP + 16, 0);
    CALL4(SET_DRAW_MODE, mode, 0, 0, tp & 0xFFFF);
    CALL2(HP_ADD_MODE, rd32(db + 4), mode);
}

/* 0x800744B0 : menu de la course (pause…) : items = count chaînes (nulle : ligne absente), écrites en colonne col
 * (négative : centrées) à partir de la ligne row avec le sprite HUD_SPRITE_B ; la ligne MENU_CURSOR en vert, avec
 * une marque devant (ou un cadre clignotant si centré). Boutons : b1, b2 (bits présents dans l'un et pas dans
 * l'autre) : croix (0x40, dans b2) : renvoie la ligne choisie ; start (0x800, dans b1) ou triangle, rond, carré
 * (0xB0, dans b2) : renvoie -2 ; haut / bas (0x1000 / 0x4000, dans b1) : ligne précédente / suivante (en boucle) ;
 * sinon -1. db nul : rien n'est dessiné ni joué. */
static s32 hp_menu(u32 db, u32 items, s16 count, s16 col, s16 row, u32 b1, u32 b2) {
    SP -= 144;
    u32 slot = SPRITES + rd32(HUD_SPRITE_B) * 52;
    s16 width = (s16)(rds16(slot + 16) << 5);      /* largeur du cadre : 32 caractères */
    s16 ch = rds16(slot + 18);
    if (rd32(items + 4 * rd32(MENU_CURSOR)) == 0) wr32(MENU_CURSOR, menu_first_item(items, count));
    u32 in2 = (b1 ^ b2) & b2, in1 = (b1 ^ b2) & b1;
    s32 result;
    if (in2 & 0x40) {
        result = rds32(MENU_CURSOR);
        if (db) CALL2(CMDQ_ADD, 18, 128);
    } else if ((in1 & 0x800) || (in2 & 0xB0)) {
        result = -2;
    } else {
        result = -1;
        if (in1 & 0x1000) {
            if (db) CALL2(CMDQ_ADD, 17, 128);
            do {
                s32 c = rds32(MENU_CURSOR) - 1;
                wr32(MENU_CURSOR, (u32)c);
                if (c < 0) wr32(MENU_CURSOR, (u32)(count - 1));
            } while (rd32(items + 4 * rd32(MENU_CURSOR)) == 0);
        }
        if (in1 & 0x4000) {
            if (db) CALL2(CMDQ_ADD, 17, 128);
            do {
                s32 c = rds32(MENU_CURSOR) + 1;
                wr32(MENU_CURSOR, (u32)c);
                if (c == count) wr32(MENU_CURSOR, 0);
            } while (rd32(items + 4 * rd32(MENU_CURSOR)) == 0);
        }
    }
    if (rd32(items + 4 * rd32(MENU_CURSOR)) == 0) wr32(MENU_CURSOR, menu_first_item(items, count));
    if (db) {
        wr32(SP + 16, 128);
        CALL4(HP_SPRITE_RGB, rd32(HUD_SPRITE_B), 0, 128, 128);
        s32 line = row;
        for (s32 i = 0; i < count; i++) {
            u32 str = rd32(items + 4 * (u32)i);
            if (str == 0) continue;
            if ((u32)i == rd32(MENU_CURSOR)) {
                wr32(SP + 16, 0);
                CALL4(HP_SPRITE_RGB, rd32(HUD_SPRITE_B), 0, 0, 255);
                wr32(SP + 16, (u32)line); wr32(SP + 20, 0);
                CALL4(HP_PRINT, rd32(db + 4) + 12, rd32(HUD_SPRITE_B), str, (u32)(s32)col);
                if (col < 0) menu_draw_highlight(db, line, width, ch);
                else {
                    wr32(SP + 16, (u32)line); wr32(SP + 20, 0);
                    CALL4(HP_PRINT, rd32(db + 4) + 12, rd32(HUD_SPRITE_B), S_MENU_ARROW, (u32)(col - 2));
                }
                wr32(SP + 16, 128);
                CALL4(HP_SPRITE_RGB, rd32(HUD_SPRITE_B), 0, 128, 128);
            } else {
                wr32(SP + 16, (u32)line); wr32(SP + 20, 0);
                CALL4(HP_PRINT, rd32(db + 4) + 12, rd32(HUD_SPRITE_B), str, (u32)(s32)col);
            }
            line++;
        }
    }
    SP += 144;
    return result;
}
static void hp_menu_(void) {
    V0 = (u32)hp_menu(A0, A1, (s16)A2, (s16)A3, (s16)game_arg(4), game_arg(5), game_arg(6));
}

/* ================================================================== calculs (suite) */

/* 0x8008F098 : longueur du vecteur (x, y), pris sur 16 bits signés */
static u32 hp_length_2d(u32 x, u32 y) {
    SP -= 24;
    s32 ax = (s16)x, ay = (s16)y;
    if (ax < 0) ax = -ax;
    if (ay < 0) ay = -ay;
    u32 r = CALL1(SQUARE_ROOT0, (u32)ax * (u32)ax + (u32)ay * (u32)ay);
    SP += 24;
    return r;
}
static void hp_length_2d_(void) { V0 = hp_length_2d(A0, A1); }

const GameFn game_hp_de_sbc1_f[] = {
    { 0x800744B0, 370, 0x787CC837, hp_menu_,              "hp_menu",              OUT_V0, 2776 },
    { 0x80076310,  22, 0x51041F6A, hp_draw_marker_, "hp_draw_marker", 0,      83 },
    { 0x80076AFC,  18, 0x00BDABA0, hp_free_bufs_b,  "hp_free_bufs_b", 0,      120 },
    { 0x8008F098,  22, 0x1997C1DB, hp_length_2d_,   "hp_length_2d",   OUT_V0, 51 },
    { 0x8008F888,  92, 0x67939FE3, hp_text_sprt_,      "hp_text_sprt",      OUT_V0, 403 },
    { 0x8008FA8C,  83, 0x0DA306D2, hp_print_,          "hp_print",          0,      589 },
    { 0x8008FE08,  92, 0x2BE7B2E8, hp_rotate_vector_l_,  "hp_rotate_vector_l",  0,      328 },
    { 0x8009085C,  33, 0x96704BC7, hp_add_sprt_,    "hp_add_sprt",    0,      33 },
    { 0x800908E0,  28, 0x7EA66516, hp_add_mode_,    "hp_add_mode",    0,      28 },
    { 0x800917A4, 275, 0xB6A3FDA8, hp_anim_command_undo_, "hp_anim_command_undo", OUT_V0, 434 },
    { 0 } };
