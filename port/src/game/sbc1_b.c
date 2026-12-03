/* Overlay SBC1.BIN (la course : descente, riders, piste), fonctions de 0x80062C28 à 0x8006FF70 environ.
 * Chargé à 0x8005AEA8 ; les adresses 0x8008xxxx/0x8009xxxx sont les données et variables de l'overlay. */
#include "../game.h"

#define AT     (P->cpu.r[1])
#define OUT_AT (1u << 1)

/* --- fonctions de l'exe */
#define MALLOC          0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */
#define VSYNC           0x8003BE30u
#define DRAW_SYNC       0x800298B8u
#define LOAD_IMAGE      0x80029B7Cu
#define STORE_IMAGE     0x80029BE0u
/* --- fonctions de l'overlay */
#define SBC1_8007A680   0x8007A680u   /* dessin (primitives prises à GS_PACKET_P) */
#define SBC1_800601E0   0x800601E0u

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */

/* --- variables de l'overlay */
#define COURSE_INFO     0x8008FDACu   /* pointeur : description de la piste (+8 : nombre de segments) */
#define RACE_INFO       0x8008FDB0u   /* pointeur : description de la course (+4 : nombre de …) */
#define RACE_FLAGS      0x80090DCCu   /* u32 : drapeaux d'état de la course (bit 1, bit 4…) */
#define SEG_BUF         0x80090DECu   /* tampon réservé : 16 octets par segment de piste */
#define SEG_BUF2        0x80090FF0u   /* tampon réservé : 80 octets par … */
#define REC_NAME        0x80090FF4u   /* pointeur vers le nom du fichier d'enregistrement (débogage) */
#define S_REC_FILE      0x8008AC38u   /* "d:\cb2data\record\rec_cb2.uep" */

/* 0x80063418 : réserve les deux tampons de la piste ; renvoie -1 si tout est réservé, 0 sinon */
static u32 sbc1_allocTrackBuffers(void) {
    u32 nseg = rd32(rd32(COURSE_INFO) + 8);
    u32 n = rd16(rd32(RACE_INFO) + 4);
    u32 p = CALL1(MALLOC, nseg << 4);
    wr32(SEG_BUF, p);
    if (!p) return 0;
    p = CALL1(MALLOC, n * 80);
    wr32(SEG_BUF2, p);
    return p ? (u32)-1 : 0;
}
static void sbc1_allocTrackBuffers_(void) {
    SP -= 24;                  /* cadre de pile de l'origine */
    V0 = sbc1_allocTrackBuffers();
    SP += 24;
    AT = 0x80090000u;          /* l'origine laisse at sur la page des variables de l'overlay (lui at, 0x8009) */
}

/* 0x800634C8 : remet à zéro l'état de l'enregistrement (rejeu) de la course */
static void sbc1_resetRecord(void) {
    wr32(RACE_FLAGS, 0);
    wr32(0x80091018u, 0);
    wr32(0x80091020u, 0);
    wr32(0x80091078u, 0);
    wr32(0x80091010u, 0);
    wr32(0x80091014u, 0);
    wr32(REC_NAME, S_REC_FILE);
}

/* 0x80063758 : prépare un tampon tournant (2^shift mots à partir de base) */
static void sbc1_ringInit(u32 ring, u32 base, u32 shift) {
    wr32(ring + 4, base);
    wr32(ring, shift);
    wr32(ring + 16, base + (4u << (shift & 31)) - 4);   /* dernier mot */
    wr32(ring + 8, 0);
    wr32(ring + 12, 0);
}

/* 0x80063780 */
static void sbc1_80063780(u32 obj) {
    u32 sub = rd32(obj + 0x6D8);
    wr32(0x800911D0u, 0);
    CALL2(0x8002E628u, 0, sub + 52);
    CALL2(SBC1_800601E0, obj, 0);
    CALL1(0x8002F830u, sub + 12);
}

/* 0x80065244 : fonction vide */
static void sbc1_nop(void) { }

/* 0x8006BB44 : dessine un élément dans l'entrée 3 de la table d'ordre de l'écran courant */
static void sbc1_8006BB44(u32 screen, u32 a, u32 b) {
    wr32(GS_PACKET_P, CALL4(SBC1_8007A680, rd32(screen + 4) + 12, rd32(GS_PACKET_P), a, b));
}

/* 0x8006A27C : somme de contrôle d'un enregistrement (7 octets et 4 demi-mots) */
static u32 sbc1_checksum(u32 r) {
    u32 s = rd8(r) + rd8(r + 1) + rd8(r + 2) + rd8(r + 4) + rd8(r + 5) + rd8(r + 3) + rd8(r + 6);
    s += (u32)(s32)rds16(r + 10) + (u32)(s32)rds16(r + 12) + (u32)(s32)rds16(r + 14) + rd16(r + 16);
    return s;
}

/* 0x8006A1EC : remet à zéro un enregistrement ; les valeurs en +10 et +12 sont divisées par 3 */
static void sbc1_8006A1EC(u32 r) {
    wr16(r + 10, (u16)(rds16(r + 10) / 3));
    wr16(r + 12, (u16)(rds16(r + 12) / 3));
    wr16(r + 14, 0);
    wr8(r + 4 + (rd8(r + 5) != 0), 0);
    wr8(r + 3, 0); wr8(r + 6, 0); wr8(r + 7, 0); wr8(r + 1, 0); wr8(r + 8, 0); wr8(r + 2, 0);
    wr16(r + 32, 0); wr16(r + 34, 0);
    wr16(r + 28, 0xFFFF); wr16(r + 30, 0xFFFF);
    wr16(r + 38, 0);
}

/* 0x80064050 : remet à zéro l'état d'un rider (début de course) ; flag : orientation de départ */
static void sbc1_resetRider(u32 r, u32 flag) {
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

static void sbc1_resetRecord_(void)       { sbc1_resetRecord(); }
static void sbc1_ringInit_(void)          { sbc1_ringInit(A0, A1, A2); }
static void sbc1_80063780_(void)          { SP -= 32; sbc1_80063780(A0); SP += 32; }
static void sbc1_8006BB44_(void)          { SP -= 24; sbc1_8006BB44(A0, A1, A2); SP += 24; }
static void sbc1_checksum_(void)          { V0 = sbc1_checksum(A0); }
static void sbc1_8006A1EC_(void)          { sbc1_8006A1EC(A0); }
static void sbc1_resetRider_(void)        { sbc1_resetRider(A0, A1); }

/* ------------------------------------------------------------------ objets du décor de la piste
 * Gestionnaire (m) : +12 table d'ordre ou contexte de dessin, +16/+20/+24 réserve d'objets (liste, …), +432 table
 * de description des objets, puis par segment k (1..100) : +28+4k liste des objets à poser, +436+4k leur nombre,
 * +840+4k numéro du premier ; +1244 segment chargé (-1 : aucun), +1248 dernier segment, +1252 prochain objet,
 * +1256 sens du chargement, +1260 s16 valeur rendue à l'objet réservé, +1264 objet réservé.
 * Réserve (liste) : +0 entrées de 24 octets (+4 : objet ; objet +0 état, +28 valeur, +72 propriétaire), +4 nombre. */
#define OBJ_POOL_INIT   0x80089944u   /* prépare la réserve d'objets */
#define OBJ_SPAWN       0x80089AB8u   /* pose les objets d'une entrée ; renvoie la suite de la liste */
#define OBJ_DESPAWN     0x8008A534u   /* retire les objets d'une entrée */
#define TRACK_OBJ_LIST  0x8008FDA0u   /* pointeur : listes d'objets par segment (piste normale) */
#define TRACK_OBJ_LIST2 0x8008FDA4u   /* pointeur : listes d'objets (autre variante, indexée par TRACK_OBJ_MAP) */
#define TRACK_OBJ_MAP   0x8008C89Cu   /* u8[101] : numéro de liste pour chaque segment */
#define OBJ_DESC_A      0x8008C7CCu   /* descriptions des objets (variante sans a3) */
#define OBJ_DESC_B      0x8008C7FCu   /* descriptions des objets (variante avec a3) */
#define OBJ_CTX_0       0x8008FDB8u
#define OBJ_CTX_1       0x8008FDC0u

/* appelle OBJ_SPAWN / OBJ_DESPAWN (6 arguments : les deux derniers sur la pile) */
static u32 obj_call(u32 fn, u32 index, u32 list, u32 m, u32 mode) {
    wr32(SP + 16, rd32(m + 12));                /* dans le cadre de l'appelante */
    wr32(SP + 20, mode);
    return CALL4(fn, index, list, m, rd32(m + 432));
}

/* 0x80064B94 : réserve le premier objet libre de la réserve pour owner ; il doit être le seul libre (sinon
 * drapeau 0x10 + nombre de libres << 16 dans RACE_FLAGS), et s'il n'y en a aucun, drapeau 2 ; renvoie l'objet ou 0 */
static u32 sbc1_poolAlloc(u32 pool, u32 owner, u32 a, u32 b) {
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

/* 0x80064ACC : pose les objets du segment seg, puis réserve un objet pour owner */
static void sbc1_spawnSegment(u32 m, u32 owner, u32 seg, u32 a, u32 b) {
    u32 e = m + 4 * seg;
    u32 list = rd32(rd32(e + 28));
    s32 n = rds32(e + 436);
    u32 first = rd32(e + 840);
    for (s32 i = 0; i < n; i++) list = obj_call(OBJ_SPAWN, first + i, list, m, 0);
    u32 obj = CALL4(0x80064B94u, m, owner, a, b);
    wr32(m + 1264, obj);
    wr16(m + 1260, (u16)rd32(obj + 28));
}

/* 0x8006491C : prépare le gestionnaire des objets de la piste (variant : 0 ou 1, choisit le contexte) */
static void sbc1_initTrackObjects(u32 m, u32 owner, u32 variant, u32 alt) {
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
    CALL4(0x80064ACCu, m, owner, 1, (u32)a);
}

/* 0x8006500C : pose l'animation n° seg du bloc d'animation m (rider + 484) : modes 1, 2 : applique les pistes des
 * images suivantes (jusqu'à upto ; 0 : une seule), mode 3 : revient d'une image */
static void sbc1_anim_set(u32 m, s32 seg, s32 mode, s32 upto) {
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

static void sbc1_poolAlloc_(void)         { V0 = sbc1_poolAlloc(A0, A1, A2, A3); }
static void sbc1_spawnSegment_(void)      { u32 b = game_arg(4); SP -= 64; sbc1_spawnSegment(A0, A1, A2, A3, b); SP += 64; }
static void sbc1_initTrackObjects_(void)  { SP -= 48; sbc1_initTrackObjects(A0, A1, A2, A3); SP += 48; }
static void sbc1_anim_set_(void)     { SP -= 64; sbc1_anim_set(A0, (s32)A1, (s32)A2, (s32)A3); SP += 64; }

/* ------------------------------------------------------------------ textures en miroir */
#define FLIP_IMAGE8     0x80013A34u   /* retourne une image 8 bits de 2 x 4096 octets (lignes de 2048 octets ?) */
#define FLIP_IMAGE4     0x80013A90u   /* même chose pour une image 4 bits (quartets échangés) */
#define MIRROR_RECTS    0x8008B2A4u   /* 4 RECT (8 octets) : textures 8 bits A, B, puis 4 bits A, B */

/* retourne une texture de la mémoire vidéo : copie en RAM, retournement, renvoi */
static void mirror_rect(u32 rect, u32 buf, u32 flip) {
    CALL2(STORE_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    CALL1(flip, buf);
    CALL2(LOAD_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
}

/* 0x80064CA8 : retourne en miroir les textures du décor (piste en miroir) ; a == -1 : groupe A, b == -1 : groupe B */
static void sbc1_mirrorTextures(s32 a, s32 b) {
    SP -= 8272;
    u32 rects = SP + 16, buf = SP + 48;          /* 4 RECT copiés sur la pile, puis 8 Ko de tampon */
    for (int k = 0; k < 32; k++) wr8(rects + k, rd8(MIRROR_RECTS + k));
    if (a == -1) { mirror_rect(rects, buf, FLIP_IMAGE8); mirror_rect(rects + 16, buf, FLIP_IMAGE4); }
    if (b == -1) { mirror_rect(rects + 8, buf, FLIP_IMAGE8); mirror_rect(rects + 24, buf, FLIP_IMAGE4); }
    SP += 8272;
}
static void sbc1_mirrorTextures_(void) { sbc1_mirrorTextures((s32)A0, (s32)A1); }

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
#define DISTANCE2D      0x80087F24u   /* sqrt(dx² + dz²), arrondie */
#define DRAW_SPEED      0x80076B6Cu   /* affiche la vitesse (table d'ordre, valeur, position, …) */
#define DRAW_SPEED_UNIT 0x80075CD0u   /* affiche l'unité de la vitesse */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets, exe) : matrice unité */
#define GS_WSMATRIX     0x80059220u   /* MATRIX (exe) : monde -> écran courante (GsWSMATRIX) */
#define KEYMAP          0x8008E9DCu   /* u16[] : masque de boutons de chaque commande du rider */
#define TRICK_LINKS     0x8008C970u   /* 5 x (s16 figure, s16 figure qui peut l'enchaîner) */
#define SHADOW_PRIM     0x8008FE40u   /* POLY_FT4 modèle de l'ombre des riders (40 octets) */
#define SHADOW_TEXT     0x8008FE68u   /* texte du chrono (9 octets) */
#define SHADOW_FLAG     0x8008FE78u
#define S_TIME_BLANK    0x8008B4E0u   /* chrono vide (tirets) */
#define SHADOW_V3       0x8008B4ECu   /* 4e sommet de l'ombre (SVECTOR, données de l'overlay) */

static u32 keymask(u32 cmd, u32 held, u32 shift) { return held & (u32)rd16(KEYMAP + cmd) << (shift & 31); }

/* 0x80068E78 : calcule les matrices du corps (+396) et de la planche (+3164) à partir des angles du rider */
static void sbc1_riderMatrices(u32 r) {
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

/* 0x8006A2D4 : suit les 13 combinaisons de boutons des figures (chacune : +0 u8 attente, +1 u8 attente maximale,
 * +2 u8 étape, +3 u8 nombre d'étapes, +4 s16 état (-1 : faite), +6 s16 figure, +8 u32 boutons de chaque étape) ;
 * renvoie la figure faite (ou tenue), 0 sinon. Une figure faite efface les combinaisons en cours, sauf celles qui
 * peuvent l'enchaîner (TRICK_LINKS). */
static u32 sbc1_readTrickCombos(u32 r) {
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

/* 0x8006A78C : bascule d'une commande analogique (b : +0 durée, +4 valeur, +8 s16 état, +10 s16) ; plus / minus :
 * boutons de chaque sens ; active : commandes lues. Renvoie la valeur (augmentée de moitié à la relâche d'un coup) */
static s32 sbc1_axisLatch(u32 b, s32 val, u32 plus, u32 minus, u32 active) {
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
    return (s32)CALL4(0x8006A78Cu, b, val, plus, minus);
}
static s32 iabs(s32 x) { return x < 0 ? (s32)(0u - (u32)x) : x; }

/* 0x8006A544 : commandes analogiques du rider (joueur n : boutons décalés de 16 n) passées par les bascules ; garde
 * la plus forte des deux valeurs de chaque axe */
static void sbc1_riderAxes(u32 r, u32 n) {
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

/* 0x8006A8F4 : prépare la primitive de l'ombre (texture 48 x 48 en u 96, page x 384 y 256, semi-transparente) et le
 * texte vide du chrono */
static void sbc1_initShadowPrim(u32 flag) {
    wr32(SHADOW_FLAG, flag ? (u32)-1 : 0);
    for (int k = 0; k < 9; k++) wr8(SHADOW_TEXT + k, rd8(S_TIME_BLANK + k));
    wr32(0x80090FFCu, 0);
    wr8(SHADOW_TEXT + 4, 34);                       /* guillemet : séparateur des secondes */
    CALL1(SET_POLY_FT4, SHADOW_PRIM);
    wr8(SHADOW_PRIM + 4, 128); wr8(SHADOW_PRIM + 5, 128); wr8(SHADOW_PRIM + 6, 128);
    wr16(SHADOW_PRIM + 14, (u16)CALL2(GET_CLUT, 816, 464));
    wr16(SHADOW_PRIM + 22, (u16)CALL4(GET_TPAGE, 0, 2, 384, 256));
    u32 u = 4 * 24;
    wr8(SHADOW_PRIM + 13, 0); wr8(SHADOW_PRIM + 21, 0); wr8(SHADOW_PRIM + 29, 47); wr8(SHADOW_PRIM + 37, 47);
    wr8(SHADOW_PRIM + 12, u); wr8(SHADOW_PRIM + 20, u + 47); wr8(SHADOW_PRIM + 28, u); wr8(SHADOW_PRIM + 36, u + 47);
}

/* 0x8006AA38 : vitesse du rider (distance parcourue depuis l'image précédente) ; l'affiche si show (en km/h :
 * d x 90000 / 170500 x 100 / 110) ; renvoie la distance */
static u32 sbc1_riderSpeed(u32 scr, u32 r, u32 show, u32 pos1, u32 pos2) {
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

/* 0x8006ACA0 : dessine l'ombre du rider (carré de 192 de côté sous lui, au niveau du sol) */
static void sbc1_drawShadow(u32 scr, u32 r, u32 shift) {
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
        wr32(p, (rd32(p) & 0xff000000) | (rd32(ent) & 0x00ffffff));
        ent = rd32(scr + 4) + off;
        wr32(ent, (rd32(ent) & 0xff000000) | (p & 0x00ffffff));
        p += 40;
    }
    wr32(GS_PACKET_P, p);
    CALL0(POP_MATRIX);
    SP += 120;
}

static void sbc1_riderMatrices_(void)   { SP -= 40; sbc1_riderMatrices(A0); SP += 40; }
static void sbc1_readTrickCombos_(void) { V0 = sbc1_readTrickCombos(A0); }
static void sbc1_axisLatch_(void)       { V0 = (u32)sbc1_axisLatch(A0, (s32)A1, A2, A3, game_arg(4)); }
static void sbc1_riderAxes_(void)       { SP -= 80; sbc1_riderAxes(A0, A1); SP += 80; }
static void sbc1_initShadowPrim_(void)  { SP -= 24; sbc1_initShadowPrim(A0); SP += 24; }
static void sbc1_riderSpeed_(void)      { u32 p2 = game_arg(4); SP -= 48; V0 = sbc1_riderSpeed(A0, A1, A2, A3, p2); SP += 48; }
static void sbc1_drawShadow_(void)      { sbc1_drawShadow(A0, A1, A2); }

/* ------------------------------------------------------------------ piste : segments et hauteur du sol
 * Segments de la piste : TRACK_SEGS, 56 octets chacun : +0/+4/+8 origine x/y/z, +12/+14/+16 s16 segments voisins
 * (-1 : aucun), +32 et +44 pointeurs vers des sous-découpages (+8 : table).
 * Sonde (p) : +4..+16 position cherchée, +20 s16 segment trouvé (-1 : aucun), +22 s16, +28 triangle du sol (4 coins
 * de 8 octets : x, y, z s16, le 4e = le 1er), +60 normale du plan (nx, ny, nz), +76 hauteur trouvée, +84 s16. */
#define TRACK_SEGS      0x80090DD0u   /* pointeur : segments de la piste (56 octets) ; SBC1_COURSE_OBJS dans sbc1_*.c */
#define SEG_SUBDIV      0x8006DF90u   /* cherche dans le sous-découpage d'un segment (renvoie hauteur << 16 | n) */

/* 0x8006DC8C : hauteur du sol sous la position pos dans le segment seg ; si le triangle déjà en mémoire dans la
 * sonde contient le point, par son plan, sinon par le sous-découpage du segment (sub : choisit lequel) */
static u32 sbc1_groundHeight(u32 pos, s32 seg, u32 p, u32 sub) {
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

/* 0x8006F5F4 : hauteur du sol sous pos, dans le segment seg ou, à défaut, dans ses voisins */
static u32 sbc1_groundProbe(u32 pos, s32 seg, u32 p, u32 sub) {
    SP -= 56;
    u32 copy = SP + 16;
    for (int k = 0; k < 16; k += 4) wr32(copy + k, rd32(pos + k));
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    u32 h = CALL4(0x8006DC8Cu, copy, (u32)seg, p, sub);
    if (rds16(p + 20) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * (2 - k));
            if (nb < 0) continue;
            h = CALL4(0x8006DC8Cu, copy, (u32)nb, p, sub);
            if (rds16(p + 20) >= 0) break;
        }
    }
    SP += 56;
    return h;
}

/* 0x8006F508 : cherche le segment de la piste sous l'objet o (o +132 position, +148 s16 segment supposé) ; le note
 * (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) ; renvoie -1 si trouvé, 0 sinon */
static u32 sbc1_findSegment(u32 o) {
    SP -= 112;
    u32 p = SP + 16;                                /* sonde sur la pile du jeu */
    wr32(p + 8, 2048);
    wr16(p + 20, 0xFFFF);
    wr32(p + 0, 0); wr32(p + 4, 0); wr32(p + 12, 0);
    wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
    CALL4(0x8006F5F4u, o + 132, (u32)(s32)rds16(o + 148), p, 0);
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
#define TRICK_NAMES     0x8008CA90u   /* pointeurs vers les noms des figures */
#define SPIN_NAMES      0x8008CAC4u   /* pointeurs vers les noms des rotations (sens, avant / arrière) */
#define S_FAKIE_TO      0x8008B694u   /* "Fakie to " */
#define S_BACKSIDE      0x8008B6A0u   /* "BackSide " */
#define S_DEG           0x8008B6ACu   /* "%d " */
#define S_TO            0x8008B6B0u   /* " to " */

/* 0x8006B944 : écrit le nom de la figure t dans out (rotation : « Fakie to », « BackSide », sens, degrés ; sinon
 * figure ou enchaînement « A to B ») sans espaces à la fin ; renvoie sa longueur */
static u32 sbc1_trickName(u32 t, u32 out, u32 grab) {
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

static void sbc1_groundHeight_(void) { V0 = sbc1_groundHeight(A0, (s32)A1, A2, A3); }
static void sbc1_groundProbe_(void)  { V0 = sbc1_groundProbe(A0, (s32)A1, A2, A3); }
static void sbc1_findSegment_(void)  { V0 = sbc1_findSegment(A0); }
static void sbc1_trickName_(void)    { V0 = sbc1_trickName(A0, A1, A2); }

/* ------------------------------------------------------------------ piste : plan du sol, pente, contact */
#define RSIN            0x8001F6ACu   /* libgte rsin(angle) (4096 = 1) */
#define RCOS            0x8001F778u   /* libgte rcos(angle) */
#define RATAN2          0x80025630u   /* libgte ratan2(y, x) */
#define LAND_ON_TRACK   0x8006EB98u
#define GROUND_MARGIN   0x8008FE80u   /* s32 : marge de hauteur sous le sol */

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

/* 0x8006F6E8 : projette la position de la sonde p sur le plan de son triangle ; résultat (x, y, z) dans out */
static void sbc1_projectOnGround(u32 p, u32 out) {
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

/* 0x8006FD50 : pente du sol dans la direction angle (sonde p) : angle entre la hauteur ici et 256 unités plus loin */
static u32 sbc1_slopeAngle(u32 p, u32 angle) {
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

/* 0x8006FF70 : contact du rider r avec le sol (sonde du rider en +304, à la position de la sonde ext) ; renvoie -1
 * si le rider touche le sol (vitesse +18656..+18664 annulée) ou le résultat de LAND_ON_TRACK */
static u32 sbc1_groundContact(u32 r, u32 cur, u32 ext) {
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
    s32 h = (s32)CALL4(0x8006DC8Cu, pos, (u32)seg, p, 1);
    if (rds16(r + 324) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * k);
            if (nb < 0) continue;
            h = (s32)CALL4(0x8006DC8Cu, pos, (u32)nb, p, 1);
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

static void sbc1_projectOnGround_(void) { sbc1_projectOnGround(A0, A1); }
static void sbc1_slopeAngle_(void)      { V0 = sbc1_slopeAngle(A0, A1); }
static void sbc1_groundContact_(void)   { SP -= 96; V0 = sbc1_groundContact(A0, A1, A2); SP += 96; }

/* ------------------------------------------------------------------ riders : caractéristiques, placement */
#define RIDER_STATS     0x8008C9FCu   /* 10 octets par rider : 3 notes (selon la classe), 3 notes, 3 notes, s8 */

/* 0x8006524C : caractéristiques de conduite du rider (r +0 : numéro du rider) pour la classe mode (1, 2..3, autre) :
 * vitesses par paliers (+4..+32), constantes (+36, +40, +48, +56), accélérations (+44, +52), virage (+60), +64,
 * +76 classe (0, 1, 2) ; renvoie mode */
static u32 sbc1_riderStats(u32 r, s32 mode) {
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

/* 0x80069010 : pose l'objet o sur le sol, au point (dx, dy, dz) relatif à l'origine du segment seg : sonde copiée
 * en o +40 (88 octets, hauteur du sol en +48), segment noté comme sbc1_findSegment ; renvoie -1 si trouvé, 0 sinon */
static u32 sbc1_placeInSegment(u32 o, s32 seg, s32 dx, s32 dy, s32 dz) {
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
    u32 h = CALL4(0x8006F5F4u, pos, (u32)seg, p, 0);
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

static void sbc1_riderStats_(void)      { V0 = sbc1_riderStats(A0, (s32)A1); }
static void sbc1_placeInSegment_(void)  { V0 = sbc1_placeInSegment(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }

/* ------------------------------------------------------------------ préparation de la piste : éléments, lumières */
#define SPECIAL_NLISTS  0x8008FE84u   /* s32 : nombre de listes d'éléments particuliers de la piste (0..2) */
#define SPECIAL_LISTS   0x8008FE88u   /* 2 pointeurs : listes d'éléments de 20 octets (+4 : x) */
#define SPECIAL_COUNTS  0x8008FE90u   /* 2 x s32 : nombre d'éléments de chaque liste */
#define GS_SET_FLAT_LIGHT 0x8002EF40u /* libgs GsSetFlatLight(id, GsF_LIGHT *) */
#define GS_SET_AMBIENT  0x8002F710u   /* libgs GsSetAmbient(r, g, b) */
#define GS_SET_LIGHT_MODE 0x8002F504u /* libgs GsSetLightMode(mode) */
#define GS_SET_FOG_PARAM 0x8002F590u  /* libgs GsSetFogParam(GsFOGPARAM *) */
#define SCENE_LIGHTS    0x8008AC58u   /* 16 x 12 octets : couleurs des 3 lumières (r, g, b, ambiante) par décor */
#define LIGHTS          0x80090FB0u   /* 3 GsF_LIGHT de 16 octets (vx, vy, vz, r, g, b) */
#define FOG_ON          0x800911D8u   /* s32 : brouillard (décor 6) */

/* 0x8006C35C : éléments particuliers de la piste course (pistes 3, 5, 9, 15) et marge sous le sol ; en miroir
 * (mirror == -1), leurs x sont inversés */
static void sbc1_setupCourseSpecials(s32 course, s32 mirror) {
    wr32(GROUND_MARGIN, (course == 0 || course == 9 || course == 15) ? 32767 : 512);
    switch (course) {
    case 3:
        wr32(SPECIAL_LISTS, 0x8008CAE0u);
        wr32(SPECIAL_COUNTS, 2); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 5:
        wr32(SPECIAL_LISTS, 0x8008CB08u); wr32(SPECIAL_LISTS + 4, 0x8008CB6Cu);
        wr32(SPECIAL_COUNTS + 4, 6); wr32(SPECIAL_COUNTS, (u32)course); wr32(SPECIAL_NLISTS, 2);
        break;
    case 9:
        wr32(SPECIAL_LISTS, 0x8008CBE4u);
        wr32(SPECIAL_COUNTS, 3); wr32(SPECIAL_COUNTS + 4, 0); wr32(SPECIAL_NLISTS, 1);
        break;
    case 15:
        wr32(SPECIAL_LISTS, 0x8008CC20u); wr32(SPECIAL_LISTS + 4, 0x8008CC70u);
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

/* 0x80063510 : lumières du décor scene (3 lumières plates, ambiante) ; brouillard pour le décor 6 */
static void sbc1_setupLights(s32 scene) {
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

static void sbc1_setupCourseSpecials_(void) { sbc1_setupCourseSpecials((s32)A0, (s32)A1); }
static void sbc1_setupLights_(void)         { sbc1_setupLights((s32)A0); }

/* ------------------------------------------------------------------ chargement et préparation de la course
 * Paramètres de la course (prm) : +0 rider du joueur 1, +2 tenue, +8 planche, +10 rider du joueur 2, +12 tenue,
 * +18 planche, +20 s16 numéro de la piste. */
#define UPLOAD_IMAGE    0x8001F0B4u   /* envoie une image en VRAM (image, x et y de la palette, x et y) */
#define UPLOAD_TIM      0x8001EE44u   /* même chose pour une image d'un paquet */
#define FREE            0x8001F448u   /* rend un bloc au tas du jeu */
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4 0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define GS_INIT_COORD2  0x8002E628u   /* libgs GsInitCoordinate2(super, GsCOORDINATE2 *) */
#define RELOCATE        0x80083DC0u   /* rend absolus les pointeurs d'un paquet chargé */
#define RIDER_FLIPPED   0x80010CE4u   /* s16 par rider (exe) : texture à retourner en miroir */
#define RACE_OPTIONS    0x80091028u   /* pointeur : options (+0 s16, +2 s16 : ombres ?) */
#define SBC1_COURSE     0x80091034u   /* pointeur : description de la course (+20 s16 : piste) */
#define MIRROR          0x8008C904u   /* s32 : -1 si la piste est en miroir (SBC1_FX_PARAM dans sbc1_*.c) */
#define SBC1_RIDERS     0x80090DF0u   /* u32[] : riders (le 1er : joueur ; +3260 nom de 4 lettres) */
#define TRACK_PACK      0x8008FDA8u   /* pointeur : paquet de la piste (+4, +8, +12, +16, +20, +24, +108) */
#define TRACK_MODEL     0x8008FDC4u   /* pointeur : modèle du décor (TMD) */
#define TRACK_DOBJ      0x8008FDC8u   /* GsDOBJ2 du décor */
#define SKY_MODEL       0x8009118Cu
#define EXTRA_MODEL     0x8008FE28u   /* modèle particulier des pistes 3 et 4 (0 : aucun) */
#define EXTRA_MODEL2    0x80091004u   /* modèle particulier des pistes 9 et 13 */

/* 0x80062ED8 : charge les données de la course : textures des riders et des planches en VRAM, paquets des objets
 * et de la piste, modèles du décor ; réserve les tampons de la piste */
static void sbc1_loadRaceData(u32 files, u32 prm) {
    SP -= 168;
    u32 rect = SP + 104;
    s32 course = rds16(prm + 20);
    s32 board1 = rds16(prm + 8) + 4, board2 = rds16(prm + 18) + 4;
    s32 outfit1 = (s16)(rds16(prm + 2) / 3) + 1, outfit2 = (s16)(rds16(prm + 12) / 3) + 1;
    u32 flip1 = rds16(RIDER_FLIPPED + 2 * rds16(prm + 0)) ? (u32)-1 : 0;
    u32 flip2 = rds16(RIDER_FLIPPED + 2 * rds16(prm + 10)) ? (u32)-1 : 0;
    /* image, x et y de la palette, x et y de l'image en VRAM (5e argument sur la pile, cadre de même taille que
     * l'origine : la libgpu garde l'adresse du RECT posé par l'appelée) */
    wr32(SP + 16, 0);
    CALL4(UPLOAD_IMAGE, rd32(files + 36), 768, 493, 576);
    CALL1(DRAW_SYNC, 0);
    CALL1(FREE, rd32(files + 36));
    u32 pack = rd32(files + 32);
    wr32(files + 36, 0);
    CALL1(RELOCATE, pack);
    wr32(SP + 16, 0);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * board1), 768, 495, 512);
    CALL1(DRAW_SYNC, 0);
    wr32(SP + 16, 64);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * board2), 768, 502, 512);
    CALL1(DRAW_SYNC, 0);
    if (outfit1 < 4) {
        wr32(SP + 16, 128);
        CALL4(UPLOAD_TIM, rd32(pack + 4 * outfit1), 768, 496, 512);
        CALL1(DRAW_SYNC, 0);
    }
    if (outfit2 < 4) {
        wr32(SP + 16, 128);
        CALL4(UPLOAD_TIM, rd32(pack + 4 * outfit2), 768, 503, 544);
        CALL1(DRAW_SYNC, 0);
    }
    CALL1(FREE, rd32(files + 32));
    wr32(files + 32, 0);
    if (rds16(prm + 8) == 23) {                     /* planche 23 : palette et image prises en RAM */
        wr16(rect + 4, 256); wr16(rect + 6, 1); wr16(rect + 0, 768); wr16(rect + 2, 495);
        CALL2(LOAD_IMAGE, rect, 0x801F1E00u);
        wr16(rect + 4, 64); wr16(rect + 6, 64); wr16(rect + 0, 512); wr16(rect + 2, 0);
        CALL2(LOAD_IMAGE, rect, 0x801F2000u);
    }
    CALL2(0x80064CA8u, flip1, flip2);               /* sbc1_mirrorTextures */
    wr32(OBJ_CTX_0, rd32(files + 16));
    CALL1(RELOCATE, rd32(files + 16));
    wr32(0x8008FDBCu, rd32(files + 20));
    CALL1(RELOCATE, rd32(files + 20));
    u32 lists = rd32(0x8008FDBCu);
    wr32(TRACK_OBJ_LIST2, 0);
    wr32(TRACK_OBJ_LIST, lists);
    if (lists != 0) {
        u32 n = rd8(lists + 3);
        for (u32 k = 1; k <= n && n != 0; k++) CALL1(0x8008A4E0u, rd32(rd32(TRACK_OBJ_LIST) + 4 * k));
    }
    wr32(TRACK_PACK, rd32(files + 12));
    CALL1(RELOCATE, rd32(files + 12));
    u32 tp = rd32(TRACK_PACK);
    wr32(COURSE_INFO, rd32(tp + 4));
    wr32(RACE_INFO, rd32(tp + 8));
    wr32(0x8008FDB4u, rd32(tp + 12));
    CALL2(0x800706D0u, rd32(tp + 8), rd32(tp + 12));   /* segments de la piste (TRACK_SEGS) */
    u32 model = rd32(rd32(TRACK_PACK) + 24);
    wr32(TRACK_MODEL, model);
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    CALL3(GS_LINK_OBJECT4, rd32(TRACK_MODEL) + 12, TRACK_DOBJ, 0);
    tp = rd32(TRACK_PACK);
    wr32(0x8008FDCCu, 0x8008FDD8u);
    wr32(TRACK_DOBJ, 0);
    u32 sky = rd32(tp + 20);
    wr32(SKY_MODEL, sky);
    CALL1(GS_MAP_MODELING_DATA, sky + 4);
    if (course == 9 || course == 13) {
        wr32(EXTRA_MODEL, 0);
        wr32(EXTRA_MODEL2, rd32(rd32(TRACK_PACK) + (course == 9 ? 16 : 108)));
    } else if (course >= 3 && course < 5) {
        u32 m = rd32(rd32(TRACK_PACK) + 16);
        wr32(EXTRA_MODEL2, 0);
        wr32(EXTRA_MODEL, m);
    } else {
        wr32(EXTRA_MODEL, 0);
        wr32(EXTRA_MODEL2, 0);
    }
    if (rd32(EXTRA_MODEL) != 0) CALL1(GS_MAP_MODELING_DATA, rd32(EXTRA_MODEL) + 4);
    CALL0(0x80063418u);                             /* sbc1_allocTrackBuffers */
    SP += 168;
}

/* 0x80062C28 : prépare la course (prm : paramètres, mode : mode de jeu) : enregistrement, lumières, riders,
 * ombre, affichage, objets particuliers de la piste */
static void sbc1_initRace(u32 prm, s32 mode, u32 two, u32 x) {
    s32 course = rds16(prm + 20);
    u32 flip = rds16(RIDER_FLIPPED + 2 * rds16(prm + 0)) ? (u32)-1 : 0;
    u32 opt0 = two ? (u32)-1 : (rds16(rd32(RACE_OPTIONS) + 0) ? (u32)-1 : 0);
    u32 opt1 = rds16(rd32(RACE_OPTIONS) + 2) ? 0xFFFF : 0;
    u32 cpu = (u32)-1;
    SP -= 88;                                       /* même cadre que l'origine (adresses de pile gardées par la libgpu) */
    CALL1(0x800634C8u, (u32)course);                /* sbc1_resetRecord */
    CALL1(0x80063510u, (u32)course);                /* sbc1_setupLights */
    CALL3(0x80089A10u, LIGHTS, LIGHTS + 16, LIGHTS + 32);
    if ((u32)(mode - 2) < 8) {
        if (mode == 6) cpu = 0;
        else {                                      /* le joueur : nom « USER » */
            CALL3(0x800748F0u, rd32(SBC1_RIDERS), prm, 0);
            u32 p = rd32(SBC1_RIDERS);
            wr8(p + 3260, 'U'); wr8(p + 3261, 'S'); wr8(p + 3262, 'E'); wr8(p + 3263, 'R');
        }
    }
    CALL0(0x8007071Cu);
    wr32(SP + 16, cpu);
    CALL4(0x8005B280u, (u32)course, flip, (u32)(s32)(s16)opt0, x);
    CALL1(0x80065244u, two);                        /* sbc1_nop */
    CALL1(0x8006A8F4u, (u32)(s32)(s16)opt1);        /* sbc1_initShadowPrim */
    CALL0(0x80073D60u);
    CALL1(0x80074848u, (u32)course);
    CALL0(0x80075584u);
    wr16(0x80090DF4u, 0);
    CALL1(0x80080348u, 0);
    if (course >= 3 && course < 5 && rd32(EXTRA_MODEL) != 0) {
        CALL4(0x800804C0u, rd32(EXTRA_MODEL), (u32)course, (u32)(s32)rds16(0x8008C898u), (u32)(s32)rds16(MIRROR));
        wr32(0x8008C898u, 1);
    }
    CALL1(0x8007F4C8u, (u32)(s32)rds16(MIRROR));
    CALL0(0x80016730u);
    CALL0(0x80016890u);
    SP += 88;
}

/* 0x800637D8 : monte le décor de la piste : un repère (GsCOORDINATE2) par segment, à son origine ; objets du modèle
 * (GsDOBJ2) reliés à leur segment (6 numéros par segment, +32..+52) ; en miroir, éléments particuliers inversés */
static void sbc1_buildTrackModel(u32 model, u32 segs, s32 n) {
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
        CALL2(0x8006C35Cu, (u32)(s32)rds16(rd32(SBC1_COURSE) + 20), (u32)-1);   /* sbc1_setupCourseSpecials */
        CALL0(0x80074894u);
        CALL1(0x8007FA78u, rd32(0x8008FDA8u));
        u32 c = rd32(SEG_BUF2);
        for (s32 i = 0; i < n; i++, c += 80) {
            u32 sg = segs + 56 * i;
            wr32(c + 24, rd32(sg + 0));
            wr32(c + 28, rd32(sg + 4));
            wr32(c + 0, 0);
            wr32(c + 32, rd32(sg + 8));
        }
    } else CALL2(0x8006C35Cu, (u32)(s32)rds16(rd32(SBC1_COURSE) + 20), 0);
}

static void sbc1_loadRaceData_(void)    { sbc1_loadRaceData(A0, A1); }
static void sbc1_initRace_(void)        { sbc1_initRace(A0, (s32)A1, A2, A3); }
static void sbc1_buildTrackModel_(void) { SP -= 88; sbc1_buildTrackModel(A0, A1, (s32)A2); SP += 88; }

/* ------------------------------------------------------------------ riders de la course */
#define RACER_SET       0x8008C908u   /* s32 : jeu de tables des riders (0 ou 1) */
#define START_SLOTS     0x8008C818u   /* 16 octets par place de départ */
#define TBL_COURSE_A    0x8008AEB0u   /* s16[16] par piste (+92 du rider) */
#define TBL_SPEED       0x8008AED0u   /* 2 x 16 pistes x 8 places : s32 vitesse de base */
#define TBL_COURSE_B    0x8008B150u   /* 2 x 16 pistes x 8 places : s16 (+94 du rider) */
#define TBL_SPEED_PCT   0x8008B290u   /* s16[10] par piste : pourcentage de la vitesse de base */

/* 0x80063C68 : prépare un rider de la course (r : rider ; slot : place de départ, négative = rider de l'ordinateur
 * n° -slot ; id : numéro du personnage) ; arg4 : +100 (0 : -1), arg5..7 : réserve d'objets du rider */
static void sbc1_initRacers(u32 r, u32 unused, s32 slot, u32 id) {
    (void)unused;
    u32 a4 = game_arg(4), a5 = game_arg(5), a6 = game_arg(6), a7 = game_arg(7);
    SP -= 1080;
    /* l'origine copie ses tables sur sa pile et lit les copies : de même (piste hors table = lecture plus loin) */
    u32 ta = SP + 16, tsp = SP + 48, tb = SP + 688, tpct = SP + 1008;
    for (int k = 0; k < 32; k++) wr8(ta + k, rd8(TBL_COURSE_A + k));
    for (int k = 0; k < 640; k += 4) wr32(tsp + k, rd32(TBL_SPEED + k));
    for (int k = 0; k < 320; k++) wr8(tb + k, rd8(TBL_COURSE_B + k));
    for (int k = 0; k < 20; k++) wr8(tpct + k, rd8(TBL_SPEED_PCT + k));
    wr32(SP + 1032, id);
    s32 course = rds16(rd32(SBC1_COURSE) + 20);
    u32 objs = CALL1(MALLOC, 1268);
    s32 cpu = 0;
    if (slot < 0) { cpu = -slot; slot = ~slot; }
    s32 set = rds32(RACER_SET);
    s16 b = rds16(tb + 160 * set + 16 * course + 2 * slot);
    u32 speed = rd32(tsp + 320 * set + 32 * course + 4 * slot);
    wr16(r + 0, 1);
    wr8(r + 2, 255);
    wr32(r + 84, START_SLOTS + 16 * slot);
    wr16(r + 102, 0xFFFF);
    wr8(r + 3, (u8)slot);
    wr16(r + 88, (u16)(cpu + 1));
    wr8(r + 90, (u8)cpu);
    wr8(r + 91, 0);
    wr32(r + 4, rd32(SP + 1032));
    wr32(r + 4 + 68, 0);
    wr32(r + 4 + 72, 0);
    CALL2(0x8006524Cu, r + 4, 0);                    /* sbc1_riderStats, classe 0 */
    wr16(r + 94, (u16)b);
    wr16(r + 92, rd16(ta + 2 * course));
    s32 v = (s32)(speed * (u32)(s32)rds16(tpct + 2 * course));
    wr32(r + 108, 0);
    wr16(r + 98, 0);
    wr16(r + 96, 25);
    wr32(r + 104, (u32)(v / 100));
    wr16(r + 100, a4 ? (u16)a4 : 0xFFFF);
    wr32(objs + 16, a5);
    wr32(objs + 20, a6);
    wr32(objs + 24, a7);
    CALL4(0x8006491Cu, objs, 0, cpu != 0, 0);        /* sbc1_initTrackObjects */
    for (int k = 0; k < 16; k += 4) wr32(r + 112 + k, rd32(objs + k));
    wr16(r + 4740, rd16(objs + 1260));
    wr32(r + 4736, rd32(objs + 1264));
    CALL1(FREE, objs);
    SP += 1080;
}
static void sbc1_initRacers_(void) { sbc1_initRacers(A0, A1, (s32)A2, A3); }

/* ------------------------------------------------------------------ affichage de la course (chronos) */
#define HUD_SPRITE_A    0x80091000u   /* s32 : numéro du premier sprite du tableau de bord */
#define HUD_GAUGES      0x80090DE8u   /* pointeur : jauges du tableau de bord (+4 n : par palier, +12, +48) */
#define HUD_TOTAL_TIME  0x80077A64u   /* affiche un temps (écran, x, y, temps, couleur) */
#define HUD_MODE_LABEL  0x80075D8Cu   /* affiche l'intitulé du mode */
#define HUD_TIME_BIG    0x80077174u   /* affiche le temps courant en grand */
#define HUD_TIME_SMALL  0x800778F4u   /* affiche un temps intermédiaire */
#define HUD_DRAW_TEXT   0x8008882Cu   /* écrit un texte (table d'ordre, police, texte, x, y, …) */
#define HUD_GAUGE       0x80077E80u
#define HUD_COUNTER     0x80076024u
#define SCORE_OF_COURSE 0x8005F33Cu   /* convertit le total des figures en score selon la piste */

/* somme des points (+20) de n figures de 52 octets */
static u32 tricks_total(u32 list, s32 n) {
    u32 s = 0;
    for (s32 k = 0; k < n; k++) s += rd32(list + 52 * k + 20);
    return s;
}

/* 0x8006BE38 : tableau de bord de la course : temps (times : n temps de passage cumulés), total des figures
 * (list, nlist), selon mode (0 : course ; 2, 3, 4 : épreuves à points) ; puis jauge et compteur */
static void sbc1_drawRaceHud(u32 scr, u32 times, s32 n, u32 list) {
    s32 nlist = (s32)game_arg(4), x = (s32)game_arg(5), y = (s32)game_arg(6), mode = (s32)game_arg(7);
    u32 extra = game_arg(8);
    SP -= 104;
    s32 last = n < 4 ? n : 3;
    if (mode == 2 || mode == 3 || mode == 4) {
        u32 score;
        if (mode == 2) score = extra;
        else if (mode == 3) score = tricks_total(list, nlist);
        else score = CALL4(SCORE_OF_COURSE, (u32)(s32)rds16(rd32(SBC1_COURSE) + 20), tricks_total(list, nlist),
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
static void sbc1_drawRaceHud_(void) { sbc1_drawRaceHud(A0, A1, (s32)A2, A3); }

const GameFn game_sbc1_b[] = {
    { 0x80063418, 30, 0xD5331899, sbc1_allocTrackBuffers_, "sbc1_allocTrackBuffers", OUT_V0 | OUT_AT, 174 },
    { 0x800634C8, 18, 0x63BA26B3, sbc1_resetRecord_,       "sbc1_resetRecord",       0,      18 },
    { 0x80063758, 10, 0xE774814C, sbc1_ringInit_,          "sbc1_ringInit",          0,      10 },
    { 0x80063780, 22, 0xBF89751A, sbc1_80063780_,          "sbc1_80063780",          0,      1143 },
    { 0x80065244,  2, 0xE723A58E, sbc1_nop,                "sbc1_nop",               0,      2 },
    { 0x8006BB44, 15, 0x4A29CF17, sbc1_8006BB44_,          "sbc1_8006BB44",          0,      50 },
    { 0x8006A27C, 22, 0xBB86174E, sbc1_checksum_,          "sbc1_checksum",          OUT_V0, 22 },
    { 0x8006A1EC, 36, 0xBE4022B1, sbc1_8006A1EC_,          "sbc1_8006A1EC",          0,      36 },
    { 0x80064050, 79, 0x4D28F530, sbc1_resetRider_,        "sbc1_resetRider",        0,      109 },
    { 0x80064B94, 69, 0x4ABC5FFC, sbc1_poolAlloc_,         "sbc1_poolAlloc",         OUT_V0, 266 },
    { 0x80064ACC, 50, 0xAF290923, sbc1_spawnSegment_,      "sbc1_spawnSegment",      0,      33488 },
    { 0x8006491C,108, 0xDAC45644, sbc1_initTrackObjects_,  "sbc1_initTrackObjects",  0,      39330 },
    { 0x8006500C,142, 0x19DF61DC, sbc1_anim_set_,     "sbc1_anim_set",     0,      4187 },
    { 0x80064CA8,118, 0x2A88580A, sbc1_mirrorTextures_,    "sbc1_mirrorTextures",    0,      69 },
    { 0x80068E78,102, 0xD91BA724, sbc1_riderMatrices_,     "sbc1_riderMatrices",     0,      618 },
    { 0x8006A2D4,156, 0xC9A41C97, sbc1_readTrickCombos_,   "sbc1_readTrickCombos",   OUT_V0, 632 },
    { 0x8006A78C, 77, 0xE80F2E64, sbc1_axisLatch_,         "sbc1_axisLatch",         OUT_V0, 34 },
    { 0x8006A544,146, 0xF227C463, sbc1_riderAxes_,         "sbc1_riderAxes",         0,      271 },
    { 0x8006A8F4, 81, 0x551EB6DE, sbc1_initShadowPrim_,    "sbc1_initShadowPrim",    0,      136 },
    { 0x8006AA38, 75, 0xFEECDB86, sbc1_riderSpeed_,        "sbc1_riderSpeed",        OUT_V0, 122 },
    { 0x8006ACA0,156, 0x61136976, sbc1_drawShadow_,        "sbc1_drawShadow",        0,      429 },
    { 0x8006DC8C,193, 0xDFC448BF, sbc1_groundHeight_,      "sbc1_groundHeight",      OUT_V0, 660 },
    { 0x8006F5F4, 61, 0xAC5FDDF4, sbc1_groundProbe_,       "sbc1_groundProbe",       OUT_V0, 1283 },
    { 0x8006F508, 59, 0x06F0184B, sbc1_findSegment_,       "sbc1_findSegment",       OUT_V0, 1341 },
    { 0x8006B944,128, 0xAC72638C, sbc1_trickName_,         "sbc1_trickName",         OUT_V0, 286 },
    { 0x8006F6E8,151, 0xFD29E348, sbc1_projectOnGround_,   "sbc1_projectOnGround",   0,      224 },
    { 0x8006FD50,136, 0xFFF060E2, sbc1_slopeAngle_,        "sbc1_slopeAngle",        OUT_V0, 256 },
    { 0x8006FF70,147, 0x1D8BD1DC, sbc1_groundContact_,     "sbc1_groundContact",     OUT_V0, 348 },
    { 0x8006524C,255, 0x2A7FF7DC, sbc1_riderStats_,        "sbc1_riderStats",        OUT_V0, 171 },
    { 0x80069010,133, 0x2A06A6E9, sbc1_placeInSegment_,    "sbc1_placeInSegment",    OUT_V0, 1547 },
    { 0x8006C35C,133, 0x05C318F4, sbc1_setupCourseSpecials_, "sbc1_setupCourseSpecials", 0,    35 },
    { 0x80063510,146, 0xE1EAABFE, sbc1_setupLights_,       "sbc1_setupLights",       0,      961 },
    { 0x80062ED8,336, 0x0F5D8DA4, sbc1_loadRaceData_,      "sbc1_loadRaceData",      0,      18635 },
    { 0x80062C28,172, 0xB8BC9651, sbc1_initRace_,          "sbc1_initRace",          0,      112870 },
    { 0x800637D8,203, 0xD3234104, sbc1_buildTrackModel_,   "sbc1_buildTrackModel",   0,      47074 },
    { 0x80063C68,250, 0x45D1687E, sbc1_initRacers_,        "sbc1_initRacers",        0,    40601 },
    { 0x8006BE38,208, 0x243DB8F3, sbc1_drawRaceHud_,       "sbc1_drawRaceHud",       0,       50 },
    { 0 } };
