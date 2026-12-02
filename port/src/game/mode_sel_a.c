/* Écran de choix du mode de jeu (overlay MODE_SEL.BIN, chargé à 0x8005AEA8) : lecture des manettes, curseur du menu,
 * codes secrets, mise en route de l'affichage, fond, quadrillage, cadre, cartes des lignes, aperçu animé et titre défilant en lettres tournées.
 *
 * Boutons (bits des mots de manette, comme dans la libetc de Sony) : 0x1000 haut, 0x4000 bas, 0x8000 gauche,
 * 0x2000 droite, 0x10 triangle, 0x20 rond, 0x40 croix, 0x80 carré, 0x04 L1, 0x08 R1, 0x800 START.
 *
 * État du curseur (s16, passé d'une fonction à l'autre) : bits 0-3 = ligne du menu, 0x10 / 0x20 = choix de la
 * sous-option (gauche / droite), 0x4000 = retour demandé, 0x8000 = ligne validée (sous-menu ouvert). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define PLAY_SFX        0x80015BFCu   /* (son, volume) : bruitage du menu */
#define PLAY_VOICE      0x80015EA4u   /* (0x20000, n) : voix/son du CD (utilisé pour les codes secrets) */
#define READ_PADS       0x8001B51Cu   /* ReadPads(port, 0) : boutons du port, 0xFFFF0000 si pas de manette */
#define MALLOC          0x8001F270u
#define GET_TPAGE       0x80028B0Cu   /* GetTPage(mode, abr, x, y) */
#define GET_CLUT        0x80028BDCu   /* GetClut(x, y) */
#define GET_GRAPH_TYPE  0x800297A0u
#define DRAW_SYNC       0x800298B8u
#define LOAD_IMAGE      0x80029B7Cu
#define GS_INIT_GRAPH   0x800127C0u   /* (largeur, hauteur) : mise en route de l'affichage (libgs) */
#define GS_GET_ACTIVE_BUFF 0x8002E228u
#define GS_SET_PROJECTION  0x8002EF10u
#define GS_SET_FLAT_LIGHT  0x8002EF40u   /* (n, GsF_LIGHT *) */
#define GS_SET_LIGHT_MODE  0x8002F504u
#define GS_SET_AMBIENT     0x8002F710u
#define GS_CLEAR_OT        0x8002F77Cu   /* (offset, point, GsOT *) */
#define GS_SET_WORK_BASE   0x8002F820u
#define GS_SET_REF_VIEW2   0x8002F830u   /* (GsRVIEW2 *) */
#define STRLEN          0x80044CF0u
#define RAND            0x80044D30u
#define ROT_MATRIX      0x8002077Cu   /* RotMatrix(SVECTOR *, MATRIX *) */
#define APPLY_MATRIX_SV 0x8001FFECu   /* ApplyMatrixSV(m, v, r) */
#define MODE_SEL_DRAW_LETTER 0x80063E80u

/* ---- variables de l'exe ---- */
#define G_RIDER         0x80057408u   /* s16 : surfeur choisi */
#define G_JACKET        0x8005740Cu   /* s16 : tenue */
#define G_740E          0x8005740Eu   /* s16 : remis à 0 avec la tenue (mode 3, choix 2) */
#define G_7416          0x80057416u   /* s16 */
#define G_7418          0x80057418u   /* s16 */
#define G_EVENT         0x8005741Cu   /* s16 : épreuve / piste de départ du mode choisi */
#define G_NEXT_MODE     0x80057420u   /* s32 : mode de jeu choisi (programme suivant) */
#define G_HIDDEN_OUTFIT 0x8005742Au   /* s16 : tenue cachée débloquée (code à boutons) */
#define G_742C          0x8005742Cu   /* s16 : option secrète (L1 à la validation) */
#define G_MIRROR        0x8005742Eu   /* s16 : pistes en miroir (R1 à la validation) */
#define G_SQUARE_SECRET 0x80057430u   /* s16 : code « carré x4 » réussi */
#define G_7432          0x80057432u   /* s16 : posé à 10 avec G_742C */
#define G_UNLOCK_MIRROR 0x80057444u   /* s16 : le mode miroir est débloqué */
#define G_UNLOCK_742C   0x80057446u   /* s16 : l'option de G_742C est débloquée */

/* ---- manettes (copies 16 bits pour le jeu) ---- */
#define PAD1_HELD       0x800832BAu   /* u16 : boutons tenus, manette 1 */
#define PAD2_HELD       0x800832BCu
#define PAD1_REPEAT     0x800832BEu   /* u16 : appuis avec répétition automatique */
#define PAD2_REPEAT     0x800832C0u
#define PAD1_PRESSED    0x800832C2u   /* u16 : boutons tout juste enfoncés */
#define PAD2_PRESSED    0x800832C4u
#define SCREEN_DIM      0x800832C6u   /* u16 : non nul = écran assombri (lettres, panneaux) */

/* ---- variables de l'overlay ---- */
#define MENU_ITEM       0x80070B2Cu   /* s16 : ligne du curseur de l'écran des modes (titre défilant) */
#define CODE1_TIMER     0x80071A88u   /* code secret n° 1 (suite de 7 lignes du menu) : */
#define CODE1_LAST      0x80071A8Cu   /*   temps, dernière ligne vue, nombre de lignes notées, */
#define CODE1_COUNT     0x80071A90u
#define CODE1_SEQ       0x80071A94u   /*   les 8 dernières lignes (s16) */
#define CODE1_REF       0x800701DCu   /*   suite attendue (7 s16) */
#define BTNCODE_STEP    0x80071AA4u   /* code à boutons (tenue cachée) : étape (0..6), */
#define BTNCODE_SUB     0x80071AA8u   /*   bouton dans l'étape (0..2), */
#define BTNCODE_TIMER   0x80071AACu   /*   temps depuis le dernier bon bouton */
#define BTNCODE_REF     0x800701ECu   /*   6 étapes de 3 masques u16 (0 = fin de l'étape) */
#define CODE2_TIMER     0x80071AB0u   /* code secret n° 2 : même forme que le n° 1 */
#define CODE2_LAST      0x80071AB4u
#define CODE2_COUNT     0x80071AB8u
#define CODE2_SEQ       0x80071ABCu
#define CODE2_REF       0x80070210u
#define SQUARE_COUNT    0x80071ACCu   /* s16 : appuis sur carré (code « carré x4 ») */
#define OT_TAGS         0x80071AD0u   /* 2 pointeurs : tables d'ordre (16 entrées) des deux tampons */
#define PACKET_BUF      0x80071AD8u   /* 2 pointeurs : zones de primitives (24000 octets) des deux tampons */
#define FNT_FLUSH_ON    0x80071AE0u   /* s16 */
#define PAD_REPEAT_CNT  0x80071AE4u   /* s16 : images depuis le dernier changement des boutons tenus */
#define PAD2_ABSENT     0x80071AE8u   /* s16 : -1 si pas de manette 2 */
#define PAD_PRESSED     0x80071AECu   /* u32 : boutons enfoncés (manette 2 en haut) */
#define PAD_REPEAT      0x80071AF0u   /* u32 : enfoncés, ou tenus après 9 images */
#define PAD_HELD        0x80071AF4u   /* u32 : tenus */
#define PAD_1AF8        0x80071AF8u   /* u32 : remis à 0 au départ */
#define VSYNC_RATE      0x80071AFCu   /* s16 : VSync entre deux images (2) */
#define TITLE_SCROLL_X  0x80071B08u   /* s16 : position du titre défilant */
#define PRIM_CUR        0x80071B54u   /* adresse de la primitive en cours de remplissage */
#define TITLE_STRINGS   0x80070260u   /* 6 pointeurs : titres des lignes du menu */

/* chaîne la primitive p (len mots) en tête de la dernière entrée (15) de la table d'ordre du tampon actif */
/* les adaptateurs prennent le cadre de pile de la fonction d'origine (même taille), pour que les fonctions appelées
 * travaillent à la même place de la pile (et y laissent les mêmes restes) */
#define FRAME(n, stmt) SP -= (n); stmt SP += (n);

/* chaîne la primitive p en tête de l'entrée « entry » (0..15) de la table d'ordre du tampon buf (ot_pair : 2 GsOT) */
static void ot_link(u32 ot_pair, s16 buf, int entry, u32 p) {
    u32 org = rd32(ot_pair + 20 * buf + 4);
    wr32(p, (rd32(p) & 0xff000000) | (rd32(org + 4 * entry) & 0x00ffffff));
    org = rd32(ot_pair + 20 * buf + 4);
    wr32(org + 4 * entry, (rd32(org + 4 * entry) & 0xff000000) | (p & 0x00ffffff));
}
static void ot_link_last(u32 ot_pair, s16 buf, u32 p, u32 unused) { (void)unused; ot_link(ot_pair, buf, 15, p); }

/* DR_TPAGE (2 mots) en p : page de texture (mode, x, y) avec le bit de tramage, chaînée dans l'entrée ; les bits gardés
 * dépendent du type de GPU (comme SetDrawTPage) ; renvoie l'adresse qui suit */
static u32 dr_tpage_add(u32 ot_pair, s16 buf, int entry, u32 p, u32 mode, s16 x, s16 y) {
    wr8(p + 3, 1);
    u32 cmd;
    if (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2)
        cmd = 0xE1001000u | (CALL4(GET_TPAGE, mode, 0, (u32)(s32)x, (u32)(s32)y) & 0x27ff);
    else
        cmd = 0xE1000400u | (CALL4(GET_TPAGE, mode, 0, (u32)(s32)x, (u32)(s32)y) & 0x9ff);
    wr32(p + 4, cmd);
    ot_link(ot_pair, buf, entry, p);
    return p + 8;
}

/* SPRT (5 mots) en p, gris moyen (127) ; code 0x64 opaque, 0x66 semi-transparent */
static void sprt_set(u32 p, u8 code, u32 clut, u8 u, u8 v, s16 x, s16 y, s16 w, s16 h) {
    wr8(p + 3, 4); wr8(p + 7, code);
    wr8(p + 4, 127); wr8(p + 5, 127); wr8(p + 6, 127);
    wr16(p + 14, (u16)clut);
    wr8(p + 12, u); wr8(p + 13, v);
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y); wr16(p + 16, (u16)w); wr16(p + 18, (u16)h);
}

/* commence un POLY_FT4 (10 mots) en p (gardé dans PRIM_CUR) : page de texture et CLUT ; renvoie p */
static u32 ft4_begin(u32 p, u32 tp_mode, u32 abr, s16 tpx, s16 tpy, s16 cx, s16 cy) {
    wr32(PRIM_CUR, p);
    u32 q = rd32(PRIM_CUR);
    wr8(q + 3, 9); wr8(q + 7, 0x2C);
    wr16(q + 22, (u16)CALL4(GET_TPAGE, tp_mode, abr, (u32)(s32)tpx, (u32)(s32)tpy));
    wr16(q + 14, (u16)CALL2(GET_CLUT, (u32)(s32)cx, (u32)(s32)cy));
    return q;
}
static void ft4_rgb(u32 q, u8 s) { wr8(q + 4, s); wr8(q + 5, s); wr8(q + 6, s); }
static void ft4_semi(u32 q, int on) { wr8(q + 7, on ? rd8(q + 7) | 2 : rd8(q + 7) & 0xfd); }
/* coins (u0, v0) - (u1, v1) de la texture */
static void ft4_uv(u32 q, u8 u0, u8 v0, u8 u1, u8 v1) {
    wr8(q + 12, u0); wr8(q + 13, v0); wr8(q + 20, u1); wr8(q + 21, v0);
    wr8(q + 28, u0); wr8(q + 29, v1); wr8(q + 36, u1); wr8(q + 37, v1);
}
/* rectangle (x0, y0) - (x1, y1) à l'écran */
static void ft4_xy(u32 q, u16 x0, u16 y0, u16 x1, u16 y1) {
    wr16(q + 8, x0);  wr16(q + 10, y0); wr16(q + 16, x1); wr16(q + 18, y0);
    wr16(q + 24, x0); wr16(q + 26, y1); wr16(q + 32, x1); wr16(q + 34, y1);
}
/* éclairage des lettres et panneaux : sombre quand l'écran est assombri */
static u8 dim_shade(void) { return rd16(SCREEN_DIM) ? 19 : 63; }

/* 0x8005C2A4 : retient le mode choisi (ligne du menu, sous-option 1 ou 2) : mode suivant et épreuve de départ */
static void mode_sel_set_result(s16 item, s16 choice) {
    switch ((u32)item) {
    case 0:
        wr32(G_NEXT_MODE, 0);
        if (choice == 1) wr16(G_EVENT, 0);
        break;
    case 1:
        if (choice == 1) { wr32(G_NEXT_MODE, 5); wr16(G_EVENT, 10); }
        else             { wr32(G_NEXT_MODE, 6); wr16(G_EVENT, 13); }
        break;
    case 2:
        wr32(G_NEXT_MODE, 7); wr16(G_EVENT, 14);
        break;
    case 3:
        if (choice == 1) wr32(G_NEXT_MODE, 2);
        else if (choice == 2) {
            wr32(G_NEXT_MODE, 3);
            wr16(G_JACKET, 0); wr16(G_740E, 0); wr16(G_7416, 1); wr16(G_7418, 1);
        } else wr32(G_NEXT_MODE, 4);
        wr16(G_EVENT, 0);
        break;
    case 4:
        wr16(G_EVENT, 15); wr32(G_NEXT_MODE, 8);
        break;
    default:
        break;
    }
}
static void mode_sel_set_result_(void) { mode_sel_set_result((s16)A0, (s16)A1); }

/* 0x8005C400 : fond d'écran : deux sprites 8 bits de 160 x 256 (ou 240 si tv240), chacun suivi de son changement de
 * page de texture, dans la dernière entrée de la table d'ordre ; renvoie l'adresse qui suit */
static u32 mode_sel_draw_background(u32 ot_pair, u32 p, u32 tv240) {
    static const s16 tp_x[2] = { 832, 896 }, u0[2] = { 64, 96 }, x0[2] = { -160, 0 };
    s16 h = (s16)tv240 ? 240 : 256, y0 = (s16)tv240 ? -120 : -128;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (int i = 0; i < 2; i++) {
        sprt_set(p, 0x64, CALL2(GET_CLUT, 768, 511), (u8)u0[i], 0, x0[i], y0, 160, h);
        ot_link(ot_pair, buf, 15, p);
        p = dr_tpage_add(ot_pair, buf, 15, p + 20, 1, tp_x[i], 0);
    }
    return p;
}
static void mode_sel_draw_background_(void) { FRAME(136, V0 = mode_sel_draw_background(A0, A1, A2);) }

/* 0x8005C968 : mise en route de l'affichage du menu : libgs, deux tables d'ordre (ot_pair : 2 GsOT de 20 octets),
 * deux zones de primitives, caméra, lumières ; remet à zéro l'état des manettes */
static void mode_sel_init_graphics(u32 ot_pair) {
    CALL2(GS_INIT_GRAPH, 320, 256);
    CALL1(GS_SET_PROJECTION, 512);
    u32 view = SP + 64, light = SP + 16;
    wr32(view, 0); wr32(view + 4, 0); wr32(view + 8, (u32)-1000);   /* GsRVIEW2 : point de vue (0, 0, -1000) */
    for (int k = 3; k < 8; k++) wr32(view + 4 * k, 0);
    CALL1(GS_SET_REF_VIEW2, view);
    for (int i = 0; i < 2; i++) {
        wr32(OT_TAGS + 4 * i, CALL1(MALLOC, 64));
        u32 ot = ot_pair + 20 * i;                           /* GsOT : length, org, offset, point, tag */
        wr32(ot, 4); wr32(ot + 12, 0); wr32(ot + 8, 0);
        wr32(ot + 4, rd32(OT_TAGS + 4 * i));
        wr32(ot + 16, rd32(OT_TAGS + 4 * i) + 60);
    }
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL3(GS_CLEAR_OT, 0, 0, ot_pair + 20 * buf);
    wr32(PACKET_BUF, CALL1(MALLOC, 24000));
    wr32(PACKET_BUF + 4, CALL1(MALLOC, 24000));
    CALL1(GS_SET_WORK_BASE, rd32(PACKET_BUF + 4 * buf));
    wr16(VSYNC_RATE, 2);
    wr16(FNT_FLUSH_ON, 0);
    CALL1(GS_SET_LIGHT_MODE, 0);
    /* lumière 0 : direction (0, 0, 1), blanc moyen ; les lumières 1 et 2 prennent ce qui est sur la pile */
    wr32(light + 8, 1); wr32(light, 0); wr32(light + 4, 0);
    wr8(light + 12, 127); wr8(light + 13, 127); wr8(light + 14, 127);
    for (int i = 0; i < 3; i++) CALL2(GS_SET_FLAT_LIGHT, (u32)i, light + 16 * i);
    CALL3(GS_SET_AMBIENT, 2048, 2048, 2048);
    wr32(PAD_PRESSED, 0); wr32(PAD_HELD, 0); wr32(PAD_1AF8, 0);
    wr16(SCREEN_DIM, 0); wr16(PAD1_PRESSED, 0); wr16(PAD1_HELD, 0); wr16(PAD2_PRESSED, 0); wr16(PAD2_HELD, 0);
    wr16(PAD1_REPEAT, 0); wr16(PAD2_REPEAT, 0);
}
static void mode_sel_init_graphics_(void) { FRAME(112, mode_sel_init_graphics(A0);) }

/* 0x8005CCE4 : lit les deux manettes : boutons tenus, tout juste enfoncés, et répétés (après 9 images tenues) */
static void mode_sel_read_pads(void) {
    SP -= 40;
    u32 held = CALL2(READ_PADS, 0, 0);
    if (held == 0xFFFF0000u) held = 0;
    u32 pad2 = CALL2(READ_PADS, 1, 0);
    wr16(PAD2_ABSENT, pad2 == 0xFFFF0000u ? 0xFFFF : 0);
    held += pad2 << 16;
    u32 prev = rd32(PAD_HELD);
    u32 pressed = (held ^ prev) & held;
    wr32(PAD_PRESSED, pressed);
    wr32(PAD_REPEAT, pressed);
    s16 cnt = rds16(PAD_REPEAT_CNT);
    if (cnt >= 9) wr32(PAD_REPEAT, held);
    else wr16(PAD_REPEAT_CNT, (u16)(cnt + 1));
    if (prev != held) wr16(PAD_REPEAT_CNT, 0);
    u32 repeat = rd32(PAD_REPEAT);
    pressed = rd32(PAD_PRESSED);
    wr16(PAD2_HELD, (u16)(held >> 16));
    wr32(PAD_HELD, held);
    wr16(PAD1_HELD, (u16)held);
    wr16(PAD1_PRESSED, (u16)pressed);
    wr16(PAD1_REPEAT, (u16)repeat);
    wr16(PAD2_PRESSED, (u16)(pressed >> 16));
    wr16(PAD2_REPEAT, (u16)(repeat >> 16));
    SP += 40;
}

/* codes secrets n° 1 et 2 (0x8005CE20, 0x8005D238) : note les lignes successives du curseur ; quand les 7 dernières
 * forment la suite attendue, renvoie le temps mis (images, non nul) ; la ligne 3 seule recommence la saisie, comme
 * un temps de plus de 120 images. */
typedef struct { u32 timer, last, count, seq, ref; } SeqCode;
static const SeqCode CODE1 = { CODE1_TIMER, CODE1_LAST, CODE1_COUNT, CODE1_SEQ, CODE1_REF };
static const SeqCode CODE2 = { CODE2_TIMER, CODE2_LAST, CODE2_COUNT, CODE2_SEQ, CODE2_REF };

static void seq_restart(const SeqCode *c, u16 item) {
    wr16(c->count, 0); wr16(c->seq, item); wr16(c->count, 1); wr16(c->timer, 0);
}
static s16 seq_code_check(const SeqCode *c, u32 cursor) {
    u16 item;
    u16 result = 0;
    if ((s16)cursor == 3 && rds16(c->count) < 6) {
        item = (u16)cursor;
        seq_restart(c, item);
    } else {
        item = cursor & 0xf;
        if (rds16(c->last) != (s16)item) {
            s16 n = rds16(c->count);
            wr16(c->count, (u16)(n + 1));
            wr16(c->seq + 2 * n, item);
            if ((s16)(n + 1) >= 8) wr16(c->count, 0);
        }
    }
    wr16(c->last, item);
    s16 n = rds16(c->count);
    wr16(c->timer, (u16)(rd16(c->timer) + 1));
    if (n == 7) {
        int i = 0;
        while (i < 7 && rds16(c->seq + 2 * i) == rds16(c->ref + 2 * i)) i++;
        if (i == 7) result = rd16(c->timer);
    }
    if (rds16(c->timer) >= 121) {
        result = 0;
        seq_restart(c, item);
        wr16(c->last, item);
    }
    return (s16)result;
}
static void mode_sel_code1_(void) { V0 = (u32)(s32)seq_code_check(&CODE1, A0); }
static void mode_sel_code2_(void) { V0 = (u32)(s32)seq_code_check(&CODE2, A0); }

/* 0x8005D008 : code à boutons de la tenue cachée : 6 étapes de 1 à 3 boutons (16 images au plus entre deux) ;
 * reset non nul : recommence */
static void mode_sel_button_code(s16 reset) {
    if (reset) { wr16(BTNCODE_STEP, 0); wr16(BTNCODE_SUB, 0); wr16(BTNCODE_TIMER, 0); }
    if (rds16(G_HIDDEN_OUTFIT)) return;
    u16 pressed = rd16(PAD1_PRESSED);
    if (pressed) {
        s16 step = rds16(BTNCODE_STEP), sub = rds16(BTNCODE_SUB);
        u32 row = BTNCODE_REF + 6 * step;
        if (rd16(row + 2 * sub) & pressed) {
            s16 next = (s16)(sub + 1);
            wr16(BTNCODE_SUB, (u16)next);
            wr16(BTNCODE_TIMER, 0);
            if (next == 3 || rd16(row + 2 * next) == 0) {          /* étape finie */
                wr16(BTNCODE_STEP, (u16)(step + 1));
                wr16(BTNCODE_SUB, 0);
                CALL2(PLAY_VOICE, 0x20000, 1);
                if (rds16(BTNCODE_STEP) == 6) {
                    CALL2(PLAY_VOICE, 0x20000, 1);
                    wr16(G_HIDDEN_OUTFIT, 1);
                }
            }
        } else wr16(BTNCODE_SUB, 0);
    }
    u16 t = (u16)(rd16(BTNCODE_TIMER) + 1);
    wr16(BTNCODE_TIMER, t);
    if ((s16)t >= 16) { wr16(BTNCODE_SUB, 0); wr16(BTNCODE_TIMER, 0); }
}
static void mode_sel_button_code_(void) { FRAME(80, mode_sel_button_code((s16)A0);) }

/* 0x8005D420 : code « carré x4 » : sur la ligne 3 avec une sous-option choisie, compte les appuis sur carré */
static void mode_sel_square_code(u32 cursor) {
    if ((cursor & 0xf) == 3 && (cursor & 0x30)) {
        if (rd16(PAD1_PRESSED) & 0x80) wr16(SQUARE_COUNT, (u16)(rd16(SQUARE_COUNT) + 1));
        if (rds16(SQUARE_COUNT) == 4) { wr16(G_SQUARE_SECRET, 1); return; }
    } else wr16(SQUARE_COUNT, 0);
    wr16(G_SQUARE_SECRET, 0);
}
static void mode_sel_square_code_(void) { mode_sel_square_code(A0); }

/* 0x8005E908 : dessine le menu : décor et lignes (fonctions de l'overlay), puis le titre de la ligne en cours qui
 * défile de droite à gauche, en lettres tournées */
#define MS_DRAW_E1 0x8005EC04u
#define MS_DRAW_E2 0x8005FD68u
#define MS_DRAW_E3 0x80060EDCu
#define MS_DRAW_E4 0x800612E0u
#define MS_DRAW_E5 0x800624B8u
#define MS_DRAW_E6 0x80064200u
static u32 mode_sel_draw_menu(u32 ot_pair, u32 p, u32 cursor) {
    u32 item = cursor & 0xf;
    s16 len;
    u32 rot = SP + 48;                                   /* SVECTOR des lettres : (0, 0, -348) */
    wr16(rot, 0); wr16(rot + 2, 0); wr16(rot + 4, (u16)-348);
    if (rds16(MENU_ITEM) != (s16)item) { wr16(TITLE_SCROLL_X, 228); wr16(MENU_ITEM, (u16)item); }
    int no_title = item - 6 < 2;
    len = no_title ? 0 : (s16)CALL1(STRLEN, rd32(TITLE_STRINGS + 4 * item));
    s16 c16 = (s16)cursor;
    p = CALL3(MS_DRAW_E1, ot_pair, p, (u32)(s32)c16);
    p = CALL3(MS_DRAW_E2, ot_pair, p, (u32)(s32)c16);
    p = CALL3(MS_DRAW_E3, ot_pair, p, (u32)(s32)c16);
    p = CALL3(MS_DRAW_E4, ot_pair, p, (u32)(s32)c16);
    p = CALL2(MS_DRAW_E5, ot_pair, p);
    if (!no_title) p = CALL3(MS_DRAW_E6, ot_pair, p, (u32)(s32)c16);
    u32 title = rd32(TITLE_STRINGS + 4 * item);
    for (s16 i = 0; i < len; i++) {
        u8 ch = rd8(title + i);
        if (ch == ' ') continue;
        wr32(SP + 20, rot);
        wr32(SP + 16, (u32)(s32)(s16)(rd16(TITLE_SCROLL_X) + i * 24));
        p = CALL4(MODE_SEL_DRAW_LETTER, ot_pair, p, (u32)ch - 'A', (u32)-8);
    }
    u16 x = (u16)(rd16(TITLE_SCROLL_X) - 2);
    wr16(TITLE_SCROLL_X, x);
    if ((s16)x < 170 - len * 24) wr16(TITLE_SCROLL_X, 228);
    return p;
}
static void mode_sel_draw_menu_(void) { FRAME(88, V0 = mode_sel_draw_menu(A0, A1, A2);) }

/* 0x8005EB7C : dessine quatre éléments de l'écran à la suite (fonctions de l'overlay) */
#define MS_DRAW_F1 0x80063668u
#define MS_DRAW_F2 0x80063A34u
#define MS_DRAW_F3 0x80062AECu
#define MS_DRAW_F4 0x800630A8u
static u32 mode_sel_draw_panels(u32 ot_pair, u32 p, u32 cursor, u32 a3) {
    s16 c16 = (s16)cursor;
    p = CALL4(MS_DRAW_F1, ot_pair, p, a3, a3);
    p = CALL4(MS_DRAW_F2, ot_pair, p, (u32)(s32)c16, a3);
    p = CALL4(MS_DRAW_F3, ot_pair, p, (u32)(s32)c16, a3);
    return CALL4(MS_DRAW_F4, ot_pair, p, (u32)(s32)c16, a3);
}
static void mode_sel_draw_panels_(void) { FRAME(32, V0 = mode_sel_draw_panels(A0, A1, A2, A3);) }

/* 0x80063E80 : une lettre du titre (glyphe 24 x 24 d'une planche de 10 colonnes) en POLY_FT4, tournée par rot
 * autour de l'origine ; renvoie l'adresse qui suit */
static u32 mode_sel_draw_letter(u32 ot_pair, u32 p, s16 glyph, s32 x, s32 y, u32 rot) {
    u32 m = SP + 16, out = SP + 48, v = SP + 80;
    for (int k = 0; k < 4; k++) {                         /* les 4 coins, tournés */
        CALL2(ROT_MATRIX, rot, m);
        wr16(v, (u16)(x + (k & 1 ? 24 : 0)));
        wr16(v + 2, (u16)(y + (k & 2 ? 24 : 0)));
        wr16(v + 4, 0);
        CALL3(APPLY_MATRIX_SV, m, v, out + 8 * k);
    }
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    wr32(PRIM_CUR, p);
    u32 q = rd32(PRIM_CUR);
    wr8(q + 3, 9); wr8(q + 7, 0x2C);                     /* POLY_FT4 */
    wr16(q + 22, (u16)CALL4(GET_TPAGE, 0, 0, 704, 256));
    wr16(q + 14, (u16)CALL2(GET_CLUT, 976, 457));
    u8 shade = rd16(SCREEN_DIM) ? 63 : 127;
    wr8(q + 4, shade); wr8(q + 5, shade); wr8(q + 6, shade);
    s16 row = (s16)(glyph / 10), col = (s16)(glyph - row * 10);
    u8 u = (u8)(col * 24), vv = (u8)(row * 24);
    wr8(q + 12, u);      wr8(q + 13, vv);
    wr8(q + 20, u + 23); wr8(q + 21, vv);
    wr8(q + 28, u);      wr8(q + 29, vv + 23);
    wr8(q + 36, u + 23); wr8(q + 37, vv + 23);
    for (int k = 0; k < 4; k++) {                         /* écran centré : (-160, -112) */
        wr16(q + 8 + 8 * k, (u16)(rd16(out + 8 * k) - 160));
        wr16(q + 10 + 8 * k, (u16)(rd16(out + 8 * k + 2) - 112));
    }
    ot_link_last(ot_pair, buf, q, 0);
    return p + 40;
}
static void mode_sel_draw_letter_(void) {
    s32 y = (s32)game_arg(4); u32 rot = game_arg(5);
    FRAME(128, V0 = mode_sel_draw_letter(A0, A1, (s16)A2, (s32)A3, y, rot);)
}

/* 0x80064AAC : envoie une image TIM (et sa CLUT) en mémoire vidéo ; (img_x, img_y) et (clut_x, clut_y) remplacent
 * les positions du fichier s'ils ne sont pas tous deux nuls ; attend la fin du transfert (DrawSync) */
static void mode_sel_load_tim(u32 tim, u32 img_x, u32 img_y, u32 clut_x, u32 clut_y) {
    u32 p = tim + 8;
    u32 rect = SP + 16;
    if (rd32(tim + 4) & 8) {                              /* CLUT présente */
        wr16(rect, rd16(tim + 12)); wr16(rect + 2, rd16(tim + 14));
        wr16(rect + 4, rd16(tim + 16)); wr16(rect + 6, rd16(tim + 18));
        p = tim + 20;
        if ((s16)clut_x || (s16)clut_y) { wr16(rect, (u16)clut_x); wr16(rect + 2, (u16)clut_y); }
        CALL2(LOAD_IMAGE, rect, p);
        s32 n = (s32)rds16(rect + 6) * rds16(rect + 4);
        p += (u32)(n / 2) * 4;
    }
    p += 4;                                               /* saute la taille du bloc image */
    wr16(rect, rd16(p)); wr16(rect + 2, rd16(p + 2));
    wr16(rect + 4, rd16(p + 4)); wr16(rect + 6, rd16(p + 6));
    p += 8;
    if ((s16)img_x || (s16)img_y) { wr16(rect, (u16)img_x); wr16(rect + 2, (u16)img_y); }
    if (rds16(rect + 4) > 0 && rds16(rect + 6) > 0) CALL2(LOAD_IMAGE, rect, p);
    CALL1(DRAW_SYNC, 0);
}
static void mode_sel_load_tim_(void) { u32 cy = game_arg(4); FRAME(40, mode_sel_load_tim(A0, A1, A2, A3, cy);) }

/* ---- cartes des lignes du menu : la carte de la ligne choisie s'allume et « respire » (table CARD_PULSE) ---- */
#define CARD_PULSE 0x80070278u   /* 7 s16 : agrandissement de la carte allumée, image par image */

/* avance l'animation de la carte de la ligne item (last : dernière ligne vue, frame : image 0..6) */
static void card_anim(u32 last, u32 frame, s16 item, s16 c) {
    if (c == item) {
        if (rds16(last) != item) wr16(frame, 0);
        else wr16(frame, (u16)(rd16(frame) + 1));
        if (rds16(frame) >= 7) wr16(frame, 6);
    } else wr16(frame, 0);
    wr16(last, (u16)c);
}
/* carte allumée : pleine lumière et opaque ; sinon sombre (très sombre sur la ligne 6) et semi-transparente */
static void card_shade(u32 q, s16 c, s16 item) {
    if (c == item) { ft4_rgb(q, 127); ft4_semi(q, 0); }
    else { ft4_rgb(q, (c & 0xf) == 6 ? 19 : 63); ft4_semi(q, 1); }
}

/* 0x80060EDC : carte de la ligne 2 (un POLY_FT4 ; entrée 6 de la table d'ordre si allumée, sinon 13) */
#define CARD2_LAST  0x80071B24u
#define CARD2_FRAME 0x80071B28u
static u32 mode_sel_draw_card2(u32 ot_pair, u32 p, s16 c) {
    card_anim(CARD2_LAST, CARD2_FRAME, 2, c);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    u32 q = ft4_begin(p, 0, 0, 512, 0, 768, 452);
    card_shade(q, c, 2);
    ft4_uv(q, 0, 176, 111, 199);
    u16 off = rd16(CARD_PULSE + 2 * rds16(CARD2_FRAME));
    ft4_xy(q, (u16)(-128 - off), (u16)(-3 - off), (u16)(off - 16), (u16)(off + 21));
    ot_link(ot_pair, buf, c == 2 ? 6 : 13, q);
    return p + 40;
}
static void mode_sel_draw_card2_(void) { FRAME(56, V0 = mode_sel_draw_card2(A0, A1, (s16)A2);) }

/* cartes à deux morceaux (lignes 4 et 5) : un fond fixe (entrée 8) et un dessus qui respire (entrée 7) */
typedef struct {
    s16 item; u32 last, frame; s16 tpy, clut1x, clut2x;
    u8 u1a, v1a, u1b, v1b; s16 x1a, y1a, x1b, y1b;
    u8 u2a, v2a, u2b, v2b; s16 x2a, y2a, x2b, y2b;
} Card2;
static const Card2 CARD4 = { 4, 0x80071B38u, 0x80071B3Cu, 0, 960, 976,
    0, 184, 80, 248, -143, 33, -63, 97,   80, 184, 159, 247, -143, 31, -63, 95 };
static const Card2 CARD5 = { 5, 0x80071B40u, 0x80071B44u, 256, 928, 944,
    192, 80, 255, 143, 73, 33, 137, 97,   104, 112, 167, 143, 81, 41, 145, 73 };
static u32 draw_card_pair(const Card2 *k, u32 ot_pair, u32 p, s16 c, u32 offs) {
    u16 dx = 0, dy = 0;
    if (offs) { dx = rd16(offs); dy = rd16(offs + 2); }
    card_anim(k->last, k->frame, k->item, c);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    u32 q = ft4_begin(p, 0, 0, 640, k->tpy, k->clut1x, 456);
    card_shade(q, c, k->item);
    ft4_uv(q, k->u1a, k->v1a, k->u1b, k->v1b);
    ft4_xy(q, (u16)(dx + k->x1a), (u16)(dy + k->y1a), (u16)(dx + k->x1b), (u16)(dy + k->y1b));
    ot_link(ot_pair, buf, 8, q);
    q = ft4_begin(p + 40, 0, 0, 640, k->tpy, k->clut2x, 456);
    card_shade(q, c, k->item);
    ft4_uv(q, k->u2a, k->v2a, k->u2b, k->v2b);
    u16 off = rd16(CARD_PULSE + 2 * rds16(k->frame));
    ft4_xy(q, (u16)(dx + k->x2a - off), (u16)(dy + k->y2a - off), (u16)(dx + k->x2b + off), (u16)(dy + k->y2b + off));
    ot_link(ot_pair, buf, 7, q);
    return p + 80;
}
/* 0x80062AEC et 0x800630A8 : cartes des lignes 4 et 5, décalées de *offs s'il est donné */
static void mode_sel_draw_card4_(void) { FRAME(64, V0 = draw_card_pair(&CARD4, A0, A1, (s16)A2, A3);) }
static void mode_sel_draw_card5_(void) { FRAME(64, V0 = draw_card_pair(&CARD5, A0, A1, (s16)A2, A3);) }

/* 0x80063668 : les trois panneaux du cadre (textures 8 bits), décalés de *offs s'il est donné */
static u32 mode_sel_draw_frame(u32 ot_pair, u32 p, u32 offs) {
    static const s16 tpx[3] = { 640, 512, 640 }, cluty[3] = { 453, 454, 455 }, v[3] = { 144, 96, 0 },
                     w[3] = { 128, 128, 64 }, x[3] = { -160, -32, 96 };
    const s16 u = 0, h = 112, y = 16;
    u16 dx = 0, dy = 0;
    if (offs) { dx = rd16(offs); dy = rd16(offs + 2); }
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (int i = 0; i < 3; i++) {
        u32 q = ft4_begin(p, 1, 0, tpx[i], 256, 768, cluty[i]);
        p += 40;
        ft4_rgb(q, dim_shade());
        ft4_uv(q, (u8)u, (u8)v[i], (u8)(u + w[i] - 1), (u8)(v[i] + h - 1));
        ft4_xy(q, (u16)(x[i] + dx), (u16)(y + dy), (u16)(w[i] + x[i] + dx), (u16)(h + y + dy));
        ot_link(ot_pair, buf, 9, q);
    }
    return p;
}
static void mode_sel_draw_frame_(void) { FRAME(136, V0 = mode_sel_draw_frame(A0, A1, A2);) }

/* 0x80063A34 : deux éléments du cadre (allumés quand le curseur vaut 7), décalés de *offs s'il est donné */
static u32 mode_sel_draw_frame2(u32 ot_pair, u32 p, s16 c, u32 offs) {
    u16 dx = 0, dy = 0;
    if (offs) { dx = rd16(offs); dy = rd16(offs + 2); }
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    wr32(PRIM_CUR, p);
    u32 q = rd32(PRIM_CUR);
    wr8(q + 3, 9); wr8(q + 7, 0x2C);
    ft4_semi(q, c != 7);
    wr16(q + 22, (u16)CALL4(GET_TPAGE, 1, 3, 576, 256));
    wr16(q + 14, (u16)CALL2(GET_CLUT, 768, 458));
    ft4_rgb(q, dim_shade());
    ft4_uv(q, 24, 0, 104, 80);
    wr32(PRIM_CUR, p + 40);
    ft4_xy(q, (u16)(dx - 26), (u16)(dy + 25), (u16)(dx + 54), (u16)(dy + 105));
    ot_link(ot_pair, buf, 7, q);
    q = rd32(PRIM_CUR);
    wr8(q + 3, 9); wr8(q + 7, 0x2C);
    ft4_semi(q, c != 7);
    wr16(q + 22, (u16)CALL4(GET_TPAGE, 0, 0, 512, 256));
    wr16(q + 14, (u16)CALL2(GET_CLUT, 1008, 456));
    ft4_rgb(q, dim_shade());
    ft4_uv(q, 64, 208, 111, 255);
    ft4_xy(q, (u16)(dx - 73), (u16)(dy + 44), (u16)(dx - 25), (u16)(dy + 92));
    ot_link(ot_pair, buf, 8, q);
    return p + 80;
}
static void mode_sel_draw_frame2_(void) { FRAME(48, V0 = mode_sel_draw_frame2(A0, A1, (s16)A2, A3);) }

/* appel de mode_sel_load_tim (5 arguments : le 5e sur la pile de l'appelant) */
#define MODE_SEL_LOAD_TIM 0x80064AACu
static void load_tim_call(u32 tim, u32 ix, u32 iy, u32 cx, u32 cy) {
    wr32(SP + 16, cy);
    CALL4(MODE_SEL_LOAD_TIM, tim, ix, iy, cx);
}

/* 0x80064200 : aperçu animé de la ligne choisie (images TIM envoyées une à une, toutes les 3 images), parfois une
 * image surprise, les trois badges, puis le cadre de l'aperçu (sprite 80 x 80) */
#define PREVIEW_TICK   0x80071B48u   /* s16 : images depuis le dernier changement */
#define PREVIEW_FRAME  0x80071B4Cu   /* s16 : image de l'animation */
#define PREVIEW_ITEM   0x80071B50u   /* s16 : ligne dont l'aperçu est chargé */
#define PREVIEW_TIMS   0x80071B58u   /* par ligne, 72 pointeurs (288 octets) vers les images TIM */
#define PREVIEW_COUNT  0x80072218u   /* s16 par ligne : nombre d'images */
#define MODE_SEL_SURPRISE 0x8006456Cu
#define MODE_SEL_BADGE    0x80064798u
static u32 mode_sel_draw_preview(u32 ot_pair, u32 p, u32 cursor) {
    u32 item = cursor & 0xf;
    u32 tims = PREVIEW_TIMS + item * 288;
    if (rds16(PREVIEW_ITEM) != (s16)item) {
        wr16(PREVIEW_TICK, 0); wr16(PREVIEW_FRAME, 0); wr16(PREVIEW_ITEM, (u16)item);
        load_tim_call(rd32(tims), 0, 0, 0, 0);
    }
    u16 t = (u16)(rd16(PREVIEW_TICK) + 1);
    wr16(PREVIEW_TICK, t);
    if ((s16)t >= 3) {
        s16 n = rds16(PREVIEW_COUNT + 2 * item);
        wr16(PREVIEW_TICK, 0);
        u16 f = (u16)(rd16(PREVIEW_FRAME) + 1);
        wr16(PREVIEW_FRAME, f);
        if ((s16)f >= n) wr16(PREVIEW_FRAME, 0);
        load_tim_call(rd32(tims + 4 * rds16(PREVIEW_FRAME)), 0, 0, 0, 0);
    }
    if ((s32)CALL0(RAND) % 15 == 0) p = CALL2(MODE_SEL_SURPRISE, ot_pair, p);
    for (s16 i = 0; i < 3; i++) p = CALL4(MODE_SEL_BADGE, ot_pair, p, (u32)(s32)i, (u32)(s32)(s16)cursor);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    sprt_set(p, 0x64, CALL2(GET_CLUT, 768, 457), 128, 0, -28, 20, 80, 80);
    ot_link(ot_pair, buf, 15, p);
    return dr_tpage_add(ot_pair, buf, 15, p + 20, 0, 640, 256);
}
static void mode_sel_draw_preview_(void) { FRAME(48, V0 = mode_sel_draw_preview(A0, A1, A2);) }

/* 0x8006456C : image surprise de l'aperçu : une TIM sur trois au hasard, affichée en semi-transparence */
#define SURPRISE_TIMS 0x800720F8u   /* 3 pointeurs vers des images TIM */
static u32 mode_sel_draw_surprise(u32 ot_pair, u32 p) {
    s32 r = (s32)CALL0(RAND);
    load_tim_call(rd32(SURPRISE_TIMS + 4 * (r % 3)), 704, 352, 832, 459);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    sprt_set(p, 0x66, CALL2(GET_CLUT, 832, 459), 0, 96, -28, 20, 80, 80);
    ot_link(ot_pair, buf, 15, p);
    return dr_tpage_add(ot_pair, buf, 15, p + 20, 0, 704, 256);
}
static void mode_sel_draw_surprise_(void) { FRAME(48, V0 = mode_sel_draw_surprise(A0, A1);) }

/* 0x80064798 : badge n de l'aperçu (80 x 24), montré si l'option correspondante est débloquée : n = 0 sur la ligne 0
 * (G_UNLOCK_742C), n = 1 sur les lignes 0 et 3 (miroir) */
static u32 mode_sel_draw_badge(u32 ot_pair, u32 p, s16 n, u32 cursor) {
    u32 item = cursor & 0xf;
    u16 show = 0;
    if (n == 0) { if (item == 0) show = rd16(G_UNLOCK_742C); }
    else if (n == 1) { if (item == 0 || item == 3) show = rd16(G_UNLOCK_MIRROR); }
    if (!show) return p;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    sprt_set(p, 0x66, CALL2(GET_CLUT, 800, 459), 80, (u8)(96 + 24 * n), -28, (s16)(34 + 17 * n), 80, 24);
    ot_link(ot_pair, buf, 15, p);
    return dr_tpage_add(ot_pair, buf, 15, p + 20, 0, 704, 256);
}
static void mode_sel_draw_badge_(void) { FRAME(128, V0 = mode_sel_draw_badge(A0, A1, (s16)A2, A3);) }

/* 0x800624B8 : quadrillage du fond (dalles 64 x 48 de la même texture, entrée 14 de la table d'ordre) : une rangée
 * de 5 en haut, 4 rangées de 5 en dessous sans le milieu des deux dernières, puis le grand panneau du centre */
static u32 mode_sel_draw_grid(u32 ot_pair, u32 p) {
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (s16 j = 0; j < 5; j++) {                         /* rangée du haut */
        u32 q = ft4_begin(p, 0, 0, 576, 0, 864, 457);
        p += 40;
        ft4_rgb(q, dim_shade());
        ft4_uv(q, 192, 0, 255, 47);
        ft4_xy(q, (u16)(j * 64 - 160), (u16)-160, (u16)(j * 64 - 96), (u16)-112);
        ot_link(ot_pair, buf, 14, q);
    }
    for (s16 i = 0; i < 4; i++) {
        for (s16 j = 0; j < 5; j++) {
            if ((i == 2 || i == 3) && j >= 1 && j <= 3) continue;   /* place du panneau central */
            u32 q = ft4_begin(p, 0, 0, 576, 0, 864, 457);
            p += 40;
            ft4_rgb(q, dim_shade());
            ft4_uv(q, 192, 0, 255, 47);
            ft4_xy(q, (u16)(j * 64 - 160), (u16)(i * 48 - 112), (u16)(j * 64 - 96), (u16)(i * 48 - 64));
            ot_link(ot_pair, buf, 14, q);
        }
    }
    u32 q = ft4_begin(p, 0, 0, 576, 0, 960, 457);         /* panneau central 192 x 96 */
    p += 40;
    ft4_rgb(q, dim_shade());
    ft4_uv(q, 0, 160, 191, 255);
    ft4_xy(q, (u16)-96, (u16)-16, 96, 80);
    ot_link(ot_pair, buf, 14, q);
    return p;
}
static void mode_sel_draw_grid_(void) { FRAME(64, V0 = mode_sel_draw_grid(A0, A1);) }

/* cri d'encouragement au hasard (deux voix possibles) */
static void play_cheer(void) {
    s32 r = (s32)CALL0(RAND);
    CALL2(PLAY_VOICE, 0x20000, (u32)(r % 2 + 15));
}

/* 0x8005B750 : déplace le curseur du menu selon la manette 1 ; renvoie le nouvel état (voir en tête du fichier).
 * Croix/START : ouvre le choix gauche/droite des lignes 0, 1 et 3, ou valide (avec L1 / R1 tenus sur la ligne 0 :
 * options secrètes si débloquées ; le 2e choix de la ligne 3 demande une 2e manette). Triangle/rond : ferme le
 * choix ou demande le retour. Haut/bas : ligne suivante dans l'ordre de l'écran ; gauche/droite : lignes 4 et 5,
 * ou le choix ouvert. Un état déjà validé (0x8000) ne bouge plus. */
static s16 mode_sel_cursor_input(u32 cur) {
    s16 c = (s16)cur;
    u32 s = cur;
    if (c < 0) return c;
    if (rd16(PAD1_PRESSED) & 0x840) {                     /* croix ou START */
        int quiet = 0;                                     /* une voix a déjà été jouée */
        if (c == 0 || c == 1 || c == 3) s = cur | 0x10;
        else s |= 0x8000;
        if (s & 0x8000) {
            if ((s & 0x1f) == 0x10) {
                int cheer = 0;
                if (rds16(G_UNLOCK_742C) && (rd16(PAD1_HELD) & 0x4)) { wr16(G_742C, 1); wr16(G_7432, 10); cheer = 1; }
                else if (rds16(G_UNLOCK_MIRROR) && (rd16(PAD1_HELD) & 0x8)) { wr16(G_MIRROR, 1); cheer = 1; }
                if (cheer) { quiet = 1; play_cheer(); }
            } else if ((s & 0x30) && (s & 0xf) == 3) {
                if (rds16(G_SQUARE_SECRET)) { quiet = 1; CALL2(PLAY_VOICE, 0x20000, 1); }
                if (rds16(G_UNLOCK_MIRROR) && (rd16(PAD1_HELD) & 0x8)) {
                    wr16(G_MIRROR, 1);
                    if (!quiet) { quiet = 1; play_cheer(); }
                }
            }
        }
        if ((s & 0xf) == 3 && (s & 0x20) && rds16(PAD2_ABSENT)) {   /* jeu à deux sans 2e manette */
            CALL2(PLAY_SFX, 6, 127);
            s &= 0x7fff;
            quiet = 1;
        }
        if (!quiet) CALL2(PLAY_SFX, 4, 127);
        return (s16)s;
    }
    u16 pressed = rd16(PAD1_PRESSED);
    if (pressed & 0x30) {                                  /* triangle ou rond */
        s = (cur & 0xf0) ? cur & 0xf : cur | 0x4000;
        CALL2(PLAY_SFX, 5, 127);
        return (s16)s;
    }
    if (pressed & (0x1000 | 0x4000)) {                     /* haut / bas : ordre des lignes à l'écran */
        static const u8 up[6] = { 4, 3, 1, 0, 2, 2 }, down[6] = { 3, 2, 4, 1, 0, 0 };
        if ((u32)(s32)c < 6) s = (pressed & 0x1000) ? up[c] : down[c];
        if (s & 0xf0) return (s16)s;
        CALL2(PLAY_SFX, 0, 127);
        return (s16)s;
    }
    if (!(cur & 0xf0)) {                                   /* gauche / droite : passe de la ligne 4 à la 5 */
        if (pressed & (0x8000 | 0x2000)) {
            if (c == 4) s = 5;
            else if (c == 5) s = 4;
            else return (s16)s;
            CALL2(PLAY_SFX, 0, 127);
        }
        return (s16)s;
    }
    if (pressed & 0x8000) {                                /* gauche : change de choix */
        s = (cur & 0xf) | ((cur & 0x10) ? 0x20 : 0x10);
        CALL2(PLAY_SFX, 3, 127);
    }
    if ((rd16(PAD1_PRESSED) & 0x2000) && (s & 0xf0)) {     /* droite : idem */
        s = (s & 0xf) | ((s & 0x10) ? 0x20 : 0x10);
        CALL2(PLAY_SFX, 3, 127);
    }
    return (s16)s;
}
static void mode_sel_cursor_input_(void) { FRAME(40, V0 = (u32)(s32)mode_sel_cursor_input(A0);) }

const GameFn game_mode_sel_a[] = {
    { 0x8005B750, 259, 0x77D79F25, mode_sel_cursor_input_,    "mode_sel_cursor_input",    OUT_V0, 42 },
    { 0x8005C2A4,  87, 0xE8F3CBE0, mode_sel_set_result_,      "mode_sel_set_result",      0,      24 },
    { 0x8005C400, 172, 0x9910069C, mode_sel_draw_background_, "mode_sel_draw_background", OUT_V0, 377 },
    { 0x8005C968, 133, 0xFB545650, mode_sel_init_graphics_,   "mode_sel_init_graphics",   0,      2732 },
    { 0x8005CCE4,  79, 0xD2B90CEB, mode_sel_read_pads,        "mode_sel_read_pads",       0,      124 },
    { 0x8005CE20, 122, 0x185BBA6D, mode_sel_code1_,           "mode_sel_code1",           OUT_V0, 52 },
    { 0x8005D008, 140, 0x0DD45A83, mode_sel_button_code_,     "mode_sel_button_code",     0,      69 },
    { 0x8005D238, 122, 0xC2924DDE, mode_sel_code2_,           "mode_sel_code2",           OUT_V0, 52 },
    { 0x8005D420,  33, 0x6B112138, mode_sel_square_code_,     "mode_sel_square_code",     0,      10 },
    { 0x8005E908, 157, 0x30B391B1, mode_sel_draw_menu_,       "mode_sel_draw_menu",       OUT_V0, 17704 },
    { 0x8005EB7C,  34, 0x58638C96, mode_sel_draw_panels_,     "mode_sel_draw_panels",     OUT_V0, 1967 },
    { 0x80060EDC, 257, 0x078A6BE3, mode_sel_draw_card2_,      "mode_sel_draw_card2",      OUT_V0, 251 },
    { 0x800624B8, 397, 0xEBD7382A, mode_sel_draw_grid_,       "mode_sel_draw_grid",       OUT_V0, 3572 },
    { 0x80062AEC, 367, 0x4E73C4F3, mode_sel_draw_card4_,      "mode_sel_draw_card4",      OUT_V0, 418 },
    { 0x800630A8, 368, 0x0C3E1920, mode_sel_draw_card5_,      "mode_sel_draw_card5",      OUT_V0, 419 },
    { 0x80063668, 243, 0x4180C399, mode_sel_draw_frame_,      "mode_sel_draw_frame",      OUT_V0, 725 },
    { 0x80063A34, 275, 0xFBC06110, mode_sel_draw_frame2_,     "mode_sel_draw_frame2",     OUT_V0, 371 },
    { 0x80063E80, 224, 0xA41DDC27, mode_sel_draw_letter_,     "mode_sel_draw_letter",     OUT_V0, 878 },
    { 0x80064200, 219, 0x6CCE6CC5, mode_sel_draw_preview_,    "mode_sel_draw_preview",    OUT_V0, 854 },
    { 0x8006456C, 139, 0x3EFD800C, mode_sel_draw_surprise_,   "mode_sel_draw_surprise",   OUT_V0, 1114 },
    { 0x80064798, 197, 0xE376B0F2, mode_sel_draw_badge_,      "mode_sel_draw_badge",      OUT_V0, 75 },
    { 0x80064AAC,  89, 0xCCAF390A, mode_sel_load_tim_,        "mode_sel_load_tim",        0,      892 },
    { 0 } };
