/* Overlay MAIN_SEL.BIN (menus de sélection), chargé à 0x8005AEA8 : vignettes de l'écran des options, menu des
 * options de la partie (GHOST, RULES, GHOST LOAD/SAVE/REPLAY, HANDICAP) et réserve d'objets (GsDOBJ2) des modèles
 * animés.
 * Pas réécrites ici : 0x80071448 (écran des options) et 0x80073CB8 (écran de la carte mémoire) : boucles d'écran qui
 * attendent la fin d'image (0x8005BFD0). */
#include "../game.h"

/* --- fonctions de l'exe (libgpu, libgs, son) */
#define GS_GET_ACTIVE_BUFF  0x8002E228u   /* tampon actif (0 ou 1) */
#define GS_INIT_COORD2      0x8002E628u   /* GsInitCoordinate2(super, coord) */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT            0x80028BDCu   /* GetClut(x, y) */
#define PLAY_SFX            0x80015BFCu   /* joue un bruitage (numéro, volume) */

/* --- fonctions de l'overlay */
#define DRAW_TEXT           0x8005E784u   /* main_sel_draw_text (ots, p, texte, x, y, couleur, police) */

/* --- variables de l'exe (réglages de la partie) */
#define GAME_MODE       0x80057420u   /* s32 : mode de jeu (3 : deux joueurs, 4 : câble de liaison) */
#define OPT_RULES       0x80057424u   /* s16 : règle à deux joueurs (0 BOOST, 1 TIME, 2 TRICK, 3 TOTAL : grille 2 x 2) */
#define OPT_HANDICAP    0x80057426u   /* s16 : HANDICAP (0 OFF, 1 ON) */
#define OPT_GHOST       0x80057428u   /* s16 : GHOST (0 OFF, 1 ON) */

/* --- variables de l'overlay */
#define PANEL3_PRIM     0x8007CFA8u  /* u32 : primitive en cours (panneau 3, vignettes) */
#define GHOST_ACTION    0x8007D118u  /* s16 : action sur le fantôme (0 LOAD, 1 SAVE, 2 REPLAY) */
#define GHOST_DATA_PTR  0x8007D178u  /* u32 : adresse des données du fantôme (premier mot nul : pas de fantôme) */
#define PAD1_PRESSED    0x8007D186u  /* u16 : boutons tout juste appuyés, manette 1 */
/* tables du menu des options (données de l'overlay) */
#define OPT_LABELS      0x8007A6F4u  /* 4 x 9 octets : nom de chaque ligne */
#define OPT_VALUES      0x8007A718u  /* 4 x 4 x 6 octets : valeurs possibles de chaque ligne */
#define OPT_DATA_NAMES  0x8007A778u  /* 2 x 6 octets : noms des deux emplacements de carte (DATA1, DATA2) */
#define OPT_VALUE_N     0x8007A784u  /* s16[4] : nombre de valeurs de chaque ligne */
#define OPT_POS         0x8007A78Cu  /* s16[4][2] : position (x, y) de chaque ligne */
#define OPT_VALUE_POS   0x8007A79Cu  /* s16[4][4][2] : position de chaque valeur, par rapport à sa ligne */
#define OPT_DATA_POS    0x8007A7DCu  /* s16[2][2] : position des deux emplacements, par rapport à la ligne 2 */

/* boutons */
#define PAD_TRIANGLE 0x0010
#define PAD_CIRCLE   0x0020
#define PAD_CROSS    0x0040
#define PAD_UP       0x1000
#define PAD_RIGHT    0x2000
#define PAD_DOWN     0x4000
#define PAD_LEFT     0x8000

/* état du menu des options : ligne (0..3) dans les 4 bits bas, plus : */
#define OPT_EDIT     0x0100           /* la ligne est ouverte : gauche / droite changent la valeur */
#define OPT_CARD     0x0400           /* choix de l'emplacement de carte (DATA1 / DATA2) */
#define OPT_DATA1    0x1000           /* emplacement DATA1 choisi */
#define OPT_DATA2    0x2000           /* emplacement DATA2 choisi */

/* chaîne la primitive p en tête de l'entrée ot_entry (adresse) d'une table d'ordre */
static void ot_link(u32 ot_entry, u32 p) {
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(ot_entry) & 0x00ffffffu));
    wr32(ot_entry, (rd32(ot_entry) & 0xff000000u) | (p & 0x00ffffffu));
}
/* première entrée de la table d'ordre du tampon db (tables : deux GsOT de 20 octets, +4 : entrées) */
static u32 ot_base(u32 tables, s16 db) { return rd32(tables + 20 * (u32)(s32)db + 4); }

/* en-tête POLY_FT4, page de texture et palette */
static void ft4_head(u32 p, u32 tpx, u32 tpy, u32 cx, u32 cy) {
    wr8(p + 3, 9); wr8(p + 7, 0x2C);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, tpx, tpy));
    wr16(p + 14, (u16)CALL2(GET_CLUT, cx, cy));
}
static void ft4_uv(u32 p, u8 u0, u8 v0, u8 u1, u8 v1) {
    wr8(p + 12, u0); wr8(p + 13, v0); wr8(p + 20, u1); wr8(p + 21, v0);
    wr8(p + 28, u0); wr8(p + 29, v1); wr8(p + 36, u1); wr8(p + 37, v1);
}
static void ft4_xy(u32 p, u32 x0, u32 y0, u32 x1, u32 y1) {
    wr16(p + 8, (u16)x0); wr16(p + 10, (u16)y0); wr16(p + 16, (u16)x1); wr16(p + 18, (u16)y0);
    wr16(p + 24, (u16)x0); wr16(p + 26, (u16)y1); wr16(p + 32, (u16)x1); wr16(p + 34, (u16)y1);
}
/* gris selon le mode de la vignette : claire (3 ou 10), sombre (11) ou normale */
static void mode_gray(u32 p, s16 mode) {
    u8 c = (mode == 3 || mode == 10) ? 127 : mode == 11 ? 50 : 76;
    wr8(p + 4, c); wr8(p + 5, c); wr8(p + 6, c);
}

/* ------------------------------------------------------------------------------------------------------------------
 * 0x8007021C : vignette 64 x 16 numéro `frame` (rangée du bas de la page 320, 256), coin haut gauche (x, y) - (160,
 * 128), éclairée selon `mode`, dans l'entrée 5 de l'OT ; renvoie la primitive suivante */
static u32 main_sel_draw_tab(u32 tables, u32 p, u32 x, u32 y, s16 mode, s16 frame) {
    SP -= 48;                         /* cadre du code d'origine */
    s16 db = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    wr32(PANEL3_PRIM, p);
    ft4_head(p, 320, 256, 960, 455);
    u8 u = (u8)(frame << 6);
    ft4_uv(p, u, 240, (u8)(u + 63), 255);
    ft4_xy(p, x - 160, y - 128, x - 96, y - 112);
    mode_gray(p, mode);
    ot_link(ot_base(tables, db) + 20, p);
    SP += 48;
    return p + 40;
}

/* 0x80070450 : cadre 112 x 24 numéro `kind` (0 à 2 : palette et place dans la page 576, 256), coin haut gauche
 * (x, y) - (160, 128), éclairé selon `mode`, dans l'entrée 5 de l'OT ; renvoie la primitive suivante */
static u32 main_sel_draw_box(u32 tables, u32 p, u32 x, u32 y, s16 mode, s16 kind) {
    static const s16 CLUT_X[3] = { 896, 928, 912 };     /* palette (x, y = 455) */
    static const u16 U[3] = { 0, 0, 112 }, V[3] = { 208, 232, 208 };
    SP -= 80;                         /* cadre du code d'origine (les trois tables y sont copiées) */
    s16 db = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    wr32(PANEL3_PRIM, p);
    ft4_head(p, 576, 256, (u32)(s32)CLUT_X[kind], 455);
    u8 u = (u8)U[kind], v = (u8)V[kind];
    ft4_uv(p, u, v, (u8)(u + 111), (u8)(v + 23));
    ft4_xy(p, x - 160, y - 128, x - 48, y - 104);
    mode_gray(p, mode);
    ot_link(ot_base(tables, db) + 20, p);
    SP += 80;
    return p + 40;
}

/* ------------------------------------------------------------------------------------------------------------------
 * Réserve d'objets des modèles animés : { GsDOBJ2 *objets ; s32 utilisés ; s32 max }. Un objet libre a l'id -1
 * (GsDOBJ2 : +0 attribut, +4 GsCOORDINATE2 *, +8 TMD, +12 id). */

/* 0x80074ED8 : prend un objet pour l'id `id` : le premier libre parmi les utilisés, sinon un nouveau tant qu'il en
 * reste ; le remet à zéro (attribut, TMD, coordonnées) ; renvoie l'objet, 0 si la réserve est pleine */
static u32 main_sel_obj_alloc(u32 pool, u32 id) {
    SP -= 32;                         /* cadre du code d'origine */
    s32 n = rds32(pool + 4);
    u32 obj = rd32(pool);
    s32 i = 0;
    u32 ret = 0;
    if (n > 0) {
        for (; i < n; i++, obj += 16)
            if (rds32(obj + 12) == -1) break;
    }
    if (n > 0 && i < rds32(pool + 4)) {
        ret = obj;
        if (rds32(obj + 12) == -1) {  /* objet libre repris */
            wr32(obj + 12, id); wr32(obj, 0); wr32(obj + 8, 0);
            CALL2(GS_INIT_COORD2, 0, rd32(obj + 4));
        }
    } else if (i < rds32(pool + 8)) { /* objet neuf au bout */
        s32 k = rds32(pool + 4);
        obj = rd32(pool) + 16 * (u32)k;
        wr32(pool + 4, (u32)(k + 1));
        wr32(obj, 0); wr32(obj + 8, 0); wr32(obj + 12, id);
        CALL2(GS_INIT_COORD2, 0, rd32(obj + 4));
        ret = obj;
    }
    SP += 32;
    return ret;
}

/* 0x80075068 : cherche dans un modèle TMD (model : en-tête sans son premier mot ; +4 nombre d'objets, objets de
 * 28 octets à +8) l'objet dont l'id (tableau ids, un mot par objet) vaut id ; 0 s'il n'y en a pas */
static u32 main_sel_find_object(u32 model, u32 ids, u32 id) {
    s32 n = rds32(model + 4);
    u32 obj = model + 8;
    for (; n > 0; n--, obj += 28, ids += 4)
        if (rd32(ids) == id) break;
    return n != 0 ? obj : 0;
}

/* 0x800750B0 : prépare une réserve de `max` objets (objs : GsDOBJ2[max], coords : GsCOORDINATE2[max] de 80 octets,
 * params : GsCOORD2PARAM[max] de 40 octets) : tous libres (id -1), aucun utilisé */
static void main_sel_obj_pool_init(u32 pool, u32 objs, u32 coords, u32 params, s32 max) {
    wr32(pool + 4, 0);
    wr32(pool, objs);
    wr32(pool + 8, (u32)max);
    for (s32 i = 0; i < max; i++, objs += 16, coords += 80, params += 40) {
        wr32(objs, 0x80000000u);      /* attribut : pas affiché */
        wr32(objs + 4, coords);
        wr32(coords + 68, params);    /* GsCOORDINATE2.param */
        wr32(objs + 8, 0);
        wr32(objs + 12, 0xFFFFFFFFu);
    }
}

/* ------------------------------------------------------------------------------------------------------------------
 * Menu des options de la partie : quatre lignes (GHOST, RULES, GHOST, HANDICAP) disposées en grille 2 x 2 */

/* ligne utilisable dans le mode de jeu : à deux (modes 3 et 4) RULES et HANDICAP, sinon les deux lignes GHOST */
static int opt_row_enabled(s16 row) {
    if (rd32(GAME_MODE) - 3 < 2) return !(row == 0 || row == 2);
    return !(row == 1 || row == 3);
}
/* texte avec main_sel_draw_text (dans le cadre déjà réservé : y, couleur et police dans les mots 4 à 6 de la pile) */
static u32 opt_text(u32 tables, u32 p, u32 text, s16 x, s16 y, u32 color) {
    wr32(SP + 16, (u32)(s32)y); wr32(SP + 20, color); wr32(SP + 24, 1);
    return CALL4(DRAW_TEXT, tables, p, text, (u32)(s32)x);
}

/* 0x80073038 : dessine le menu des options : nom de chaque ligne et ses valeurs (la valeur courante en blanc, sur les
 * lignes utilisables ; quand une ligne est ouverte ou que la carte est demandée, les autres lignes sont sombres),
 * puis les deux emplacements de carte (DATA1 / DATA2) si on en choisit un ; renvoie la primitive suivante */
static u32 main_sel_draw_options(u32 tables, u32 p, u16 state) {
    SP -= 352;                        /* cadre du code d'origine (les tables y sont copiées) */
    s16 cur[4];                       /* valeur courante de chaque ligne */
    cur[0] = rds16(OPT_GHOST) != 0;
    cur[1] = rds16(OPT_RULES);
    if (rd16(GHOST_ACTION) >= 3) wr16(GHOST_ACTION, 0);
    cur[2] = rds16(GHOST_ACTION);
    cur[3] = rds16(OPT_HANDICAP) != 0;
    int only_cur = (state & (OPT_EDIT | OPT_CARD)) != 0;
    s16 row_cur = (s16)(state & 15);

    for (s16 i = 0; i < 4; i++) {
        u32 pos = OPT_POS + 4 * (u32)i;
        int dark = only_cur && i != row_cur;
        u32 c = dark ? 2 : opt_row_enabled(i) ? 1 : 0;
        p = opt_text(tables, p, OPT_LABELS + 9 * (u32)i, rds16(pos), rds16(pos + 2), c);
        for (s16 j = 0; j < rds16(OPT_VALUE_N + 2 * (u32)i); j++) {
            u32 vp = OPT_VALUE_POS + 16 * (u32)i + 4 * (u32)j;
            c = dark ? 2 : (j == cur[i] && opt_row_enabled(i)) ? 1 : 0;
            p = opt_text(tables, p, OPT_VALUES + 24 * (u32)i + 6 * (u32)j,
                         (s16)(rd16(vp) + rd16(pos)), (s16)(rd16(vp + 2) + rd16(pos + 2)), c);
        }
    }
    if (state & OPT_CARD) {           /* emplacements de carte, sous la ligne 2 */
        u32 pos = OPT_POS + 8;
        int d1 = (state & OPT_DATA1) != 0;
        p = opt_text(tables, p, OPT_DATA_NAMES, (s16)(rd16(OPT_DATA_POS) + rd16(pos)),
                     (s16)(rd16(OPT_DATA_POS + 2) + rd16(pos + 2)), d1 ? 3 : 0);
        p = opt_text(tables, p, OPT_DATA_NAMES + 6, (s16)(rd16(OPT_DATA_POS + 4) + rd16(pos)),
                     (s16)(rd16(OPT_DATA_POS + 6) + rd16(pos + 2)), d1 ? 0 : 5);
    }
    SP += 352;
    return p;
}

static void sfx(u32 n) { CALL2(PLAY_SFX, n, 127); }
/* réglage oui / non : passe à 0 (gauche) ou à 1 (droite) avec un bruitage s'il change */
static void opt_set_off(u32 a) { if (rds16(a) != 0) { sfx(3); wr16(a, 0); } }
static void opt_set_on(u32 a)  { if (rds16(a) == 0) { sfx(3); wr16(a, (u16)(rd16(a) + 1)); } }

/* 0x80073734 : manette 1 sur le menu des options ; renvoie le nouvel état (ligne + OPT_EDIT / OPT_CARD…), -1 pour
 * quitter, -2 pour revoir le fantôme (REPLAY), -3 pour aller à la carte mémoire (LOAD / SAVE).
 * Lignes fermées : les flèches déplacent le curseur dans la grille 2 x 2, croix ouvre une ligne utilisable.
 * Ligne ouverte : gauche / droite (et haut / bas pour RULES) changent la valeur, croix referme. */
static s16 main_sel_options_input(u32 s) {
    SP -= 32;                         /* cadre du code d'origine */
    u16 pad = rd16(PAD1_PRESSED);
    u32 r = s, row = s & 15;
    if (pad & (PAD_TRIANGLE | PAD_CIRCLE)) {                  /* retour */
        if (s & OPT_EDIT) { sfx(4); r = row; }
        else if (s & OPT_CARD) { sfx(5); r = row | OPT_EDIT; }
        else { sfx(5); r = (u32)-1; }
    } else if (pad & PAD_CROSS) {                             /* validation */
        if (s & OPT_EDIT) {
            r = row;
            if (row != 2) sfx(4);
            else {                                            /* action sur le fantôme */
                s16 a = rds16(GHOST_ACTION);
                if (a >= 0 && a < 2) r = (u32)-3;
                else if (a == 2) {
                    if (rd32(rd32(GHOST_DATA_PTR)) == 0) { sfx(6); r = row | OPT_EDIT; }
                    else { sfx(4); r = (u32)-2; }
                }
            }
        } else if (opt_row_enabled((s16)s)) { sfx(4); r = s | OPT_EDIT; }
        else sfx(6);
    } else if (pad & PAD_UP) {
        if (s & OPT_EDIT) {
            if (row == 1 && rds16(OPT_RULES) >= 2) { sfx(3); wr16(OPT_RULES, (u16)(rd16(OPT_RULES) - 2)); }
        } else if (s & OPT_CARD) {
            if (s & OPT_DATA2) { sfx(3); r = (s & 0xfff) | OPT_DATA1; }
        } else if ((s16)s >= 2) { sfx(3); r = s - 2; }
    } else if (pad & PAD_DOWN) {
        if (s & OPT_EDIT) {
            if (row == 1 && rds16(OPT_RULES) < 2) { sfx(3); wr16(OPT_RULES, (u16)(rd16(OPT_RULES) + 2)); }
        } else if (s & OPT_CARD) {
            if (s & OPT_DATA1) { sfx(3); r = (s & 0xfff) | OPT_DATA2; }
        } else if ((s16)s < 2) { sfx(3); r = s + 2; }
    } else if (pad & PAD_LEFT) {
        if (s & OPT_EDIT) {
            switch (row) {
            case 0: opt_set_off(OPT_GHOST); break;
            case 1: {
                s16 v = rds16(OPT_RULES);
                if (v == 1 || v == 3) { sfx(3); wr16(OPT_RULES, (u16)(rd16(OPT_RULES) - 1)); }
                break;
            }
            case 2:
                if (rds16(GHOST_ACTION) > 0) { sfx(3); wr16(GHOST_ACTION, (u16)(rd16(GHOST_ACTION) - 1)); }
                break;
            case 3: opt_set_off(OPT_HANDICAP); break;
            }
        } else if (!(s & OPT_CARD) && ((s16)s == 1 || (s16)s == 3)) { sfx(3); r = s - 1; }
    } else if (pad & PAD_RIGHT) {
        if (s & OPT_EDIT) {
            switch (row) {
            case 0: opt_set_on(OPT_GHOST); break;
            case 1: {
                s16 v = rds16(OPT_RULES);
                if (v == 0 || v == 2) { sfx(3); wr16(OPT_RULES, (u16)(rd16(OPT_RULES) + 1)); }
                break;
            }
            case 2:
                if (rds16(GHOST_ACTION) < 2) { sfx(3); wr16(GHOST_ACTION, (u16)(rd16(GHOST_ACTION) + 1)); }
                break;
            case 3: opt_set_on(OPT_HANDICAP); break;
            }
        } else if (!(s & OPT_CARD) && ((s16)s == 0 || (s16)s == 2)) { sfx(3); r = s + 1; }
    }
    SP += 32;
    return (s16)r;
}

/* ------------------------------------------------------------------------------------------------------------------
 * Écran de la carte mémoire (chargement / sauvegarde du fantôme) : un cadre qui s'ouvre en 5 images, un message selon
 * l'état, et les opérations sur la carte. États : négatifs = erreurs rendues par la carte (-1 pas de carte, -2 pas
 * formatée…), 1 = fini, 2 = examen de la carte, 3 = lecture, 4 = écriture, 5 = formatage, 6 = « formater ? »,
 * 7 = « écraser ? », 8 = pas de fantôme sur la carte, 9 = écriture finie (attente), 10 = échec. */
#define CARD_SCAN       0x8001A60Cu   /* exe : examine la carte (tampon) : masque des emplacements où il y a un
                                         fantôme, ou erreur (-1 pas de carte, -2 pas formatée, -6) */
#define GHOST_LOAD      0x8001A8B4u   /* exe : lit le fantôme (emplacement, données) ; -1 : échec */
#define GHOST_SAVE      0x8001993Cu   /* exe : écrit le fantôme (emplacement, données, taille) ; -1 : échec */
#define CARD_FORMAT     0x80017F20u   /* exe : formate la carte du port 1 */
#define MS_BUTTON_BOX   0x8007472Cu   /* cadre d'un bouton (ots, p, x, y, largeur) ; renvoie la primitive suivante */
#define CARD_MSGS       0x8007A9C0u   /* u32[13] : messages de l'écran de la carte (copiés sur la pile à l'origine) */
#define S_HIT_ANY       0x8007A9F4u   /* "Hit any Button." */
#define S_OK_CANCEL     0x8007AA18u   /* "OK    CANCEL" */
#define CARD_TIMER      0x8007D100u   /* s16 : images d'attente après l'écriture (31) */
#define CARD_FADE       0x8007D104u   /* s16 : images depuis l'ouverture du cadre (0..3 ; boutons lus à 3) */
#define CARD_OPEN       0x8007D108u   /* s16 : ouverture du cadre (0..5) */
#define CARD_SLOTS      0x8007D11Cu   /* s16 : résultat de CARD_SCAN (bit 0 : DATA1, bit 1 : DATA2) */
#define CARD_DIR        0x8007D120u   /* tampon de CARD_SCAN (2 x 16 octets) */
#define GHOST_SIZE      15504         /* taille du fichier du fantôme */

/* message de l'état st : seul, suivi de « Hit any Button. », ou suivi des boutons OK / CANCEL */
enum { MSG_NONE, MSG_ONE, MSG_HIT, MSG_ASK };
static u32 card_draw_message(u32 tables, u32 p, s16 st) {
    static const s8 MSG[17]  = { 9, -1, 9, 3, 2, 1, -1, -1, 0, 7, 6, 5, 4, 10, 8, 11, 12 };   /* états -6..10 */
    static const u8 KIND[17] = { MSG_HIT, MSG_NONE, MSG_HIT, MSG_HIT, MSG_HIT, MSG_HIT, MSG_NONE, MSG_NONE, MSG_ONE,
                                 MSG_ONE, MSG_ONE, MSG_ONE, MSG_ASK, MSG_ASK, MSG_HIT, MSG_ONE, MSG_HIT };
    u32 k = (u32)(s32)(s16)(st + 6);
    if (k >= 17 || KIND[k] == MSG_NONE) return p;
    p = opt_text(tables, p, rd32(CARD_MSGS + 4 * (u32)MSG[k]), 20, 107, 1);
    if (KIND[k] == MSG_HIT) p = opt_text(tables, p, S_HIT_ANY, 20, 119, 1);
    if (KIND[k] == MSG_ASK) {
        p = opt_text(tables, p, S_OK_CANCEL, 84, 121, 1);
        wr32(SP + 16, 64); p = CALL4(MS_BUTTON_BOX, tables, p, 132, 119);
        wr32(SP + 16, 48); p = CALL4(MS_BUTTON_BOX, tables, p, 212, 119);
    }
    return p;
}

/* nouvel état ; le cadre se rouvre */
static void card_reset(void) { wr16(CARD_FADE, 0); wr16(CARD_OPEN, 0); }
static void card_set(u32 st, u32 v) { wr16(st, (u16)v); card_reset(); }

/* boutons et opérations sur la carte, une fois le message affiché */
static void card_update(u32 st, s16 slot) {
    u32 k = (u32)(s32)(s16)(rd16(st) + 6);
    if (k >= 17) return;
    u16 pad = rd16(PAD1_PRESSED);
    switch ((s32)k - 6) {
    case -6: case -4: case -3: case -1: case 8: case 10:     /* message : un bouton pour finir */
        if (pad) card_set(st, 1);
        break;
    case -2:                                                  /* carte pas formatée : proposer le formatage */
        if (pad) card_set(st, 6);
        break;
    case 2: {                                                 /* examen de la carte */
        u32 v = CALL1(CARD_SCAN, CARD_DIR);
        wr16(CARD_SLOTS, (u16)v);
        if ((s16)v == 0) card_set(st, rds16(GHOST_ACTION) == 0 ? 8 : 0);   /* rien à lire (LOAD) */
        else if ((s16)v > 0) card_set(st, 0);
        else { wr16(st, (u16)v); wr16(CARD_SLOTS, 0); card_reset(); }        /* erreur de la carte */
        break;
    }
    case 3: {                                                 /* lecture du fantôme */
        u32 v = CALL2(GHOST_LOAD, (u32)(s32)slot, rd32(GHOST_DATA_PTR));
        wr16(st, (u16)v);
        if ((s16)v == -1) wr16(st, 10);
        card_reset();
        break;
    }
    case 4: {                                                 /* écriture du fantôme */
        u32 v = CALL3(GHOST_SAVE, (u32)(s32)slot, rd32(GHOST_DATA_PTR), GHOST_SIZE);
        wr16(st, (u16)v);
        if ((s16)v >= 0) {
            wr16(CARD_SLOTS, (u16)CALL1(CARD_SCAN, CARD_DIR));
            wr16(CARD_TIMER, 0);
            wr16(st, 9);
        } else if ((s16)v == -1) wr16(st, 10);
        card_reset();
        break;
    }
    case 5:                                                   /* formatage, puis nouvel examen */
        CALL0(CARD_FORMAT);
        card_set(st, 2);
        break;
    case 6:                                                   /* formater ? */
        if (pad & PAD_CROSS) card_set(st, 5);
        if (pad & (PAD_TRIANGLE | PAD_CIRCLE)) card_set(st, 1);
        break;
    case 7:                                                   /* écraser ? */
        if (pad & PAD_CROSS) card_set(st, 4);
        if (pad & (PAD_TRIANGLE | PAD_CIRCLE)) card_set(st, 0);
        break;
    case 9:                                                   /* écriture finie : 31 images */
        wr16(CARD_TIMER, (u16)(rd16(CARD_TIMER) + 1));
        if (rds16(CARD_TIMER) >= 31) card_set(st, 0);
        else wr16(st, 9);
        break;
    default:
        break;
    }
}

/* 0x80073FB0 : une image de l'écran de la carte mémoire (st : s16 état, slot : emplacement 0 ou 1) : message de
 * l'état (une fois le cadre ouvert), cadre bleu semi-transparent qui s'ouvre au centre de l'écran, puis boutons et
 * opérations sur la carte ; renvoie la primitive suivante */
static u32 main_sel_card_frame(u32 tables, u32 p, u32 st, s16 slot) {
    SP -= 120;                        /* cadre du code d'origine (table des messages copiée) */
    if (rds16(CARD_OPEN) < 5) {
        wr16(CARD_OPEN, (u16)(rd16(CARD_OPEN) + 1));
        wr16(CARD_FADE, 0);
    } else {
        p = card_draw_message(tables, p, (s16)rd16(st));
        wr16(CARD_FADE, (u16)(rd16(CARD_FADE) + 1));
        if (rds16(CARD_FADE) >= 3) wr16(CARD_FADE, 3);
    }
    s16 db = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    /* POLY_F4 semi-transparent, 60 x 6 pixels par étape d'ouverture, autour de (0, -8) */
    u32 q = p;
    wr8(q + 3, 5); wr8(q + 7, 0x28);
    wr8(q + 4, 133); wr8(q + 5, 191); wr8(q + 6, 221);
    wr8(q + 7, rd8(q + 7) | 2);
    s32 d = rds16(CARD_OPEN);
    u16 w = (u16)(d * 30), h = (u16)(d * 3);
    wr16(q + 8, (u16)-w);  wr16(q + 10, (u16)(-8 - h));
    wr16(q + 12, w);       wr16(q + 14, (u16)(-8 - h));
    wr16(q + 16, (u16)-w); wr16(q + 18, (u16)(h - 8));
    wr16(q + 20, w);       wr16(q + 22, (u16)(h - 8));
    ot_link(ot_base(tables, db) + 20, q);
    p = q + 24;
    if (rds16(CARD_FADE) >= 3) card_update(st, slot);
    SP += 120;
    return p;
}

static void main_sel_card_frame_(void) { V0 = main_sel_card_frame(A0, A1, A2, (s16)A3); }
static void main_sel_draw_options_(void)  { V0 = main_sel_draw_options(A0, A1, (u16)A2); }
static void main_sel_options_input_(void) { V0 = (u32)(s32)main_sel_options_input(A0); }
static void main_sel_draw_tab_(void) {
    V0 = main_sel_draw_tab(A0, A1, A2, A3, (s16)game_arg(4), (s16)game_arg(5));
}
static void main_sel_draw_box_(void) {
    V0 = main_sel_draw_box(A0, A1, A2, A3, (s16)game_arg(4), (s16)game_arg(5));
}
static void main_sel_obj_alloc_(void)     { V0 = main_sel_obj_alloc(A0, A1); }
static void main_sel_find_object_(void)   { V0 = main_sel_find_object(A0, A1, A2); }
static void main_sel_obj_pool_init_(void) { main_sel_obj_pool_init(A0, A1, A2, A3, rds32(SP + 16)); }

const GameFn game_main_sel_e[] = {
    { 0x8007021C, 141, 0x16991715, main_sel_draw_tab_,       "main_sel_draw_tab",       OUT_V0, 198 },
    { 0x80070450, 173, 0xDF1A05B2, main_sel_draw_box_,       "main_sel_draw_box",       OUT_V0, 229 },
    { 0x80073038, 447, 0x54B90D49, main_sel_draw_options_,   "main_sel_draw_options",   OUT_V0, 21817 },
    { 0x80073734, 353, 0xCAE7ED4D, main_sel_options_input_,  "main_sel_options_input",  OUT_V0, 103 },
    { 0x80073FB0, 479, 0x39C40745, main_sel_card_frame_,     "main_sel_card_frame",     OUT_V0, 1834 },
    { 0x80074ED8,  60, 0x82335C4C, main_sel_obj_alloc_,      "main_sel_obj_alloc",      OUT_V0, 149 },
    { 0x80075068,  18, 0x4EEA6E7A, main_sel_find_object_,    "main_sel_find_object",    OUT_V0, 61 },
    { 0x800750B0,  26, 0xB59A2DD6, main_sel_obj_pool_init_,  "main_sel_obj_pool_init",  0,      374 },
    { 0 } };
