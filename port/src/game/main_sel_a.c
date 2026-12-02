/* Overlay MAIN_SEL.BIN (menus de sélection : rider, planche, parcours…), chargé à 0x8005AEA8 : préparation de
 * l'affichage et des modèles, lecture des manettes, curseur du menu, dessin du fond et des panneaux (rider, panneau
 * de choix d'un élément, panneau 3).
 *
 * L'overlay dessine avec la libgs de Sony : deux tables d'ordre GsOT (20 octets chacune : length, org, offset,
 * point, tag) indexées par le tampon actif, et des primitives POLY_FT4 (40 octets) remplies à la main. Les pièces
 * d'un panneau prennent un « mode » : la pièce est mise en avant (couleur 127, devant) quand le mode vaut celui du
 * panneau (0 rider, 2 choix d'un élément, 3 panneau 3) ou 10, sombre (50) pour 11, sinon 76.
 *
 * Pas traduite : 0x8005BFD0 (fin d'image : attend le GPU et la VSync, échange les tampons, poursuit l'échange par
 * câble), elle attend une interruption ; ses adresses sont gardées ci-dessous pour les autres lots. */
#include "../game.h"

/* --- fonctions de l'exe (libgpu, libgs, libetc) */
#define GET_TPAGE          0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT           0x80028BDCu   /* GetClut(x, y) */
#define DRAW_SYNC          0x800298B8u
#define LOAD_IMAGE         0x80029B7Cu
#define VSYNC              0x8003BE30u
#define READ_PADS          0x8001B51Cu   /* ReadPads(port, 0) : boutons actifs (0xFFFF0000 : pas de manette) */
#define GS_GET_ACTIVE_BUFF 0x8002E228u
#define GS_SWAP_DISP_BUFF  0x8002E574u
#define GS_SORT_CLEAR      0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_DRAW_OT         0x8002F758u
#define GS_CLEAR_OT        0x8002F77Cu   /* GsClearOt(offset, point, ot) */
#define GS_SET_WORK_BASE   0x8002F820u
#define INIT_GRAPH         0x800127C0u   /* exe : initialise l'affichage (largeur, hauteur) */
#define PLAY_SFX           0x80015BFCu   /* exe : joue un effet sonore (numéro, volume) */
#define MALLOC             0x8001F270u   /* exe : réserve un bloc dans le tas du jeu */
#define GS_SET_PROJECTION  0x8002EF10u
#define GS_SET_FLAT_LIGHT  0x8002EF40u   /* GsSetFlatLight(id, &GsF_LIGHT) */
#define GS_SET_LIGHT_MODE  0x8002F504u
#define GS_SET_AMBIENT     0x8002F710u
#define GS_SET_REF_VIEW2   0x8002F830u
#define FUNC_80028414      0x80028414u   /* exe, inconnue (appelée avec -1 quand MS_FLAG_B1FC est posé) */
#define FUNC_8001BFD4      0x8001BFD4u   /* exe, inconnue (après l'échange par câble sans liaison) */

/* --- fonctions de l'overlay */
#define MS_BG_PANEL     0x8005F1A0u
#define MS_BG_TILES     0x8005EF14u
#define MS_BG_SPRITES   0x8005F38Cu
#define MS_BG_LAYER4    0x8005F6E4u   /* main_sel_bg_anim */
#define MS_DRAW_BG      0x8005EEA8u
#define MS_PAD_READ     0x8005C19Cu
#define MS_LAYER_1      0x80071BE8u   /* couches de l'écran dessinées par main_sel_draw_screen */
#define MS_LAYER_2      0x8005FC24u   /* main_sel_rider_panel */
#define MS_LAYER_3      0x80064E98u
#define MS_LAYER_4      0x80069C00u
#define MS_LOAD_TIM     0x8005DB60u
#define MS_PLAYER_PIECE 0x8005CEF8u   /* inconnue : pièce du joueur n (x, y, mode, joueur, actif) */
#define MS_RIDER_BAR    0x80062ADCu
#define MS_RIDER_FRAME  0x80062D30u
#define MS_RIDER_PORTRAIT 0x80063324u
#define MS_RIDER_NAME   0x800637A4u
#define MS_PREP_MODEL   0x80070928u   /* prépare le modèle n de l'archive dans un bloc (données, bloc, n) */
#define MS_PREP_OBJ     0x80070DF0u   /* idem, objets 21 et 22 */
#define MS_PREP_OBJ_X   0x80070FC4u   /* idem, objet 23 (données, bloc) */
#define MS_NEXT_RIDER   0x80063E7Cu   /* rider débloqué suivant (rider, sens) */
#define MS_PANEL_FRAME  0x80066E3Cu   /* trois pièces du panneau de l'écran de choix (main_sel_layer3) */
#define MS_PANEL_BAR    0x80066BC8u
#define MS_PANEL_BOX    0x80067280u
#define MS_LINK_XCHG    0x8007A074u   /* échange avec l'autre console (câble de liaison) */
#define MS_LINK_RESULT  0x8007A1D8u

/* --- variables de l'exe */
#define GAME_MODE      0x80057420u   /* u32 : mode de jeu (4 : partie par câble de liaison) */
#define LINK_STATE     0x8005AE9Cu   /* s32 : état de la liaison (-1 : pas d'autre console) */
#define SEL_ITEM       0x8005741Cu   /* s16 : élément choisi sur l'écran (échangé par câble ; image MS_ITEM_TIM) */
#define G_RIDER        0x80057408u   /* s16 : rider choisi (bloc des choix échangé par câble) */
#define G_JACKET       0x8005740Cu   /* s16 : veste du joueur 1 */
#define G_JACKET_B     0x8005740Eu   /* s16 : copie de la veste (tenue cachée de Cindy/Irin) */
#define G_RIDER2       0x80057412u   /* s16 : rider du joueur 2 */
#define G_JACKET2      0x80057416u   /* s16 : veste du joueur 2 */
#define G_JACKET2_B    0x80057418u
#define G_7452         0x80057452u   /* s16 : -1 = pas de modèle 23 */
#define G_HIDDEN_OUTFIT 0x8005742Au  /* s16 : tenue cachée débloquée */

/* --- variables de l'overlay */
#define MS_OT_TAGS      0x8007B1ECu  /* u32[2] : tables des 8192 entrées des deux GsOT */
#define MS_PACKET_AREA  0x8007B1F4u  /* u32[2] : zone de paquets de la libgs, par tampon */
#define MS_FLAG_B1FC    0x8007B1FCu  /* s16 */
#define PAD_REPEAT_CNT  0x8007B200u  /* s16 : images depuis le dernier changement des boutons */
#define PAD_PRESSED     0x8007B204u  /* u32 : boutons nouvellement appuyés (manette 1 en bas, manette 2 en haut) */
#define PAD_REPEAT      0x8007B208u  /* u32 : idem, avec répétition automatique après 9 images */
#define PAD_HELD        0x8007B20Cu  /* u32 : boutons tenus */
#define MS_OVERLAY_PRIM 0x8007B218u  /* primitive chaînée en entrée 14 de la table d'ordre à chaque image */
#define PAD_B210        0x8007B210u  /* u32 : remis à zéro avec les manettes */
#define MENU_PLAYER     0x8007B214u  /* s16 : manette qui a validé (0 : 1re, 1 : 2e) */
#define LINK_MY_STATE   0x8007B224u  /* u8 */
#define LINK_RESULT     0x8007B228u  /* u8 : 255 = échange terminé */
#define BG_ANIM_TIMER   0x8007B300u  /* s16 : compteur du sprite animé du fond (0..11) */
#define MS_B268         0x8007B268u  /* s16[6] */
#define CUR_PRIM        0x8007B2FCu  /* u32 : primitive en cours de remplissage */
#define RIDER_FRAME     0x8007B304u  /* s16 : image de l'animation du cadre du rider (0..6) */
#define RIDER_TIMER     0x8007B308u  /* s16 : son compteur (31 images) */
#define RIDER_PRIM      0x8007B30Cu  /* u32 : primitive en cours (panneau du rider) */
#define RIDER_ZOOM      0x8007A340u  /* s16[7] : écart du cadre du rider pour chaque image */
#define PANEL_FRAME     0x8007C544u  /* s16 : image de l'animation du cadre (0..6) */
#define PANEL_TIMER     0x8007C548u  /* s16 : compteur de l'animation (remise à 0 toutes les 31 images) */
#define PANEL_PRIM      0x8007C55Cu  /* u32 : primitive en cours (panneau) */
#define MS_ITEM_TIM     0x8007C560u  /* u32[] : images TIM des éléments du choix */
#define MS_C58C         0x8007C58Cu  /* s16 */
#define MS_ITEM_COUNT   0x8007C590u  /* s16 : nombre d'éléments du choix */
#define MS_ITEM_FIRST   0x8007C594u  /* u16 : premier élément (SEL_ITEM - MS_ITEM_FIRST = index de l'image) */
#define PANEL_ZOOM      0x8007A504u  /* s16[7] : écart du cadre pour chaque image de l'animation */
#define PANEL3_FRAME    0x8007CFA0u  /* s16 : image de l'animation du cadre du panneau 3 (0..6) */
#define PANEL3_TIMER    0x8007CFA4u  /* s16 : son compteur (31 images) */
#define PANEL3_PRIM     0x8007CFA8u  /* u32 : primitive en cours (panneau 3) */
#define PANEL3_ZOOM     0x8007A6C0u  /* s16[7] : écart du cadre du panneau 3 pour chaque image */
#define MS_MODEL_N      0x8007CFACu  /* u16[24] : résultat de la préparation de chaque modèle */
#define MS_MODEL_BUF    0x8007CFDCu  /* u32[24] : bloc de chaque modèle (tas du jeu) */
#define MS_D048         0x8007D048u  /* s16 */
#define MS_D04A         0x8007D04Au  /* s16 */
#define MS_D04C         0x8007D04Cu  /* s16 */
#define MS_D050         0x8007D050u  /* 72 octets, copiés de MS_D050_INIT */
#define MS_D050_INIT    0x8007A5FCu
#define MS_D098         0x8007D098u  /* 12 octets, copiés de MS_D098_INIT */
#define MS_D098_INIT    0x8007A644u
#define MS_COLORS       0x8007D0A4u  /* 24 octets de couleurs (r, g, b…) posés par main_sel_init_models */
#define MS_D0C4         0x8007D0C4u  /* 36 octets, copiés de MS_D0C4_INIT */
#define MS_D0C4_INIT    0x8007A5D8u
#define VSYNC_MODE      0x8007D17Cu  /* s16 : argument de VSync à chaque image */
#define PAD1_HELD       0x8007D17Eu  /* u16 : copies 16 bits par manette */
#define PAD2_HELD       0x8007D180u
#define PAD1_REPEAT     0x8007D182u
#define PAD2_REPEAT     0x8007D184u
#define PAD1_PRESSED    0x8007D186u
#define PAD2_PRESSED    0x8007D188u

/* boutons de la manette (bits actifs) */
#define PAD_R1       0x0008
#define PAD_TRIANGLE 0x0010
#define PAD_CIRCLE   0x0020
#define PAD_CROSS    0x0040
#define PAD_START    0x0800
#define PAD_UP       0x1000
#define PAD_RIGHT    0x2000
#define PAD_DOWN     0x4000
#define PAD_LEFT     0x8000

/* chaîne la primitive p en tête de l'entrée (off = octets) de la table d'ordre du tampon buf */
static void ot_add(u32 ots, s16 buf, u32 off, u32 p) {
    u32 ot = ots + (u32)(s32)buf * 20;
    u32 tag = rd32(ot + 4) + off;
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(tag) & 0x00ffffffu));
    tag = rd32(ot + 4) + off;
    wr32(tag, (rd32(tag) & 0xff000000u) | (p & 0x00ffffffu));
}

/* commence une POLY_FT4 (9 mots après l'en-tête, code 0x2C) et la note comme primitive en cours */
static void ft4_begin(u32 cur, u32 p) {
    wr32(cur, p);
    wr8(p + 3, 9);
    wr8(p + 7, 0x2C);
}
static void ft4_rgb(u32 p, u8 c) { wr8(p + 4, c); wr8(p + 5, c); wr8(p + 6, c); }
static void ft4_uv(u32 p, int k, u8 u, u8 v) { wr8(p + 12 + 8 * k, u); wr8(p + 13 + 8 * k, v); }
static void ft4_xy(u32 p, int k, s32 x, s32 y) { wr16(p + 8 + 8 * k, (u16)x); wr16(p + 10 + 8 * k, (u16)y); }

/* éclairage selon le mode, quand la pièce est mise en avant pour le mode « active » (ou 10) ; 11 = sombre */
static u8 shade_for(s16 mode, s16 active) { return (mode == active || mode == 10) ? 127 : mode == 11 ? 50 : 76; }

/* animation d'écart d'un cadre : en marche, l'image avance jusqu'à 6 et tout repart à zéro après 31 images */
static void zoom_anim(u32 frame, u32 timer, int on) {
    if (on) {
        u16 f = (u16)(rd16(frame) + 1);
        wr16(frame, f);
        if ((s16)f >= 7) wr16(frame, 6);
        u16 t = (u16)(rd16(timer) + 1);
        wr16(timer, t);
        if ((s16)t >= 31) { wr16(timer, 0); wr16(frame, 0); }
    } else {
        wr16(frame, 0);
        wr16(timer, 0);
    }
}

/* 0x8005E740 : remet à 10 les six compteurs de MS_B268 */
static void main_sel_reset_b268(void) {
    for (int i = 0; i < 6; i++) wr16(MS_B268 + 2 * i, 10);
}

/* 0x8005DB60 : envoie une image TIM en mémoire vidéo (palette d'abord si le drapeau 8 est posé), puis attend le GPU */
static void main_sel_load_tim(u32 tim) {
    SP -= 32;
    u32 rect = SP + 16;                       /* RECT x, y, w, h sur la pile */
    u32 p = tim + 8;
    if (rd32(tim + 4) & 8) {                  /* bloc de palette : taille, rect, données */
        p += 4;
        wr16(rect, (u16)rd32(p)); wr16(rect + 2, rd16(p + 2));
        wr16(rect + 4, (u16)rd32(p + 4)); wr16(rect + 6, rd16(p + 6));
        p += 8;
        CALL2(LOAD_IMAGE, rect, p);
        s32 n = (s32)((u32)(s32)rds16(rect + 6) * (u32)(s32)rds16(rect + 4));
        p += (u32)(n / 2) * 4;
    }
    p += 4;                                   /* bloc d'image : taille, rect, pixels */
    wr16(rect, (u16)rd32(p)); wr16(rect + 2, rd16(p + 2));
    wr16(rect + 4, (u16)rd32(p + 4)); wr16(rect + 6, rd16(p + 6));
    p += 8;
    if (rds16(rect + 4) > 0 && rds16(rect + 6) > 0) CALL2(LOAD_IMAGE, rect, p);
    CALL1(DRAW_SYNC, 0);
    SP += 32;
}

/* 0x8005C19C : lit les deux manettes (1 en bas, 2 en haut) : boutons tenus, nouvellement appuyés, et répétés (après
 * 9 images sans changement, les boutons tenus comptent comme appuyés) ; copies 16 bits par manette */
static void main_sel_pad_read(void) {
    u32 held = CALL2(READ_PADS, 0, 0);
    if (held == 0xFFFF0000u) held = 0;
    held += CALL2(READ_PADS, 1, 0) << 16;
    u32 pressed = (held ^ rd32(PAD_HELD)) & held;
    s16 cnt = rds16(PAD_REPEAT_CNT);
    wr32(PAD_PRESSED, pressed);
    wr32(PAD_REPEAT, pressed);
    if (cnt >= 9) wr32(PAD_REPEAT, held);
    else wr16(PAD_REPEAT_CNT, (u16)(cnt + 1));
    if (rd32(PAD_HELD) != held) wr16(PAD_REPEAT_CNT, 0);
    u32 rep = rd32(PAD_REPEAT);
    wr32(PAD_HELD, held);
    wr16(PAD1_HELD, (u16)held);         wr16(PAD2_HELD, (u16)(held >> 16));
    wr16(PAD1_PRESSED, (u16)pressed);   wr16(PAD2_PRESSED, (u16)(pressed >> 16));
    wr16(PAD1_REPEAT, (u16)rep);        wr16(PAD2_REPEAT, (u16)(rep >> 16));
    V0 = pressed >> 16;                 /* restes des registres du code d'origine */
    V1 = rep >> 16;
}

/* 0x8005EEA8 : fond du menu (panneau du haut, damier de tuiles, trois sprites, quatrième couche) ; lit : 1 = éclairé */
static u32 main_sel_draw_bg(u32 ots, u32 p, u32 lit) {
    s16 l = (s16)lit;
    p = CALL3(MS_BG_PANEL, ots, p, (u32)(s32)l);
    p = CALL3(MS_BG_TILES, ots, p, (u32)(s32)l);
    p = CALL3(MS_BG_SPRITES, ots, p, (u32)(s32)l);
    return CALL3(MS_BG_LAYER4, ots, p, (u32)(s32)l);
}

/* 0x8005C2AC : dessine l'écran selon le mode (4 bits bas) : fond, puis quatre couches ; l'une d'elles (ou toutes, selon
 * le mode) reçoit le mode complet, les autres 11 ; mode 12 : fond sombre seul ; 14 et 15 : rien. Renvoie p avancé */
static u32 main_sel_draw_screen(u32 ots, u32 p, u32 mode) {
    u32 m = mode & 0xf;
    if (m >= 14) return p;
    if (m == 12) return CALL3(MS_DRAW_BG, ots, p, 0);
    u32 full = (u32)(s32)(s16)mode;
    u32 a1 = 11, a2 = 11, a3 = 11, a4 = 11;
    switch (m) {
    case 6: a2 = full; break;
    case 7: a3 = full; break;
    case 8: a4 = full; break;
    case 9: a1 = full; break;
    default: a1 = a2 = a3 = a4 = full; break;
    }
    p = CALL3(MS_DRAW_BG, ots, p, 1);
    p = CALL3(MS_LAYER_1, ots, p, a1);
    p = CALL3(MS_LAYER_2, ots, p, a2);
    p = CALL3(MS_LAYER_3, ots, p, a3);
    return CALL3(MS_LAYER_4, ots, p, a4);
}

/* 0x8005F1A0 : panneau du haut du fond (128 x 64, page 512,256), au fond de la table d'ordre */
static u32 main_sel_bg_panel(u32 ots, u32 p, u32 lit) {
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(CUR_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, 512, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 453));
    ft4_rgb(p, (lit & 0xffff) ? 76 : 50);
    ft4_uv(p, 0, 0, 0); ft4_uv(p, 1, 128, 0); ft4_uv(p, 2, 0, 64); ft4_uv(p, 3, 128, 64);
    ft4_xy(p, 0, 32, -128); ft4_xy(p, 1, 160, -128); ft4_xy(p, 2, 32, -64); ft4_xy(p, 3, 160, -64);
    ot_add(ots, buf, 0x7FFC, p);                                  /* dernière entrée */
    return p + 40;
}

/* 0x8005EF14 : damier de 5 x 4 tuiles de 64 x 64 (page 448,256) derrière tout le reste */
static u32 main_sel_bg_tiles(u32 ots, u32 p, u32 lit) {
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    s16 l = (s16)lit;
    for (s32 col = 0; col < 5; col++)
        for (s32 row = 0; row < 4; row++) {
            ft4_begin(CUR_PRIM, p);
            wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 448, 256));
            wr16(p + 14, (u16)CALL2(GET_CLUT, 800, 455));
            ft4_rgb(p, l ? 76 : 50);
            ft4_uv(p, 0, 192, 192); ft4_uv(p, 1, 255, 192); ft4_uv(p, 2, 192, 255); ft4_uv(p, 3, 255, 255);
            s32 x = col * 64 - 160, y = row * 64 - 128;
            ft4_xy(p, 0, x, y); ft4_xy(p, 1, x + 64, y); ft4_xy(p, 2, x, y + 64); ft4_xy(p, 3, x + 64, y + 64);
            ot_add(ots, buf, 0x7FFC, p);
            p += 40;
        }
    return p;
}

/* 0x8005F38C : trois grands sprites du fond (page, u, v, x, y, largeur, hauteur), avant-dernière entrée - 1 */
static u32 main_sel_bg_sprites(u32 ots, u32 p, u32 lit) {
    static const s16 tpx[3] = { 384, 384, 320 }, tpy[3] = { 256, 256, 0 };
    static const s16 u[3] = { 0, 0, 0 }, v[3] = { 0, 96, 0 };
    static const s16 x[3] = { -160, 32, -32 }, y[3] = { 40, 56, 72 };
    static const s16 w[3] = { 128, 128, 64 }, h[3] = { 96, 80, 64 };
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (int i = 0; i < 3; i++) {
        ft4_begin(CUR_PRIM, p);
        wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, (u32)(s32)tpx[i], (u32)(s32)tpy[i]));
        wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 449));
        ft4_rgb(p, (lit & 0xffff) ? 76 : 50);
        u8 u0 = (u8)u[i], v0 = (u8)v[i], u1 = (u8)(u0 + (u8)w[i]), v1 = (u8)(v0 + (u8)h[i]);
        ft4_uv(p, 0, u0, v0); ft4_uv(p, 1, u1, v0); ft4_uv(p, 2, u0, v1); ft4_uv(p, 3, u1, v1);
        s32 x1 = x[i] + w[i], y1 = y[i] + h[i];
        ft4_xy(p, 0, x[i], y[i]); ft4_xy(p, 1, x1, y[i]); ft4_xy(p, 2, x[i], y1); ft4_xy(p, 3, x1, y1);
        ot_add(ots, buf, 0x7FF4, p);
        p += 40;
    }
    return p;
}

/* 0x80067280 : boîte du panneau (112 x 80, page 576,256) en (x, y) */
static u32 main_sel_panel_box(u32 ots, u32 p, u32 x, u32 y, u32 mode) {
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(PANEL_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, 576, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 454));
    ft4_uv(p, 0, 0, 128); ft4_uv(p, 1, 112, 128); ft4_uv(p, 2, 0, 208); ft4_uv(p, 3, 112, 208);
    ft4_xy(p, 0, x - 160, y - 128); ft4_xy(p, 1, x - 48, y - 128);
    ft4_xy(p, 2, x - 160, y - 48);  ft4_xy(p, 3, x - 48, y - 48);
    ft4_rgb(p, shade_for((s16)mode, 2));
    ot_add(ots, buf, 0x7FF0, p);
    return p + 40;
}

/* 0x80066BC8 : barre du panneau (208 x 96, page 512,256) ; semi-transparente sauf en mise en avant */
static u32 main_sel_panel_bar(u32 ots, u32 p, u32 x, u32 y, u32 mode) {
    s16 m = (s16)mode;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(PANEL_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 512, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 832, 455));
    ft4_uv(p, 0, 0, 160); ft4_uv(p, 1, 207, 160); ft4_uv(p, 2, 0, 255); ft4_uv(p, 3, 207, 255);
    ft4_xy(p, 0, x - 160, y - 128); ft4_xy(p, 1, x + 48, y - 128);
    ft4_xy(p, 2, x - 160, y - 32);  ft4_xy(p, 3, x + 48, y - 32);
    if (m == 2 || m == 10) wr8(p + 7, rd8(p + 7) & ~2);
    else wr8(p + 7, rd8(p + 7) | 2);
    ft4_rgb(p, shade_for(m, 2));
    ot_add(ots, buf, 0x7FF8, p);
    return p + 40;
}

/* 0x80066E3C : cadre du panneau (96 x 64, page 448,256) ; en mode 2, il s'écarte puis revient (animation de 31
 * images, écart lu dans PANEL_ZOOM) ; mis en avant, il passe devant les autres pièces */
static u32 main_sel_panel_frame(u32 ots, u32 p, u32 x, u32 y, u32 mode) {
    s16 m = (s16)mode;
    zoom_anim(PANEL_FRAME, PANEL_TIMER, m == 2);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(PANEL_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, 448, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 452));
    ft4_uv(p, 0, 0, 192); ft4_uv(p, 1, 95, 192); ft4_uv(p, 2, 0, 255); ft4_uv(p, 3, 95, 255);
    u32 d = rd16(PANEL_ZOOM + 2 * (u32)(s32)rds16(PANEL_FRAME));
    u32 x0 = x - (d + 160), y0 = y - (d + 128), x1 = x + d - 64, y1 = y + d - 64;
    ft4_xy(p, 0, x0, y0); ft4_xy(p, 1, x1, y0); ft4_xy(p, 2, x0, y1); ft4_xy(p, 3, x1, y1);
    wr8(p + 7, rd8(p + 7) & ~2);
    ft4_rgb(p, shade_for(m, 2));
    ot_add(ots, buf, (m == 2 || m == 10) ? 0x7FE4 : 0x7FEC, p);
    return p + 40;
}

/* appelle une pièce du panneau (5e argument sur la pile) */
static u32 panel_piece(u32 fn, u32 ots, u32 p, u32 x, u32 y, u32 mode) {
    SP -= 48;
    wr32(SP + 16, mode);
    p = CALL4(fn, ots, p, x, y);
    SP += 48;
    return p;
}

/* 0x80064E98 : panneau de choix d'un élément (images TIM MS_ITEM_TIM) : en mode 2 (actif), R1 tenu et gauche/droite
 * changent l'élément (avec son et chargement de son image) ; en partie par câble esclave (LINK_STATE 2), l'image de
 * l'élément reçu est rechargée. Dessine ensuite cadre, barre et boîte */
static u32 main_sel_layer3(u32 ots, u32 p, u32 mode) {
    u32 held = 0, pressed = 0;
    wr16(MS_C58C, 0xFFFF);
    if (rds32(LINK_STATE) == 2) {
        CALL1(MS_LOAD_TIM, rd32(MS_ITEM_TIM + (u32)(s32)rds16(SEL_ITEM) * 4));
    } else {
        held = rd16(PAD1_HELD) | rd16(PAD2_HELD);
        pressed = rd16(PAD1_PRESSED) | rd16(PAD2_PRESSED);
    }
    if (rd32(GAME_MODE) != 0 && (held & PAD_R1) && (s16)mode == 2) {
        u32 i = (u32)rd16(SEL_ITEM) - rd16(MS_ITEM_FIRST);
        int moved = 0;
        if (pressed & PAD_LEFT) {
            if ((i & 0xffff) != 0) { i--; moved = 1; }
        } else if (pressed & PAD_RIGHT) {
            if ((s32)(s16)i != rds16(MS_ITEM_COUNT) - 1) { i++; moved = 1; }
        }
        if (moved) {
            CALL2(PLAY_SFX, 3, 127);
            CALL1(MS_LOAD_TIM, rd32(MS_ITEM_TIM + (u32)(s32)(s16)i * 4));
            wr16(SEL_ITEM, (u16)(i + rd16(MS_ITEM_FIRST)));
        }
    }
    s16 m = (s16)mode;
    if (m == 7) {                                  /* mode 7 : cadre en 10, le reste sombre */
        p = panel_piece(MS_PANEL_FRAME, ots, p, 12, 82, 10);
        m = 11;
    } else {
        p = panel_piece(MS_PANEL_FRAME, ots, p, 12, 82, (u32)(s32)m);
    }
    p = panel_piece(MS_PANEL_BAR, ots, p, 7, 81, (u32)(s32)m);
    return panel_piece(MS_PANEL_BOX, ots, p, 87, 89, (u32)(s32)m);
}

/* 0x8005BDB4 : prépare l'affichage du menu : écran 320 x 256, projection, point de vue, deux tables d'ordre de 8192
 * entrées et deux zones de paquets (tas du jeu), trois lumières et l'ambiance ; remet les manettes à zéro */
static void main_sel_init_display(u32 ots) {
    SP -= 112;                                     /* même cadre que l'original : les lumières 1 et 2 sont lues */
    u32 light = SP + 16, view = SP + 64;           /* dans ce cadre sans y être écrites */
    CALL2(INIT_GRAPH, 320, 256);
    CALL1(GS_SET_PROJECTION, 512);
    wr32(view + 0, 0); wr32(view + 4, 0); wr32(view + 8, (u32)-1000);       /* GsRVIEW2 : vp, vr, rz, super */
    for (int k = 3; k < 8; k++) wr32(view + 4 * k, 0);
    CALL1(GS_SET_REF_VIEW2, view);
    wr32(MS_OT_TAGS, CALL1(MALLOC, 0x8000));
    wr32(MS_OT_TAGS + 4, CALL1(MALLOC, 0x8000));
    for (int i = 0; i < 2; i++) {                  /* GsOT : length, org, offset, point, tag */
        u32 ot = ots + 20 * i;
        wr32(ot, 13);
        wr32(ot + 12, 0);
        wr32(ot + 8, 0);
        wr32(ot + 4, rd32(MS_OT_TAGS + 4 * i));
        wr32(ot + 16, rd32(MS_OT_TAGS + 4 * i) + 0x7FFC);
    }
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL3(GS_CLEAR_OT, 0, 0, ots + (u32)(s32)buf * 20);
    wr32(MS_PACKET_AREA, CALL1(MALLOC, 28000));
    wr32(MS_PACKET_AREA + 4, CALL1(MALLOC, 28000));
    CALL1(GS_SET_WORK_BASE, rd32(MS_PACKET_AREA + (u32)(s32)buf * 4));
    wr16(VSYNC_MODE, 2);
    wr16(MS_FLAG_B1FC, 0);
    CALL1(GS_SET_LIGHT_MODE, 0);
    wr32(light, 0); wr32(light + 4, 0); wr32(light + 8, 1);                  /* GsF_LIGHT : direction (0,0,1) */
    wr8(light + 12, 127); wr8(light + 13, 127); wr8(light + 14, 127);        /* couleur */
    for (int i = 0; i < 3; i++) CALL2(GS_SET_FLAT_LIGHT, (u32)i, light + 16 * i);
    CALL3(GS_SET_AMBIENT, 2048, 2048, 2048);
    wr32(PAD_PRESSED, 0); wr32(PAD_HELD, 0); wr32(PAD_B210, 0);
    wr16(PAD1_PRESSED, 0); wr16(PAD1_HELD, 0); wr16(PAD2_PRESSED, 0); wr16(PAD2_HELD, 0);
    wr16(PAD1_REPEAT, 0); wr16(PAD2_REPEAT, 0);
    SP += 112;
}

/* case 1 du menu : seulement dans les modes 2, 3 et 4 */
static int menu_has_item1(void) { u32 m = rd32(GAME_MODE); return m - 2 < 2 || m == 4; }

/* 0x8005BA50 : déplace le curseur du menu principal (6 cases, 2 colonnes x 3 lignes ; la case 1 n'existe qu'en
 * modes 2, 3 et 4). sub : sous-choix gauche/droite (1 ou 2) quand il est ouvert. Renvoie la case, avec 0x8000 si
 * elle est validée, 0x4000 pour un retour, 0x8004 pour START */
static u32 main_sel_menu_cursor(u32 cur, u32 sub) {
    int two_pads = rd32(GAME_MODE) == 3;
    u32 pressed = rd16(PAD1_PRESSED), held = rd16(PAD1_HELD);
    if (two_pads) { pressed |= rd16(PAD2_PRESSED); held |= rd16(PAD2_HELD); }
    if (rd32(GAME_MODE) != 4 && rds16(sub) != 0) {        /* sous-choix ouvert */
        s16 s = rds16(sub);
        if (pressed & PAD_CROSS) { CALL2(PLAY_SFX, 4, 127); return (u32)(s32)(s16)(cur | 0x8000); }
        if (pressed & (PAD_TRIANGLE | PAD_CIRCLE)) { CALL2(PLAY_SFX, 5, 127); return (u32)(s32)(s16)(cur | 0x4000); }
        if (pressed & PAD_LEFT) {
            if (s == 1) { CALL2(PLAY_SFX, 0, 127); wr16(sub, 2); }
            return (u32)(s32)(s16)cur;
        }
        if (pressed & PAD_RIGHT) {
            if (s == 2) { CALL2(PLAY_SFX, 0, 127); wr16(sub, 1); }
            return (u32)(s32)(s16)cur;
        }
        return cur & 0xf;
    }
    if (pressed & (PAD_TRIANGLE | PAD_CIRCLE)) {
        if (rd32(GAME_MODE) != 0) CALL2(PLAY_SFX, 5, 127);
        return (u32)(s32)(s16)(cur | 0x4000);
    }
    if (pressed & PAD_START) return (u32)-32764;
    if (held & PAD_R1) return (u32)(s32)(s16)cur;
    if (pressed & PAD_CROSS) {
        if (two_pads && ((s16)cur == 0 || (s16)cur == 3)) {       /* note la manette qui a validé */
            CALL2(PLAY_SFX, 4, 127);
            wr16(MENU_PLAYER, (rd16(PAD1_PRESSED) & PAD_CROSS) ? 0 : 1);
        }
        return (u32)(s32)(s16)(cur | 0x8000);
    }
    u32 n = cur, skip = 0;
    if (pressed & PAD_UP) {
        n = cur - 2;
        if ((s16)n < 0) n = cur + 4;
        skip = 5;
    } else if (pressed & PAD_DOWN) {
        n = cur + 2;
        if ((s16)n >= 6) n = cur - 4;
        skip = 3;
    } else if (pressed & PAD_LEFT) {
        n = cur - 1;
        if (n & 1) n = cur + 1;
        skip = 0;
    } else if (pressed & PAD_RIGHT) {
        n = cur + 1;
        if (!(n & 1)) n = cur - 1;
        skip = 0;
    } else {
        return (u32)(s32)(s16)cur;
    }
    if ((s16)n == 1 && !menu_has_item1()) n = skip;               /* saute la case 1 absente */
    return (u32)(s32)(s16)n;
}

/* 0x80062ADC : barre du panneau du rider (208 x 96, page 512,256), position fixe ; semi-transparente sauf en mode 0 */
static u32 main_sel_rider_bar(u32 ots, u32 p, u32 mode) {
    s16 m = (s16)mode;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(RIDER_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 512, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 816, 455));
    ft4_uv(p, 0, 0, 64); ft4_uv(p, 1, 208, 64); ft4_uv(p, 2, 0, 160); ft4_uv(p, 3, 208, 160);
    ft4_xy(p, 0, -156, -126); ft4_xy(p, 1, 52, -126); ft4_xy(p, 2, -156, -30); ft4_xy(p, 3, 52, -30);
    if (m == 0 || m == 10) wr8(p + 7, rd8(p + 7) & ~2);
    else wr8(p + 7, rd8(p + 7) | 2);
    ft4_rgb(p, shade_for(m, 0));
    ot_add(ots, buf, 0x7FF8, p);
    return p + 40;
}

/* 0x80062D30 : cadre du panneau du rider (120 x 32, page 448,256) en (x, y) ; en mode 0 il s'anime (écart lu dans
 * RIDER_ZOOM) et passe devant */
static u32 main_sel_rider_frame(u32 ots, u32 p, u32 x, u32 y, u32 mode) {
    s16 m = (s16)mode;
    zoom_anim(RIDER_FRAME, RIDER_TIMER, m == 0);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(RIDER_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, 448, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 450));
    ft4_uv(p, 0, 0, 0); ft4_uv(p, 1, 119, 0); ft4_uv(p, 2, 0, 31); ft4_uv(p, 3, 119, 31);
    u32 d = rd16(RIDER_ZOOM + 2 * (u32)(s32)rds16(RIDER_FRAME));
    u32 x0 = x - (d + 160), y0 = y - (d + 128), x1 = x + d - 40, y1 = y + d - 96;
    ft4_xy(p, 0, x0, y0); ft4_xy(p, 1, x1, y0); ft4_xy(p, 2, x0, y1); ft4_xy(p, 3, x1, y1);
    wr8(p + 7, rd8(p + 7) & ~2);
    ft4_rgb(p, shade_for(m, 0));
    ot_add(ots, buf, (m == 0 || m == 10) ? 0x7FE4 : 0x7FEC, p);
    return p + 40;
}

/* 0x80063324 : portrait du rider n (64 x 80 en (x, y)) : page de texture, coin u,v et palette propres à chacun ;
 * Snowman (6) a une image d'un pixel plus étroite et plus basse */
static u32 main_sel_rider_portrait(u32 ots, u32 p, u32 x, u32 y, u32 mode, u32 rider) {
    static const s16 tpx[7] = { 320, 320, 320, 320, 320, 320, 384 };
    static const s16 u[7] = { 0, 64, 64, 0, 64, 0, 0 }, v[7] = { 80, 80, 160, 160, 0, 0, 176 };
    static const s16 cluty[7] = { 456, 457, 459, 458, 461, 460, 462 };
    s16 m = (s16)mode, n = (s16)rider;              /* n de 0 à 6 (au-delà, l'original lirait sa propre pile) */
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(RIDER_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, (u32)(s32)tpx[n], 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, (u32)(s32)cluty[n]));
    u8 w = n == 6 ? 63 : 64, h = n == 6 ? 79 : 80;
    u8 u0 = (u8)u[n], v0 = (u8)v[n];
    ft4_uv(p, 0, u0, v0); ft4_uv(p, 1, (u8)(u0 + w), v0);
    ft4_uv(p, 2, u0, (u8)(v0 + h)); ft4_uv(p, 3, (u8)(u0 + w), (u8)(v0 + h));
    ft4_xy(p, 0, x - 160, y - 128); ft4_xy(p, 1, x - 96, y - 128);
    ft4_xy(p, 2, x - 160, y - 48);  ft4_xy(p, 3, x - 96, y - 48);
    ft4_rgb(p, shade_for(m, 0));
    ot_add(ots, buf, (m == 0 || m == 10) ? 0x7FE0 : 0x7FF0, p);
    return p + 40;
}

/* 0x800637A4 : nom du rider n (48 x 32 en (x, y), page 320,0) ; celui de Snowman (6) est un pixel plus petit */
static u32 main_sel_rider_name(u32 ots, u32 p, u32 x, u32 y, u32 mode, u32 rider) {
    static const s16 u[7] = { 80, 176, 128, 80, 128, 176, 128 }, v[7] = { 160, 160, 160, 192, 192, 192, 224 };
    s16 m = (s16)mode, n = (s16)rider;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(RIDER_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 320, 0));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 464));
    u8 w = n == 6 ? 47 : 48, h = n == 6 ? 31 : 32;
    u8 u0 = (u8)u[n], v0 = (u8)v[n];
    ft4_uv(p, 0, u0, v0); ft4_uv(p, 1, (u8)(u0 + w), v0);
    ft4_uv(p, 2, u0, (u8)(v0 + h)); ft4_uv(p, 3, (u8)(u0 + w), (u8)(v0 + h));
    ft4_xy(p, 0, x - 160, y - 128); ft4_xy(p, 1, x - 112, y - 128);
    ft4_xy(p, 2, x - 160, y - 96);  ft4_xy(p, 3, x - 112, y - 96);
    ft4_rgb(p, (m == 0 || m == 10) ? 127 : 76);
    ot_add(ots, buf, 0x7FDC, p);
    return p + 40;
}

/* 0x8005F6E4 : petit sprite animé du fond (64 x 16, six images de deux trames chacune, palettes différentes) */
static u32 main_sel_bg_anim(u32 ots, u32 p, u32 lit) {
    static const s16 u[6] = { 0, 64, 0, 64, 0, 64 }, v[6] = { 64, 64, 80, 80, 96, 96 };
    static const s16 x[6] = { -140, -137, -139, -140, -138, -139 };
    static const s16 clutx[6] = { 784, 800, 816, 832, 848, 864 };
    u16 t = (u16)(rd16(BG_ANIM_TIMER) + 1);
    wr16(BG_ANIM_TIMER, t);
    if ((s16)t >= 12) wr16(BG_ANIM_TIMER, 0);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(CUR_PRIM, p);
    s32 k = rds16(BG_ANIM_TIMER) / 2;
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 320, 0));
    wr16(p + 14, (u16)CALL2(GET_CLUT, (u32)(s32)clutx[k], 463));
    ft4_rgb(p, (lit & 0xffff) ? 76 : 50);
    u8 u0 = (u8)u[k], v0 = (u8)v[k];
    ft4_uv(p, 0, u0, v0); ft4_uv(p, 1, (u8)(u0 + 64), v0); ft4_uv(p, 2, u0, (u8)(v0 + 16));
    ft4_uv(p, 3, (u8)(u0 + 64), (u8)(v0 + 16));
    s32 x0 = x[k], y0 = 42;
    ft4_xy(p, 0, x0, y0); ft4_xy(p, 1, x0 + 64, y0); ft4_xy(p, 2, x0, y0 + 16); ft4_xy(p, 3, x0 + 64, y0 + 16);
    ot_add(ots, buf, 0x7FE8, p);
    return p + 40;
}

/* appel à 7 arguments (les trois derniers sur la pile) */
static u32 call7(u32 fn, u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 g) {
    SP -= 72;
    wr32(SP + 16, e); wr32(SP + 20, f); wr32(SP + 24, g);
    u32 r = CALL4(fn, a, b, c, d);
    SP += 72;
    return r;
}
#define call6(fn, a, b, c, d, e, f) call7(fn, a, b, c, d, e, f, 0)
#define call5(fn, a, b, c, d, e)    call7(fn, a, b, c, d, e, 0, 0)

/* droite / gauche sur la manette (boutons appuyés pad) : rider précédent / suivant parmi ceux débloqués */
static void rider_step(u32 pad, u32 rider) {
    u32 b = rd16(pad);
    s32 dir;
    if (b & PAD_RIGHT) dir = -1;
    else if (b & PAD_LEFT) dir = 1;
    else return;
    CALL2(PLAY_SFX, 3, 127);
    wr16(rider, (u16)CALL2(MS_NEXT_RIDER, (u32)(s32)rds16(rider), (u32)dir));
}

/* le rider choisi est-il Cindy ou Irin (2 ou 3) ? */
static int rider_is_2_or_3(u32 rider) { return (u32)rd16(rider) - 2 < 2; }

/* 0x8005FC24 : panneau du rider (disque d'origine seulement : le Remix le modifie) : R1 tenu + gauche/droite change
 * de rider (à deux joueurs, chacun le sien, et deux riders identiques ne gardent pas la même veste) ; dessine le
 * cadre, les noms (et les pièces des deux joueurs) ou le portrait, puis la barre */
static u32 main_sel_rider_panel(u32 ots, u32 p, u32 mode) {
    if (rd32(GAME_MODE) == 3) {
        if (((rd16(PAD1_HELD) & PAD_R1) || (rd16(PAD2_HELD) & PAD_R1)) && (mode & 0xf) == 0) {
            rider_step(PAD1_PRESSED, G_RIDER);
            rider_step(PAD2_PRESSED, G_RIDER2);
            if (rds16(G_RIDER) == rds16(G_RIDER2) && rds16(G_JACKET) == rds16(G_JACKET2)
                && rds16(G_JACKET_B) == rds16(G_JACKET)) {
                u16 j = (u16)(rd16(G_JACKET2) + 1);                  /* même rider, même veste : J2 change */
                wr16(G_JACKET2, j);
                if ((s16)j >= 3) wr16(G_JACKET2, 0);
            }
        }
    } else if (rd32(GAME_MODE) != 0 || rds16(SEL_ITEM) == 0) {
        if ((rd16(PAD1_HELD) & PAD_R1) && (mode & 0xffff) == 0) rider_step(PAD1_PRESSED, G_RIDER);
    }
    if (rds16(G_HIDDEN_OUTFIT) != 0 && rd32(GAME_MODE) != 0) {         /* tenue cachée de Cindy et Irin */
        if (rider_is_2_or_3(G_RIDER)) wr16(G_JACKET_B, rd16(G_JACKET));
        if (rider_is_2_or_3(G_RIDER2)) wr16(G_JACKET2_B, rd16(G_JACKET2));
    }
    u32 fm;
    if (mode & 0x3000) fm = (mode & 0xf) ? (u32)(s32)(s16)mode : 10;
    else if ((s16)mode == 6) { fm = 10; mode = 11; }
    else fm = (u32)(s32)(s16)mode;
    p = call5(MS_RIDER_FRAME, ots, p, 4, 16, fm);
    if (rd32(GAME_MODE) == 3) {
        u32 m = (mode & 0xf) ? 11 : 10, on = (mode & 0xf) ? 0 : 1;
        p = call6(MS_RIDER_NAME, ots, p, 152, 16, m, (u32)(s32)rds16(G_RIDER));
        p = call6(MS_RIDER_NAME, ots, p, 152, 51, m, (u32)(s32)rds16(G_RIDER2));
        p = call7(MS_PLAYER_PIECE, ots, p, 119, 7, m, 0, on);
        p = call7(MS_PLAYER_PIECE, ots, p, 119, 42, m, 1, on);
    } else {
        u32 m = (u32)(s32)(s16)mode;
        p = call6(MS_RIDER_PORTRAIT, ots, p, 122, 12, m, (u32)(s32)rds16(G_RIDER));
        p = call6(MS_RIDER_NAME, ots, p, 64, 54, m, (u32)(s32)rds16(G_RIDER));
    }
    p = CALL3(MS_RIDER_BAR, ots, p, mode & 0xf);
    /* par câble, même rider et même veste des deux côtés : l'esclave change de veste. V1 garde la dernière valeur
     * comparée, comme dans le code d'origine (son appelant ne s'en sert pas, mais elle peut égaler l'entrée) */
    if ((V1 = rd32(GAME_MODE)) == 4 && (s32)(V1 = (u32)(s32)rds16(G_RIDER)) == rds16(G_RIDER2)) {
        s16 j = rds16(G_JACKET);
        V1 = (u32)(s32)j;
        if (j == rds16(G_JACKET2) && (s32)(V1 = (u32)(s32)rds16(G_JACKET_B)) == rds16(G_JACKET2_B)
            && (s32)(V1 = rd32(LINK_STATE)) == 2) {
            wr16(G_JACKET, (u16)(j + 1));
            if ((s16)(j + 1) >= 3) wr16(G_JACKET, 0);
        }
    }
    return p;
}

/* 0x8006E940 : deux barres du panneau 3 (pages 512,256 et 576,256 ; 48 x 128 et 80 x 128) ; semi-transparentes
 * sauf quand le panneau 3 est mis en avant */
static u32 main_sel_panel3_bars(u32 ots, u32 p, u32 mode) {
    static const s16 tpx[2] = { 512, 576 }, u[2] = { 208, 0 }, v[2] = { 64, 0 };
    static const s16 x[2] = { 31, 79 }, w[2] = { 48, 80 };
    s16 m = (s16)mode;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (int i = 0; i < 2; i++) {
        ft4_begin(PANEL3_PRIM, p);
        wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, (u32)(s32)tpx[i], 256));
        wr16(p + 14, (u16)CALL2(GET_CLUT, 848, 455));
        u8 u0 = (u8)u[i], v0 = (u8)v[i], u1 = (u8)(u0 + (u8)w[i] - 1), v1 = (u8)(v0 + 128 - 1);
        ft4_uv(p, 0, u0, v0); ft4_uv(p, 1, u1, v0); ft4_uv(p, 2, u0, v1); ft4_uv(p, 3, u1, v1);
        s32 y = -76;
        ft4_xy(p, 0, x[i], y); ft4_xy(p, 1, x[i] + w[i], y);
        ft4_xy(p, 2, x[i], y + 128); ft4_xy(p, 3, x[i] + w[i], y + 128);
        if (m == 3 || m == 10) wr8(p + 7, rd8(p + 7) & ~2);
        else wr8(p + 7, rd8(p + 7) | 2);
        ft4_rgb(p, shade_for(m, 3));
        ot_add(ots, buf, 0x7FF8, p);
        p += 40;
    }
    return p;
}

/* 0x8006ED18 : cadre du panneau 3 (120 x 32, page 448,256) en (x, y) ; en mode 3 il s'anime (écart lu dans
 * PANEL3_ZOOM) et passe devant */
static u32 main_sel_panel3_frame(u32 ots, u32 p, u32 x, u32 y, u32 mode) {
    s16 m = (s16)mode;
    zoom_anim(PANEL3_FRAME, PANEL3_TIMER, m == 3);
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    ft4_begin(PANEL3_PRIM, p);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 1, 0, 448, 256));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 451));
    ft4_uv(p, 0, 0, 40); ft4_uv(p, 1, 119, 40); ft4_uv(p, 2, 0, 71); ft4_uv(p, 3, 119, 71);
    u32 d = rd16(PANEL3_ZOOM + 2 * (u32)(s32)rds16(PANEL3_FRAME));
    u32 x0 = x - (d + 160), y0 = y - (d + 128), x1 = x + d - 40, y1 = y + d - 96;
    ft4_xy(p, 0, x0, y0); ft4_xy(p, 1, x1, y0); ft4_xy(p, 2, x0, y1); ft4_xy(p, 3, x1, y1);
    wr8(p + 7, rd8(p + 7) & ~2);
    ft4_rgb(p, shade_for(m, 3));
    ot_add(ots, buf, (m == 3 || m == 10) ? 0x7FE4 : 0x7FEC, p);
    return p + 40;
}

/* 0x8006ADB0 : prépare les modèles 3D du menu à partir de l'archive arc (table de positions en mots à arc + 4) :
 * copie les tables de départ dans leurs variables, puis réserve et prépare les modèles 0 à 21 (le 21 est aussitôt
 * remplacé : son bloc de 8960 octets est perdu), les modèles 21 et 22 (7040 octets) et, dans les modes 2, 5, 7 et 8,
 * le modèle 23 si 0x80057452 n'est pas -1 */
static void main_sel_init_models(u32 arc) {
    for (u32 k = 0; k < 36; k += 2) wr16(MS_D0C4 + k, rd16(MS_D0C4_INIT + k));
    static const u8 col[18][2] = {                 /* octets de MS_COLORS (adresse - 0x8007D0A4, valeur) */
        { 8, 96 }, { 10, 96 }, { 0, 64 }, { 4, 0 }, { 1, 127 }, { 5, 0 }, { 2, 127 }, { 6, 127 }, { 12, 0 },
        { 9, 127 }, { 13, 127 }, { 14, 0 }, { 16, 192 }, { 20, 127 }, { 17, 64 }, { 21, 0 }, { 18, 64 }, { 22, 0 } };
    for (int i = 0; i < 18; i++) wr8(MS_COLORS + col[i][0], col[i][1]);
    for (u32 k = 0; k < 72; k += 2) wr16(MS_D050 + k, rd16(MS_D050_INIT + k));
    for (u32 k = 0; k < 12; k += 2) wr16(MS_D098 + k, rd16(MS_D098_INIT + k));
    wr16(MS_D04A, 1);
    wr16(MS_D048, 0);
    wr16(MS_D04C, 2);
    for (s32 i = 0; i < 22; i++) {
        u32 buf = CALL1(MALLOC, 8960);
        wr32(MS_MODEL_BUF + 4 * i, buf);
        wr16(MS_MODEL_N + 2 * i, (u16)CALL3(MS_PREP_MODEL, arc + rd32(arc + 4) * 4, buf, (u32)i));
    }
    for (s32 i = 21; i <= 22; i++) {
        u32 buf = CALL1(MALLOC, 7040);
        wr32(MS_MODEL_BUF + 4 * i, buf);
        wr16(MS_MODEL_N + 2 * i, (u16)CALL3(MS_PREP_OBJ, arc + rd32(arc + 8 + 4 * (i - 21)) * 4, buf, (u32)i));
    }
    u32 gm = V1 = rd32(GAME_MODE);                 /* V1 : dernière valeur lue, comme le code d'origine */
    if ((gm == 2 || gm == 5 || gm - 7 < 2) && (s32)(V1 = (u32)(s32)rds16(G_7452)) != -1) {
        u32 buf = CALL1(MALLOC, 8960);
        wr32(MS_MODEL_BUF + 4 * 23, buf);
        wr16(MS_MODEL_N + 2 * 23, (u16)CALL2(MS_PREP_OBJ_X, arc + rd32(arc + 16) * 4, buf));
    }
}

static void main_sel_reset_b268_(void)  { main_sel_reset_b268(); }
static void main_sel_load_tim_(void)    { main_sel_load_tim(A0); }
static void main_sel_pad_read_(void)    { main_sel_pad_read(); }
static void main_sel_draw_bg_(void)     { V0 = main_sel_draw_bg(A0, A1, A2); }
static void main_sel_draw_screen_(void) { V0 = main_sel_draw_screen(A0, A1, A2); }
static void main_sel_bg_panel_(void)    { V0 = main_sel_bg_panel(A0, A1, A2); }
static void main_sel_bg_tiles_(void)    { V0 = main_sel_bg_tiles(A0, A1, A2); }
static void main_sel_bg_sprites_(void)  { V0 = main_sel_bg_sprites(A0, A1, A2); }
static void main_sel_panel_box_(void)   { V0 = main_sel_panel_box(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_panel_bar_(void)   { V0 = main_sel_panel_bar(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_panel_frame_(void) { V0 = main_sel_panel_frame(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_layer3_(void)      { V0 = main_sel_layer3(A0, A1, A2); }
static void main_sel_init_display_(void)  { main_sel_init_display(A0); }
static void main_sel_menu_cursor_(void) { V0 = main_sel_menu_cursor(A0, A1); }
static void main_sel_rider_bar_(void)   { V0 = main_sel_rider_bar(A0, A1, A2); }
static void main_sel_rider_frame_(void) { V0 = main_sel_rider_frame(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_rider_portrait_(void) { V0 = main_sel_rider_portrait(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void main_sel_rider_name_(void)  { V0 = main_sel_rider_name(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void main_sel_bg_anim_(void)     { V0 = main_sel_bg_anim(A0, A1, A2); }
static void main_sel_rider_panel_(void) { V0 = main_sel_rider_panel(A0, A1, A2); }
static void main_sel_panel3_bars_(void) { V0 = main_sel_panel3_bars(A0, A1, A2); }
static void main_sel_panel3_frame_(void) { V0 = main_sel_panel3_frame(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_init_models_(void) { main_sel_init_models(A0); }

const GameFn game_main_sel_a[] = {
    { 0x8005BA50, 217, 0x9B11A8DC, main_sel_menu_cursor_,     "main_sel_menu_cursor",     OUT_V0,          55 },
    { 0x8005BDB4, 135, 0x18E69A88, main_sel_init_display_,    "main_sel_init_display",    0,               2690 },
    { 0x8005C19C,  68, 0xFFEC3E3B, main_sel_pad_read_,        "main_sel_pad_read",        OUT_V0 | OUT_V1, 133 },
    { 0x8005C2AC, 121, 0xEC4A34E4, main_sel_draw_screen_,     "main_sel_draw_screen",     OUT_V0,          20257 },
    { 0x8005DB60,  61, 0x2AA2865C, main_sel_load_tim_,        "main_sel_load_tim",        0,               820 },
    { 0x8005E740,  17, 0xD4287E4A, main_sel_reset_b268_,      "main_sel_reset_b268",      0,               72 },
    { 0x8005EEA8,  27, 0xBF6E1F64, main_sel_draw_bg_,         "main_sel_draw_bg",         OUT_V0,          4632 },
    { 0x8005EF14, 163, 0x05CB5A24, main_sel_bg_tiles_,        "main_sel_bg_tiles",        OUT_V0,          3353 },
    { 0x8005F1A0, 123, 0xEECA8E7C, main_sel_bg_panel_,        "main_sel_bg_panel",        OUT_V0,          182 },
    { 0x8005F38C, 214, 0x73084A73, main_sel_bg_sprites_,      "main_sel_bg_sprites",      OUT_V0,          678 },
    { 0x8005F6E4, 336, 0x807A9634, main_sel_bg_anim_,         "main_sel_bg_anim",         OUT_V0,          392 },
    { 0x8005FC24, 375, 0x3BE619D8, main_sel_rider_panel_,     "main_sel_rider_panel",     OUT_V0 | OUT_V1, 1048 },
    { 0x80062ADC, 149, 0x3867270E, main_sel_rider_bar_,       "main_sel_rider_bar",       OUT_V0,          189 },
    { 0x80062D30, 269, 0xB3D6F653, main_sel_rider_frame_,     "main_sel_rider_frame",     OUT_V0,          272 },
    { 0x80063324, 288, 0x76033658, main_sel_rider_portrait_,  "main_sel_rider_portrait",  OUT_V0,          271 },
    { 0x800637A4, 210, 0x1F9EB131, main_sel_rider_name_,      "main_sel_rider_name",      OUT_V0,          228 },
    { 0x80064E98, 132, 0xA5B88054, main_sel_layer3_,          "main_sel_layer3",          OUT_V0,          719 },
    { 0x80066BC8, 157, 0xCF541CD4, main_sel_panel_bar_,       "main_sel_panel_bar",       OUT_V0,          200 },
    { 0x80066E3C, 273, 0x223DF9DC, main_sel_panel_frame_,     "main_sel_panel_frame",     OUT_V0,          260 },
    { 0x80067280, 137, 0x560CA78C, main_sel_panel_box_,       "main_sel_panel_box",       OUT_V0,          193 },
    { 0x8006ADB0, 328, 0x0F536DFA, main_sel_init_models_,     "main_sel_init_models",     OUT_V1,          365622 },
    { 0x8006E940, 246, 0x93843068, main_sel_panel3_bars_,     "main_sel_panel3_bars",     OUT_V0,          510 },
    { 0x8006ED18, 273, 0xF4983B24, main_sel_panel3_frame_,    "main_sel_panel3_frame",    OUT_V0,          260 },
    { 0 } };
