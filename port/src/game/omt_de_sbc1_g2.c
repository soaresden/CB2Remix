/* Généré par tools/copies.py depuis sbc1_g2.c (overlay SBC1 -> OMT) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Course (overlay OMT.BIN) : bords spéciaux du maillage de collision (zones, sauts notés, sons) et
 * contrôle du rider en l'air. */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define RAND             0x80044D30u   /* rand() */
#define CMDQ_ADD         0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */

/* ---- fonctions de l'overlay ---- */
#define OMT_PLAY_VOICE      0x80069020u   /* joue l'échantillon n (n >= 0) sur la voix 17 */
#define OMT_SEGMENT_CROSS   0x80070FCCu   /* croisement de deux segments vus de dessus (p1, p2, q1, q2, &point) */
#define OMT_SLOT_CLEAR      0x80073CC4u   /* remet à zéro un emplacement de 52 octets */
#define OMT_RIDER_STATS     0x80064FB4u   /* caractéristiques de conduite du rider pour une classe (r + 1756, classe) */

/* ---- variables de l'overlay ---- */
#define MIRROR          0x800942DCu   /* s32 : -1 si la piste est en miroir (bords pris dans l'autre sens) */
#define COL_VERTS       0x8009B1A0u   /* u32 : sommets du maillage de collision (8 octets : s32 x, s32 z) */
#define COL_FACES       0x8009B1A4u   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_TIMER       0x8009B1B0u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST        0x8009B1B4u   /* s32 : plus grande distance trouvée */
#define COL_LAST        0x8009B1B8u   /* s32 : dernière face touchée (-1 : aucune) */
#define COL_FLAGS       0x8009B1BCu   /* s32 : numéro du point de départ en cours (0 ou 1) */
#define COL_START_PAIR  0x8009B1C0u   /* u32 : paire de points de départ de la course (6 octets : s16 distance,
                                       * s16 échantillon, s16 drapeau) */
#define COL_MODE_A      0x8009C330u   /* s32 : zone A par défaut de la course (1, 3 ou 76) */
#define COL_MODE_B      0x8009C340u   /* s32 : zone B par défaut de la course */
#define OMT_COURSE     0x8009C36Cu   /* u32 : description de la course (+20 s16 : numéro de piste) */
#define ZONE_SOUNDS     0x80092E68u   /* s16[3] : effets sonores tirés au hasard sur la piste 8 */

/* ---- champs du rider r (bloc de 18716 octets) ---- */
#define R_SEGMENT       0       /* u32 : segment de piste (+22 u16 : nombre de bords spéciaux, +28 : leurs numéros) */
#define R_FLAG62        62      /* s16 */
#define R_STATS         1756    /* caractéristiques de conduite */
#define R_CLASS         1836    /* s16 : classe de conduite (0 à 3) posée par les bords 41 à 43 */
#define R_CLASS_STATS   1838    /* s16 : résultat de OMT_RIDER_STATS pour cette classe */
#define R_ZONE_A        1840    /* s16 : zone A (bords 25 à 31) */
#define R_ZONE_B        1842    /* s16 : zone B (bords 33 à 36) */
#define R_TRIG          1844    /* dernier déclencheur (+4 u32) */
#define R_SPLITS_ON     2008    /* u32 x 2 : remis à zéro à chaque nouvelle entrée */
#define R_SEEN          2080    /* s16[12] : bords 51 déjà passés, +24 s16 : leur nombre ; +26 s16[5] bords 55,
                                 * +36 s16 : leur nombre */
#define R_SPLITS        2120    /* u32 : table des sauts notés du rider (52 octets : +20 note, +24 vitesse, +38 s16,
                                 * +40 s32 x, +44 s32 z du départ) */
#define R_SPLITS_MAX    2176    /* s16 */
#define R_SPLITS_N      2178    /* s16 */
#define R_SPLITS_FULL   2180    /* u32 : -1 quand il n'y a plus de place */
#define R_STATE_3246    3246    /* s16 */
#define R_DIR           18710   /* s8 : > 0 : rider qui ne compte pas les passages (sinon joueur) */
#define R_HUMAN         18711   /* u8 : paramètre des sons (non nul : joueur humain) */
#define R_PLAYER_DATA   18712   /* u32 : données du joueur */

/* cherche face dans la liste de n numéros (s16) ; renvoie sa place, ou n si elle n'y est pas */
static s32 find_face(u32 list, s32 n, u16 face) {
    s32 k = 0;
    while (k < n && (u32)(s32)rds16(list + 2 * (u32)k) != (u32)face) k++;
    return k;
}

/* bord 51 franchi (une seule fois par bord) : nouvelle entrée de la table des sauts du rider, à la position du
 * franchissement */
static void zone_jump_entry(u32 r, u32 pos, u16 face) {
    u32 seen = r + R_SEEN;
    if (find_face(seen, rds16(seen + 24), face) != rds16(seen + 24)) return;   /* déjà passé */
    if (rd32(r + R_SPLITS_FULL) == 0 && rds16(r + R_SPLITS_N) < rds16(r + R_SPLITS_MAX)) {
        if (rds16(r + R_FLAG62) != 0 && rd32(r + R_TRIG + 4) == 0) {
            wr32(r + R_SPLITS_FULL, (u32)-1);
        } else {
            u16 n = rd16(r + R_SPLITS_N);
            u32 off = (u32)(s32)(s16)n * 52;
            wr16(r + R_SPLITS_N, (u16)(n + 1));
            CALL1(OMT_SLOT_CLEAR, rd32(r + R_SPLITS) + off);
            wr32(rd32(r + R_SPLITS) + off + 40, rd32(pos));
            wr32(rd32(r + R_SPLITS) + off + 44, rd32(pos + 8));
            wr16(rd32(r + R_SPLITS) + off + 38, 0);
            wr32(r + R_SPLITS_ON, 0);
            wr32(r + R_SPLITS_ON + 4, 0);
        }
    }
    s16 n = rds16(seen + 24);
    wr16(seen + 2 * (u32)(s32)n, face);
    if (n < 11) wr16(seen + 24, (u16)(n + 1));
}

/* bord 55 franchi : effet sonore propre à la piste (piste 2 : voix après 5 bords différents ; piste 8 : un son au
 * hasard parmi trois) */
static void zone_sound(u32 r, u16 face, s16 dir, u16 human) {
    s32 snd = 32;
    s16 track = rds16(rd32(OMT_COURSE) + 20);
    if (track == 2) {
        u32 seen = r + R_SEEN + 26;
        s16 n = rds16(seen + 10);
        if (n < 5) {
            s32 k = find_face(seen, n, face);
            if (k == rds16(seen + 10)) {
                wr16(seen + 2 * (u32)k, face);
                wr16(seen + 10, (u16)(rd16(seen + 10) + 1));
            }
            if (dir == 0 && human != 0 && rds16(seen + 10) == 5) CALL1(OMT_PLAY_VOICE, 33);
        }
    } else if (track == 8) {
        s32 v = (s32)CALL0(RAND);
        snd = rds16(ZONE_SOUNDS + 2 * (u32)(v % 3));
    }
    if (snd >= 0) CALL2(CMDQ_ADD, (u32)snd, rd8(r + R_HUMAN));
}

/* bord 54 franchi dans le sens de la course : point de départ suivant (0 puis 1) ; échantillon éventuel */
static void zone_start_next(void) {
    u32 e = rd32(COL_START_PAIR) + rd32(COL_FLAGS) * 6;
    if (rds16(e) < rds32(COL_BEST) && rd32(COL_LAST) != 0 && rds16(e + 4) != 0)
        CALL1(OMT_PLAY_VOICE, (u32)(s32)rds16(e + 2));
    s32 k = rds32(COL_FLAGS);
    u32 e2 = rd32(COL_START_PAIR) + (u32)k * 6;
    wr32(COL_FLAGS, (u32)(k + 1));
    wr16(e2 + 4, 0);
    if (k + 1 >= 2) wr32(COL_FLAGS, 1);
}

/* 0x8007003C : bords spéciaux (types 25 à 55) du segment du rider r franchis par son déplacement de old à pos
 * (vecteurs s32 x, y, z) ; le sens du franchissement (-1 : dans le sens de la course, -2 : à rebours) décide de
 * l'effet : zones A et B, classe de conduite, entrées de la table des sauts, sons, points de départ */
static void omt_zone_edges(u32 r, u32 pos, u32 old) {
    SP -= 192;
    u32 ptA = SP + 32, ptB = SP + 48, hit = SP + 64;
    s16 dir = rds8(r + R_DIR);
    u32 seg = rd32(r + R_SEGMENT);
    u32 list = rd32(seg + 28);
    u16 cnt = rd16(seg + 22);
    u16 human = rd8(r + R_HUMAN);
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 va, vb;                                     /* sommets du bord, dans le sens de la course */
        if (rd32(MIRROR) == (u32)-1) { va = rd16(face + 2); vb = rd16(face); }
        else { va = rd16(face); vb = rd16(face + 2); }
        u32 pa = rd32(COL_VERTS) + va * 8, pb = rd32(COL_VERTS) + vb * 8;
        u32 type = rd16(face + 4);
        if (type < 25 || type > 55) continue;          /* table de saut : types 25 à 55 */
        if (type == 32 || (type >= 37 && type <= 40) || (type >= 44 && type <= 48)) continue;
        wr32(ptA, rd32(pa)); wr32(ptA + 4, 0); wr32(ptA + 8, rd32(pa + 4));
        wr32(ptB, rd32(pb)); wr32(ptB + 4, 0); wr32(ptB + 8, rd32(pb + 4));
        wr32(SP + 16, hit);
        s32 side = (s32)CALL4(OMT_SEGMENT_CROSS, ptA, ptB, pos, old);
        if (side == -1) {
            /* franchi dans le sens de la course */
            if (type <= 31) wr16(r + R_ZONE_A, (u16)type);
            else if (type >= 33 && type <= 36) wr16(r + R_ZONE_B, (u16)type);
            else switch (type) {
            case 41: wr16(r + R_CLASS, 2); break;
            case 42: wr16(r + R_CLASS, 1); break;
            case 43: wr16(r + R_CLASS, 3); break;
            case 51: if (dir <= 0) zone_jump_entry(r, pos, rd16(fi)); break;
            case 52:
                if (rds16(r + R_STATE_3246) == 3) wr16(r + R_STATE_3246, 4);
                if (rds8(r + R_DIR) >= 0) wr16(rd32(r + R_PLAYER_DATA) + 102, 0);
                break;
            case 53:
                if (dir <= 0) { wr32(COL_LAST, (u32)-1); wr32(COL_BEST, 4096); }
                break;
            case 54: if (dir == 0 && human != 0) zone_start_next(); break;
            case 55: if (dir <= 0) zone_sound(r, rd16(fi), dir, human); break;
            default: break;
            }
        } else if (side == -2 && type <= 54) {
            /* franchi à rebours : retour aux valeurs par défaut */
            if (type <= 31) wr16(r + R_ZONE_A, (u16)rd32(COL_MODE_A));
            else if (type >= 33 && type <= 36) wr16(r + R_ZONE_B, (u16)rd32(COL_MODE_B));
            else if (type >= 41 && type <= 43) wr16(r + R_CLASS, 0);
            else if (type == 54 && dir <= 0) {
                s32 k = rds32(COL_FLAGS) - 1;
                wr32(COL_FLAGS, (u32)k);
                if (k < 0) wr32(COL_FLAGS, 0);
            }
        }
    }
    if (rds16(r + R_FLAG62) == 0)
        wr16(r + R_CLASS_STATS, (u16)CALL2(OMT_RIDER_STATS, r + R_STATS, (u32)(s32)rds16(r + R_CLASS)));
    u32 t = rd32(COL_TIMER);
    if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    SP += 192;
}

static void omt_zone_edges_(void) { omt_zone_edges(A0, A1, A2); }

const GameFn game_omt_de_sbc1_g2[] = {
    { 0x8007003C, 436, 0xE0D8C324, omt_zone_edges_, "omt_zone_edges", 0, 236 },
    { 0 } };
