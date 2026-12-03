/* Overlay de la descente libre (FREE.BIN, chargé à 0x8005AEA8 comme SBC1) : préparation des deux riders (fiche,
 * modèles, état de départ), modèles assombris, tampons de la piste.
 *
 * Le rider de FREE a 8 octets de plus que celui de SBC1 vers +2044 (un seul compteur de 8 octets là où SBC2 en a
 * deux) : +2048 de SBC1 devient +2056 ici (+2064 dans SBC2), +3148 -> +3156, +18704 -> +18712, +18712 -> +18720. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define MALLOC              0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */
#define HEAP_FREE           0x8001F448u   /* rend un bloc au tas du jeu */
#define GS_INIT_COORD2      0x8002E628u   /* libgs GsInitCoordinate2(super, coord) */
#define GS_SET_REF_VIEW2    0x8002F830u   /* libgs GsSetRefView2(GsRVIEW2 *) */

/* ---- fonctions de l'overlay FREE ---- */
#define FREE_INIT_CAMERA    0x800603FCu   /* prépare une caméra (cam, a1, a2, a3, arg4, arg5), free_de_sbc1_a.c */
#define FREE_SET_CAMERA_MODE 0x80060588u  /* mode de caméra (rider, mode), free_e.c */
#define FREE_RESET_RIDER    0x800647F4u   /* cap et état de départ du rider (rider, à l'envers), free_e.c */
#define FREE_LOAD_MODELS    0x800650E8u   /* free_loadRacerModels, ce fichier */
#define FREE_MODEL_FINISH   0x800652E0u   /* free_spawnSegment (free_de_sbc1_b.c) : fin de la préparation des modèles */
#define FREE_PMD_SCALE      0x8006555Cu   /* free_pmd_scale_colors, ce fichier */
#define FREE_RIDER_STATS    0x80066DACu   /* caractéristiques de conduite du rider pour une classe (r + 4 ou + 1756) */
#define FREE_PLACE_IN_SEGMENT 0x8006AB88u /* pose l'objet sur le sol (objet, segment, dx, dy ; dz sur la pile) */
#define FREE_MODEL_SETUP    0x800953FCu   /* free_init_objects : prépare la table des objets d'un modèle */

/* ---- variables de l'overlay FREE ---- */
#define FREE_COURSE         0x800A3FECu   /* u32 : description de la course (+0 s16 genre, +20 s16 piste) */
#define FREE_MIRROR         0x800987B8u   /* s32 : -1 si la piste est en miroir */
#define FREE_START_OFS_X    0x800967D8u   /* s32[16][3] : décalage x du point de départ (piste, variante) */
#define FREE_START_OFS_Z    0x80096898u   /* s32[16][3] : décalage z */
#define FREE_START_SLOTS    0x800986CCu   /* 16 octets par place de départ */
#define FREE_TBL_GOAL       0x80096958u   /* s16[16] par piste : dernier segment (+92 de la fiche) */
#define FREE_TBL_SPEED      0x80096978u   /* 2 x 16 pistes x 8 places : s32 vitesse de base */
#define FREE_TBL_LEVEL      0x80096BF8u   /* 2 x 16 pistes x 8 places : s16 niveau (+94 de la fiche) */
#define FREE_TBL_SPEED_PCT  0x80096D38u   /* s16[10] par piste : pourcentage de la vitesse de base */
#define FREE_RACER_SET      0x800987BCu   /* s32 : jeu de tables des concurrents (0 ou 1) */
#define FREE_MODEL_LISTS    0x800A2D20u   /* u32 : listes des objets des modèles (FREE_OBJ_LISTS dans free_a.c) */
#define FREE_MODEL_LISTS_B  0x800A2D24u   /* u32 : autres listes, indexées par FREE_MODEL_MAP */
#define FREE_MODEL_MAP      0x80098750u   /* u8[101] : numéro de liste pour chaque entrée */
#define FREE_MODEL_ANIM_A   0x80098680u   /* descriptions des animations (variante ordinaire) */
#define FREE_MODEL_ANIM_B   0x800986B0u   /* descriptions des animations (autre variante) */
#define FREE_MODEL_A        0x800A2D38u   /* u32 : paquet du modèle du rider */
#define FREE_MODEL_B        0x800A2D40u   /* u32 : second paquet */
#define FREE_MODEL_A_DARK   0x800A2D44u   /* u32 : copie de FREE_MODEL_A (0xABE0 octets) aux couleurs assombries */
#define FREE_MODEL_B_DARK   0x800A2D48u   /* u32 : copie de FREE_MODEL_B */
#define FREE_PARTS_BUF      0x800A3D94u   /* u32 : tampon des morceaux de la piste (16 octets chacun) */
#define FREE_POINTS_BUF     0x800A3FA8u   /* u32 : tampon des points de la piste (80 octets chacun) */
#define FREE_CAM_FLAG       0x800A4188u   /* s32 : remis à 0 avec la caméra */
#define FREE_COL_MODE_A     0x800A3FB0u   /* s32 : zone de collision A par défaut de la course */
#define FREE_COL_MODE_B     0x800A3FC0u   /* s32 : zone B */
#define FREE_TRACK_DOBJ     0x800A2D50u   /* GsDOBJ2 du décor */
#define FREE_TRACK_COORD    0x800A2D60u   /* GsCOORDINATE2 du décor */
#define FREE_KEYMAP         0x8009E1F4u   /* u16[] : masque de boutons de chaque commande du rider */

/* ------------------------------------------------------------------ tampons de la piste */

/* 0x80063BC0 : rend au tas les tampons de la piste et les deux copies assombries des modèles (free_alloc_track) */
static void free_release_track(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(FREE_PARTS_BUF));
    CALL1(HEAP_FREE, rd32(FREE_POINTS_BUF));
    CALL1(HEAP_FREE, rd32(FREE_MODEL_A_DARK));
    CALL1(HEAP_FREE, rd32(FREE_MODEL_B_DARK));
    SP += 24;
}

/* ------------------------------------------------------------------ fiches des concurrents */

/* 0x800643B8 : prépare la fiche f d'un concurrent (slot : place de départ, négative = concurrent de l'ordinateur
 * n° -slot ; id : numéro du personnage, remplacé par 12 et 13 aux places 5 et 6) : dernier segment, niveau,
 * vitesse, attente (arg4, 0 : -1) ; modèles du rider (arg5..7), dans la variante `variant` si elle vaut 2 ou 3
 * (copies assombries), sinon 0 ou 1 selon que le concurrent est joué ou non. Comme sbc1_initRacers (sbc1_b.c). */
static void free_initRacers(u32 f, s32 variant, s32 slot, u32 id, u32 a4, u32 a5, u32 a6, u32 a7) {
    /* l'origine copie ses tables sur sa pile et lit les copies : de même (piste hors table = lecture plus loin) */
    u32 ta = SP + 16, tsp = SP + 48, tb = SP + 688, tpct = SP + 1008;
    for (int k = 0; k < 32; k++) wr8(ta + k, rd8(FREE_TBL_GOAL + k));
    for (int k = 0; k < 640; k += 4) wr32(tsp + k, rd32(FREE_TBL_SPEED + k));
    for (int k = 0; k < 320; k++) wr8(tb + k, rd8(FREE_TBL_LEVEL + k));
    for (int k = 0; k < 20; k++) wr8(tpct + k, rd8(FREE_TBL_SPEED_PCT + k));
    s32 course = rds16(rd32(FREE_COURSE) + 20);
    u32 objs = CALL1(MALLOC, 1268);
    s32 cpu = 0;
    if (slot < 0) { cpu = -slot; slot = ~slot; }
    s32 set = rds32(FREE_RACER_SET);
    s16 level = rds16(tb + 160 * (u32)set + 16 * (u32)course + 2 * (u32)slot);
    u32 speed = rd32(tsp + 320 * (u32)set + 32 * (u32)course + 4 * (u32)slot);
    wr16(f + 0, 1);
    wr8(f + 2, 255);
    wr32(f + 84, FREE_START_SLOTS + 16 * (u32)slot);
    wr16(f + 102, 0xFFFF);
    wr8(f + 3, (u8)slot);
    wr16(f + 88, (u16)(cpu + 1));
    wr8(f + 90, (u8)cpu);
    wr8(f + 91, 0);
    if (slot == 5) id = 12;
    if (slot == 6) id = 13;
    wr32(f + 4, id);
    wr32(f + 4 + 68, 0);
    wr32(f + 4 + 72, 0);
    CALL2(FREE_RIDER_STATS, f + 4, 0);
    wr16(f + 94, (u16)level);
    wr16(f + 92, rd16(ta + 2 * (u32)course));
    s32 v = (s32)(speed * (u32)(s32)rds16(tpct + 2 * (u32)course));
    wr32(f + 108, 0);
    wr16(f + 96, 25);
    wr16(f + 98, 0);
    wr32(f + 104, (u32)(v / 100));
    wr16(f + 100, a4 ? (u16)a4 : 0xFFFF);
    wr32(objs + 16, a5);
    wr32(objs + 20, a6);
    wr32(objs + 24, a7);
    u32 var = (variant < 4 && variant >= 2) ? (u32)variant : (u32)(cpu != 0);
    CALL4(FREE_LOAD_MODELS, objs, 0, var, slot == 6 ? (u32)-1 : 0);
    for (int k = 0; k < 16; k += 4) wr32(f + 112 + k, rd32(objs + k));
    wr16(f + 4740, rd16(objs + 1260));
    wr32(f + 4736, rd32(objs + 1264));
    CALL1(HEAP_FREE, objs);
}

/* ------------------------------------------------------------------ préparation d'un rider */

/* combinaisons de figures du rider (13 x 72 octets en +2192 : +1 u8 15, +3 u8 nombre de commandes, +6 s16 figure,
 * +8 u32 masques de boutons des commandes) : numéro de figure, puis commandes (indices dans FREE_KEYMAP, en octets) ;
 * les mêmes que dans SBC1 */
static const s16 COMBOS[13][4] = {
    { 23, 26, -1, -1 }, { 24, 26, 28, -1 }, { 25, 0, 22, -1 }, { 26, 0, 24, -1 }, { 28, 2, 22, -1 },
    { 29, 2, 24, -1 }, { 27, 2, 28, -1 }, { 30, 0, 22, 28 }, { 31, 0, 24, 28 }, { 32, 2, 22, 26 },
    { 33, 2, 22, 28 }, { 34, 0, 0, 22 }, { 35, 2, 2, 24 } };

/* sonde du sol vide (88 octets) */
static void probe_clear(u32 p) {
    wr32(p, 0); wr32(p + 4, 0); wr32(p + 8, 2048); wr32(p + 12, 0);
    wr16(p + 20, 0xFFFF); wr16(p + 22, 2);
    wr32(p + 76, 0); wr32(p + 24, 0); wr32(p + 84, 0); wr32(p + 80, 0);
}

/* description d'un saut (50 octets) remise à zéro */
static void run_clear(u32 run) {
    wr8(run + 4, 0); wr8(run + 5, 0); wr8(run + 3, 0); wr8(run + 6, 0); wr8(run + 2, 0); wr8(run + 7, 0);
    wr8(run + 8, 0);
    wr16(run + 10, 0); wr16(run + 12, 0); wr16(run + 14, 0); wr16(run + 16, 0);
    wr32(run + 20, 0); wr32(run + 24, 0);
    wr16(run + 28, 0xFFFF); wr16(run + 30, 0xFFFF);
    wr16(run + 32, 0); wr16(run + 34, 0); wr16(run + 48, 0); wr16(run + 36, 0); wr16(run + 38, 0xFFFF);
    wr32(run + 40, 0); wr32(run + 44, 0);
    wr8(run + 1, 0);
}

/* 0x80064930 : prépare le rider r et sa caméra cam (comme sbc1_rider_setup, sbc1_g1.c, avec le rider de FREE :
 * 8 octets de plus à partir de +2052) : repères, sondes du sol, placement au départ de la piste (variante start :
 * 0 = milieu, -1 = première, autre = troisième), caméra, figures et commandes, compteurs ; reverse : descente à
 * l'envers ; n : numéro (+2184) ; flag : +18712 */
static void free_rider_setup(u32 r, u32 cam, u32 reverse, u32 n, s32 start, u32 flag) {
    CALL2(GS_INIT_COORD2, 0, r + 392);
    CALL2(GS_INIT_COORD2, r + 392, r + 3168);
    wr32(r + 3196, (u32)-120);
    probe_clear(r + 304);
    wr32(r + 3168, 0);
    for (int i = 0; i < 3; i++) probe_clear(r + 40 + 88 * (u32)i);   /* sonde, sonde précédente, troisième */

    /* point de départ */
    s32 track = rds16(rd32(FREE_COURSE) + 20);
    u32 var = start == 0 ? 1 : start == -1 ? 0 : 2;
    u32 k = 12 * (u32)track + 4 * var;
    s32 dx = rds32(FREE_START_OFS_X + k), dz = rds32(FREE_START_OFS_Z + k);
    if (rds32(FREE_MIRROR) == -1) dx = -dx;
    wr32(SP + 16, (u32)(s32)(s16)dz);
    CALL4(FREE_PLACE_IN_SEGMENT, r, 1, (u32)(s32)(s16)dx, 0);
    for (int i = 0; i < 88; i += 4) wr32(r + 128 + i, rd32(r + 40 + i));

    /* repère et caméra */
    wr32(r + 416, 0); wr32(r + 420, 0); wr32(r + 424, 0); wr32(r + 392, 0);
    wr32(r + 1752, cam);
    wr32(FREE_CAM_FLAG, 0);
    CALL2(GS_INIT_COORD2, 0, cam + 52);
    CALL2(FREE_SET_CAMERA_MODE, r, 0);
    CALL1(GS_SET_REF_VIEW2, cam + 12);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(FREE_INIT_CAMERA, cam, 0, 0, 0);
    u16 c0 = rd16(cam);
    wr16(cam + 6, 0); wr16(cam + 8, 0xFFFF); wr16(cam + 2, c0); wr16(cam + 4, c0);
    wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    wr32(cam + 420, (u32)(s32)rds16(r + 60));

    /* zone de collision */
    wr16(r + 1836, 0); wr16(r + 1838, 0);
    wr16(r + 1842, (u16)rd32(FREE_COL_MODE_B));
    wr32(r + 1756, 0); wr32(r + 1824, 0); wr32(r + 1828, 0);
    wr16(r + 1840, (u16)rd32(FREE_COL_MODE_A));
    wr16(r + 1838, (u16)CALL2(FREE_RIDER_STATS, r + 1756, (u32)(s32)rds16(r + 1836)));

    /* état du rider */
    wr8(r + 1964, 0); wr16(r + 1974, 0); wr32(r + 1968, (u32)-1);
    wr16(r + 1976, 1024); wr16(r + 1972, (u16)-1024); wr16(r + 1978, 1024); wr16(r + 1980, 1024);
    for (u32 o = 1982; o <= 1990; o += 2) wr16(r + o, 0);
    static const u16 m1[] = { 1992, 1996, 2004, 2008, 2016, 2020, 2028, 2032, 2036, 2056, 2068 };
    static const u16 z0[] = { 2000, 2024, 2040, 2052, 2060, 2064, 2072, 2076, 2080 };
    for (unsigned i = 0; i < sizeof m1 / sizeof *m1; i++) wr32(r + m1[i], (u32)-1);
    for (unsigned i = 0; i < sizeof z0 / sizeof *z0; i++) wr32(r + z0[i], 0);
    wr32(r + 2044, (u32)-1); wr16(r + 2048, 25); wr16(r + 2050, 0);   /* un seul compteur (deux dans SBC2) */
    wr32(r + 2084, FREE_TRACK_DOBJ);
    CALL2(GS_INIT_COORD2, 0, FREE_TRACK_COORD);
    wr16(r + 2112, 0);
    for (int i = 11; i >= 0; i--) wr16(r + 2088 + 2 * (u32)i, 0xFFFF);
    wr16(r + 2124, 0);
    for (int i = 4; i >= 0; i--) wr16(r + 2114 + 2 * (u32)i, 0xFFFF);
    run_clear(r + 2132);
    wr16(r + 2184, (u16)n); wr16(r + 2186, 0); wr32(r + 2188, 0);

    /* combinaisons de figures */
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2192 + 72 * (u32)i;
        wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0);
    }
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2192 + 72 * (u32)i;
        int nk = COMBOS[i][3] >= 0 ? 3 : COMBOS[i][2] >= 0 ? 2 : 1;
        wr8(e + 1, 15); wr8(e + 3, (u8)nk);
        wr16(e + 6, (u16)COMBOS[i][0]);
        for (int j = 0; j < nk; j++) wr32(e + 8 + 4 * (u32)j, rd16(FREE_KEYMAP + (u32)COMBOS[i][1 + j]));
    }

    wr32(r + 3128, FREE_START_SLOTS);
    wr16(r + 3132, 0); wr16(r + 3134, 0); wr16(r + 3136, 0xFFFF);
    for (u32 o = 3138; o <= 3152; o += 2) wr16(r + o, 0);
    wr16(r + 3154, 0xFFFF);
    wr32(r + 3164, 0);
    wr16(r + 3156, reverse ? 42 : 0);
    wr16(r + 18716, 1);
    wr32(r + 18616, 0); wr32(r + 18620, 0); wr16(r + 18624, 0); wr32(r + 18628, 0); wr32(r + 18632, 0);
    wr32(r + 18636, 0); wr32(r + 18644, 0);
    wr16(r + 18712, (u16)flag); wr16(r + 18714, 0);
    wr32(r + 2128, r + 3288);
    wr8(r + 18718, 0); wr8(r + 18719, 0);
    wr16(r + 3254, 0); wr16(r + 3256, 0);
    wr32(r + 18720, 0);
    wr32(r + 3160, (u32)(s32)rds16(r + 3156));
    CALL2(FREE_RESET_RIDER, r, reverse);
}

/* ------------------------------------------------------------------ modèles des riders */

/* 0x800650E8 : prépare le bloc des modèles m d'un rider (owner : son repère) : listes des objets (100 entrées),
 * paquet du modèle selon la variante (0, 1 : FREE_MODEL_A, _B ; 2, 3 : leurs copies assombries ; autre : aucun),
 * animations (alt : autre jeu de listes), table des objets, puis première pose. Comme sbc1_initTrackObjects. */
static void free_loadRacerModels(u32 m, u32 owner, u32 variant, u32 alt) {
    u32 pack = 0, anim;
    s32 a = 0, b;
    switch (variant) {
    case 0: pack = rd32(FREE_MODEL_A); break;
    case 1: pack = rd32(FREE_MODEL_B); break;
    case 2: pack = rd32(FREE_MODEL_A_DARK); break;
    case 3: pack = rd32(FREE_MODEL_B_DARK); break;
    }
    if (alt == 0) {
        anim = FREE_MODEL_ANIM_A; a = -120; b = 120;
        u32 src = rd32(FREE_MODEL_LISTS);
        for (int k = 1; k <= 100; k++) wr32(m + 28 + 4 * k, rd32(src + 4 * k));
    } else {
        anim = FREE_MODEL_ANIM_B; b = 100;
        u32 src = rd32(FREE_MODEL_LISTS_B);
        for (int k = 1; k <= 100; k++) wr32(m + 28 + 4 * k, rd32(src + 4 * rd8(FREE_MODEL_MAP + k)));
    }
    wr32(m + 1244, (u32)-1);
    wr32(m + 1248, (u32)-1);
    wr32(m + 1256, 1);
    wr32(m + 12, pack);
    wr32(m + 432, anim);
    wr32(m + 1252, 0);
    wr32(SP + 16, 32);
    wr32(SP + 20, rd32(m + 12));
    CALL4(FREE_MODEL_SETUP, m, rd32(m + 16), rd32(m + 20), rd32(m + 24));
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
    CALL4(FREE_MODEL_FINISH, m, owner, 1, (u32)a);
}

/* 0x800654BC : prépare les modèles du rider r dans leur version assombrie (variante 3 si second, sinon 2 ; alt
 * comme free_loadRacerModels), puis assombrit (x 0,6) les couleurs des 32 objets de sa table */
static void free_load_dark_models(u32 r, u32 second, u32 alt) {
    u32 m = r + 484;
    CALL4(FREE_LOAD_MODELS, m, r + 3168, second ? 3 : 2, alt);
    for (int i = 0; i < 32; i++) {
        u32 obj = rd32(m + 16) + 24 * (u32)i;
        if (rd32(obj + 8) != 0) CALL2(FREE_PMD_SCALE, obj, 2457);     /* 2457 / 4096 = 0,6 */
    }
}

/* 0x8006555C : multiplie par f / 4096 les couleurs des primitives d'un objet PMD (+8 : base, +12 : nombre de
 * blocs puis leurs décalages). Chaque bloc commence par un mot : nombre de primitives (bits 0..15) et type
 * (bits 16..19 : bit 0 quadrilatère, bit 1 ombré, bit 2 sans texture, bit 3 sommets partagés). Chaque primitive a
 * deux paquets du GPU (double tampon), suivis de ses sommets ; les couleurs (r, v, b) sont à +4 de chaque paquet,
 * puis tous les `step` octets pour les primitives ombrées. */
static const struct { u8 prim, pkt, ncol, step; } PMD_LAYOUT[16] = {
    {  88, 32, 1,  0 }, { 112, 40, 1,  0 }, { 104, 40, 3, 12 }, { 136, 52, 4, 12 },   /* FT3 FT4 GT3 GT4 */
    {  64, 20, 1,  0 }, {  80, 24, 1,  0 }, {  80, 28, 3,  8 }, { 104, 36, 4,  8 },   /* F3  F4  G3  G4 */
    {  76, 32, 1,  0 }, {  96, 40, 1,  0 }, {  92, 40, 3, 12 }, { 120, 52, 4, 12 },   /* mêmes, sommets partagés */
    {  52, 20, 1,  0 }, {  64, 24, 1,  0 }, {  68, 28, 3,  8 }, {  88, 36, 4,  8 } };

static void free_pmd_scale_colors(u32 obj, s32 f) {
    u32 list = rd32(obj + 12), base = rd32(obj + 8);
    u32 nblocks = rd32(list);
    for (u32 b = 0; b < nblocks; b++) {
        u32 p = base + rd32(list + 4 + 4 * b);
        u32 hdr = rd32(p);
        p += 4;
        unsigned t = (hdr >> 16) & 15;
        u32 n = hdr & 0xffff;
        for (u32 i = 0; i < n; i++, p += PMD_LAYOUT[t].prim)
            for (u32 buf = 0; buf < 2; buf++) {
                u32 pkt = p + buf * PMD_LAYOUT[t].pkt;
                for (u32 c = 0; c < PMD_LAYOUT[t].ncol; c++)
                    for (u32 k = 0; k < 3; k++) {
                        u32 a = pkt + 4 + c * PMD_LAYOUT[t].step + k;
                        wr8(a, (u8)((s32)((u32)rd8(a) * (u32)f) / 4096));
                    }
            }
    }
}

/* 0x80066974 (musique de la course : morceau tiré au hasard selon le genre de course et la piste) : pas ici,
 * elle appelle 0x80066B00 qui attend la VSync (« trop longue » à vérifier). */

static void free_release_track_(void)   { free_release_track(); }
static void free_initRacers_(void) {
    u32 a4 = game_arg(4), a5 = game_arg(5), a6 = game_arg(6), a7 = game_arg(7);
    SP -= 1088; free_initRacers(A0, (s32)A1, (s32)A2, A3, a4, a5, a6, a7); SP += 1088;
}
static void free_rider_setup_(void) {
    s32 start = (s32)game_arg(4); u32 flag = game_arg(5);
    SP -= 440; free_rider_setup(A0, A1, A2, A3, start, flag); SP += 440;
}
static void free_loadRacerModels_(void)  { SP -= 48; free_loadRacerModels(A0, A1, A2, A3); SP += 48; }
static void free_load_dark_models_(void) { SP -= 40; free_load_dark_models(A0, A1, A2); SP += 40; }
static void free_pmd_scale_colors_(void) { free_pmd_scale_colors(A0, (s32)A1); }

const GameFn game_free_b[] = {
    { 0x80063BC0,   22, 0xFD9C0135, free_release_track_,    "free_release_track",    0, 159 },
    { 0x800643B8,  271, 0x8A8727C3, free_initRacers_,       "free_initRacers",       0, 40712 },
    { 0x80064930,  494, 0xF4C6DF38, free_rider_setup_,      "free_rider_setup",      0, 4672 },
    { 0x800650E8,  126, 0x870D242A, free_loadRacerModels_,  "free_loadRacerModels",  0, 39324 },
    { 0x800654BC,   40, 0x50C2EC9A, free_load_dark_models_, "free_load_dark_models", 0, 91690 },
    { 0x8006555C, 1168, 0xA53CFBB5, free_pmd_scale_colors_, "free_pmd_scale_colors", 0, 4330 },
    { 0 } };
