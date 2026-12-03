/* Overlay de la course (SBC1.BIN, chargé à 0x8005AEA8) : fonctions restées en code d'origine après la première
 * campagne (deuxième campagne, lot f) : ajout de primitives toutes faites au tampon de dessin, libération des
 * tampons de l'écran de course, curseur, longueur d'un vecteur 2D, tableau des points (chiffres et barres). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
/* ---- fonctions de l'overlay ---- */
#define SBC1_ADD_SPRT       0x80089690u   /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define SBC1_ADD_MODE       0x80089714u   /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */
/* ---- variables de l'exe ---- */
#define GS_PACKET_P         0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
/* ---- variables de l'overlay ---- */
#define BUF_360             0x80090020u   /* u32 : 18 SPRT (20 octets) des images de l'écran de course */
#define BUF_216             0x80090024u   /* u32 : 18 DR_MODE (12 octets) qui vont avec */
#define BUF_180             0x80090028u   /* u32 : 9 SPRT */
#define BUF_108             0x8009002Cu   /* u32 : 9 DR_MODE */
#define BUF_36              0x80090030u   /* u32 : tampon de 36 octets */
#define DOME_PTS            0x80090068u   /* u32 : points du dôme du ciel (10 cercles de 16 points de 8 octets) */

/* ---- fonctions de l'exe (affichage) ---- */
#define SPRITE_ADD_RGB      0x80012A58u   /* sprite_add_rgb(ot, p, x, y, img, rgb, semi) */
#define TPAGE_ADD           0x80012BDCu   /* tpage_add(ot, p, tpage) */
#define TEXT_ADD            0x80012CA0u   /* text_add(ot, p, police, clut, x, y, chaîne, rgb, mode) */
#define NUMBER_ADD          0x80012F10u   /* number_add(ot, p, police, clut, x, y, n, rgb) */
#define NUMBER_ADD_RIGHT    0x80013160u   /* number_add_right(ot, p, police, clut, x, y, n, chiffres, rgb) */
#define SPRITE_ROT_ADD      0x800133B0u   /* sprite_rot_add(ot, p, img, x, y, angle, échelle, rgb) */
#define DRAW_WINDOW         0x8001E09Cu   /* draw_window(ot, p, x, y, l, h, bord, couleur, luminosité, drapeaux) */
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
#define CLIP_TRIANGLE_FT    0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) : découpe par le plan
                                           * proche ; sommets rendus : +0 xyz, +16 z écran, +24 xy, +32 UV */
#define TMD_DIV_FT3         0x800246D0u   /* draw_mesh_ft3 : triangles FT3 éclairés subdivisés (mêmes arguments) */
#define SUBDIV_FT3_TOP      0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SET_POLY_FT3        0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_FT4        0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define GS_DIV              0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut de l'objet) */
#define GS_ID_MATRIX        0x80059160u   /* MATRIX (32 octets) : matrice unité */
#define SCREEN_W            0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H            0x80059158u   /* s32 : hauteur */
/* ---- fonctions de l'overlay (suite) ---- */
#define SBC1_TEXT_SPRT      0x800886BCu   /* texte en sprites (ot, sprite, chaîne, x, y, pas x, pas y, retour) */
#define SBC1_DRAW_POINTS_ROW 0x80080DB8u  /* rangée des six notes (ot, p, notes, x, temps) */
#define SBC1_DRAW_POINTS_VALUE 0x80080FF4u /* une note qui apparaît chiffre par chiffre (ot, p, x, y, n, temps) */
#define SBC1_DRAW_BIG_NUMBER 0x80081294u  /* grand nombre agrandi (ot, p, x, y, n, échelle) */
#define SBC1_FIND_OBJECT    0x8008A144u   /* objet d'identifiant id dans la table (ou 0) */
#define SBC1_ALLOC_OBJECT   0x8008A24Cu   /* crée l'objet id */
#define SBC1_FREE_OBJECT    0x8008A318u   /* libère l'objet id */
#define SBC1_SWAP_OBJECTS   0x8008A3B4u   /* échange deux objets (table, liste, id, autre id) */
#define SBC1_SPRITE_RGB     0x80088BE8u   /* couleur du sprite n de SPRITES (n, semi-transparent, r, g, b) */
#define SBC1_PRINT          0x800888C0u   /* texte avec un sprite de SPRITES (ot, n, chaîne, colonne, ligne, retour) */
#define SBC1_POINTS_CLOSE   0x80084A98u   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
/* ---- variables de l'overlay (suite) ---- */
#define FONT_TEXT           0x8008E9C8u   /* police du texte (u, v, s16 largeur en +4, s16 hauteur en +6) */
#define FONT_TEXT_W         0x8008E9CCu   /* s16 : largeur d'un caractère de FONT_TEXT */
#define FONT_DIGITS         0x8008E9D0u   /* police des chiffres */
#define FONT_RGB            0x8008E9D8u   /* couleur du texte (3 octets et décalage des codes) */
#define FONT_CLUT           29502         /* palette des polices (GetClut(960, 460)) */
#define PTS_COL_IMGS        0x8008BF68u   /* 6 descriptions d'image (10 octets) : titres des six colonnes */
#define PTS_WIN_RGB         0x8008BFA4u   /* 2 couleurs (4 octets) : fond de la fenêtre, puis titres */
#define PTS_DIGIT_IMG       0x8008BFACu   /* image d'un chiffre (u = 8 x chiffre) */
#define PTS_UNIT_IMG        0x8008BFB8u   /* image qui suit le nombre */
#define PTS_RGBS            0x8008BFC4u   /* 2 couleurs (4 octets) : chiffres, puis image qui suit */
#define BIG_DIGIT_IMG       0x8008BFCCu   /* image d'un grand chiffre (u = 12 x chiffre + 128) */
#define BIG_UNIT_IMG        0x8008BFD8u   /* image qui suit le grand nombre */
#define BIG_RGB             0x8008BFE4u   /* couleur (4 octets) du grand nombre */
#define HUD_SPRITE_B        0x8009100Cu   /* s32 : numéro du sprite de SPRITES (police) des menus */
#define MENU_CURSOR         0x8008FFC0u   /* s32 : ligne choisie du menu de la course */
#define MENU_BLINK_DIR      0x8008CD10u   /* s16 : sens du clignotement du cadre (non nul : s'allume) */
#define MENU_BLINK          0x8008CD12u   /* s16 : niveau du clignotement (0..255) */
#define S_MENU_ARROW        0x8008BD28u   /* marque devant la ligne choisie */
#define SBC1_NEAR_Z         0x80090DD4u   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée */
#define VIEW_CLIP           0x80090DFCu   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */
#define TOTAL_IMG           0x8008C1C0u   /* description d'image (10 octets) du fond de la case du total */
#define TOTAL_RGB           0x8008C1CCu   /* couleur (4 octets) de ce fond */
#define S_DOT               0x8008C1D0u   /* "." : virgule du total */
#define SPRITES             0x80090E10u   /* 8 x 52 octets : SPRT, DR_MODE, s16 pas x, s16 pas y */
#define ROT_CACHED          0x80090DE0u   /* SVECTOR : rotation de ROT_MATRIX_2 (refaite seulement au changement) */
#define ROT_CUR             0x80091070u   /* SVECTOR : rotation courante (angles sur 12 bits) */
#define ROT_MATRIX_2        0x80091190u   /* MATRIX : matrice de la rotation inverse de ROT_CUR */

/* ================================================================== primitives toutes faites */

/* copie n mots de src à la prochaine primitive libre et la chaîne dans l'entrée ot de la table d'ordre */
static void add_prim_copy(u32 ot, u32 src, u32 nwords) {
    u32 p = rd32(GS_PACKET_P);
    for (u32 i = 0; i < nwords; i++) wr32(p + 4 * i, rd32(src + 4 * i));
    wr32(p, (rd32(p) & 0xFF000000u) | (rd32(ot) & 0x00FFFFFFu));
    wr32(GS_PACKET_P, p + 4 * nwords);
    wr32(ot, (rd32(ot) & 0xFF000000u) | (p & 0x00FFFFFFu));
}

/* 0x80089690 : copie un SPRT (20 octets) et le chaîne dans l'entrée ot */
static void sbc1_add_sprt(u32 ot, u32 sprt) { add_prim_copy(ot, sprt, 5); }
static void sbc1_add_sprt_(void) { sbc1_add_sprt(A0, A1); }

/* 0x80089714 : copie un DR_MODE (12 octets) et le chaîne dans l'entrée ot */
static void sbc1_add_mode(u32 ot, u32 mode) { add_prim_copy(ot, mode, 3); }
static void sbc1_add_mode_(void) { sbc1_add_mode(A0, A1); }

/* 0x8007617C : curseur (14e sprite de BUF_360, placé en x, y) dans la 4e entrée de la table d'ordre de db */
static void sbc1_draw_marker(u32 db, u32 x, u32 y) {
    SP -= 24;
    u32 ot = rd32(db + 4) + 12;
    u32 sprt = rd32(BUF_360) + 13 * 20;
    wr16(sprt + 8, (u16)x);
    wr16(sprt + 10, (u16)y);
    CALL2(SBC1_ADD_SPRT, ot, sprt);
    CALL2(SBC1_ADD_MODE, ot, rd32(BUF_216) + 13 * 12);
    SP += 24;
}
static void sbc1_draw_marker_(void) { sbc1_draw_marker(A0, A1, A2); }

/* ================================================================== libérations */

/* 0x80076968 : rend au tas les trois petits tampons d'images (BUF_180, BUF_108, BUF_36) */
static void sbc1_free_bufs_b(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(BUF_180));
    CALL1(HEAP_FREE, rd32(BUF_108));
    CALL1(HEAP_FREE, rd32(BUF_36));
    SP += 24;
}

/* 0x800795A0 : rend au tas les points du dôme du ciel */
static void sbc1_free_dome(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(DOME_PTS));
    SP += 24;
}


/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* ================================================================== textes en sprites */

/* 0x800886BC : écrit la chaîne str avec le sprite modèle sprt (+8 x, +10 y, +12 u, +13 v, +16 s16 largeur et
 * +18 s16 hauteur d'un caractère sur la planche : le code c prend la case (c & 15, c / 16 - 2)), à partir de (x, y),
 * en avançant de dx par caractère ; si wrap : retour à la ligne (x, y + dy) au bord droit de l'écran, et en haut
 * passé le bas. Renvoie le nombre de caractères. */
static u32 sbc1_text_sprt(u32 ot, u32 sprt, u32 str, u32 x, u32 y, u32 dx, u32 dy, u32 wrap) {
    SP -= 56;
    wr16(sprt + 8, (u16)x);
    wr16(sprt + 10, (u16)y);
    u32 n = 0;
    for (u8 c; (c = rd8(str)) != 0; str++, n++) {
        u8 u = rd8(sprt + 12), v = rd8(sprt + 13);
        wr8(sprt + 12, (u8)(u + (u32)rds16(sprt + 16) * (c & 15)));
        wr8(sprt + 13, (u8)(rd8(sprt + 13) + (u32)rds16(sprt + 18) * (u32)(s32)(s16)((c >> 4) - 2)));
        CALL2(SBC1_ADD_SPRT, ot, sprt);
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
static void sbc1_text_sprt_(void) {
    V0 = sbc1_text_sprt(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7));
}

/* 0x800888C0 : écrit str avec le sprite n de SPRITES, en colonne col et ligne row (en caractères, depuis le coin
 * haut gauche de l'écran) ; col < 0 : centré en x ; row < 0 : au milieu en y ; puis le DR_MODE du sprite */
static void sbc1_print(u32 ot, u32 n, u32 str, s32 col, s32 row, u32 wrap) {
    SP -= 72;
    u32 slot = SPRITES + n * 52;
    s16 dx = rds16(slot + 32), dy = rds16(slot + 34);
    u32 x, y;
    if (col < 0) x = (0u - (u32)((s32)CALL1(STRLEN, str) >> 1)) * (u32)rds16(slot + 16);
    else         x = (u32)col * (u32)rds16(slot + 16) - (u32)(rds32(SCREEN_W) >> 1);
    if (row < 0) y = 0;
    else         y = (u32)row * (u32)rds16(slot + 18) - (u32)(rds32(SCREEN_H) >> 1);
    wr32(SP + 16, y); wr32(SP + 20, (u32)(s32)dx); wr32(SP + 24, (u32)(s32)dy); wr32(SP + 28, wrap);
    CALL4(SBC1_TEXT_SPRT, ot, slot, str, x);
    CALL2(SBC1_ADD_MODE, ot, slot + 20);
    SP += 72;
}
static void sbc1_print_(void) { sbc1_print(A0, A1, A2, (s32)A3, (s32)game_arg(4), game_arg(5)); }

/* ================================================================== tableau des résultats */

/* 0x80083888 : case du total (valeur en dixièmes de point, affichée « dd.d » : val / 10, sans le dernier chiffre)
 * à droite d'une ligne du tableau, en (x, y) ; rien si val < 0 ; renvoie l'adresse qui suit */
static u32 sbc1_draw_total_box(u32 ot, u32 p, u32 x, u32 y, s32 val) {
    SP -= 96;
    u32 img = SP + 40, rgb = SP + 56;
    copy_bytes(img, TOTAL_IMG, 10);
    copy_bytes(rgb, TOTAL_RGB, 4);
    if (val < 0) { SP += 96; return p; }
    s32 tenths = val / 10;
    x += (u32)rds16(FONT_TEXT_W) * 4;
    wr32(SP + 16, img); wr32(SP + 20, rgb); wr32(SP + 24, 0);
    p = CALL4(SPRITE_ADD_RGB, ot, p, x, y);                   /* fond de la case */
    p = CALL3(TPAGE_ADD, ot, p, rd16(img + 8));
    x -= (u32)rds16(FONT_TEXT_W);                             /* chiffre après la virgule */
    wr32(SP + 16, x); wr32(SP + 20, y); wr32(SP + 24, (u32)(tenths % 10)); wr32(SP + 28, 0);
    p = CALL4(NUMBER_ADD, ot, p, FONT_DIGITS, FONT_CLUT);
    x -= (u32)rds16(FONT_TEXT_W);                             /* virgule */
    wr32(SP + 16, x); wr32(SP + 20, y); wr32(SP + 24, S_DOT); wr32(SP + 28, FONT_RGB); wr32(SP + 32, 0);
    p = CALL4(TEXT_ADD, ot, p, FONT_TEXT, FONT_CLUT);
    x -= (u32)rds16(FONT_TEXT_W) * 2;                         /* partie entière, sur deux chiffres */
    wr32(SP + 16, x); wr32(SP + 20, y); wr32(SP + 24, (u32)(tenths / 10)); wr32(SP + 28, 2); wr32(SP + 32, 0);
    p = CALL4(NUMBER_ADD_RIGHT, ot, p, FONT_DIGITS, FONT_CLUT);
    SP += 96;
    return p;
}
static void sbc1_draw_total_box_(void) { V0 = sbc1_draw_total_box(A0, A1, A2, A3, (s32)game_arg(4)); }

/* 0x800815EC : espacement du tableau des adversaires : chaque adversaire (8 x 168 octets dans opp) a pour total
 * ses deux notes +14 et +16 (négatives comptées 0) ; dans l'ordre du classement (order : 8 indices), chacun reçoit
 * en +154 la position du précédent plus l'écart de leurs totaux + 200, écart limité à 400 ; le premier : 0 */
static void sbc1_opp_spacing(u32 opp, u32 order) {
    s32 total[8];
    for (int i = 0; i < 8; i++) {
        u32 o = opp + 168 * (u32)i;
        s16 a = rds16(o + 14), b = rds16(o + 16);
        total[i] = (a < 0 ? 0 : a) + (b < 0 ? 0 : b);
    }
    wr16(opp + rd32(order) * 168 + 154, 0);
    s32 prev_total = total[rd32(order)];
    for (int k = 1; k < 8; k++) {
        u32 cur = rd32(order + 4 * (u32)k), prev = rd32(order + 4 * (u32)(k - 1));
        s32 d = prev_total - total[cur] + 200;
        if (d >= 400) d = 400;
        wr16(opp + cur * 168 + 154, (u16)(rd16(opp + prev * 168 + 154) + (u32)d));
        prev_total = total[cur];
    }
}
static void sbc1_opp_spacing_(void) { sbc1_opp_spacing(A0, A1); }

/* ================================================================== calculs */

/* 0x80088C3C : tourne le VECTOR (32 bits) in par l'inverse de la rotation courante ROT_CUR (out = ROT_MATRIX_2 . in) ; la
 * matrice n'est refaite que si ROT_CUR a changé depuis la dernière fois */
static void sbc1_rotate_vector_l(u32 in, u32 out) {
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
static void sbc1_rotate_vector_l_(void) { sbc1_rotate_vector_l(A0, A1); }

/* ================================================================== tableau des points (six notes et total) */

/* 0x80081294 : écrit n en grands chiffres (agrandis de scale / 256), aligné à droite sur x, suivi de son unité
 * (BIG_UNIT_IMG) ; 5 chiffres au plus ; renvoie l'adresse qui suit */
static u32 sbc1_draw_big_number(u32 ot, u32 p, u32 x, u32 y, s32 n, s32 scale) {
    SP -= 104;
    u32 digit = SP + 32, unit = SP + 48, rgb = SP + 64;
    copy_bytes(digit, BIG_DIGIT_IMG, 10);
    copy_bytes(unit, BIG_UNIT_IMG, 10);
    copy_bytes(rgb, BIG_RGB, 4);
    x += (u32)((s32)((u32)scale * 60) >> 9);
    wr32(SP + 16, y); wr32(SP + 20, 0); wr32(SP + 24, (u32)scale); wr32(SP + 28, rgb);
    p = CALL4(SPRITE_ROT_ADD, ot, p, unit, x);
    x -= (u32)((s32)((u32)rds16(unit + 2) * (u32)scale) >> 8);
    for (int k = 0; k < 5; k++) {
        s32 q = n / 10;
        wr8(digit, (u8)((u32)(n - q * 10) * 12 - 128));
        wr32(SP + 16, y); wr32(SP + 20, 0); wr32(SP + 24, (u32)scale); wr32(SP + 28, rgb);
        p = CALL4(SPRITE_ROT_ADD, ot, p, digit, x);
        n = q;
        if (n == 0) break;
        x -= (u32)((s32)((u32)rds16(digit + 2) * (u32)scale) >> 8);
    }
    SP += 104;
    return p;
}
static void sbc1_draw_big_number_(void) {
    V0 = sbc1_draw_big_number(A0, A1, A2, A3, (s32)game_arg(4), (s32)game_arg(5));
}

/* 0x80080FF4 : écrit la note n (4 chiffres au plus, sans zéros à gauche) suivie de son unité, en (x, y) ; chaque
 * élément apparaît à son tour (t : temps écoulé ; l'unité au temps 0, puis un chiffre de plus à chaque image, de
 * droite à gauche), en se réduisant pendant 6 images jusqu'à sa taille ; renvoie l'adresse qui suit */
static u32 sbc1_draw_points_value(u32 ot, u32 p, u32 x, u32 y, s32 n, s32 t) {
    SP -= 128;
    u32 digit_img = SP + 48, unit_img = SP + 64, rgbs = SP + 80, digits = SP + 32;
    copy_bytes(digit_img, PTS_DIGIT_IMG, 10);
    copy_bytes(unit_img, PTS_UNIT_IMG, 10);
    copy_bytes(rgbs, PTS_RGBS, 8);
    /* chiffres, du poids fort (digits[0]) au faible (digits[3]) ; -1 : rien à écrire */
    wr32(digits + 12, (u32)(n % 10));
    s32 q = n;
    for (int i = 2; i >= 0; i--) {
        q /= 10;
        wr32(digits + 4 * (u32)i, q > 0 ? (u32)(q % 10) : (u32)-1);
    }
    u32 cx = x + 36;
    for (int i = 4; i >= 0; i--, cx -= 8) {
        s32 age = t - i;
        if (age < 0) continue;
        if (i < 4) {
            s32 d = rds32(digits + 4 * (u32)i);
            if (d < 0) continue;
            wr8(digit_img, (u8)(d << 3));
            u32 scale = age < 6 ? (u32)(6 - age) * 368 : 256;
            wr32(SP + 16, y); wr32(SP + 20, 0); wr32(SP + 24, scale); wr32(SP + 28, rgbs);
            p = CALL4(SPRITE_ROT_ADD, ot, p, digit_img, cx);
        } else {
            u32 scale = age < 6 ? (u32)(6 - age) << 8 : 256;
            wr32(SP + 16, y); wr32(SP + 20, 0); wr32(SP + 24, scale); wr32(SP + 28, rgbs + 4);
            p = CALL4(SPRITE_ROT_ADD, ot, p, unit_img, cx + 5);
        }
    }
    SP += 128;
    return p;
}
static void sbc1_draw_points_value_(void) {
    V0 = sbc1_draw_points_value(A0, A1, A2, A3, (s32)game_arg(4), (s32)game_arg(5));
}

/* 0x80080DB8 : rangée des six notes vals[0..5] (une colonne tous les 48 points, la dernière apparaît la
 * première, 3 images d'écart), titres des colonnes, et la fenêtre qui les entoure (x : décalage horizontal) ;
 * renvoie l'adresse qui suit */
static u32 sbc1_draw_points_row(u32 ot, u32 p, u32 vals, u32 x, s32 t) {
    SP -= 144;
    u32 titles = SP + 40, rgbs = SP + 104;
    copy_bytes(titles, PTS_COL_IMGS, 60);
    copy_bytes(rgbs, PTS_WIN_RGB, 8);
    for (int i = 5; i >= 0; i--) {
        wr32(SP + 16, rd32(vals + 4 * (u32)i));
        wr32(SP + 20, (u32)(t - 15 + 3 * (5 - i)));
        p = CALL4(SBC1_DRAW_POINTS_VALUE, ot, p, x + 95 - 48 * (u32)(5 - i), (u32)-24);
    }
    for (u32 i = 0; i < 6; i++) {
        u32 img = titles + 10 * i;
        wr32(SP + 16, img); wr32(SP + 20, rgbs + 4); wr32(SP + 24, 0);
        p = CALL4(SPRITE_ADD_RGB, ot, p, x - 137 + 48 * i, (u32)-46);
        p = CALL3(TPAGE_ADD, ot, p, rd16(img + 8));
    }
    wr32(SP + 16, 290); wr32(SP + 20, 34); wr32(SP + 24, 2); wr32(SP + 28, rgbs);
    wr32(SP + 32, 128); wr32(SP + 36, 128);
    p = CALL4(DRAW_WINDOW, ot, p, x - 145, (u32)-48);
    SP += 144;
    return p;
}
static void sbc1_draw_points_row_(void) { V0 = sbc1_draw_points_row(A0, A1, A2, A3, (s32)game_arg(4)); }

/* 0x80080C80 : tableau des points d'un saut, animé : *timer compte les images (rien si négatif) ; de l'image 36 à
 * 50 le total des six notes tombe en grand en se réduisant, ensuite il reste en place ; jusqu'à l'image 13 la
 * rangée des notes glisse depuis la droite ; renvoie l'adresse qui suit */
static u32 sbc1_draw_points_panel(u32 ot, u32 p, u32 vals, u32 timer) {
    SP -= 40;
    s32 tm = rds32(timer);
    if (tm >= 0) {
        wr32(timer, (u32)(tm + 1));
        u32 sum = 0;
        for (u32 i = 0; i < 6; i++) sum += rd32(vals + 4 * i);
        if (tm >= 36) {
            u32 y, scale;
            if (tm < 51) {
                s32 m = 45 - tm;
                y = (u32)(-28 - m * m);
                scale = (u32)(51 - tm) * 64 + 256;
            } else {
                y = (u32)-64;
                scale = 256;
            }
            wr32(SP + 16, sum); wr32(SP + 20, scale);
            p = CALL4(SBC1_DRAW_BIG_NUMBER, ot, p, 0, y);
        }
        u32 slide = 0;
        if (tm < 14) {
            s32 d = 14 - tm;
            slide = (u32)((s32)((u32)d * (u32)(d * 320)) / 196);
        }
        wr32(SP + 16, (u32)(tm - 14));
        p = CALL4(SBC1_DRAW_POINTS_ROW, ot, p, vals, slide);
    }
    SP += 40;
    return p;
}
static void sbc1_draw_points_panel_(void) { V0 = sbc1_draw_points_panel(A0, A1, A2, A3); }

/* ================================================================== objets animés (voir sbc1_d.c) */

/* 0x8008A5D8 : défait une commande d'animation (pendant de sbc1_anim_command, sbc1_d.c : mot de commande =
 * identifiant sur 16 bits, opération sur 4, options sur 4, longueur en mots sur 8). Seules les transformations
 * relatives du repère (opération 1, option 1) changent de sens : rotation et translation retranchées (l'échelle
 * est multipliée comme à l'aller) ; le reste est rejoué tel quel (attribut, échange, repère parent, création ou
 * libération) ; pas de lumière. Renvoie la commande suivante. */
static u32 sbc1_anim_command_undo(u32 cmd, u32 tbl, u32 list) {
    u32 w = rd32(cmd), args = cmd + 4;
    u32 id = w & 0xffff, op = (w >> 16) & 0xf, fl = (w >> 20) & 0xf;
    SP -= 168;
    u32 obj = CALL2(SBC1_FIND_OBJECT, tbl, id), o = obj, m, par;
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
        CALL4(SBC1_SWAP_OBJECTS, tbl, list, id, rd16(args));
        break;
    case 3:
        if (rd32(SP + 168 + 16) == 2) break;          /* 5e argument */
        {
            u32 sup = rd32(args);
            if (sup == 0 || sup == 0xffff) wr32(rd32(o + 4) + 72, 0);
            else {
                u32 s = CALL2(SBC1_FIND_OBJECT, tbl, sup);
                wr32(rd32(o + 4) + 72, rd32(s + 4));
            }
        }
        break;
    case 8:
        if (fl == 0) { if (!obj) CALL2(SBC1_ALLOC_OBJECT, tbl, id); }
        else if (fl == 1) { if (obj) CALL2(SBC1_FREE_OBJECT, tbl, id); }
        break;
    }
    SP += 168;
    return cmd + (w >> 24) * 4;
}
static void sbc1_anim_command_undo_(void) { V0 = sbc1_anim_command_undo(A0, A1, A2); }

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
    CALL2(SBC1_ADD_MODE, rd32(db + 4), mode);
}

/* 0x80074280 : menu de la course (pause…) : items = count chaînes (nulle : ligne absente), écrites en colonne col
 * (négative : centrées) à partir de la ligne row avec le sprite HUD_SPRITE_B ; la ligne MENU_CURSOR en vert, avec
 * une marque devant (ou un cadre clignotant si centré). Boutons : b1, b2 (bits présents dans l'un et pas dans
 * l'autre) : croix (0x40, dans b2) : renvoie la ligne choisie ; start (0x800, dans b1) ou triangle, rond, carré
 * (0xB0, dans b2) : renvoie -2 ; haut / bas (0x1000 / 0x4000, dans b1) : ligne précédente / suivante (en boucle) ;
 * sinon -1. db nul : rien n'est dessiné ni joué. */
static s32 sbc1_menu(u32 db, u32 items, s16 count, s16 col, s16 row, u32 b1, u32 b2) {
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
        CALL4(SBC1_SPRITE_RGB, rd32(HUD_SPRITE_B), 0, 128, 128);
        s32 line = row;
        for (s32 i = 0; i < count; i++) {
            u32 str = rd32(items + 4 * (u32)i);
            if (str == 0) continue;
            if ((u32)i == rd32(MENU_CURSOR)) {
                wr32(SP + 16, 0);
                CALL4(SBC1_SPRITE_RGB, rd32(HUD_SPRITE_B), 0, 0, 255);
                wr32(SP + 16, (u32)line); wr32(SP + 20, 0);
                CALL4(SBC1_PRINT, rd32(db + 4) + 12, rd32(HUD_SPRITE_B), str, (u32)(s32)col);
                if (col < 0) menu_draw_highlight(db, line, width, ch);
                else {
                    wr32(SP + 16, (u32)line); wr32(SP + 20, 0);
                    CALL4(SBC1_PRINT, rd32(db + 4) + 12, rd32(HUD_SPRITE_B), S_MENU_ARROW, (u32)(col - 2));
                }
                wr32(SP + 16, 128);
                CALL4(SBC1_SPRITE_RGB, rd32(HUD_SPRITE_B), 0, 128, 128);
            } else {
                wr32(SP + 16, (u32)line); wr32(SP + 20, 0);
                CALL4(SBC1_PRINT, rd32(db + 4) + 12, rd32(HUD_SPRITE_B), str, (u32)(s32)col);
            }
            line++;
        }
    }
    SP += 144;
    return result;
}
static void sbc1_menu_(void) {
    V0 = (u32)sbc1_menu(A0, A1, (s16)A2, (s16)A3, (s16)game_arg(4), game_arg(5), game_arg(6));
}

/* ================================================================== triangles texturés plats éclairés (FT3) */

/* commandes du GTE (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */

/* code de sortie d'un point (x, y) de l'écran par rapport à VIEW_CLIP (bits 0-1 : à gauche / à droite, bits 2-3 :
 * en haut / en bas) */
static u32 outcode(u32 xy) {
    s32 x = rds16(xy), y = rds16(xy + 2);
    u32 c = x < rds32(VIEW_CLIP) ? 1 : 0;
    if (rds32(VIEW_CLIP + 8) < x) c |= 2;
    if (y < rds32(VIEW_CLIP + 4)) c |= 4;
    if (rds32(VIEW_CLIP + 12) < y) c |= 8;
    return c;
}

/* rejet d'une face : aucun sommet dans l'écran et chaque côté reste du même côté de l'écran en x ou en y */
static int face_outside(u32 c0, u32 c1, u32 c2) {
    if (c0 == 0 || c1 == 0 || c2 == 0) return 0;
    int out01 = (c0 & 3) == (c1 & 3) || (c0 & 12) == (c1 & 12);
    int out12 = (c1 & 3) == (c2 & 3) || (c1 & 12) == (c2 & 12);
    int out20 = (c2 & 3) == (c0 & 3) || (c2 & 12) == (c0 & 12);
    return out01 && out12 && out20;
}

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(e) & 0x00ffffff));
    wr32(e, (rd32(e) & 0xff000000) | (p & 0x00ffffff));
}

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

/* UV et xy d'un sommet découpé dans le sommet n d'un POLY_FT3 / POLY_FT4 (8 octets par sommet dès +8) */
static void ft_vertex(u32 out, int n, u32 a) {
    wr32(out + 8 + 8 * n, rd32(a + 24));
    wr16(out + 12 + 8 * n, rd16(a + 32));
}

/* une face FT3 éclairée du TMD (24 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16 normale, +18..+22
 * sommets), couleur de base gris moyen ; frame : cadre de 232 octets de sbc1_sort_ft3 ; rend la suite des paquets */
static u32 sort_ft3_one(u32 prim, u32 vert, u32 norm, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 112, clip = frame + 32;
    wr8(rgbc, 128); wr8(rgbc + 1, 128); wr8(rgbc + 2, 128); wr8(rgbc + 3, 0x24);
    u32 v0 = vert + rd16(prim + 18) * 8u, v1 = vert + rd16(prim + 20) * 8u, v2 = vert + rd16(prim + 22) * 8u;
    u32 n = norm + rd16(prim + 16) * 8u;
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
            return CALL4(TMD_DIV_FT3, prim, vert, norm, out);
        }
        CALL1(SET_POLY_FT3, out);
        gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
        gte_command(GTE_NCCS);
        wr32(out + 4, gte_read_data(22));
        wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 8 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 20, rd16(prim + 8));
        wr8(out + 7, 0x24);
        wr16(out + 28, rd16(prim + 12));
        otz >>= shift & 31;
        ot_link(rd32(ot + 4) + (u32)otz * 4, out);
        return out + 32;
    }
    /* découpe par le plan proche */
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12); wr32(SP + 24, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_FT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    gte_load(0, n); gte_load(1, n + 4); gte_load(6, rgbc);
    gte_command(GTE_NCCS);
    wr32(rgbc, gte_read_data(22));                              /* couleur éclairée de la face */
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            subdiv_face(scr, prim, rgbc, e);
            subdiv_vertex_rgb(scr + 24, rd32(clip + 4 * i), rgbc);
            subdiv_vertex_rgb(scr + 48, rd32(clip + 4 * i + 4), rgbc);
            subdiv_vertex_rgb(scr + 72, rd32(clip), rgbc);
            out = CALLR2(0x80087B40u, SUBDIV_FT3_TOP, out, scr);
        }
        return out;
    }
    for (s32 i = 1; i < nv - 1;) {                              /* éventail : deux triangles par quadrilatère */
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            CALL1(SET_POLY_FT4, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            ft_vertex(out, 0, a); ft_vertex(out, 1, b); ft_vertex(out, 2, c);
            ft_vertex(out, 3, rd32(clip + 4 * i + 8));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x2C);
            ot_link(e, out);
            out += 40; i += 2;
        } else {
            CALL1(SET_POLY_FT3, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            ft_vertex(out, 0, a); ft_vertex(out, 1, b); ft_vertex(out, 2, c);
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x24);
            ot_link(e, out);
            out += 32; i++;
        }
    }
    return out;
}

/* 0x800873CC : tri des triangles texturés plats éclairés d'un TMD (code 0x24) pour un objet proche de la caméra :
 * comme la routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la
 * couleur de base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur
 * place. Rend la suite des paquets. */
static u32 sbc1_sort_ft3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 232;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 24) {
        out = sort_ft3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 232;
    return out;
}
static void sbc1_sort_ft3_(void) {
    V0 = sbc1_sort_ft3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

/* ================================================================== calculs (suite) */

/* 0x80087ECC : longueur du vecteur (x, y), pris sur 16 bits signés */
static u32 sbc1_length_2d(u32 x, u32 y) {
    SP -= 24;
    s32 ax = (s16)x, ay = (s16)y;
    if (ax < 0) ax = -ax;
    if (ay < 0) ay = -ay;
    u32 r = CALL1(SQUARE_ROOT0, (u32)ax * (u32)ax + (u32)ay * (u32)ay);
    SP += 24;
    return r;
}
static void sbc1_length_2d_(void) { V0 = sbc1_length_2d(A0, A1); }

const GameFn game_sbc1_f[] = {
    { 0x80089690,  33, 0x96704BC7, sbc1_add_sprt_,    "sbc1_add_sprt",    0,      33 },
    { 0x80089714,  28, 0x7EA66516, sbc1_add_mode_,    "sbc1_add_mode",    0,      28 },
    { 0x8007617C,  22, 0xFB256A97, sbc1_draw_marker_, "sbc1_draw_marker", 0,      83 },
    { 0x80076968,  18, 0xD0B25672, sbc1_free_bufs_b,  "sbc1_free_bufs_b", 0,      113 },
    { 0x800795A0,  10, 0x4CE7A9EC, sbc1_free_dome,    "sbc1_free_dome",   0,      45 },
    { 0x80087ECC,  22, 0x1997C1DB, sbc1_length_2d_,   "sbc1_length_2d",   OUT_V0, 49 },
    { 0x800886BC,  92, 0x8EE0F712, sbc1_text_sprt_,      "sbc1_text_sprt",      OUT_V0, 363 },
    { 0x800888C0,  83, 0x1F6156F6, sbc1_print_,          "sbc1_print",          0,      462 },
    { 0x80083888, 125, 0xEE4EAF39, sbc1_draw_total_box_, "sbc1_draw_total_box", OUT_V0, 713 },
    { 0x800815EC,  91, 0x85894B4F, sbc1_opp_spacing_,    "sbc1_opp_spacing",    0,      407 },
    { 0x80088C3C,  92, 0x879581DD, sbc1_rotate_vector_l_,  "sbc1_rotate_vector_l",  0,      324 },
    { 0x80081294, 116, 0x20BF694E, sbc1_draw_big_number_,   "sbc1_draw_big_number",   OUT_V0, 824 },
    { 0x80080FF4, 168, 0xC0C39855, sbc1_draw_points_value_, "sbc1_draw_points_value", OUT_V0, 704 },
    { 0x80080DB8, 143, 0xEAFD004D, sbc1_draw_points_row_,   "sbc1_draw_points_row",   OUT_V0, 4955 },
    { 0x80080C80,  78, 0xE1E8F884, sbc1_draw_points_panel_, "sbc1_draw_points_panel", OUT_V0, 1318 },
    { 0x8008A5D8, 275, 0x04B51DA7, sbc1_anim_command_undo_, "sbc1_anim_command_undo", OUT_V0, 309 },
    { 0x80074280, 370, 0xB66D66AD, sbc1_menu_,              "sbc1_menu",              OUT_V0, 1590 },
    { 0x800873CC, 646, 0xFB518535, sbc1_sort_ft3_,          "sbc1_sort_ft3",          OUT_V0, 2015 },
    { 0 } };
