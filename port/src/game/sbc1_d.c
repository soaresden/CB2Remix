/* Overlay SBC1.BIN (la course) : outils divers (palettes, classement, distances, rotation de vecteurs) et gestion des
 * objets 3D animés de la course à la façon de la libgs de Sony : table d'objets (GsDOBJ de 24 octets : attribut,
 * GsCOORDINATE2 *, données, …, identifiant en +20), repères GsCOORDINATE2 de 80 octets (paramètres GsCOORD2PARAM
 * de 40 octets en +68 : échelle, rotation, translation), lumières plates (GsF_LIGHT) et suite de commandes
 * d'animation qui les modifient. */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions de l'exe */
#define SQUARE_ROOT12   0x8001FCACu       /* libgte : racine carrée en virgule fixe 20.12 */
#define PUSH_MATRIX     0x8001FEACu
#define POP_MATRIX      0x8001FF4Cu
#define APPLY_MATRIX_SV 0x8001FFECu
#define TRANS_MATRIX    0x8002004Cu   /* libgte : TransMatrix(m, v) */
#define SCALE_MATRIX    0x8002007Cu   /* libgte : ScaleMatrix(m, v) */
#define READ_GEOM_OFFSET 0x800201FCu  /* libgte : ReadGeomOffset(&ofx, &ofy) */
#define READ_GEOM_SCREEN 0x8002021Cu  /* libgte : ReadGeomScreen() (distance de projection) */
#define ROT_MATRIX      0x8002077Cu   /* libgte : RotMatrix(rotation, m) */
#define VIEW_FRUSTUM    0x80020EECu   /* plans de découpe de la vue (plans, largeur, hauteur, projection, près, loin) */
#define GS_INIT_COORD2  0x8002E628u   /* libgs : GsInitCoordinate2(super, coord) */
#define GS_SET_FLAT_LIGHT 0x8002EF40u /* libgs : GsSetFlatLight(numéro, lumière) */
#define LINK_OBJECTS    0x80031390u   /* relie les objets à leurs modèles (modèles, objets) */
#define LOAD_IMAGE      0x80029B7Cu

/* ------------------------------------------------------------------ variables */
#define GS_ID_MATRIX    0x80059160u   /* matrice identité (GsIDMATRIX, 8 mots) */
#define SCREEN_W        0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H        0x80059158u   /* s32 : hauteur */
#define PLACE_POINTS    0x800480E0u   /* s32[] : points gagnés selon la place */
#define PAL_A           0x800903A0u   /* deux palettes de 16 couleurs (CLUT 768,455 et 784,455) */
#define PAL_B           0x800903E0u
#define VIEW_PLANES     0x80090AD8u   /* plans de découpe de la vue */
#define FLAT_LIGHTS     0x80090D98u   /* GsF_LIGHT[3] (16 octets : vx, vy, vz, r, g, b) */
#define VIEW_ARG0       0x80090DD4u   /* u32 : 1er argument de sbc1_set_view */
#define ROT_CACHED      0x80090DE0u   /* SVECTOR : rotation de ROT_MATRIX (pour ne la refaire qu'au changement) */
#define VIEW_CLIP       0x80090DFCu   /* s32[4] : x0, y0, x1, y1 de l'écran autour du centre de projection */
#define PRIMS           0x80090E10u   /* primitives de 52 octets (POLY_GT4) */
#define ROT_MATRIX_M    0x80091048u   /* MATRIX : rotation courante */
#define ROT_CUR         0x80091070u   /* SVECTOR : rotation courante (angles sur 12 bits) */
#define ROT_MATRIX_2    0x80091190u   /* MATRIX : remise à l'identité avec la rotation */
#define VIEW_ARG1       0x800911B0u   /* u32 : 2e argument de sbc1_set_view */

/* fonctions de cet overlay */
#define SBC1_PRESET_PACKETS 0x80089250u
#define SBC1_ANIM_COMMAND   0x80089B5Cu
#define SBC1_FIND_OBJECT    0x8008A144u
#define SBC1_ALLOC_OBJECT   0x8008A24Cu
#define SBC1_FREE_OBJECT    0x8008A318u
#define SBC1_SWAP_OBJECTS   0x8008A3B4u

/* copie de n mots */
static void copy_words(u32 dst, u32 src, int n) { for (int i = 0; i < n; i++) wr32(dst + 4 * i, rd32(src + 4 * i)); }

/* ================================================================== divers */

/* 0x80080404 : envoie en VRAM les deux palettes de 16 couleurs (768,455 et 784,455) : mode 1 : A puis B ; mode 2 :
 * B puis A ; sinon B deux fois */
static void sbc1_upload_cluts(s16 mode) {
    SP -= 32;
    u32 rect = SP + 16;
    wr16(rect, 768); wr16(rect + 2, 455); wr16(rect + 4, 16); wr16(rect + 6, 1);
    u32 first = mode == 1 ? PAL_A : PAL_B, second = mode == 1 ? PAL_B : mode == 2 ? PAL_A : PAL_B;
    CALL2(LOAD_IMAGE, rect, first);
    wr16(rect, 784);
    CALL2(LOAD_IMAGE, rect, second);
    SP += 32;
}
static void sbc1_upload_cluts_(void) { sbc1_upload_cluts((s16)A0); }

/* 0x80081464 : classement des 8 riders (fiches de 168 octets) : order[i] = rider à la place i, place[r] (en +32) =
 * place du rider r. Score : mode 1 = +14 ; mode 2 = +14 + +16 ; mode 3 = points des places de chaque manche (+160,
 * s16 par manche, négatif = pas classé). Autre mode : le tableau des scores n'est pas rempli (pile telle quelle). */
static void sbc1_rank_riders(s32 mode, u32 order, u32 riders) {
    SP -= 40;
    u32 score = SP;                                   /* 8 scores sur la pile du jeu */
    switch (mode) {
    case 1:
        for (int i = 0; i < 8; i++) wr32(score + 4 * i, (u32)(s32)rds16(riders + 168 * i + 14));
        break;
    case 2:
        for (int i = 0; i < 8; i++)
            wr32(score + 4 * i, (u32)((s32)rds16(riders + 168 * i + 14) + rds16(riders + 168 * i + 16)));
        break;
    case 3:
        for (int i = 0; i < 8; i++) {
            u32 r = riders + 168 * i;
            wr32(score + 4 * i, 0);
            for (s32 j = 0; j < rds32(r); j++) {
                u32 s = rd32(score + 4 * i);
                s16 place = rds16(r + 160 + 2 * j);
                if (place >= 0) s += rd32(PLACE_POINTS + 4 * (u32)(s32)place);
                wr32(score + 4 * i, s);
            }
        }
        break;
    }
    for (u32 pos = 0; pos < 8; pos++) {                /* tri par sélection, du plus grand score au plus petit */
        s32 best = -999, who = -1;
        for (s32 k = 0; k < 8; k++)
            if (best < rds32(score + 4 * k)) { best = rds32(score + 4 * k); who = k; }
        wr32(order + 4 * pos, (u32)who);
        wr32(order + 32 + 4 * (u32)who, pos);
        wr32(score + 4 * (u32)who, (u32)-1000);
    }
    SP += 40;
}
static void sbc1_rank_riders_(void) { sbc1_rank_riders((s32)A0, A1, A2); }

/* 0x80083DC0 : change les n décalages (en mots) qui suivent l'en-tête en adresses, une seule fois (octet +2 : à
 * faire si entre 1 et 254, remis à 0) ; renvoie n (octet +3) */
static u32 sbc1_reloc_table(u32 p) {
    u8 todo = rd8(p + 2), n = rd8(p + 3);
    if (todo != 0 && todo < 255) {
        for (u32 i = 1; i <= n; i++) wr32(p + 4 * i, p + rd32(p + 4 * i) * 4);
        wr8(p + 2, 0);
    }
    return n;
}
static void sbc1_reloc_table_(void) { V0 = sbc1_reloc_table(A0); }

/* écart absolu entre deux coordonnées (s16) */
static u32 gap(s16 a, s16 b) { return b < a ? (u32)(a - b) : (u32)(b - a); }
/* 0x80084A98 : -1 si les trois points (x, y en s16) tiennent dans moins de 1024 en x et 512 en y, sinon 0 */
static s32 sbc1_points_close(u32 a, u32 b, u32 c) {
    u32 m = gap(rds16(a + 2), rds16(b + 2)), d;
    if ((s16)m < (s16)(d = gap(rds16(b + 2), rds16(c + 2)))) m = d;
    if ((s16)m < (s16)(d = gap(rds16(c + 2), rds16(a + 2)))) m = d;
    if ((s16)m >= 512) return 0;
    m = gap(rds16(a), rds16(b));
    if ((s16)m < (s16)(d = gap(rds16(b), rds16(c)))) m = d;
    if ((s16)m < (s16)(d = gap(rds16(c), rds16(a)))) m = d;
    return (s16)m < 1024 ? -1 : 0;
}
static void sbc1_points_close_(void) { V0 = (u32)sbc1_points_close(A0, A1, A2); }

/* 0x80087DE4 : règle la vue : rectangle de l'écran autour du centre de projection, plans de découpe */
static void sbc1_set_view(u32 a, u32 b) {
    wr32(VIEW_ARG0, a);
    wr32(VIEW_ARG1, b);
    SP -= 40;
    CALL2(READ_GEOM_OFFSET, SP + 24, SP + 28);
    s32 ox = rds32(SP + 24), oy = rds32(SP + 28);
    s32 hw = rds32(SCREEN_W) / 2, hh = rds32(SCREEN_H) / 2;
    wr32(VIEW_CLIP, (u32)(ox - hw));
    wr32(VIEW_CLIP + 8, (u32)(ox + hw));
    wr32(VIEW_CLIP + 4, (u32)(oy - hh));
    wr32(VIEW_CLIP + 12, (u32)(oy + hh));
    u32 proj = CALL0(READ_GEOM_SCREEN);
    wr32(SP + 16, 0);                                 /* près */
    wr32(SP + 20, 32767);                             /* loin */
    CALL4(VIEW_FRUSTUM, VIEW_PLANES, rd32(SCREEN_W), rd32(SCREEN_H), proj);
    SP += 40;
}
static void sbc1_set_view_(void) { sbc1_set_view(A0, A1); }

/* 0x80087F24 : longueur arrondie du vecteur (dx, dy) */
static u32 sbc1_dist2d(s16 dx, s16 dy) {
    s32 x = dx < 0 ? -dx : dx, y = dy < 0 ? -dy : dy;
    u32 r = CALL1(SQUARE_ROOT12, ((u32)x * (u32)x + (u32)y * (u32)y) << 12);
    return ((r >> 11) & 1) + (r >> 12);
}
static void sbc1_dist2d_(void) { V0 = sbc1_dist2d((s16)A0, (s16)A1); }

/* 0x80088BE8 : couleur (r, g, b) et semi-transparence d'une primitive de la table PRIMS */
static void sbc1_set_prim_color(u32 idx, u32 semi, u8 r, u8 g, u8 b) {
    u32 p = PRIMS + idx * 52;
    wr8(p + 4, r); wr8(p + 5, g); wr8(p + 6, b);
    wr8(p + 7, semi ? rd8(p + 7) | 2 : rd8(p + 7) & 0xfd);
}
static void sbc1_set_prim_color_(void) { sbc1_set_prim_color(A0, A1, (u8)A2, (u8)A3, rd8(SP + 16)); }

/* 0x80088F1C : out = in tourné par la rotation courante (matrice refaite si la rotation a changé) */
static void sbc1_rotate_vector(u32 in, u32 out) {
    if (rds16(ROT_CACHED) != rds16(ROT_CUR) || rds16(ROT_CACHED + 2) != rds16(ROT_CUR + 2) ||
        rds16(ROT_CACHED + 4) != rds16(ROT_CUR + 4)) {
        copy_words(ROT_CACHED, ROT_CUR, 2);
        copy_words(ROT_MATRIX_M, GS_ID_MATRIX, 8);
        CALL2(ROT_MATRIX, ROT_CUR, ROT_MATRIX_M);
    }
    CALL0(PUSH_MATRIX);
    CALL3(APPLY_MATRIX_SV, ROT_MATRIX_M, in, out);
    CALL0(POP_MATRIX);
}
static void sbc1_rotate_vector_(void) { sbc1_rotate_vector(A0, A1); }

/* 0x80089044 : nouvelle rotation courante (angles ramenés à 12 bits) ; matrices remises à l'identité */
static void sbc1_set_rotation(u32 rot) {
    wr16(ROT_CUR, 0); wr16(ROT_CUR + 2, 0); wr16(ROT_CUR + 4, 0);
    copy_words(ROT_CACHED, ROT_CUR, 2);
    copy_words(ROT_MATRIX_M, GS_ID_MATRIX, 8);
    copy_words(ROT_MATRIX_2, GS_ID_MATRIX, 8);
    for (int i = 0; i < 8; i++) wr8(ROT_CUR + i, rd8(rot + i));   /* adresse pas forcément alignée */
    for (int i = 0; i < 3; i++) wr16(ROT_CUR + 2 * i, (u16)((s32)((u32)rd16(ROT_CUR + 2 * i) << 20) >> 20));
}
static void sbc1_set_rotation_(void) { sbc1_set_rotation(A0); }

/* ================================================================== objets animés */

/* 0x80089250 : pose le code GPU des paquets précalculés d'un objet (deux copies par polygone : double tampon) ;
 * liste en +12 (nombre puis décalages dans les données en +8) ; chaque groupe : mot d'en-tête (type sur les bits
 * 16-20, nombre de polygones sur 16 bits) puis les polygones. Bit 4 du type : texture modulée (code pair) ou pas. */
static void sbc1_preset_packets(u32 obj) {
    static const u8 code[8]   = { 0x24, 0x2C, 0x34, 0x3C, 0x20, 0x28, 0x30, 0x38 };  /* FT3 FT4 GT3 GT4 F3 F4 G3 G4 */
    static const u8 psize[8]  = { 32, 40, 40, 52, 20, 24, 28, 36 };                  /* taille de la primitive */
    static const u16 stride[16] = { 88, 112, 104, 136, 64, 80, 80, 104,                /* avec normales */
                                    76, 96, 92, 120, 52, 64, 68, 88 };                 /* sans */
    u32 list = rd32(obj + 12), base = rd32(obj + 8);
    u32 n = rd32(list);
    list += 4;
    for (; n; n--) {
        u32 g = base + rd32(list);
        list += 4;
        u32 head = rd32(g), type = head >> 16;
        u32 k = type & 0xf;
        u8 c = (u8)(code[k & 7] + ((type & 0x10) ? 0 : 1));
        s32 count = (s32)(head & 0xffff);
        u32 p = g + 4 + 7;                             /* octet du code de la 1re primitive */
        for (s32 i = 0; i < count; i++, p += stride[k]) { wr8(p, c); wr8(p + psize[k & 7], c); }
    }
}
static void sbc1_preset_packets_(void) { sbc1_preset_packets(A0); }

/* 0x80089944 : prépare la table d'objets (tbl : objets, nombre utilisé, nombre maximal) : n objets libres, chacun
 * avec son repère et ses paramètres ; les relie aux modèles et pose leurs paquets */
static void sbc1_init_objects(u32 tbl, u32 objs, u32 coords, u32 params, s32 n, u32 models) {
    wr32(tbl + 4, 0);
    wr32(tbl, objs);
    wr32(tbl + 8, (u32)n);
    for (s32 i = 0; i < n; i++) {
        u32 o = objs + 24 * i, c = coords + 80 * i;
        wr32(o, 0x80000000u);
        wr32(o + 4, c);
        wr32(c + 68, params + 40 * i);
        wr32(o + 8, 0); wr32(o + 12, 0); wr32(o + 16, 0);
        wr32(o + 20, (u32)-1);                        /* identifiant : libre */
    }
    CALL2(LINK_OBJECTS, models, objs);
    for (s32 i = 0; i < n; i++)
        if (rd32(objs + 24 * i + 8)) CALL1(SBC1_PRESET_PACKETS, objs + 24 * i);
}
static void sbc1_init_objects_(void) { sbc1_init_objects(A0, A1, A2, A3, (s32)game_arg(4), game_arg(5)); }

/* 0x80089A10 : les trois lumières plates (celles données non nulles) */
static void sbc1_set_lights(u32 l0, u32 l1, u32 l2) {
    if (l0) copy_words(FLAT_LIGHTS, l0, 4);
    if (l1) copy_words(FLAT_LIGHTS + 16, l1, 4);
    if (l2) copy_words(FLAT_LIGHTS + 32, l2, 4);
}
static void sbc1_set_lights_(void) { sbc1_set_lights(A0, A1, A2); }

/* 0x80089AB8 : exécute le groupe de commandes d'animation keys (+2 : nombre, +4 : instant de départ) si l'instant
 * time est atteint ; renvoie la suite */
static u32 sbc1_anim_group(u32 time, u32 keys, u32 tbl, u32 list, u32 arg4, u32 arg5) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, arg5);
        keys = CALL4(SBC1_ANIM_COMMAND, keys, tbl, list, arg4);
    }
    SP += 64;
    return keys;
}
static void sbc1_anim_group_(void) { V0 = sbc1_anim_group(A0, A1, A2, A3, game_arg(4), game_arg(5)); }

/* 0x80089B5C : une commande d'animation (mot : identifiant sur 16 bits, opération sur 4, options sur 4, longueur en
 * mots sur 8) : 0 attribut (et, ou) ; 1 transformation du repère (bits : 1 relative, 2 rotation en degrés, 4 échelle,
 * 8 translation) ; 2 échange d'objets ; 3 repère parent ; 6 lumière plate (2 direction, 4 couleur, 1 relative) ;
 * 8 crée (0) ou libère (1) l'objet. Renvoie la commande suivante. */
static u32 sbc1_anim_command(u32 cmd, u32 tbl, u32 list, u32 mode) {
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
        if (fl & 1) {                                 /* relative */
            if (fl & 2) {
                for (int k = 0; k < 3; k++) wr16(par + 16 + 2 * k, (u16)(rd16(par + 16 + 2 * k) + rds32(args + 4 * k) / 360));
                args += 12;
            }
            if (fl & 4) {
                for (int k = 0; k < 3; k++)
                    wr32(par + 4 * k, (u32)((s32)(rd32(par + 4 * k) * (u32)(s32)rds16(args + 2 * k)) >> 12));
                args += 8;
            }
            if (fl & 8) for (int k = 0; k < 3; k++) wr32(par + 24 + 4 * k, rd32(par + 24 + 4 * k) + rd32(args + 4 * k));
            CALL2(ROT_MATRIX, par + 16, m);
            CALL2(SCALE_MATRIX, m, par);
            CALL2(TRANS_MATRIX, m, par + 24);
        } else {                                      /* absolue */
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
    case 6: {
        u32 l = FLAT_LIGHTS + id * 16;
        if (fl & 2) {
            for (int k = 0; k < 3; k++) wr32(l + 4 * k, (fl & 1) ? rd32(l + 4 * k) + rd32(args + 4 * k) : rd32(args + 4 * k));
            args += 12;
        }
        if (fl & 4)
            for (int k = 0; k < 3; k++) wr8(l + 12 + k, (u8)((fl & 1) ? rd8(l + 12 + k) + rd8(args + k) : rd8(args + k)));
        CALL2(GS_SET_FLAT_LIGHT, id, l);
        break;
    }
    case 8:
        if (fl == 0) { if (!obj) CALL2(SBC1_ALLOC_OBJECT, tbl, id); }
        else if (fl == 1) { if (obj) CALL2(SBC1_FREE_OBJECT, tbl, id); }
        break;
    }
    SP += 168;
    (void)mode;
    return cmd + (w >> 24) * 4;
}
static void sbc1_anim_command_(void) { V0 = sbc1_anim_command(A0, A1, A2, A3); }

/* 0x8008A144 : objet d'identifiant id, ou 0 */
static u32 sbc1_find_object(u32 tbl, u32 id) {
    u32 p = rd32(tbl);
    s32 i = 0, n = rds32(tbl + 4);
    for (; i < n; i++, p += 24) if (rd32(p + 20) == id) break;
    return i == rds32(tbl + 4) ? 0 : p;
}
static void sbc1_find_object_(void) { V0 = sbc1_find_object(A0, A1); }

/* 0x8008A24C : objet d'identifiant id, ou un objet libre qui le prend (repère remis à zéro) ; 0 si la table est
 * pleine */
static u32 sbc1_alloc_object(u32 tbl, u32 id) {
    u32 p = rd32(tbl);
    s32 i = 0, n = rds32(tbl + 4);
    for (; i < n; i++, p += 24) {
        u32 v = rd32(p + 20);
        if (v == 0xFFFFFFFFu || v == id) break;
    }
    if (i >= rds32(tbl + 8)) return 0;
    if (rd32(p + 20) != 0xFFFFFFFFu) return p;      /* déjà là */
    if (i >= rds32(tbl + 4)) {                        /* pas de trou : un objet de plus */
        u32 used = rd32(tbl + 4);
        wr32(tbl + 4, used + 1);
        p = rd32(tbl) + used * 24;
    }
    wr32(p + 20, id);
    wr32(p, 0);
    CALL2(GS_INIT_COORD2, 0, rd32(p + 4));
    return p;
}
static void sbc1_alloc_object_(void) { V0 = sbc1_alloc_object(A0, A1); }

/* 0x8008A3B4 : échange l'objet n° k (k = place de key dans keys, liste du modèle) avec l'objet id : attribut,
 * repère et identifiant */
static void sbc1_swap_objects(u32 tbl, u32 keys, u32 id, u32 key) {
    s32 count = rds32(rd32(rd32(tbl) + 8) + 12);
    if (count <= 0) return;
    s32 k = 0;
    while (k < count && rd32(keys + 4 * k) != key) k++;
    if (k >= count) return;
    u32 a = rd32(tbl), b = a;
    s32 j = 0, n = rds32(tbl + 4);
    for (; j < n; j++, b += 24) if (rd32(b + 20) == id) break;
    if (j == rds32(tbl + 4)) b = 0;
    a += (u32)k * 24;
    u32 attr = rd32(a), coord = rd32(a + 4), oid = rd32(a + 20);
    wr32(a, rd32(b)); wr32(a + 4, rd32(b + 4)); wr32(a + 20, rd32(b + 20));
    wr32(b, attr); wr32(b + 4, coord); wr32(b + 20, oid);
}
static void sbc1_swap_objects_(void) { sbc1_swap_objects(A0, A1, A2, A3); }

/* 0x8008A4E0 : change en adresses les n décalages (n en +4, décalages en +8) d'un bloc de type 2 (octet +1, qui
 * devient -2) ; renvoie -1 si fait, 0 sinon */
static s32 sbc1_reloc_offsets(u32 p) {
    if (rd8(p + 1) != 2) return 0;
    for (u32 n = rd32(p + 4), q = p + 8; n; n--, q += 4) wr32(q, p + rd32(q));
    wr8(p + 1, (u8)-rd8(p + 1));
    return -1;
}
static void sbc1_reloc_offsets_(void) { V0 = (u32)sbc1_reloc_offsets(A0); }

const GameFn game_sbc1_d[] = {
    { 0x80080404,  47, 0xCAE76CB9, sbc1_upload_cluts_,    "sbc1_upload_cluts",    0,      792 },
    { 0x80081464,  98, 0x04E72D4E, sbc1_rank_riders_,     "sbc1_rank_riders",     0,      796 },
    { 0x80083DC0,  23, 0x0003746A, sbc1_reloc_table_,     "sbc1_reloc_table",     OUT_V0, 286 },
    { 0x80084A98, 107, 0xD0BDD7E8, sbc1_points_close_,    "sbc1_points_close",    OUT_V0, 92 },
    { 0x80087DE4,  50, 0x9ABB4F9D, sbc1_set_view_,        "sbc1_set_view",        0,      111 },
    { 0x80087F24,  26, 0xB0146DF0, sbc1_dist2d_,          "sbc1_dist2d",          OUT_V0, 55 },
    { 0x80088BE8,  21, 0x9F55F15F, sbc1_set_prim_color_,  "sbc1_set_prim_color",  0,      18 },
    { 0x80088F1C,  74, 0x094979AD, sbc1_rotate_vector_,   "sbc1_rotate_vector",   0,      125 },
    { 0x80089044,  81, 0x157D6B80, sbc1_set_rotation_,    "sbc1_set_rotation",    0,      81 },
    { 0x80089250, 272, 0xE7A066B3, sbc1_preset_packets_,  "sbc1_preset_packets",  0,      226 },
    { 0x80089944,  51, 0x274A0CC3, sbc1_init_objects_,   "sbc1_init_objects",    0,      3671 },
    { 0x80089AB8,  41, 0x6E1BB90F, sbc1_anim_group_,     "sbc1_anim_group",      OUT_V0, 5479 },
    { 0x80089A10,  42, 0x5DD0E712, sbc1_set_lights_,      "sbc1_set_lights",      0,      42 },
    { 0x80089B5C, 378, 0xF19F2F32, sbc1_anim_command_,    "sbc1_anim_command",    OUT_V0, 339 },
    { 0x8008A144,  22, 0x5AAB8B6C, sbc1_find_object_,     "sbc1_find_object",     OUT_V0, 91 },
    { 0x8008A24C,  51, 0x87E6274A, sbc1_alloc_object_,    "sbc1_alloc_object",    OUT_V0, 179 },
    { 0x8008A3B4,  75, 0x68C329A9, sbc1_swap_objects_,    "sbc1_swap_objects",    0,      224 },
    { 0x8008A4E0,  21, 0xA500936C, sbc1_reloc_offsets_,   "sbc1_reloc_offsets",   OUT_V0, 101 },
    { 0 } };
