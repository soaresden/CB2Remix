/* Généré par tools/copies.py depuis sbc1_b.c (overlay SBC1 -> HP) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay HP.BIN (la course : descente, riders, piste), fonctions de 0x8006296C à 0x80070190 environ.
 * Chargé à 0x8005AEA8 ; les adresses 0x8008xxxx/0x8009xxxx sont les données et variables de l'overlay. */
#include "../game.h"
#define DRAW_SYNC       0x800298B8u
#define LOAD_IMAGE      0x80029B7Cu
#define STORE_IMAGE     0x80029BE0u
#define HP_800601E0   0x8005FF48u

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define RACE_FLAGS      0x8009BC34u   /* u32 : drapeaux d'état de la course (bit 1, bit 4…) */
#define SEG_BUF         0x8009BC54u   /* tampon réservé : 16 octets par segment de piste */
#define SEG_BUF2        0x8009BE58u   /* tampon réservé : 80 octets par … */
#define REC_NAME        0x8009BE5Cu   /* pointeur vers le nom du fichier d'enregistrement (débogage) */
#define S_REC_FILE      0x80091DF4u   /* "d:\cb2data\record\rec_cb2.uep" */

/* 0x800632D0 : remet à zéro l'état de l'enregistrement (rejeu) de la course */
static void hp_resetRecord(void) {
    wr32(RACE_FLAGS, 0);
    wr32(0x8009BE80u, 0);
    wr32(0x8009BE88u, 0);
    wr32(0x8009BEE0u, 0);
    wr32(0x8009BE78u, 0);
    wr32(0x8009BE7Cu, 0);
    wr32(REC_NAME, S_REC_FILE);
}

/* 0x80063560 : prépare un tampon tournant (2^shift mots à partir de base) */
static void hp_ringInit(u32 ring, u32 base, u32 shift) {
    wr32(ring + 4, base);
    wr32(ring, shift);
    wr32(ring + 16, base + (4u << (shift & 31)) - 4);   /* dernier mot */
    wr32(ring + 8, 0);
    wr32(ring + 12, 0);
}

/* 0x80063588 */
static void hp_80063780(u32 obj) {
    u32 sub = rd32(obj + 0x6D8);
    wr32(0x8009C040u, 0);
    CALL2(0x8002E628u, 0, sub + 52);
    CALL2(HP_800601E0, obj, 0);
    CALL1(0x8002F830u, sub + 12);
}

/* 0x80069738 : remet à zéro un enregistrement ; les valeurs en +10 et +12 sont divisées par 3 */
static void hp_8006A1EC(u32 r) {
    wr16(r + 10, (u16)(rds16(r + 10) / 3));
    wr16(r + 12, (u16)(rds16(r + 12) / 3));
    wr16(r + 14, 0);
    wr8(r + 4 + (rd8(r + 5) != 0), 0);
    wr8(r + 3, 0); wr8(r + 6, 0); wr8(r + 7, 0); wr8(r + 1, 0); wr8(r + 8, 0); wr8(r + 2, 0);
    wr16(r + 32, 0); wr16(r + 34, 0);
    wr16(r + 28, 0xFFFF); wr16(r + 30, 0xFFFF);
    wr16(r + 38, 0);
}

static void hp_resetRecord_(void)       { hp_resetRecord(); }
static void hp_ringInit_(void)          { hp_ringInit(A0, A1, A2); }
static void hp_80063780_(void)          { SP -= 32; hp_80063780(A0); SP += 32; }
static void hp_8006A1EC_(void)          { hp_8006A1EC(A0); }

/* ------------------------------------------------------------------ objets du décor de la piste
 * Gestionnaire (m) : +12 table d'ordre ou contexte de dessin, +16/+20/+24 réserve d'objets (liste, …), +432 table
 * de description des objets, puis par segment k (1..100) : +28+4k liste des objets à poser, +436+4k leur nombre,
 * +840+4k numéro du premier ; +1244 segment chargé (-1 : aucun), +1248 dernier segment, +1252 prochain objet,
 * +1256 sens du chargement, +1260 s16 valeur rendue à l'objet réservé, +1264 objet réservé.
 * Réserve (liste) : +0 entrées de 24 octets (+4 : objet ; objet +0 état, +28 valeur, +72 propriétaire), +4 nombre. */
#define OBJ_POOL_INIT   0x80090B10u   /* prépare la réserve d'objets */
#define OBJ_SPAWN       0x80090C84u   /* pose les objets d'une entrée ; renvoie la suite de la liste */
#define OBJ_DESPAWN     0x80091700u   /* retire les objets d'une entrée */
#define TRACK_OBJ_LIST  0x8009ABB8u   /* pointeur : listes d'objets par segment (piste normale) */
#define TRACK_OBJ_LIST2 0x8009ABBCu   /* pointeur : listes d'objets (autre variante, indexée par TRACK_OBJ_MAP) */
#define TRACK_OBJ_MAP   0x80093D10u   /* u8[101] : numéro de liste pour chaque segment */
#define OBJ_DESC_A      0x80093C40u   /* descriptions des objets (variante sans a3) */
#define OBJ_DESC_B      0x80093C70u   /* descriptions des objets (variante avec a3) */
#define OBJ_CTX_0       0x8009ABD0u
#define OBJ_CTX_1       0x8009ABD8u

/* appelle OBJ_SPAWN / OBJ_DESPAWN (6 arguments : les deux derniers sur la pile) */
static u32 obj_call(u32 fn, u32 index, u32 list, u32 m, u32 mode) {
    wr32(SP + 16, rd32(m + 12));                /* dans le cadre de l'appelante */
    wr32(SP + 20, mode);
    return CALL4(fn, index, list, m, rd32(m + 432));
}

/* 0x800649C0 : réserve le premier objet libre de la réserve pour owner ; il doit être le seul libre (sinon
 * drapeau 0x10 + nombre de libres << 16 dans RACE_FLAGS), et s'il n'y en a aucun, drapeau 2 ; renvoie l'objet ou 0 */
static u32 hp_poolAlloc(u32 pool, u32 owner, u32 a, u32 b) {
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

/* 0x800648F8 : pose les objets du segment seg, puis réserve un objet pour owner */
static void hp_spawnSegment(u32 m, u32 owner, u32 seg, u32 a, u32 b) {
    u32 e = m + 4 * seg;
    u32 list = rd32(rd32(e + 28));
    s32 n = rds32(e + 436);
    u32 first = rd32(e + 840);
    for (s32 i = 0; i < n; i++) list = obj_call(OBJ_SPAWN, first + i, list, m, 0);
    u32 obj = CALL4(0x800649C0u, m, owner, a, b);
    wr32(m + 1264, obj);
    wr16(m + 1260, (u16)rd32(obj + 28));
}

/* 0x80064748 : prépare le gestionnaire des objets de la piste (variant : 0 ou 1, choisit le contexte) */
static void hp_initTrackObjects(u32 m, u32 owner, u32 variant, u32 alt) {
    u32 ctx = 0, desc;
    s32 a = 0, b;
    if (variant == 0) ctx = rd32(OBJ_CTX_0);
    else if (variant == 1) ctx = rd32(OBJ_CTX_1);
    if (alt == 0) {
        desc = OBJ_DESC_A; a = -120; b = 120;
        u32 src = rd32(TRACK_OBJ_LIST);
        for (int k = 1; k <= 100; k++) wr32(m + 28 + 4 * k, rd32(src + 4 * k));
    } else {
        desc = OBJ_DESC_B; b = 100;
        u32 src = rd32(TRACK_OBJ_LIST2);
        for (int k = 1; k <= 100; k++) wr32(m + 28 + 4 * k, rd32(src + 4 * rd8(TRACK_OBJ_MAP + k)));
    }
    wr32(m + 1244, (u32)-1);
    wr32(m + 1248, (u32)-1);
    wr32(m + 1256, 1);
    wr32(m + 12, ctx);
    wr32(m + 432, desc);
    wr32(m + 1252, 0);
    wr32(SP + 16, 32);
    wr32(SP + 20, rd32(m + 12));
    CALL4(OBJ_POOL_INIT, m, rd32(m + 16), rd32(m + 20), rd32(m + 24));
    for (int k = 1; k <= 100; k++) {           /* chaque liste : +4 nombre, +8 -> premier ; puis la liste elle-même */
        u32 e = m + 4 * k;
        u32 p = rd32(e + 28);
        wr32(e + 436, rd32(p + 4));
        u32 q = rd32(p + 8);
        u32 p2 = rd32(e + 28);
        u32 first = rd32(q + 4);
        wr32(e + 28, p2 + 8);
        wr32(e + 840, first);
    }
    wr32(SP + 16, (u32)b);
    CALL4(0x800648F8u, m, owner, 1, (u32)a);
}

/* 0x80064E38 : pose l'animation n° seg du bloc d'animation m (rider + 484) : modes 1, 2 : applique les pistes des
 * images suivantes (jusqu'à upto ; 0 : une seule), mode 3 : revient d'une image */
static void hp_anim_set(u32 m, s32 seg, s32 mode, s32 upto) {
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

static void hp_poolAlloc_(void)         { V0 = hp_poolAlloc(A0, A1, A2, A3); }
static void hp_spawnSegment_(void)      { u32 b = game_arg(4); SP -= 64; hp_spawnSegment(A0, A1, A2, A3, b); SP += 64; }
static void hp_initTrackObjects_(void)  { SP -= 48; hp_initTrackObjects(A0, A1, A2, A3); SP += 48; }
static void hp_anim_set_(void)     { SP -= 64; hp_anim_set(A0, (s32)A1, (s32)A2, (s32)A3); SP += 64; }

/* ------------------------------------------------------------------ textures en miroir */
#define FLIP_IMAGE8     0x80013A34u   /* retourne une image 8 bits de 2 x 4096 octets (lignes de 2048 octets ?) */
#define FLIP_IMAGE4     0x80013A90u   /* même chose pour une image 4 bits (quartets échangés) */
#define MIRROR_RECTS    0x80092460u   /* 4 RECT (8 octets) : textures 8 bits A, B, puis 4 bits A, B */

/* retourne une texture de la mémoire vidéo : copie en RAM, retournement, renvoi */
static void mirror_rect(u32 rect, u32 buf, u32 flip) {
    CALL2(STORE_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    CALL1(flip, buf);
    CALL2(LOAD_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
}

/* 0x80064AD4 : retourne en miroir les textures du décor (piste en miroir) ; a == -1 : groupe A, b == -1 : groupe B */
static void hp_mirrorTextures(s32 a, s32 b) {
    SP -= 8272;
    u32 rects = SP + 16, buf = SP + 48;          /* 4 RECT copiés sur la pile, puis 8 Ko de tampon */
    for (int k = 0; k < 32; k++) wr8(rects + k, rd8(MIRROR_RECTS + k));
    if (a == -1) { mirror_rect(rects, buf, FLIP_IMAGE8); mirror_rect(rects + 16, buf, FLIP_IMAGE4); }
    if (b == -1) { mirror_rect(rects + 8, buf, FLIP_IMAGE8); mirror_rect(rects + 24, buf, FLIP_IMAGE4); }
    SP += 8272;
}
static void hp_mirrorTextures_(void) { hp_mirrorTextures((s32)A0, (s32)A1); }
#define SET_ROT_MATRIX  0x800201ACu   /* libgte SetRotMatrix(m) */
#define ROT_TRANS_PERS4 0x8002053Cu   /* libgte RotTransPers4(v0..v3, sxy0..sxy3, p, flag) : renvoie otz */
#define PUSH_MATRIX     0x8001FEACu
#define POP_MATRIX      0x8001FF4Cu
#define SET_POLY_FT4    0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define GET_CLUT        0x80028BDCu   /* libgpu GetClut(x, y) */
#define GET_TPAGE       0x80028B0Cu   /* libgpu GetTPage(tp, abr, x, y) */
#define DISTANCE2D      0x8008F0F0u   /* sqrt(dx² + dz²), arrondie */
#define DRAW_SPEED      0x80076D00u   /* affiche la vitesse (table d'ordre, valeur, position, …) */
#define DRAW_SPEED_UNIT 0x80075E64u   /* affiche l'unité de la vitesse */
#define GS_WSMATRIX     0x80059220u   /* MATRIX (exe) : monde -> écran courante (GsWSMATRIX) */
#define KEYMAP          0x80099830u   /* u16[] : masque de boutons de chaque commande du rider */
#define SHADOW_PRIM     0x8009AC70u   /* POLY_FT4 modèle de l'ombre des riders (40 octets) */
#define SHADOW_TEXT     0x8009AC98u   /* texte du chrono (9 octets) */
#define SHADOW_FLAG     0x8009ACA8u
#define S_TIME_BLANK    0x80092584u   /* chrono vide (tirets) */
#define SHADOW_V3       0x80092590u   /* 4e sommet de l'ombre (SVECTOR, données de l'overlay) */

static u32 keymask(u32 cmd, u32 held, u32 shift) { return held & (u32)rd16(KEYMAP + cmd) << (shift & 31); }

/* 0x80069CE4 : bascule d'une commande analogique (b : +0 durée, +4 valeur, +8 s16 état, +10 s16) ; plus / minus :
 * boutons de chaque sens ; active : commandes lues. Renvoie la valeur (augmentée de moitié à la relâche d'un coup) */
static s32 hp_axisLatch(u32 b, s32 val, u32 plus, u32 minus, u32 active) {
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
    return (s32)CALL4(0x80069CE4u, b, val, plus, minus);
}
static s32 iabs(s32 x) { return x < 0 ? (s32)(0u - (u32)x) : x; }

/* 0x80069A9C : commandes analogiques du rider (joueur n : boutons décalés de 16 n) passées par les bascules ; garde
 * la plus forte des deux valeurs de chaque axe */
static void hp_riderAxes(u32 r, u32 n) {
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

/* 0x8006A9DC : prépare la primitive de l'ombre (texture 48 x 48 en u 96, page x 384 y 256, semi-transparente) et le
 * texte vide du chrono */
static void hp_initShadowPrim(u32 flag) {
    wr32(SHADOW_FLAG, flag ? (u32)-1 : 0);
    for (int k = 0; k < 9; k++) wr8(SHADOW_TEXT + k, rd8(S_TIME_BLANK + k));
    wr32(0x8009BE64u, 0);
    wr8(SHADOW_TEXT + 4, 34);                       /* guillemet : séparateur des secondes */
    CALL1(SET_POLY_FT4, SHADOW_PRIM);
    wr8(SHADOW_PRIM + 4, 128); wr8(SHADOW_PRIM + 5, 128); wr8(SHADOW_PRIM + 6, 128);
    wr16(SHADOW_PRIM + 14, (u16)CALL2(GET_CLUT, 816, 464));
    wr16(SHADOW_PRIM + 22, (u16)CALL4(GET_TPAGE, 0, 2, 384, 256));
    u32 u = 4 * 24;
    wr8(SHADOW_PRIM + 13, 0); wr8(SHADOW_PRIM + 21, 0); wr8(SHADOW_PRIM + 29, 47); wr8(SHADOW_PRIM + 37, 47);
    wr8(SHADOW_PRIM + 12, u); wr8(SHADOW_PRIM + 20, u + 47); wr8(SHADOW_PRIM + 28, u); wr8(SHADOW_PRIM + 36, u + 47);
}

/* 0x8006AB20 : vitesse du rider (distance parcourue depuis l'image précédente) ; l'affiche si show (en km/h :
 * d x 90000 / 170500 x 100 / 110) ; renvoie la distance */
static u32 hp_riderSpeed(u32 scr, u32 r, u32 show, u32 pos1, u32 pos2) {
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

/* 0x8006AD8C : dessine l'ombre du rider (carré de 192 de côté sous lui, au niveau du sol) */
static void hp_drawShadow(u32 scr, u32 r, u32 shift) {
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
static void hp_axisLatch_(void)       { V0 = (u32)hp_axisLatch(A0, (s32)A1, A2, A3, game_arg(4)); }
static void hp_riderAxes_(void)       { SP -= 80; hp_riderAxes(A0, A1); SP += 80; }
static void hp_initShadowPrim_(void)  { SP -= 24; hp_initShadowPrim(A0); SP += 24; }
static void hp_riderSpeed_(void)      { u32 p2 = game_arg(4); SP -= 48; V0 = hp_riderSpeed(A0, A1, A2, A3, p2); SP += 48; }
static void hp_drawShadow_(void)      { hp_drawShadow(A0, A1, A2); }

/* ------------------------------------------------------------------ piste : segments et hauteur du sol
 * Segments de la piste : TRACK_SEGS, 56 octets chacun : +0/+4/+8 origine x/y/z, +12/+14/+16 s16 segments voisins
 * (-1 : aucun), +32 et +44 pointeurs vers des sous-découpages (+8 : table).
 * Sonde (p) : +4..+16 position cherchée, +20 s16 segment trouvé (-1 : aucun), +22 s16, +28 triangle du sol (4 coins
 * de 8 octets : x, y, z s16, le 4e = le 1er), +60 normale du plan (nx, ny, nz), +76 hauteur trouvée, +84 s16. */
#define TRACK_SEGS      0x8009BC38u   /* pointeur : segments de la piste (56 octets) ; HP_COURSE_OBJS dans hp_*.c */
#define SEG_SUBDIV      0x8006E1B0u   /* cherche dans le sous-découpage d'un segment (renvoie hauteur << 16 | n) */

/* 0x8006DEAC : hauteur du sol sous la position pos dans le segment seg ; si le triangle déjà en mémoire dans la
 * sonde contient le point, par son plan, sinon par le sous-découpage du segment (sub : choisit lequel) */
static u32 hp_groundHeight(u32 pos, s32 seg, u32 p, u32 sub) {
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

/* 0x8006F814 : hauteur du sol sous pos, dans le segment seg ou, à défaut, dans ses voisins */
static u32 hp_groundProbe(u32 pos, s32 seg, u32 p, u32 sub) {
    SP -= 56;
    u32 copy = SP + 16;
    for (int k = 0; k < 16; k += 4) wr32(copy + k, rd32(pos + k));
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    u32 h = CALL4(0x8006DEACu, copy, (u32)seg, p, sub);
    if (rds16(p + 20) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * (2 - k));
            if (nb < 0) continue;
            h = CALL4(0x8006DEACu, copy, (u32)nb, p, sub);
            if (rds16(p + 20) >= 0) break;
        }
    }
    SP += 56;
    return h;
}

/* 0x8006F728 : cherche le segment de la piste sous l'objet o (o +132 position, +148 s16 segment supposé) ; le note
 * (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) ; renvoie -1 si trouvé, 0 sinon */
static u32 hp_findSegment(u32 o) {
    SP -= 112;
    u32 p = SP + 16;                                /* sonde sur la pile du jeu */
    wr32(p + 8, 2048);
    wr16(p + 20, 0xFFFF);
    wr32(p + 0, 0); wr32(p + 4, 0); wr32(p + 12, 0);
    wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
    CALL4(0x8006F814u, o + 132, (u32)(s32)rds16(o + 148), p, 0);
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

static void hp_groundHeight_(void) { V0 = hp_groundHeight(A0, (s32)A1, A2, A3); }
static void hp_groundProbe_(void)  { V0 = hp_groundProbe(A0, (s32)A1, A2, A3); }
static void hp_findSegment_(void)  { V0 = hp_findSegment(A0); }

/* ------------------------------------------------------------------ piste : plan du sol, pente, contact */
#define RSIN            0x8001F6ACu   /* libgte rsin(angle) (4096 = 1) */
#define RCOS            0x8001F778u   /* libgte rcos(angle) */
#define RATAN2          0x80025630u   /* libgte ratan2(y, x) */
#define GROUND_MARGIN   0x8009ACB0u   /* s32 : marge de hauteur sous le sol */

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

/* 0x8006F908 : projette la position de la sonde p sur le plan de son triangle ; résultat (x, y, z) dans out */
static void hp_projectOnGround(u32 p, u32 out) {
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

/* 0x8006FF70 : pente du sol dans la direction angle (sonde p) : angle entre la hauteur ici et 256 unités plus loin */
static u32 hp_slopeAngle(u32 p, u32 angle) {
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

static void hp_projectOnGround_(void) { hp_projectOnGround(A0, A1); }
static void hp_slopeAngle_(void)      { V0 = hp_slopeAngle(A0, A1); }

/* ------------------------------------------------------------------ riders : caractéristiques, placement */
#define RIDER_STATS     0x80093E70u   /* 10 octets par rider : 3 notes (selon la classe), 3 notes, 3 notes, s8 */

/* 0x800650C0 : caractéristiques de conduite du rider (r +0 : numéro du rider) pour la classe mode (1, 2..3, autre) :
 * vitesses par paliers (+4..+32), constantes (+36, +40, +48, +56), accélérations (+44, +52), virage (+60), +64,
 * +76 classe (0, 1, 2) ; renvoie mode */
static u32 hp_riderStats(u32 r, s32 mode) {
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

/* 0x80068FEC : pose l'objet o sur le sol, au point (dx, dy, dz) relatif à l'origine du segment seg : sonde copiée
 * en o +40 (88 octets, hauteur du sol en +48), segment noté comme hp_findSegment ; renvoie -1 si trouvé, 0 sinon */
static u32 hp_placeInSegment(u32 o, s32 seg, s32 dx, s32 dy, s32 dz) {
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
    u32 h = CALL4(0x8006F814u, pos, (u32)seg, p, 0);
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

static void hp_riderStats_(void)      { V0 = hp_riderStats(A0, (s32)A1); }
static void hp_placeInSegment_(void)  { V0 = hp_placeInSegment(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }

/* ------------------------------------------------------------------ préparation de la piste : éléments, lumières */
#define SPECIAL_NLISTS  0x8009ACB4u   /* s32 : nombre de listes d'éléments particuliers de la piste (0..2) */
#define SPECIAL_LISTS   0x8009ACB8u   /* 2 pointeurs : listes d'éléments de 20 octets (+4 : x) */
#define SPECIAL_COUNTS  0x8009ACC0u   /* 2 x s32 : nombre d'éléments de chaque liste */
#define GS_SET_FLAT_LIGHT 0x8002EF40u /* libgs GsSetFlatLight(id, GsF_LIGHT *) */
#define GS_SET_AMBIENT  0x8002F710u   /* libgs GsSetAmbient(r, g, b) */
#define GS_SET_LIGHT_MODE 0x8002F504u /* libgs GsSetLightMode(mode) */
#define GS_SET_FOG_PARAM 0x8002F590u  /* libgs GsSetFogParam(GsFOGPARAM *) */
#define SCENE_LIGHTS    0x80091E14u   /* 16 x 12 octets : couleurs des 3 lumières (r, g, b, ambiante) par décor */
#define LIGHTS          0x8009BE18u   /* 3 GsF_LIGHT de 16 octets (vx, vy, vz, r, g, b) */
#define FOG_ON          0x8009C048u   /* s32 : brouillard (décor 6) */

/* 0x8006C578 : éléments particuliers de la piste course (pistes 3, 5, 9, 15) et marge sous le sol ; en miroir
 * (mirror == -1), leurs x sont inversés */
static void hp_setupCourseSpecials(s32 course, s32 mirror) {
    wr32(GROUND_MARGIN, (course == 0 || course == 9 || course == 15) ? 32767 : 512);
    switch (course) {
    case 3:
        wr32(SPECIAL_LISTS, 0x80093FCCu);
        wr32(SPECIAL_COUNTS, 2); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 5:
        wr32(SPECIAL_LISTS, 0x80093FF4u); wr32(SPECIAL_LISTS + 4, 0x80094058u);
        wr32(SPECIAL_COUNTS + 4, 6); wr32(SPECIAL_COUNTS, (u32)course); wr32(SPECIAL_NLISTS, 2);
        break;
    case 9:
        wr32(SPECIAL_LISTS, 0x800940D0u);
        wr32(SPECIAL_COUNTS, 3); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 15:
        wr32(SPECIAL_LISTS, 0x8009410Cu); wr32(SPECIAL_LISTS + 4, 0x8009415Cu);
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

/* 0x80063318 : lumières du décor scene (3 lumières plates, ambiante) ; brouillard pour le décor 6 */
static void hp_setupLights(s32 scene) {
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

static void hp_setupCourseSpecials_(void) { hp_setupCourseSpecials((s32)A0, (s32)A1); }
static void hp_setupLights_(void)         { hp_setupLights((s32)A0); }
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4 0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define GS_INIT_COORD2  0x8002E628u   /* libgs GsInitCoordinate2(super, GsCOORDINATE2 *) */
#define HP_COURSE     0x8009BE9Cu   /* pointeur : description de la course (+20 s16 : piste) */
#define MIRROR          0x80093D78u   /* s32 : -1 si la piste est en miroir (HP_FX_PARAM dans hp_*.c) */

/* 0x800635E0 : monte le décor de la piste : un repère (GsCOORDINATE2) par segment, à son origine ; objets du modèle
 * (GsDOBJ2) reliés à leur segment (6 numéros par segment, +32..+52) ; en miroir, éléments particuliers inversés */
static void hp_buildTrackModel(u32 model, u32 segs, s32 n) {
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
        CALL2(0x8006C578u, (u32)(s32)rds16(rd32(HP_COURSE) + 20), (u32)-1);   /* hp_setupCourseSpecials */
        CALL0(0x80074AC4u);
        CALL1(0x8007FC0Cu, rd32(0x8009ABC0u));
        u32 c = rd32(SEG_BUF2);
        for (s32 i = 0; i < n; i++, c += 80) {
            u32 sg = segs + 56 * i;
            wr32(c + 24, rd32(sg + 0));
            wr32(c + 28, rd32(sg + 4));
            wr32(c + 0, 0);
            wr32(c + 32, rd32(sg + 8));
        }
    } else CALL2(0x8006C578u, (u32)(s32)rds16(rd32(HP_COURSE) + 20), 0);
}
static void hp_buildTrackModel_(void) { SP -= 88; hp_buildTrackModel(A0, A1, (s32)A2); SP += 88; }

const GameFn game_hp_de_sbc1_b[] = {
    { 0x800632D0, 18, 0xA24E6272, hp_resetRecord_,       "hp_resetRecord",       0,      18 },
    { 0x80063318,146, 0x90910D4D, hp_setupLights_,       "hp_setupLights",       0,      961 },
    { 0x80063560, 10, 0xE774814C, hp_ringInit_,          "hp_ringInit",          0,      10 },
    { 0x80063588, 22, 0x5A1D4349, hp_80063780_,          "hp_80063780",          0,      1143 },
    { 0x800635E0,203, 0xCD9F988C, hp_buildTrackModel_,   "hp_buildTrackModel",   0,      131602 },
    { 0x80064748,108, 0x215998EC, hp_initTrackObjects_,  "hp_initTrackObjects",  0,      39319 },
    { 0x800648F8, 50, 0x8EF9CB34, hp_spawnSegment_,      "hp_spawnSegment",      0,      33488 },
    { 0x800649C0, 69, 0x9D83C190, hp_poolAlloc_,         "hp_poolAlloc",         OUT_V0, 266 },
    { 0x80064AD4,118, 0x7B8D2F48, hp_mirrorTextures_,    "hp_mirrorTextures",    0,      69 },
    { 0x80064E38,142, 0xF08E462D, hp_anim_set_,     "hp_anim_set",     0,      4625 },
    { 0x800650C0,255, 0xE45CDCA6, hp_riderStats_,        "hp_riderStats",        OUT_V0, 171 },
    { 0x80068FEC,133, 0x08E1D78E, hp_placeInSegment_,    "hp_placeInSegment",    OUT_V0, 1225 },
    { 0x80069738, 36, 0xBE4022B1, hp_8006A1EC_,          "hp_8006A1EC",          0,      36 },
    { 0x80069A9C,146, 0xED96B57A, hp_riderAxes_,         "hp_riderAxes",         0,      197 },
    { 0x80069CE4, 77, 0xE80F2E64, hp_axisLatch_,         "hp_axisLatch",         OUT_V0, 18 },
    { 0x8006A9DC, 81, 0x2016AC82, hp_initShadowPrim_,    "hp_initShadowPrim",    0,      136 },
    { 0x8006AB20, 75, 0x386E5D07, hp_riderSpeed_,        "hp_riderSpeed",        OUT_V0, 122 },
    { 0x8006AD8C,156, 0x6C2AFC92, hp_drawShadow_,        "hp_drawShadow",        0,      429 },
    { 0x8006C578,133, 0x2D86454A, hp_setupCourseSpecials_, "hp_setupCourseSpecials", 0,    35 },
    { 0x8006DEAC,193, 0xAFB9153D, hp_groundHeight_,      "hp_groundHeight",      OUT_V0, 412 },
    { 0x8006F728, 59, 0x10A5C682, hp_findSegment_,       "hp_findSegment",       OUT_V0, 1019 },
    { 0x8006F814, 61, 0xE5E55A60, hp_groundProbe_,       "hp_groundProbe",       OUT_V0, 894 },
    { 0x8006F908,151, 0x7D0868D7, hp_projectOnGround_,   "hp_projectOnGround",   0,      225 },
    { 0x8006FF70,136, 0xC79BA5CF, hp_slopeAngle_,        "hp_slopeAngle",        OUT_V0, 259 },
    { 0 } };
