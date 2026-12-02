/* Bibliothèque 3D de haut niveau de Sony (libgs) et quelques fonctions du GTE (libgte), telles que liées dans l'exe
 * de Cool Boarders 2 (SCES_009.92) : écrans, lumières, matrice de vue, coordonnées hiérarchiques (GsCOORDINATE2).
 * Les noms viennent du SDK quand le rôle est sûr (chaîne de débogage, suite d'appels typique de la libgs).
 *
 * Structures du SDK utilisées ici :
 *   MATRIX (32 octets) : s16 m[3][3] (+0..+17), s32 t[3] (+20, +24, +28).
 *   GsCOORDINATE2 : +0 u32 flg (vaut GS_STAMP quand workm est à jour), +4 MATRIX coord (locale), +36 MATRIX workm
 *     (vers le monde), +68 param, +72 super (parent), +76 sub.
 *   GsOT : +0 longueur (log2), +4 org (table), +8 offset, +12 point, +16 tag (première entrée à dessiner).
 *   GsRVIEW2 : +0 vpx, vpy, vpz (point de vue), +12 vrx, vry, vrz (point visé), +24 rz (roulis), +28 super.
 *   GsF_LIGHT : +0 vx, vy, vz (direction), +12 u8 r, g, b. */
#include "../game.h"

/* variables de la libgs (exe) */
#define GS_DISP_X        0x80058370u   /* s16[2] : x des deux tampons d'affichage (GsDefDispBuff) */
#define GS_DISP_Y        0x80058374u   /* s16[2] : y des deux tampons */
#define GS_DRAW_OFS_X    0x8005839Cu   /* s16[2] : décalage x du dessin de chaque tampon (0 en entrelacé) */
#define GS_DRAW_OFS_Y    0x800583A0u   /* s16[2] : décalage y */
#define GS_CENTER_X      0x80058E08u   /* s16 : centre de l'écran (largeur / 2) */
#define GS_CENTER_Y      0x80058E0Au   /* s16 : centre de l'écran (hauteur / 2) */
#define GS_WORK_BASE     0x80058E0Cu   /* u32 : zone de travail des paquets (GsSetWorkBase) */
#define GS_WSMATRIX_ORG  0x80058E20u   /* MATRIX : matrice monde -> écran posée par GsSetRefView2 */
#define GS_LIGHT_WS      0x80058E70u   /* MATRIX : directions des 3 lumières (une par ligne) */
#define GS_LIGHT_COLOR   0x80058F60u   /* MATRIX : couleurs des 3 lumières (une par colonne) */
#define GS_GEOM_OFS_X    0x80058F58u   /* s16 : décalage de la géométrie (remis à 0 par GsInit3D, 0x8002F7D4) */
#define GS_GEOM_OFS_Y    0x80058F5Au
#define GS_DISP_W        0x80059150u   /* s32 : largeur de l'écran */
#define GS_DISP_H        0x80059158u   /* s32 : hauteur de l'écran */
#define GS_IDMATRIX      0x80059160u   /* MATRIX : matrice unité */
#define GS_WSMATRIX      0x80059220u   /* MATRIX : matrice monde -> écran courante (GsWSMATRIX) */
#define GS_SCALE_LIMIT   0x80059284u   /* s32 : posé à 0x3FFF par gs_init_screen */
#define GS_VIEW_BASE     0x80059288u   /* MATRIX : matrice de départ de GsSetRefView2 (unité) */
#define GS_COORD_STACK   0x8005ADD8u   /* u32[100] : chaîne des GsCOORDINATE2 parcourue par GsGetLw */
#define GS_LIGHT_MODE    0x8005AE58u   /* s32 : mode d'éclairage (0 à 3) */
#define GS_NEAR_CLIP     0x8005AE64u   /* s32 : posé à 10 par gs_init_screen */
#define GS_STAMP         0x8005AE78u   /* u32 : numéro d'image courant (flg des coordonnées à jour) */
#define GS_DISP_BUF      0x8005AE7Cu   /* s16 : tampon d'affichage courant (0 ou 1) */
#define GS_INTERLACE     0x8005AE84u   /* s16 : écran entrelacé */

/* fonctions appelées */
#define PRINTF               0x80044D50u
#define DRAW_OTAG            0x80029EB8u   /* DrawOTag */
#define CLEAR_OTAG_R         0x80029DC0u   /* ClearOTagR */
#define RSIN                 0x8001F6ACu   /* rsin (angle sur 4096) */
#define RCOS                 0x8001F778u   /* rcos */
#define SQUARE_ROOT0         0x8001F97Cu   /* SquareRoot0 */
#define APPLY_MATRIX_LV      0x8001FD4Cu   /* ApplyMatrixLV(m, VECTOR *v, VECTOR *out) */
#define SCALE_MATRIX         0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define GS_SET_DRAW_OFS      0x8002E238u   /* GsSetDrawBuffOffset */
#define GS_SET_DRAW_CLIP     0x8002E36Cu   /* GsSetDrawBuffClip */
#define GS_MUL_COORD2        0x8002E864u   /* m1 = m0 * m1, translation comprise */
#define GS_MUL_COORD0        0x8002E8E8u   /* m0 = m0 * m1, translation comprise */
#define MUL_MATRIX           0x8002EB20u   /* MulMatrix : m0 = m0 * m1 (rotation seule) */
#define SET_GEOM_SCREEN      0x8002EF30u
#define GS_SET_COLOR_MATRIX  0x8002F41Cu
#define GS_GET_COLOR_MATRIX  0x8002F484u
#define SET_COLOR_MATRIX     0x8002F4D4u
#define SET_BACK_COLOR       0x8002F738u
#define GS_VIEW_FIT          0x8002FC04u
#define GS_MAX_ABS6          0x8002FCF4u
#define BIT_LENGTH           0x8002FDBCu
#define TRANSPOSE_MATRIX     0x8002FDD8u
#define GS_ROT_Z             0x8002FE28u
#define ROT_MATRIX_AXIS      0x8002FEE0u
#define GS_GET_LW            0x8002FFA4u
#define LZC                  0x80031374u   /* Lzc */
#define SQUARE_ROOT12        0x800310E4u   /* SquareRoot12 (racine en 20.12) */
/* chaînes */
#define S_BAD_LIGHT_MODE     0x80011778u   /* "not supported light mode %d" */

static void copy_matrix(u32 dst, u32 src) { for (int i = 0; i < 32; i += 4) wr32(dst + i, rd32(src + i)); }

/* ---------------------------------------------------------------- GTE (libgte) */

/* 0x8002ED40 : matrice des directions de lumière (registres de contrôle 8 à 12) */
static void SetLightMatrix(u32 m) { for (int i = 0; i < 5; i++) gte_write_ctrl(8 + i, rd32(m + 4 * i)); }

/* 0x8002F4D4 : matrice des couleurs de lumière (registres 16 à 20) */
static void SetColorMatrix(u32 m) { for (int i = 0; i < 5; i++) gte_write_ctrl(16 + i, rd32(m + 4 * i)); }

/* 0x8002EF30 : distance de l'écran (H) */
static void SetGeomScreen(u32 h) { gte_write_ctrl(26, h); }

/* 0x8002F6F0 : couleur du lointain (brouillard) ; jamais appelée par le code d'origine sur les parcours de test,
   donc pas dans la table : vérifiée à travers GsInit3D */
static void SetFarColor(u32 r, u32 g, u32 b) { gte_write_ctrl(21, r << 4); gte_write_ctrl(22, g << 4); gte_write_ctrl(23, b << 4); }

/* 0x8002F738 : couleur ambiante */
static void SetBackColor(u32 r, u32 g, u32 b) { gte_write_ctrl(13, r << 4); gte_write_ctrl(14, g << 4); gte_write_ctrl(15, b << 4); }

/* 0x8002FDD8 : out = transposée de m (rotation seule) ; renvoie out */
static u32 TransposeMatrix(u32 m, u32 out) {
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) wr16(out + 6 * i + 2 * j, rd16(m + 6 * j + 2 * i));
    return out;
}

/* ---------------------------------------------------------------- écran, lumières (libgs) */

/* 0x8002ED80 : position des deux tampons d'affichage en mémoire vidéo */
static void GsDefDispBuff(u32 x0, u32 y0, u32 x1, u32 y1) {
    wr16(GS_DISP_X, x0); wr16(GS_DISP_X + 2, x1);
    wr16(GS_DISP_Y, y0); wr16(GS_DISP_Y + 2, y1);
    if (rds16(GS_INTERLACE)) {                    /* entrelacé : un seul tampon, pas de décalage */
        wr16(GS_DRAW_OFS_X, 0); wr16(GS_DRAW_OFS_X + 2, 0);
        wr16(GS_DRAW_OFS_Y, 0); wr16(GS_DRAW_OFS_Y + 2, 0);
    } else {
        wr16(GS_DRAW_OFS_X, x0); wr16(GS_DRAW_OFS_X + 2, x1);
        wr16(GS_DRAW_OFS_Y, y0); wr16(GS_DRAW_OFS_Y + 2, y1);
    }
    CALL0(GS_SET_DRAW_CLIP);
    CALL0(GS_SET_DRAW_OFS);
}

/* 0x8002EE20 : fin de l'initialisation de l'écran : centre, décalage du dessin, réglages par défaut */
static void gs_init_screen(void) {
    wr16(GS_CENTER_X, (u16)(rds32(GS_DISP_W) / 2));
    wr16(GS_CENTER_Y, (u16)(rds32(GS_DISP_H) / 2));
    CALL0(GS_SET_DRAW_OFS);
    wr32(GS_NEAR_CLIP, 10);
    wr32(GS_LIGHT_MODE, 0);
    wr32(GS_SCALE_LIMIT, 0x3FFF);
    P->cpu.r[1] = 0x80060000u;                    /* at : le code d'origine le laisse ainsi (lui at, 0x8006) */
}

/* 0x8002EE98 : rend un modèle TMD utilisable sur place : ses pointeurs (relatifs) deviennent des adresses.
 * p pointe sur le mot des drapeaux du TMD (bit 0 : déjà fait), suivi du nombre d'objets et de la table des objets
 * (28 octets chacun : sommets, normales, primitives) */
static void GsMapModelingData(u32 p) {
    u32 flags = rd32(p);
    if (flags & 1) return;
    wr32(p, flags | 1);
    s32 nobj = rds32(p + 4);
    u32 top = p + 8;
    for (s32 i = 0; i < nobj; i++) {
        u32 obj = top + 28 * (u32)i;
        wr32(obj + 0, rd32(obj + 0) + top);       /* sommets */
        wr32(obj + 16, rd32(obj + 16) + top);     /* primitives */
        wr32(obj + 8, rd32(obj + 8) + top);       /* normales */
    }
}

/* 0x8002EF10 : distance de projection */
static void GsSetProjection(u32 h) { CALL1(SET_GEOM_SCREEN, h); }

/* 0x8002EF40 : règle la lumière n° id (0 à 2) : direction normalisée et couleur ; renvoie -1 si la direction
 * est nulle */
static u32 GsSetFlatLight(s32 id, u32 lt) {
    u32 r = rd8(lt + 12), g = rd8(lt + 13), b = rd8(lt + 14);
    s32 x = rds32(lt), y = rds32(lt + 4), z = rds32(lt + 8);
    SP -= 176;
    u32 dirs = SP + 16, colors = SP + 48;          /* copies locales des deux matrices */
    copy_matrix(dirs, GS_LIGHT_WS);
    CALL1(GS_GET_COLOR_MATRIX, colors);
    s32 len = (s32)CALL1(SQUARE_ROOT0, (u32)x * (u32)x + (u32)y * (u32)y + (u32)z * (u32)z);
    if (len == 0) { SP += 176; return (u32)-1; }
    if (id >= 0 && id <= 2) {
        /* ligne id : direction de la lumière (vers la source), sur 4096 */
        wr16(dirs + 6 * id + 0, (u16)((s32)((0u - (u32)x) << 12) / len));
        wr16(dirs + 6 * id + 2, (u16)((s32)((0u - (u32)y) << 12) / len));
        wr16(dirs + 6 * id + 4, (u16)((s32)((0u - (u32)z) << 12) / len));
        /* colonne id : couleur (0..255 -> 0..4096) */
        wr16(colors + 2 * id + 0, (u16)((r << 12) / 255));
        wr16(colors + 2 * id + 6, (u16)((g << 12) / 255));
        wr16(colors + 2 * id + 12, (u16)((b << 12) / 255));
    }
    copy_matrix(GS_LIGHT_WS, dirs);
    CALL1(GS_SET_COLOR_MATRIX, colors);
    SP += 176;
    return 0;
}

/* 0x8002F41C : garde la matrice des couleurs de lumière et la donne au GTE */
static void gs_set_color_matrix(u32 m) {
    copy_matrix(GS_LIGHT_COLOR, m);
    CALL1(SET_COLOR_MATRIX, m);
}

/* 0x8002F484 : relit la matrice des couleurs de lumière gardée */
static void gs_get_color_matrix(u32 m) { copy_matrix(m, GS_LIGHT_COLOR); }

/* 0x8002F504 : mode d'éclairage (0 : normal, 1 à 3 : avec brouillard…) */
static void GsSetLightMode(s32 mode) {
    if (mode >= 0 && mode <= 3) wr32(GS_LIGHT_MODE, (u32)mode);
    else CALL2(PRINTF, S_BAD_LIGHT_MODE, (u32)mode);
}

/* 0x8002F710 : lumière ambiante (r, g, b sur 4096) */
static void GsSetAmbient(s32 r, s32 g, s32 b) { CALL3(SET_BACK_COLOR, (u32)(r >> 4), (u32)(g >> 4), (u32)(b >> 4)); }

/* 0x8002F758 : fait dessiner une table d'ordre GsOT */
static u32 GsDrawOt(u32 ot) { return CALL1(DRAW_OTAG, rd32(ot + 16)); }

/* 0x8002F77C : vide une table d'ordre GsOT (chaînée à l'envers, du fond vers le devant) */
static u32 GsClearOt(u32 offset, u32 point, u32 ot) {
    wr32(ot + 8, offset & 0xffff);
    wr32(ot + 12, point & 0xffff);
    u32 len = rd32(ot) & 31, org = rd32(ot + 4);
    wr32(ot + 16, org + (4u << len) - 4);         /* dernière entrée : la plus lointaine, dessinée en premier */
    return CALL2(CLEAR_OTAG_R, org, 1u << (rd32(ot) & 31));
}

/* 0x8002F820 : zone de travail des paquets graphiques */
static void GsSetWorkBase(u32 base) { wr32(GS_WORK_BASE, base); }

/* ---------------------------------------------------------------- matrice de vue */

/* 0x8002FCF4 : plus grande valeur absolue de 6 entiers */
static s32 gs_max_abs6(u32 v) {
    s32 m = 0;
    for (int i = 0; i < 6; i++) {
        s32 x = rds32(v + 4 * i);
        if (x < 0) x = (s32)(0u - (u32)x);
        if (i == 0 || m < x) m = x;
    }
    return m;
}

/* 0x8002FDBC : nombre de bits significatifs d'un entier positif (0 si n <= 0) */
static u32 bit_length(s32 n) {
    u32 k = 0;
    while (n > 0) { n >>= 1; k++; }
    return k;
}

/* 0x8002FC04 : copie le point de vue et le point visé (6 entiers) en les réduisant ensemble pour qu'ils tiennent
 * sur 15 bits ; renvoie la dernière valeur copiée */
static u32 gs_view_fit(u32 src, u32 dst) {
    s32 bits = (s32)CALL1(BIT_LENGTH, CALL1(GS_MAX_ABS6, src));
    u32 x = 0;
    for (int i = 0; i < 6; i++) {
        x = rd32(src + 4 * i);
        if (bits >= 16) x = (u32)((s32)x >> ((bits - 15) & 31));
        wr32(dst + 4 * i, x);
    }
    return x;
}

/* 0x8002FE28 : tourne m autour de l'axe Z (angle en 1/360 de degré sur 4096 : divisé par 360) */
static void gs_rot_z(u32 m, s32 angle) {
    s32 a = angle / 360;
    s32 c = (s32)CALL1(RCOS, (u32)a);
    s32 s = (s32)CALL1(RSIN, (u32)a);
    if (angle == 0) return;
    SP -= 64;
    u32 rz = SP + 16;
    wr16(rz + 0, (u16)c);  wr16(rz + 2, (u16)-s); wr16(rz + 4, 0);
    wr16(rz + 6, (u16)s);  wr16(rz + 8, (u16)c);  wr16(rz + 10, 0);
    wr16(rz + 12, 0);      wr16(rz + 14, 0);      wr16(rz + 16, 4096);
    wr32(rz + 20, 0); wr32(rz + 24, 0); wr32(rz + 28, 0);
    CALL2(MUL_MATRIX, m, rz);
    SP += 64;
}

/* 0x8002FEE0 : matrice de rotation autour d'un axe ('x', 'y' ou 'z', majuscule ou non) donnée par son sinus et
 * son cosinus (sur 4096) ; autre axe : matrice unité */
static void rot_matrix_axis(u32 m, s32 s, s32 c, u32 axis) {
    copy_matrix(m, GS_IDMATRIX);
    switch (axis & 0xff) {
    case 'x': case 'X':
        wr16(m + 8, (u16)c); wr16(m + 16, (u16)c); wr16(m + 10, (u16)-s); wr16(m + 14, (u16)s); break;
    case 'y': case 'Y':
        wr16(m + 0, (u16)c); wr16(m + 16, (u16)c); wr16(m + 4, (u16)s); wr16(m + 12, (u16)-s); break;
    case 'z': case 'Z':
        wr16(m + 0, (u16)c); wr16(m + 8, (u16)c); wr16(m + 2, (u16)-s); wr16(m + 6, (u16)s); break;
    }
}

/* fin commune de GsSetRefView2 et GsSetRefView2L (cadre de pile fr : rotation en fr+48, matrice en fr+80,
 * vecteur en fr+144) : translation de la vue, repère parent éventuel, copie dans GS_WSMATRIX_ORG */
static void gs_view_finish(u32 pv, u32 fr) {
    u32 rot = fr + 48, m2 = fr + 80, tv = fr + 144;
    /* translation : -point de vue */
    wr32(tv + 0, 0u - rd32(pv + 0));
    wr32(tv + 4, 0u - rd32(pv + 4));
    wr32(tv + 8, 0u - rd32(pv + 8));
    CALL3(APPLY_MATRIX_LV, GS_WSMATRIX, tv, GS_WSMATRIX + 20);
    /* vue attachée à un repère : on compose avec l'inverse de sa matrice vers le monde */
    u32 super = rd32(pv + 28);
    if (super) {
        CALL2(GS_GET_LW, super, rot);
        CALL2(TRANSPOSE_MATRIX, rot, m2);
        CALL3(APPLY_MATRIX_LV, m2, rot + 20, tv);
        wr32(m2 + 20, 0u - rd32(tv + 0));
        wr32(m2 + 24, 0u - rd32(tv + 4));
        wr32(m2 + 28, 0u - rd32(tv + 8));
        CALL2(GS_MUL_COORD2, GS_WSMATRIX, m2);
        copy_matrix(GS_WSMATRIX, m2);
    }
    copy_matrix(GS_WSMATRIX_ORG, GS_WSMATRIX);
}

/* 0x8002F830 : matrice de vue (GsWSMATRIX) à partir d'un GsRVIEW2 ; renvoie 1 si le point visé est le point de vue */
static u32 GsSetRefView2(u32 pv) {
    SP -= 192;
    u32 v = SP + 16, rot = SP + 48;
    copy_matrix(GS_WSMATRIX, GS_VIEW_BASE);
    CALL2(GS_ROT_Z, GS_WSMATRIX, 0u - rd32(pv + 24));
    CALL2(GS_VIEW_FIT, pv, v);
    s32 dx = (s32)(rd32(v + 12) - rd32(v + 0));
    s32 dy = (s32)(rd32(v + 16) - rd32(v + 4));
    s32 dz = (s32)(rd32(v + 20) - rd32(v + 8));
    s32 len = (s32)CALL1(SQUARE_ROOT0, (u32)dx * (u32)dx + (u32)dy * (u32)dy + (u32)dz * (u32)dz);
    if (len == 0) { SP += 192; return 1; }
    /* inclinaison (autour de X) */
    s32 sx = -((s32)((u32)(0 - dy) << 12) / len);
    s32 flat = (s32)CALL1(SQUARE_ROOT0, (u32)dx * (u32)dx + (u32)dz * (u32)dz);
    s32 cx = (s32)((u32)flat << 12) / len;
    CALL4(ROT_MATRIX_AXIS, rot, (u32)(s32)(s16)sx, (u32)(s32)(s16)cx, 'x');
    CALL2(MUL_MATRIX, GS_WSMATRIX, rot);
    /* cap (autour de Y) */
    if (flat != 0) {
        s32 sy = (s32)((u32)dx << 12) / flat;
        s32 cy = (s32)((u32)dz << 12) / flat;
        CALL4(ROT_MATRIX_AXIS, rot, (u32)(s32)(s16)(0 - (u32)sy), (u32)(s32)(s16)cy, 'y');
        CALL2(MUL_MATRIX, GS_WSMATRIX, rot);
    }
    gs_view_finish(pv, SP);
    SP += 192;
    return 0;
}

/* sinus ou cosinus d'un angle de vue, sur 4096 : e / sqrt(total) ; calcul direct si e est petit, sinon par la
 * racine du rapport e^2 / total (SquareRoot12), plus précise pour les grandes distances */
static s32 view_ratio(u32 total, s32 e) {
    u32 sq = (u32)e * (u32)e;
    s32 k = 12 - (s32)CALL1(LZC, sq);
    if (k < 0) return (s32)((u32)e << 12) / (s32)CALL1(SQUARE_ROOT0, total);
    s32 q = (s32)CALL1(SQUARE_ROOT12, (sq << ((12 - k) & 31)) / (total >> k));
    return e < 0 ? -q : q;
}

/* 0x80030984 : GsSetRefView2 en précision étendue (point de vue et point visé sans réduction à 15 bits) ;
 * absente du disque du Remix (retouchée) */
static u32 GsSetRefView2L(u32 pv) {
    SP -= 184;
    u32 rot = SP + 48;
    copy_matrix(GS_WSMATRIX, GS_VIEW_BASE);
    CALL2(GS_ROT_Z, GS_WSMATRIX, 0u - rd32(pv + 24));
    u32 dx = rd32(pv + 12) - rd32(pv + 0), dy = rd32(pv + 16) - rd32(pv + 4), dz = rd32(pv + 20) - rd32(pv + 8);
    u32 total = dx * dx + dy * dy + dz * dz;
    if (total == 0) { SP += 184; return 1; }
    /* inclinaison (autour de X) */
    s32 sx = view_ratio(total, (s32)dy);
    u32 flat = dx * dx + dz * dz;
    s32 k = 12 - (s32)CALL1(LZC, flat), cx;
    if (k < 0) {
        s32 a = (s32)CALL1(SQUARE_ROOT0, flat);
        cx = (s32)((u32)a << 12) / (s32)CALL1(SQUARE_ROOT0, total);
    } else cx = (s32)CALL1(SQUARE_ROOT12, (flat << ((12 - k) & 31)) / (total >> k));
    CALL4(ROT_MATRIX_AXIS, rot, (u32)(s32)(s16)sx, (u32)(s32)(s16)cx, 'x');
    CALL2(MUL_MATRIX, GS_WSMATRIX, rot);
    /* cap (autour de Y) */
    if (flat != 0) {
        s32 sy = view_ratio(flat, (s32)(0u - dx));
        s32 cy = view_ratio(flat, (s32)dz);
        CALL4(ROT_MATRIX_AXIS, rot, (u32)(s32)(s16)sy, (u32)(s32)(s16)cy, 'y');
        CALL2(MUL_MATRIX, GS_WSMATRIX, rot);
    }
    gs_view_finish(pv, SP);
    SP += 184;
    return 0;
}

/* 0x8003085C : agrandit l'écran : GsWSMATRIX = GS_WSMATRIX_ORG mis à l'échelle (SVECTOR, sur 4096) */
static void GsScaleScreen(u32 scale) {
    s32 sx = rds16(scale), sy = rds16(scale + 2), sz = rds16(scale + 4);
    SP -= 40;
    u32 v = SP + 16;
    wr32(v, (u32)sx); wr32(v + 4, (u32)sy); wr32(v + 8, (u32)sz);
    copy_matrix(GS_WSMATRIX, GS_WSMATRIX_ORG);
    CALL2(SCALE_MATRIX, GS_WSMATRIX, v);
    wr32(GS_WSMATRIX + 20, (u32)((s32)(rd32(GS_WSMATRIX + 20) * (u32)(s32)rds16(scale)) / 4096));
    wr32(GS_WSMATRIX + 24, (u32)((s32)(rd32(GS_WSMATRIX + 24) * (u32)(s32)rds16(scale + 2)) / 4096));
    wr32(GS_WSMATRIX + 28, (u32)((s32)(rd32(GS_WSMATRIX + 28) * (u32)(s32)rds16(scale + 4)) / 4096));
    SP += 40;
}

/* ---------------------------------------------------------------- coordonnées hiérarchiques */

/* matrice vers le monde de co dans m : remonte la chaîne des parents jusqu'à un repère à jour (ou la racine), puis
 * redescend en composant les matrices locales et en marquant chaque repère à jour (flg = GS_STAMP) */
static void gs_get_lw(u32 co, u32 m) {
    s32 n = 0, dirty = 100;
    u32 c = co;
    for (;;) {
        wr32(GS_COORD_STACK + 4 * (u32)n, c);
        u32 super = rd32(c + 72), flg = rd32(c);
        if (super == 0) {                         /* racine */
            if (flg == rd32(GS_STAMP) || flg == 0) {
                copy_matrix(c + 36, c + 4);
                copy_matrix(m, c + 36);
                wr32(c, rd32(GS_STAMP));
            } else if (dirty == 100) {            /* rien à refaire : workm de co est bonne */
                n = 0;
                copy_matrix(m, rd32(GS_COORD_STACK) + 36);
            } else {                              /* repartir du parent du plus haut repère modifié */
                n = dirty + 1;
                copy_matrix(m, rd32(GS_COORD_STACK + 4 * (u32)n) + 36);
            }
            break;
        }
        if (flg == rd32(GS_STAMP)) { copy_matrix(m, c + 36); break; }
        if (flg == 0) dirty = n;
        c = super;
        n++;
    }
    for (; n > 0; n--) {
        u32 e = rd32(GS_COORD_STACK + 4 * (u32)(n - 1));
        CALL2(GS_MUL_COORD0, m, e + 4);
        copy_matrix(e + 36, m);
        wr32(e, rd32(GS_STAMP));
    }
}

/* 0x8002FFA4 : matrice locale -> monde */
static void GsGetLw(u32 co, u32 m) { gs_get_lw(co, m); }

/* 0x80030268 : matrice locale -> écran */
static void GsGetLs(u32 co, u32 m) {
    gs_get_lw(co, m);
    CALL2(GS_MUL_COORD2, GS_WSMATRIX, m);
}

/* 0x8003053C : les deux à la fois */
static void GsGetLws(u32 co, u32 lw, u32 ls) {
    gs_get_lw(co, lw);
    copy_matrix(ls, lw);
    CALL2(GS_MUL_COORD2, GS_WSMATRIX, ls);
}

/* ---------------------------------------------------------------- modèles PMD (paquets déjà prêts) */

/* 0x80031374 : nombre de zéros (ou de uns) en tête d'un entier, calculé par le GTE (LZCS -> LZCR) */
static u32 Lzc(u32 x) { gte_write_data(30, x); return gte_read_data(31); }

/* 0x80035654 : lit la file des profondeurs du GTE (SZ0..SZ3) */
static void ReadSZfifo4(u32 sz0, u32 sz1, u32 sz2, u32 sz3) {
    wr32(sz0, gte_read_data(16)); wr32(sz1, gte_read_data(17)); wr32(sz2, gte_read_data(18)); wr32(sz3, gte_read_data(19));
}

/* 0x80031390 : relie un modèle PMD à ses objets (GsDOBJ3, 24 octets ici) : +8 le PMD, +12 la liste de ses
 * primitives (nombre puis adresses), +16 les sommets partagés ; renvoie le nombre d'objets */
static u32 GsLinkObject3(u32 pmd, u32 objs) {
    u32 sv = pmd + (rd32(pmd + 8) & ~3u);
    s32 n = rds32(pmd + 12);
    u32 p = pmd + 16;
    for (s32 i = 0; i < n; i++) {
        u32 o = objs + 24 * (u32)i;
        wr32(o + 8, pmd);
        wr32(o + 16, sv);
        wr32(o + 12, p);
        s32 k = rds32(p);
        p += 4;
        if (k > 0) p += 4 * (u32)k;
    }
    return (u32)n;
}

/* chaîne le paquet pkt (len mots) dans la table d'ordre ot, à la profondeur OTZ du GTE réduite de shift bits */
static void pmd_link(u32 ot, u32 shift, u32 pkt, u32 len) {
    u32 e = ot + 4 * (u32)((s32)gte_read_data(7) >> (shift & 31));
    wr32(pkt, rd32(e) | len << 24);
    wr32(e, pkt & 0x00ffffff);
}
/* face visible ? (NCLIP) : avec both, seules les faces vues par la tranche sont écartées */
static int pmd_visible(u32 both) {
    gte_command(0x4B400006);                      /* NCLIP */
    s32 area = (s32)gte_read_data(24);
    return both ? area != 0 : area > 0;
}

/* 0x80031A34 : PMD, triangles texturés ombrés (POLY_GT3 doublés pour les deux tampons + 3 sommets : 104 octets
 * par face) ; zshift = 14 - décalage de la profondeur ; buf : tampon courant ; both : faces dessinées des deux côtés */
static void pmd_sort_gt3(u32 rec, u32 ot, u32 zshift, u32 buf, u32 both) {
    s32 n = rd16(rec);
    u32 shift = 14 - zshift;
    rec += 4;
    u32 pkt = rec + (buf ? 40 : 0);
    for (int r = 0; r < 6; r++) gte_load(r, rec + 80 + 4 * r);
    for (;;) {
        gte_command(0x4A280030);                  /* RTPT */
        for (int r = 0; r < 6; r++) gte_load(r, rec + 104 + 80 + 4 * r);   /* sommets de la face suivante */
        if (!(gte_read_ctrl(31) & 0x60000) && pmd_visible(both)) {
            wr32(pkt + 8, gte_read_data(12)); wr32(pkt + 20, gte_read_data(13)); wr32(pkt + 32, gte_read_data(14));
            gte_command(0x4B58002D);              /* AVSZ3 */
            pmd_link(ot, shift, pkt, 9);
        }
        rec += 104; pkt += 104;
        if (n < 2) break;
        n--;
    }
}

/* 0x80031E18 : PMD, quadrilatères texturés ombrés (POLY_GT4 doublés + 4 sommets : 136 octets par face) */
static void pmd_sort_gt4(u32 rec, u32 ot, u32 zshift, u32 buf, u32 both) {
    s32 n = rd16(rec);
    rec += 4;
    for (;;) {
        for (int r = 0; r < 6; r++) gte_load(r, rec + 104 + 4 * r);
        gte_command(0x4A280030);                  /* RTPT */
        u32 pkt = rec + (buf ? 52 : 0);
        if (!(gte_read_ctrl(31) & 0x60000) && pmd_visible(both)) {
            wr32(pkt + 8, gte_read_data(12)); wr32(pkt + 20, gte_read_data(13)); wr32(pkt + 32, gte_read_data(14));
            gte_load(0, rec + 128); gte_load(1, rec + 132);
            gte_command(0x4A180001);              /* RTPS : 4e sommet */
            wr32(pkt + 44, gte_read_data(14));
            gte_command(0x4B68002E);              /* AVSZ4 */
            pmd_link(ot, 14 - zshift, pkt, 12);
        }
        rec += 136;
        if (n < 2) break;
        n--;
    }
}

/* routines de tri des primitives PMD, par type (table du jeu à 0x80011824) : 0..7 sommets dans la primitive,
 * 8..15 sommets partagés (GsDOBJ3 +16) */
static const u32 pmd_sort_fn[16] = {
    0x8003192Cu, 0x80031D14u, 0x80031A34u, 0x80031E18u, 0x8003174Cu, 0x80031B3Cu, 0x8003183Cu, 0x80031C28u,
    0x80032134u, 0x800325D4u, 0x80032258u, 0x80032718u, 0x80031F1Cu, 0x8003237Cu, 0x80032028u, 0x800324A8u };

/* 0x80031414 : met les primitives d'un objet PMD dans la table d'ordre (shift : décalage de la profondeur) */
static void GsSortObject3(u32 obj, u32 ot, u32 shift) {
    if (rds32(obj) < 0) return;                   /* objet caché */
    u32 list = rd32(obj + 12);
    u32 n = rd32(list);
    if (n == 0) return;
    list += 4;
    SP -= 64;
    for (u32 i = 0; i < n; i++, list += 4) {
        u32 prim = rd32(obj + 8) + (rd32(list) & ~3u);
        u32 kind = rd16(prim + 2), type = kind & 15;
        u32 both = (kind & 0x20) || ((rd32(obj) >> 8) & 1);
        u32 buf = (u32)(s32)rds16(GS_DISP_BUF);
        if (type < 8) {
            wr32(SP + 16, both);
            CALL4(pmd_sort_fn[type], prim, rd32(ot + 4), 14 - shift, buf);
        } else {
            wr32(SP + 16, buf);
            wr32(SP + 20, both);
            CALL4(pmd_sort_fn[type], prim, rd32(obj + 16), rd32(ot + 4), 14 - shift);
        }
    }
    SP += 64;
}

/* ---------------------------------------------------------------- modèles TMD découpés (GsDOBJ2 + division) */

#define S_GPU_CODE           0x80011864u   /* "GPU CODE %02xH not assigned." */
#define GS_SEMITRANS         0x8005AAE8u   /* u32 : 1 = primitives semi-transparentes (bit 1 du code GPU) */
#define ROT_AVERAGE_NCLIP3   0x8002063Cu   /* RotAverageNclip3(v0, v1, v2, sxy0, sxy1, sxy2, p, otz, flag) */
#define READ_SZ_FIFO3        0x800249C8u   /* ReadSZfifo3 */
#define ROT_AVERAGE3         0x800249E8u   /* RotAverage3(v0, v1, v2, sxy0, sxy1, sxy2, p, flag) */
#define ROT_AVG_NCLIP_CC3    0x80024A48u   /* RotAverageNclipColorCol3(v0..2, n0..2, in, sxy0..2, c0..2, otz, flag) */
#define DIV_EMIT_FT3         0x80024D98u   /* découpe et émet un triangle texturé plat */
#define DIV_EMIT_F3          0x80037CD0u   /* découpe et émet un triangle plat */
#define DIV_EMIT_G3          0x80038040u   /* découpe et émet un triangle ombré */

/* 0x8003285C : relie l'objet n° n d'un TMD à un GsDOBJ2 (+8 : l'objet du TMD) et prépare ses primitives : les
 * primitives successives de même code et mêmes drapeaux forment un groupe, dont la taille est écrite dans le
 * premier demi-mot de sa première primitive */
static void GsLinkObject4(u32 tmd, u32 dobj, u32 n) {
    u32 obj = tmd + 28 * n;
    wr32(dobj + 8, obj);
    u32 p = rd32(obj + 16), count = rd32(obj + 20);
    u32 group = p, len = 0, prev = 0;            /* prev : code (<< 8) et drapeaux de la primitive précédente */
    for (u32 i = 0; i < count; i++, len++) {
        u32 w = rd32(p), mode = w >> 24, flags = w >> 16;
        u32 prev_mode = prev >> 8 & 0xff;
        if (prev_mode != 0 && (prev_mode != mode || (prev & 0xff) != (flags & 0xff))) {
            wr16(group, (u16)len);
            len = 0;
            group = p;
        }
        prev = flags;
        int grd = (flags & 4) != 0;               /* couleur par sommet */
        switch (mode & 0xFD) {                    /* taille de la primitive (le bit 1, semi-transparence, ne compte pas) */
        case 0x20: p += grd ? 24 : 16; break;
        case 0x21: case 0x29: p += 16; break;
        case 0x24: case 0x31: p += 24; break;
        case 0x25: case 0x34: case 0x39: p += 28; break;
        case 0x28: p += grd ? 32 : 20; break;
        case 0x2C: case 0x2D: p += 32; break;
        case 0x30: p += grd ? 28 : 20; break;
        case 0x35: case 0x3C: p += 36; break;
        case 0x38: p += grd ? 36 : 24; break;
        case 0x3D: p += 44; break;
        default: CALL2(PRINTF, S_GPU_CODE, mode); break;
        }
    }
    wr16(group, (u16)len);
}

/* copie d'un SVECTOR (8 octets, lu octet par octet comme lwl/lwr) */
static void copy_svector(u32 dst, u32 src) { for (int i = 0; i < 8; i++) wr8(dst + i, rd8(src + i)); }

/* zone de travail de la division (w) : +16 couleur et code, +20 entrée de la table d'ordre, +24/+48/+72 les trois
 * sommets (SVECTOR, +8 UV, +12 couleur, +16 XY, +20 Z), +96 paramètres, +168..+176 adresses des trois sommets */
static void div_work_init(u32 w) {
    wr32(w + 168, w + 24); wr32(w + 172, w + 48); wr32(w + 176, w + 72);
}
/* entrée de la table d'ordre (GsOT) pour la profondeur otz */
static u32 div_ot_entry(u32 ot, u32 otz, u32 shift) {
    return rd32(ot + 4) + 4 * ((otz - rd32(ot + 8)) >> (shift & 31));
}

/* 0x80033994 : triangles plats sans éclairage (TMD, 16 octets par primitive), découpés ; renvoie le paquet suivant */
static u32 gs_div_nf3(u32 prim, u32 verts, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    u32 v0 = w + 24, v1 = w + 48, v2 = w + 72;
    div_work_init(w);
    SP -= 112;
    for (u32 i = 0; i < n; i++, prim += 16) {
        copy_svector(v0, verts + 8 * rd16(prim + 8));
        copy_svector(v1, verts + 8 * rd16(prim + 10));
        copy_svector(v2, verts + 8 * rd16(prim + 12));
        wr32(SP + 16, v1 + 16); wr32(SP + 20, v2 + 16);
        wr32(SP + 24, SP + 40); wr32(SP + 28, SP + 44); wr32(SP + 32, SP + 48);
        if ((s32)CALL4(ROT_AVERAGE_NCLIP3, v0, v1, v2, v0 + 16) <= 0) continue;
        CALL3(READ_SZ_FIFO3, v0 + 20, v1 + 20, v2 + 20);
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 44), shift));
        wr32(w + 16, rd32(prim + 4));
        wr8(w + 19, (u8)(rd8(prim + 3) | rd32(GS_SEMITRANS) << 1));
        pkt = CALL4(DIV_EMIT_F3, pkt, w, 0, w + 96);
    }
    SP += 112;
    return pkt;
}

/* 0x80034104 : triangles texturés plats sans éclairage (TMD, 28 octets), découpés ; les faces à deux côtés
 * (drapeau 2) ne sont pas écartées par NCLIP */
static u32 gs_div_nft3(u32 prim, u32 verts, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    u32 v0 = w + 24, v1 = w + 48, v2 = w + 72;
    div_work_init(w);
    SP -= 120;
    for (u32 i = 0; i < n; i++, prim += 28) {
        copy_svector(v0, verts + 8 * rd16(prim + 20));
        copy_svector(v1, verts + 8 * rd16(prim + 22));
        copy_svector(v2, verts + 8 * rd16(prim + 24));
        wr32(SP + 16, v1 + 16); wr32(SP + 20, v2 + 16); wr32(SP + 24, SP + 40);
        if (rd8(prim + 2) & 2) {                  /* deux côtés */
            wr32(SP + 28, SP + 48);
            wr16(SP + 44, (u16)CALL4(ROT_AVERAGE3, v0, v1, v2, v0 + 16));
        } else {
            wr32(SP + 28, SP + 44); wr32(SP + 32, SP + 48);
            if ((s32)CALL4(ROT_AVERAGE_NCLIP3, v0, v1, v2, v0 + 16) <= 0) continue;
        }
        CALL3(READ_SZ_FIFO3, v0 + 20, v1 + 20, v2 + 20);
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 44), shift));
        wr32(w + 16, rd32(prim + 16));
        wr8(w + 19, (u8)((rd8(prim + 3) & 0xfe) | rd32(GS_SEMITRANS) << 1));
        wr16(w + 12, rd16(prim + 6));             /* CLUT */
        wr16(w + 14, rd16(prim + 10));            /* page de texture */
        wr32(v0 + 8, rd32(prim + 4));             /* UV des sommets */
        wr32(v1 + 8, rd32(prim + 8));
        wr32(v2 + 8, rd32(prim + 12));
        pkt = CALL4(DIV_EMIT_FT3, pkt, w, 0, w + 96);
    }
    SP += 120;
    T0 = n;                                       /* le code d'origine finit avec n dans t0 (relu à chaque tour) */
    return pkt;
}

/* 0x8003438C : triangles ombrés éclairés (TMD, 20 octets : couleur, puis normale et sommet pour chacun des
 * trois coins), découpés */
static u32 gs_div_g3(u32 prim, u32 verts, u32 norms, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    u32 v0 = w + 24, v1 = w + 48, v2 = w + 72;
    div_work_init(w);
    SP -= 136;
    for (u32 i = 0; i < n; i++, prim += 20) {
        copy_svector(v0, verts + 8 * rd16(prim + 10));
        copy_svector(v1, verts + 8 * rd16(prim + 14));
        copy_svector(v2, verts + 8 * rd16(prim + 18));
        wr32(SP + 16, norms + 8 * rd16(prim + 12));
        wr32(SP + 20, norms + 8 * rd16(prim + 16));
        wr32(SP + 24, prim + 4);                  /* couleur de la face */
        wr32(SP + 28, v0 + 16); wr32(SP + 32, v1 + 16); wr32(SP + 36, v2 + 16);
        wr32(SP + 40, v0 + 12); wr32(SP + 44, v1 + 12); wr32(SP + 48, v2 + 12);
        wr32(SP + 52, SP + 64); wr32(SP + 56, SP + 68);
        if ((s32)CALL4(ROT_AVG_NCLIP_CC3, v0, v1, v2, norms + 8 * rd16(prim + 8)) <= 0) continue;
        CALL3(READ_SZ_FIFO3, v0 + 20, v1 + 20, v2 + 20);
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 64), shift));
        wr8(w + 19, (u8)(rd8(prim + 3) | rd32(GS_SEMITRANS) << 1));
        pkt = CALL4(DIV_EMIT_G3, pkt, w, 0, w + 96);
    }
    SP += 136;
    T0 = n;                                       /* le code d'origine finit avec n dans t0 (relu à chaque tour) */
    return pkt;
}

/* quadrilatères : zone de travail w avec 4 sommets (+24, +48, +72, +96), paramètres en +120, adresses des sommets
 * en +240..+252 */
#define ROT_AVERAGE_NCLIP4   0x800206CCu   /* RotAverageNclip4(v0..3, sxy0..3, p, otz, flag) */
#define NORMAL_COLOR_COL     0x80020330u   /* NormalColorCol(n, in, out) */
#define NORMAL_COLOR_COL3    0x80020350u   /* NormalColorCol3(n0, n1, n2, in, out0, out1, out2) */
#define DIV_EMIT_FT4         0x800388D0u   /* découpe et émet un quadrilatère texturé */
#define DIV_EMIT_G4          0x80038DF0u   /* découpe et émet un quadrilatère ombré */
#define DIV_EMIT_GT4         0x80039340u   /* découpe et émet un quadrilatère texturé ombré */
#define READ_SZ_FIFO4        0x80035654u

static void div_work_init4(u32 w) {
    wr32(w + 240, w + 24); wr32(w + 244, w + 48); wr32(w + 248, w + 72); wr32(w + 252, w + 96);
}
/* copie les 4 sommets (indices aux demi-mots idx, idx+d, idx+2d, idx+3d de la primitive), les projette
 * (RotAverageNclip4, profondeur en SP+52) et, si la face est vue de devant, lit leurs profondeurs ; le cadre de
 * pile de l'appelant doit être en place (arguments en SP+16..+40) */
static int div_quad_project(u32 w, u32 verts, u32 idx, u32 d) {
    for (u32 k = 0; k < 4; k++) copy_svector(w + 24 + 24 * k, verts + 8 * rd16(idx + d * k));
    for (u32 k = 0; k < 4; k++) wr32(SP + 16 + 4 * k, w + 24 + 24 * k + 16);
    wr32(SP + 32, SP + 48); wr32(SP + 36, SP + 52); wr32(SP + 40, SP + 56);
    if ((s32)CALL4(ROT_AVERAGE_NCLIP4, w + 24, w + 48, w + 72, w + 96) <= 0) return 0;
    CALL4(READ_SZ_FIFO4, w + 44, w + 68, w + 92, w + 116);
    return 1;
}
/* UV des 4 sommets, CLUT et page de texture (primitive texturée : uv0+CLUT, uv1+page, uv2, uv3 en +4..+16) */
static void div_quad_uv(u32 w, u32 prim) {
    wr16(w + 12, rd16(prim + 6));
    wr16(w + 14, rd16(prim + 10));
    for (u32 k = 0; k < 4; k++) wr32(w + 24 + 24 * k + 8, rd32(prim + 4 + 4 * k));
}

/* 0x80035D54 : quadrilatères texturés plats éclairés (TMD, 32 octets), découpés */
static u32 gs_div_ft4(u32 prim, u32 verts, u32 norms, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    SP -= 128;
    u32 gray = SP + 60;                           /* couleur de départ de l'éclairage */
    wr32(gray, 0x2C808080);
    div_work_init4(w);
    for (u32 i = 0; i < n; i++, prim += 32) {
        if (!div_quad_project(w, verts, prim + 22, 2)) continue;
        CALL3(NORMAL_COLOR_COL, norms + 8 * rd16(prim + 20), gray, w + 16);
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 52), shift));
        wr8(w + 19, (u8)(rd8(prim + 3) | rd32(GS_SEMITRANS) << 1));
        div_quad_uv(w, prim);
        pkt = CALL4(DIV_EMIT_FT4, pkt, w, 0, w + 120);
    }
    SP += 128;
    T0 = n;                                       /* le code d'origine finit avec n dans t0 (relu à chaque tour) */
    return pkt;
}

/* 0x80036510 : quadrilatères texturés plats sans éclairage (TMD, 32 octets), découpés */
static u32 gs_div_nft4(u32 prim, u32 verts, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    SP -= 128;
    div_work_init4(w);
    for (u32 i = 0; i < n; i++, prim += 32) {
        if (!div_quad_project(w, verts, prim + 24, 2)) continue;
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 52), shift));
        wr32(w + 16, rd32(prim + 20));
        wr8(w + 19, (u8)((rd8(prim + 3) & 0xfe) | rd32(GS_SEMITRANS) << 1));
        div_quad_uv(w, prim);
        pkt = CALL4(DIV_EMIT_FT4, pkt, w, 0, w + 120);
    }
    SP += 128;
    T0 = n;                                       /* le code d'origine finit avec n dans t0 (relu à chaque tour) */
    return pkt;
}

/* 0x80036794 : quadrilatères ombrés éclairés (TMD, 24 octets : couleur, puis normale et sommet par coin) */
static u32 gs_div_g4(u32 prim, u32 verts, u32 norms, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    SP -= 144;
    div_work_init4(w);
    for (u32 i = 0; i < n; i++, prim += 24) {
        if (!div_quad_project(w, verts, prim + 10, 4)) continue;
        wr32(SP + 16, w + 36); wr32(SP + 20, w + 60); wr32(SP + 24, w + 84);
        CALL4(NORMAL_COLOR_COL3, norms + 8 * rd16(prim + 8), norms + 8 * rd16(prim + 12), norms + 8 * rd16(prim + 16),
              prim + 4);
        CALL3(NORMAL_COLOR_COL, norms + 8 * rd16(prim + 20), prim + 4, w + 108);
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 52), shift));
        wr8(w + 19, (u8)(rd8(prim + 3) | rd32(GS_SEMITRANS) << 1));
        pkt = CALL4(DIV_EMIT_G4, pkt, w, 0, w + 120);
    }
    SP += 144;
    T0 = n ? n : w + 120;                         /* registres laissés par le code d'origine : compteur, n */
    T1 = n;
    return pkt;
}

/* 0x800371B0 : quadrilatères texturés ombrés éclairés (TMD, 36 octets), découpés */
static u32 gs_div_gt4(u32 prim, u32 verts, u32 norms, u32 pkt, u32 n, u32 shift, u32 ot, u32 w) {
    SP -= 136;
    u32 gray = SP + 60;
    wr32(gray, 0x3C808080);
    div_work_init4(w);
    for (u32 i = 0; i < n; i++, prim += 36) {
        if (!div_quad_project(w, verts, prim + 22, 4)) continue;
        wr32(SP + 16, w + 36); wr32(SP + 20, w + 60); wr32(SP + 24, w + 84);
        CALL4(NORMAL_COLOR_COL3, norms + 8 * rd16(prim + 20), norms + 8 * rd16(prim + 24), norms + 8 * rd16(prim + 28),
              gray);
        CALL3(NORMAL_COLOR_COL, norms + 8 * rd16(prim + 32), gray, w + 108);
        wr32(w + 20, div_ot_entry(ot, rd16(SP + 52), shift));
        wr8(w + 19, (u8)((rd8(prim + 3) | rd32(GS_SEMITRANS) << 1) & 0xfe));
        div_quad_uv(w, prim);
        pkt = CALL4(DIV_EMIT_GT4, pkt, w, 0, w + 120);
    }
    SP += 136;
    T0 = n;                                       /* le code d'origine finit avec n dans t0 (relu à chaque tour) */
    return pkt;
}

/* ---------------------------------------------------------------- division récursive (assembleur dans le jeu)
 * Registres : a0 paquet courant (rendu avancé dans a0 et v0), a1 paramètres f (+0 profondeur voulue, +4/+8 largeur et
 * hauteur de l'écran, +19 code, +20 entrée de la table d'ordre), a2 profondeur actuelle, a3 cadre de division.
 * Sommet de travail (24 octets) : +0 SVECTOR, +8 UV, +12 couleur, +16 XY projeté, +20 Z. */
#define POLY_G3_SET          0x800383E4u   /* poly_g3_set (prims.c) : t0, t1, t2 = sommets */

/* vrai si le triangle (ou le quadrilatère, n = 4) est entièrement trop près ou entièrement hors de l'écran */
static int div_reject(u32 f, const u32 *v, int n) {
    s32 half = (s32)gte_read_ctrl(26) >> 1;       /* H / 2 */
    int all = 1;
    for (int k = 0; k < n; k++) all &= rd32(v[k] + 20) < (u32)half;
    if (all) return 1;
    s32 ofx = (s32)gte_read_ctrl(24) >> 16, ofy = (s32)gte_read_ctrl(25) >> 16;
    u32 w2 = rd32(f + 4) >> 1, h2 = rd32(f + 8) >> 1;
    int right = 1, left = 1, below = 1, above = 1;
    for (int k = 0; k < n; k++) {
        s32 x = rds16(v[k] + 16), y = rds16(v[k] + 18);
        right &= (s32)(ofx + w2) < x;
        left  &= x < (s32)(ofx - w2);
        below &= (s32)(ofy + h2) < y;
        above &= y < (s32)(ofy - h2);
    }
    if (right || left) return 1;
    return below || above;
}

/* 0x80038040 : découpe un triangle ombré en 4 (milieux des côtés), jusqu'à la profondeur voulue, puis émet les
 * POLY_G3 ; ret : adresse de retour de cet appel (le code d'origine la garde dans le cadre suivant) */
static u32 div_emit_g3(u32 pkt, u32 f, u32 depth, u32 fr, u32 ret) {
    u32 v[3] = { rd32(fr + 72), rd32(fr + 76), rd32(fr + 80) };
    if (div_reject(f, v, 3)) return pkt;
    /* milieux : fr+0 = (v0+v1)/2, fr+24 = (v1+v2)/2, fr+48 = (v2+v0)/2 */
    for (int c = 0; c < 6; c += 2)
        for (int k = 0; k < 3; k++)
            wr16(fr + 24 * k + c, (u16)((rds16(v[k] + c) + rds16(v[(k + 1) % 3] + c)) >> 1));
    for (int k = 0; k < 3; k++) { gte_load(2 * k, fr + 24 * k); gte_load(2 * k + 1, fr + 24 * k + 4); }
    gte_command(0x4A280030);                      /* RTPT */
    for (int c = 12; c < 15; c++)
        for (int k = 0; k < 3; k++) wr8(fr + 24 * k + c, (u8)((rd8(v[k] + c) + rd8(v[(k + 1) % 3] + c)) >> 1));
    depth++;
    if (rd32(f) == depth) {                       /* dernier niveau : les 4 triangles */
        for (int k = 0; k < 3; k++) wr32(fr + 24 * k + 16, gte_read_data(12 + k));
        const u32 tri[4][3] = { { v[1], fr + 24, fr }, { fr, fr + 24, fr + 48 }, { v[0], fr, fr + 48 },
                                { v[2], fr + 48, fr + 24 } };
        for (int t = 0; t < 4; t++) {
            T0 = tri[t][0]; T1 = tri[t][1]; T2 = tri[t][2];
            CALL2(POLY_G3_SET, pkt, f);
            pkt = A0;
        }
        return pkt;
    }
    for (int k = 0; k < 3; k++) { wr32(fr + 24 * k + 20, gte_read_data(17 + k)); wr32(fr + 24 * k + 16, gte_read_data(12 + k)); }
    u32 sub = fr + 88;                            /* cadre du niveau suivant */
    wr32(sub + 84, ret);
    const u32 tri[4][3] = { { v[0], fr, fr + 48 }, { v[1], fr + 24, fr }, { v[2], fr + 48, fr + 24 },
                            { fr, fr + 24, fr + 48 } };
    const u32 back[4] = { 0x8003836Cu, 0x8003838Cu, 0x800383ACu, 0x800383CCu };   /* retours des 4 appels */
    for (int t = 0; t < 4; t++) {
        wr32(sub + 72, tri[t][0]); wr32(sub + 76, tri[t][1]); wr32(sub + 80, tri[t][2]);
        pkt = div_emit_g3(pkt, f, depth, sub, back[t]);
    }
    return pkt;
}
static void div_emit_g3_(void) { V0 = A0 = div_emit_g3(A0, A1, A2, A3, RA); }

#define POLY_FT4_SET         0x80038D58u   /* poly_ft4_set (prims.c) : t0..t3 = sommets */

/* 0x800388D0 : découpe un quadrilatère texturé (sommets v0 v1 en haut, v2 v3 en bas) en 4 : milieux des côtés en
 * fr+0 (v0 v1), fr+24 (v0 v2), fr+48 (v1 v3), fr+72 (v2 v3) et centre en fr+96 ; puis émet les POLY_FT4 */
static u32 div_emit_ft4(u32 pkt, u32 f, u32 depth, u32 fr, u32 ret) {
    u32 v[4] = { rd32(fr + 120), rd32(fr + 124), rd32(fr + 128), rd32(fr + 132) };
    if (div_reject(f, v, 4)) return pkt;
    for (int c = 0; c < 6; c += 2) {              /* x, y, z */
        s32 a = rds16(v[0] + c), b = rds16(v[1] + c), cc = rds16(v[2] + c), d = rds16(v[3] + c);
        wr16(fr + 0 + c,  (u16)((a + b) >> 1));
        wr16(fr + 24 + c, (u16)((a + cc) >> 1));
        wr16(fr + 48 + c, (u16)((d + b) >> 1));
        wr16(fr + 72 + c, (u16)((d + cc) >> 1));
        wr16(fr + 96 + c, (u16)(((a + b) + (d + cc)) >> 2));
    }
    for (int c = 8; c < 10; c++) {                /* u puis v ; une projection entre les deux */
        if (c == 8) {
            gte_load(0, fr + 0);  gte_load(1, fr + 4);
            gte_load(2, fr + 24); gte_load(3, fr + 28);
            gte_load(4, fr + 96); gte_load(5, fr + 100);
            gte_command(0x4A280030);              /* RTPT : milieux haut et gauche, centre */
        }
        s32 a = rd8(v[0] + c), b = rd8(v[1] + c), cc = rd8(v[2] + c), d = rd8(v[3] + c);
        wr8(fr + 48 + c, (u8)((d + b) >> 1));
        wr8(fr + 24 + c, (u8)((a + cc) >> 1));
        wr8(fr + 0 + c,  (u8)((a + b) >> 1));
        wr8(fr + 72 + c, (u8)((d + cc) >> 1));
        wr8(fr + 96 + c, (u8)(((a + b) + (d + cc)) >> 2));
        if (c == 8) {
            wr32(fr + 16, gte_read_data(12)); wr32(fr + 40, gte_read_data(13)); wr32(fr + 112, gte_read_data(14));
            wr32(fr + 20, gte_read_data(17)); wr32(fr + 44, gte_read_data(18)); wr32(fr + 116, gte_read_data(19));
            gte_load(0, fr + 48); gte_load(1, fr + 52);
            gte_load(2, fr + 72); gte_load(3, fr + 76);
            gte_command(0x4A280030);              /* RTPT : milieux droit et bas (le centre une 2e fois) */
        }
    }
    depth++;
    const u32 quad[4][4] = { { v[0], fr + 0, fr + 24, fr + 96 }, { v[1], fr + 48, fr + 0, fr + 96 },
                             { v[2], fr + 24, fr + 72, fr + 96 }, { v[3], fr + 72, fr + 48, fr + 96 } };
    wr32(fr + 64, gte_read_data(12)); wr32(fr + 88, gte_read_data(13));
    if (rd32(f) == depth) {                       /* dernier niveau : les 4 quadrilatères */
        for (int q = 0; q < 4; q++) {
            T0 = quad[q][0]; T1 = quad[q][1]; T2 = quad[q][2]; P->cpu.r[11] = quad[q][3];
            CALL2(POLY_FT4_SET, pkt, f);
            pkt = A0;
        }
        return pkt;
    }
    wr32(fr + 68, gte_read_data(17)); wr32(fr + 92, gte_read_data(18));
    u32 sub = fr + 140;
    wr32(sub + 136, ret);
    const u32 back[4] = { 0x80038CC8u, 0x80038CF0u, 0x80038D18u, 0x80038D40u };   /* retours des 4 appels */
    for (int q = 0; q < 4; q++) {
        for (int k = 0; k < 4; k++) wr32(sub + 120 + 4 * k, quad[q][k]);
        pkt = div_emit_ft4(pkt, f, depth, sub, back[q]);
    }
    return pkt;
}
static void div_emit_ft4_(void) { V0 = A0 = div_emit_ft4(A0, A1, A2, A3, RA); }

/* ---------------------------------------------------------------- adaptateurs registres -> C */
static void SetLightMatrix_(void)    { SetLightMatrix(A0); }
static void GsDefDispBuff_(void)     { GsDefDispBuff(A0, A1, A2, A3); }
static void gs_init_screen_(void)    { gs_init_screen(); }
static void GsMapModelingData_(void) { GsMapModelingData(A0); }
static void GsSetProjection_(void)   { GsSetProjection(A0); }
static void SetGeomScreen_(void)     { SetGeomScreen(A0); }
static void GsSetFlatLight_(void)    { V0 = GsSetFlatLight((s32)A0, A1); }
static void gs_set_color_matrix_(void) { gs_set_color_matrix(A0); }
static void gs_get_color_matrix_(void) { gs_get_color_matrix(A0); }
static void SetColorMatrix_(void)    { SetColorMatrix(A0); }
static void GsSetLightMode_(void)    { GsSetLightMode((s32)A0); }
static void GsSetAmbient_(void)      { GsSetAmbient((s32)A0, (s32)A1, (s32)A2); }
static void SetBackColor_(void)      { SetBackColor(A0, A1, A2); }
static void GsDrawOt_(void)          { V0 = GsDrawOt(A0); }
static void GsClearOt_(void)         { V0 = GsClearOt(A0, A1, A2); }
static void GsSetWorkBase_(void)     { GsSetWorkBase(A0); }
static void GsSetRefView2_(void)     { V0 = GsSetRefView2(A0); }
static void gs_view_fit_(void)       { V0 = gs_view_fit(A0, A1); }
static void gs_max_abs6_(void)       { V0 = (u32)gs_max_abs6(A0); }
static void bit_length_(void)        { V0 = bit_length((s32)A0); }
static void TransposeMatrix_(void)   { V0 = TransposeMatrix(A0, A1); }
static void gs_rot_z_(void)          { gs_rot_z(A0, (s32)A1); }
static void rot_matrix_axis_(void)   { rot_matrix_axis(A0, (s32)A1, (s32)A2, A3); }
static void GsGetLw_(void)           { GsGetLw(A0, A1); }
static void GsGetLs_(void)           { GsGetLs(A0, A1); }
static void GsGetLws_(void)          { GsGetLws(A0, A1, A2); }
static void GsScaleScreen_(void)     { GsScaleScreen(A0); }
static void GsSetRefView2L_(void)    { V0 = GsSetRefView2L(A0); }
static void Lzc_(void)               { V0 = Lzc(A0); }
static void ReadSZfifo4_(void)       { ReadSZfifo4(A0, A1, A2, A3); }
static void GsLinkObject3_(void)     { V0 = GsLinkObject3(A0, A1); }
static void pmd_sort_gt3_(void)      { pmd_sort_gt3(A0, A1, A2, A3, game_arg(4)); }
static void pmd_sort_gt4_(void)      { pmd_sort_gt4(A0, A1, A2, A3, game_arg(4)); }
static void GsSortObject3_(void)     { GsSortObject3(A0, A1, A2); }
static void GsLinkObject4_(void)     { GsLinkObject4(A0, A1, A2); }
static void gs_div_nf3_(void)        { V0 = gs_div_nf3(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void gs_div_nft3_(void)       { V0 = gs_div_nft3(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void gs_div_g3_(void)         { V0 = gs_div_g3(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7)); }
static void gs_div_ft4_(void)        { V0 = gs_div_ft4(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7)); }
static void gs_div_nft4_(void)       { V0 = gs_div_nft4(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void gs_div_g4_(void)         { V0 = gs_div_g4(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7)); }
static void gs_div_gt4_(void)        { V0 = gs_div_gt4(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7)); }

/* 0x8002F7D4 : GsInit3D, prépare le GTE pour la libgs (InitGeom, pas de brouillard, géométrie centrée) */
#define INIT_GEOM      0x8001F8F4u    /* InitGeom : range son adresse de retour en RAM, d'où CALLR */
#define SET_GEOM_OFS   0x8002E34Cu    /* SetGeomOffset */
static void GsInit3D(void) {
    SP -= 24;                                       /* cadre d'origine */
    CALLR0(0x8002F7E4u, INIT_GEOM);
    SetFarColor(0, 0, 0);
    CALL2(SET_GEOM_OFS, 0, 0);
    wr16(GS_GEOM_OFS_Y, 0); wr16(GS_GEOM_OFS_X, 0);
    P->cpu.r[1] = 0x80060000u;                      /* at, comme le lui du code d'origine */
    SP += 24;
}
static void GsInit3D_(void) { GsInit3D(); }

const GameFn game_main_d[] = {
    { 0x8002ED40,  12, 0xAA01805E, SetLightMatrix_,     "SetLightMatrix",     0,      12 },
    { 0x8002ED80,  40, 0xF563F936, GsDefDispBuff_,      "GsDefDispBuff",      0,      1032 },
    { 0x8002EE20,  30, 0x5ACF54B5, gs_init_screen_,     "gs_init_screen",     0,      533 },
    { 0x8002EE98,  30, 0x0DC4DD80, GsMapModelingData_,  "GsMapModelingData",  0,      173 },
    { 0x8002EF10,   8, 0x04E7B1B6, GsSetProjection_,    "GsSetProjection",    0,       11 },
    { 0x8002EF30,   3, 0xE2955BF7, SetGeomScreen_,      "SetGeomScreen",      0,       3 },
    { 0x8002EF40, 311, 0x65B853F4, GsSetFlatLight_,     "GsSetFlatLight",     OUT_V0, 232 },
    { 0x8002F41C,  26, 0x7C0DDCE6, gs_set_color_matrix_, "gs_set_color_matrix", 0,    38 },
    { 0x8002F484,  20, 0x786771C1, gs_get_color_matrix_, "gs_get_color_matrix", 0,    20 },
    { 0x8002F4D4,  12, 0x6A06C3BE, SetColorMatrix_,     "SetColorMatrix",     0,      12 },
    { 0x8002F504,  35, 0xF347163B, GsSetLightMode_,     "GsSetLightMode",     0,      18 },
    { 0x8002F710,  10, 0x4F7F71C1, GsSetAmbient_,       "GsSetAmbient",       0,      18 },
    { 0x8002F738,   8, 0x611CA81D, SetBackColor_,       "SetBackColor",       0,       8 },
    { 0x8002F7D4,  19, 0x2890575D, GsInit3D_,           "GsInit3D",           1u << 1, 2034 },
    { 0x8002F758,   9, 0x5CD252E9, GsDrawOt_,           "GsDrawOt",           OUT_V0,  187 },
    { 0x8002F77C,  22, 0xBCFDF5A8, GsClearOt_,          "GsClearOt",          OUT_V0, 136 },
    { 0x8002F820,   4, 0x17DB9C05, GsSetWorkBase_,      "GsSetWorkBase",      0,       4 },
    { 0x8002F830, 245, 0x98345A78, GsSetRefView2_,      "GsSetRefView2",      OUT_V0, 867 },
    { 0x8002FC04,  60, 0xC4ECD25B, gs_view_fit_,        "gs_view_fit",        OUT_V0,     112 },
    { 0x8002FCF4,  50, 0xB12F0CC0, gs_max_abs6_,        "gs_max_abs6",        OUT_V0, 40 },
    { 0x8002FDBC,   7, 0x27F02D29, bit_length_,         "bit_length",         OUT_V0,  34 },
    { 0x8002FDD8,  20, 0xF1DBB58A, TransposeMatrix_,    "TransposeMatrix",    OUT_V0, 20 },
    { 0x8002FE28,  46, 0x11968146, gs_rot_z_,           "gs_rot_z",           0,      69 },
    { 0x8002FEE0,  49, 0x6DC6D652, rot_matrix_axis_,    "rot_matrix_axis",    0,      38 },
    { 0x8002FFA4, 177, 0xCBF79C1D, GsGetLw_,            "GsGetLw",            0,     72 },
    { 0x80030268, 181, 0x7D933B37, GsGetLs_,            "GsGetLs",            0,     237 },
    { 0x8003053C, 200, 0x70CA5163, GsGetLws_,           "GsGetLws",           0,     706 },
    { 0x80030984, 387, 0x63A3185D, GsSetRefView2L_,     "GsSetRefView2L",     OUT_V0, 1094 },
    { 0x8003085C,  74, 0x509D63F6, GsScaleScreen_,      "GsScaleScreen",      0,      144 },
    { 0x80031374,   6, 0xBCE97000, Lzc_,                "Lzc",                OUT_V0,  6 },
    { 0x80031390,  33, 0x59256833, GsLinkObject3_,      "GsLinkObject3",      OUT_V0, 210 },
    { 0x80031414, 206, 0x818E3266, GsSortObject3_,      "GsSortObject3",      0,     622 },
    { 0x80031A34,  66, 0x58D67441, pmd_sort_gt3_,       "pmd_sort_gt3",       0,      629 },
    { 0x80031E18,  65, 0xB1B41B19, pmd_sort_gt4_,       "pmd_sort_gt4",       0,      303 },
    { 0x80035654,   6, 0x650EF81A, ReadSZfifo4_,        "ReadSZfifo4",        0,       6 },
    { 0x8003285C,  95, 0x6AA67DFF, GsLinkObject4_,      "GsLinkObject4",      0,      1649 },
    { 0x80033994, 122, 0x82F09810, gs_div_nf3_,         "gs_div_nf3",         OUT_V0, 196 },
    { 0x80034104, 162, 0x416EDD9C, gs_div_nft3_,        "gs_div_nft3",        OUT_V0 | 1u << 8, 3801 },
    { 0x8003438C, 145, 0x07841FEF, gs_div_g3_,          "gs_div_g3",          OUT_V0 | 1u << 8, 18439 },
    { 0x80035D54, 167, 0xA065743E, gs_div_ft4_,         "gs_div_ft4",         OUT_V0 | 1u << 8, 1073 },
    { 0x80036510, 161, 0xAAD4626A, gs_div_nft4_,        "gs_div_nft4",        OUT_V0 | 1u << 8, 4876 },
    { 0x80036794, 170, 0xECACC7C1, gs_div_g4_,          "gs_div_g4",          OUT_V0 | 1u << 8 | 1u << 9, 722 },
    { 0x800371B0, 186, 0xA4D48B4C, gs_div_gt4_,         "gs_div_gt4",         OUT_V0 | 1u << 8, 1642 },
    { 0x80038040, 233, 0x8047BD20, div_emit_g3_,        "div_emit_g3",        OUT_V0 | OUT_A0, 255 },
    { 0x800388D0, 290, 0xE0CF54EF, div_emit_ft4_,       "div_emit_ft4",       OUT_V0 | OUT_A0, 299 },
    { 0 } };
