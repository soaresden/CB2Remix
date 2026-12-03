/* Généré par tools/copies.py depuis sbc1_b.c (overlay SBC1 -> OMT) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay OMT.BIN (la course : descente, riders, piste), fonctions de 0x800628B8 à 0x8006F204 environ.
 * Chargé à 0x8005AEA8 ; les adresses 0x8008xxxx/0x8009xxxx sont les données et variables de l'overlay. */
#include "../game.h"
#define DRAW_SYNC       0x800298B8u
#define LOAD_IMAGE      0x80029B7Cu
#define STORE_IMAGE     0x80029BE0u
#define OMT_800601E0   0x8005FE5Cu

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define RACE_FLAGS      0x8009C104u   /* u32 : drapeaux d'état de la course (bit 1, bit 4…) */
#define SEG_BUF         0x8009C124u   /* tampon réservé : 16 octets par segment de piste */
#define SEG_BUF2        0x8009C328u   /* tampon réservé : 80 octets par … */
#define REC_NAME        0x8009C32Cu   /* pointeur vers le nom du fichier d'enregistrement (débogage) */
#define S_REC_FILE      0x800921FCu   /* "d:\cb2data\record\rec_cb2.uep" */

/* 0x8006321C : remet à zéro l'état de l'enregistrement (rejeu) de la course */
static void omt_resetRecord(void) {
    wr32(RACE_FLAGS, 0);
    wr32(0x8009C350u, 0);
    wr32(0x8009C358u, 0);
    wr32(0x8009C3B0u, 0);
    wr32(0x8009C348u, 0);
    wr32(0x8009C34Cu, 0);
    wr32(REC_NAME, S_REC_FILE);
}

/* 0x800634AC : prépare un tampon tournant (2^shift mots à partir de base) */
static void omt_ringInit(u32 ring, u32 base, u32 shift) {
    wr32(ring + 4, base);
    wr32(ring, shift);
    wr32(ring + 16, base + (4u << (shift & 31)) - 4);   /* dernier mot */
    wr32(ring + 8, 0);
    wr32(ring + 12, 0);
}

/* 0x800634D4 */
static void omt_80063780(u32 obj) {
    u32 sub = rd32(obj + 0x6D8);
    wr32(0x8009C508u, 0);
    CALL2(0x8002E628u, 0, sub + 52);
    CALL2(OMT_800601E0, obj, 0);
    CALL1(0x8002F830u, sub + 12);
}

/* 0x80069510 : somme de contrôle d'un enregistrement (7 octets et 4 demi-mots) */
static u32 omt_checksum(u32 r) {
    u32 s = rd8(r) + rd8(r + 1) + rd8(r + 2) + rd8(r + 4) + rd8(r + 5) + rd8(r + 3) + rd8(r + 6);
    s += (u32)(s32)rds16(r + 10) + (u32)(s32)rds16(r + 12) + (u32)(s32)rds16(r + 14) + rd16(r + 16);
    return s;
}

/* 0x80069480 : remet à zéro un enregistrement ; les valeurs en +10 et +12 sont divisées par 3 */
static void omt_8006A1EC(u32 r) {
    wr16(r + 10, (u16)(rds16(r + 10) / 3));
    wr16(r + 12, (u16)(rds16(r + 12) / 3));
    wr16(r + 14, 0);
    wr8(r + 4 + (rd8(r + 5) != 0), 0);
    wr8(r + 3, 0); wr8(r + 6, 0); wr8(r + 7, 0); wr8(r + 1, 0); wr8(r + 8, 0); wr8(r + 2, 0);
    wr16(r + 32, 0); wr16(r + 34, 0);
    wr16(r + 28, 0xFFFF); wr16(r + 30, 0xFFFF);
    wr16(r + 38, 0);
}

/* 0x80063DC8 : remet à zéro l'état d'un rider (début de course) ; flag : orientation de départ */
static void omt_resetRider(u32 r, u32 flag) {
    wr16(r + 472, 0);
    wr16(r + 474, flag ? 2048 : 0);
    wr32(r + 18680, 460);
    wr16(r + 1888, 15);
    wr16(r + 476, 0);
    wr16(r + 3240, 0); wr16(r + 3242, 0); wr16(r + 3244, 0);
    static const u16 zw[] = { 18640, 18644, 18648, 18656, 18660, 18664, 18672, 18676, 480, 1956, 1960,
                              1844, 1848, 1852, 1860, 1864, 1868, 1872, 1876, 1880 };
    for (unsigned i = 0; i < sizeof zw / sizeof *zw; i++) wr32(r + zw[i], 0);
    wr16(r + 1856, 0); wr16(r + 1858, 0);
    wr16(r + 1886, 0xFFFF); wr16(r + 1884, 0xFFFF);
    wr16(r + 1890, 0);
    wr16(r + 1896, 1);
    wr16(r + 1898, 0xFFFF);
    wr16(r + 1900, 0); wr16(r + 1902, 0); wr16(r + 1904, 0); wr16(r + 1906, 0);
    for (int i = 0; i < 4; i++) {                 /* 2 x 2 entrées de 12 octets */
        u32 e = r + 12 * i;
        wr32(e + 1908, 0); wr32(e + 1912, 0); wr16(e + 1916, 0); wr16(e + 1918, 0);
    }
    wr16(r + 26, 0);
    wr16(r + 28, 0xFFFF);
    wr32(r + 32, 0); wr32(r + 36, 0);
    for (int o = 18684; o <= 18696; o += 2) wr16(r + o, 0);
    wr8(r + 18698, 0); wr8(r + 18699, 0);
}

static void omt_resetRecord_(void)       { omt_resetRecord(); }
static void omt_ringInit_(void)          { omt_ringInit(A0, A1, A2); }
static void omt_80063780_(void)          { SP -= 32; omt_80063780(A0); SP += 32; }
static void omt_checksum_(void)          { V0 = omt_checksum(A0); }
static void omt_8006A1EC_(void)          { omt_8006A1EC(A0); }
static void omt_resetRider_(void)        { omt_resetRider(A0, A1); }

/* ------------------------------------------------------------------ objets du décor de la piste
 * Gestionnaire (m) : +12 table d'ordre ou contexte de dessin, +16/+20/+24 réserve d'objets (liste, …), +432 table
 * de description des objets, puis par segment k (1..100) : +28+4k liste des objets à poser, +436+4k leur nombre,
 * +840+4k numéro du premier ; +1244 segment chargé (-1 : aucun), +1248 dernier segment, +1252 prochain objet,
 * +1256 sens du chargement, +1260 s16 valeur rendue à l'objet réservé, +1264 objet réservé.
 * Réserve (liste) : +0 entrées de 24 octets (+4 : objet ; objet +0 état, +28 valeur, +72 propriétaire), +4 nombre. */
#define OBJ_POOL_INIT   0x80090F18u   /* prépare la réserve d'objets */
#define OBJ_SPAWN       0x8009108Cu   /* pose les objets d'une entrée ; renvoie la suite de la liste */
#define OBJ_DESPAWN     0x80091B08u   /* retire les objets d'une entrée */
#define TRACK_OBJ_LIST  0x8009B0B8u   /* pointeur : listes d'objets par segment (piste normale) */
#define TRACK_OBJ_LIST2 0x8009B0BCu   /* pointeur : listes d'objets (autre variante, indexée par TRACK_OBJ_MAP) */
#define TRACK_OBJ_MAP   0x80094274u   /* u8[101] : numéro de liste pour chaque segment */
#define OBJ_DESC_A      0x800941A4u   /* descriptions des objets (variante sans a3) */
#define OBJ_DESC_B      0x800941D4u   /* descriptions des objets (variante avec a3) */
#define OBJ_CTX_0       0x8009B0D0u
#define OBJ_CTX_1       0x8009B0D8u

/* appelle OBJ_SPAWN / OBJ_DESPAWN (6 arguments : les deux derniers sur la pile) */
static u32 obj_call(u32 fn, u32 index, u32 list, u32 m, u32 mode) {
    wr32(SP + 16, rd32(m + 12));                /* dans le cadre de l'appelante */
    wr32(SP + 20, mode);
    return CALL4(fn, index, list, m, rd32(m + 432));
}

/* 0x8006490C : réserve le premier objet libre de la réserve pour owner ; il doit être le seul libre (sinon
 * drapeau 0x10 + nombre de libres << 16 dans RACE_FLAGS), et s'il n'y en a aucun, drapeau 2 ; renvoie l'objet ou 0 */
static u32 omt_poolAlloc(u32 pool, u32 owner, u32 a, u32 b) {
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

/* 0x80064844 : pose les objets du segment seg, puis réserve un objet pour owner */
static void omt_spawnSegment(u32 m, u32 owner, u32 seg, u32 a, u32 b) {
    u32 e = m + 4 * seg;
    u32 list = rd32(rd32(e + 28));
    s32 n = rds32(e + 436);
    u32 first = rd32(e + 840);
    for (s32 i = 0; i < n; i++) list = obj_call(OBJ_SPAWN, first + i, list, m, 0);
    u32 obj = CALL4(0x8006490Cu, m, owner, a, b);
    wr32(m + 1264, obj);
    wr16(m + 1260, (u16)rd32(obj + 28));
}

/* 0x80064694 : prépare le gestionnaire des objets de la piste (variant : 0 ou 1, choisit le contexte) */
static void omt_initTrackObjects(u32 m, u32 owner, u32 variant, u32 alt) {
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
    CALL4(0x80064844u, m, owner, 1, (u32)a);
}

/* 0x80064D74 : pose l'animation n° seg du bloc d'animation m (rider + 484) : modes 1, 2 : applique les pistes des
 * images suivantes (jusqu'à upto ; 0 : une seule), mode 3 : revient d'une image */
static void omt_anim_set(u32 m, s32 seg, s32 mode, s32 upto) {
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

static void omt_poolAlloc_(void)         { V0 = omt_poolAlloc(A0, A1, A2, A3); }
static void omt_spawnSegment_(void)      { u32 b = game_arg(4); SP -= 64; omt_spawnSegment(A0, A1, A2, A3, b); SP += 64; }
static void omt_initTrackObjects_(void)  { SP -= 48; omt_initTrackObjects(A0, A1, A2, A3); SP += 48; }
static void omt_anim_set_(void)     { SP -= 64; omt_anim_set(A0, (s32)A1, (s32)A2, (s32)A3); SP += 64; }

/* ------------------------------------------------------------------ textures en miroir */
#define FLIP_IMAGE8     0x80013A34u   /* retourne une image 8 bits de 2 x 4096 octets (lignes de 2048 octets ?) */
#define FLIP_IMAGE4     0x80013A90u   /* même chose pour une image 4 bits (quartets échangés) */
#define MIRROR_RECTS    0x80092868u   /* 4 RECT (8 octets) : textures 8 bits A, B, puis 4 bits A, B */

/* retourne une texture de la mémoire vidéo : copie en RAM, retournement, renvoi */
static void mirror_rect(u32 rect, u32 buf, u32 flip) {
    CALL2(STORE_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    CALL1(flip, buf);
    CALL2(LOAD_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
}

/* 0x80064A20 : retourne en miroir les textures du décor (piste en miroir) ; a == -1 : groupe A, b == -1 : groupe B */
static void omt_mirrorTextures(s32 a, s32 b) {
    SP -= 8272;
    u32 rects = SP + 16, buf = SP + 48;          /* 4 RECT copiés sur la pile, puis 8 Ko de tampon */
    for (int k = 0; k < 32; k++) wr8(rects + k, rd8(MIRROR_RECTS + k));
    if (a == -1) { mirror_rect(rects, buf, FLIP_IMAGE8); mirror_rect(rects + 16, buf, FLIP_IMAGE4); }
    if (b == -1) { mirror_rect(rects + 8, buf, FLIP_IMAGE8); mirror_rect(rects + 24, buf, FLIP_IMAGE4); }
    SP += 8272;
}
static void omt_mirrorTextures_(void) { omt_mirrorTextures((s32)A0, (s32)A1); }

/* ------------------------------------------------------------------ rider : orientation, commandes, ombre, vitesse
 * Rider (r) : +40 boutons tenus, +62 s16 drapeau (0 : orientation simple, commandes lues), +128 boutons de l'image
 * précédente, +132/+136/+140 position x/y/z, +220/+228 position x/z précédente, +328 piste suivie (-1 : aucune),
 * +392 et +396 matrice du corps (32 octets), +472/+474/+476 s16 angles x/y/z, +1844 commandes analogiques (+16, +20),
 * +1908/+1920/+1932/+1944 quatre bascules de commande (12 octets), +2184 13 combinaisons de figures (72 octets),
 * +3148 s16 sens inversé, +3160 et +3164 matrice de la planche, +3240/+3244 s16 angles de la planche,
 * +18684 s16 rider en l'air ? */
#define ROT_MATRIX_X    0x80020A0Cu   /* libgte RotMatrixX(angle, m) */
#define ROT_MATRIX_Y    0x80020BACu   /* libgte RotMatrixY(angle, m) */
#define ROT_MATRIX_Z    0x80020D4Cu   /* libgte RotMatrixZ(angle, m) */
#define SET_ROT_MATRIX  0x800201ACu   /* libgte SetRotMatrix(m) */
#define ROT_TRANS_PERS4 0x8002053Cu   /* libgte RotTransPers4(v0..v3, sxy0..sxy3, p, flag) : renvoie otz */
#define PUSH_MATRIX     0x8001FEACu
#define POP_MATRIX      0x8001FF4Cu
#define SET_POLY_FT4    0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define GET_CLUT        0x80028BDCu   /* libgpu GetClut(x, y) */
#define GET_TPAGE       0x80028B0Cu   /* libgpu GetTPage(tp, abr, x, y) */
#define DISTANCE2D      0x8008F4F8u   /* sqrt(dx² + dz²), arrondie */
#define DRAW_SPEED      0x80075D88u   /* affiche la vitesse (table d'ordre, valeur, position, …) */
#define DRAW_SPEED_UNIT 0x80074EECu   /* affiche l'unité de la vitesse */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets, exe) : matrice unité */
#define GS_WSMATRIX     0x80059220u   /* MATRIX (exe) : monde -> écran courante (GsWSMATRIX) */
#define KEYMAP          0x80099D2Cu   /* u16[] : masque de boutons de chaque commande du rider */
#define TRICK_LINKS     0x80094348u   /* 5 x (s16 figure, s16 figure qui peut l'enchaîner) */
#define SHADOW_PRIM     0x8009B148u   /* POLY_FT4 modèle de l'ombre des riders (40 octets) */
#define SHADOW_TEXT     0x8009B170u   /* texte du chrono (9 octets) */
#define SHADOW_FLAG     0x8009B180u
#define S_TIME_BLANK    0x8009291Cu   /* chrono vide (tirets) */
#define SHADOW_V3       0x80092928u   /* 4e sommet de l'ombre (SVECTOR, données de l'overlay) */

static u32 keymask(u32 cmd, u32 held, u32 shift) { return held & (u32)rd16(KEYMAP + cmd) << (shift & 31); }

/* 0x80068C14 : calcule les matrices du corps (+396) et de la planche (+3164) à partir des angles du rider */
static void omt_riderMatrices(u32 r) {
    int simple = rds16(r + 62) == 0;
    u32 keep = rd32(r + 3188);                      /* translation y de la planche, gardée */
    u32 body = r + 396, board = r + 3164;
    for (int k = 0; k < 32; k += 4) wr32(board + k, rd32(GS_IDMATRIX + k));
    for (int k = 0; k < 32; k += 4) wr32(body + k, rd32(GS_IDMATRIX + k));
    if (simple) {
        CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 472), body);
        CALL2(ROT_MATRIX_Z, (u32)(s32)rds16(r + 476), body);
        CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), body);
    } else {
        CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), body);
        if (rds16(r + 18684) == 0) {
            s32 ax = rds16(r + 472);
            if (rds16(r + 3148)) ax = -ax;
            CALL2(ROT_MATRIX_X, (u32)ax, body);
        }
        s32 az = rds16(r + 476);
        if (rds16(r + 3148)) az = -az;
        CALL2(ROT_MATRIX_Z, (u32)az, body);
    }
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 474) - rds16(r + 3244)), board);
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3240), board);
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 3244) - rds16(r + 474)), board);
    wr32(board + 24, keep);
    wr32(r + 3160, 0);
    wr32(r + 392, 0);
}

/* 0x80069568 : suit les 13 combinaisons de boutons des figures (chacune : +0 u8 attente, +1 u8 attente maximale,
 * +2 u8 étape, +3 u8 nombre d'étapes, +4 s16 état (-1 : faite), +6 s16 figure, +8 u32 boutons de chaque étape) ;
 * renvoie la figure faite (ou tenue), 0 sinon. Une figure faite efface les combinaisons en cours, sauf celles qui
 * peuvent l'enchaîner (TRICK_LINKS). */
static u32 omt_readTrickCombos(u32 r) {
    u32 held = rd32(r + 40), prev = rd32(r + 128);
    SP -= 16;
    u32 keep = SP;                                  /* 4 figures gardées, sur la pile du jeu comme l'origine */
    for (int k = 3; k >= 0; k--) wr32(keep + 4 * k, (u32)-1);
    u32 found = 0;
    int purge = rds16(r + 62) == 0;
    if (!purge) {
        u32 pressed = (held ^ prev) & held;
        for (int c = 0; c < 13; c++) {
            u32 e = r + 2184 + 72 * c;
            for (;;) {
                u32 step = rd8(e + 2);
                u32 mask = rd32(e + 8 + 4 * step);
                if (step < rd8(e + 3) && (pressed & mask)) {
                    u32 n = rd8(e + 3);
                    wr8(e, 0);
                    if (step == n - 1) {            /* dernière étape : figure faite */
                        purge = 1;
                        found = (u32)(s32)rds16(e + 6);
                        wr16(e + 4, 0xFFFF);
                        wr32(keep, found);
                        int k = 1;
                        for (int t = 0; t < 5; t++)
                            if ((s32)found == rds16(TRICK_LINKS + 4 * t)) {
                                wr32(keep + 4 * k, (u32)(s32)rds16(TRICK_LINKS + 4 * t + 2));
                                k++;
                            }
                        for (; k < 4; k++) wr32(keep + 4 * k, (u32)-1);
                    } else {
                        u32 next = (step + 1) & 0xff;
                        wr8(e + 2, (u8)next);
                        u32 shoulder = rd16(KEYMAP + 26) | rd16(KEYMAP + 28) | rd16(KEYMAP + 22) | rd16(KEYMAP + 24);
                        /* l'étape suivante faite avec les gâchettes se valide dans la même image */
                        if (!(mask & shoulder) && (rd32(e + 8 + 4 * next) & shoulder)) continue;
                    }
                } else if (rds16(e + 4) == -1) {
                    if ((mask & held) == mask) { found = (u32)(s32)rds16(e + 6); wr8(e, 0); }
                    else wr8(e, rd8(e + 1) + 1);
                } else wr8(e, rd8(e) + 1);
                break;
            }
            if (rd8(e + 1) < rd8(e)) { wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0); }
        }
    }
    if (purge) {
        for (int c = 0; c < 13; c++) {
            u32 e = r + 2184 + 72 * c;
            s32 id = rds16(e + 6);
            int k = 0;
            while (k < 4 && id != rds32(keep + 4 * k)) k++;
            if (k >= 4) { wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0); }
        }
    }
    SP += 16;
    return found;
}

/* 0x80069A20 : bascule d'une commande analogique (b : +0 durée, +4 valeur, +8 s16 état, +10 s16) ; plus / minus :
 * boutons de chaque sens ; active : commandes lues. Renvoie la valeur (augmentée de moitié à la relâche d'un coup) */
static s32 omt_axisLatch(u32 b, s32 val, u32 plus, u32 minus, u32 active) {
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
    return (s32)CALL4(0x80069A20u, b, val, plus, minus);
}
static s32 iabs(s32 x) { return x < 0 ? (s32)(0u - (u32)x) : x; }

/* 0x800697D8 : commandes analogiques du rider (joueur n : boutons décalés de 16 n) passées par les bascules ; garde
 * la plus forte des deux valeurs de chaque axe */
static void omt_riderAxes(u32 r, u32 n) {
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

/* 0x80069B88 : prépare la primitive de l'ombre (texture 48 x 48 en u 96, page x 384 y 256, semi-transparente) et le
 * texte vide du chrono */
static void omt_initShadowPrim(u32 flag) {
    wr32(SHADOW_FLAG, flag ? (u32)-1 : 0);
    for (int k = 0; k < 9; k++) wr8(SHADOW_TEXT + k, rd8(S_TIME_BLANK + k));
    wr32(0x8009C334u, 0);
    wr8(SHADOW_TEXT + 4, 34);                       /* guillemet : séparateur des secondes */
    CALL1(SET_POLY_FT4, SHADOW_PRIM);
    wr8(SHADOW_PRIM + 4, 128); wr8(SHADOW_PRIM + 5, 128); wr8(SHADOW_PRIM + 6, 128);
    wr16(SHADOW_PRIM + 14, (u16)CALL2(GET_CLUT, 816, 464));
    wr16(SHADOW_PRIM + 22, (u16)CALL4(GET_TPAGE, 0, 2, 384, 256));
    u32 u = 4 * 24;
    wr8(SHADOW_PRIM + 13, 0); wr8(SHADOW_PRIM + 21, 0); wr8(SHADOW_PRIM + 29, 47); wr8(SHADOW_PRIM + 37, 47);
    wr8(SHADOW_PRIM + 12, u); wr8(SHADOW_PRIM + 20, u + 47); wr8(SHADOW_PRIM + 28, u); wr8(SHADOW_PRIM + 36, u + 47);
}

/* 0x80069CCC : vitesse du rider (distance parcourue depuis l'image précédente) ; l'affiche si show (en km/h :
 * d x 90000 / 170500 x 100 / 110) ; renvoie la distance */
static u32 omt_riderSpeed(u32 scr, u32 r, u32 show, u32 pos1, u32 pos2) {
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

/* 0x80069F34 : dessine l'ombre du rider (carré de 192 de côté sous lui, au niveau du sol) */
static void omt_drawShadow(u32 scr, u32 r, u32 shift) {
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

static void omt_riderMatrices_(void)   { SP -= 40; omt_riderMatrices(A0); SP += 40; }
static void omt_readTrickCombos_(void) { V0 = omt_readTrickCombos(A0); }
static void omt_axisLatch_(void)       { V0 = (u32)omt_axisLatch(A0, (s32)A1, A2, A3, game_arg(4)); }
static void omt_riderAxes_(void)       { SP -= 80; omt_riderAxes(A0, A1); SP += 80; }
static void omt_initShadowPrim_(void)  { SP -= 24; omt_initShadowPrim(A0); SP += 24; }
static void omt_riderSpeed_(void)      { u32 p2 = game_arg(4); SP -= 48; V0 = omt_riderSpeed(A0, A1, A2, A3, p2); SP += 48; }
static void omt_drawShadow_(void)      { omt_drawShadow(A0, A1, A2); }

/* ------------------------------------------------------------------ piste : segments et hauteur du sol
 * Segments de la piste : TRACK_SEGS, 56 octets chacun : +0/+4/+8 origine x/y/z, +12/+14/+16 s16 segments voisins
 * (-1 : aucun), +32 et +44 pointeurs vers des sous-découpages (+8 : table).
 * Sonde (p) : +4..+16 position cherchée, +20 s16 segment trouvé (-1 : aucun), +22 s16, +28 triangle du sol (4 coins
 * de 8 octets : x, y, z s16, le 4e = le 1er), +60 normale du plan (nx, ny, nz), +76 hauteur trouvée, +84 s16. */
#define TRACK_SEGS      0x8009C108u   /* pointeur : segments de la piste (56 octets) ; OMT_COURSE_OBJS dans omt_*.c */
#define SEG_SUBDIV      0x8006D224u   /* cherche dans le sous-découpage d'un segment (renvoie hauteur << 16 | n) */

/* 0x8006CF20 : hauteur du sol sous la position pos dans le segment seg ; si le triangle déjà en mémoire dans la
 * sonde contient le point, par son plan, sinon par le sous-découpage du segment (sub : choisit lequel) */
static u32 omt_groundHeight(u32 pos, s32 seg, u32 p, u32 sub) {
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

/* 0x8006E888 : hauteur du sol sous pos, dans le segment seg ou, à défaut, dans ses voisins */
static u32 omt_groundProbe(u32 pos, s32 seg, u32 p, u32 sub) {
    SP -= 56;
    u32 copy = SP + 16;
    for (int k = 0; k < 16; k += 4) wr32(copy + k, rd32(pos + k));
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    u32 h = CALL4(0x8006CF20u, copy, (u32)seg, p, sub);
    if (rds16(p + 20) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * (2 - k));
            if (nb < 0) continue;
            h = CALL4(0x8006CF20u, copy, (u32)nb, p, sub);
            if (rds16(p + 20) >= 0) break;
        }
    }
    SP += 56;
    return h;
}

/* 0x8006E79C : cherche le segment de la piste sous l'objet o (o +132 position, +148 s16 segment supposé) ; le note
 * (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) ; renvoie -1 si trouvé, 0 sinon */
static u32 omt_findSegment(u32 o) {
    SP -= 112;
    u32 p = SP + 16;                                /* sonde sur la pile du jeu */
    wr32(p + 8, 2048);
    wr16(p + 20, 0xFFFF);
    wr32(p + 0, 0); wr32(p + 4, 0); wr32(p + 12, 0);
    wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
    CALL4(0x8006E888u, o + 132, (u32)(s32)rds16(o + 148), p, 0);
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

static void omt_groundHeight_(void) { V0 = omt_groundHeight(A0, (s32)A1, A2, A3); }
static void omt_groundProbe_(void)  { V0 = omt_groundProbe(A0, (s32)A1, A2, A3); }
static void omt_findSegment_(void)  { V0 = omt_findSegment(A0); }

/* ------------------------------------------------------------------ piste : plan du sol, pente, contact */
#define RSIN            0x8001F6ACu   /* libgte rsin(angle) (4096 = 1) */
#define RCOS            0x8001F778u   /* libgte rcos(angle) */
#define RATAN2          0x80025630u   /* libgte ratan2(y, x) */
#define LAND_ON_TRACK   0x8006DE2Cu
#define GROUND_MARGIN   0x8009B188u   /* s32 : marge de hauteur sous le sol */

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

/* 0x8006E97C : projette la position de la sonde p sur le plan de son triangle ; résultat (x, y, z) dans out */
static void omt_projectOnGround(u32 p, u32 out) {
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

/* 0x8006EFE4 : pente du sol dans la direction angle (sonde p) : angle entre la hauteur ici et 256 unités plus loin */
static u32 omt_slopeAngle(u32 p, u32 angle) {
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

/* 0x8006F204 : contact du rider r avec le sol (sonde du rider en +304, à la position de la sonde ext) ; renvoie -1
 * si le rider touche le sol (vitesse +18656..+18664 annulée) ou le résultat de LAND_ON_TRACK */
static u32 omt_groundContact(u32 r, u32 cur, u32 ext) {
    u32 pos = ext + 4, p = r + 304;
    s32 seg = rds16(cur + 20);
    s32 state = rds32(cur + 80);
    s32 lift = rds32(r + 18680);
    u32 result = 0;
    wr32(ext + 80, 0);
    wr32(r + 312, 2048);
    wr16(r + 324, 0xFFFF);
    wr16(r + 326, 2);
    s32 margin = rds32(GROUND_MARGIN);
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    wr32(r + 304, 0); wr32(r + 308, 0); wr32(r + 316, 0); wr32(r + 380, 0);
    wr32(r + 328, 0); wr32(r + 388, 0); wr32(r + 384, 0);
    s32 h = (s32)CALL4(0x8006CF20u, pos, (u32)seg, p, 1);
    if (rds16(r + 324) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * k);
            if (nb < 0) continue;
            h = (s32)CALL4(0x8006CF20u, pos, (u32)nb, p, 1);
            if (rds16(p + 20) >= 0) break;
        }
        if (rds16(p + 20) < 0) return result;
    }
    s32 ground = rds32(p + 76), other = rds32(ext + 76);
    s32 flag;
    if (ground < other) {
        s32 top = rds32(pos + 4);
        if (other < top) top = other;
        s32 cy = rds32(cur + 8);
        if (state == -2 || cy < h) {
            wr32(p + 24, (u32)-1);
            wr32(ext + 80, (u32)-2);
            return result;
        }
        s32 lim = (s32)((u32)h + (u32)margin);
        flag = -1;
        if (lim >= (s32)((u32)top - (u32)lift)) {
            if (rds32(cur + 80) == 0) {
                wr32(SP + 16, 1);
                return CALL4(LAND_ON_TRACK, r, cur + 4, pos, (u32)seg);
            }
            if (lim < (s32)((u32)cy - (u32)lift)) {
                result = (u32)-1;
                wr32(r + 18656, 0); wr32(r + 18660, 0); wr32(r + 18664, 0);
            }
        }
    } else flag = -2;
    wr32(ext + 80, (u32)flag);
    return result;
}

static void omt_projectOnGround_(void) { omt_projectOnGround(A0, A1); }
static void omt_slopeAngle_(void)      { V0 = omt_slopeAngle(A0, A1); }
static void omt_groundContact_(void)   { SP -= 96; V0 = omt_groundContact(A0, A1, A2); SP += 96; }

/* ------------------------------------------------------------------ riders : caractéristiques, placement */
#define RIDER_STATS     0x800943D4u   /* 10 octets par rider : 3 notes (selon la classe), 3 notes, 3 notes, s8 */

/* 0x80064FB4 : caractéristiques de conduite du rider (r +0 : numéro du rider) pour la classe mode (1, 2..3, autre) :
 * vitesses par paliers (+4..+32), constantes (+36, +40, +48, +56), accélérations (+44, +52), virage (+60), +64,
 * +76 classe (0, 1, 2) ; renvoie mode */
static u32 omt_riderStats(u32 r, s32 mode) {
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

/* 0x80068DAC : pose l'objet o sur le sol, au point (dx, dy, dz) relatif à l'origine du segment seg : sonde copiée
 * en o +40 (88 octets, hauteur du sol en +48), segment noté comme omt_findSegment ; renvoie -1 si trouvé, 0 sinon */
static u32 omt_placeInSegment(u32 o, s32 seg, s32 dx, s32 dy, s32 dz) {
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
    u32 h = CALL4(0x8006E888u, pos, (u32)seg, p, 0);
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

static void omt_riderStats_(void)      { V0 = omt_riderStats(A0, (s32)A1); }
static void omt_placeInSegment_(void)  { V0 = omt_placeInSegment(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }

/* ------------------------------------------------------------------ préparation de la piste : éléments, lumières */
#define SPECIAL_NLISTS  0x8009B18Cu   /* s32 : nombre de listes d'éléments particuliers de la piste (0..2) */
#define SPECIAL_LISTS   0x8009B190u   /* 2 pointeurs : listes d'éléments de 20 octets (+4 : x) */
#define SPECIAL_COUNTS  0x8009B198u   /* 2 x s32 : nombre d'éléments de chaque liste */
#define GS_SET_FLAT_LIGHT 0x8002EF40u /* libgs GsSetFlatLight(id, GsF_LIGHT *) */
#define GS_SET_AMBIENT  0x8002F710u   /* libgs GsSetAmbient(r, g, b) */
#define GS_SET_LIGHT_MODE 0x8002F504u /* libgs GsSetLightMode(mode) */
#define GS_SET_FOG_PARAM 0x8002F590u  /* libgs GsSetFogParam(GsFOGPARAM *) */
#define SCENE_LIGHTS    0x8009221Cu   /* 16 x 12 octets : couleurs des 3 lumières (r, g, b, ambiante) par décor */
#define LIGHTS          0x8009C2E8u   /* 3 GsF_LIGHT de 16 octets (vx, vy, vz, r, g, b) */
#define FOG_ON          0x8009C510u   /* s32 : brouillard (décor 6) */

/* 0x8006B5F0 : éléments particuliers de la piste course (pistes 3, 5, 9, 15) et marge sous le sol ; en miroir
 * (mirror == -1), leurs x sont inversés */
static void omt_setupCourseSpecials(s32 course, s32 mirror) {
    wr32(GROUND_MARGIN, (course == 0 || course == 9 || course == 15) ? 32767 : 512);
    switch (course) {
    case 3:
        wr32(SPECIAL_LISTS, 0x800944B8u);
        wr32(SPECIAL_COUNTS, 2); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 5:
        wr32(SPECIAL_LISTS, 0x800944E0u); wr32(SPECIAL_LISTS + 4, 0x80094544u);
        wr32(SPECIAL_COUNTS + 4, 6); wr32(SPECIAL_COUNTS, (u32)course); wr32(SPECIAL_NLISTS, 2);
        break;
    case 9:
        wr32(SPECIAL_LISTS, 0x800945BCu);
        wr32(SPECIAL_COUNTS, 3); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 15:
        wr32(SPECIAL_LISTS, 0x800945F8u); wr32(SPECIAL_LISTS + 4, 0x80094648u);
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

/* 0x80063264 : lumières du décor scene (3 lumières plates, ambiante) ; brouillard pour le décor 6 */
static void omt_setupLights(s32 scene) {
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

static void omt_setupCourseSpecials_(void) { omt_setupCourseSpecials((s32)A0, (s32)A1); }
static void omt_setupLights_(void)         { omt_setupLights((s32)A0); }
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4 0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define GS_INIT_COORD2  0x8002E628u   /* libgs GsInitCoordinate2(super, GsCOORDINATE2 *) */
#define OMT_COURSE     0x8009C36Cu   /* pointeur : description de la course (+20 s16 : piste) */
#define MIRROR          0x800942DCu   /* s32 : -1 si la piste est en miroir (OMT_FX_PARAM dans omt_*.c) */

/* 0x8006352C : monte le décor de la piste : un repère (GsCOORDINATE2) par segment, à son origine ; objets du modèle
 * (GsDOBJ2) reliés à leur segment (6 numéros par segment, +32..+52) ; en miroir, éléments particuliers inversés */
static void omt_buildTrackModel(u32 model, u32 segs, s32 n) {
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
        CALL2(0x8006B5F0u, (u32)(s32)rds16(rd32(OMT_COURSE) + 20), (u32)-1);   /* omt_setupCourseSpecials */
        CALL0(0x80073AB0u);
        CALL1(0x8007EC94u, rd32(0x8009B0C0u));
        u32 c = rd32(SEG_BUF2);
        for (s32 i = 0; i < n; i++, c += 80) {
            u32 sg = segs + 56 * i;
            wr32(c + 24, rd32(sg + 0));
            wr32(c + 28, rd32(sg + 4));
            wr32(c + 0, 0);
            wr32(c + 32, rd32(sg + 8));
        }
    } else CALL2(0x8006B5F0u, (u32)(s32)rds16(rd32(OMT_COURSE) + 20), 0);
}
static void omt_buildTrackModel_(void) { SP -= 88; omt_buildTrackModel(A0, A1, (s32)A2); SP += 88; }

/* ------------------------------------------------------------------ affichage de la course (chronos) */
#define HUD_SPRITE_A    0x8009C338u   /* s32 : numéro du premier sprite du tableau de bord */
#define HUD_GAUGES      0x8009C120u   /* pointeur : jauges du tableau de bord (+4 n : par palier, +12, +48) */
#define HUD_TOTAL_TIME  0x80076C80u   /* affiche un temps (écran, x, y, temps, couleur) */
#define HUD_MODE_LABEL  0x80074FA8u   /* affiche l'intitulé du mode */
#define HUD_TIME_BIG    0x80076390u   /* affiche le temps courant en grand */
#define HUD_TIME_SMALL  0x80076B10u   /* affiche un temps intermédiaire */
#define HUD_DRAW_TEXT   0x8008FE00u   /* écrit un texte (table d'ordre, police, texte, x, y, …) */
#define HUD_GAUGE       0x8007709Cu
#define HUD_COUNTER     0x80075240u
#define SCORE_OF_COURSE 0x8005F45Cu   /* convertit le total des figures en score selon la piste */

/* somme des points (+20) de n figures de 52 octets */
static u32 tricks_total(u32 list, s32 n) {
    u32 s = 0;
    for (s32 k = 0; k < n; k++) s += rd32(list + 52 * k + 20);
    return s;
}

/* 0x8006B0CC : tableau de bord de la course : temps (times : n temps de passage cumulés), total des figures
 * (list, nlist), selon mode (0 : course ; 2, 3, 4 : épreuves à points) ; puis jauge et compteur */
static void omt_drawRaceHud(u32 scr, u32 times, s32 n, u32 list) {
    s32 nlist = (s32)game_arg(4), x = (s32)game_arg(5), y = (s32)game_arg(6), mode = (s32)game_arg(7);
    u32 extra = game_arg(8);
    SP -= 104;
    s32 last = n < 4 ? n : 3;
    if (mode == 2 || mode == 3 || mode == 4) {
        u32 score;
        if (mode == 2) score = extra;
        else if (mode == 3) score = tricks_total(list, nlist);
        else score = CALL4(SCORE_OF_COURSE, (u32)(s32)rds16(rd32(OMT_COURSE) + 20), tricks_total(list, nlist),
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
static void omt_drawRaceHud_(void) { omt_drawRaceHud(A0, A1, (s32)A2, A3); }

const GameFn game_omt_de_sbc1_b[] = {
    { 0x8006321C, 18, 0xED18EE7D, omt_resetRecord_,       "omt_resetRecord",       0,      18 },
    { 0x80063264,146, 0x8241B124, omt_setupLights_,       "omt_setupLights",       0,      961 },
    { 0x800634AC, 10, 0xE774814C, omt_ringInit_,          "omt_ringInit",          0,      10 },
    { 0x800634D4, 22, 0x0E839C87, omt_80063780_,          "omt_80063780",          0,      1143 },
    { 0x8006352C,203, 0x42595330, omt_buildTrackModel_,   "omt_buildTrackModel",   0,      47074 },
    { 0x80063DC8, 79, 0xD08E9FA4, omt_resetRider_,        "omt_resetRider",        0,      109 },
    { 0x80064694,108, 0xC4CE3779, omt_initTrackObjects_,  "omt_initTrackObjects",  0,      39319 },
    { 0x80064844, 50, 0xF181231B, omt_spawnSegment_,      "omt_spawnSegment",      0,      33488 },
    { 0x8006490C, 69, 0x66E9AEDC, omt_poolAlloc_,         "omt_poolAlloc",         OUT_V0, 266 },
    { 0x80064A20,118, 0xC1CADDF2, omt_mirrorTextures_,    "omt_mirrorTextures",    0,      69 },
    { 0x80064D74,142, 0xC5BEEC86, omt_anim_set_,     "omt_anim_set",     0,      3901 },
    { 0x80064FB4,255, 0xC6BDDF46, omt_riderStats_,        "omt_riderStats",        OUT_V0, 171 },
    { 0x80068C14,102, 0xE2B1F910, omt_riderMatrices_,     "omt_riderMatrices",     0,      624 },
    { 0x80068DAC,133, 0xFF3E7823, omt_placeInSegment_,    "omt_placeInSegment",    OUT_V0, 1547 },
    { 0x80069480, 36, 0xBE4022B1, omt_8006A1EC_,          "omt_8006A1EC",          0,      36 },
    { 0x80069510, 22, 0xBB86174E, omt_checksum_,          "omt_checksum",          OUT_V0, 22 },
    { 0x80069568,156, 0xD2079A84, omt_readTrickCombos_,   "omt_readTrickCombos",   OUT_V0, 588 },
    { 0x800697D8,146, 0x929B28F5, omt_riderAxes_,         "omt_riderAxes",         0,      196 },
    { 0x80069A20, 77, 0xE80F2E64, omt_axisLatch_,         "omt_axisLatch",         OUT_V0, 20 },
    { 0x80069B88, 81, 0xDBA4A45D, omt_initShadowPrim_,    "omt_initShadowPrim",    0,      136 },
    { 0x80069CCC, 75, 0x354C759F, omt_riderSpeed_,        "omt_riderSpeed",        OUT_V0, 122 },
    { 0x80069F34,156, 0x0D0AA19D, omt_drawShadow_,        "omt_drawShadow",        0,      429 },
    { 0x8006B0CC,208, 0x1D695340, omt_drawRaceHud_,       "omt_drawRaceHud",       0,       50 },
    { 0x8006B5F0,133, 0x4CF4518B, omt_setupCourseSpecials_, "omt_setupCourseSpecials", 0,    35 },
    { 0x8006CF20,193, 0x017C4672, omt_groundHeight_,      "omt_groundHeight",      OUT_V0, 660 },
    { 0x8006E79C, 59, 0xF8EA25EF, omt_findSegment_,       "omt_findSegment",       OUT_V0, 1327 },
    { 0x8006E888, 61, 0x285C210F, omt_groundProbe_,       "omt_groundProbe",       OUT_V0, 850 },
    { 0x8006E97C,151, 0x6C1E6CC7, omt_projectOnGround_,   "omt_projectOnGround",   0,      225 },
    { 0x8006EFE4,136, 0x5246AE7F, omt_slopeAngle_,        "omt_slopeAngle",        OUT_V0, 260 },
    { 0x8006F204,147, 0xFC9B7AB4, omt_groundContact_,     "omt_groundContact",     OUT_V0, 348 },
    { 0 } };
