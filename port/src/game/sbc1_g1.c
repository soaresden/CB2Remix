/* Overlay de la course (SBC1.BIN) : grosses fonctions : affichage récursif des objets du décor, pas du rider (glisse
 * sur les rails, déplacement ordinaire et collisions), saut simulé des adversaires, préparation d'un rider.
 * Non faite : 0x8005BFB8 (boucle principale de la course, attend la synchronisation de l'affichage à chaque image). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */
#define APPLY_MATRIX_LV     0x8001FD4Cu   /* ApplyMatrixLV(m, VECTOR *v, VECTOR *out) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) : matrice local -> écran dans le GTE */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_SET_VIEW         0x8003085Cu   /* pose la vue de la caméra (fonction de libgs, à préciser) */
#define GS_SORT_OBJECT4J    0x800329D8u   /* GsSortObject4J(objet, ot, décalage, scratch) probable */

/* ---- fonctions de l'overlay ---- */
#define SBC1_DRAW_SCENE_OBJ 0x8005DD7Cu   /* affiche un objet du décor et ses voisins (5 arguments sur la pile) */
#define SBC1_DRAW_FX        0x8005E598u   /* effets de SBC1_FX_TABLE qui correspondent à (type, numéro) */
#define SBC1_SAME_SIDE      0x8005E810u   /* -1 si deux points sont du même côté d'un plan */
#define SBC1_SORT_OBJ_NEAR  0x80083F4Cu   /* tri d'un objet proche de la caméra (objet, ot, décalage, scratch) */

/* ---- variables ---- */
#define SBC1_OT_SHIFT       0x8008C2D8u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define SBC1_SCRATCH_IDX    0x8008C2DCu   /* s32 : indice d'un mot du scratchpad passé au tri des objets */
#define SBC1_VIEW_POINT     0x8008EA00u   /* vue de la caméra passée à GS_SET_VIEW (objets proches) */
#define SBC1_VIEW_POINT_FAR 0x8008EA08u   /* vue pour les objets lointains */
#define SBC1_PLACED_N       0x8008FD34u   /* s32 : nombre d'objets affichés dans l'image */
#define SBC1_PLACED         0x8008FD38u   /* u32 : 20 numéros d'objets affichés (-1 : libre) */
#define SBC1_PLACING        0x8008FD9Cu   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define SBC1_COURSE_OBJS    0x80090DD0u   /* u32 : table des objets du décor (56 octets, voir plus bas) */
#define SBC1_COURSE         0x80091034u   /* u32 : description de la course (+20 s16 numéro de piste) */
#define FOG_ON              0x800911D8u   /* s32 : brouillard (décor 6) */

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */
#define SCRATCHPAD 0x1F800000u

static s32 course_track(void) { return rds16(rd32(SBC1_COURSE) + 20); }

/* ================================================================== affichage du décor */

/* Objet du décor (SBC1_COURSE_OBJS, 56 octets) : +12 3 x s16 numéros des objets voisins (-1 : aucun), +32 GsDOBJ2 *
 * du décor lui-même, +36..+52 cinq GsDOBJ2 * de couches supplémentaires (0 : aucune). Le repère (GsCOORDINATE2)
 * de l'objet de +32 porte la translation en +24..+32. */

/* tri d'une couche : l'attribut est posé, la table d'ordre avancée de skip octets le temps du tri ; les objets
 * proches de la caméra (near) passent par le tri particulier de l'overlay, sauf la première couche */
static void sort_layer(u32 obj, u32 attr, u32 ot, u32 skip, s32 shift, s32 near, int always_gs) {
    u32 scratch = SCRATCHPAD + rd32(SBC1_SCRATCH_IDX) * 4;
    if (obj == 0) return;
    wr32(obj, attr);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + skip);
    if (always_gs || near == 0) CALL4(GS_SORT_OBJECT4J, obj, ot, (u32)shift, scratch);
    else CALL4(SBC1_SORT_OBJ_NEAR, obj, ot, (u32)shift, scratch);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - skip);
}

/* translation du repère de l'objet e décalée de -off (sign = -1) ou +off (sign = 1) */
static void shift_coord(u32 e, u32 off, s32 sign) {
    for (int k = 0; k < 3; k++) {
        u32 coord = rd32(rd32(e + 32) + 4);
        wr32(coord + 24 + 4 * k, rd32(coord + 24 + 4 * k) + (u32)sign * rd32(off + 4 * k));
    }
}

/* 0x8005DD7C : affiche l'objet du décor id (s'il ne l'est pas déjà dans cette image), puis ses voisins jusqu'à la
 * profondeur max_depth. off : décalage de la piste (soustrait de la translation le temps de l'affichage) ; view :
 * caméra (+12 position, +24 cible, +40 rotation présente, +88 sa matrice). Au-delà de la profondeur clip_depth, un
 * objet n'est affiché que s'il est du bon côté du plan de la caméra ; jusqu'à la profondeur hl_depth, ses couches
 * prennent l'attribut « en surbrillance » (0x200, 0x400 pour le décor en cours d'affichage). */
static void sbc1_draw_scene_obj(u32 ot, u32 view, u32 off, u32 id, s32 parent, s32 depth, s32 max_depth,
                                s32 clip_depth, s32 hl_depth) {
    SP -= 152;
    u32 ls = SP + 40, vec = SP + 72;                  /* matrice et vecteur sur la pile du jeu */
    u32 e = rd32(SBC1_COURSE_OBJS) + id * 56;
    s32 track = course_track();
    s32 shift = 3;

    /* déjà affiché dans cette image ? */
    s32 i = 0, n = rds32(SBC1_PLACED_N);
    if (n > 0)
        for (u32 p = rd32(SBC1_PLACED); i < n && rd32(p) != id; i++, p += 4) {}

    if (i == rds32(SBC1_PLACED_N) && depth < max_depth) {
        shift_coord(e, off, -1);
        wr32(rd32(rd32(e + 32) + 4), 0);             /* repère à recalculer */
        int visible = 1;
        if (clip_depth < depth) {
            /* le point de vue doit être du bon côté : direction de visée (cible - position), tournée au besoin */
            for (int k = 0; k < 3; k++) wr32(vec + 4 * k, rd32(view + 24 + 4 * k) - rd32(view + 12 + 4 * k));
            if (rd32(view + 40) != 0) {
                CALL0(PUSH_MATRIX);
                CALL3(APPLY_MATRIX_LV, view + 88, vec, vec);
                CALL0(POP_MATRIX);
            }
            visible = CALL3(SBC1_SAME_SIDE, 0, rd32(rd32(e + 32) + 4) + 4, vec) != 0;
        }
        if (visible) {
            s32 k = rds32(SBC1_PLACED_N);
            u32 placed = rd32(SBC1_PLACED);
            wr32(SBC1_PLACED_N, (u32)(k + 1));
            wr32(placed + 4 * (u32)k, id);
            if (depth < 2) {
                CALL1(GS_SET_VIEW, SBC1_VIEW_POINT);
                shift += rds32(SBC1_OT_SHIFT);
            } else {
                CALL1(GS_SET_VIEW, SBC1_VIEW_POINT_FAR);
            }
            CALL2(GS_GET_LS, rd32(rd32(e + 32) + 4), ls);
            CALL1(GS_SET_LS_MATRIX, ls);
            u32 attr_a = rds32(FOG_ON) != 0 ? 8 : 0;   /* décor et couche +48 */
            u32 attr_b = attr_a;                       /* autres couches */
            if (!(hl_depth < depth)) {
                attr_a |= id == rd32(SBC1_PLACING) ? 0x400 : 0x200;
                attr_b |= 0x200;
            }
            s32 near = depth < 2;
            sort_layer(rd32(e + 36), attr_b, ot, 32, shift, near, 1);
            sort_layer(rd32(e + 40), attr_b, ot, 192, shift, near, 0);
            sort_layer(rd32(e + 44), attr_b, ot, 32, shift, near, 0);
            sort_layer(rd32(e + 48), attr_a, ot, 128, shift, near, 0);
            sort_layer(rd32(e + 52), attr_b, ot, 32, shift, near, 0);
            sort_layer(rd32(e + 32), attr_a, ot, 96, shift, near, 0);
            CALL4(SBC1_DRAW_FX, ot, (u32)shift, (u32)track, id);
        }
        shift_coord(e, off, 1);
    }

    /* les voisins, un niveau plus loin (la limite baisse d'un cran quand l'objet a trois voisins) */
    if (depth < max_depth - 1) {
        for (int k = 0; k < 3; k++) {
            s32 child = rds16(e + 12 + 2 * k);
            if (child == parent || child == -1) continue;
            if (rds32(SBC1_PLACED_N) >= 20) continue;
            wr32(SP + 16, id);
            wr32(SP + 20, (u32)(depth + 1));
            wr32(SP + 24, (u32)(rds16(e + 16) == -1 ? max_depth : max_depth - 1));
            wr32(SP + 28, (u32)clip_depth);
            wr32(SP + 32, (u32)hl_depth);
            CALL4(SBC1_DRAW_SCENE_OBJ, ot, view, off, (u32)child);
        }
    }
    SP += 152;
}
static void sbc1_draw_scene_obj_(void) {
    sbc1_draw_scene_obj(A0, A1, A2, A3, (s32)game_arg(4), (s32)game_arg(5), (s32)game_arg(6), (s32)game_arg(7),
                        (s32)game_arg(8));
}

/* ================================================================== glisse du rider sur les rails */

/* Les « éléments particuliers » de la piste (SPECIAL_LISTS, posés par sbc1_setupCourseSpecials) sont des rails :
 * listes de points de 20 octets (+0 s32 segment, +4 x, +8 y, +12 z). Rider : +18686 s16 état de glisse (0 : non,
 * 1 ou 2 : sur le rail, 3 : sortie), +18698 s8 rail, +18699 s8 point courant, +18690 s16 cap du rail, +18692 s16
 * équilibre, +18694 s16 côté de sortie, +18706 s16 bouton qui a lancé la glisse. Sonde du sol : +40 (88 octets :
 * +0 boutons, +4 position, +20 s16 segment, +22 s16 drapeau d'envol, +76 hauteur du sol, +80 contact), copie de
 * l'image précédente en +128, seconde sonde en +304. */
#define SBC1_RAIL_FIND      0x8006CE5Cu   /* cherche un point du rail près du rider (rider, rail, pos, numéro, segment) */
#define SBC1_RAIL_CATCH     0x800701BCu   /* le rider attrape-t-il le segment de rail a..b ? (a, b, pos, pos) : état */
#define SBC1_RAIL_SLIDE     0x80070418u   /* avance sur le rail a..b (a, b, ancienne pos, pos, vitesse) : cap */
#define SBC1_GROUND_PROBE   0x8006F5F4u   /* hauteur du sol sous pos dans le segment seg ou ses voisins */
#define SBC1_COLLIDE        0x80070868u   /* collisions du déplacement du rider (rider, ancienne pos, pos, sol) */
#define SBC1_COLLIDE_SPECIAL 0x80070DA8u  /* bords spéciaux franchis par le déplacement (rider, ancienne pos, pos) */
#define SBC1_RIDER_MOVE     0x8006CF6Cu   /* déplacement ordinaire du rider (rider, ralentissement +3156) */
#define SBC1_COLLISION_CLEAR 0x80071BA4u  /* vide la liste des faces déjà touchées */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define SPECIAL_NLISTS      0x8008FE84u   /* s32 : nombre de rails de la piste (0..2) */
#define SPECIAL_LISTS       0x8008FE88u   /* 2 pointeurs : points des rails (20 octets) */
#define SPECIAL_COUNTS      0x8008FE90u   /* 2 x s32 : nombre de points de chaque rail */
#define KEYMAP              0x8008E9DCu   /* u16[] : masque de boutons de chaque commande du rider */
#define TRACK_SEGS          0x80090DD0u   /* pointeur : segments de la piste (56 octets) */

static s32 angle12(u32 a) { return (s32)(a << 20) >> 20; }        /* angle ramené à 12 bits signés */
static s32 iabs(s32 v) { return v < 0 ? -v : v; }
/* écart d'angle replié sur un demi-tour (0..1024 et symétrique) */
static s32 fold_half(s32 d) { return d < 1025 ? d : 2048 - d; }

/* point courant du rail du rider : a = ce point, b = le suivant (vecteurs x, y, z) ; renvoie le cap a -> b */
static u32 rail_points(u32 r, u32 *a, u32 *b) {
    s32 l = rds8(r + 18698), i = rds8(r + 18699);
    u32 list = rd32(SPECIAL_LISTS + 4 * l);
    u32 pa = list + 20 * i, pb = list + 20 * i + 20;
    *a = pa + 4; *b = pb + 4;
    return CALL2(RATAN2, rd32(pb + 4) - rd32(pa + 4), rd32(pb + 12) - rd32(pa + 12));
}

/* 0x8006C570 : pas du rider : glisse sur un rail (accrochage, équilibre, avance, sortie) ou déplacement ordinaire,
 * puis mise à jour de son segment de piste (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) */
static void sbc1_rider_step_rail(u32 r) {
    SP -= 120;
    u32 spd = rd32(r + 18672);
    s32 state = rds16(r + 18686);
    s32 braking = rds32(r + 1848);
    s32 lean = rds16(r + 1856);
    s32 heading = (s32)CALL2(RATAN2, rd32(r + 18656), rd32(r + 18664));
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 held = rd32(probe), held_prev = rd32(prev);
    u32 pa = 0, pb = 0;
    s32 rail_ang = 0, side = 0;
    CALL0(SBC1_COLLISION_CLEAR);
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
            s32 v = (s32)CALL4(SBC1_RAIL_FIND, r, list, prev + 4, (u32)l);
            if (v >= 0) { wr8(r + 18698, (u8)l); wr8(r + 18699, (u8)v); break; }
        }
        if (l < rds32(SPECIAL_NLISTS)) {
            rail_ang = (s32)rail_points(r, &pa, &pb);
            s32 d = angle12((u32)rail_ang - (u32)heading);
            side = d > 0 ? -1 : 1;
            if (iabs(d) < 342) {
                s32 dr = iabs(angle12((u32)rail_ang - (u32)(s32)rds16(r + 474)));
                if (!(fold_half(dr) < 341)) {
                    state = (s32)CALL4(SBC1_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                } else if (rds16(r + 18706) == 0) {
                    /* planche dans l'axe du rail : il faut appuyer sur un des deux boutons de glisse */
                    u32 pressed = (held ^ held_prev) & held;
                    if ((pressed & rd16(KEYMAP + 26)) || (pressed & rd16(KEYMAP + 22))) {
                        state = (s32)CALL4(SBC1_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                        if (state == 3) {
                            state = (pressed & rd16(KEYMAP + 26)) ? 1 : 2;
                            wr16(r + 18706, (u16)state);
                        }
                    }
                }
                if (state != 0) { wr16(r + 18696, 0); wr16(r + 18692, (u16)side); }
            }
        }
    }

    if (state == 0) {
        CALL2(SBC1_RIDER_MOVE, r, rd32(r + 3156));
    } else {
        /* seconde sonde remise à zéro */
        wr32(probe + 80, 0);
        wr32(probe2 + 8, 2048); wr16(probe2 + 20, 0xFFFF); wr16(probe2 + 22, 2);
        wr32(probe2 + 0, 0); wr32(probe2 + 4, 0); wr32(probe2 + 12, 0); wr32(probe2 + 76, 0);
        wr32(probe2 + 24, 0); wr32(probe2 + 84, 0); wr32(probe2 + 80, 0);
        if (state == 3) {
            /* équilibre : il dérive de lui-même, les commandes gauche / droite le corrigent */
            s32 bal = rds16(r + 18692), d = bal / 32;
            if (bal != 0) d += bal < 0 ? -2 : 2;
            u32 kl = rd16(KEYMAP + 4), kr = rd16(KEYMAP + 6);
            if (held & kl) d = bal >= 0 ? -1 : d - 1;
            else if (held & kr) d = bal <= 0 ? 1 : d + 1;
            else if (d == 0) d = (held_prev & kl) ? -1 : (held_prev & kr) ? 1 : 0;
            wr16(r + 18692, (u16)(bal + d));
        }
        wr16(r + 18690, (u16)rail_ang);
        wr32(SP + 16, spd);
        u32 ang = CALL4(SBC1_RAIL_SLIDE, pa, pb, probe + 4, probe + 4);
        wr32(r + 18672, spd);
        s32 s6 = (s32)spd >> 6;
        wr32(r + 18656, (u32)s6 * (u32)((s32)CALL1(RSIN, ang) >> 6));
        wr32(r + 18664, (u32)s6 * (u32)((s32)CALL1(RCOS, ang) >> 6));
        CALL4(SBC1_GROUND_PROBE, probe + 4, (u32)(s32)rds16(probe + 20), probe, 0);
        s32 seg = rds16(probe + 20);
        if (seg >= 0) {
            u32 h = CALL4(SBC1_GROUND_PROBE, probe + 4, (u32)seg, probe2, 1);
            if (rds16(probe2 + 20) >= 0) {
                /* sol trouvé sous le rail : le rider retombe vers lui s'il était en l'air */
                if (rds16(probe + 22) != 0) {
                    s32 fall = (s32)(rd32(r + 18660) + (u32)(rds32(r + 18644) / 25));
                    wr32(r + 18660, (u32)fall);
                    s32 y = (s32)(rd32(probe + 8) + (u32)((fall >> 4) / 25));
                    wr32(probe + 8, (u32)y);
                    if (!(y < (s32)h)) wr16(probe + 22, 0);
                }
                if (rds16(probe + 22) == 0) { wr32(probe + 8, h); wr32(r + 18660, 0); }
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
                wr32(r + 18660, 0);
            }
            wr32(probe2 + 8, rd32(probe + 8));
            wr16(probe2 + 22, rd16(probe + 22));
            CALL4(SBC1_COLLIDE, r, prev + 4, probe + 4, rd32(probe + 76));
            CALL3(SBC1_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
        } else {
            /* hors de la piste : on reprend la sonde de l'image précédente */
            wr32(probe2 + 24, 0);
            for (int k = 0; k < 88; k += 4) wr32(probe + k, rd32(prev + k));
        }
        if (rd32(probe + 4) == rd32(pb) && rd32(probe + 12) == rd32(pb + 8)) {
            /* point suivant atteint : segment de rail suivant, ou fin de la glisse au bout */
            s32 i = rds8(r + 18699);
            if (rds16(probe + 22) == 0 && i < rds32(SPECIAL_COUNTS + 4 * rds8(r + 18698)) - 2)
                wr8(r + 18699, (u8)(i + 1));
            else
                state = 0;
        } else if (rds16(probe + 22) == 0) {
            if (state == 3) state = 0;
            s32 d = angle12((u32)rail_ang - (u32)(s32)rds16(r + 474));
            if (d < 0) { d = -d; wr16(r + 18694, 0); }
            else wr16(r + 18694, 0xFFFF);
            if (!(fold_half(d) < 341)) {
                /* planche trop en travers du rail : quart de tour et sortie */
                state = 3;
                wr16(r + 474, (u16)angle12((u32)rail_ang + (rds16(r + 18694) != 0 ? (u32)-1024 : 1024u)));
            }
        }
        wr32(r + 18640, 0); wr32(r + 18644, 0); wr32(r + 18648, 0);
    }

    /* segment de piste du rider */
    wr16(r + 1902, rd16(r + 1904));
    u32 e = rd32(TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
    wr32(r, e);
    wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
    wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
    if (rd32(probe + 80) == 0) { state = 0; wr16(r + 18690, 0); wr16(r + 18692, 0); }
    wr16(r + 18686, (u16)state);
    wr32(probe, held);
    SP += 120;
}
static void sbc1_rider_step_rail_(void) { sbc1_rider_step_rail(A0); }

/* ================================================================== déplacement ordinaire du rider */

#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */
#define SBC1_GROUND_HEIGHT  0x8006DC8Cu   /* sbc1_groundHeight(pos, seg, sonde, sub) */
#define LAND_ON_TRACK       0x8006EB98u   /* rider hors de la piste : le ramène dessus (rider, ancienne pos, pos, seg) */
#define SBC1_GROUND_HIT     0x8006F6E8u   /* sol sous un point (sol, &résultat) */
#define SBC1_GROUND_CONTACT 0x8006FF70u   /* contact du rider avec le sol (rider, sonde précédente, sonde) */
#define SBC1_COL_WALL       0x8007232Cu   /* choc contre un bord (rider, déplacement, bord, type) */
#define WALL_PROBE_OFS      0x8008CADCu   /* 2 x s16 : décalage (x, z) des points testés contre les bords */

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
        hit = CALL4(SBC1_COLLIDE, r, a, b, ground);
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

/* 0x8006CF6C : déplacement du rider r : vitesse += accélération / 25, pas = vitesse / 400 ; sol sous la nouvelle
 * position, montée trop raide (choc), contact du sol, collisions avec les bords, envol ou atterrissage, puis vitesse
 * recalculée d'après le déplacement réel (même vitesse horizontale). slow > 0 : le rider décolle moins facilement.
 * Renvoie -1 si le déplacement a eu lieu, 0 s'il a été annulé. */
static u32 sbc1_rider_move(u32 r, s32 slow) {
    SP -= 304;
    u32 old = SP + 88, pos = SP + 104, step = SP + 120, step_a = SP + 128, step_b = SP + 136, wall = SP + 144;
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 ret = 0;
    s32 ax = rds32(r + 18640), ay = rds32(r + 18644), az = rds32(r + 18648);
    u32 vx = rd32(r + 18656), vy = rd32(r + 18660), vz = rd32(r + 18664);
    for (int k = 0; k < 16; k += 4) wr32(old + k, rd32(r + 132 + k));
    s32 wallhit = 0;
    u32 ground_old = rd32(r + 204);
    u32 held = rd32(probe);
    wr32(r + 18640, 0); wr32(r + 18644, 0); wr32(r + 18648, 0);
    s32 fly = rds16(r + 62);
    if (rd32(r + 152) == 0)
        ground_old = CALL4(SBC1_GROUND_HEIGHT, old, (u32)(s32)rds16(r + 148), prev, 0);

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

    s32 ground = (s32)CALL4(SBC1_GROUND_PROBE, pos, (u32)(s32)rds16(r + 148), probe, 0);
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
        wr32(probe + 8, rd32(probe + 8) + (u32)((ground - rds32(pos + 4)) / 4));
        CALL2(SBC1_GROUND_HIT, probe, pos);
        ground = (s32)CALL4(SBC1_GROUND_PROBE, pos, (u32)(s32)rds16(probe + 20), probe, 0);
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
                CALL4(SBC1_COL_WALL, r, step_b, wall, 2);
                if (rds32(r + 18608) == -1) wr16(r + 18616, 0xFFFF);
            }
        }
    }

    if (wallhit == -2 || CALL3(SBC1_GROUND_CONTACT, r, prev, probe) != 0) { probe_restore(r); goto done; }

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
    wr32(r + 18656, nx); wr32(r + 18660, ny); wr32(r + 18672, spd); wr32(r + 18664, nz);
    wr32(probe + 8, rd32(pos + 4));
    CALL3(SBC1_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    if (rds16(prev + 20) != rds16(probe + 20)) {
        /* changement de segment : on le note (r +0, +20..+24, +4..+12) et on refait les bords spéciaux */
        u32 e = rd32(TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
        wr32(r, e);
        wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
        wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
        CALL3(SBC1_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    }
done:
    wr32(probe, held);
    wr32(probe + 24, (u32)-1);
    SP += 304;
    return ret;
}
static void sbc1_rider_move_(void) { V0 = sbc1_rider_move(A0, (s32)A1); }

/* ================================================================== saut simulé d'un adversaire */

#define RAND                0x80044D30u   /* rand() */
#define STRCAT              0x80044CB0u
#define ROUND               0x80057458u   /* u32 : manche en cours */
#define FINAL_PLACE         0x80057460u   /* u32 : place finale (classement de la compétition) */
#define OPP_BASE_A          0x8008B358u   /* s16[2][3][8] : note de base de chaque adversaire (jeu, piste - 10, n°) */
#define OPP_BASE_B          0x8008B3B8u   /* même chose quand la course n'est pas celle du joueur (+0 nul) */
#define OPP_PLACE_BONUS     0x8008B418u   /* s16[2][3][8] : bonus selon la place, à partir de la 2e manche */
#define OPP_MISS_CHANCE     0x8008B478u   /* s16[2][8] : chance (sur 100) de réussir le saut */
#define S_TRICK_JOIN        0x8008B498u   /* liaison entre deux noms de figures */
#define S_EMPTY             0x8008B49Cu   /* chaîne vide (un zéro) */
#define S_MISS              0x8008B4A0u   /* "<Miss>" */
#define OPP_SET             0x8008C908u   /* s32 : jeu de données des adversaires (0 ou 1) */
#define TRICK_SCORES        0x8008C90Cu   /* s32[] : points de chaque figure */
#define OPP_STYLE_BONUS     0x8008C940u   /* u16[] : bonus de style (octet bas) */
#define OPP_LANDING_BONUS   0x8008C960u   /* u16[8] : bonus de réception (octet bas) */
#define TRICK_LINKS         0x8008C970u   /* 5 x (s16 figure, s16 figure qui peut l'enchaîner) */
#define OPP_MISSED          0x8008FE30u   /* s16[8] : 0 si l'adversaire a raté son dernier saut, -1 sinon */
#define SBC1_OPPONENTS      0x80090FECu   /* u32 : table des adversaires (8 x 168 octets, +14 s16 note par jeu) */
#define SBC1_TRICK_NAME     0x8006B944u   /* écrit le nom d'une figure du saut (saut, texte, n° 0 ou 1) ; renvoie sa longueur */
#define SBC1_RUN_MISSED     0x8006A1ECu   /* saut raté : remet le saut à zéro */
#define SBC1_RUN_SCORE      0x8006A27Cu   /* note totale d'un saut */

/* figure ramenée à la première de sa paire d'enchaînement (TRICK_LINKS) */
static s32 trick_base(s32 t) {
    for (int i = 0; i < 5; i++) {
        s32 a = rds16(TRICK_LINKS + 4 * i);
        if (t == a || t == rds16(TRICK_LINKS + 4 * i + 2)) return a;
    }
    return t;
}

/* 0x800692F0 : saut simulé de l'adversaire n (note précédente prev, négative s'il n'a pas encore sauté) : note de
 * base selon la piste et la manche, deux figures tirées au hasard dans la table du rider (tricks, 72 octets par
 * figure, +6 numéro), bonus, réussite ou « <Miss> ». names : deux pointeurs de texte (noms des figures). Le saut est
 * décrit dans une structure de 50 octets sur la pile. Renvoie la note, rendue différente de celles des autres
 * adversaires. */
static u32 sbc1_opponent_run(s32 prev, s32 n, u32 names, u32 tricks) {
    SP -= 432;
    u32 run = SP + 336;
    s32 first = prev >= 0 ? 1 : 0;                    /* l'adversaire a déjà une note */
    s32 track = rds16(rd32(SBC1_COURSE) + 20) - 10;
    s32 round = rds32(ROUND), place = rds32(FINAL_PLACE);

    wr8(run + 4, 0); wr8(run + 5, 0); wr8(run + 3, 0); wr8(run + 6, 0); wr8(run + 2, 0); wr8(run + 7, 0);
    wr8(run + 8, 0);
    wr16(run + 10, 0); wr16(run + 12, 0); wr16(run + 14, 0); wr16(run + 16, 0);
    wr32(run + 20, 0); wr32(run + 24, 0);
    wr16(run + 28, 0xFFFF); wr16(run + 30, 0xFFFF);              /* les deux figures */
    wr16(run + 32, 0); wr16(run + 34, 0); wr16(run + 48, 0); wr16(run + 36, 0); wr16(run + 38, 0xFFFF);
    wr32(run + 40, 0); wr32(run + 44, 0);
    wr8(run + 1, 0);
    if (first == 0) wr16(OPP_MISSED + 2 * n, 0xFFFF);

    /* note de base */
    s32 set = rds32(OPP_SET);
    u32 base = (rds16(rd32(SBC1_COURSE)) != 0 ? OPP_BASE_A : OPP_BASE_B) + 48 * set;
    s32 score = rds16(base + 16 * track + 2 * n);
    if (set != 0) score -= track == 2 ? 150 : 200;
    if (round >= 2) score += rds16(OPP_PLACE_BONUS + 48 * set + 16 * track + 2 * place);

    /* hauteur, rotation, réception, style (au hasard) */
    u32 v = 40;
    if (score < 701) v = (u32)((s32)CALL0(RAND) % 2) * 40;
    wr8(run + 1, (u8)v);
    wr8(run + 3, (u8)(((s32)CALL0(RAND) % 3 + 3) * 10));
    s32 k = (s32)CALL0(RAND) % 8;
    wr8(run + 6, (u8)rd16(OPP_LANDING_BONUS + 2 * k));
    s32 grab = 0;
    if (k != 0) grab = (score >= 701 || (u32)(score - 501) < 50) ? 1 : (s32)CALL0(RAND) % 2;
    wr8(run + 2, grab ? 30 : 0);
    score -= (rd8(run + 1) + rd8(run + 3)) - (rd8(run + 6) + rd8(run + 2));

    /* nombre de figures permis selon la note (plafonné pour certains adversaires) */
    s32 level = (score - 1) / 100 - 1;
    if (level < 0) level = 0;
    switch (n) {
    case 0: case 7: if (level >= 5) level = 4; break;
    case 3: case 6: if (level >= 4) level = 3; break;
    case 1: case 2: case 4: case 5: if (level >= 3) level = 2; break;
    }
    s32 range1, range2;                               /* tirages des deux figures (-1 : pas de seconde) */
    switch (level) {
    case 1: range1 = 6; range2 = 6; break;
    case 2: range1 = 12; range2 = 6; break;
    case 3: range1 = 6; range2 = 12; break;
    case 4: range1 = 12; range2 = 12; break;
    default: range1 = 12; range2 = -1; break;
    }
    s32 t1 = (s32)CALL0(RAND) % (range1 + 1);
    wr16(run + 28, (u16)t1);
    s32 base1 = trick_base(rds16(tricks + 72 * (u32)t1 + 6));
    if (range2 >= 0) {
        /* seconde figure : différente de la première (ni la n° 0, ni la n° 6) */
        s32 t2;
        do {
            do t2 = (s32)CALL0(RAND) % (range2 + 1); while (t2 == 0 || t2 == 6);
        } while (trick_base(rds16(tricks + 72 * (u32)t2 + 6)) == base1);
        wr16(run + 30, (u16)t2);
    }

    /* points des figures (la seconde compte une fois et demie) */
    for (int i = 0; i < 2; i++) {
        s32 t = rds16(run + 28 + 2 * i);
        s32 p = t >= 0 ? rds32(TRICK_SCORES + 4 * t) : 0;
        wr8(run + 4 + i, (u8)(i != 0 ? p + p / 2 : p));
    }
    s32 tp = rd8(run + 4) + rd8(run + 5);
    if (score < tp) score = tp;
    s32 rest = score - tp;
    u16 style = rd16(OPP_STYLE_BONUS + 2 * ((s32)CALL0(RAND) % 4 + 12));
    rest -= style & 0xff;
    wr8(run, (u8)style);
    s32 r30 = (s32)CALL0(RAND) % 30;
    rest -= 20;
    wr16(run + 16, (u16)(r30 + 20));
    s32 air = rest / 50 - 1;                          /* temps en l'air */
    if (air <= 0) { air = 0; wr8(run + 6, 0); wr8(run + 2, 0); }
    wr16(run + 10, (u16)(air * 50));
    wr16(run + 32, (u16)air);

    /* réussite : toujours après un saut raté, sinon selon la chance de l'adversaire */
    s32 missed = first == 1 ? rds16(OPP_MISSED + 2 * n) : -1;
    s32 dice = (s32)CALL0(RAND) % 100;
    if (dice < rds16(OPP_MISS_CHANCE + 16 * set + 2 * n) || missed == 0) {
        s32 l0 = (s32)CALL3(SBC1_TRICK_NAME, run, rd32(names), 0);
        s32 l1 = (s32)CALL3(SBC1_TRICK_NAME, run, rd32(names + 4), 1);
        if (l0 + l1 + 2 < 35) {
            /* les deux noms tiennent sur une ligne : réunis dans le premier */
            if (rd8(rd32(names)) != 0) CALL2(STRCAT, rd32(names), S_TRICK_JOIN);
            if (rd8(rd32(names + 4)) != 0) {
                CALL2(STRCAT, rd32(names), rd32(names + 4));
                wr8(rd32(names + 4), rd8(S_EMPTY));
            }
        }
        wr16(OPP_MISSED + 2 * n, 0xFFFF);
    } else {
        CALL1(SBC1_RUN_MISSED, run);
        u32 d = rd32(names);
        for (int i = 0; i < 7; i++) wr8(d + i, rd8(S_MISS + i));
        wr8(rd32(names + 4), rd8(S_EMPTY));
        wr16(OPP_MISSED + 2 * n, 0);
    }
    u32 total = CALL1(SBC1_RUN_SCORE, run);
    wr32(run + 20, total);

    /* note rendue unique : +1 tant qu'un autre adversaire a la même (somme de ses deux notes positives) */
    u32 opp = rd32(SBC1_OPPONENTS);
    for (;;) {
        u32 want = total + (u32)(prev >= 0 ? prev : 0);
        int j;
        for (j = 0; j < 8; j++) {
            if (j == n) continue;
            s32 sum = 0;
            for (int s = 0; s < 2; s++) { s32 x = rds16(opp + 168 * (u32)j + 14 + 2 * s); sum += x >= 0 ? x : 0; }
            if (want == (u32)sum) { total++; break; }
        }
        if (j >= 8) break;
    }
    SP += 432;
    return total;
}
static void sbc1_opponent_run_(void) { V0 = sbc1_opponent_run((s32)A0, (s32)A1, A2, A3); }

/* ================================================================== préparation d'un rider */

#define GS_INIT_COORD2      0x8002E628u   /* libgs GsInitCoordinate2(super, coord) */
#define GS_SET_REF_VIEW2    0x8002F830u   /* libgs GsSetRefView2(GsRVIEW2 *) */
#define SBC1_INIT_CAMERA    0x80060054u   /* prépare une caméra (cam, a1, a2, a3, arg4, arg5) */
#define SBC1_SET_CAMERA_MODE 0x800601E0u  /* mode de caméra (rider, mode) */
#define SBC1_RIDER_HEADING  0x80064050u   /* cap du rider (rider, à l'envers) */
#define SBC1_SEG_INFO       0x8006524Cu
#define SBC1_PLACE_IN_SEGMENT 0x80069010u /* pose l'objet sur le sol (objet, segment, dx, dy, dz) */
#define START_OFS_X         0x8008AD30u   /* s32[16][3] : décalage x du point de départ (piste, variante) */
#define START_OFS_Z         0x8008ADF0u   /* s32[16][3] : décalage z */
#define START_SLOTS         0x8008C818u   /* 16 octets par place de départ */
#define MIRROR              0x8008C904u   /* s32 : -1 si la piste est en miroir */
#define TRACK_DOBJ          0x8008FDC8u   /* GsDOBJ2 du décor */
#define TRACK_COORD         0x8008FDD8u   /* GsCOORDINATE2 du décor */
#define COL_MODE_A          0x80090FF8u   /* dépend de la course */
#define COL_MODE_B          0x80091008u
#define CAM_FLAG            0x800911D0u   /* s32 : remis à 0 avec la caméra */

/* combinaisons de figures du rider (13 x 72 octets en +2184 : +1 u8 15, +3 u8 nombre de commandes, +6 s16 figure,
 * +8 u32 masques de boutons des commandes) : numéro de figure, puis commandes (indices dans KEYMAP, en octets) */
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

/* description d'un saut (50 octets, comme celle de sbc1_opponent_run) remise à zéro */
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

/* 0x8006418C : prépare le rider r et sa caméra cam : repères, sondes du sol, placement au départ de la piste
 * (variante start : 0 = milieu, -1 = première, autre = troisième), caméra, figures et commandes, compteurs ;
 * reverse : descente à l'envers ; n : numéro (+2176) ; flag : +18704 */
static void sbc1_rider_setup(u32 r, u32 cam, u32 reverse, u32 n, s32 start, u32 flag) {
    SP -= 440;
    CALL2(GS_INIT_COORD2, 0, r + 392);
    CALL2(GS_INIT_COORD2, r + 392, r + 3160);
    wr32(r + 3188, (u32)-120);
    probe_clear(r + 304);
    wr32(r + 3160, 0);
    for (int i = 0; i < 3; i++) probe_clear(r + 40 + 88 * (u32)i);   /* sonde, sonde précédente, troisième */

    /* point de départ */
    s32 track = rds16(rd32(SBC1_COURSE) + 20);
    u32 var = start == 0 ? 1 : start == -1 ? 0 : 2;
    u32 k = 12 * (u32)track + 4 * var;
    s32 dx = rds32(START_OFS_X + k), dz = rds32(START_OFS_Z + k);
    if (rds32(MIRROR) == -1) dx = -dx;
    wr32(SP + 16, (u32)(s32)(s16)dz);
    CALL4(SBC1_PLACE_IN_SEGMENT, r, 1, (u32)(s32)(s16)dx, 0);
    for (int i = 0; i < 88; i += 4) wr32(r + 128 + i, rd32(r + 40 + i));

    /* repère et caméra */
    wr32(r + 416, 0); wr32(r + 420, 0); wr32(r + 424, 0); wr32(r + 392, 0);
    wr32(r + 1752, cam);
    wr32(CAM_FLAG, 0);
    CALL2(GS_INIT_COORD2, 0, cam + 52);
    CALL2(SBC1_SET_CAMERA_MODE, r, 0);
    CALL1(GS_SET_REF_VIEW2, cam + 12);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(SBC1_INIT_CAMERA, cam, 0, 0, 0);
    u16 c0 = rd16(cam);
    wr16(cam + 6, 0); wr16(cam + 8, 0xFFFF); wr16(cam + 2, c0); wr16(cam + 4, c0);
    wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    wr32(cam + 420, (u32)(s32)rds16(r + 60));

    /* zone de collision */
    wr16(r + 1836, 0); wr16(r + 1838, 0);
    wr16(r + 1842, (u16)rd32(COL_MODE_B));
    wr32(r + 1756, 0); wr32(r + 1824, 0); wr32(r + 1828, 0);
    wr16(r + 1840, (u16)rd32(COL_MODE_A));
    wr16(r + 1838, (u16)CALL2(SBC1_SEG_INFO, r + 1756, (u32)(s32)rds16(r + 1836)));

    /* état du rider */
    wr8(r + 1964, 0); wr16(r + 1974, 0); wr32(r + 1968, (u32)-1);
    wr16(r + 1976, 1024); wr16(r + 1972, (u16)-1024); wr16(r + 1978, 1024); wr16(r + 1980, 1024);
    for (u32 o = 1982; o <= 1990; o += 2) wr16(r + o, 0);
    static const u16 m1[] = { 1992, 1996, 2004, 2008, 2016, 2020, 2028, 2032, 2036, 2048, 2060 };
    static const u16 z0[] = { 2000, 2024, 2040, 2044, 2052, 2056, 2064, 2068, 2072 };
    for (unsigned i = 0; i < sizeof m1 / sizeof *m1; i++) wr32(r + m1[i], (u32)-1);
    for (unsigned i = 0; i < sizeof z0 / sizeof *z0; i++) wr32(r + z0[i], 0);
    wr32(r + 2076, TRACK_DOBJ);
    CALL2(GS_INIT_COORD2, 0, TRACK_COORD);
    wr16(r + 2104, 0);
    for (int i = 11; i >= 0; i--) wr16(r + 2080 + 2 * (u32)i, 0xFFFF);
    wr16(r + 2116, 0);
    for (int i = 4; i >= 0; i--) wr16(r + 2106 + 2 * (u32)i, 0xFFFF);
    run_clear(r + 2124);
    wr16(r + 2176, (u16)n); wr16(r + 2178, 0); wr32(r + 2180, 0);

    /* combinaisons de figures */
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2184 + 72 * (u32)i;
        wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0);
    }
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2184 + 72 * (u32)i;
        int nk = COMBOS[i][3] >= 0 ? 3 : COMBOS[i][2] >= 0 ? 2 : 1;
        wr8(e + 1, 15); wr8(e + 3, (u8)nk);
        wr16(e + 6, (u16)COMBOS[i][0]);
        for (int j = 0; j < nk; j++) wr32(e + 8 + 4 * (u32)j, rd16(KEYMAP + (u32)COMBOS[i][1 + j]));
    }

    wr32(r + 3120, START_SLOTS);
    wr16(r + 3124, 0); wr16(r + 3126, 0); wr16(r + 3128, 0xFFFF);
    for (u32 o = 3130; o <= 3144; o += 2) wr16(r + o, 0);
    wr16(r + 3146, 0xFFFF);
    wr32(r + 3156, 0);
    wr16(r + 3148, reverse ? 42 : 0);
    wr16(r + 18708, 1);
    wr32(r + 18608, 0); wr32(r + 18612, 0); wr16(r + 18616, 0); wr32(r + 18620, 0); wr32(r + 18624, 0);
    wr32(r + 18628, 0); wr32(r + 18636, 0);
    wr16(r + 18704, (u16)flag); wr16(r + 18706, 0);
    wr32(r + 2120, r + 3280);
    wr8(r + 18710, 0); wr8(r + 18711, 0);
    wr16(r + 3246, 0); wr16(r + 3248, 0);
    wr32(r + 18712, 0);
    wr32(r + 3152, (u32)(s32)rds16(r + 3148));
    CALL2(SBC1_RIDER_HEADING, r, reverse);
    SP += 440;
}
static void sbc1_rider_setup_(void) { sbc1_rider_setup(A0, A1, A2, A3, (s32)game_arg(4), game_arg(5)); }

const GameFn game_sbc1_g1[] = {
    { 0x8005DD7C, 435, 0xF2271AD2, sbc1_draw_scene_obj_, "sbc1_draw_scene_obj", 0, 85514 },
    { 0x8006C570, 571, 0x190728E9, sbc1_rider_step_rail_, "sbc1_rider_step_rail", 0, 2617 },
    { 0x8006CF6C, 840, 0xAC22CED9, sbc1_rider_move_, "sbc1_rider_move", OUT_V0, 2088 },
    { 0x800692F0, 727, 0x86C975B2, sbc1_opponent_run_, "sbc1_opponent_run", OUT_V0, 1553 },
    { 0x8006418C, 484, 0x718B5539, sbc1_rider_setup_, "sbc1_rider_setup", 0, 4162 },
    { 0 } };
