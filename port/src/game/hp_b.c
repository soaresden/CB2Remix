/* Overlay du Half Pipe (HP.BIN, chargé à 0x8005AEA8 comme SBC1), 2e moitié : notes des passages, rider (matrices,
 * figures, glisse, déplacement, sol, collisions), tableau de bord, tri des triangles, groupes d'animation.
 *
 * Beaucoup de ces fonctions ont le même code que des fonctions déjà lisibles de SBC1, BP, FREE ou OMT, avec les
 * adresses de HP et un bloc de rider plus grand : +172 octets autour de +2184..+3416 par rapport à SBC1 (+2184 des
 * combinaisons de figures -> +2356, planche +3164 -> +3336, à l'envers +3148 -> +3320, angles de la planche
 * +3240/+3244 -> +3412/+3416), +2408 vers la fin (+18656 vitesse -> +21064, +18680 -> +21088, +18684 -> +21092).
 *
 * Notes du Half Pipe : deux fiches de 16 octets (HP_SCORE_A, HP_SCORE_B) et le numéro du passage (HP_RUN). */
#include "../game.h"

/* --- fonctions de l'exe */
#define HEAP_FREE       0x8001F448u   /* rend un bloc au tas du jeu */
#define LOAD_IMAGE      0x80029B7Cu   /* LoadImage(rect, pixels) */
#define CMDQ_ADD_BANK1  0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */
#define ROT_MATRIX_X    0x80020A0Cu   /* libgte RotMatrixX(angle, m) */
#define ROT_MATRIX_Y    0x80020BACu   /* libgte RotMatrixY(angle, m) */
#define ROT_MATRIX_Z    0x80020D4Cu   /* libgte RotMatrixZ(angle, m) */

/* --- fonctions de l'overlay */
#define HP_SCORE_CLEAR  0x8006A594u   /* hp_score_clear : efface une fiche de notes */
#define HP_BANNER_DRAW  0x8007A814u   /* hp_banner_draw : annonce du départ (hp_de_sbc1_c.c) */
#define HP_DRAW_BANNER  0x8007AF4Cu   /* hp_draw_banner : bannière en deux images */
#define HP_ANIM_COMMAND 0x80090D28u   /* hp_anim_command : une commande d'animation */
#define HP_ANIM_UNDO    0x800917A4u   /* hp_anim_command_undo : défait une commande d'animation */

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets) : matrice unité */

/* --- variables de l'overlay */
#define TRICK_LINKS     0x80093DE4u   /* 5 x (s16 figure, s16 figure qui peut l'enchaîner) */
#define KEYMAP          0x80099830u   /* u16[] : masque de boutons de chaque commande du rider */
#define HP_RUN          0x8009AC48u   /* s16 : numéro du passage en cours */
#define HP_SCORE_A      0x8009AC4Cu   /* 16 octets : fiche de notes (5 x s16, 6 x u8) */
#define HP_SCORE_B      0x8009AC5Cu   /* 16 octets : seconde fiche */
#define BUF_360         0x8009AE50u   /* u32 : tampon de 360 octets */
#define BUF_216         0x8009AE54u   /* u32 : tampon de 216 octets */
#define DOME_PTS        0x8009AE98u   /* u32 : points du ciel (hp_dome_init) */
#define CLUT_SAVE       0x8009B1D0u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */
#define RPOINTS         0x8009BE48u   /* u32 : tampon des points (hp_rpoints_init) */
#define HP_SCORE_FLAG   0x8009BFECu   /* s16 : drapeau du passage, remis à zéro à chaque passage */

/* ================================================================== petites fonctions */

/* 0x8006A594 : efface une fiche de notes (5 x s16 puis 6 x u8) */
static void hp_score_clear(u32 s) {
    for (int k = 0; k < 10; k += 2) wr16(s + k, 0);
    for (int k = 10; k < 16; k++) wr8(s + k, 0);
}
static void hp_score_clear_(void) { hp_score_clear(A0); }

/* 0x80065070 : début d'un passage ; sans keep, remet aussi le numéro de passage et les deux fiches à zéro */
static void hp_run_reset(u32 keep) {
    SP -= 24;
    wr16(HP_SCORE_FLAG, 0);
    if (keep == 0) {
        wr16(HP_RUN, 0);
        CALL1(HP_SCORE_CLEAR, HP_SCORE_A);
        CALL1(HP_SCORE_CLEAR, HP_SCORE_B);
    }
    SP += 24;
}
static void hp_run_reset_(void) { hp_run_reset(A0); }

/* 0x80075DA4 : rend au tas les deux tampons d'images de hp_alloc_bufs_a */
static void hp_free_bufs_a(void) {
    SP -= 24;
    CALL1(HEAP_FREE, rd32(BUF_360));
    CALL1(HEAP_FREE, rd32(BUF_216));
    SP += 24;
}
/* 0x80079734 : rend au tas les points du ciel ; 0x80079C80 : le tampon des points ; 0x8007A7F4 : le bloc p (particules) */
static void hp_dome_free(void)        { SP -= 24; CALL1(HEAP_FREE, rd32(DOME_PTS)); SP += 24; }
static void hp_rpoints_free(void)     { SP -= 24; CALL1(HEAP_FREE, rd32(RPOINTS)); SP += 24; }
static void hp_particles_free_(void)  { SP -= 24; CALL1(HEAP_FREE, A0); SP += 24; }

/* 0x800697C8 : somme de contrôle d'une fiche d'enregistrement (8 octets et 4 demi-mots) */
static u32 hp_checksum(u32 r) {
    u32 s = 0;
    for (int k = 0; k < 8; k++) s += rd8(r + k);
    s += (u32)(s32)rds16(r + 10) + (u32)(s32)rds16(r + 12) + (u32)(s32)rds16(r + 14) + rd16(r + 16);
    return s;
}
static void hp_checksum_(void) { V0 = hp_checksum(A0); }

/* 0x800692A4 : joue le son n sur la voix 16 (rien si n < 0) ; pour les sortes 5 et 6, le son est 47 pour n de 49 à
 * 53, et 48 sinon */
static void hp_say(s32 n, s32 kind) {
    if (n < 0) return;
    SP -= 24;
    if (kind == 5 || kind == 6) n = (n >= 49 && n < 54) ? 47 : 48;
    CALL2(CMDQ_ADD_BANK1, 0x10000u, (u32)n);
    SP += 24;
}
static void hp_say_(void) { hp_say((s32)A0, (s32)A1); }

/* 0x8006BD28 : annonce du départ ; 0x8006BE48 : bannière en deux images (draw(ot de l'écran + 12, paquet, a, b)) */
static void sort_banner(u32 draw, u32 screen, u32 a, u32 b) {
    SP -= 24;
    wr32(GS_PACKET_P, CALL4(draw, rd32(screen + 4) + 12, rd32(GS_PACKET_P), a, b));
    SP += 24;
}
static void hp_sort_start_banner_(void) { sort_banner(HP_BANNER_DRAW, A0, A1, A2); }
static void hp_sort_banner_(void)       { sort_banner(HP_DRAW_BANNER, A0, A1, A2); }

/* 0x800804DC : recharge les deux palettes gardées en (768,455) et (784,455) : mode 1 met la seconde dans la
 * première place, mode 2 la seconde dans la seconde place ; 0x80080598 : la même chose, palettes échangées */
static u32 clut_restore(s16 mode, u32 def, u32 alt) {
    SP -= 32;
    u32 r = SP + 16;
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    u32 a = def, b = def;
    if (mode == 1) a = alt;
    else if (mode == 2) b = alt;
    CALL2(LOAD_IMAGE, r, a);
    wr16(r, 784);
    u32 v = CALL2(LOAD_IMAGE, r, b);
    SP += 32;
    return v;
}
static void hp_clut_restore_(void)  { V0 = clut_restore((s16)A0, CLUT_SAVE, CLUT_SAVE + 64); }
static void hp_clut_restore2_(void) { V0 = clut_restore((s16)A0, CLUT_SAVE + 64, CLUT_SAVE); }

/* 0x80090C84 / 0x80091700 : exécute le groupe de commandes d'animation keys (+2 : nombre, +4 : instant de départ) par
 * la fonction cmd si l'instant time est atteint ; renvoie la suite */
static u32 anim_group(u32 cmd, u32 time, u32 keys, u32 tbl, u32 list, u32 arg4, u32 arg5) {
    u16 n = rd16(keys + 2);
    if (time < rd32(keys + 4)) return keys;
    keys += 8;
    SP -= 64;
    for (u32 i = 0; i < n; i++) {
        wr32(SP + 16, arg5);
        keys = CALL4(cmd, keys, tbl, list, arg4);
    }
    SP += 64;
    return keys;
}
static void hp_anim_group_(void)      { V0 = anim_group(HP_ANIM_COMMAND, A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void hp_anim_group_undo_(void) { V0 = anim_group(HP_ANIM_UNDO, A0, A1, A2, A3, game_arg(4), game_arg(5)); }

/* ================================================================== rider */

/* 0x80068E54 : calcule les matrices du corps (+396) et de la planche (+3336) à partir des angles du rider */
static void hp_riderMatrices(u32 r) {
    int simple = rds16(r + 62) == 0;
    u32 keep = rd32(r + 3360);                      /* translation y de la planche, gardée */
    u32 body = r + 396, board = r + 3336;
    for (int k = 0; k < 32; k += 4) wr32(board + k, rd32(GS_IDMATRIX + k));
    for (int k = 0; k < 32; k += 4) wr32(body + k, rd32(GS_IDMATRIX + k));
    if (simple) {
        CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 472), body);
        CALL2(ROT_MATRIX_Z, (u32)(s32)rds16(r + 476), body);
        CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), body);
    } else {
        CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), body);
        if (rds16(r + 21092) == 0) {
            s32 ax = rds16(r + 472);
            if (rds16(r + 3320)) ax = -ax;
            CALL2(ROT_MATRIX_X, (u32)ax, body);
        }
        s32 az = rds16(r + 476);
        if (rds16(r + 3320)) az = -az;
        CALL2(ROT_MATRIX_Z, (u32)az, body);
    }
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 474) - rds16(r + 3416)), board);
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3412), board);
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 3416) - rds16(r + 474)), board);
    wr32(board + 24, keep);
    wr32(r + 3332, 0);
    wr32(r + 392, 0);
}
static void hp_riderMatrices_(void) { SP -= 40; hp_riderMatrices(A0); SP += 40; }

/* 0x8006982C : suit les 13 combinaisons de boutons des figures (en +2356, 72 octets chacune : +0 u8 attente, +1 u8
 * attente maximale, +2 u8 étape, +3 u8 nombre d'étapes, +4 s16 état (-1 : faite), +6 s16 figure, +8 u32 boutons de
 * chaque étape) ; renvoie la figure faite (ou tenue), 0 sinon. Une figure faite efface les combinaisons en cours,
 * sauf celles qui peuvent l'enchaîner (TRICK_LINKS). */
static u32 hp_readTrickCombos(u32 r) {
    u32 held = rd32(r + 40), prev = rd32(r + 128);
    SP -= 16;
    u32 keep = SP;                                  /* 4 figures gardées, sur la pile du jeu comme l'origine */
    for (int k = 3; k >= 0; k--) wr32(keep + 4 * k, (u32)-1);
    u32 found = 0;
    int purge = rds16(r + 62) == 0;
    if (!purge) {
        u32 pressed = (held ^ prev) & held;
        for (int c = 0; c < 13; c++) {
            u32 e = r + 2356 + 72 * c;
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
            u32 e = r + 2356 + 72 * c;
            s32 id = rds16(e + 6);
            int k = 0;
            while (k < 4 && id != rds32(keep + 4 * k)) k++;
            if (k >= 4) { wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0); }
        }
    }
    SP += 16;
    return found;
}
static void hp_readTrickCombos_(void) { V0 = hp_readTrickCombos(A0); }


/* ================================================================== sol, collisions, glisse sur les rails */
#define RSIN               0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS               0x8001F778u   /* rcos(a) */
#define RATAN2             0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define HP_RAIL_FIND       0x8006D078u   /* cherche un point du rail près du rider (rider, rail, pos, numéro, segment) */
#define HP_RIDER_MOVE      0x8006D188u   /* déplacement ordinaire du rider (rider, ralentissement +3328) */
#define HP_GROUND_HEIGHT   0x8006DEACu   /* hp_groundHeight(pos, seg, sonde, sub) */
#define LAND_ON_TRACK      0x8006EDB8u   /* atterrissage sur la piste */
#define HP_GROUND_PROBE    0x8006F814u   /* hp_groundProbe : hauteur du sol sous pos dans le segment seg ou ses voisins */
#define HP_RAIL_CATCH      0x800703DCu   /* le rider attrape-t-il le segment de rail a..b ? (a, b, pos, pos) : état */
#define HP_RAIL_SLIDE      0x80070638u   /* avance sur le rail a..b (a, b, ancienne pos, pos, vitesse) : cap */
#define HP_COLLIDE         0x80070A88u   /* hp_collide (ci-dessous) */
#define HP_COLLIDE_SPECIAL 0x80070FC8u   /* bords spéciaux franchis par le déplacement (rider, ancienne pos, pos) */
#define HP_COL_TRIGGER     0x800716B8u   /* passage sur une face « point » (rider, pos, ancienne pos, point) */
#define HP_COL_SEEN_CLEAR  0x80071DE4u   /* hp_col_seen_clear : vide la liste des faces déjà touchées */
#define HP_SEGMENT_CROSS   0x80071F78u   /* hp_segment_cross : le déplacement croise-t-il le bord a..b ? */
#define HP_COL_WALL        0x8007256Cu   /* choc contre un bord (rider, déplacement, bord, type) */
#define HP_COL_WALL2       0x80072EE0u   /* choc contre un bord des types 6 et 76 */
#define HP_DIST2D          0x8008F0F0u   /* hp_dist2d(dx, dz) : longueur arrondie du vecteur */
#define MIRROR             0x80093D78u   /* s32 : -1 si la piste est en miroir */
#define GROUND_MARGIN      0x8009ACB0u   /* s32 : marge de hauteur sous le sol */
#define SPECIAL_NLISTS     0x8009ACB4u   /* s32 : nombre de rails de la piste (0..2) */
#define SPECIAL_LISTS      0x8009ACB8u   /* 2 pointeurs : points des rails (20 octets) */
#define SPECIAL_COUNTS     0x8009ACC0u   /* 2 x s32 : nombre de points de chaque rail */
#define COL_VERTS          0x8009ACC8u   /* u32 : sommets (8 octets chacun) */
#define COL_FACES          0x8009ACCCu   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_TIMER          0x8009ACD8u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST           0x8009ACDCu   /* s32 : plus grande distance trouvée */
#define COL_SEEN_N         0x8009ACECu   /* s32 : nombre de faces déjà traitées cette image */
#define COL_SEEN           0x8009ACF0u   /* s32[64] : faces déjà traitées (-1 : libre) */
#define TRACK_SEGS         0x8009BC38u   /* pointeur : segments de la piste (56 octets) */


/* 0x8006F074 : contact du rider r avec le sol (sonde du rider en +304, à la position de la sonde ext) ; renvoie -1
 * si le rider touche le sol (vitesse +21064..+21072 annulée) ou le résultat de LAND_ON_TRACK */
static u32 hp_groundContact(u32 r, u32 cur, u32 ext) {
    u32 pos = ext + 4, p = r + 304;
    s32 seg = rds16(cur + 20);
    s32 state = rds32(cur + 80);
    s32 lift = rds32(r + 21088);
    u32 result = 0;
    wr32(ext + 80, 0);
    wr32(r + 312, 2048);
    wr16(r + 324, 0xFFFF);
    wr16(r + 326, 2);
    s32 margin = rds32(GROUND_MARGIN);
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    wr32(r + 304, 0); wr32(r + 308, 0); wr32(r + 316, 0); wr32(r + 380, 0);
    wr32(r + 328, 0); wr32(r + 388, 0); wr32(r + 384, 0);
    s32 h = (s32)CALL4(HP_GROUND_HEIGHT, pos, (u32)seg, p, 1);
    if (rds16(r + 324) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * k);
            if (nb < 0) continue;
            h = (s32)CALL4(HP_GROUND_HEIGHT, pos, (u32)nb, p, 1);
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
                wr32(r + 21064, 0); wr32(r + 21068, 0); wr32(r + 21072, 0);
            }
        }
    } else flag = -2;
    wr32(ext + 80, (u32)flag);
    return result;
}


/* 0x80071964 : collisions du déplacement du rider r de old à pos (vecteurs s32 x, y, z) avec les faces de son
 * segment de piste (liste de numéros de faces en +24 de la description du segment, nombre en +20) : faces
 * « point » (deux sommets égaux) : déclencheurs, une seule fois par image ; bords (types 1 à 19, 76) : choc,
 * passages (18 : entrée, 19 : sortie). Renvoie le type du bord heurté (0 : aucun). */
static u32 hp_collide(u32 r, u32 pos, u32 old, u32 arg) {
    SP -= 176;
    u32 f = SP, ptA = f + 24, ptB = f + 40, hit = f + 56, mv = f + 72, edge = f + 80;
    u16 hit_flag = 0;                                   /* bord de type 17 traversé dans le mauvais sens */
    u32 inside = rd32(r + 21016);
    u32 seg = rd32(r);
    u32 list = rd32(seg + 24);
    u16 cnt = rd16(seg + 20);
    s32 dx = (s32)(rd32(old) - rd32(pos)), dz = (s32)(rd32(old + 8) - rd32(pos + 8));
    wr16(mv, (u16)dx); wr16(mv + 2, 0);
    s16 dir = rds8(r + 21118);
    wr16(mv + 4, (u16)dz);
    u32 trig = r + 1844;                                /* dernier déclencheur : +46 délai, +48 face */
    if (rds16(r + 3320) == 0) CALL2(RATAN2, (u32)-(s32)(s16)dx, (u32)-(s32)(s16)dz);
    else CALL2(RATAN2, (u32)(s32)(s16)dx, (u32)(s32)(s16)dz);
    u32 len = CALL2(HP_DIST2D, (u32)(s32)rds16(mv), (u32)(s32)rds16(mv + 4));
    u32 x = len * 90000u;                               /* distance x 90000 / 170500 (division du compilateur) */
    s32 d = (s32)(((s64)(s32)x * 0x62666C8D) >> 48) - ((s32)x >> 31);
    if (d < rds32(COL_BEST) && dir <= 0) wr32(COL_BEST, (u32)d);
    u32 type_hit = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 va, vb;                                     /* sommets du bord, dans le sens de la course */
        if (rd32(MIRROR) == (u32)-1) { va = rd16(face + 2); vb = rd16(face); }
        else { va = rd16(face); vb = rd16(face + 2); }
        u32 pa = rd32(COL_VERTS) + va * 8, pb = rd32(COL_VERTS) + vb * 8;
        u32 type = rd16(face + 4);
        if (type_hit == 0 && rd16(face) == rd16(face + 2)) {
            /* face « point » : déclencheur */
            u32 v = rd16(face);
            if (rds16(trig + 46) != 0 && rd32(trig + 48) == rd16(fi)) continue;   /* même déclencheur, encore actif */
            s32 k = 0;
            while (k < rds32(COL_SEEN_N) && v != rd32(COL_SEEN + 4 * k)) k++;
            if (k < rds32(COL_SEEN_N)) continue;        /* déjà traité cette image */
            wr32(ptA + 4, arg);
            wr32(ptA, rd32(pa));
            wr32(ptA + 8, rd32(pa + 4));
            wr32(f + 16, type);
            u32 res = CALL4(HP_COL_TRIGGER, r, pos, old, ptA);
            s32 n = rds32(COL_SEEN_N);
            wr32(COL_SEEN_N, (u32)(n + 1));
            wr32(COL_SEEN + 4 * (u32)n, rd16(face));
            if (res) {
                wr16(trig + 46, 250);
                wr32(trig + 48, rd16(fi));
                type_hit = type;
            }
            continue;
        }
        /* bord : croise-t-il le déplacement ? (table de sauts sur type - 1) */
        if (type - 1 >= 76) continue;
        if (type == 18 || type == 19) { }
        else if ((type >= 1 && type <= 7) || (type >= 9 && type <= 12) || type == 17 || type == 76) {
            if (type_hit != 0) continue;
        } else continue;
        wr32(ptA, rd32(pa)); wr32(ptA + 4, 0); wr32(ptA + 8, rd32(pa + 4));
        wr32(ptB, rd32(pb)); wr32(ptB + 4, 0); wr32(ptB + 8, rd32(pb + 4));
        wr32(f + 16, hit);
        s32 side = (s32)CALL4(HP_SEGMENT_CROSS, ptA, ptB, pos, old);
        if (!(side == -1 || (side == -2 && type == 17))) continue;
        s32 limit = 0;
        switch (type) {
        case 18: inside = (u32)-1; continue;            /* entrée */
        case 19: inside = 0; continue;                  /* sortie */
        case 9:  limit = 256;  break;                   /* bords franchissables par le haut */
        case 10: case 11: limit = 512; break;
        case 12: limit = 1024; break;
        case 17: if (side == -1) { hit_flag = 0xFFFF; continue; } break;
        default: break;
        }
        if (type >= 9 && type <= 12) {
            if ((s32)(rd32(r + 204) - rd32(pos + 4)) > limit) continue;   /* passe au-dessus */
        }
        type_hit = type;
        s32 ex = (s32)(rd32(ptB) - rd32(ptA)), ez = (s32)(rd32(ptB + 8) - rd32(ptA + 8));
        wr32(ptA + 4, 0);
        wr16(edge + 2, 0);
        wr32(ptA, (u32)ex); wr32(ptA + 8, (u32)ez);
        wr16(edge, (u16)ex); wr16(edge + 4, (u16)ez);
        CALL4((type == 6 || type == 76) ? HP_COL_WALL2 : HP_COL_WALL, r, mv, edge, type);
    }
    if (type_hit == 0) {
        wr16(r + 21024, hit_flag);
        wr32(r + 21016, inside);
        u32 t = rd32(COL_TIMER);
        if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    }
    SP += 176;
    return type_hit;
}

static s32 angle12(u32 a) { return (s32)(a << 20) >> 20; }        /* angle ramené à 12 bits signés */
static s32 iabs(s32 v) { return v < 0 ? -v : v; }
/* écart d'angle replié sur un demi-tour (0..1024 et symétrique) */
static s32 fold_half(s32 d) { return d < 1025 ? d : 2048 - d; }

/* point courant du rail du rider : a = ce point, b = le suivant (vecteurs x, y, z) ; renvoie le cap a -> b */
static u32 rail_points(u32 r, u32 *a, u32 *b) {
    s32 l = rds8(r + 21106), i = rds8(r + 21107);
    u32 list = rd32(SPECIAL_LISTS + 4 * l);
    u32 pa = list + 20 * i, pb = list + 20 * i + 20;
    *a = pa + 4; *b = pb + 4;
    return CALL2(RATAN2, rd32(pb + 4) - rd32(pa + 4), rd32(pb + 12) - rd32(pa + 12));
}

/* 0x8006C78C : pas du rider : glisse sur un rail (accrochage, équilibre, avance, sortie) ou déplacement ordinaire,
 * puis mise à jour de son segment de piste (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) */
static void hp_rider_step_rail(u32 r) {
    SP -= 120;
    u32 spd = rd32(r + 21080);
    s32 state = rds16(r + 21094);
    s32 braking = rds32(r + 1848);
    s32 lean = rds16(r + 1856);
    s32 heading = (s32)CALL2(RATAN2, rd32(r + 21064), rd32(r + 21072));
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 held = rd32(probe), held_prev = rd32(prev);
    u32 pa = 0, pb = 0;
    s32 rail_ang = 0, side = 0;
    CALL0(HP_COL_SEEN_CLEAR);
    wr16(r + 1904, 0);

    if (state != 0) {
        rail_ang = (s32)rail_points(r, &pa, &pb);
    } else if (rds32(r + 208) == -2 && rds16(r + 150) == 0 && braking == 0 && lean == 0 && 0 < rds32(SPECIAL_NLISTS)) {
        /* accrochage : un rail qui couvre le segment du rider et dont un point est proche */
        s32 seg = rds16(r + 148), l;
        for (l = 0; l < rds32(SPECIAL_NLISTS); l++) {
            u32 list = rd32(SPECIAL_LISTS + 4 * l);
            if (seg < rds32(list)) continue;
            if (rds32(list + 20 * rd32(SPECIAL_COUNTS + 4 * l) - 20) < seg) continue;
            wr32(SP + 16, (u32)seg);
            s32 v = (s32)CALL4(HP_RAIL_FIND, r, list, prev + 4, (u32)l);
            if (v >= 0) { wr8(r + 21106, (u8)l); wr8(r + 21107, (u8)v); break; }
        }
        if (l < rds32(SPECIAL_NLISTS)) {
            rail_ang = (s32)rail_points(r, &pa, &pb);
            s32 d = angle12((u32)rail_ang - (u32)heading);
            side = d > 0 ? -1 : 1;
            if (iabs(d) < 342) {
                s32 dr = iabs(angle12((u32)rail_ang - (u32)(s32)rds16(r + 474)));
                if (!(fold_half(dr) < 341)) {
                    state = (s32)CALL4(HP_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                } else if (rds16(r + 21114) == 0) {
                    /* planche dans l'axe du rail : il faut appuyer sur un des deux boutons de glisse */
                    u32 pressed = (held ^ held_prev) & held;
                    if ((pressed & rd16(KEYMAP + 26)) || (pressed & rd16(KEYMAP + 22))) {
                        state = (s32)CALL4(HP_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                        if (state == 3) {
                            state = (pressed & rd16(KEYMAP + 26)) ? 1 : 2;
                            wr16(r + 21114, (u16)state);
                        }
                    }
                }
                if (state != 0) { wr16(r + 21104, 0); wr16(r + 21100, (u16)side); }
            }
        }
    }

    if (state == 0) {
        CALL2(HP_RIDER_MOVE, r, rd32(r + 3328));
    } else {
        /* seconde sonde remise à zéro */
        wr32(probe + 80, 0);
        wr32(probe2 + 8, 2048); wr16(probe2 + 20, 0xFFFF); wr16(probe2 + 22, 2);
        wr32(probe2 + 0, 0); wr32(probe2 + 4, 0); wr32(probe2 + 12, 0); wr32(probe2 + 76, 0);
        wr32(probe2 + 24, 0); wr32(probe2 + 84, 0); wr32(probe2 + 80, 0);
        if (state == 3) {
            /* équilibre : il dérive de lui-même, les commandes gauche / droite le corrigent */
            s32 bal = rds16(r + 21100), d = bal / 32;
            if (bal != 0) d += bal < 0 ? -2 : 2;
            u32 kl = rd16(KEYMAP + 4), kr = rd16(KEYMAP + 6);
            if (held & kl) d = bal >= 0 ? -1 : d - 1;
            else if (held & kr) d = bal <= 0 ? 1 : d + 1;
            else if (d == 0) d = (held_prev & kl) ? -1 : (held_prev & kr) ? 1 : 0;
            wr16(r + 21100, (u16)(bal + d));
        }
        wr16(r + 21098, (u16)rail_ang);
        wr32(SP + 16, spd);
        u32 ang = CALL4(HP_RAIL_SLIDE, pa, pb, probe + 4, probe + 4);
        wr32(r + 21080, spd);
        s32 s6 = (s32)spd >> 6;
        wr32(r + 21064, (u32)s6 * (u32)((s32)CALL1(RSIN, ang) >> 6));
        wr32(r + 21072, (u32)s6 * (u32)((s32)CALL1(RCOS, ang) >> 6));
        CALL4(HP_GROUND_PROBE, probe + 4, (u32)(s32)rds16(probe + 20), probe, 0);
        s32 seg = rds16(probe + 20);
        if (seg >= 0) {
            u32 h = CALL4(HP_GROUND_PROBE, probe + 4, (u32)seg, probe2, 1);
            if (rds16(probe2 + 20) >= 0) {
                /* sol trouvé sous le rail : le rider retombe vers lui s'il était en l'air */
                if (rds16(probe + 22) != 0) {
                    s32 fall = (s32)(rd32(r + 21068) + (u32)(rds32(r + 21052) / 25));
                    wr32(r + 21068, (u32)fall);
                    s32 y = (s32)(rd32(probe + 8) + (u32)((fall >> 4) / 25));
                    wr32(probe + 8, (u32)y);
                    if (!(y < (s32)h)) wr16(probe + 22, 0);
                }
                if (rds16(probe + 22) == 0) { wr32(probe + 8, h); wr32(r + 21068, 0); }
                wr32(probe + 80, (u32)-2);
                wr32(probe2 + 24, (u32)-1);
            } else {
                s32 gap = rds32(probe + 76) - rds32(probe + 8);
                if ((u32)(rds16(probe + 22) - 1) < 2) {
                    if (gap <= 0) wr16(probe + 22, 0);
                } else if (100 < gap) {
                    wr16(probe + 22, 2);
                } else {
                    wr16(probe + 22, 0);
                    if (gap > 0) wr32(probe + 8, rd32(probe + 76) - (u32)(gap >> 1));
                }
                wr32(probe + 80, 0);
                wr32(r + 21068, 0);
            }
            wr32(probe2 + 8, rd32(probe + 8));
            wr16(probe2 + 22, rd16(probe + 22));
            CALL4(HP_COLLIDE, r, prev + 4, probe + 4, rd32(probe + 76));
            CALL3(HP_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
        } else {
            /* hors de la piste : on reprend la sonde de l'image précédente */
            wr32(probe2 + 24, 0);
            for (int k = 0; k < 88; k += 4) wr32(probe + k, rd32(prev + k));
        }
        if (rd32(probe + 4) == rd32(pb) && rd32(probe + 12) == rd32(pb + 8)) {
            /* point suivant atteint : segment de rail suivant, ou fin de la glisse au bout */
            s32 i = rds8(r + 21107);
            if (rds16(probe + 22) == 0 && i < rds32(SPECIAL_COUNTS + 4 * rds8(r + 21106)) - 2)
                wr8(r + 21107, (u8)(i + 1));
            else
                state = 0;
        } else if (rds16(probe + 22) == 0) {
            if (state == 3) state = 0;
            s32 d = angle12((u32)rail_ang - (u32)(s32)rds16(r + 474));
            if (d < 0) { d = -d; wr16(r + 21102, 0); }
            else wr16(r + 21102, 0xFFFF);
            if (!(fold_half(d) < 341)) {
                /* planche trop en travers du rail : quart de tour et sortie */
                state = 3;
                wr16(r + 474, (u16)angle12((u32)rail_ang + (rds16(r + 21102) != 0 ? (u32)-1024 : 1024u)));
            }
        }
        wr32(r + 21048, 0); wr32(r + 21052, 0); wr32(r + 21056, 0);
    }

    /* segment de piste du rider */
    wr16(r + 1902, rd16(r + 1904));
    u32 e = rd32(TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
    wr32(r, e);
    wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
    wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
    if (rd32(probe + 80) == 0) { state = 0; wr16(r + 21098, 0); wr16(r + 21100, 0); }
    wr16(r + 21094, (u16)state);
    wr32(probe, held);
    SP += 120;
}
static void hp_rider_step_rail_(void) { hp_rider_step_rail(A0); }
static void hp_groundContact_(void) { SP -= 96; V0 = hp_groundContact(A0, A1, A2); SP += 96; }
static void hp_collide_(void)       { V0 = hp_collide(A0, A1, A2, A3); }

/* ================================================================== tableau de bord */
#define HP_SCREEN_SPRITE2_SET 0x80075C28u   /* hp_screen_sprite2_set (n, u, v, cx ; cy, w, h, x, y, 0) */

static void stack_args(u32 frame, int n, const u32 *v) { for (int i = 0; i < n; i++) wr32(frame + 16 + 4 * i, v[i]); }

/* 0x800757F4 : prépare les 18 sprites de l'écran de course (tampons BUF_360 / BUF_216) : image (u, v), palette
 * (cx, cy), taille, position à l'écran (par rapport au centre) ; le sprite 0 est teinté */
static void hp_hud2_init(void) {
    static const s16 s[18][9] = {
        /* u,   v,   cx,  cy,  w,   h,   x,    y */
        { 362, 400, 784, 460,  24, 16,  112,   96 }, { 372, 400, 880, 460,  16, 16, -112,   80 },
        { 428, 400, 976, 460,  16, 16, -132,  104 }, { 420, 256, 944, 460,  48, 12,   84, -112 },
        { 426, 292, 960, 460,  24,  8,   60,  -99 }, { 426, 300, 960, 460,  24,  8, -152,  -87 },
        { 426, 308, 960, 460,  24,  8, -152,  -78 }, { 412, 308, 960, 460,  24,  8, -152,  -69 },
        { 420, 292, 960, 460,  24,  8,   60,  -81 }, { 404, 304, 848, 460,  32, 12, -152, -100 },
        { 400, 388, 912, 460,  64, 12, -144,  -60 }, { 320, 176, 848, 467,  64, 12, -144, -100 },
        { 320, 228, 912, 467,  64, 12, -144, -100 }, { 352, 400, 832, 464,  40, 12,    0,    0 },
        { 320,   0, 768, 466,  40, 12, -152,  -87 }, { 330,   0, 784, 466,  64, 12, -152,  -74 },
        { 320,  48, 784, 466,  88, 24,   64, -120 }, { 336, 228, 928, 467, 108, 20,  -54,   24 } };
    SP -= 80;
    for (u32 n = 0; n < 18; n++) {
        const s16 *a = s[n];
        stack_args(SP, 6, (const u32[]){ (u32)a[3], (u32)a[4], (u32)a[5], (u32)(s32)a[6], (u32)(s32)a[7], 0 });
        CALL4(HP_SCREEN_SPRITE2_SET, n, (u32)a[0], (u32)a[1], (u32)a[2]);
        if (n == 0) {
            wr8(rd32(BUF_360) + 4, 44); wr8(rd32(BUF_360) + 5, 100); wr8(rd32(BUF_360) + 6, 60);
        }
    }
    SP += 80;
}
static void hp_hud2_init_(void) { hp_hud2_init(); }

/* ================================================================== tri des triangles d'un objet proche */
#define CLIP_TRIANGLE_FT  0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) */
#define CLIP_TRIANGLE_GT  0x80023840u   /* même découpe avec UV et couleurs (v0..v2, uv0..uv2, rgb0..rgb2, tableau) */
#define TMD_DIV_GT3       0x80024B18u   /* triangles GT3 éclairés subdivisés (mêmes arguments + face de subdivision) */
#define SUBDIV_FT3_TOP    0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SUBDIV_GT3_TOP    0x80025190u   /* subdiv_gt3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SET_POLY_FT3      0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_GT3      0x80028E7Cu   /* libgpu SetPolyGT3(p) */
#define SET_POLY_FT4      0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define SET_POLY_GT4      0x80028ECCu   /* libgpu SetPolyGT4(p) */
#define HP_POINTS_CLOSE   0x8008BC64u   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
#define SCREEN_W          0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H          0x80059158u   /* s32 : hauteur */
#define GS_DIV            0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */
#define HP_NEAR_Z         0x8009BC3Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée */
#define VIEW_CLIP         0x8009BC64u   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */
/* commandes du GTE (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCT  0x4B18043Fu      /* éclairage de 3 normales */

/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* rejet d'une face d'après les codes de sortie de ses 3 sommets (bits 0-1 : à gauche / à droite, bits 2-3 : en
 * haut / en bas ; 0 : dans l'écran) : vrai si aucun sommet n'est dedans et si chaque côté reste du même côté de
 * l'écran en x ou en y */
static int face_outside(u32 c0, u32 c1, u32 c2) {
    if (c0 == 0 || c1 == 0 || c2 == 0) return 0;
    int out01 = (c0 & 3) == (c1 & 3) || (c0 & 12) == (c1 & 12);
    int out12 = (c1 & 3) == (c2 & 3) || (c1 & 12) == (c2 & 12);
    int out20 = (c2 & 3) == (c0 & 3) || (c2 & 12) == (c0 & 12);
    return out01 && out12 && out20;
}

/* code de sortie d'un point (x, y) de l'écran par rapport à VIEW_CLIP */
static u32 outcode(u32 xy) {
    s32 x = rds16(xy), y = rds16(xy + 2);
    u32 c = x < rds32(VIEW_CLIP) ? 1 : 0;
    if (rds32(VIEW_CLIP + 8) < x) c |= 2;
    if (y < rds32(VIEW_CLIP + 4)) c |= 4;
    if (rds32(VIEW_CLIP + 12) < y) c |= 8;
    return c;
}

/* chaîne le paquet p dans l'entrée e de la table d'ordre (la longueur de p est gardée) */
static void ot_link(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xFF000000) | (rd32(e) & 0x00FFFFFF));
    wr32(e, (rd32(e) & 0xFF000000) | (p & 0x00FFFFFF));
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

/* une face FT3 sans éclairage du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16 r, g, +20..+24
 * sommets) ; frame : cadre de 264 octets de hp_sort_ft3_nl ; rend la suite des paquets */
static u32 sort_ft3_nl_one(u32 prim, u32 vert, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 112, sxy = frame + 120, sz = frame + 156, clip = frame + 32;
    wr8(rgbc, rd8(prim + 16));
    wr8(rgbc + 1, rd8(prim + 17));
    wr8(rgbc + 3, 0x24);
    wr8(rgbc + 2, rd8(prim + 17));                              /* (le bleu reprend le vert, comme à l'origine) */
    u32 v0 = vert + rd16(prim + 20) * 8u, v1 = vert + rd16(prim + 22) * 8u, v2 = vert + rd16(prim + 24) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    for (int i = 0; i < 3; i++) wr32(sz + 4 * i, gte_read_data(17 + i));
    if (otz < rds32(HP_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(HP_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
    else {
        if (face_outside(outcode(scr), outcode(scr + 4), outcode(scr + 8))) return out;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return out;            /* face de dos */
        otz >>= shift & 31;
        u32 e = rd32(ot + 4) + (u32)otz * 4;
        if (rd32(GS_DIV)) {                                     /* subdivision : les xy sont gardés dans le cadre */
            for (int i = 0; i < 3; i++) copy_bytes(sxy + 8 * i, scr + 4 * i, 4);
            subdiv_face(scr, prim, rgbc, e);
            for (int i = 0; i < 3; i++) {
                u32 d = scr + 24 + 24 * i, v = i == 0 ? v0 : i == 1 ? v1 : v2;
                copy_bytes(d, v, 8);
                wr32(d + 8, rd32(prim + 4 + 4 * i));        /* UV et CLUT / page */
                copy_bytes(d + 12, rgbc, 4);
                copy_bytes(d + 16, sxy + 8 * i, 4);
                wr32(d + 20, rd32(sz + 4 * i));
            }
            return CALLR2(0x8008C1CCu, SUBDIV_FT3_TOP, out, scr);
        }
        CALL1(SET_POLY_FT3, out);
        copy_bytes(out + 4, rgbc, 4);
        wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 8 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 20, rd16(prim + 8));
        wr8(out + 7, 0x24);
        wr16(out + 28, rd16(prim + 12));
        ot_link(e, out);
        return out + 32;
    }
    /* découpe par le plan proche */
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12); wr32(SP + 24, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_FT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            subdiv_face(scr, prim, rgbc, e);
            subdiv_vertex_rgb(scr + 24, rd32(clip + 4 * i), rgbc);
            subdiv_vertex_rgb(scr + 48, rd32(clip + 4 * i + 4), rgbc);
            subdiv_vertex_rgb(scr + 72, rd32(clip), rgbc);
            out = CALLR2(0x8008C6BCu, SUBDIV_FT3_TOP, out, scr);
        }
        return out;
    }
    /* éventail : deux triangles par quadrilatère. Le code d'origine chaîne dans la table d'ordre l'adresse qui
     * suit chaque paquet (et non le paquet lui-même) : reproduit tel quel. */
    for (s32 i = 1; i < nv - 1;) {
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            u32 d = rd32(clip + 4 * i + 8);
            CALL1(SET_POLY_FT4, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            wr32(out + 8, rd32(a + 24));  wr16(out + 12, rd16(a + 32));
            wr32(out + 16, rd32(b + 24)); wr16(out + 20, rd16(b + 32));
            wr32(out + 24, rd32(c + 24)); wr16(out + 28, rd16(c + 32));
            wr32(out + 32, rd32(d + 24)); wr16(out + 36, rd16(d + 32));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x2C);
            out += 40; i += 2;
        } else {
            CALL1(SET_POLY_FT3, out);
            wr16(out + 22, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            wr32(out + 8, rd32(a + 24));  wr16(out + 12, rd16(a + 32));
            wr32(out + 16, rd32(b + 24)); wr16(out + 20, rd16(b + 32));
            wr32(out + 24, rd32(c + 24)); wr16(out + 28, rd16(c + 32));
            wr32(out + 4, rd32(rgbc));
            wr8(out + 7, 0x24);
            out += 32; i++;
        }
        ot_link(e, out);
    }
    return out;
}

/* 0x8008BE10 : tri des triangles texturés plats sans éclairage d'un TMD (code 0x25) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; rend la suite des paquets */
static u32 hp_sort_ft3_nl(u32 prim, u32 vert, u32 out, u32 n, u32 shift, u32 ot, u32 scr) {
    SP -= 264;
    u32 frame = SP;
    for (; n != 0; n--, prim += 28) out = sort_ft3_nl_one(prim, vert, out, shift, ot, scr, frame);
    SP += 264;
    return out;
}
static void hp_sort_ft3_nl_(void) {
    V0 = hp_sort_ft3_nl(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}

/* sommet de la face de subdivision (24 octets : +0 xyz, +8 UV, +12 couleur, +16 xy écran, +20 z écran) à partir
 * d'un sommet rendu par CLIP_TRIANGLE_GT */
static void subdiv_vertex(u32 d, u32 a) {
    copy_bytes(d, a, 8);
    wr32(d + 8, rd32(a + 32));
    copy_bytes(d + 12, a + 28, 4);
    copy_bytes(d + 16, a + 24, 4);
    wr32(d + 20, rd32(a + 16));
}

/* sommet n d'un POLY_GT3 / POLY_GT4 (v = p + 4 + 12 n : couleur, xy, UV) à partir d'un sommet découpé */
static void gt_vertex(u32 v, u32 a) {
    wr32(v + 4, rd32(a + 24));
    wr32(v, rd32(a + 28));
    wr16(v + 8, rd16(a + 32));
}

/* une face GT3 du TMD (28 octets : +4 UV0, +6 CLUT, +8 UV1, +10 page, +12 UV2, +16..+26 normale, sommet x 3) ;
 * frame : cadre de 248 octets de hp_sort_gt3 ; rend la suite des paquets */
static u32 sort_gt3_one(u32 prim, u32 vert, u32 norm, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 120, clip = frame + 40;
    wr8(rgbc, 128); wr8(rgbc + 1, 128); wr8(rgbc + 2, 128); wr8(rgbc + 3, 0x34);
    u32 v0 = vert + rd16(prim + 18) * 8u, v1 = vert + rd16(prim + 22) * 8u, v2 = vert + rd16(prim + 26) * 8u;
    u32 n0 = norm + rd16(prim + 16) * 8u, n1 = norm + rd16(prim + 20) * 8u, n2 = norm + rd16(prim + 24) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(HP_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(HP_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            return CALL4(TMD_DIV_GT3, prim, vert, norm, out);
        }
        CALL1(SET_POLY_GT3, out);
        gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
        gte_load(6, rgbc);
        gte_command(GTE_NCCT);
        for (int i = 0; i < 3; i++) wr32(out + 4 + 12 * i, gte_read_data(20 + i));
        wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
        for (int i = 0; i < 3; i++) wr32(out + 8 + 12 * i, rd32(scr + 4 * i));
        wr16(out + 12, rd16(prim + 4)); wr16(out + 24, rd16(prim + 8));
        wr8(out + 7, 0x34);
        wr16(out + 36, rd16(prim + 12));
        otz >>= shift & 31;
        ot_link(rd32(ot + 4) + (u32)otz * 4, out);
        return out + 40;
    }
    /* découpe par le plan proche : couleurs calculées d'abord (rangées dans scr) */
    gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
    gte_load(6, rgbc);
    gte_command(GTE_NCCT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(20 + i));
    wr32(SP + 16, prim + 8); wr32(SP + 20, prim + 12);
    wr32(SP + 24, scr); wr32(SP + 28, scr + 4); wr32(SP + 32, scr + 8); wr32(SP + 36, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_GT, v0, v1, v2, prim + 4);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    if (rd32(GS_DIV)) {                                         /* éventail, chaque triangle subdivisé */
        for (s32 i = 1; i < nv - 1; i++) {
            wr32(scr, rd32(GS_DIV)); wr32(scr + 4, rd32(SCREEN_W)); wr32(scr + 8, rd32(SCREEN_H));
            wr16(scr + 12, rd16(prim + 6)); wr16(scr + 14, rd16(prim + 10));
            copy_bytes(scr + 16, rgbc, 4);
            wr32(scr + 168, scr + 24); wr32(scr + 176, scr + 72); wr32(scr + 172, scr + 48);
            wr32(scr + 20, e);
            subdiv_vertex(scr + 24, rd32(clip + 4 * i));
            subdiv_vertex(scr + 48, rd32(clip + 4 * i + 4));
            subdiv_vertex(scr + 72, rd32(clip));
            out = CALLR2(0x8008E28Cu, SUBDIV_GT3_TOP, out, scr);
        }
        return out;
    }
    for (s32 i = 1; i < nv - 1;) {                              /* éventail : deux triangles par quadrilatère */
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        if (i < nv - 2) {
            CALL1(SET_POLY_GT4, out);
            wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            gt_vertex(out + 4, a); gt_vertex(out + 16, b); gt_vertex(out + 28, c);
            gt_vertex(out + 40, rd32(clip + 4 * i + 8));
            wr8(out + 7, 0x3C);
            ot_link(e, out);
            out += 52; i += 2;
        } else {
            CALL1(SET_POLY_GT3, out);
            wr16(out + 26, rd16(prim + 10)); wr16(out + 14, rd16(prim + 6));
            gt_vertex(out + 4, a); gt_vertex(out + 16, b); gt_vertex(out + 28, c);
            wr8(out + 7, 0x34);
            ot_link(e, out);
            out += 40; i++;
        }
    }
    return out;
}

/* 0x8008DA88 : tri des triangles ombrés texturés éclairés d'un TMD (code 0x34) pour un objet proche : comme la
 * routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la couleur de
 * base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur place.
 * Rend la suite des paquets. */
static u32 hp_sort_gt3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 28) {
        out = sort_gt3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void hp_sort_gt3_(void) {
    V0 = hp_sort_gt3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}


/* ================================================================== tableau de bord de la course */
#define SCORE_OF_COURSE 0x8005F4DCu   /* convertit le total des figures en score selon la piste */
#define HUD_MODE_LABEL  0x80075F20u   /* affiche l'intitulé du mode (écran, x, y, mode) */
#define HP_DRAW_NUMBER  0x80076B44u   /* hp_draw_number (ot, n, x, y ; chiffres) */
#define HUD_TIME_BIG    0x80077308u   /* affiche le temps courant en grand */
#define HUD_TIME_SMALL  0x80077A88u   /* affiche un temps intermédiaire */
#define HUD_TOTAL_TIME  0x80077BF8u   /* affiche un temps (écran, x, y, temps ; couleur) */
#define HUD_DRAW_TEXT   0x8008F9F8u   /* écrit un texte (table d'ordre, police, texte, x ; y, …) */
#define SHADOW_TEXT     0x8009AC98u   /* texte du chrono (9 octets) */
#define HUD_SPRITE_A    0x8009BE68u   /* s32 : numéro du premier sprite du tableau de bord */
#define HP_COURSE       0x8009BE9Cu   /* pointeur : description de la course (+20 s16 : piste) */

static u32 ot_entry(u32 scr, u32 k) { return rd32(scr + 4) + 4 * k; }

/* 0x8006AC4C : affiche un temps en millièmes sous forme de secondes (999 au plus), à (x - 10, y - 120), sur trois
 * chiffres */
static void hp_drawSeconds(u32 scr, u32 ms, u32 x, u32 y) {
    u32 s = ms / 1000;
    if (s >= 1000) s = 999;
    wr32(SP + 16, 3);
    CALL4(HP_DRAW_NUMBER, ot_entry(scr, 3), s, x - 10, y - 120);
}
static void hp_drawSeconds_(void) { SP -= 32; hp_drawSeconds(A0, A1, A2, A3); SP += 32; }

/* total des figures d'une liste (52 octets par figure, points en +20) */
static u32 tricks_total(u32 list, s32 n) {
    u32 s = 0;
    for (s32 k = 0; k < n; k++) s += rd32(list + 52 * k + 20);
    return s;
}

/* 0x8006C0A8 : tableau de bord de la course : temps (times : n temps de passage cumulés), total des figures
 * (list, nlist), selon mode (0 : course ; 2, 3, 4 : épreuves à points ; -1, 1, 5 : rien). Comme celui de FREE,
 * sans la jauge ni le compteur. */
static void hp_drawRaceHud(u32 scr, u32 times, s32 n, u32 list) {
    s32 nlist = (s32)game_arg(4), x = (s32)game_arg(5), y = (s32)game_arg(6), mode = (s32)game_arg(7);
    u32 extra = game_arg(8);
    SP -= 96;
    s32 last = n < 4 ? n : 3;
    if (mode == 2 || mode == 3 || mode == 4) {
        u32 score;
        if (mode == 2) score = extra;
        else if (mode == 3) score = tricks_total(list, nlist);
        else score = CALL4(SCORE_OF_COURSE, (u32)(s32)rds16(rd32(HP_COURSE) + 20), tricks_total(list, nlist),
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
    SP += 96;
}
static void hp_drawRaceHud_(void) { hp_drawRaceHud(A0, A1, (s32)A2, A3); }

/* ================================================================== enregistrement de la descente */
#define BZERO           0x80044D00u   /* bzero(p, n) */
#define HP_SLOT_CLEAR   0x80074CCCu   /* hp_slot_clear : efface une fiche de figure (52 octets) */
#define PLAYER_AUX_CUR  0x8009BC30u   /* u32 : entrée de PLAYER_AUX du joueur en cours */
#define HP_REC_SIZE     17584u        /* enregistrement de la descente (dans le joueur, en +3432) */

/* 0x80074B20 : prépare l'enregistrement de la descente du joueur p (HP_REC_SIZE octets en p+3432, position de
 * départ start : 2 x s16, 49 fiches de figures de 52 octets en +20) ; si src contient un enregistrement de la même
 * piste avec le même paramètre (MIRROR), il est repris */
static void hp_record_init(u32 p, u32 start, u32 src) {
    SP -= 48;
    u32 rec = p + 3432;
    s16 track = rds16(rd32(HP_COURSE) + 20);
    wr32(p + 3428, 0);
    wr32(p + 3424, 0);
    CALL2(BZERO, rec, HP_REC_SIZE);
    wr32(rec, 0);
    wr8(rec + 8, (u8)rd32(MIRROR));
    wr8(rec + 9, (u8)track);
    wr16(rec + 10, rd16(start));
    wr16(rec + 14, 0); wr16(rec + 16, 0); wr16(rec + 18, 0);
    wr32(rec + 4, 0);
    wr16(rec + 12, rd16(start + 2));
    for (int i = 0; i < 49; i++) CALL1(HP_SLOT_CLEAR, rec + 20 + 52 * i);
    CALL1(HP_SLOT_CLEAR, p + 2296);
    wr32(p + 2292, rec + 20);
    /* rec + 2568 + 4 i : somme des i premières valeurs de l'entrée du joueur dans PLAYER_AUX */
    u32 aux = rd32(PLAYER_AUX_CUR);
    for (int i = 0; i < 4; i++) {
        u32 e = rec + 4 * i;
        wr32(e + 2568, 0);
        for (int j = 0; j < i; j++) wr32(e + 2568, rd32(e + 2568) + rd32(aux + 4 * j));
    }
    if (src && rd32(src) && (u32)rd8(src + 9) == (u32)(s32)rds16(rd32(HP_COURSE) + 20)
        && (u32)(s32)rds8(src + 8) == rd32(MIRROR)) {
        for (u32 k = 0; k < HP_REC_SIZE; k += 4) wr32(rec + k, rd32(src + k));
    }
    SP += 48;
}
static void hp_record_init_(void) { hp_record_init(A0, A1, A2); }

/* ================================================================== mise à jour d'un rider */
#define SQUARE_ROOT12      0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */
#define HP_CAMERA_PUSH     0x800601E0u   /* hp_camera_push (caméra, position) */
#define HP_APPLY_GRAVITY   0x80061848u   /* pesanteur du rider en l'air (lot hp_a) */
#define HP_ANIM_SET        0x80064E38u   /* hp_anim_set (r + 484, segment, mode, 0) */
#define HP_RIDER_STEP_RAIL 0x8006C78Cu   /* hp_rider_step_rail (ci-dessus) */
#define HP_FIND_SEGMENT    0x8006F728u   /* hp_findSegment (rider) */
#define HP_SET_ROTATION    0x80090210u   /* hp_set_rotation : matrice du rider à partir de ses angles (r + 472) */

/* sonde du sol sur la pile (cadre de l'appelant, 88 octets en f+16) : remise à l'état « rien trouvé » */
static void probe_reset(u32 f) {
    wr32(f + 20, 0); wr32(f + 24, 2048); wr32(f + 28, 0);
    wr16(f + 36, 0xFFFF); wr16(f + 38, 2);
    wr32(f + 92, 0); wr32(f + 40, 0); wr32(f + 100, 0); wr32(f + 96, 0);
}

/* 0x800735C8 : mise à jour d'un rider à chaque image (r : rider ; seg, mode : passage aux objets du segment ;
 * flying = -1 : en l'air, la hauteur n'est pas reprise du sol). Position en r+44 (x, y, z), position précédente en
 * r+132 ; les trois dernières positions (88 octets chacune, r+40, r+128, r+216) sont décalées à la fin. Comme
 * free_rider_update, sans les particules. */
static void hp_rider_update(u32 r, u32 seg, u32 mode, s32 flying) {
    SP -= 144;
    u32 f = SP;
    u32 cam = rd32(r + 1752);
    wr32(r + 21048, 0); wr32(r + 21052, 0); wr32(r + 21056, 0);
    probe_reset(f);
    CALL1(HP_SET_ROTATION, r + 472);
    CALL1(HP_FIND_SEGMENT, r);
    u32 pos = r + 44;
    if (flying == -1) {
        /* vitesse horizontale : racine de la somme des carrés (composantes / 16 / 25 / 64) */
        s32 vx = ((rds32(r + 21064) >> 4) / 25) >> 6, vz = ((rds32(r + 21072) >> 4) / 25) >> 6;
        wr32(r + 21080, CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz));
        CALL1(HP_APPLY_GRAVITY, r);
        CALL1(HP_RIDER_STEP_RAIL, r);
    } else {
        /* au sol : hauteur du sol sous le rider, par les deux sous-découpages ; la seconde est prise si elle est
         * plus basse que la première mais pas sous la hauteur actuelle */
        s32 h = (s32)CALL4(HP_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 16, 0);
        probe_reset(f);
        s32 h2 = (s32)CALL4(HP_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 16, 1);
        if (rds16(f + 36) >= 0 && h2 < h && !(h2 < rds32(r + 48))) h = h2;
        wr32(pos + 4, (u32)h);
    }
    CALL2(HP_CAMERA_PUSH, cam, pos);
    CALL4(HP_ANIM_SET, r + 484, seg, mode, 0);
    u32 keep = rd32(r + 3360);
    wr32(r + 1732, seg);
    for (int i = 0; i < 32; i += 4) wr32(r + 396 + i, rd32(GS_IDMATRIX + i));
    for (int i = 0; i < 32; i += 4) wr32(r + 3336 + i, rd32(GS_IDMATRIX + i));
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), r + 396);      /* orientation du rider */
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3412), r + 3336);    /* planche */
    wr32(r + 3360, keep);
    wr32(r + 392, 0);
    wr32(r + 3332, 0);
    for (int k = 0; k < 2; k++) {                                 /* historique : r+128 -> r+216, r+40 -> r+128 */
        u32 src = r + 128 - 88 * k, dst = src + 88;
        for (int i = 0; i < 88; i += 4) wr32(dst + i, rd32(src + i));
    }
    SP += 144;
}
static void hp_rider_update_(void) { hp_rider_update(A0, A1, A2, (s32)A3); }

/* ================================================================== chiffres et cadres des notes (SPRT) */
#define GET_CLUT        0x80028BDCu   /* libgpu GetClut(x, y) */
#define HP_DIGIT_SPRT   0x800874A4u   /* hp_digit_sprt (ci-dessous) */

/* SPRT (20 octets) blanc moyen, palette (768, 466), image (u, v) de taille w x h à l'écran en (x, y), chaîné dans
 * l'entrée ot de la table d'ordre ; renvoie le paquet suivant */
static u32 sprt_add(u32 ot, u32 p, u32 u, u32 v, u32 x, u32 y, u32 w, u32 h) {
    wr8(p + 3, 4); wr8(p + 7, 0x64);
    wr8(p + 4, 128); wr8(p + 5, 128); wr8(p + 6, 128);
    wr16(p + 14, (u16)CALL2(GET_CLUT, 768, 466));
    wr8(p + 12, (u8)u); wr8(p + 13, (u8)v);
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y);
    wr16(p + 16, (u16)w); wr16(p + 18, (u16)h);
    wr32(p, (rd32(p) & 0xFF000000u) | (rd32(ot) & 0x00FFFFFFu));
    wr32(ot, (rd32(ot) & 0xFF000000u) | (p & 0x00FFFFFFu));
    return p + 20;
}

/* 0x800874A4 : chiffre d (10 : la virgule) en (x - 160, y - 120) : petit (big = 0, 8 x 12, image (168 + 8 d, 12))
 * ou grand (big = 1, 16 x 24, image (16 d, 24)) */
static u32 hp_digit_sprt(u32 ot, u32 p, s16 d, u32 x, u32 y, s16 big) {
    SP -= 80;
    u32 u0 = big ? 0 : 168, v = big ? 24 : 12, w = big ? 16 : 8, h = big ? 24 : 12;
    u32 r = sprt_add(ot, p, u0 + (u32)(s32)d * w, v, x - 160, y - 120, w, h);
    SP += 80;
    return r;
}
static void hp_digit_sprt_(void) {
    V0 = hp_digit_sprt(A0, A1, (s16)A2, A3, game_arg(4), (s16)game_arg(5));
}

/* nombre n (dixièmes) en quatre chiffres « CD,U » (centaines seulement si non nulles) à partir de x */
static u32 tenths_add(u32 ot, u32 p, s16 n, u32 x, u32 y, u32 big, u32 step) {
    s16 c = (s16)(n / 100), t = (s16)(n / 10);
    wr32(SP + 20, big);
    if (c != 0) {
        wr32(SP + 16, (u32)(s32)(s16)y);
        p = CALL4(HP_DIGIT_SPRT, ot, p, (u32)(s32)c, (u32)(s32)(s16)x);
        wr32(SP + 20, big);
    }
    wr32(SP + 16, (u32)(s32)(s16)y);
    p = CALL4(HP_DIGIT_SPRT, ot, p, (u32)(s32)(s16)(t % 10), (u32)(s32)(s16)(x + step));
    wr32(SP + 16, (u32)(s32)(s16)y); wr32(SP + 20, big);
    p = CALL4(HP_DIGIT_SPRT, ot, p, 10, (u32)(s32)(s16)(x + 2 * step));
    wr32(SP + 16, (u32)(s32)(s16)y); wr32(SP + 20, big);
    return CALL4(HP_DIGIT_SPRT, ot, p, (u32)(s32)(s16)(n - t * 10), (u32)(s32)(s16)(x + 3 * step));
}

/* 0x80086E50 : case d'une note : intitulé de la sorte kind (0..4) en (x - 160, y - 120), la note n en dixièmes en
 * petits chiffres à x + 136, puis l'unité */
static u32 hp_draw_score_box(u32 ot, u32 p, s16 kind, s16 n, u32 x, u32 y) {
    static const u16 U[5] = { 88, 128, 192, 0, 64 }, V[5] = { 48, 0, 0, 12, 12 }, W[5] = { 136, 64, 56, 64, 104 };
    SP -= 128;
    p = sprt_add(ot, p, U[kind], V[kind], x - 160, y - 120, W[kind], 12);
    p = tenths_add(ot, p, n, x + 136, y, 0, 8);
    p = sprt_add(ot, p, 176, 40, x + 8, y - 116, 24, 8);
    SP += 128;
    return p;
}
static void hp_draw_score_box_(void) {
    V0 = hp_draw_score_box(A0, A1, (s16)A2, (s16)A3, game_arg(4), game_arg(5));
}

/* 0x800871B8 : total des notes : intitulé en (x - 160, y - 120), le total n en dixièmes en grands chiffres à x + 64,
 * puis l'unité */
static u32 hp_draw_score_total(u32 ot, u32 p, s16 n, u32 x, u32 y) {
    SP -= 64;
    p = sprt_add(ot, p, 208, 24, x - 160, y - 120, 40, 12);
    p = tenths_add(ot, p, n, x + 64, y - 12, 1, 16);
    p = sprt_add(ot, p, 176, 24, x - 16, y - 124, 32, 16);
    SP += 64;
    return p;
}
static void hp_draw_score_total_(void) { V0 = hp_draw_score_total(A0, A1, (s16)A2, A3, game_arg(4)); }

/* ================================================================== notes d'un saut du Half Pipe */
#define RATE_ANGLE_TBL  0x80092514u   /* 5 x 16 octets : s32 seuil d'angle, s32 note (recopiés sur la pile) */
#define RATE_SUM_TBL    0x80092564u   /* 4 x 8 octets : s16 seuil de la somme des figures, s16 note */

/* 0x8006A030 : remplit la fiche s d'après l'enregistrement du saut r et celui du saut précédent o : +0 somme des
 * figures sans rotation (+10 et +12 nuls), ou +2 rotations et figures et +4 rotations ; drapeaux +10 à +15 selon
 * les sortes des deux sauts ; la même figure (+28) que le saut précédent ne compte que pour 80 % */
static void hp_score_tally(u32 r, u32 s, u32 o) {
    SP -= 40;
    CALL1(HP_SCORE_CLEAR, s);
    int r10 = rds16(r + 10) != 0, r12 = rds16(r + 12) != 0;
    int o10 = rds16(o + 10) != 0, o12 = rds16(o + 12) != 0;
    if (!r10 && !r12) {
        wr8(s + 10, 1);
        wr16(s, (u16)(rd8(r + 4) + rd8(r + 5) + rd8(r + 3) + rd8(r + 1) + rd8(r + 8)));
        if (!o10 && !o12) wr8(s + 12, 1);
    } else {
        wr8(s + 11, 1);
        wr16(s + 2, (u16)(rds16(r + 10) + rd8(r + 7) + rd8(r + 1) + rd8(r + 2) + rd8(r + 4) + rd8(r + 5)
                          + rd8(r + 3)));
        wr16(s + 4, (u16)(rds16(r + 12) + rds16(r + 14)));
        if (r10 && !r12) { if (o10 && !o12) wr8(s + 13, 1); }
        else if (!r10 && r12) { if (!o10 && o12) wr8(s + 14, 1); }
        else if (o10 && o12) wr8(s + 15, 1);
    }
    if (rds16(r + 28) >= 0 && rd32(r + 28) == rd32(o + 28))
        for (int k = 0; k < 6; k += 2) wr16(s + k, (u16)((s32)rds16(s + k) * 80 / 100));
    SP += 40;
}
static void hp_score_tally_(void) { hp_score_tally(A0, A1, A2); }

/* 0x8006A290 : note de réception du saut r dans la fiche s (+8, de 0 à 100) : produit de la note de l'angle de la
 * planche (|r+44| replié sur un demi-tour, RATE_ANGLE_TBL ; 10 si first est nul) et de la note de la somme des
 * figures (RATE_SUM_TBL ; 6 au-delà), divisé par 10. first = -1 : +6 reçoit aussi +16 + octet +0 */
static void hp_score_rate(u32 r, u32 s, s32 first) {
    if (first == -1) wr16(s + 6, (u16)(rd16(r + 16) + rd8(r)));
    s32 a = rds32(r + 44);
    if (a < 0) a = -a;
    if (a >= 1025) a = 2048 - a;
    s32 ka = 10, ks = 6;
    for (int k = 0; k < 5; k++)
        if (!(rds32(RATE_ANGLE_TBL + 16 * k) < a)) { ka = rds32(RATE_ANGLE_TBL + 16 * k + 4); break; }
    if (first == 0) ka = 10;
    s32 sum = rd8(r + 4) + rd8(r + 5) + rd8(r + 3) + rds16(r + 10) + rds16(r + 12) + rds16(r + 14);
    for (int k = 0; k < 4; k++)
        if (!(rds16(RATE_SUM_TBL + 8 * k) < sum)) { ks = rds16(RATE_SUM_TBL + 8 * k + 2); break; }
    s32 v = (s32)((u32)ka * (u32)ks) / 10;
    if (v < 0) v = 0;
    wr16(s + 8, (u16)(v > 100 ? 100 : v));
}
static void hp_score_rate_(void) { hp_score_rate(A0, A1, (s32)A2); }

#define HP_REC_CLEAR    0x80069738u   /* hp_8006A1EC (hp_de_sbc1_b.c) : remet un enregistrement à zéro */
#define HP_CHECKSUM     0x800697C8u   /* hp_checksum (ci-dessus) */
#define HP_SCORE_TALLY  0x8006A030u
#define HP_SCORE_RATE   0x8006A290u
#define TRICK_POINTS    0x80093D80u   /* s32[14] : points de chaque figure (13 combinaisons, puis aucune) */
#define AIR_POINTS      0x80093DB4u   /* u16[16] : note de la hauteur (rapport hauteur / hauteur de référence) */
#define ANGLE_POINTS    0x80093DD4u   /* u16[8] : note de l'angle de réception (pas de 128) */

/* 0x80069320 : note du saut du rider r dans l'enregistrement rec (+44 angle de réception, +40, +24 hauteur, +28 / +30
 * figures tenues, +32 rotations, +34, +36) à partir de l'état du saut (r + 1844 : +4, +24, +28, +36) : octets +0 à
 * +8 et demi-mots +10 à +16, fiche HP_SCORE_A ; renvoie la somme de contrôle de rec */
static u32 hp_score_jump(u32 r, u32 rec) {
    SP -= 32;
    u32 jump = r + 1844;
    s32 a = rds32(rec + 44);
    if (a < 0) a = -a;
    if (a >= 1025) a = 2048 - a;
    wr8(rec + 6, (u8)rd16(ANGLE_POINTS + 2 * (u32)(a >> 7)));
    for (int k = 0; k < 2; k++) {                   /* deux figures tenues */
        s32 id = rds16(r + 3304 + 4 * k);
        if (id == 0) id = rds16(r + 3302 + 4 * k);
        wr16(rec + 28 + 2 * k, 0xFFFF);
        if (id < 0) continue;
        int c = 0;
        while (c < 13 && rds16(r + 2362 + 72 * c) != id) c++;
        if (c < 13) wr16(rec + 28 + 2 * k, (u16)c);
        s32 pts = rds32(TRICK_POINTS + 4 * c);
        if (k == 0) wr8(rec + 4, (u8)pts);
        else wr8(rec + 5, (u8)(pts + pts / 2));
    }
    wr8(rec + 3, rd8(rec + 4) ? (u8)(rd32(jump + 36) + 20) : 0);
    wr16(rec + 16, (u16)(rd32(rec + 40) >> 8));
    /* hauteur en pour cent de la référence (r + 1788) */
    s32 h = (s32)(rd32(rec + 24) * 100u) / rds32(r + 1788);
    if (h < 50) h = h / 10;
    else { if (h >= 99) h = 100; h = (h - 50) / 5 + 5; }
    wr8(rec + 0, (u8)rd16(AIR_POINTS + 2 * (u32)h));
    /* rotations : la première ne compte pas */
    s32 rot = rds32(jump + 28);
    wr16(rec + 32, (u16)rot);
    if (rot != 0) rot = rot >= 0 ? rot - 1 : rot + 1;
    s32 ar = rot < 0 ? -rot : rot;
    s32 rp = ar < 5 ? ar * 100 : ar < 8 ? (ar - 4) * 50 + 400 : (ar - 7) * 30 + 550;
    wr16(rec + 10, (u16)rp);
    u32 b2, b7;
    if (rds16(rec + 48) == 0) { b7 = rot < 0 ? 30 : 0; b2 = rd32(r + 3324) == 0 ? 30 : 0; }
    else { b7 = rot > 0 ? 30 : 0; b2 = rd32(r + 3324) != 0 ? 30 : 0; }
    wr8(rec + 2, (u8)b2);
    wr8(rec + 7, (u8)b7);
    s32 flips = rds32(jump + 24);
    wr16(rec + 34, (u16)flips);
    wr16(rec + 12, (u16)((flips < 0 ? -flips : flips) * 400));
    if (rd32(jump + 28) != 0 && rd32(jump + 24) != 0) wr16(rec + 14, rds16(rec + 36) ? 100 : 50);
    if (rd8(rec + 1) == 0 && rds16(rec + 10) == 0 && rds16(r + 3320) != 0) wr8(rec + 8, 40);
    CALL3(HP_SCORE_TALLY, rec, HP_SCORE_A, rd32(r + 2292) + 52 * (u32)(rds16(r + 2350) - 1));
    CALL3(HP_SCORE_RATE, rec, HP_SCORE_A, rd32(jump + 4) == 0 ? (u32)-1 : 0);
    if (rd32(jump + 4) != 0) CALL1(HP_REC_CLEAR, rec);
    u32 sum = CALL1(HP_CHECKSUM, rec);
    SP += 32;
    return sum;
}
static void hp_score_jump_(void) { V0 = hp_score_jump(A0, A1); }


/* ================================================================== déplacement ordinaire du rider */
#define SQUARE_ROOT0         0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define HP_PROJECT_ON_GROUND 0x8006F908u   /* hp_projectOnGround (sonde, &résultat) */
#define HP_GROUND_CONTACT    0x80070190u   /* hp_groundContact (ci-dessus) */
#define WALL_PROBE_OFS       0x80093FC8u   /* 2 x s16 : décalage (x, z) des points testés contre les bords */


/* copie de la sonde de l'image précédente dans la sonde courante (88 octets) : déplacement annulé */
static void probe_restore(u32 r) { for (int k = 0; k < 88; k += 4) wr32(r + 40 + k, rd32(r + 128 + k)); }

/* collisions du déplacement (ancienne pos -> pos) avec les bords du segment seg (posé un instant comme segment du
 * rider), les deux points décalés de WALL_PROBE_OFS ; renvoie le type du bord heurté (0 : aucun) */
static u32 wall_pass(u32 r, s32 seg, u32 ground) {
    u32 prev = r + 128, probe = r + 40;
    u32 a = SP + 152, b = SP + 168;                  /* deux vecteurs sur la pile du jeu */
    if (rd32(prev + 4) == rd32(probe + 4) && rd32(prev + 12) == rd32(probe + 12)) return 0;   /* pas bougé */
    u32 saved = rd32(r);
    wr32(r, rd32(TRACK_SEGS) + 56 * (u32)seg);
    u32 hit = 0;
    for (int i = 0; i <= 0; i++) {                    /* une seule paire de décalages dans la table */
        u32 dx = (u32)(s32)rds16(WALL_PROBE_OFS + 4 * i), dz = (u32)(s32)rds16(WALL_PROBE_OFS + 2 + 4 * i);
        for (int k = 0; k < 16; k += 4) wr32(a + k, rd32(prev + 4 + k));
        wr32(a, rd32(a) + dx); wr32(a + 8, rd32(a + 8) + dz);
        for (int k = 0; k < 16; k += 4) wr32(b + k, rd32(probe + 4 + k));
        wr32(b, rd32(b) + dx); wr32(b + 8, rd32(b + 8) + dz);
        hit = CALL4(HP_COLLIDE, r, a, b, ground);
        if (hit != 0) break;
    }
    wr32(r, saved);
    return hit;
}

/* hauteur posée sur une sonde selon l'écart au sol gap : en l'air (drapeau 1 ou 2), il retombe ; au sol, il décolle
 * au-delà de limit, sinon il colle au sol (à mi-chemin) */
static void probe_settle(u32 p, s32 fly, s32 gap, s32 limit) {
    if ((u32)(fly - 1) < 2) {
        if (gap <= 0) wr16(p + 22, 0);
    } else if (limit < gap) {
        wr16(p + 22, 2);
    } else {
        wr16(p + 22, 0);
        if (gap > 0) wr32(p + 8, rd32(p + 76) - (u32)(gap >> 1));
    }
}

/* composante de vitesse déduite du déplacement réel m (en unités de pas) : la vitesse d'origine v s'il n'a pas été
 * modifié par les collisions */
static u32 speed_from_move(s16 m, s16 step, u32 v) { return m == step ? v : (u32)(s32)m * 400; }

/* 0x8006D188 : déplacement du rider r : vitesse += accélération / 25, pas = vitesse / 400 ; sol sous la nouvelle
 * position, montée trop raide (choc), contact du sol, collisions avec les bords, envol ou atterrissage, puis vitesse
 * recalculée d'après le déplacement réel (même vitesse horizontale). slow > 0 : le rider décolle moins facilement.
 * Renvoie -1 si le déplacement a eu lieu, 0 s'il a été annulé. */
static u32 hp_rider_move(u32 r, s32 slow) {
    SP -= 304;
    u32 old = SP + 88, pos = SP + 104, step = SP + 120, step_a = SP + 128, step_b = SP + 136, wall = SP + 144;
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 ret = 0;
    s32 ax = rds32(r + 21048), ay = rds32(r + 21052), az = rds32(r + 21056);
    u32 vx = rd32(r + 21064), vy = rd32(r + 21068), vz = rd32(r + 21072);
    for (int k = 0; k < 16; k += 4) wr32(old + k, rd32(r + 132 + k));
    s32 wallhit = 0;
    u32 ground_old = rd32(r + 204);
    u32 held = rd32(probe);
    wr32(r + 21048, 0); wr32(r + 21052, 0); wr32(r + 21056, 0);
    s32 fly = rds16(r + 62);
    if (rd32(r + 152) == 0)
        ground_old = CALL4(HP_GROUND_HEIGHT, old, (u32)(s32)rds16(r + 148), prev, 0);

    /* vitesse et pas de l'image */
    vx += (u32)(ax / 25); vy += (u32)(ay / 25); vz += (u32)(az / 25);
    wr16(step, (u16)(((s32)vx >> 4) / 25));
    wr16(step + 2, (u16)(((s32)vy >> 4) / 25));
    wr16(step + 4, (u16)(((s32)vz >> 4) / 25));
    wr32(step_a, rd32(step)); wr32(step_a + 4, rd32(step + 4));
    wr32(step_b, rd32(step)); wr32(step_b + 4, rd32(step + 4));
    wr32(pos, rd32(old) + (u32)(s32)rds16(step_b));
    wr32(pos + 4, rd32(old + 4) + (u32)(s32)rds16(step_b + 2));
    wr32(pos + 8, rd32(old + 8) + (u32)(s32)rds16(step_b + 4));

    s32 ground = (s32)CALL4(HP_GROUND_PROBE, pos, (u32)(s32)rds16(r + 148), probe, 0);
    if (rds16(r + 60) < 0) {
        /* plus de piste sous lui */
        wr32(SP + 16, 0);
        CALL4(LAND_ON_TRACK, r, old, pos, (u32)(s32)rds16(r + 148));
        probe_restore(r);
        goto done;
    }

    if (ground < rds32(pos + 4)) {
        /* le sol passe au-dessus de la nouvelle position */
        wallhit = -1;
        wr32(probe + 8, rd32(probe + 8) + (u32)((ground - rds32(pos + 4)) / 2));   /* (BP : / 4) */
        CALL2(HP_PROJECT_ON_GROUND, probe, pos);
        ground = (s32)CALL4(HP_GROUND_PROBE, pos, (u32)(s32)rds16(probe + 20), probe, 0);
        if (rds16(probe + 20) < 0) {
            ground = (s32)ground_old < rds32(pos + 4) ? (s32)ground_old : rds32(pos + 4);
            for (int k = 0; k < 16; k += 4) wr32(pos + k, rd32(old + k));
            probe_restore(r);
        }
        wr32(pos + 4, (u32)ground);
        wr32(probe + 8, (u32)ground);
        if (ground < rds32(old + 4)) {
            /* montée : choc si la pente (angle entre le pas et le déplacement) dépasse le seuil */
            s32 sx = rds16(step_b), sy = rds16(step_b + 2), sz = rds16(step_b + 4);
            u32 dx = rd32(pos) - rd32(old), dy = rd32(pos + 4) - rd32(old + 4), dz = rd32(pos + 8) - rd32(old + 8);
            s32 dot = (s32)((u32)sx * dx + (u32)sy * dy + (u32)sz * dz);
            u32 ls = CALL1(SQUARE_ROOT0, (u32)(sx * sx) + (u32)(sy * sy) + (u32)(sz * sz));
            dx = rd32(pos) - rd32(old); dy = rd32(pos + 4) - rd32(old + 4); dz = rd32(pos + 8) - rd32(old + 8);
            u32 ld = CALL1(SQUARE_ROOT0, dx * dx + dy * dy + dz * dz);
            s32 lim = (s32)(ls * ld);
            s32 c = (s32)CALL1(RCOS, 682);
            lim = (s32)((u32)(lim >> 6) * (u32)(c >> 6));
            if (dot < lim) {
                wallhit = -2;
                wr16(wall, (u16)(0u - rd32(prev + 68)));
                wr16(wall + 2, 0);
                wr16(wall + 4, (u16)rd32(prev + 60));
                CALL4(HP_COL_WALL, r, step_b, wall, 2);
                if (rds32(r + 21016) == -1) wr16(r + 21024, 0xFFFF);
            }
        }
    }

    if (wallhit == -2 || CALL3(HP_GROUND_CONTACT, r, prev, probe) != 0) { probe_restore(r); goto done; }

    if (rds32(probe2 + 24) == -1) ground = rds32(probe2 + 76);
    {
        u32 hit = wall_pass(r, rds16(prev + 20), (u32)ground);
        if (hit == 0) hit = wall_pass(r, rds16(probe + 20), (u32)ground);
        if (hit != 0) { probe_restore(r); goto done; }
    }

    /* envol ou atterrissage */
    s32 limit = slow > 0 ? 250 : 100;
    s32 gap = ground - rds32(pos + 4);
    if (rds32(probe2 + 24) == -1) {
        probe_settle(probe2, fly, gap, limit);
        wr16(probe + 22, rd16(probe2 + 22));
        wr32(pos + 4, rd32(probe2 + 8));
        if (ground < rds32(pos + 4)) wr32(pos + 4, (u32)ground);
    } else {
        probe_settle(probe, fly, gap, limit);
        wr32(pos + 4, rd32(probe + 8));
    }

    /* vitesse d'après le déplacement réel, ramenée à la vitesse horizontale d'avant */
    wr16(step_a, (u16)(rd32(pos) - rd32(old)));
    wr16(step_a + 2, (u16)(rd32(pos + 4) - rd32(old + 4)));
    wr16(step_a + 4, (u16)(rd32(pos + 8) - rd32(old + 8)));
    u32 nx = speed_from_move(rds16(step_a), rds16(step), vx);
    u32 ny = speed_from_move(rds16(step_a + 2), rds16(step + 2), vy);
    u32 nz = speed_from_move(rds16(step_a + 4), rds16(step + 4), vz);
    s32 hv = (s32)vx >> 6, hz = (s32)vz >> 6;
    s32 before = (s32)CALL1(SQUARE_ROOT12, (u32)hv * (u32)hv + (u32)hz * (u32)hz);
    hv = (s32)nx >> 6; hz = (s32)nz >> 6;
    u32 spd = CALL1(SQUARE_ROOT12, (u32)hv * (u32)hv + (u32)hz * (u32)hz);
    s32 after = (s32)spd;
    if ((after >> 6) != 0) { before >>= 6; after >>= 6; }
    if (after != 0) {
        nx = (u32)((s32)(nx * (u32)before) / after);
        ny = (u32)((s32)(ny * (u32)before) / after);
        nz = (u32)((s32)(nz * (u32)before) / after);
    } else {
        spd = 0; nx = 0; nz = 0;
    }
    ret = (u32)-1;
    wr32(r + 21064, nx); wr32(r + 21068, ny); wr32(r + 21080, spd); wr32(r + 21072, nz);
    wr32(probe + 8, rd32(pos + 4));
    CALL3(HP_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    if (rds16(prev + 20) != rds16(probe + 20)) {
        /* changement de segment : on le note (r +0, +20..+24, +4..+12) et on refait les bords spéciaux */
        u32 e = rd32(TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
        wr32(r, e);
        wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
        wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
        CALL3(HP_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    }
done:
    wr32(probe, held);
    wr32(probe + 24, (u32)-1);
    SP += 304;
    return ret;
}
static void hp_rider_move_(void) { V0 = hp_rider_move(A0, (s32)A1); }

/* ================================================================== triangles ombrés sans texture (G3) */
#define CLIP_TRIANGLE_G   0x80021D18u   /* découpe d'un triangle avec couleurs (v0..v2, rgb0..rgb2, tableau) */
#define SET_POLY_G3       0x80028E68u   /* libgpu SetPolyG3(p) */

/* une face G3 éclairée du TMD (20 octets : +4 r, g, b, +8 normale 0, +10 sommet 0, +12 normale 1, +14 sommet 1,
 * +16 normale 2, +18 sommet 2) ; frame : cadre de 248 octets de hp_sort_g3 ; rend la suite des paquets */
static u32 sort_g3_one(u32 prim, u32 vert, u32 norm, u32 out, u32 shift, u32 ot, u32 scr, u32 frame) {
    u32 rgbc = frame + 112, clip = frame + 32;
    wr8(rgbc, rd8(prim + 4)); wr8(rgbc + 1, rd8(prim + 5)); wr8(rgbc + 3, 0x30); wr8(rgbc + 2, rd8(prim + 6));
    u32 v0 = vert + rd16(prim + 10) * 8u, v1 = vert + rd16(prim + 14) * 8u, v2 = vert + rd16(prim + 18) * 8u;
    u32 n0 = norm + rd16(prim + 8) * 8u, n1 = norm + rd16(prim + 12) * 8u, n2 = norm + rd16(prim + 16) * 8u;
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(GTE_RTPT);
    for (int i = 0; i < 3; i++) wr32(scr + 4 * i, gte_read_data(12 + i));
    s32 flag = (s32)gte_read_ctrl(31);
    gte_command(GTE_AVSZ3);
    s32 otz = (s32)gte_read_data(7);
    if (otz < rds32(HP_NEAR_Z)) return out;                     /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(HP_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
    else {
        if (face_outside(outcode(scr), outcode(scr + 4), outcode(scr + 8))) return out;
        clipped = 1;
    }
    if (!clipped) {                                             /* tracé direct */
        for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(scr + 4 * i));
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) return out;            /* face de dos */
        otz >>= shift & 31;
        u32 e = rd32(ot + 4) + (u32)otz * 4;
        CALL1(SET_POLY_G3, out);
        gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
        gte_load(6, rgbc);
        gte_command(GTE_NCCT);
        for (int i = 0; i < 3; i++) wr32(scr + 12 + 4 * i, gte_read_data(20 + i));
        for (int i = 0; i < 3; i++) {
            wr32(out + 8 + 8 * i, rd32(scr + 4 * i));           /* xy */
            wr32(out + 4 + 8 * i, rd32(scr + 12 + 4 * i));      /* couleur */
        }
        wr8(out + 7, 0x30);
        ot_link(e, out);
        return out + 28;
    }
    /* découpe par le plan proche : couleurs calculées d'abord (rangées dans scr + 12) */
    gte_load(0, n0); gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
    gte_load(6, rgbc);
    gte_command(GTE_NCCT);
    for (int i = 0; i < 3; i++) wr32(scr + 12 + 4 * i, gte_read_data(20 + i));
    wr32(SP + 16, scr + 16); wr32(SP + 20, scr + 20); wr32(SP + 24, clip);
    s32 nv = (s32)CALL4(CLIP_TRIANGLE_G, v0, v1, v2, scr + 12);
    if (nv < 3) return out;
    for (int i = 0; i < 3; i++) gte_write_data(12 + i, rd32(rd32(clip + 4 * i) + 24));
    gte_command(GTE_NCLIP);
    if ((s32)gte_read_data(24) <= 0) return out;
    otz >>= shift & 31;
    u32 e = rd32(ot + 4) + (u32)otz * 4;
    for (s32 i = 1; i < nv - 1; i++) {                          /* éventail de triangles */
        u32 a = rd32(clip + 4 * i), b = rd32(clip + 4 * i + 4), c = rd32(clip);
        CALL1(SET_POLY_G3, out);
        wr32(out + 8, rd32(a + 24)); wr32(out + 16, rd32(b + 24)); wr32(out + 24, rd32(c + 24));
        wr32(out + 4, rd32(a + 28)); wr32(out + 12, rd32(b + 28));
        wr8(out + 7, 0x30);
        wr32(out + 20, rd32(c + 28));
        ot_link(e, out);
        out += 28;
    }
    return out;
}

/* 0x8008D3FC : tri des triangles ombrés éclairés sans texture d'un TMD (code 0x30) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; le nombre de faces (5e argument, sur la
 * pile de l'appelant) est décompté sur place. Rend la suite des paquets. */
static u32 hp_sort_g3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 20) {
        out = sort_g3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void hp_sort_g3_(void) {
    V0 = hp_sort_g3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}

/* ================================================================== bords spéciaux du segment (zones, portes, sons)
 *
 * Même rôle que free_zone_edges / sbc1_zone_edges, avec le bloc du rider de HP : +1836 s16 classe de conduite,
 * +1838 s16 caractéristiques de cette classe, +1840/+1842 s16 zones A et B, +1756 caractéristiques, +2080 bloc des
 * faces vues (+0 s16[98] bords 51 vus, +196 s16 leur nombre ; +198 s16[5] bords 55 vus, +208 leur nombre), +2292
 * fiches des figures (52 octets), +2348/+2350 s16 nombre max / nombre de fiches, +2352 s32 fiches pleines, +2008/+2012
 * temps en cours, +3418 s16 étape des portes, +21118 s8 sens (0 : joueur, < 0 : course, > 0 : à rebours),
 * +21119 u8 joueur humain, +21120 données du joueur (+4 : démo, +102 s16). */
#define HP_PLAY_VOICE      0x80069260u   /* hp_play_voice (hp_de_sbc1_e.c) : joue l'échantillon n */
#define HP_RIDER_STATS_C   0x800650C0u   /* caractéristiques de conduite (bloc, classe) : hp_a.c */
#define HP_CMDQ_ADD        0x800168ECu   /* cmdq_add(son, paramètre) : effet sonore */
#define HP_RAND            0x80044D30u   /* rand() */
#define HP_ZONE_SOUNDS     0x80092B30u   /* s16[3] : sons des bords 55 de la piste 8 (recopiés dans la pile) */
#define HP_COL_LAST        0x8009ACE0u   /* s32 : dernière face touchée (-1 : aucune) */
#define HP_COL_FLAGS       0x8009ACE4u   /* s32 : point de départ en cours (0, 1) */
#define HP_COL_START_PAIR  0x8009ACE8u   /* u32 : paire de points de départ (6 octets chacun) */
#define HP_COL_MODE_A_     0x8009BE60u   /* s32 : zone A par défaut de la course */
#define HP_COL_MODE_B_     0x8009BE70u   /* s32 : zone B par défaut de la course */

/* cherche face dans la liste l de n s16 ; renvoie son rang ou n */
static s32 hp_find_face(u32 l, s32 n, u16 face) {
    s32 k = 0;
    while (k < n && rd16(l + 2 * (u32)k) != face) k++;
    return k;
}

/* bord 51 franchi : nouvelle fiche de figure (position du rider) la première fois qu'on passe ce bord */
static void hp_zone_jump_entry(u32 r, u32 pos, u16 face, s16 dir, u16 human) {
    u32 seen = r + 2080;
    if (hp_find_face(seen, rds16(seen + 196), face) != rds16(seen + 196)) return;
    if (rd32(r + 2352) == 0 && rds16(r + 2350) < rds16(r + 2348)) {
        if (rds16(r + 62) != 0 && rd32(r + 1844 + 4) == 0) {
            wr32(r + 2352, (u32)-1);
        } else {
            u16 n = rd16(r + 2350);
            u32 off = (u32)(s32)(s16)n * 52;
            wr16(r + 2350, (u16)(n + 1));
            CALL1(0x80074CCCu, rd32(r + 2292) + off);   /* hp_slot_clear */
            wr32(rd32(r + 2292) + off + 40, rd32(pos));
            wr32(rd32(r + 2292) + off + 44, rd32(pos + 8));
            wr16(rd32(r + 2292) + off + 38, 0);
            wr32(r + 2008, 0);
            wr32(r + 2012, 0);
            if (dir == 0 && human != 0 && rd32(r + 1844 + 4) == 0) CALL1(HP_PLAY_VOICE, (u32)-1);
        }
    }
    s16 n = rds16(seen + 196);
    wr16(seen + 2 * (u32)(s32)n, face);
    if (n < 97) wr16(seen + 196, (u16)(n + 1));
}

/* bord 55 franchi : effet sonore propre à la piste (piste 2 : voix 47 après 5 bords différents ; piste 8 : un son au
 * hasard parmi trois ; piste 6 et autres : son 32) */
static void hp_zone_sound(u32 r, u16 face, s16 dir, u16 human, u32 sounds) {
    s32 snd = 32;
    s16 track = rds16(rd32(0x8009BE9Cu) + 20);         /* HP_COURSE */
    if (track == 2) {
        u32 seen = r + 2080 + 198;
        s16 n = rds16(seen + 10);
        if (n < 5) {
            s32 k = hp_find_face(seen, n, face);
            if (k == rds16(seen + 10)) {
                wr16(seen + 2 * (u32)k, face);
                wr16(seen + 10, (u16)(rd16(seen + 10) + 1));
            }
            if (dir == 0 && human != 0 && rds16(seen + 10) == 5) CALL1(HP_PLAY_VOICE, 47);
        }
    } else if (track == 8) {
        s32 v = (s32)CALL0(HP_RAND);
        snd = rds16(sounds + 2 * (u32)(v % 3));
    }
    if (snd >= 0) CALL2(HP_CMDQ_ADD, (u32)snd, rd8(r + 21119));
}

/* bord 54 franchi dans le sens de la course : point de départ suivant (0 puis 1) ; échantillon éventuel */
static void hp_zone_start_next(void) {
    u32 e = rd32(HP_COL_START_PAIR) + rd32(HP_COL_FLAGS) * 6;
    if (rds16(e) < rds32(COL_BEST) && rd32(HP_COL_LAST) != 0 && rds16(e + 4) != 0)
        CALL1(HP_PLAY_VOICE, (u32)(s32)rds16(e + 2));
    s32 k = rds32(HP_COL_FLAGS);
    u32 e2 = rd32(HP_COL_START_PAIR) + (u32)k * 6;
    wr32(HP_COL_FLAGS, (u32)(k + 1));
    wr16(e2 + 4, 0);
    if (k + 1 >= 2) wr32(HP_COL_FLAGS, 1);
}

/* 0x80070FC8 : bords spéciaux (types 25 à 55) du segment du rider r franchis par son déplacement de old à pos
 * (vecteurs s32 x, y, z) ; le sens du franchissement (-1 : dans le sens de la course, -2 : à rebours) décide de
 * l'effet : zones A et B, classe de conduite, porte, fiches des figures, sons, points de départ */
static void hp_zone_edges(u32 r, u32 pos, u32 old) {
    SP -= 192;
    u32 sounds = SP + 24, ptA = SP + 32, ptB = SP + 48, hit = SP + 64;
    s16 dir = rds8(r + 21118);
    u32 seg = rd32(r);
    u32 list = rd32(seg + 28);
    u16 cnt = rd16(seg + 22);
    u16 human = rd8(r + 21119);
    wr32(sounds, rd32(HP_ZONE_SOUNDS));
    wr16(sounds + 4, rd16(HP_ZONE_SOUNDS + 4));
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 va, vb;                                     /* sommets du bord, dans le sens de la course */
        if (rd32(MIRROR) == (u32)-1) { va = rd16(face + 2); vb = rd16(face); }
        else { va = rd16(face); vb = rd16(face + 2); }
        u32 pa = rd32(COL_VERTS) + va * 8, pb = rd32(COL_VERTS) + vb * 8;
        u32 type = rd16(face + 4);
        if (type < 25 || type > 55) continue;
        if (type == 32 || (type >= 37 && type <= 40) || (type >= 44 && type <= 48)) continue;
        wr32(ptA, rd32(pa)); wr32(ptA + 4, 0); wr32(ptA + 8, rd32(pa + 4));
        wr32(ptB, rd32(pb)); wr32(ptB + 4, 0); wr32(ptB + 8, rd32(pb + 4));
        wr32(SP + 16, hit);
        s32 side = (s32)CALL4(HP_SEGMENT_CROSS, ptA, ptB, pos, old);
        if (side == -1) {
            /* franchi dans le sens de la course */
            if (type <= 31) wr16(r + 1840, (u16)type);
            else if (type >= 33 && type <= 36) wr16(r + 1842, (u16)type);
            else switch (type) {
            case 41: wr16(r + 1836, 2); break;
            case 42: wr16(r + 1836, 1); break;
            case 43: wr16(r + 1836, 3); break;
            case 51:
                if (dir <= 0) hp_zone_jump_entry(r, pos, rd16(fi), dir, human);
                break;
            case 52:
                if (rds16(r + 3418) == 3) wr16(r + 3418, 4);
                if (rds8(r + 21118) >= 0) wr16(rd32(r + 21120) + 102, 0);
                break;
            case 53:
                if (dir <= 0) { wr32(HP_COL_LAST, (u32)-1); wr32(COL_BEST, 4096); }
                break;
            case 54: if (dir == 0 && human != 0) hp_zone_start_next(); break;
            case 55:
                if (dir <= 0) hp_zone_sound(r, rd16(fi), dir, human, sounds);
                break;
            default: break;
            }
        } else if (side == -2 && type <= 54) {
            /* franchi à rebours : retour aux valeurs par défaut */
            if (type <= 31) wr16(r + 1840, (u16)rd32(HP_COL_MODE_A_));
            else if (type >= 33 && type <= 36) wr16(r + 1842, (u16)rd32(HP_COL_MODE_B_));
            else if (type >= 41 && type <= 43) wr16(r + 1836, 0);
            else if (type == 54 && dir <= 0) {
                s32 k = rds32(HP_COL_FLAGS) - 1;
                wr32(HP_COL_FLAGS, (u32)k);
                if (k < 0) wr32(HP_COL_FLAGS, 0);
            }
        }
    }
    if (rds16(r + 62) == 0)
        wr16(r + 1838, (u16)CALL2(HP_RIDER_STATS_C, r + 1756, (u32)(s32)rds16(r + 1836)));
    u32 t = rd32(COL_TIMER);
    if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    SP += 192;
}
static void hp_zone_edges_(void) { hp_zone_edges(A0, A1, A2); }


const GameFn game_hp_b[] = {
    { 0x80065070,  20, 0x4F7F2C43, hp_run_reset_,          "hp_run_reset",          0,      44 },
    { 0x8006A594,  12, 0x450AD280, hp_score_clear_,        "hp_score_clear",        0,      12 },
    { 0x80075DA4,  14, 0xD61DBD6B, hp_free_bufs_a,         "hp_free_bufs_a",        0,      91 },
    { 0x80079734,  10, 0x41E64CAC, hp_dome_free,           "hp_dome_free",          0,      45 },
    { 0x80079C80,  10, 0xBB75E4AD, hp_rpoints_free,        "hp_rpoints_free",       0,      49 },
    { 0x8007A7F4,   8, 0x914DF690, hp_particles_free_,     "hp_particles_free",     0,      33 },
    { 0x800697C8,  25, 0xBCCC2494, hp_checksum_,           "hp_checksum",           OUT_V0, 25 },
    { 0x800692A4,  31, 0x199C46FD, hp_say_,                "hp_say",                0,      62 },
    { 0x8006BD28,  15, 0x0928437E, hp_sort_start_banner_,  "hp_sort_start_banner",  0,      108 },
    { 0x8006BE48,  15, 0xCC771E95, hp_sort_banner_,        "hp_sort_banner",        0,      87 },
    { 0x800804DC,  47, 0xC6269DDD, hp_clut_restore_,       "hp_clut_restore",       OUT_V0, 792 },
    { 0x80080598,  47, 0x166B8920, hp_clut_restore2_,      "hp_clut_restore2",      OUT_V0, 792 },
    { 0x80090C84,  41, 0x273B93E0, hp_anim_group_,         "hp_anim_group",         OUT_V0, 5820 },
    { 0x80091700,  41, 0xC90B7907, hp_anim_group_undo_,    "hp_anim_group_undo",    OUT_V0, 17077 },
    { 0x80068E54, 102, 0x9AC927E3, hp_riderMatrices_,      "hp_riderMatrices",      0,      628 },
    { 0x8006982C, 156, 0x5145E344, hp_readTrickCombos_,    "hp_readTrickCombos",    OUT_V0, 510 },
    { 0x80070190, 147, 0x5E752E91, hp_groundContact_,      "hp_groundContact",      OUT_V0, 348 },
    { 0x80070A88, 336, 0xC00ABA33, hp_collide_,            "hp_collide",            OUT_V0, 189 },
    { 0x8006C78C, 571, 0xCCFC0C42, hp_rider_step_rail_,    "hp_rider_step_rail",    0,      3801 },
    { 0x800757F4, 269, 0x5CFEE3E9, hp_hud2_init_,          "hp_hud2_init",          0,      3491 },
    { 0x8008BE10, 713, 0x915AC737, hp_sort_ft3_nl_,        "hp_sort_ft3_nl",        OUT_V0, 840 },
    { 0x8008DA88, 708, 0x9B02887F, hp_sort_gt3_,           "hp_sort_gt3",           OUT_V0, 7461 },
    { 0x8006AC4C,  22, 0x8AB78C86, hp_drawSeconds_,        "hp_drawSeconds",        0,      319 },
    { 0x8006C0A8, 187, 0x8BA660FF, hp_drawRaceHud_,        "hp_drawRaceHud",        0,      48 },
    { 0x80074B20, 107, 0x02444AE5, hp_record_init_,        "hp_record_init",        0,      72039 },
    { 0x800735C8, 193, 0x6B8716D6, hp_rider_update_,       "hp_rider_update",       0,      6573 },
    { 0x800874A4,  90, 0xDDF3916B, hp_digit_sprt_,         "hp_digit_sprt",         OUT_V0, 96 },
    { 0x80086E50, 218, 0x9DBC5AE0, hp_draw_score_box_,     "hp_draw_score_box",     OUT_V0, 507 },
    { 0x800871B8, 187, 0xD9D448FB, hp_draw_score_total_,   "hp_draw_score_total",   OUT_V0, 474 },
    { 0x8006A030, 152, 0x1EE505CB, hp_score_tally_,        "hp_score_tally",        0,      66 },
    { 0x8006A290, 137, 0x5DC9ED59, hp_score_rate_,         "hp_score_rate",         0,      183 },
    { 0x80069320, 262, 0xC4EAFB56, hp_score_jump_,         "hp_score_jump",         OUT_V0, 669 },
    { 0x8006D188, 841, 0xB346E56A, hp_rider_move_,         "hp_rider_move",         OUT_V0, 3236 },
    { 0x8008D3FC, 419, 0x56D81596, hp_sort_g3_,            "hp_sort_g3",            OUT_V0, 345 },
    { 0x80070FC8, 444, 0x4D3A1DED, hp_zone_edges_,         "hp_zone_edges",         0,      1398 },
    { 0 } };
