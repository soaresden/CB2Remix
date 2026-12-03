/* Généré par tools/copies.py depuis sbc1_b.c (overlay SBC1 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay FREE.BIN (la course : descente, riders, piste), fonctions de 0x800630EC à 0x8007106C environ.
 * Chargé à 0x8005AEA8 ; les adresses 0x8008xxxx/0x8009xxxx sont les données et variables de l'overlay. */
#include "../game.h"
#define DRAW_SYNC       0x800298B8u
#define LOAD_IMAGE      0x80029B7Cu
#define STORE_IMAGE     0x80029BE0u
#define FREE_800601E0   0x80060588u

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define RACE_FLAGS      0x800A3D74u   /* u32 : drapeaux d'état de la course (bit 1, bit 4…) */
#define SEG_BUF         0x800A3D94u   /* tampon réservé : 16 octets par segment de piste */
#define SEG_BUF2        0x800A3FA8u   /* tampon réservé : 80 octets par … */
#define REC_NAME        0x800A3FACu   /* pointeur vers le nom du fichier d'enregistrement (débogage) */
#define S_REC_FILE      0x800966E0u   /* "d:\cb2data\record\rec_cb2.uep" */

/* 0x80063C18 : remet à zéro l'état de l'enregistrement (rejeu) de la course */
static void free_resetRecord(void) {
    wr32(RACE_FLAGS, 0);
    wr32(0x800A3FD0u, 0);
    wr32(0x800A3FD8u, 0);
    wr32(0x800A4030u, 0);
    wr32(0x800A3FC8u, 0);
    wr32(0x800A3FCCu, 0);
    wr32(REC_NAME, S_REC_FILE);
}

/* 0x80063EA8 : prépare un tampon tournant (2^shift mots à partir de base) */
static void free_ringInit(u32 ring, u32 base, u32 shift) {
    wr32(ring + 4, base);
    wr32(ring, shift);
    wr32(ring + 16, base + (4u << (shift & 31)) - 4);   /* dernier mot */
    wr32(ring + 8, 0);
    wr32(ring + 12, 0);
}

/* 0x80063ED0 */
static void free_80063780(u32 obj) {
    u32 sub = rd32(obj + 0x6D8);
    wr32(0x800A4188u, 0);
    CALL2(0x8002E628u, 0, sub + 52);
    CALL2(FREE_800601E0, obj, 0);
    CALL1(0x8002F830u, sub + 12);
}

/* 0x8006B2EC : somme de contrôle d'un enregistrement (7 octets et 4 demi-mots) */
static u32 free_checksum(u32 r) {
    u32 s = rd8(r) + rd8(r + 1) + rd8(r + 2) + rd8(r + 4) + rd8(r + 5) + rd8(r + 3) + rd8(r + 6);
    s += (u32)(s32)rds16(r + 10) + (u32)(s32)rds16(r + 12) + (u32)(s32)rds16(r + 14) + rd16(r + 16);
    return s;
}

/* 0x8006B25C : remet à zéro un enregistrement ; les valeurs en +10 et +12 sont divisées par 3 */
static void free_8006A1EC(u32 r) {
    wr16(r + 10, (u16)(rds16(r + 10) / 3));
    wr16(r + 12, (u16)(rds16(r + 12) / 3));
    wr16(r + 14, 0);
    wr8(r + 4 + (rd8(r + 5) != 0), 0);
    wr8(r + 3, 0); wr8(r + 6, 0); wr8(r + 7, 0); wr8(r + 1, 0); wr8(r + 8, 0); wr8(r + 2, 0);
    wr16(r + 32, 0); wr16(r + 34, 0);
    wr16(r + 28, 0xFFFF); wr16(r + 30, 0xFFFF);
    wr16(r + 38, 0);
}

static void free_resetRecord_(void)       { free_resetRecord(); }
static void free_ringInit_(void)          { free_ringInit(A0, A1, A2); }
static void free_80063780_(void)          { SP -= 32; free_80063780(A0); SP += 32; }
static void free_checksum_(void)          { V0 = free_checksum(A0); }
static void free_8006A1EC_(void)          { free_8006A1EC(A0); }
#define OBJ_SPAWN       0x80095570u   /* pose les objets d'une entrée ; renvoie la suite de la liste */
#define OBJ_DESPAWN     0x80095FECu   /* retire les objets d'une entrée */

/* appelle OBJ_SPAWN / OBJ_DESPAWN (6 arguments : les deux derniers sur la pile) */
static u32 obj_call(u32 fn, u32 index, u32 list, u32 m, u32 mode) {
    wr32(SP + 16, rd32(m + 12));                /* dans le cadre de l'appelante */
    wr32(SP + 20, mode);
    return CALL4(fn, index, list, m, rd32(m + 432));
}

/* 0x800653A8 : réserve le premier objet libre de la réserve pour owner ; il doit être le seul libre (sinon
 * drapeau 0x10 + nombre de libres << 16 dans RACE_FLAGS), et s'il n'y en a aucun, drapeau 2 ; renvoie l'objet ou 0 */
static u32 free_poolAlloc(u32 pool, u32 owner, u32 a, u32 b) {
    s32 n = rds32(pool + 4);
    u32 base = rd32(pool);
    s32 i = 0;
    while (i < n && rd32(rd32(base + 24 * i + 4) + 72) != 0) i++;
    if (i >= n) {
        wr32(RACE_FLAGS, rd32(RACE_FLAGS) | 2);
        return 0;
    }
    u32 obj = rd32(base + 24 * i + 4);
    wr32(obj + 72, owner);
    wr32(obj, 0);
    wr32(obj + 28, rd32(obj + 28) + a + b);
    u32 nfree = 1;
    for (i++; i < n; i++)
        if (rd32(rd32(base + 24 * i + 4) + 72) == 0) nfree++;
    if (nfree >= 2) {
        wr32(RACE_FLAGS, rd32(RACE_FLAGS) | 0x10 | nfree << 16);
        return 0;
    }
    return obj;
}

/* 0x800652E0 : pose les objets du segment seg, puis réserve un objet pour owner */
static void free_spawnSegment(u32 m, u32 owner, u32 seg, u32 a, u32 b) {
    u32 e = m + 4 * seg;
    u32 list = rd32(rd32(e + 28));
    s32 n = rds32(e + 436);
    u32 first = rd32(e + 840);
    for (s32 i = 0; i < n; i++) list = obj_call(OBJ_SPAWN, first + i, list, m, 0);
    u32 obj = CALL4(0x800653A8u, m, owner, a, b);
    wr32(m + 1264, obj);
    wr16(m + 1260, (u16)rd32(obj + 28));
}

/* 0x80066B6C : pose l'animation n° seg du bloc d'animation m (rider + 484) : modes 1, 2 : applique les pistes des
 * images suivantes (jusqu'à upto ; 0 : une seule), mode 3 : revient d'une image */
static void free_anim_set(u32 m, s32 seg, s32 mode, s32 upto) {
    u32 e = m + 4 * seg;
    s32 first = rds32(e + 840);
    s32 n = rds32(e + 436);
    s32 i = rds32(m + 1252) - first;
    u32 lists = rd32(e + 28);
    s32 res = 0;                                /* -1 : segment chargé en entier */
    if (seg > 0 && mode != 0) {
        if (seg != rds32(m + 1248)) i = (mode == 3) ? n : 0;
        s32 end = i + 1;
        if (mode == 1 || mode == 2) {
            if (mode == 2 && (i < 0 || i >= n)) i = 0;
            u32 list = rd32(lists + 4 * i);
            if (i >= 0 && i < n) {
                if (upto == 0) end = i + 1;
                if (upto > 0) { if (end < upto) end = upto; }
                else if (n < end) end = n;
                for (; i < end; i++) list = obj_call(OBJ_SPAWN, first + i, list, m, 2);
            }
            res = (i >= 0 && i < n) ? -1 : -2;
        } else if (mode == 3) {
            i--;
            u32 list = rd32(lists + 4 * i);
            if (i >= 0 && i < n) obj_call(OBJ_DESPAWN, first + i, list, m, 2);
            res = (i >= 2 && i < n) ? -1 : -2;
        }
        wr32(m + 1252, i + first);
    }
    wr32(rd32(m + 1264) + 28, (u32)(s32)rds16(m + 1260));
    wr32(m + 1256, mode ? (u32)mode : 1);
    wr32(m + 1244, res == -1 ? (u32)seg : (u32)-1);
}

static void free_poolAlloc_(void)         { V0 = free_poolAlloc(A0, A1, A2, A3); }
static void free_spawnSegment_(void)      { u32 b = game_arg(4); SP -= 64; free_spawnSegment(A0, A1, A2, A3, b); SP += 64; }
static void free_anim_set_(void)     { SP -= 64; free_anim_set(A0, (s32)A1, (s32)A2, (s32)A3); SP += 64; }

/* ------------------------------------------------------------------ textures en miroir */
#define FLIP_IMAGE8     0x80013A34u   /* retourne une image 8 bits de 2 x 4096 octets (lignes de 2048 octets ?) */
#define FLIP_IMAGE4     0x80013A90u   /* même chose pour une image 4 bits (quartets échangés) */
#define MIRROR_RECTS    0x80096D90u   /* 4 RECT (8 octets) : textures 8 bits A, B, puis 4 bits A, B */

/* retourne une texture de la mémoire vidéo : copie en RAM, retournement, renvoi */
static void mirror_rect(u32 rect, u32 buf, u32 flip) {
    CALL2(STORE_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    CALL1(flip, buf);
    CALL2(LOAD_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
}

/* 0x8006679C : retourne en miroir les textures du décor (piste en miroir) ; a == -1 : groupe A, b == -1 : groupe B */
static void free_mirrorTextures(s32 a, s32 b) {
    SP -= 8272;
    u32 rects = SP + 16, buf = SP + 48;          /* 4 RECT copiés sur la pile, puis 8 Ko de tampon */
    for (int k = 0; k < 32; k++) wr8(rects + k, rd8(MIRROR_RECTS + k));
    if (a == -1) { mirror_rect(rects, buf, FLIP_IMAGE8); mirror_rect(rects + 16, buf, FLIP_IMAGE4); }
    if (b == -1) { mirror_rect(rects + 8, buf, FLIP_IMAGE8); mirror_rect(rects + 24, buf, FLIP_IMAGE4); }
    SP += 8272;
}
static void free_mirrorTextures_(void) { free_mirrorTextures((s32)A0, (s32)A1); }
#define SET_ROT_MATRIX  0x800201ACu   /* libgte SetRotMatrix(m) */
#define ROT_TRANS_PERS4 0x8002053Cu   /* libgte RotTransPers4(v0..v3, sxy0..sxy3, p, flag) : renvoie otz */
#define PUSH_MATRIX     0x8001FEACu
#define POP_MATRIX      0x8001FF4Cu
#define SET_POLY_FT4    0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define GET_CLUT        0x80028BDCu   /* libgpu GetClut(x, y) */
#define GET_TPAGE       0x80028B0Cu   /* libgpu GetTPage(tp, abr, x, y) */
#define DISTANCE2D      0x800939DCu   /* sqrt(dx² + dz²), arrondie */
#define DRAW_SPEED      0x80077BBCu   /* affiche la vitesse (table d'ordre, valeur, position, …) */
#define DRAW_SPEED_UNIT 0x80076D20u   /* affiche l'unité de la vitesse */
#define GS_WSMATRIX     0x80059220u   /* MATRIX (exe) : monde -> écran courante (GsWSMATRIX) */
#define KEYMAP          0x8009E1F4u   /* u16[] : masque de boutons de chaque commande du rider */
#define SHADOW_PRIM     0x800A2DB8u   /* POLY_FT4 modèle de l'ombre des riders (40 octets) */
#define SHADOW_TEXT     0x800A2DE0u   /* texte du chrono (9 octets) */
#define SHADOW_FLAG     0x800A2DF0u
#define S_TIME_BLANK    0x80096E54u   /* chrono vide (tirets) */
#define SHADOW_V3       0x80096E60u   /* 4e sommet de l'ombre (SVECTOR, données de l'overlay) */

static u32 keymask(u32 cmd, u32 held, u32 shift) { return held & (u32)rd16(KEYMAP + cmd) << (shift & 31); }

/* 0x8006B7FC : bascule d'une commande analogique (b : +0 durée, +4 valeur, +8 s16 état, +10 s16) ; plus / minus :
 * boutons de chaque sens ; active : commandes lues. Renvoie la valeur (augmentée de moitié à la relâche d'un coup) */
static s32 free_axisLatch(u32 b, s32 val, u32 plus, u32 minus, u32 active) {
    if (active) {
        s16 st = rds16(b + 8);
        if (st == 0) {
            if ((val > 0 && plus == 0) || (val < 0 && minus == 0)) { wr32(b, 25); wr32(b + 4, (u32)val); }
            s32 v = rds32(b + 4);
            if ((v > 0 && minus != 0) || (v < 0 && plus != 0)) wr16(b + 8, 0xFFFF);
            st = rds16(b + 8);
        }
        if (st != 0) {
            s32 v = rds32(b + 4);
            wr16(b + 8, ((v > 0 && plus != 0) || (v < 0 && minus != 0)) ? 0xFFFE : 0xFFFF);
        }
    } else if (rds32(b) > 0 && rds16(b + 8) == -2) {
        s32 v = rds32(b + 4);
        wr16(b + 10, 0xFFFF);
        val = v + v / 2;
    }
    s32 t = rds32(b);
    t = t > 0 ? t - 1 : 0;
    wr32(b, (u32)t);
    if (!active || t == 0) { wr32(b, 0); wr16(b + 8, 0); wr32(b + 4, 0); }
    return val;
}

static s32 axis_latch(u32 b, u32 val, u32 plus, u32 minus, u32 active) {
    wr32(SP + 16, active);                          /* dans le cadre de l'appelante */
    return (s32)CALL4(0x8006B7FCu, b, val, plus, minus);
}
static s32 iabs(s32 x) { return x < 0 ? (s32)(0u - (u32)x) : x; }

/* 0x8006B5B4 : commandes analogiques du rider (joueur n : boutons décalés de 16 n) passées par les bascules ; garde
 * la plus forte des deux valeurs de chaque axe */
static void free_riderAxes(u32 r, u32 n) {
    u32 ax = r + 1844, held = rd32(r + 40), sh = n << 4;
    u32 active = rds16(r + 62) == 0 ? keymask(10, held, sh) : 0;
    s32 a0 = axis_latch(r + 1908, rd32(ax + 20), keymask(6, held, sh), keymask(4, held, sh), active);
    s32 b0 = axis_latch(r + 1932, rd32(ax + 16), keymask(0, held, sh), keymask(2, held, sh), active);
    u32 x = rd32(ax + 20), y = rd32(ax + 16);
    if (active) {                                   /* seulement si de sens opposé à la 1re bascule */
        x &= (u32)((s32)(rd32(r + 1908 + 4) * x) >> 31);
        y &= (u32)((s32)(rd32(r + 1932 + 4) * y) >> 31);
    }
    s32 a1 = axis_latch(r + 1920, x, keymask(6, held, sh), keymask(4, held, sh), active);
    s32 b1 = axis_latch(r + 1944, y, keymask(0, held, sh), keymask(2, held, sh), active);
    wr32(ax + 20, (u32)(iabs(a0) < iabs(a1) ? a1 : a0));
    wr32(ax + 16, (u32)(iabs(b0) < iabs(b1) ? b1 : b0));
}

/* 0x8006B964 : prépare la primitive de l'ombre (texture 48 x 48 en u 96, page x 384 y 256, semi-transparente) et le
 * texte vide du chrono */
static void free_initShadowPrim(u32 flag) {
    wr32(SHADOW_FLAG, flag ? (u32)-1 : 0);
    for (int k = 0; k < 9; k++) wr8(SHADOW_TEXT + k, rd8(S_TIME_BLANK + k));
    wr32(0x800A3FB4u, 0);
    wr8(SHADOW_TEXT + 4, 34);                       /* guillemet : séparateur des secondes */
    CALL1(SET_POLY_FT4, SHADOW_PRIM);
    wr8(SHADOW_PRIM + 4, 128); wr8(SHADOW_PRIM + 5, 128); wr8(SHADOW_PRIM + 6, 128);
    wr16(SHADOW_PRIM + 14, (u16)CALL2(GET_CLUT, 816, 464));
    wr16(SHADOW_PRIM + 22, (u16)CALL4(GET_TPAGE, 0, 2, 384, 256));
    u32 u = 4 * 24;
    wr8(SHADOW_PRIM + 13, 0); wr8(SHADOW_PRIM + 21, 0); wr8(SHADOW_PRIM + 29, 47); wr8(SHADOW_PRIM + 37, 47);
    wr8(SHADOW_PRIM + 12, u); wr8(SHADOW_PRIM + 20, u + 47); wr8(SHADOW_PRIM + 28, u); wr8(SHADOW_PRIM + 36, u + 47);
}

/* 0x8006BAA8 : vitesse du rider (distance parcourue depuis l'image précédente) ; l'affiche si show (en km/h :
 * d x 90000 / 170500 x 100 / 110) ; renvoie la distance */
static u32 free_riderSpeed(u32 scr, u32 r, u32 show, u32 pos1, u32 pos2) {
    s32 dx = (s16)(rd32(r + 132) - rd32(r + 220));
    s32 dz = (s16)(rd32(r + 140) - rd32(r + 228));
    u32 ot = rd32(scr + 4);
    u32 d = CALL3(DISTANCE2D, (u32)dx, (u32)dz, ot);
    s32 v = (s32)(d * 90000u) / 170500;
    v = (s32)((u32)v * 100u) / 110;
    if (show) {
        CALL4(DRAW_SPEED, ot + 16, (u32)v, pos1 + 96, pos2 + 96);
        CALL3(DRAW_SPEED_UNIT, ot + 16, pos1 + 120, pos2 + 96);
    }
    return d;
}

/* 0x8006BD10 : dessine l'ombre du rider (carré de 192 de côté sous lui, au niveau du sol) */
static void free_drawShadow(u32 scr, u32 r, u32 shift) {
    s32 track = rds32(r + 328);
    SP -= 120;
    u32 v = SP + 40;                                /* 4 SVECTOR, puis p (SP + 72) et flag (SP + 76) */
    for (int k = 0; k < 24; k++) wr8(v + k, 0);
    wr16(v + 0, 96);         wr16(v + 4, 96);
    wr16(v + 8, 96);         wr16(v + 12, (u16)-96);
    wr16(v + 16, (u16)-96);  wr16(v + 20, 96);
    for (int k = 0; k < 8; k++) wr8(v + 24 + k, rd8(SHADOW_V3 + k));
    CALL0(PUSH_MATRIX);
    CALL1(SET_ROT_MATRIX, GS_WSMATRIX);
    u32 p = rd32(GS_PACKET_P);
    for (int k = 0; k < 40; k += 4) wr32(p + k, rd32(SHADOW_PRIM + k));
    u32 ground;
    if (rds16(r + 150) == 0) ground = rd32(r + 136);
    else if (track == -1) ground = rd32(r + 380);
    else ground = rd32(r + 204);
    u16 y = (u16)(ground - rd32(r + 136));
    for (int k = 0; k < 4; k++) wr16(v + 8 * k + 2, y);
    wr32(SP + 16, p + 8); wr32(SP + 20, p + 16); wr32(SP + 24, p + 24); wr32(SP + 28, p + 32);
    wr32(SP + 32, SP + 72); wr32(SP + 36, SP + 76);
    u32 otz = CALL4(ROT_TRANS_PERS4, v, v + 8, v + 16, v + 24);
    if (rds32(SP + 76) >= 0) {
        u32 off = (u32)((s32)otz >> (shift & 31)) << 2;
        wr8(p + 7, rd8(p + 7) | 2);                 /* semi-transparente */
        u32 ent = rd32(scr + 4) + off;
        wr32(p, (rd32(p) & 0xFF000000) | (rd32(ent) & 0x00FFFFFF));
        ent = rd32(scr + 4) + off;
        wr32(ent, (rd32(ent) & 0xFF000000) | (p & 0x00FFFFFF));
        p += 40;
    }
    wr32(GS_PACKET_P, p);
    CALL0(POP_MATRIX);
    SP += 120;
}
static void free_axisLatch_(void)       { V0 = (u32)free_axisLatch(A0, (s32)A1, A2, A3, game_arg(4)); }
static void free_riderAxes_(void)       { SP -= 80; free_riderAxes(A0, A1); SP += 80; }
static void free_initShadowPrim_(void)  { SP -= 24; free_initShadowPrim(A0); SP += 24; }
static void free_riderSpeed_(void)      { u32 p2 = game_arg(4); SP -= 48; V0 = free_riderSpeed(A0, A1, A2, A3, p2); SP += 48; }
static void free_drawShadow_(void)      { free_drawShadow(A0, A1, A2); }

/* ------------------------------------------------------------------ piste : segments et hauteur du sol
 * Segments de la piste : TRACK_SEGS, 56 octets chacun : +0/+4/+8 origine x/y/z, +12/+14/+16 s16 segments voisins
 * (-1 : aucun), +32 et +44 pointeurs vers des sous-découpages (+8 : table).
 * Sonde (p) : +4..+16 position cherchée, +20 s16 segment trouvé (-1 : aucun), +22 s16, +28 triangle du sol (4 coins
 * de 8 octets : x, y, z s16, le 4e = le 1er), +60 normale du plan (nx, ny, nz), +76 hauteur trouvée, +84 s16. */
#define TRACK_SEGS      0x800A3D78u   /* pointeur : segments de la piste (56 octets) ; FREE_COURSE_OBJS dans free_*.c */
#define SEG_SUBDIV      0x8006F08Cu   /* cherche dans le sous-découpage d'un segment (renvoie hauteur << 16 | n) */

/* 0x8006ED88 : hauteur du sol sous la position pos dans le segment seg ; si le triangle déjà en mémoire dans la
 * sonde contient le point, par son plan, sinon par le sous-découpage du segment (sub : choisit lequel) */
static u32 free_groundHeight(u32 pos, s32 seg, u32 p, u32 sub) {
    SP -= 104;
    u32 edge = SP + 16, pt = SP + 32, res = SP + 48, copy = SP + 64, d = SP + 80;
    for (int k = 0; k < 16; k += 4) wr32(copy + k, rd32(pos + k));
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    u32 corners = p + 28;
    u32 table = sub ? rd32(s + 44) : rd32(s + 32);
    sub = (sub && !table) ? 0 : rd32(table + 8);
    wr16(d + 0, (u16)(rd32(copy + 0) - rd32(s + 0)));
    wr16(d + 2, (u16)(rd32(copy + 4) - rd32(s + 4)));
    wr16(d + 4, (u16)(rd32(copy + 8) - rd32(s + 8)));
    int inside = 0;
    if (seg == rds16(p + 20)) {
        for (int k = 0; k < 8; k++) wr8(corners + 24 + k, rd8(corners + k));   /* ferme le triangle */
        wr32(edge + 4, 0);
        wr32(pt + 4, 0);
        int zeros = 3, i;
        for (i = 0; i < 3; i++) {                   /* côté du point par rapport à chaque arête (produit vectoriel) */
            u32 c = corners + 8 * i;
            wr32(edge + 0, (u32)(rds16(c + 8) - rds16(c)));
            wr32(edge + 8, (u32)(rds16(c + 12) - rds16(c + 4)));
            wr32(pt + 0, (u32)(rds16(d + 0) - rds16(c)));
            wr32(pt + 8, (u32)(rds16(d + 4) - rds16(c + 4)));
            gte_write_ctrl(0, rd32(edge + 0));
            gte_write_ctrl(2, rd32(edge + 4));
            gte_write_ctrl(4, rd32(edge + 8));
            gte_load(11, pt + 8); gte_load(9, pt + 0); gte_load(10, pt + 4);
            gte_command(0x4B70000C);                /* OP : produit vectoriel */
            wr32(res + 0, gte_read_data(25)); wr32(res + 4, gte_read_data(26)); wr32(res + 8, gte_read_data(27));
            s32 side = rds32(res + 4);
            if (side < 0) break;
            if (side == 0 && --zeros == 0) break;
        }
        inside = i >= 3;
    }
    u32 h;
    if (inside) {                                   /* plan du triangle : n . (c - point) / ny */
        u32 nx = rd32(p + 60), ny = rd32(p + 64), nz = rd32(p + 68);
        s32 div = ny ? (s32)ny : 1;
        s32 num = (s32)(nx * (u32)(rds16(corners) - rds16(d + 0)) + (u32)div * (u32)(s32)rds16(corners + 2)
                        + nz * (u32)(rds16(corners + 4) - rds16(d + 4)));
        s32 q = div == -1 ? (s32)(0u - (u32)num) : num / div;
        h = (u32)q + rd32(s + 4);
    } else {
        u32 r;
        if (sub) {
            r = CALL3(SEG_SUBDIV, sub, d, p);
            if ((s16)r < 0) seg = -1;
        } else { r = 0xFFFF; seg = -1; }
        wr32(p + 84, (u32)(s32)(s16)r);
        h = (u32)((s32)r >> 16) + rd32(s + 4);
    }
    wr16(p + 20, (u16)seg);
    for (int k = 0; k < 16; k += 4) wr32(p + 4 + k, rd32(copy + k));
    wr32(p + 76, h);
    SP += 104;
    return h;
}

/* 0x800706F0 : hauteur du sol sous pos, dans le segment seg ou, à défaut, dans ses voisins */
static u32 free_groundProbe(u32 pos, s32 seg, u32 p, u32 sub) {
    SP -= 56;
    u32 copy = SP + 16;
    for (int k = 0; k < 16; k += 4) wr32(copy + k, rd32(pos + k));
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    u32 h = CALL4(0x8006ED88u, copy, (u32)seg, p, sub);
    if (rds16(p + 20) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * (2 - k));
            if (nb < 0) continue;
            h = CALL4(0x8006ED88u, copy, (u32)nb, p, sub);
            if (rds16(p + 20) >= 0) break;
        }
    }
    SP += 56;
    return h;
}

/* 0x80070604 : cherche le segment de la piste sous l'objet o (o +132 position, +148 s16 segment supposé) ; le note
 * (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) ; renvoie -1 si trouvé, 0 sinon */
static u32 free_findSegment(u32 o) {
    SP -= 112;
    u32 p = SP + 16;                                /* sonde sur la pile du jeu */
    wr32(p + 8, 2048);
    wr16(p + 20, 0xFFFF);
    wr32(p + 0, 0); wr32(p + 4, 0); wr32(p + 12, 0);
    wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
    CALL4(0x800706F0u, o + 132, (u32)(s32)rds16(o + 148), p, 0);
    s32 seg = rds16(p + 20);
    u32 r = 0;
    if (seg >= 0) {
        wr16(o + 60, (u16)seg);
        u32 s = rd32(TRACK_SEGS) + 56 * seg;
        wr32(o, s);
        wr16(o + 20, rd16(rd32(o) + 12));
        wr16(o + 22, rd16(rd32(o) + 14));
        wr16(o + 24, rd16(rd32(o) + 16));
        wr32(o + 4, rd32(rd32(o) + 0));
        wr32(o + 8, rd32(rd32(o) + 4));
        wr32(o + 12, rd32(rd32(o) + 8));
        r = (u32)-1;
    }
    SP += 112;
    return r;
}

/* ------------------------------------------------------------------ noms des figures */
#define STRCAT          0x80044CB0u
#define STRCPY          0x80044CE0u
#define STRLEN          0x80044CF0u
#define SPRINTF         0x80044D60u
#define TRICK_NAMES     0x80098944u   /* pointeurs vers les noms des figures */
#define SPIN_NAMES      0x80098978u   /* pointeurs vers les noms des rotations (sens, avant / arrière) */
#define S_FAKIE_TO      0x80097008u   /* "Fakie to " */
#define S_BACKSIDE      0x80097014u   /* "BackSide " */
#define S_DEG           0x80097020u   /* "%d " */
#define S_TO            0x80097024u   /* " to " */

/* 0x8006C9B4 : écrit le nom de la figure t dans out (rotation : « Fakie to », « BackSide », sens, degrés ; sinon
 * figure ou enchaînement « A to B ») sans espaces à la fin ; renvoie sa longueur */
static u32 free_trickName(u32 t, u32 out, u32 grab) {
    SP -= 48;
    u32 buf = SP + 16;
    wr8(out, 0);
    if (grab == 0) {
        if (rd8(t + 1) && (rd32(t + 32) != 0 || rds16(t + 28) >= 0))
            for (int k = 0; k < 10; k++) wr8(out + k, rd8(S_FAKIE_TO + k));
        if (rd8(t + 2)) CALL2(STRCAT, out, S_BACKSIDE);
        s32 spin = rds16(t + 34);
        if (spin != 0) {
            u32 k = (u32)spin >> 31;
            if (rds16(t + 32) != 0) { k += 2; if (rds16(t + 36) != 0) k += 2; }
            CALL2(STRCAT, out, rd32(SPIN_NAMES + 4 * k));
        }
        s32 deg = rds16(t + 32);
        if (deg != 0) {
            if (deg < 0) deg = -deg;
            CALL3(SPRINTF, buf, S_DEG, (u32)(deg * 180));
            CALL2(STRCAT, out, buf);
        }
    } else {
        s32 a = rds16(t + 28);
        if (a >= 0) CALL2(STRCPY, out, rd32(TRICK_NAMES + 4 * a));
        s32 b = rds16(t + 30);
        if (b >= 0) {
            CALL2(STRCAT, out, S_TO);
            CALL2(STRCAT, out, rd32(TRICK_NAMES + 4 * b));
        }
    }
    u32 n = CALL1(STRLEN, out);
    while (n != 0 && rd8(out + n - 1) == ' ') { wr8(out + n - 1, 0); n--; }
    SP += 48;
    return n;
}

static void free_groundHeight_(void) { V0 = free_groundHeight(A0, (s32)A1, A2, A3); }
static void free_groundProbe_(void)  { V0 = free_groundProbe(A0, (s32)A1, A2, A3); }
static void free_findSegment_(void)  { V0 = free_findSegment(A0); }
static void free_trickName_(void)    { V0 = free_trickName(A0, A1, A2); }

/* ------------------------------------------------------------------ piste : plan du sol, pente, contact */
#define RSIN            0x8001F6ACu   /* libgte rsin(angle) (4096 = 1) */
#define RCOS            0x8001F778u   /* libgte rcos(angle) */
#define RATAN2          0x80025630u   /* libgte ratan2(y, x) */
#define GROUND_MARGIN   0x800A2DF8u   /* s32 : marge de hauteur sous le sol */

/* division du R3000 (div) : quotient, sans planter sur les cas que le code d'origine laisse au processeur */
static s32 mips_div(s32 a, s32 b) {
    if (b == 0) return a >= 0 ? -1 : 1;
    if (b == -1) return (s32)(0u - (u32)a);
    return a / b;
}

/* hauteur du plan de la sonde au point (x, z) relatif à l'origine du segment (n : normale ; ny nul compté 1) */
static s32 plane_height(u32 p, s32 x, s32 z, s32 ny) {
    u32 num = rd32(p + 60) * (u32)(rds16(p + 28) - x) + (u32)ny * (u32)(s32)rds16(p + 30)
            + rd32(p + 68) * (u32)(rds16(p + 32) - z);
    return mips_div((s32)num, ny);
}

/* 0x800707E4 : projette la position de la sonde p sur le plan de son triangle ; résultat (x, y, z) dans out */
static void free_projectOnGround(u32 p, u32 out) {
    SP -= 64;
    u32 v = SP + 16;
    u32 s = rd32(TRACK_SEGS) + 56 * rds16(p + 20);
    u32 nx = rd32(p + 60), ny = rd32(p + 64), nz = rd32(p + 68);
    for (int k = 0; k < 16; k += 4) wr32(v + k, 0);
    wr32(v + 0, nx); wr32(v + 4, ny); wr32(v + 8, nz);
    gte_load(9, v); gte_load(10, v + 4); gte_load(11, v + 8);
    gte_command(0x4AA00428);                        /* SQR : carrés des composantes */
    wr32(v + 0, gte_read_data(25)); wr32(v + 4, gte_read_data(26)); wr32(v + 8, gte_read_data(27));
    /* distance au plan (fois |n|) */
    u32 dist = nx * ((u32)(s32)rds16(p + 28) - (rd32(p + 4) - rd32(s + 0)))
             + ny * ((u32)(s32)rds16(p + 30) - (rd32(p + 8) - rd32(s + 4)))
             + nz * ((u32)(s32)rds16(p + 32) - (rd32(p + 12) - rd32(s + 8)));
    u32 n2 = rd32(v + 0) + rd32(v + 4) + rd32(v + 8);
    s32 ad = (s32)dist < 0 ? (s32)(0u - dist) : (s32)dist;
    int sh = n2 < 16 ? 0 : (ad < 4097 || n2 < 4097) ? 4 : 8;   /* évite les débordements */
    s32 d = (s32)dist >> sh;
    s32 q = (s32)(n2 >> sh);
    s32 ox = mips_div((s32)(nx * (u32)d), q);
    s32 oy = mips_div((s32)(ny * (u32)d), q);
    s32 oz = mips_div((s32)(nz * (u32)d), q);
    wr32(out + 0, rd32(p + 4) + (u32)ox);
    wr32(out + 4, rd32(p + 8) + (u32)oy);
    wr32(out + 8, rd32(p + 12) + (u32)oz);
    SP += 64;
}

/* 0x80070E4C : pente du sol dans la direction angle (sonde p) : angle entre la hauteur ici et 256 unités plus loin */
static u32 free_slopeAngle(u32 p, u32 angle) {
    SP -= 64;
    u32 a = SP + 24, b = SP + 16;
    u32 s = rd32(TRACK_SEGS) + 56 * rds16(p + 20);
    s32 ny = rds32(p + 64);
    for (int k = 0; k < 8; k++) wr8(a + k, 0);
    wr16(a + 2, 0);
    wr16(a + 0, (u16)(rd32(p + 4) - rd32(s + 0)));
    wr16(a + 4, (u16)(rd32(p + 12) - rd32(s + 8)));
    for (int k = 0; k < 8; k++) wr8(b + k, rd8(a + k));
    if (ny == 0) ny = 1;
    s32 h0 = plane_height(p, rds16(b + 0), rds16(b + 4), ny);
    s32 ang = (s16)angle;
    u32 sn = CALL1(RSIN, (u32)ang);
    wr16(b + 0, (u16)(rd16(b + 0) - (u32)((s32)(sn << 8) >> 12)));
    u32 cs = CALL1(RCOS, (u32)ang);
    wr16(b + 4, (u16)(rd16(b + 4) - (u32)((s32)(cs << 8) >> 12)));
    s32 h1 = plane_height(p, rds16(b + 0), rds16(b + 4), ny);
    u32 r = CALL2(RATAN2, (u32)(h1 - h0), 256);
    SP += 64;
    return (u32)((s32)(r << 20) >> 20);
}

static void free_projectOnGround_(void) { free_projectOnGround(A0, A1); }
static void free_slopeAngle_(void)      { V0 = free_slopeAngle(A0, A1); }

/* ------------------------------------------------------------------ riders : caractéristiques, placement */
#define RIDER_STATS     0x800988B0u   /* 10 octets par rider : 3 notes (selon la classe), 3 notes, 3 notes, s8 */

/* 0x80066DAC : caractéristiques de conduite du rider (r +0 : numéro du rider) pour la classe mode (1, 2..3, autre) :
 * vitesses par paliers (+4..+32), constantes (+36, +40, +48, +56), accélérations (+44, +52), virage (+60), +64,
 * +76 classe (0, 1, 2) ; renvoie mode */
static u32 free_riderStats(u32 r, s32 mode) {
    u32 t = RIDER_STATS + 10 * rd32(r);
    int cls = mode == 1 ? 1 : (mode >= 2 && mode < 4) ? 2 : 0;
    int idx = mode == 1 ? 2 : cls == 2 ? 1 : 0;     /* note choisie dans chaque groupe de 3 */
    s32 turn = rd8(t + 6 + idx);                    /* virage */
    s32 grip = rd8(t + 3 + idx);                    /* accélération */
    s32 speed = rd8(t + 0 + idx);                   /* vitesse maximale */
    wr32(r + 60, (u32)((turn << 12) / 360));
    s32 vmax = speed * 40960 / 36 * 11 / 17;
    vmax = vmax * 110 / 100;
    s32 acc1 = (grip + 4) * 61440 / 324000 * 30;
    s32 acc2 = grip * 102400 / 324000 * 30;
    wr32(r + 36, 0xC94E);
    wr32(r + 40, 29448);
    wr32(r + 48, 0x10000);
    wr32(r + 56, 4);
    wr32(r + 16, (u32)(vmax / 2));
    wr32(r + 32, (u32)vmax);
    wr32(r + 44, (u32)(acc1 / 25));
    wr32(r + 52, (u32)(acc2 / 25));
    wr32(r + 4, (u32)(vmax / 12));
    wr32(r + 8, (u32)(vmax / 6));
    wr32(r + 12, (u32)(vmax / 3));
    wr32(r + 20, (u32)(vmax * 2 / 3));
    wr32(r + 24, (u32)(vmax * 5 / 6));
    wr32(r + 28, (u32)(vmax * 11 / 12));
    wr32(r + 76, (u32)cls);
    wr32(r + 64, (u32)(s32)rds8(t + 9));
    return (u32)mode;
}

/* 0x8006AB88 : pose l'objet o sur le sol, au point (dx, dy, dz) relatif à l'origine du segment seg : sonde copiée
 * en o +40 (88 octets, hauteur du sol en +48), segment noté comme free_findSegment ; renvoie -1 si trouvé, 0 sinon */
static u32 free_placeInSegment(u32 o, s32 seg, s32 dx, s32 dy, s32 dz) {
    SP -= 168;
    u32 p = SP + 16, pos = SP + 104, tmp = SP + 120;
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    for (int k = 0; k < 16; k += 4) wr32(tmp + k, 0);
    wr32(tmp + 0, rd32(s + 0) + (u32)(s32)(s16)dx);
    wr32(tmp + 4, rd32(s + 4) + (u32)(s32)(s16)dy);
    wr32(tmp + 8, rd32(s + 8) + (u32)(s32)(s16)dz);
    for (int k = 0; k < 16; k += 4) wr32(pos + k, rd32(tmp + k));
    wr32(p + 8, 2048);
    wr16(p + 20, 0xFFFF);
    wr32(p + 0, 0); wr32(p + 4, 0); wr32(p + 12, 0);
    wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
    u32 h = CALL4(0x800706F0u, pos, (u32)seg, p, 0);
    u32 r = 0;
    if (rds16(p + 20) >= 0) {
        u32 q = o + 40;
        for (int k = 0; k < 88; k += 4) wr32(q + k, rd32(p + k));
        wr16(o + 60, rd16(q + 20));
        u32 sg = rd32(TRACK_SEGS) + 56 * rds16(q + 20);
        wr32(o, sg);
        wr16(o + 20, rd16(rd32(o) + 12));
        wr16(o + 22, rd16(rd32(o) + 14));
        wr16(o + 24, rd16(rd32(o) + 16));
        wr32(o + 4, rd32(rd32(o) + 0));
        wr32(o + 8, rd32(rd32(o) + 4));
        wr32(o + 12, rd32(rd32(o) + 8));
        r = (u32)-1;
        wr32(q + 8, h);
        wr16(q + 22, 0);
    }
    SP += 168;
    return r;
}

static void free_riderStats_(void)      { V0 = free_riderStats(A0, (s32)A1); }
static void free_placeInSegment_(void)  { V0 = free_placeInSegment(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }

/* ------------------------------------------------------------------ préparation de la piste : éléments, lumières */
#define SPECIAL_NLISTS  0x800A2DFCu   /* s32 : nombre de listes d'éléments particuliers de la piste (0..2) */
#define SPECIAL_LISTS   0x800A2E00u   /* 2 pointeurs : listes d'éléments de 20 octets (+4 : x) */
#define SPECIAL_COUNTS  0x800A2E08u   /* 2 x s32 : nombre d'éléments de chaque liste */
#define GS_SET_FLAT_LIGHT 0x8002EF40u /* libgs GsSetFlatLight(id, GsF_LIGHT *) */
#define GS_SET_AMBIENT  0x8002F710u   /* libgs GsSetAmbient(r, g, b) */
#define GS_SET_LIGHT_MODE 0x8002F504u /* libgs GsSetLightMode(mode) */
#define GS_SET_FOG_PARAM 0x8002F590u  /* libgs GsSetFogParam(GsFOGPARAM *) */
#define SCENE_LIGHTS    0x80096700u   /* 16 x 12 octets : couleurs des 3 lumières (r, g, b, ambiante) par décor */
#define LIGHTS          0x800A3F68u   /* 3 GsF_LIGHT de 16 octets (vx, vy, vz, r, g, b) */
#define FOG_ON          0x800A4190u   /* s32 : brouillard (décor 6) */

/* 0x8006D458 : éléments particuliers de la piste course (pistes 3, 5, 9, 15) et marge sous le sol ; en miroir
 * (mirror == -1), leurs x sont inversés */
static void free_setupCourseSpecials(s32 course, s32 mirror) {
    wr32(GROUND_MARGIN, (course == 0 || course == 9 || course == 15) ? 32767 : 512);
    switch (course) {
    case 3:
        wr32(SPECIAL_LISTS, 0x80098994u);
        wr32(SPECIAL_COUNTS, 2); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 5:
        wr32(SPECIAL_LISTS, 0x800989BCu); wr32(SPECIAL_LISTS + 4, 0x80098A20u);
        wr32(SPECIAL_COUNTS + 4, 6); wr32(SPECIAL_COUNTS, (u32)course); wr32(SPECIAL_NLISTS, 2);
        break;
    case 9:
        wr32(SPECIAL_LISTS, 0x80098A98u);
        wr32(SPECIAL_COUNTS, 3); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 15:
        wr32(SPECIAL_LISTS, 0x80098AD4u); wr32(SPECIAL_LISTS + 4, 0x80098B24u);
        wr32(SPECIAL_COUNTS, 4); wr32(SPECIAL_COUNTS + 4, 2); wr32(SPECIAL_NLISTS, 2);
        break;
    default:
        wr32(SPECIAL_COUNTS, 0); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 0);
        break;
    }
    if (mirror != -1) return;
    for (s32 l = 0; l < rds32(SPECIAL_NLISTS); l++)
        for (s32 i = 0; i < rds32(SPECIAL_COUNTS + 4 * l); i++) {
            u32 e = rd32(SPECIAL_LISTS + 4 * l) + 20 * i;
            wr32(e + 4, 0u - rd32(e + 4));
        }
}

/* pose une lumière plate : direction (x, y, z), couleur prise dans la table du décor */
static void set_light(int id, s32 x, s32 y, s32 z, u32 rgb) {
    u32 l = LIGHTS + 16 * id;
    wr32(l, (u32)x); wr32(l + 8, (u32)z); wr32(l + 4, (u32)y);
    wr8(l + 12, rd8(rgb)); wr8(l + 13, rd8(rgb + 1)); wr8(l + 14, rd8(rgb + 2));
    CALL2(GS_SET_FLAT_LIGHT, (u32)id, l);
}

/* 0x80063C60 : lumières du décor scene (3 lumières plates, ambiante) ; brouillard pour le décor 6 */
static void free_setupLights(s32 scene) {
    SP -= 248;
    u32 e = SCENE_LIGHTS + 12 * scene;              /* l'origine en copie la table sur sa pile */
    set_light(0, 0, 1, -1, e + 0);
    set_light(1, -2, 1, 1, e + 4);
    set_light(2, 1, 1, 1, e + 8);
    CALL3(GS_SET_AMBIENT, rd8(e + 3) | 0x400u, rd8(e + 7) | 0x400u, rd8(e + 11) | 0x400u);
    if (scene == 6) {
        wr32(FOG_ON, 1);
        CALL1(GS_SET_LIGHT_MODE, 1);
        u32 fog = SP + 16;                          /* GsFOGPARAM : dqa, dqb, couleur */
        wr16(fog, (u16)-7168);
        wr32(fog + 4, 0x0147AE14);
        wr8(fog + 8, 0); wr8(fog + 9, 0); wr8(fog + 10, 0);
        CALL1(GS_SET_FOG_PARAM, fog);
    } else {
        wr32(FOG_ON, 0);
        CALL1(GS_SET_LIGHT_MODE, 0);
    }
    SP += 248;
}

static void free_setupCourseSpecials_(void) { free_setupCourseSpecials((s32)A0, (s32)A1); }
static void free_setupLights_(void)         { free_setupLights((s32)A0); }
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4 0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define GS_INIT_COORD2  0x8002E628u   /* libgs GsInitCoordinate2(super, GsCOORDINATE2 *) */
#define FREE_COURSE     0x800A3FECu   /* pointeur : description de la course (+20 s16 : piste) */
#define MIRROR          0x800987B8u   /* s32 : -1 si la piste est en miroir (FREE_FX_PARAM dans free_*.c) */

/* 0x80063F28 : monte le décor de la piste : un repère (GsCOORDINATE2) par segment, à son origine ; objets du modèle
 * (GsDOBJ2) reliés à leur segment (6 numéros par segment, +32..+52) ; en miroir, éléments particuliers inversés */
static void free_buildTrackModel(u32 model, u32 segs, s32 n) {
    for (s32 i = 0; i < n; i++) {
        u32 sg = segs + 56 * i;
        CALL2(GS_INIT_COORD2, 0, rd32(SEG_BUF2) + 80 * i);
        u32 c = rd32(SEG_BUF2) + 80 * i;
        wr32(c + 24, rd32(sg + 0));
        wr32(c + 28, rd32(sg + 4));
        wr32(c + 0, 0);
        wr32(c + 32, rd32(sg + 8));
        wr32(sg + 24, rd32(sg + 24) + sg);
        wr32(sg + 28, rd32(sg + 28) + sg);
    }
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    u32 nobj = rd32(model + 8);
    for (u32 i = 0; i < nobj; i++)
        CALL3(GS_LINK_OBJECT4, model + 12 + 28 * i, rd32(SEG_BUF) + 16 * i, 0);
    if (n > 0) {
        u32 dobjs = rd32(SEG_BUF), coords = rd32(SEG_BUF2);
        for (s32 i = 0; i < n; i++) {
            u32 f = segs + 56 * i + 32;
            for (int k = 0; k < 6; k++) {
                u32 idx = rd32(f + 4 * k);
                u32 d = dobjs + (idx << 4) - 16;
                if (k == 0 || idx != 0) wr32(f + 4 * k, d);   /* le 1er est réécrit même nul */
                if (idx != 0) { wr32(d + 4, coords + 80 * i); wr32(d, 0); }
            }
        }
    }
    if (rds32(MIRROR) == -1) {
        CALL2(0x8006D458u, (u32)(s32)rds16(rd32(FREE_COURSE) + 20), (u32)-1);   /* free_setupCourseSpecials */
        CALL0(0x800758E4u);
        CALL1(0x80080AC8u, rd32(0x800A2D28u));
        u32 c = rd32(SEG_BUF2);
        for (s32 i = 0; i < n; i++, c += 80) {
            u32 sg = segs + 56 * i;
            wr32(c + 24, rd32(sg + 0));
            wr32(c + 28, rd32(sg + 4));
            wr32(c + 0, 0);
            wr32(c + 32, rd32(sg + 8));
        }
    } else CALL2(0x8006D458u, (u32)(s32)rds16(rd32(FREE_COURSE) + 20), 0);
}
static void free_buildTrackModel_(void) { SP -= 88; free_buildTrackModel(A0, A1, (s32)A2); SP += 88; }

/* ------------------------------------------------------------------ affichage de la course (chronos) */
#define HUD_SPRITE_A    0x800A3FB8u   /* s32 : numéro du premier sprite du tableau de bord */
#define HUD_GAUGES      0x800A3D90u   /* pointeur : jauges du tableau de bord (+4 n : par palier, +12, +48) */
#define HUD_TOTAL_TIME  0x80078AB4u   /* affiche un temps (écran, x, y, temps, couleur) */
#define HUD_MODE_LABEL  0x80076DDCu   /* affiche l'intitulé du mode */
#define HUD_TIME_BIG    0x800781C4u   /* affiche le temps courant en grand */
#define HUD_TIME_SMALL  0x80078944u   /* affiche un temps intermédiaire */
#define HUD_DRAW_TEXT   0x800942E4u   /* écrit un texte (table d'ordre, police, texte, x, y, …) */
#define HUD_GAUGE       0x80078ED0u
#define HUD_COUNTER     0x80077074u
#define SCORE_OF_COURSE 0x8005F960u   /* convertit le total des figures en score selon la piste */

/* somme des points (+20) de n figures de 52 octets */
static u32 tricks_total(u32 list, s32 n) {
    u32 s = 0;
    for (s32 k = 0; k < n; k++) s += rd32(list + 52 * k + 20);
    return s;
}

/* 0x8006CF34 : tableau de bord de la course : temps (times : n temps de passage cumulés), total des figures
 * (list, nlist), selon mode (0 : course ; 2, 3, 4 : épreuves à points) ; puis jauge et compteur */
static void free_drawRaceHud(u32 scr, u32 times, s32 n, u32 list) {
    s32 nlist = (s32)game_arg(4), x = (s32)game_arg(5), y = (s32)game_arg(6), mode = (s32)game_arg(7);
    u32 extra = game_arg(8);
    SP -= 104;
    s32 last = n < 4 ? n : 3;
    if (mode == 2 || mode == 3 || mode == 4) {
        u32 score;
        if (mode == 2) score = extra;
        else if (mode == 3) score = tricks_total(list, nlist);
        else score = CALL4(SCORE_OF_COURSE, (u32)(s32)rds16(rd32(FREE_COURSE) + 20), tricks_total(list, nlist),
                           rd32(times + 4 * last) - rd32(times), extra);
        wr32(SP + 16, (u32)-1);
        CALL4(HUD_TOTAL_TIME, scr, (u32)(x - 152 - 8), (u32)(y - 47), score);
        CALL4(HUD_MODE_LABEL, scr, (u32)(x - 152), (u32)(y - 60), (u32)mode);
    } else if (mode != -1 && mode != 1 && mode != 5) {
        CALL4(HUD_TIME_BIG, scr, (u32)(x - 118), (u32)(y - 100), rd32(times + 4 * last) - rd32(times));
        s32 tx = -124, ty = -87;
        for (int k = 0; k < 3; k++, times += 4, ty += 9) {
            if (k < last || n >= 4)
                CALL4(HUD_TIME_SMALL, scr, (u32)tx, (u32)ty, rd32(times + 4) - rd32(times));
            else {                                  /* passage pas encore atteint : chrono vide */
                wr32(SP + 16, (u32)ty);
                wr32(SP + 20, 0);
                CALL4(HUD_DRAW_TEXT, rd32(scr + 4) + 12, rd32(HUD_SPRITE_A), SHADOW_TEXT, (u32)tx);
            }
        }
        u32 score = tricks_total(list, nlist);
        wr32(SP + 16, 0);
        CALL4(HUD_TOTAL_TIME, scr, (u32)-152, (u32)-47, score);
        CALL4(HUD_MODE_LABEL, scr, (u32)-152, (u32)-47, (u32)mode);
    }
    if (mode != -1) {
        s32 g = last - 1;
        if (g < 0) g = 0;
        u32 gauges = rd32(HUD_GAUGES);
        wr32(SP + 16, rd32(gauges + 4 * g));
        wr32(SP + 20, rd32(gauges + 48));
        CALL4(HUD_GAUGE, scr, 84, (u32)-99, rd32(gauges + 12));
        CALL2(HUD_COUNTER, scr, (u32)n);
    }
    SP += 104;
}
static void free_drawRaceHud_(void) { free_drawRaceHud(A0, A1, (s32)A2, A3); }

const GameFn game_free_de_sbc1_b[] = {
    { 0x80063C18, 18, 0xA94F9D43, free_resetRecord_,       "free_resetRecord",       0,      18 },
    { 0x80063C60,146, 0x650F28D3, free_setupLights_,       "free_setupLights",       0,      961 },
    { 0x80063EA8, 10, 0xE774814C, free_ringInit_,          "free_ringInit",          0,      10 },
    { 0x80063ED0, 22, 0x3818D06E, free_80063780_,          "free_80063780",          0,      1143 },
    { 0x80063F28,203, 0x43D0F1E1, free_buildTrackModel_,   "free_buildTrackModel",   0,      47074 },
    { 0x800652E0, 50, 0x8DC14043, free_spawnSegment_,      "free_spawnSegment",      0,      33488 },
    { 0x800653A8, 69, 0x571698FB, free_poolAlloc_,         "free_poolAlloc",         OUT_V0, 266 },
    { 0x8006679C,118, 0x61463794, free_mirrorTextures_,    "free_mirrorTextures",    0,      69 },
    { 0x80066B6C,142, 0x4F01F503, free_anim_set_,     "free_anim_set",     0,      4187 },
    { 0x80066DAC,255, 0xD5DE63CA, free_riderStats_,        "free_riderStats",        OUT_V0, 171 },
    { 0x8006AB88,133, 0x287754E4, free_placeInSegment_,    "free_placeInSegment",    OUT_V0, 1547 },
    { 0x8006B25C, 36, 0xBE4022B1, free_8006A1EC_,          "free_8006A1EC",          0,      36 },
    { 0x8006B2EC, 22, 0xBB86174E, free_checksum_,          "free_checksum",          OUT_V0, 22 },
    { 0x8006B5B4,146, 0x3C4820D7, free_riderAxes_,         "free_riderAxes",         0,      271 },
    { 0x8006B7FC, 77, 0xE80F2E64, free_axisLatch_,         "free_axisLatch",         OUT_V0, 34 },
    { 0x8006B964, 81, 0x73DCB7E2, free_initShadowPrim_,    "free_initShadowPrim",    0,      136 },
    { 0x8006BAA8, 75, 0x9F9C3714, free_riderSpeed_,        "free_riderSpeed",        OUT_V0, 122 },
    { 0x8006BD10,156, 0x9EBFE73A, free_drawShadow_,        "free_drawShadow",        0,      429 },
    { 0x8006C9B4,128, 0x967580A3, free_trickName_,         "free_trickName",         OUT_V0, 286 },
    { 0x8006CF34,208, 0x164DA46F, free_drawRaceHud_,       "free_drawRaceHud",       0,       50 },
    { 0x8006D458,133, 0x3FA953F7, free_setupCourseSpecials_, "free_setupCourseSpecials", 0,    35 },
    { 0x8006ED88,193, 0x41AFCB2E, free_groundHeight_,      "free_groundHeight",      OUT_V0, 660 },
    { 0x80070604, 59, 0x12337428, free_findSegment_,       "free_findSegment",       OUT_V0, 1341 },
    { 0x800706F0, 61, 0x9BE03E81, free_groundProbe_,       "free_groundProbe",       OUT_V0, 1283 },
    { 0x800707E4,151, 0xDAAF2641, free_projectOnGround_,   "free_projectOnGround",   0,      224 },
    { 0x80070E4C,136, 0x0386EBF6, free_slopeAngle_,        "free_slopeAngle",        OUT_V0, 256 },
    { 0 } };
