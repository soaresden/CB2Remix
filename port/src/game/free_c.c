/* Overlay FREE.BIN (course libre, chargé à la même adresse que SBC1) : sons, dessin de valeurs à l'écran, bords
 * spéciaux du maillage de collision, contrôle du rider. Le bloc du rider y a 8 octets de plus qu'en SBC1 au-delà de
 * +2012 (champs de sbc1_g2.c décalés de 8 : +2088 au lieu de +2080, +18718 au lieu de +18710…). */
#include "../game.h"

/* --- fonctions de l'exe */
#define CMDQ_ADD_BANK1   0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */
#define CMDQ_ADD         0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */
#define RAND             0x80044D30u   /* rand() */
/* --- fonctions de l'overlay */
#define FREE_DRAW_VALUE  0x8007C020u   /* dessin d'une valeur (entrée de table d'ordre, primitives, valeur, p ; 1 mot
                                          de pile) ; renvoie la prochaine primitive libre */
#define FREE_DRAW_EXTRA  0x8006C404u   /* dessin supplémentaire (écran, objet), quand FREE_EXTRA_ON */
#define FREE_DRAW_ANNOUNCE 0x8007D77Cu /* free_draw_announce (free_d.c) (entrée de table d'ordre, primitives, a, b ; 1 mot de
                                          pile) ; renvoie la prochaine primitive libre */

#define FREE_PLAY_VOICE  0x8006ADFCu   /* joue l'échantillon n (n >= 0) sur la voix 17 */
#define FREE_RIDER_STATS 0x80066DACu   /* caractéristiques de conduite du rider pour une classe (r + 1756, classe) */
#define FREE_SEGMENT_CROSS 0x80072E80u /* croisement de deux segments vus de dessus (p1, p2, q1, q2, &point) */
#define FREE_SLOT_CLEAR  0x80075AF8u   /* remet à zéro un emplacement de 52 octets */

/* --- variables de l'exe */
#define FLAG_58054       0x80058054u   /* u32 : mis à 1 quand les 5 bords 55 de la piste 2 sont passés */
#define GS_PACKET_P      0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
/* --- variables de l'overlay */
#define FREE_EXTRA_ON    0x800A3FB4u   /* u32 : non nul : free_draw_value fait aussi FREE_DRAW_EXTRA */
#define FREE_ANNOUNCE_ARG 0x800A4138u   /* s32 : paramètre de FREE_DRAW_ANNOUNCE (dernier argument - 1) */

#define MIRROR           0x800A87B8u   /* s32 : -1 si la piste est en miroir (bords pris dans l'autre sens) */
#define COL_VERTS        0x800A2E10u   /* u32 : sommets du maillage de collision (8 octets : s32 x, s32 z) */
#define COL_FACES        0x800A2E14u   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_TIMER        0x800A2E20u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST         0x800A2E24u   /* s32 : plus grande distance trouvée */
#define COL_LAST         0x800A2E28u   /* s32 : dernière face touchée (-1 : aucune) */
#define COL_FLAGS        0x800A2E2Cu   /* s32 : numéro du point de départ en cours (0 ou 1) */
#define COL_START_PAIR   0x800A2E30u   /* u32 : paire de points de départ (6 octets : s16 distance, s16 échantillon,
                                          s16 drapeau) */
#define COL_MODE_A       0x800A3FB0u   /* s32 : zone A par défaut de la course */
#define COL_MODE_B       0x800A3FC0u   /* s32 : zone B par défaut de la course */
#define FREE_COURSE      0x800A3FECu   /* u32 : description de la course (+20 s16 : numéro de piste) */
#define FREE_OBJ_3DAC    0x800A3DACu   /* u32 : objet (+4, +6 s16 remis à -1 quand les 5 bords 55 sont passés) */
#define ZONE_SOUNDS      0x800973A0u   /* s16[3] : effets sonores tirés au hasard sur la piste 8 */

/* --- champs du rider r (FREE) */
#define R_SEGMENT        0       /* u32 : segment de piste (+22 u16 : nombre de bords spéciaux, +28 : leurs numéros) */
#define R_FLAG62         62      /* s16 : 0 au sol */
#define R_STATS          1756    /* caractéristiques de conduite */
#define R_CLASS          1836    /* s16 : classe de conduite (0 à 3) posée par les bords 41 à 43 */
#define R_CLASS_STATS    1838    /* s16 : résultat de FREE_RIDER_STATS pour cette classe */
#define R_ZONE_A         1840    /* s16 : zone A (bords 25 à 31) */
#define R_ZONE_B         1842    /* s16 : zone B (bords 33 à 36) */
#define R_TRIG           1844    /* dernier déclencheur (+4 u32) */
#define R_SPLITS_ON      2008    /* u32 x 2 : remis à zéro à chaque nouvelle entrée */
#define R_SEEN           2088    /* s16[12] : bords 51 déjà passés, +24 s16 : leur nombre ; +26 s16[5] bords 55,
                                  * +36 s16 : leur nombre */
#define R_SPLITS         2128    /* u32 : table des sauts notés du rider (52 octets : +38 s16, +40 x, +44 z) */
#define R_SPLITS_MAX     2184    /* s16 */
#define R_SPLITS_N       2186    /* s16 */
#define R_SPLITS_FULL    2188    /* u32 : -1 quand il n'y a plus de place */
#define R_GATES          3254    /* s16 : portes 49, 50, 52 passées dans l'ordre (1 -> 2 -> 3 -> 4) */
#define R_DIR            18718   /* s8 : > 0 : rider qui ne compte pas les passages (sinon joueur) */
#define R_HUMAN          18719   /* u8 : paramètre des sons (non nul : joueur humain) */

#define VOICE_16         0x10000u      /* masque de la voix 16 */

/* entrée 3 de la table d'ordre de l'écran (écran +4 : table d'ordre) */
static u32 ot_entry3(u32 screen) { return rd32(screen + 4) + 12; }

/* 0x8006AE40 : joue le son n sur la voix 16 (rien si n < 0) ; pour les sortes 5 et 6, le son est 26 pour n de 29
 * à 33, et 27 sinon */
static void free_say(s32 n, s32 kind) {
    if (n < 0) return;
    SP -= 24;
    if (kind == 5 || kind == 6) n = (n >= 29 && n < 34) ? 26 : 27;
    CALL2(CMDQ_ADD_BANK1, VOICE_16, (u32)n);
    SP += 24;
}
static void free_say_(void) { free_say((s32)A0, (s32)A1); }

/* 0x8006C364 : dessine la valeur de l'objet (+20 : s32), prise avec le signe de sense (0 : valeur nulle), si
 * l'entrée p n'est pas négative ; puis le dessin supplémentaire s'il est demandé */
static void free_draw_value(u32 screen, u32 obj, u32 p, s32 sense, u32 extra) {
    SP -= 40;
    s32 v = rds32(obj + 20);
    if (sense < 0) v = -v;
    else if (sense == 0) v = 0;
    if (rds32(p) >= 0) {
        wr32(SP + 16, extra);
        wr32(GS_PACKET_P, CALL4(FREE_DRAW_VALUE, ot_entry3(screen), rd32(GS_PACKET_P), (u32)v, p));
    }
    if (rd32(FREE_EXTRA_ON)) CALL2(FREE_DRAW_EXTRA, screen, obj);
    SP += 40;
}
static void free_draw_value_(void) { free_draw_value(A0, A1, A2, (s32)A3, game_arg(4)); }

/* 0x8006CBF0 : dessine une jauge dans l'entrée 3 de la table d'ordre de l'écran */
static void free_draw_gauge(u32 screen, u32 a, u32 b, u32 c, s32 d) {
    SP -= 32;
    wr32(FREE_ANNOUNCE_ARG, (u32)(d - 1));
    wr32(SP + 16, c);
    wr32(GS_PACKET_P, CALL4(FREE_DRAW_ANNOUNCE, ot_entry3(screen), rd32(GS_PACKET_P), a, b));
    SP += 32;
}
static void free_draw_gauge_(void) { free_draw_gauge(A0, A1, A2, A3, (s32)game_arg(4)); }

/* cherche face dans la liste de n numéros (s16) ; renvoie sa place, ou n si elle n'y est pas */
static s32 find_face(u32 list, s32 n, u16 face) {
    s32 k = 0;
    while (k < n && (u32)(s32)rds16(list + 2 * (u32)k) != (u32)face) k++;
    return k;
}

/* bord 51 franchi (une seule fois par bord) : nouvelle entrée de la table des sauts du rider, à la position du
 * franchissement ; voix 10 pour le joueur */
static void zone_jump_entry(u32 r, u32 pos, u16 face, s16 dir, u16 human) {
    u32 seen = r + R_SEEN;
    if (find_face(seen, rds16(seen + 24), face) != rds16(seen + 24)) return;   /* déjà passé */
    if (rd32(r + R_SPLITS_FULL) == 0 && rds16(r + R_SPLITS_N) < rds16(r + R_SPLITS_MAX)) {
        if (rds16(r + R_FLAG62) != 0 && rd32(r + R_TRIG + 4) == 0) {
            wr32(r + R_SPLITS_FULL, (u32)-1);
        } else {
            u16 n = rd16(r + R_SPLITS_N);
            u32 off = (u32)(s32)(s16)n * 52;
            wr16(r + R_SPLITS_N, (u16)(n + 1));
            CALL1(FREE_SLOT_CLEAR, rd32(r + R_SPLITS) + off);
            wr32(rd32(r + R_SPLITS) + off + 40, rd32(pos));
            wr32(rd32(r + R_SPLITS) + off + 44, rd32(pos + 8));
            wr16(rd32(r + R_SPLITS) + off + 38, 0);
            wr32(r + R_SPLITS_ON, 0);
            wr32(r + R_SPLITS_ON + 4, 0);
            if (dir == 0 && human != 0 && rd32(r + R_TRIG + 4) == 0) CALL1(FREE_PLAY_VOICE, 10);
        }
    }
    s16 n = rds16(seen + 24);
    wr16(seen + 2 * (u32)(s32)n, face);
    if (n < 11) wr16(seen + 24, (u16)(n + 1));
}

/* bord 55 franchi : effet sonore propre à la piste (piste 2 : voix 26 après 5 bords différents ; piste 8 : un son au
 * hasard parmi trois) */
static void zone_sound(u32 r, u16 face, s16 dir, u16 human) {
    s32 snd = 32;
    s16 track = rds16(rd32(FREE_COURSE) + 20);
    if (track == 2) {
        u32 seen = r + R_SEEN + 26;
        s16 n = rds16(seen + 10);
        if (n < 5) {
            s32 k = find_face(seen, n, face);
            if (k == rds16(seen + 10)) {
                wr16(seen + 2 * (u32)k, face);
                wr16(seen + 10, (u16)(rd16(seen + 10) + 1));
            }
            if (dir == 0 && human != 0 && rds16(seen + 10) == 5) {
                u32 o = rd32(FREE_OBJ_3DAC);
                wr32(FLAG_58054, 1);
                wr16(o + 4, 0xFFFF);
                wr16(o + 6, 0xFFFF);
                CALL1(FREE_PLAY_VOICE, 26);
            }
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
        CALL1(FREE_PLAY_VOICE, (u32)(s32)rds16(e + 2));
    s32 k = rds32(COL_FLAGS);
    u32 e2 = rd32(COL_START_PAIR) + (u32)k * 6;
    wr32(COL_FLAGS, (u32)(k + 1));
    wr16(e2 + 4, 0);
    if (k + 1 >= 2) wr32(COL_FLAGS, 1);
}

/* passe à l'étape suivante des portes (bords 49, 50, 52) si le rider en est à l'étape attendue */
static void gate_step(u32 r, s16 expect) {
    if (rds16(r + R_GATES) == expect) wr16(r + R_GATES, (u16)(expect + 1));
}

/* 0x80071EA4 : bords spéciaux (types 25 à 55) du segment du rider r franchis par son déplacement de old à pos
 * (vecteurs s32 x, y, z) ; le sens du franchissement (-1 : dans le sens de la course, -2 : à rebours) décide de
 * l'effet : zones A et B, classe de conduite, portes, entrées de la table des sauts, sons, points de départ */
static void free_zone_edges(u32 r, u32 pos, u32 old) {
    SP -= 208;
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
        s32 side = (s32)CALL4(FREE_SEGMENT_CROSS, ptA, ptB, pos, old);
        if (side == -1) {
            /* franchi dans le sens de la course */
            if (type <= 31) wr16(r + R_ZONE_A, (u16)type);
            else if (type >= 33 && type <= 36) wr16(r + R_ZONE_B, (u16)type);
            else switch (type) {
            case 41: wr16(r + R_CLASS, 2); break;
            case 42: wr16(r + R_CLASS, 1); break;
            case 43: wr16(r + R_CLASS, 3); break;
            case 49: gate_step(r, 1); break;
            case 50: gate_step(r, 2); break;
            case 51: if (dir <= 0) zone_jump_entry(r, pos, rd16(fi), dir, human); break;
            case 52: gate_step(r, 3); break;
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
        wr16(r + R_CLASS_STATS, (u16)CALL2(FREE_RIDER_STATS, r + R_STATS, (u32)(s32)rds16(r + R_CLASS)));
    u32 t = rd32(COL_TIMER);
    if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    SP += 208;
}
static void free_zone_edges_(void) { free_zone_edges(A0, A1, A2); }

/* ================================================================== contrôle du rider (free_playerAirControl)
 *
 * Rider r (voir sbc1_b.c ; décalés de 8 au-delà de +2012) : +26 s16 état du saut (0 rien, 1 accroupi, 2 élan, 3 en l'air,
 * 4/5 réception), +28 s16, +32/+36 s32 pentes avant / de côté sous le rider, +40 état de l'image (88 octets : +0
 * boutons tenus, +4 position), +128 état de l'image précédente, +216 celui d'avant, +62 s16 0 : au sol (sinon 1 ou 2 :
 * en l'air), +150 s16 contact avec le sol, +472/+474/+476 s16 angles x/y/z, +484 bloc d'animation (+1244 s32 -1 :
 * animation finie, +1248 animation, +1252 image, +1256 mode), +1752 caméra, +1756 caractéristiques de conduite
 * (+36, +40 vitesses, +44..+56 virage, +60 tolérance de réception, +64, +76 son), +1844 chute (+0 genre, +4 en chute,
 * +8 valeur de l'image précédente, +12 s16 bascule, +16/+20 s32 rotations avant / de côté, +24/+28 angles, +32
 * élan du saut, +36, +40/+42 s16 tours, +44 s16 délai, +46 s16), +1956/+1960 s32 rotations accumulées, +1964 effets
 * (+20 s16), +1992 effets (+16, +20, +64, +68, +76), +2132 saut en cours (52 octets, voir R_SPLITS), +3128 réglages
 * de la planche (+4 vitesse de rotation, +8, +12 inclinaison maximale), +3132 s16 inclinaison, +3134 s16 temps en
 * l'air, +3136 s16, +3138 s16[2][2] figures enchaînées (+3146 s16[2] place), +3150 s16 figure en cours, +3152 s16,
 * +3154 s16, +3156 s16 sens inversé (0 ou 42), +3160, +3164 s32 commande avant / arrière, +3248/+3252 s16 angles de
 * la planche, +3260 s32 boutons enregistrés (+3616 : u16 chacun, 7500 au plus), +3264 s32 images, +18616, +18624,
 * +18664..+18672 vitesse x, y, z, +18680 vitesse horizontale, +18684 vitesse au début de la chute, +18694 s16 grab
 * (1 ou 2 : en cours, 3 : possible), +18698 s16 cap du grab, +18700 s16, +18702 s16, +18704 s16, +18708 traînée de
 * particules, +18712 s16, +18714 s16 état du grab. */

/* ---- fonctions de l'exe ---- */
#define SQUARE_ROOT0         0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define RATAN2               0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
/* ---- fonctions de l'overlay ---- */
#define FREE_SET_ROTATION    0x80094AFCu   /* nouvelle rotation courante (angles), matrices remises à l'identité */
#define FREE_READ_TRICKS     0x8006B344u   /* free_readTrickCombos(r) : figure faite (ou tenue), 0 sinon */
#define FREE_JUMP_PUSH       0x80062A90u   /* poussée du saut (r, 0) */
#define FREE_JUMP_START      0x80062888u   /* départ du saut (r, 0 : saut, 1 : petit saut) */
#define FREE_APPLY_GRAVITY   0x80061F34u   /* free_apply_gravity(r) */
#define FREE_LIMIT_SPEED     0x800622FCu   /* free_limit_speed(r, ralentir, moitié, a3 ; 2 mots de pile) */
#define FREE_RIDER_NUDGE     0x800628ECu   /* free_rider_nudge(r, direction) */
#define FREE_RIDER_STEP_RAIL 0x8006D66Cu   /* free_rider_step_rail(r) : avance le rider */
#define FREE_RIDER_AXES      0x8006B5B4u   /* free_riderAxes(r, joueur) : commandes analogiques */
#define FREE_STEER_VELOCITY  0x8006256Cu   /* free_steer_velocity(r, virage maximal, diviseur) */
#define FREE_JUMP_SCORE      0x8006AEBCu   /* note du saut qui se termine (r, saut) */
#define FREE_SAY             0x8006AE40u   /* voix du rider (numéro, jeu de voix) */
#define FREE_SLOPE_AVERAGE   0x80062720u   /* free_slope_average(r) : (pente avant << 16) | pente de côté */
#define FREE_ANIM_SET        0x80066B6Cu   /* pose une animation (bloc r + 484, numéro, mode, vitesse) */
#define FREE_GRAB_STEP       0x8006B930u   /* grab en cours (r) */
#define FREE_RIDER_MATRICES  0x8006AA5Cu   /* free_riderMatrices(r) */
#define FREE_CAMERA_PUSH     0x80060820u   /* free_camera_push(caméra, position) */
#define FREE_PARTICLES_EMIT  0x8007AC78u   /* free_particles_emit(groupe, dx, dy, dz ; 1 mot de pile) */
/* ---- variables ---- */
#define KEYMAP          0x8009E1F4u   /* u16[] : masque de boutons de chaque commande du rider (décalages ci-dessous) */
#define KEY_UP          0             /* avant (commande +3164 positive) */
#define KEY_DOWN        2             /* arrière */
#define KEY_LEFT        4
#define KEY_RIGHT       6
#define KEY_JUMP        10
#define KEY_CARVE       12            /* virage appuyé (autres réglages de virage), probable */
#define KEY_DEBUG_A     20            /* avec KEY_DEBUG_B : remet à zéro trois variables de la course */
#define KEY_GRAB_B      22
#define KEY_GRAB_A      26
#define KEY_DEBUG_B     30
#define SPIN_MULT_X     0x80096DF0u   /* s32 : multiplicateur du virage sans KEY_CARVE */
#define SPIN_MULT_Y     0x80096DF4u   /* s32 : multiplicateur du virage avec KEY_CARVE */
#define JUMP_VOICES     0x800988A8u   /* s16[3] : voix au départ d'un saut */
#define TRICK_LINKS     0x80098824u   /* (s16 figure, s16 figure qui peut l'enchaîner), fini par 0 */
#define RACE_FLAGS      0x800A3D74u   /* u32 : drapeaux d'état de la course */
#define RACE_VAR_3FD0   0x800A3FD0u
#define RACE_VAR_4030   0x800A4030u

/* variables locales de free_playerAirControl (dans le code d'origine : registres s1..s7, fp et cadre de pile) */
typedef struct {
    u32 r, trig, ext, stats, jump;    /* rider, r + 1844, r + 484, r + 1756, r + 2132 */
    u32 arg1, arg2;
    u32 pad, prev;                    /* boutons tenus, boutons de l'image précédente */
    u32 cam, board;                   /* r + 1752, r + 3128 */
    s16 dir; u16 human, voice;        /* +18718, +18719, jeu de voix du joueur */
    s32 anim, anim_q, anim_r;         /* animation (ramenée sous 44), (anim - 38) / 2 et reste */
    s32 speed;                        /* +18680 à l'entrée */
    s32 slot;                         /* +3150 */
    s32 trick;                        /* figure lue aux boutons */
    s32 crashed;                      /* -1 : chute posée par cette image */
    s32 spin_x, spin_y;               /* +1824, +1828 : durée de l'appui à droite (> 0) ou à gauche (< 0) */
    s32 blend, anim_speed;            /* mode et vitesse de l'animation à poser */
    u16 save_ax;                      /* angle x gardé */
    s32 turn;                         /* virage de l'image, puis cap */
    s32 dang;                         /* écart d'angle */
    s32 anim_id;                      /* animation choisie */
    s32 zone30;                       /* -1 : zone A 30 */
    s32 slope_f, slope_s;             /* pentes avant et de côté */
} Air;

static u32 key(u32 k) { return rd16(KEYMAP + k); }
static u32 pressed(const Air *a, u32 k) { return (a->pad ^ a->prev) & a->pad & key(k); }
static s32 sign12(s32 v) { return (s32)((u32)v << 20) >> 20; }
static s32 iabs32(s32 v) { return v < 0 ? -v : v; }
/* division du code d'origine (break 7 si diviseur nul : jamais vu ici) */
static s32 sdiv(s32 a, s32 b) { return b == 0 ? 0 : (b == -1 ? (s32)(0u - (u32)a) : a / b); }
static s32 mul(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }

/* chute : genre kind, sous-genre sub (si aucune n'est en cours), vitesse gardée, chutes comptées ; son 7 */
static void crash_start(u32 r, u32 kind, u32 sub) {
    if (rd32(r + 1848) == 0) {
        wr32(r + 1848, kind);
        wr32(r + 1844, sub);
        wr32(r + 18684, rd32(r + 18680));
        if (rds16(r + 18712) != 0 && rds16(rd32(r + 1752)) != 3) wr16(r + 3286, (u16)(rd16(r + 3286) + 1));
    }
    if (rd8(r + 18719) != 0) CALL2(CMDQ_ADD, 7, rd8(r + 18719));
}

/* vitesse (x, y, z et horizontale) ramenée à 35 % */
static void speed_cut(u32 r) {
    for (u32 o = 18664; o <= 18680; o += o == 18672 ? 8 : 4) wr32(r + o, (u32)(mul(rds32(r + o), 35) / 100));
}

/* entrée : variables locales, rotation, figure lue aux boutons */
static void air_begin(Air *a) {
    u32 r = a->r;
    a->save_ax = rd16(r + 472);
    a->slot = rds16(r + 3150);
    a->spin_x = rds32(r + 1824);
    a->dir = rds8(r + 18718);
    a->spin_y = rds32(r + 1828);
    a->zone30 = rds16(r + 1840) == 30 ? -1 : 0;
    a->cam = rd32(r + 1752);
    a->board = rd32(r + 3128);
    a->human = rd8(r + 18719);
    a->voice = rd8(rd32(r + 18720) + 3);
    a->speed = rds32(r + 18680);
    a->pad = rd32(r + 40);
    a->prev = rd32(r + 128);
    a->crashed = 0; a->blend = 1; a->anim_speed = 0; a->turn = 0; a->dang = 0; a->anim_id = 36;
    u16 gates = rd16(r + R_GATES), grab = rd16(r + 18694);
    wr32(r + 64, 0);
    wr16(r + 18624, 0);
    wr16(r + 3256, gates);                          /* état des portes et du grab de l'image précédente */
    wr16(r + 18696, grab);
    wr32(a->trig + 8, rd32(a->trig + 4));
    wr16(r + 472, 0); wr16(r + 476, 0);
    CALL1(FREE_SET_ROTATION, r + 472);
    s32 an = rds32(a->ext + 1248);
    if (an >= 44) an -= 42;
    a->anim = an;
    a->anim_q = (an - 38) / 2;
    a->anim_r = (an - 38) % 2;
    a->trick = (s32)CALL2(FREE_READ_TRICKS, r, (u32)(s32)rds16(r + 4 * (u32)a->slot + 3138));
    wr16(r + 1984, (u32)(s32)rds16(r + 3156) != rd32(r + 3160) ? 0xFFFF : 0);
}

/* commande avant / arrière (+3164 : durée de l'appui, signée) */
static void air_pitch_input(Air *a) {
    u32 r = a->r, st = rd16(r + 26);
    if ((a->pad & key(KEY_CARVE)) || st == 1 || st == 2) { wr32(r + 3164, 0); return; }
    if (rds16(r + 62) != 0) return;
    s32 v = rds32(r + 3164);
    if (a->pad & key(KEY_UP)) wr32(r + 3164, (u32)(v < 0 ? 1 : v + 1));
    else if (a->pad & key(KEY_DOWN)) wr32(r + 3164, (u32)(v > 0 ? -1 : v - 1));
    else wr32(r + 3164, 0);
}

/* poussées du saut (sauf zone A 30 ou trop vite) */
static void jump_push(Air *a) {
    if (a->zone30 == 0 && a->speed <= 0x8FC8) { CALL2(FREE_JUMP_PUSH, a->r, 0); CALL2(FREE_JUMP_PUSH, a->r, 0); }
}

/* état du saut (+26) : élan tenu, départ */
static void air_jump_state(Air *a) {
    u32 r = a->r, trig = a->trig;
    s16 st = rds16(r + 26);
    if (st == 2 && rd32(trig + 32) != 0 && !(a->pad & key(KEY_JUMP))) {
        wr16(r + 26, 3); wr16(r + 28, 0);
        st = rds16(r + 26);
    }
    switch (st) {
    case 2: {                                       /* élan : dure tant que le bouton est tenu */
        u32 v = rd32(trig + 32);
        if (v == 0) wr16(r + 26, 0);
        else if (a->pad & key(KEY_JUMP)) wr32(trig + 32, v + 1);
        else { wr16(r + 26, 3); wr16(r + 28, 0); }
        break;
    }
    case 3:                                         /* départ du saut */
        if (rds16(r + 150) != 0) break;
        jump_push(a);
        if (rds16(r + 28) == 0) {
            CALL2(FREE_JUMP_START, r, 0);
            wr16(r + 28, 0xFFFF);
            if (a->dir <= 0) CALL2(CMDQ_ADD, 3, a->human);
        }
        wr16(r + 62, 2);
        if (rd32(trig + 20) != 0 || rd32(trig + 16) != 0) {
            s32 k = (s32)CALL0(RAND) % 3;
            s16 n = rds16(JUMP_VOICES + 2 * (u32)k);
            if (a->dir == 0 && a->human != 0) CALL2(FREE_SAY, (u32)(s32)n, a->voice);
        }
        break;
    case 4:                                         /* petit saut */
        jump_push(a);
        CALL2(FREE_JUMP_START, r, 1);
        wr16(r + 62, 1);
        wr16(r + 26, 0);
        if (a->dir <= 0) CALL2(CMDQ_ADD, 3, a->human);
        break;
    default: break;
    }
}

/* pesanteur, vitesse limitée, fin de grab trop penché (chute), pas du rider, commandes analogiques */
static void air_move(Air *a) {
    u32 r = a->r;
    CALL1(FREE_APPLY_GRAVITY, r);
    u32 half = 0;
    if (rd32(a->stats + 64) != 0) half = rds16(r + 1984) != 0 ? (u32)-1 : 0;
    wr32(SP + 16, a->arg1); wr32(SP + 20, a->arg2);
    CALL4(FREE_LIMIT_SPEED, r, (u32)(s32)rds16(r + 62), half, (a->pad ^ a->prev) & key(KEY_JUMP));
    if (rds16(r + 62) == 0 && rds16(r + 18694) == 3) {
        s32 deg = (s32)((u32)(s32)rds16(r + 18700) << 12) / 360;
        if (iabs32(deg) >= 854) {
            CALL2(FREE_RIDER_NUDGE, r, 0);
            wr16(r + 18694, 0);
            crash_start(r, 3, 0);
        }
    }
    CALL1(FREE_RIDER_STEP_RAIL, r);
    CALL2(FREE_RIDER_AXES, r, 0);
}

/* rotation tenue pendant l'élan : compteur c augmenté (sens +1) ou diminué tant que la commande k reste tenue (et
 * que la vitesse dépasse le seuil), remis à zéro quand elle est lâchée */
static void spin_hold(Air *a, u32 c, u32 k, s32 sense) {
    u32 m = key(k);
    if ((a->pad & m) && (a->prev & m)) {
        if (rds32(a->stats + 40) < a->speed) wr32(c, rd32(c) + (u32)sense);
    } else {
        s32 v = rds32(c);
        if (sense > 0 ? v > 0 : v < 0) wr32(c, 0);
    }
}
static void air_spin_keys(Air *a) {
    if (rds16(a->r + 26) != 2 || !(a->pad & key(KEY_JUMP))) return;
    spin_hold(a, a->trig + 20, KEY_RIGHT, 1);
    spin_hold(a, a->trig + 20, KEY_LEFT, -1);
    spin_hold(a, a->trig + 16, KEY_UP, 1);
    spin_hold(a, a->trig + 16, KEY_DOWN, -1);
}

/* virage maximal selon la vitesse (KEY_CARVE lâché) */
static s32 turn_limit(Air *a) {
    s32 hi = rds32(a->stats + 40);
    if (a->speed < hi) return 136;
    s32 lo = rds32(a->stats + 36);
    if (a->speed >= lo) return rds32(a->stats + 44);
    s32 base = rds32(a->stats + 44);
    s32 k = 136 - base;
    if (k < 0) k = 0;
    k = mul(k, (lo - a->speed) >> 6);
    return sdiv(k, (lo - hi) >> 6) + base;
}

/* virage au sol par la croix (rider qui ne chute pas) */
static void air_turn_input(Air *a) {
    u32 r = a->r;
    if (a->pad & key(KEY_CARVE)) {
        if ((a->spin_x > 0 && (a->pad & key(KEY_RIGHT))) || (a->spin_x < 0 && (a->pad & key(KEY_LEFT))))
            a->anim_speed = 6;
        a->spin_x = 0;
        if (rds16(r + 3132) >= 0 && (a->pad & key(KEY_RIGHT)) && !(a->prev & key(KEY_LEFT))) {
            if (a->spin_y > 0) {
                s32 t = mul(a->spin_y, rds32(SPIN_MULT_Y));
                a->turn = t < 137 ? t : 136;
            }
            a->spin_y++;
        } else if (a->spin_y > 0) a->spin_y = 0;
        if (rds16(r + 3132) <= 0 && (a->pad & key(KEY_LEFT)) && !(a->prev & key(KEY_RIGHT))) {
            if (a->spin_y < 0) {
                s32 t = mul(a->spin_y, rds32(SPIN_MULT_Y));
                a->turn = t < -136 ? -136 : t;
            }
            a->spin_y--;
        } else if (a->spin_y < 0) a->spin_y = 0;
    } else {
        if ((a->spin_y > 0 && (a->pad & key(KEY_RIGHT))) || (a->spin_y < 0 && (a->pad & key(KEY_LEFT))))
            a->anim_speed = 6;
        a->spin_y = 0;
        if (rds16(r + 3132) >= 0 && (a->pad & key(KEY_RIGHT)) && !(a->prev & key(KEY_LEFT))) {
            if (a->spin_x > 0) {
                s32 t = mul(a->spin_x, rds32(SPIN_MULT_X));
                s32 lim = turn_limit(a);
                a->turn = lim < t ? lim : t;
            }
            a->spin_x++;
        } else if (a->spin_x > 0) a->spin_x = 0;
        if (rds16(r + 3132) <= 0 && (a->pad & key(KEY_LEFT)) && !(a->prev & key(KEY_RIGHT))) {
            if (a->spin_x < 0) {
                s32 t = mul(a->spin_x, rds32(SPIN_MULT_X));
                s32 lim = -turn_limit(a);
                a->turn = t < lim ? lim : t;
            }
            a->spin_x--;
        } else if (a->spin_x < 0) a->spin_x = 0;
    }
}

/* racine carrée signée */
static s32 ssqrt(s32 v) { return v >= 0 ? (s32)CALL1(SQUARE_ROOT0, (u32)v) : -(s32)CALL1(SQUARE_ROOT0, (u32)-v); }

/* virage et rotations : au sol, virage renforcé par la pente de côté ; en l'air, rotations de côté (+20) et avant
 * (+16) accumulées dans +1956 / +1960 */
static void air_turn(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rds16(r + 62) == 0) {
        s32 side = rds32(r + 36);
        if (rds16(r + 3156) == 0) side = -side;
        if ((side < 0 && a->turn < 0) || (side > 0 && a->turn > 0)) {
            s32 m = iabs32(side);
            if (m >= 513) m = 512;
            a->turn += mul(a->turn, m) >> 9;
        }
        if (rds32(r + 3164) < 0) a->turn >>= 2;
    } else {
        s32 v = rds32(trig + 20);
        if (v != 0) {
            s32 t = mul(v, 35) / 25;
            if ((u32)(t + 100) >= 201) t = ssqrt(t);
            else t /= 10;
            s32 p = mul(t, rds32(a->board + 4));
            t = (p < 0 ? p + 4095 : p) >> 12;
            a->turn += rds16(r + 3248) != 0 ? t * 12 : t * 28;
            v = rds32(trig + 20);
            if (v > 0 && a->turn < 0) a->turn = 1;
            else if (v <= 0 && a->turn > 0) a->turn = -1;
            s32 acc = (s32)(rd32(r + 1956) + (u32)a->turn);
            wr32(r + 1956, (u32)acc);
            wr32(trig + 28, (u32)((acc + 512) >> 11));
        }
    }
    if (rds16(r + 18694) == 0) wr16(r + 474, (u16)(rd16(r + 474) + (u32)a->turn));
    if (rds16(r + 62) != 0) {
        s32 v = rds32(trig + 16);
        if (v != 0) {
            s32 t = ssqrt(mul(v, 33) / 25);
            s16 rev = rds16(r + 3156);
            if (rev != 0) t = -t;
            s32 p = mul(t * 12, rds32(a->board + 4));
            a->dang = (p < 0 ? p + 4095 : p) >> 12;
            s32 acc = rds32(r + 1960);
            acc = rev != 0 ? acc - a->dang : acc + a->dang;
            wr32(r + 1960, (u32)acc);
            wr32(trig + 24, (u32)(acc >= 0 ? (acc + 1024) >> 12 : -((-(acc - 1024)) >> 12)));
        }
        wr16(r + 3248, (u16)(rd16(r + 3248) + (u32)a->dang));
    }
    wr16(r + 3248, (u16)sign12(rds16(r + 3248)));
    if (rds16(r + 62) == 0 && rds16(r + 18694) == 0) {
        if (a->pad & key(KEY_CARVE)) CALL3(FREE_STEER_VELOCITY, r, rd32(a->stats + 52), rd32(a->stats + 56));
        else CALL3(FREE_STEER_VELOCITY, r, rd32(a->stats + 44), rd32(a->stats + 48));
    }
}

/* virage interdit (chute, élan, grab…) : la vitesse suit le cap ; délai +44 */
static void air_no_turn(Air *a) {
    u32 r = a->r;
    a->spin_x = 0; a->spin_y = 0;
    if (rds16(r + 62) != 0) return;
    u32 fwd = (a->pad & key(KEY_CARVE)) ? CALL3(FREE_STEER_VELOCITY, r, rd32(a->stats + 52), rd32(a->stats + 56))
                                         : CALL3(FREE_STEER_VELOCITY, r, rd32(a->stats + 44), rd32(a->stats + 48));
    if ((rds16(r + 3156) != 0) == (fwd != 0)) wr16(a->trig + 44, (u16)(rd16(a->trig + 44) - 1));
    else wr16(a->trig + 44, 15);
}

/* inclinaison (+3132) par la croix, bornée par la planche */
static void air_lean(Air *a) {
    u32 r = a->r;
    s32 lean = rds16(r + 3132);
    if ((a->pad & key(KEY_LEFT)) && lean <= 0) lean--;
    else if (a->pad & key(KEY_RIGHT)) lean++;
    else if (lean != 0) lean += lean > 0 ? -1 : 1;
    s32 lim = rds16(a->board + 12);
    if (lim < lean) lean = lim;
    else if (lean < -lim) lean = -lim;
    wr16(r + 3132, (u16)lean);
}

/* échantillon commentant un saut noté selon sa note (5 sous 600, puis un de plus par centaine, 9 dès 900) */
static s32 jump_comment(s32 score) {
    if (score < 600) return 5;
    if (score < 700) return 6;
    if (score < 800) return 7;
    if (score < 900) return 8;
    return 9;
}

/* réception (contact avec le sol) : chute si la figure n'est pas finie, si le rider tourne trop ou si la planche
 * est en travers ; note du saut ; fin des rotations */
static void ground_land(Air *a) {
    u32 r = a->r, trig = a->trig, jump = a->jump;
    if (rd32(a->ext + 1256) != 3 && (u32)(a->anim - 23) < 13) {     /* figure pas finie */
        wr16(r + 474, (u16)a->turn);
        wr32(r + 2076, 60);
        if (a->crashed == 0) { crash_start(r, 3, 0); a->crashed = -1; }
    }
    s32 sp = rds32(r + 18680);
    if (rds16(r + 3134) >= 31 && rds32(a->stats + 40) < sp) {        /* long saut, rapide */
        s32 m = iabs32(a->dang);
        if (m >= 1025) m = 2048 - m;
        m += rds16(a->board + 8);
        if (m >= rds32(a->stats + 60)) {                            /* reçu de travers */
            wr32(r + 2076, 60);
            if (a->crashed == 0) { crash_start(r, 3, 0); a->crashed = -1; }
            wr16(r + 474, (u16)a->turn);
            speed_cut(r);
        }
        wr16(r + 3136, 0);
    } else wr16(r + 3136, 0xFFFF);
    if (rds16(trig + 12) != 0 || (u16)(rd16(r + 3248) + 1024) >= 2049) {   /* bascule, ou planche à l'envers */
        wr32(r + 2076, 60);
        if (a->crashed == 0) {
            s16 tip = rds16(trig + 12);
            if (tip != 0) crash_start(r, 1, tip > 0 ? 2 : 1);
            else crash_start(r, 3, 0);
            a->crashed = -1;
        }
        wr16(r + 474, (u16)a->turn);
        speed_cut(r);
    }
    wr32(jump + 20, CALL2(FREE_JUMP_SCORE, r, jump));
    if (rd32(r + 2188) != 0) {
        s32 say = -1;                                               /* commentaire selon la note */
        if (rd32(trig + 4) != 0) wr32(r + 2012, (u32)-1);
        else if (rd8(jump + 4) != 0 || rds16(jump + 10) != 0 || rds16(jump + 12) != 0) {
            say = jump_comment(rds32(jump + 20));
            wr32(r + 2012, 1);
        } else { say = 10; wr32(r + 2012, 0); wr32(jump + 20, 0); wr16(jump + 38, 0); }
        if (say >= 0 && a->dir == 0 && a->human != 0) CALL1(FREE_PLAY_VOICE, (u32)say);
        wr32(r + 1968, 90);
        wr16(r + 1972, 0xFC00);
        s16 n = rds16(r + 2186);
        if (n < rds16(r + 2184) && rd32(r + 2128) != 0) {
            if (a->dir >= 0) {                                       /* saut noté dans la table */
                u32 dst = rd32(r + 2128) + 52 * (u32)(s32)n;
                for (u32 k = 0; k < 52; k += 4) wr32(dst + k, rd32(jump + k));
                wr16(trig + 56, (u16)(rd16(trig + 56) + rd32(jump + 20)));
            }
            wr16(r + 2186, (u16)(rd16(r + 2186) + 1));
            wr32(r + 2008, 0); wr32(r + 2068, 0);
        }
        wr32(r + 2188, 0);
    }
    wr16(r + 1986, 0);
    wr32(trig + 32, 0); wr32(trig + 20, 0); wr32(trig + 16, 0);
    wr16(r + 3248, 0);
    wr32(r + 1956, 0); wr32(r + 1960, 0);
    wr16(r + 26, 0);
    wr16(trig + 42, 0xFFFF); wr16(trig + 40, 0xFFFF);
    for (u32 i = 0; i < 2; i++)
        for (u32 j = 0; j < 2; j++) wr16(r + 1918 + 24 * i + 12 * j, 0);
    wr16(r + 18692, 0);
    if (rds16(r + 150) == 2) wr32(a->cam + 400, 30);
    wr16(r + 1838, (u16)CALL2(FREE_RIDER_STATS, a->stats, (u32)(s32)rds16(r + 1836)));
    s32 vol = rds16(r + 3134) * 4 + 48;
    if (vol >= 256) vol = 255;
    if (a->dir <= 0 && a->human != 0) CALL2(CMDQ_ADD, rd32(a->stats + 76), (u32)vol);
}

/* au sol : figures et temps en l'air remis à zéro */
static void ground_reset(Air *a) {
    u32 r = a->r;
    if (rd32(r + 18616) != 0 && rd32(r + 328) == 0) wr16(r + 18624, 0xFFFF);
    a->slot = 0;
    wr32(r + 2064, 0);
    wr16(r + 3134, 0);
    wr16(r + 3152, 0);
    for (u32 i = 0; i < 2; i++) { wr16(r + 3138 + 4 * i, 0); wr16(r + 3140 + 4 * i, 0); wr16(r + 3146 + 2 * i, 0); }
    wr16(r + 3252, rd16(r + 474));
}

/* au sol : saut demandé, rider à rebours (le sens s'inverse), réception d'un saut */
static void air_ground(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rds16(r + 18714) == 0 && pressed(a, KEY_JUMP)) wr16(r + 26, 1);
    if ((u32)(a->dang + 1024) < 2049) wr16(trig + 44, 15);
    else if (rds16(r + 150) == 0) wr16(trig + 44, (u16)(rd16(trig + 44) - 1));
    else if (rd32(trig) != 4) {
        wr16(r + 3156, rds16(r + 3156) == 0 ? 42 : 0);
        a->turn -= 2048;
        wr16(r + 1984, (u16)~rd16(r + 1984));
    }
    if (rds16(trig + 44) <= 0 && rds32(a->stats + 40) / 2 < a->speed && rd32(a->ext + 1256) != 3) {
        wr16(r + 3156, rds16(r + 3156) == 0 ? 42 : 0);
        wr32(a->ext + 1256, 1);
    }
    if (rds16(r + 150) != 0 && rds16(r + 62) == 0) ground_land(a);
    ground_reset(a);
}

/* tours demandés pendant l'élan : au moins 25 (en valeur absolue), et nombre de tours + 1 (-1 : aucun) */
static void spin_count(u32 c, u32 turns) {
    s32 v = rds32(c);
    if (v > 0) { if (v < 25) v = 25; }
    else if (v >= -24) v = -25;
    wr32(c, (u32)v);
    s32 m = iabs32(v);
    wr16(turns, (u16)(m != 0 ? m / 10 + 1 : -1));
}

/* en l'air : décollage (rotations demandées, nouveau saut), temps en l'air */
static void air_airborne(Air *a) {
    u32 r = a->r, trig = a->trig, jump = a->jump;
    if (rds16(r + 150) == 0) {
        wr16(r + 1974, 60); wr16(r + 1976, 1024); wr16(r + 1988, 0);
        wr32(trig + 28, 0); wr32(trig + 24, 0); wr32(trig + 36, 0);
        s16 spun = 0;
        if (rds16(r + 1918) != 0 || rds16(r + 1930) != 0) { spin_count(trig + 20, trig + 42); spun = -1; }
        if (rds16(r + 1942) != 0 || rds16(r + 1954) != 0) { spin_count(trig + 16, trig + 40); spun = -1; }
        wr32(a->ext + 1256, 1);
        if (rds16(r + 18714) == 0) { wr16(r + 26, 3); wr16(r + 28, 0xFFFF); }
        /* nouveau saut */
        wr8(jump + 4, 0); wr8(jump + 5, 0); wr8(jump + 3, 0); wr8(jump + 6, 0);
        wr8(jump + 2, 0); wr8(jump + 7, 0); wr8(jump + 8, 0);
        wr16(jump + 10, 0); wr16(jump + 12, 0); wr16(jump + 14, 0); wr16(jump + 16, 0);
        wr32(jump + 20, 0);
        wr16(jump + 28, 0xFFFF); wr16(jump + 30, 0xFFFF);
        wr16(jump + 32, 0); wr16(jump + 34, 0); wr16(jump + 48, 0);
        wr16(jump + 36, (u16)spun);
        wr16(jump + 38, 0xFFFF);
        wr32(jump + 24, (u32)a->speed);
        wr32(jump + 40, rd32(r + 44));
        wr32(jump + 44, rd32(r + 52));
        wr8(jump + 1, (u32)(s32)rds16(r + 3156) != rd32(r + 3160) ? 0x28 : 0);
    }
    if (a->dir < 0 && rd32(r + 2188) != 0) {
        s16 n = rds16(r + 2186);
        if (n < rds16(r + 2184) && rd32(r + 2128) != 0) {
            wr16(r + 2186, (u16)(n + 1));
            wr32(r + 2008, 0); wr32(r + 2068, 0);
        }
        wr32(r + 2188, 0);
    }
    if (rds16(r + 26) != 3) wr16(r + 26, 0);
    if (a->anim == 6) { wr16(trig + 42, 0xFFFF); wr16(trig + 40, 0xFFFF); }
    wr32(r + 2064, (u32)-1);
    if (rds16(r + 18694) == 0) wr16(r + 3134, (u16)(rd16(r + 3134) + 1));
}

/* animation de rotation selon les rotations demandées (+20 de côté, +16 avant) */
static void spin_anim(Air *a, int keep_blend) {
    u32 trig = a->trig;
    s32 v = rds32(trig + 20);
    if (v != 0 && rds16(trig + 42) >= 0) {
        a->anim_id = v > 0 ? 17 : 16;
        if (!keep_blend) { a->blend = rds32(a->ext + 1256); if (a->blend == 0 || a->blend == 2) a->blend = 1; }
    }
    v = rds32(trig + 16);
    if (v != 0 && rds16(trig + 40) >= 0) {
        a->anim_id = v > 0 ? 18 : 19;
        if (!keep_blend) { a->blend = rds32(a->ext + 1256); if (a->blend == 0 || a->blend == 2) a->blend = 1; }
    }
}

/* chute en cours : animation selon le genre (+1844), voix */
static void anim_crash(Air *a) {
    u32 r = a->r, trig = a->trig;
    int talk = a->dir == 0 && a->human != 0;
    switch (rd32(trig)) {
    case 1:
        a->anim_id = 10;
        if (talk && a->anim == 10 && rd32(a->ext + 1252) == 20) CALL2(FREE_SAY, 34, a->voice);
        break;
    case 2:
        a->anim_id = 11;
        if (talk && a->anim == 11 && rd32(a->ext + 1252) == 20) CALL2(FREE_SAY, 34, a->voice);
        break;
    case 3: case 4:
        if (rds16(r + 62) == 0 && rd32(trig + 4) == 1) {
            a->anim_id = 15;
            if (talk && rd32(a->ext + 1252) == 1) CALL2(FREE_SAY, 37, a->voice);
        } else a->anim_id = rd32(trig) == 3 ? 9 : 14;
        break;
    default:
        if (rds16(r + 62) == 0 && rd32(trig + 4) == 1) a->anim_id = 8;
        else { a->anim_id = 7; a->blend = 2; }
        break;
    }
    wr32(trig + 32, 0); wr32(trig + 20, 0); wr32(trig + 16, 0);
    wr16(trig + 12, 0); wr16(trig + 14, 0);
}

/* bascule (+12) : se rattraper par la croix, sinon chute à la fin du délai */
static void anim_tip(Air *a, s16 tip) {
    u32 r = a->r, trig = a->trig;
    if (pressed(a, tip > 0 ? KEY_LEFT : KEY_RIGHT)) {           /* rattrapé */
        wr16(trig + 12, 0); wr16(trig + 14, 0);
        if (rds16(r + 62) == 0) return;
        if (rds16(r + 4 * (u32)a->slot + 3138) != 0) { a->anim_id = 6; wr16(r + 3154, 0); wr16(r + 3152, 1); }
        return;
    }
    s16 t = (s16)(tip > 0 ? tip - 1 : tip + 1);
    wr16(trig + 12, (u16)t);
    if (t != 0) { a->anim_id = tip > 0 ? 13 : 12; return; }
    wr32(r + 2076, 60);
    a->anim_id = tip > 0 ? 11 : 10;
    if (a->crashed != 0) return;
    crash_start(r, 1, tip > 0 ? 2 : 1);
}

/* cherche dans TRICK_LINKS l'enchaînement de prev vers trick (la recherche s'arrête à la première entrée dont la
 * seconde figure est trick) */
static int trick_link(s32 prev, s32 trick) {
    for (u32 i = 0; ; i += 4) {
        if (rds16(TRICK_LINKS + i + 2) == trick) return rds16(TRICK_LINKS + i) == prev;
        if (rds16(TRICK_LINKS + i + 4) == 0) return 0;
    }
}

/* figure lue aux boutons pendant le saut : enchaînement de la première, seconde figure (et son enchaînement) */
static void anim_trick_input(Air *a, s16 cur) {
    u32 r = a->r, e = r + 4 * (u32)a->slot;
    int talk = a->dir == 0 && a->human != 0;
    if (a->trick == 0 || rds16(r + 3152) != 0) return;
    if (rds16(e + 3140) == 0 && rds16(TRICK_LINKS) != 0 && trick_link(cur, a->trick)) {
        wr16(e + 3140, (u16)a->trick);
        if (talk) CALL2(FREE_SAY, (u32)((s32)CALL0(RAND) % 2 + 32), a->voice);
        return;
    }
    if (a->slot != 0) return;
    if (a->trick == rds16(r + 3138) || a->trick == rds16(r + 3140)) return;
    s16 b = rds16(r + 3142);
    if (b == 0) {
        wr16(r + 3142, (u16)a->trick);
        if (talk) CALL2(FREE_SAY, (u32)((s32)CALL0(RAND) % 3 + 29), a->voice);
    } else if (rds16(r + 3144) == 0 && rds16(TRICK_LINKS) != 0 && trick_link(b, a->trick)) {
        wr16(r + 3144, (u16)a->trick);
        if (talk) CALL2(FREE_SAY, (u32)((s32)CALL0(RAND) % 2 + 32), a->voice);
    }
}

/* figures du saut : animation de la figure en cours, passage à la suivante quand elle est finie */
static void anim_tricks(Air *a) {
    u32 r = a->r, trig = a->trig;
    u32 e = r + 4 * (u32)a->slot;
    s16 cur = rds16(e + 3138);
    if (cur == 0) {
        if (a->trick != 0) {                                    /* première figure */
            a->anim_id = a->trick;
            wr16(e + 3138, (u16)a->trick);
            wr16(r + 3154, 0xFFFF);
            if (a->dir == 0 && a->human != 0)
                CALL2(FREE_SAY, (u32)((s32)CALL0(RAND) % 3 + 29), a->voice);
            return;
        }
        a->anim_id = 6;
        spin_anim(a, 0);
        return;
    }
    if (rds16(r + 3154) != 0) {                                 /* figure tenue */
        if (a->trick != cur) wr16(r + 3154, 0);
        a->anim_id = rds32(a->ext + 1244);
        if (a->anim_id < 0) wr32(trig + 36, rd32(trig + 36) + 1);
        return;
    }
    anim_trick_input(a, cur);
    u32 place = r + 2 * (u32)a->slot + 3146;
    s32 i = rds16(place);
    if (a->anim == rds16(e + 2 * (u32)i + 3138) && rds32(a->ext + 1244) == -1) {   /* figure finie */
        if (rds16(r + 3152) == 0) {
            if (i == 0 && rds16(e + 3140) != 0) { wr16(place, 1); wr32(trig + 36, 0); }
            else if (a->slot == 0 && rds16(r + 3142) != 0) { a->slot = 1; wr16(r + 3146, 0); wr32(trig + 36, 0); }
            else if (a->trick != rds16(e + 2 * (u32)i + 3138)) wr16(r + 3152, 1);
        } else if (i != 0) wr16(place, 0);
        else wr16(r + 3152, (u16)(rd16(r + 3152) + 1));
    }
    if (rds16(r + 3152) == 0 && rds32(a->ext + 1244) < 0) wr32(trig + 36, rd32(trig + 36) + 1);
    if (rd32(a->ext + 1256) == 3 && a->anim == 24 && rd32(a->ext + 1252) == 4) wr16(r + 3152, 2);
    s16 f = rds16(r + 3152);
    if (f == 0 || f == 1) {
        if (f == 1) a->blend = 3;
        u32 e2 = r + 4 * (u32)a->slot;
        a->anim_id = rds16(e2 + 2 * (u32)(s32)rds16(r + 2 * (u32)a->slot + 3146) + 3138);
    } else { a->anim_id = 6; wr16(r + 1986, 0); }
}

/* au sol, sans bascule : glisse, virage, freinage, grab demandé */
static void anim_ground(Air *a) {
    u32 r = a->r;
    if (rds16(r + 150) != 0) { a->anim_id = 2; return; }
    if (a->anim != 2 || rds16(r + 3136) != 0) {
        if (a->spin_x != 0) { a->anim_id = 40 + (a->spin_x >= 0); return; }
        if (a->spin_y != 0) { a->anim_id = 38 + (a->spin_y >= 0); return; }
    }
    if (a->anim == 2) { a->anim_id = 2 + (rds32(a->ext + 1244) == -1); return; }
    if (a->anim == 3 && rds32(a->ext + 1244) != -1) { a->anim_id = 3; return; }
    s32 p = rds32(r + 3164);
    if (p != 0) { a->anim_id = p > 0 ? 42 : 43; a->blend = 1; return; }
    if (a->anim_r >= 0 && a->anim_q >= 0) {                     /* animations 38 et suivantes en cours */
        if (rds32(a->ext + 1244) == -1 && (rd32(a->ext + 1256) == 3 || a->anim == 3)) return;
        a->anim_id = a->anim; a->blend = 3;
        return;
    }
    u32 g = rd16(r + 18694);
    if (g == 1 || g == 2) return;
    switch (rds16(r + 18714)) {                                 /* grab demandé */
    case 0: case 3: case 4:
        if (pressed(a, KEY_GRAB_A) && rds16(r + 18714) != 4) wr16(r + 18714, 1);
        if (pressed(a, KEY_GRAB_B) && rds16(r + 18714) != 3) wr16(r + 18714, 2);
        break;
    case 1:
        if (pressed(a, KEY_GRAB_B)) wr16(r + 18714, 3);
        break;
    default:
        if (pressed(a, KEY_GRAB_A)) wr16(r + 18714, 4);
        break;
    }
}

/* choix de l'animation du rider (a->anim_id, a->blend) */
static void air_anim_select(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rd32(trig + 4) != 0 || rds16(trig + 12) != 0) {
        wr16(r + 26, 0); wr32(trig + 32, 0); wr32(r + 1956, 0); wr32(r + 1960, 0);
    }
    s16 st = rds16(r + 26);
    if (st == 3 && rds16(r + 62) != 0 && a->trick != 0 && rd32(trig + 4) == 0 && rds16(trig + 12) == 0) {
        wr16(r + 26, rds16(r + 62) == 1 ? 4 : 5);
        st = rds16(r + 26);
    }
    switch (st) {
    case 1: a->anim_id = 4; break;
    case 2: a->anim_id = -1; break;
    case 3:
        a->anim_id = 5;
        spin_anim(a, 1);
        a->blend = rds32(a->ext + 1256);
        break;
    case 0: case 4: case 5: {
        if (rd32(trig + 4) != 0) { anim_crash(a); break; }
        s16 tip = rds16(trig + 12);
        if (tip != 0) anim_tip(a, tip);
        else if (rds16(r + 62) != 0) anim_tricks(a);
        else anim_ground(a);
        break;
    }
    default: break;
    }
}

/* chute qui commence : voix selon son genre (genre 5 et plus : jamais posé ; le code d'origine reprendrait alors
 * des registres de travail) */
static void crash_voice(Air *a) {
    u32 trig = a->trig;
    if (rd32(trig + 8) != 0 || rd32(trig + 4) == 0 || a->dir != 0 || a->human == 0) return;
    u32 k = rd32(trig);
    if (k >= 5) return;
    u32 n = k == 0 ? 34 : k <= 2 ? 0 : 36;                      /* cri du rider */
    u32 smp = k == 0 ? 24 : k <= 2 ? 25 : 14;                   /* échantillon de la voix 17 */
    if (n != 0) CALL2(FREE_SAY, n, a->voice);
    CALL1(FREE_PLAY_VOICE, smp);
}

/* grab possible (+18694 = 3) au sol : départ d'un grab par KEY_GRAB_A ou KEY_GRAB_B */
static void grab_start(Air *a) {
    u32 r = a->r, ext = a->ext;
    s32 grab = 0;
    if (pressed(a, KEY_GRAB_A)) {
        wr32(ext + 1248, 1);
        s16 st;
        if (rds16(r + 18702) == 0) {
            grab = 86; a->anim_id = 20; a->anim_speed = 8; a->blend = 1;
            wr16(r + 3156, 0);
            st = 1;
        } else {
            grab = 88; a->anim_id = 22; a->anim_speed = 0;
            wr16(r + 3156, 42);
            a->blend = 3;
            CALL4(FREE_ANIM_SET, ext, 22, 1, rd32(ext + 524));
            wr32(ext + 1248, 22);
            st = 4;
        }
        wr16(r + 18714, (u16)st);
        wr16(r + 18694, 1);
    }
    if (pressed(a, KEY_GRAB_B)) {
        wr32(ext + 1248, 1);
        s16 st;
        if (rds16(r + 18702) == 0) {
            grab = 87; a->anim_id = 63; a->anim_speed = 8; a->blend = 1;
            wr16(r + 3156, 42);
            st = 2;
        } else {
            grab = 89; a->anim_id = 64; a->anim_speed = 0;
            wr16(r + 3156, 0);
            a->blend = 3;
            CALL4(FREE_ANIM_SET, ext, 64, 1, rd32(ext + 692));
            wr32(ext + 1248, 64);
            st = 3;
        }
        wr16(r + 18714, (u16)st);
        wr16(r + 18694, 2);
    }
    if (grab != 0) {
        s32 h = rds16(r + 18698);
        if ((rds16(r + 18702) == 0) == (rds16(r + 3156) == 0)) h += 2048;
        wr16(r + 474, (u16)sign12(h));
    }
}

/* grab en cours : animation */
static void grab_anim(Air *a) {
    u32 r = a->r;
    s16 st = rds16(r + 18714);
    if (st == 0) return;
    if (st == 1) {
        a->anim_id = rds16(r + 18694) != 0 && rds16(r + 3156) != 0 ? 64 : 20;
        a->blend = 1;
    } else if (st == 2) {
        a->anim_id = rds16(r + 18694) != 0 && rds16(r + 3156) == 0 ? 22 : 21;
        a->blend = 1;
    } else {
        a->anim_id = rds32(a->ext + 1248);
        a->blend = 3;
    }
    a->slope_f = 0;
    CALL1(FREE_GRAB_STEP, r);
}

/* animation choisie : réglages, sens, grab tenu au sol */
static void anim_adjust(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (a->anim_id == 6) a->blend = 2;
    else if (a->anim_id == 36) { a->blend = 2; a->anim_id = 36 + (rds32(a->stats + 36) < a->speed); }
    u32 g = rd16(r + 18694);
    if ((u32)(a->anim_id - 38) >= 4 && g != 1 && g != 2) a->anim_speed = 0;
    if ((u32)(a->anim_id - 2) < 42 && (a->blend != 3 || (a->anim_id != 22 && a->anim_id != 64)))
        a->anim_id += rds16(r + 3156);                      /* animations du sens inversé : + 42 */
    if (rds16(r + 26) != 0 || rds16(r + 62) != 0 || rds16(r + 18694) != 3 || rd32(trig + 4) != 0 ||
        rds16(trig + 12) != 0)
        return;
    /* grab possible, au sol : animation tenue selon le côté */
    if (rds16(r + 18702) == 0) {
        if (rds16(r + 18700) >= 0) { wr16(r + 3156, 42); a->anim_id = 86; }
        else { wr16(r + 3156, 0); a->anim_id = 87; }
    } else {
        if (rds16(r + 18700) >= 0) { wr16(r + 3156, 0); a->anim_id = 88; }
        else { wr16(r + 3156, 42); a->anim_id = 89; }
    }
    u32 k = rds16(r + 18700) >= 0 ? key(KEY_LEFT) : key(KEY_RIGHT);
    if ((a->pad & k) || rds16(r + 18704) == 0) {
        u32 mode = rd32(a->ext + 1256);
        s32 left = rds32(a->ext + 1244);
        if ((mode == 3 && left > 0) || (mode == 1 && left < 0)) a->blend = 3;
        else { a->blend = 1; wr16(r + 18704, 0xFFFF); }
        if (a->anim_id != rds32(a->ext + 1248)) { wr32(a->ext + 1244, (u32)-1); a->blend = 1; }
    } else a->blend = 0;
    a->anim_speed = 0;
}

/* fin d'un grab (animation finie) ou grab tenu jusqu'à la bonne image : nouveau cap */
static void grab_end(Air *a) {
    u32 r = a->r;
    s32 g = rds16(r + 18714);
    s32 n = a->anim_id;
    if (g == 0 || !((u32)(n - 20) < 2 || (u32)(n - 62) < 2 || n == 22 || n == 64)) { wr16(r + 18714, 0); return; }
    if (rds32(a->ext + 1244) == -1) {
        if ((u32)(g - 1) < 2 || n == 22 || n == 64) {
            wr16(r + 3156, rds16(r + 3156) == 0 ? 42 : 0);
            if ((u32)(g - 1) < 2) wr16(r + 474, (u16)sign12(rds16(r + 474) + 2048));
            if (rds16(r + 62) != 0) wr16(r + 3252, rd16(r + 474));
        }
        wr16(r + 18714, 0);
        wr16(r + 18694, 0);
        return;
    }
    u32 h = rd16(r + 18694);
    if ((h == 1 || h == 2) && rd32(a->ext + 1256) == 1 && rd32(a->ext + 1252) == 7) {
        s32 d = (n == 20 || n == 63) ? 1024 : (n == 22 || n == 64) ? -1024 : g;
        wr16(r + 18694, 3);
        wr16(r + 18714, 0);
        wr16(r + 18704, 0);
        wr16(r + 474, (u16)sign12(rds16(r + 18698) + d));
    }
}

/* fin : animation posée, matrices, chute qui se termine, état du saut, caméra, traînée, enregistrement des
 * boutons, historique des états */
static void air_finish(Air *a) {
    u32 r = a->r, trig = a->trig;
    CALL4(FREE_ANIM_SET, a->ext, (u32)a->anim_id, (u32)a->blend, (u32)a->anim_speed);
    if (a->anim_id != -1 && a->blend != 0) wr32(a->ext + 1248, (u32)a->anim_id);
    /* angles x et z du rider : au sol, ceux de la pente (x : inclinaison du grab tenu, en degrés ramenés à 4096 par
     * tour), en l'air x gardé et z nul ; les matrices sont faites avec la moitié des angles */
    s16 ax = (s16)a->save_ax, az = 0;
    if (rds16(r + 62) == 0) {
        if (rds16(r + 18694) == 3) {
            s32 d = (s32)((u32)(s32)rds16(r + 18700) << 12) / 360;
            ax = (s16)(rds16(r + 18702) == 0 ? -d : d);
        } else ax = (s16)a->slope_f;
        az = (s16)a->slope_s;
    }
    wr16(r + 472, (u16)(ax / 2)); wr16(r + 476, (u16)(az / 2));
    CALL1(FREE_RIDER_MATRICES, r);
    wr16(r + 472, (u16)ax); wr16(r + 476, (u16)az);
    grab_end(a);
    if (rds16(r + 62) == 0 && rds32(a->ext + 1244) == -1) {         /* chute : délai */
        s32 c = rds32(trig + 4);
        if (c != 0) {
            if (rd32(trig) == 3 && c >= 2) { if (rds32(r + 18680) < 14723) wr32(trig + 4, (u32)(c - 1)); }
            else wr32(trig + 4, rd32(trig + 4) - 1);
        }
    }
    s16 st = rds16(r + 26);
    if (st == 1) {                                                  /* accroupi */
        if (rds32(a->ext + 1244) == -1) { wr16(r + 26, 2); wr32(trig + 32, 1); }
        else if ((a->prev ^ a->pad) & a->prev & key(KEY_JUMP)) wr16(r + 26, 4);
    } else if (st == 3) {                                           /* en l'air */
        if (rds32(a->ext + 1244) == -1 && rds16(r + 18714) == 0) {
            if (rd32(a->ext + 1256) == 1 && a->anim != 5) {
                if (rds16(trig + 42) > 0) wr16(trig + 42, (u16)(rd16(trig + 42) - 1));
                if (rds16(trig + 40) > 0) wr16(trig + 40, (u16)(rd16(trig + 40) - 1));
                if (rds16(trig + 42) <= 0 && rds16(trig + 40) <= 0) wr32(a->ext + 1256, 3);
            } else wr16(r + 26, 5);
        }
    }
    if ((a->pad & key(KEY_DEBUG_A)) && (a->pad & key(KEY_DEBUG_B))) {
        wr32(RACE_FLAGS, 0); wr32(RACE_VAR_3FD0, 0); wr32(RACE_VAR_4030, 0);
    }
    CALL2(FREE_CAMERA_PUSH, rd32(r + 1752), r + 44);
    wr32(r + 32, (u32)a->slope_f);
    wr32(r + 36, (u32)a->slope_s);
    wr16(r + 3150, (u16)a->slot);
    wr32(a->stats + 68, (u32)a->spin_x);
    wr32(a->stats + 72, (u32)a->spin_y);
    if (rds16(trig + 46) != 0) wr16(trig + 46, (u16)(rd16(trig + 46) - 1));
    s16 air = rds16(r + 62);
    wr32(SP + 16, (air == 0 || air < 0 || air >= 3) ? 1 : 0);
    CALL4(FREE_PARTICLES_EMIT, rd32(r + 18708), rd32(r + 44) - rd32(r + 132), rd32(r + 48) - rd32(r + 136),
          rd32(r + 52) - rd32(r + 140));
    wr32(r + 3264, rd32(r + 3264) + 1);
    s32 n = rds32(r + 3260);
    if (n < 7500) { wr32(r + 3260, (u32)(n + 1)); wr16(r + 3616 + 2 * (u32)n, (u16)a->pad); }
    for (u32 k = 0; k < 88; k += 4) wr32(r + 216 + k, rd32(r + 128 + k));   /* états des deux images précédentes */
    for (u32 k = 0; k < 88; k += 4) wr32(r + 128 + k, rd32(r + 40 + k));
}

/* 0x800671A8 : commande du rider par le joueur, à chaque image : saut (élan, départ, réception), virages et
 * rotations, figures et grabs, chutes, choix de l'animation. Même code que sbc1_playerAirControl (sbc1_g2.c), sauf :
 * pas de délai +1906, commentaire de la note à la réception d'un saut noté, cris et échantillons de chute propres
 * à FREE, angles x / z des matrices (moitié de ceux de la pente au sol, inclinaison du grab tenu, z nul en l'air). */
static void free_playerAirControl(u32 r, u32 arg1, u32 arg2) {
    SP -= 352;
    Air a = { 0 };
    a.r = r; a.trig = r + 1844; a.ext = r + 484; a.stats = r + 1756; a.jump = r + 2132;
    a.arg1 = arg1; a.arg2 = arg2;
    air_begin(&a);
    air_pitch_input(&a);
    air_jump_state(&a);
    air_move(&a);
    air_spin_keys(&a);
    u32 trig = a.trig;
    if (rd32(trig + 4) != 0 || (rds16(r + 3136) == 0 && a.anim == 2) || rds16(r + 26) == 2 ||
        rds16(r + 18714) != 0)
        air_no_turn(&a);
    else { air_turn_input(&a); air_turn(&a); }
    air_lean(&a);
    /* cap de la vitesse */
    s32 vx = rds32(r + 18664), vz = rds32(r + 18672);
    if (rds16(r + 3156) != 0) a.turn = (s32)CALL2(RATAN2, (u32)vx, (u32)vz);
    else a.turn = (s32)CALL2(RATAN2, 0u - (u32)vx, 0u - (u32)vz);
    a.dang = sign12(a.turn - rds16(r + 474));
    if (rds16(r + 62) == 0) air_ground(&a);
    else air_airborne(&a);
    air_anim_select(&a);
    crash_voice(&a);
    if ((u32)a.anim_id < 2) a.anim_id = 2;
    u32 slope = CALL1(FREE_SLOPE_AVERAGE, r);
    a.slope_f = (s32)slope >> 16;
    a.slope_s = (s16)slope;
    if (rds16(r + 62) == 0 && rds16(r + 18694) == 3) grab_start(&a);
    grab_anim(&a);
    anim_adjust(&a);
    air_finish(&a);
    SP += 352;
}
static void free_playerAirControl_(void) { free_playerAirControl(A0, A1, A2); }
const GameFn game_free_c[] = {
    { 0x8006AE40, 31, 0xDA71734B, free_say_, "free_say", 0, 62 },
    { 0x8006C364, 40, 0xE22F9B92, free_draw_value_,   "free_draw_value",   0, 36 },
    { 0x8006CBF0, 22, 0x6B2025B1, free_draw_gauge_,   "free_draw_gauge",   0, 147 },
    { 0x80071EA4, 455, 0x00A02737, free_zone_edges_, "free_zone_edges", 0, 226 },
    { 0x800671A8, 3530, 0x7681ECB4, free_playerAirControl_, "free_playerAirControl", 0, 14057 },
    { 0 } };
