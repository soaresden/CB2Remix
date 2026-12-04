/* Généré par tools/copies.py depuis sbc1_g1.c (overlay SBC1 -> FREE) : même code, adresses de l'overlay
 * remplacées par leurs équivalentes. Ne pas modifier : corriger l'original et refaire la copie. */
/* Overlay de la course (FREE.BIN) : grosses fonctions : affichage récursif des objets du décor, pas du rider (glisse
 * sur les rails, déplacement ordinaire et collisions), saut simulé des adversaires, préparation d'un rider.
 * Non faite : 0x8005C1C8 (boucle principale de la course, attend la synchronisation de l'affichage à chaque image). */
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
#define FREE_DRAW_SCENE_OBJ 0x8005E0A8u   /* affiche un objet du décor et ses voisins (5 arguments sur la pile) */
#define FREE_DRAW_FX        0x8005E9B0u   /* effets de FREE_FX_TABLE qui correspondent à (type, numéro) */
#define FREE_SAME_SIDE      0x8005EC28u   /* -1 si deux points sont du même côté d'un plan */
#define FREE_SORT_OBJ_NEAR  0x8008FA04u   /* tri d'un objet proche de la caméra (objet, ot, décalage, scratch) */

/* ---- variables ---- */
#define FREE_OT_SHIFT       0x8009818Cu   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */
#define FREE_SCRATCH_IDX    0x80098190u   /* s32 : indice d'un mot du scratchpad passé au tri des objets */
#define FREE_VIEW_POINT     0x8009E218u   /* vue de la caméra passée à GS_SET_VIEW (objets proches) */
#define FREE_VIEW_POINT_FAR 0x8009E220u   /* vue pour les objets lointains */
#define FREE_PLACED_N       0x800A2CB0u   /* s32 : nombre d'objets affichés dans l'image */
#define FREE_PLACED         0x800A2CB4u   /* u32 : 20 numéros d'objets affichés (-1 : libre) */
#define FREE_PLACING        0x800A2D18u   /* s32 : décor en cours d'affichage (-1 : objets fixes) */
#define FREE_COURSE_OBJS    0x800A3D78u   /* u32 : table des objets du décor (56 octets, voir plus bas) */
#define FREE_COURSE         0x800A3FECu   /* u32 : description de la course (+20 s16 numéro de piste) */
#define FOG_ON              0x800A4190u   /* s32 : brouillard (décor 6) */

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */
#define SCRATCHPAD 0x1F800000u

static s32 course_track(void) { return rds16(rd32(FREE_COURSE) + 20); }

/* ================================================================== affichage du décor */

/* Objet du décor (FREE_COURSE_OBJS, 56 octets) : +12 3 x s16 numéros des objets voisins (-1 : aucun), +32 GsDOBJ2 *
 * du décor lui-même, +36..+52 cinq GsDOBJ2 * de couches supplémentaires (0 : aucune). Le repère (GsCOORDINATE2)
 * de l'objet de +32 porte la translation en +24..+32. */

/* tri d'une couche : l'attribut est posé, la table d'ordre avancée de skip octets le temps du tri ; les objets
 * proches de la caméra (near) passent par le tri particulier de l'overlay, sauf la première couche */
static void sort_layer(u32 obj, u32 attr, u32 ot, u32 skip, s32 shift, s32 near, int always_gs) {
    u32 scratch = SCRATCHPAD + rd32(FREE_SCRATCH_IDX) * 4;
    if (obj == 0) return;
    wr32(obj, attr);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + skip);
    if (always_gs || near == 0) CALL4(GS_SORT_OBJECT4J, obj, ot, (u32)shift, scratch);
    else CALL4(FREE_SORT_OBJ_NEAR, obj, ot, (u32)shift, scratch);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - skip);
}

/* translation du repère de l'objet e décalée de -off (sign = -1) ou +off (sign = 1) */
static void shift_coord(u32 e, u32 off, s32 sign) {
    for (int k = 0; k < 3; k++) {
        u32 coord = rd32(rd32(e + 32) + 4);
        wr32(coord + 24 + 4 * k, rd32(coord + 24 + 4 * k) + (u32)sign * rd32(off + 4 * k));
    }
}

/* 0x8005E0A8 : affiche l'objet du décor id (s'il ne l'est pas déjà dans cette image), puis ses voisins jusqu'à la
 * profondeur max_depth. off : décalage de la piste (soustrait de la translation le temps de l'affichage) ; view :
 * caméra (+12 position, +24 cible, +40 rotation présente, +88 sa matrice). Au-delà de la profondeur clip_depth, un
 * objet n'est affiché que s'il est du bon côté du plan de la caméra ; jusqu'à la profondeur hl_depth, ses couches
 * prennent l'attribut « en surbrillance » (0x200, 0x400 pour le décor en cours d'affichage). */
static void free_draw_scene_obj(u32 ot, u32 view, u32 off, u32 id, s32 parent, s32 depth, s32 max_depth,
                                s32 clip_depth, s32 hl_depth) {
    SP -= 152;
    u32 ls = SP + 40, vec = SP + 72;                  /* matrice et vecteur sur la pile du jeu */
    u32 e = rd32(FREE_COURSE_OBJS) + id * 56;
    s32 track = course_track();
    s32 shift = 3;

    /* déjà affiché dans cette image ? */
    s32 i = 0, n = rds32(FREE_PLACED_N);
    if (n > 0)
        for (u32 p = rd32(FREE_PLACED); i < n && rd32(p) != id; i++, p += 4) {}

    if (i == rds32(FREE_PLACED_N) && depth < max_depth) {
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
            visible = CALL3(FREE_SAME_SIDE, 0, rd32(rd32(e + 32) + 4) + 4, vec) != 0;
        }
        if (visible) {
            s32 k = rds32(FREE_PLACED_N);
            u32 placed = rd32(FREE_PLACED);
            wr32(FREE_PLACED_N, (u32)(k + 1));
            wr32(placed + 4 * (u32)k, id);
            if (depth < 2) {
                CALL1(GS_SET_VIEW, FREE_VIEW_POINT);
                shift += rds32(FREE_OT_SHIFT);
            } else {
                CALL1(GS_SET_VIEW, FREE_VIEW_POINT_FAR);
            }
            CALL2(GS_GET_LS, rd32(rd32(e + 32) + 4), ls);
            CALL1(GS_SET_LS_MATRIX, ls);
            u32 attr_a = rds32(FOG_ON) != 0 ? 8 : 0;   /* décor et couche +48 */
            u32 attr_b = attr_a;                       /* autres couches */
            if (!(hl_depth < depth)) {
                attr_a |= id == rd32(FREE_PLACING) ? 0x400 : 0x200;
                attr_b |= 0x200;
            }
            s32 near = depth < 2;
            sort_layer(rd32(e + 36), attr_b, ot, 32, shift, near, 1);
            sort_layer(rd32(e + 40), attr_b, ot, 192, shift, near, 0);
            sort_layer(rd32(e + 44), attr_b, ot, 32, shift, near, 0);
            sort_layer(rd32(e + 48), attr_a, ot, 128, shift, near, 0);
            sort_layer(rd32(e + 52), attr_b, ot, 32, shift, near, 0);
            sort_layer(rd32(e + 32), attr_a, ot, 96, shift, near, 0);
            CALL4(FREE_DRAW_FX, ot, (u32)shift, (u32)track, id);
        }
        shift_coord(e, off, 1);
    }

    /* les voisins, un niveau plus loin (la limite baisse d'un cran quand l'objet a trois voisins) */
    if (depth < max_depth - 1) {
        for (int k = 0; k < 3; k++) {
            s32 child = rds16(e + 12 + 2 * k);
            if (child == parent || child == -1) continue;
            if (rds32(FREE_PLACED_N) >= 20) continue;
            wr32(SP + 16, id);
            wr32(SP + 20, (u32)(depth + 1));
            wr32(SP + 24, (u32)(rds16(e + 16) == -1 ? max_depth : max_depth - 1));
            wr32(SP + 28, (u32)clip_depth);
            wr32(SP + 32, (u32)hl_depth);
            CALL4(FREE_DRAW_SCENE_OBJ, ot, view, off, (u32)child);
        }
    }
    SP += 152;
}
static void free_draw_scene_obj_(void) {
    free_draw_scene_obj(A0, A1, A2, A3, (s32)game_arg(4), (s32)game_arg(5), (s32)game_arg(6), (s32)game_arg(7),
                        (s32)game_arg(8));
}

const GameFn game_free_de_sbc1_g1[] = {
    { 0x8005E0A8, 435, 0xF70A05AC, free_draw_scene_obj_, "free_draw_scene_obj", 0, 51057 },
    { 0 } };
