/* Overlay de la descente libre (FREE.BIN, chargé à 0x8005AEA8 comme SBC1) : physique du rider (pesanteur, vitesse,
 * glisse sur les rails, déplacement, contact du sol, collisions), préparation du rider, figures, caméra,
 * enregistrement de la descente, tri des triangles proches, groupes d'animation.
 *
 * Toutes ces fonctions ont le même code que des fonctions de SBC1 déjà lisibles (sbc1_a.c, sbc1_b.c, sbc1_c.c,
 * sbc1_d.c, sbc1_g1.c, sbc1_g3.c), avec les adresses de FREE et un rider plus grand : 8 octets de plus entre +1960
 * et +2120 (+1960 et en deçà ne bougent pas), donc +2120 de SBC1 devient +2128 ici, +3148 -> +3156,
 * +18640 (poussée) -> +18648, +18656 (vitesse) -> +18664, +18700 (modèle) -> +18708, +18712 (joueur) -> +18720.
 *
 * Rider (FREE) : +40 / +128 / +216 sondes du sol (88 octets : image, précédente, d'avant), +304 seconde sonde,
 * +474 s16 cap, +1752 caméra, +1844 dernier déclencheur, +2128 enregistrement en cours, +2192 13 combinaisons de
 * figures (72 octets), +3128 réglages, +3156 s16 à l'envers, +3164 ralentissement, +3168 compteur d'objets,
 * +3264.. enregistrement de la descente, +18616 dans un passage, +18648.. poussée (3 x s32), +18664.. vitesse
 * (x, y, z), +18680 vitesse horizontale, +18694.. glisse sur rail, +18708 modèle, +18716 s16 / +18718 s8 / +18719 s8
 * réglages du joueur, +18720 données du joueur. */
#include "../game.h"

#define FREE_BANNER_DRAW    0x8007B6D0u   /* free_banner_draw : annonce du départ (free_de_sbc1_c.c) */
#define FREE_DRAW_BANNER    0x8007BE08u   /* free_draw_banner : bannière en deux images (free_d.c) */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define KEYMAP          0x8009E1F4u   /* u16[] : masque de boutons de chaque commande du rider */
#define TRICK_LINKS     0x80098824u   /* 5 x (s16 figure, s16 figure qui peut l'enchaîner) */
#define FREE_TRACK_SEGS     0x800A3D78u   /* pointeur : segments de la piste (56 octets) ; FREE_COURSE_OBJS dans free_a.c */
#define LAND_ON_TRACK   0x8006FC94u
#define GROUND_MARGIN   0x800A2DF8u   /* s32 : marge de hauteur sous le sol */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define FREE_SLIDE_SOUND        0x8007EBF8u   /* son de la glisse, free_c.c */
#define FREE_INIT_CAMERA         0x800603FCu
#define FREE_ATTACH_CAMERA       0x8005FDE0u
#define FREE_MIRROR         0x800987B8u   /* s32 : -1 si la piste est en miroir (passé à plusieurs routines de tri) */
#define FREE_COURSE         0x800A3FECu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define FREE_GROUND_SLOPE   0x80070E4Cu   /* pente du sol dans une direction (sol, angle) */
#define FREE_USE_MODEL      0x8007B628u
#define FREE_ROTATE_VECTOR  0x800949D4u   /* tourne un vecteur s16 (entrée, sortie) par la matrice du rider */
#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) : distance de projection */
#define FREE_RIDER_START    0x80063ED0u
#define FREE_RIDER_PLACE    0x80064254u   /* place le rider sur la piste (rider, piste, sens) */
#define FREE_RIDER_PLACE_AT 0x8006AB88u   /* place le rider à un point donné */
#define FREE_RESET_RIDER    0x800647F4u   /* free_resetRider (rider, à l'envers) */
#define FREE_SEG_START      0x8007FB94u   /* point et cap de départ d'un segment ; renvoie le cap */
#define FREE_SEG_INFO       0x80066DACu
#define FREE_GROUND_HIT     0x800707E4u   /* sol sous un point (sol, &résultat) */
#define FREE_GRAVITY_A      0x8009665Cu   /* s32 : pesanteur en l'air au-delà de 0xA000 de vitesse verticale */
#define FREE_GRAVITY_B      0x80096660u   /* s32 : pesanteur ordinaire */
#define FREE_GRAVITY_C      0x80096664u   /* s32 : pesanteur des états 1 et 2 */
/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)
#define FREE_RAIL_FIND      0x8006DF58u   /* cherche un point du rail près du rider (rider, rail, pos, numéro, segment) */
#define FREE_RAIL_CATCH     0x800712B8u   /* le rider attrape-t-il le segment de rail a..b ? (a, b, pos, pos) : état */
#define FREE_RAIL_SLIDE     0x80071514u   /* avance sur le rail a..b (a, b, ancienne pos, pos, vitesse) : cap */
#define FREE_GROUND_PROBE   0x800706F0u   /* hauteur du sol sous pos dans le segment seg ou ses voisins */
#define FREE_COLLIDE        0x80071964u   /* collisions du déplacement du rider (rider, ancienne pos, pos, sol) */
#define FREE_COLLIDE_SPECIAL 0x80071EA4u  /* bords spéciaux franchis par le déplacement (rider, ancienne pos, pos) */
#define FREE_RIDER_MOVE     0x8006E068u   /* déplacement ordinaire du rider (rider, ralentissement +3164) */
#define FREE_COLLISION_CLEAR 0x80072CECu  /* vide la liste des faces déjà touchées */
#define SPECIAL_NLISTS      0x800A2DFCu   /* s32 : nombre de rails de la piste (0..2) */
#define SPECIAL_LISTS       0x800A2E00u   /* 2 pointeurs : points des rails (20 octets) */
#define SPECIAL_COUNTS      0x800A2E08u   /* 2 x s32 : nombre de points de chaque rail */
#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define FREE_GROUND_HEIGHT  0x8006ED88u   /* free_groundHeight(pos, seg, sonde, sub) */
#define FREE_GROUND_CONTACT 0x8007106Cu   /* contact du rider avec le sol (rider, sonde précédente, sonde) */
#define FREE_COL_WALL       0x80073474u   /* choc contre un bord (rider, déplacement, bord, type) */
#define WALL_PROBE_OFS      0x80098990u   /* 2 x s16 : décalage (x, z) des points testés contre les bords */
#define LOAD_IMAGE    0x80029B7Cu   /* LoadImage(rect, pixels) */
#define FREE_SLOT_CLEAR      0x80075AF8u
#define COL_VERTS       0x800A2E10u   /* u32 : sommets (8 octets chacun) */
#define COL_FACES       0x800A2E14u   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_TIMER       0x800A2E20u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST        0x800A2E24u   /* s32 : plus grande distance trouvée */
#define COL_SEEN_N      0x800A2E34u   /* s32 : nombre de faces déjà traitées cette image */
#define COL_SEEN        0x800A2E38u   /* s32[64] : faces déjà traitées (-1 : libre) */
#define PLAYER_AUX_CUR  0x800A3D70u   /* u32 : entrée de PLAYER_AUX du joueur en cours */
#define CLUT_SAVE       0x800A3318u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */
#define BZERO           0x80044D00u   /* bzero(p, n) */
#define REC_SIZE        15348u        /* enregistrement de la descente (dans le joueur, en +3268) */
#define ROT_MATRIX_X    0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y    0x80020BACu   /* RotMatrixY(angle, m) */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets, exe) : matrice unité */
#define FREE_FIND_SEGMENT   0x80070604u   /* free_findSegment(o) */
#define FREE_ANIM_SET 0x80066B6Cu   /* free_anim_set(m, n, mode, upto), free_b.c */
#define FREE_CAMERA_PUSH    0x80060820u   /* free_camera_push(cam, pos) */
#define FREE_RIDER_MATRIX   0x80094AFCu
#define FREE_APPLY_GRAVITY   0x80061F34u
#define FREE_RIDER_STEP_RAIL   0x8006D66Cu
#define FREE_PARTICLES_EMIT 0x8007AC78u
#define FREE_DIST2D     0x800939DCu   /* free_dist2d(dx, dz) : longueur arrondie du vecteur */
#define FREE_SEGMENT_CROSS 0x80072E80u
#define FREE_COL_TRIGGER   0x800725C0u /* passage sur une face « point » (rider, pos, ancienne pos, point) */
#define FREE_COL_WALL2     0x80073DE8u /* choc contre un bord des types 6 et 76 */
#define SET_POLY_GT3      0x80028E7Cu   /* libgpu SetPolyGT3(p) */
#define SET_POLY_GT4      0x80028ECCu   /* libgpu SetPolyGT4(p) */
#define CLIP_TRIANGLE_GT  0x80023840u   /* même découpe avec UV et couleurs (v0..v2, uv0..uv2, rgb0..rgb2, tableau) ;
                                         * sommets rendus : +0 xyz, +16 z écran, +24 xy, +28 couleur, +32 UV */
#define TMD_DIV_GT3       0x80024B18u   /* triangles GT3 éclairés subdivisés (mêmes arguments + face de subdivision) */
#define SUBDIV_GT3_TOP    0x80025190u   /* subdiv_gt3_top(p, face) : subdivision récursive (range ra en RAM) */
#define FREE_POINTS_CLOSE 0x80090550u   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
#define GS_DIV          0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */
#define SCREEN_W        0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H        0x80059158u   /* s32 : hauteur */
#define VIEW_CLIP       0x800A3DB0u   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */
#define FREE_NEAR_Z     0x800A3D7Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée
                                       * (VIEW_ARG0 : 1er argument de free_set_view) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCT  0x4B18043Fu      /* éclairage de 3 normales */
#define FREE_ANIM_COMMAND   0x80095614u   /* free_anim_command : une commande d'animation */
#define FREE_ANIM_UNDO      0x80096090u   /* défait une commande d'animation (retire les objets) */

/* 0x80066DA4 : fonction vide */
static void free_nop(void) { }

/* trace une bannière (fonction draw) dans l'entrée 3 de la table d'ordre de l'écran courant, aux primitives libres */
static void sort_banner(u32 draw, u32 screen, u32 a, u32 b) {
    wr32(GS_PACKET_P, CALL4(draw, rd32(screen + 4) + 12, rd32(GS_PACKET_P), a, b));
}

/* 0x800647F4 : remet à zéro l'état d'un rider (début de course) ; flag : orientation de départ */
static void free_resetRider(u32 r, u32 flag) {
    wr16(r + 472, 0);
    wr16(r + 474, flag ? 2048 : 0);
    wr32(r + 18688, 460);
    wr16(r + 1888, 15);
    wr16(r + 476, 0);
    wr16(r + 3248, 0); wr16(r + 3250, 0); wr16(r + 3252, 0);
    static const u16 zw[] = { 18648, 18652, 18656, 18664, 18668, 18672, 18680, 18684, 480, 1956, 1960,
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
    for (int o = 18692; o <= 18704; o += 2) wr16(r + o, 0);
    wr8(r + 18706, 0); wr8(r + 18707, 0);
}
/* 0x8006CBB4 : annonce du départ ; 0x8006CCD4 : bannière en deux images */
static void free_sort_start_banner_(void) { SP -= 24; sort_banner(FREE_BANNER_DRAW, A0, A1, A2); SP += 24; }
static void free_sort_banner_(void)       { SP -= 24; sort_banner(FREE_DRAW_BANNER, A0, A1, A2); SP += 24; }
static void free_resetRider_(void)        { free_resetRider(A0, A1); }

/* 0x8006B344 : suit les 13 combinaisons de boutons des figures (chacune : +0 u8 attente, +1 u8 attente maximale,
 * +2 u8 étape, +3 u8 nombre d'étapes, +4 s16 état (-1 : faite), +6 s16 figure, +8 u32 boutons de chaque étape) ;
 * renvoie la figure faite (ou tenue), 0 sinon. Une figure faite efface les combinaisons en cours, sauf celles qui
 * peuvent l'enchaîner (TRICK_LINKS). */
static u32 free_readTrickCombos(u32 r) {
    u32 held = rd32(r + 40), prev = rd32(r + 128);
    SP -= 16;
    u32 keep = SP;                                  /* 4 figures gardées, sur la pile du jeu comme l'origine */
    for (int k = 3; k >= 0; k--) wr32(keep + 4 * k, (u32)-1);
    u32 found = 0;
    int purge = rds16(r + 62) == 0;
    if (!purge) {
        u32 pressed = (held ^ prev) & held;
        for (int c = 0; c < 13; c++) {
            u32 e = r + 2192 + 72 * c;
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
            u32 e = r + 2192 + 72 * c;
            s32 id = rds16(e + 6);
            int k = 0;
            while (k < 4 && id != rds32(keep + 4 * k)) k++;
            if (k >= 4) { wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0); }
        }
    }
    SP += 16;
    return found;
}
static void free_readTrickCombos_(void) { V0 = free_readTrickCombos(A0); }

/* ------------------------------------------------------------------ piste : segments et hauteur du sol
 * Segments de la piste : FREE_TRACK_SEGS, 56 octets chacun : +0/+4/+8 origine x/y/z, +12/+14/+16 s16 segments voisins
 * (-1 : aucun), +32 et +44 pointeurs vers des sous-découpages (+8 : table).
 * Sonde (p) : +4..+16 position cherchée, +20 s16 segment trouvé (-1 : aucun), +22 s16, +28 triangle du sol (4 coins
 * de 8 octets : x, y, z s16, le 4e = le 1er), +60 normale du plan (nx, ny, nz), +76 hauteur trouvée, +84 s16. */

/* 0x8007106C : contact du rider r avec le sol (sonde du rider en +304, à la position de la sonde ext) ; renvoie -1
 * si le rider touche le sol (vitesse +18664..+18672 annulée) ou le résultat de LAND_ON_TRACK */
static u32 free_groundContact(u32 r, u32 cur, u32 ext) {
    u32 pos = ext + 4, p = r + 304;
    s32 seg = rds16(cur + 20);
    s32 state = rds32(cur + 80);
    s32 lift = rds32(r + 18688);
    u32 result = 0;
    wr32(ext + 80, 0);
    wr32(r + 312, 2048);
    wr16(r + 324, 0xFFFF);
    wr16(r + 326, 2);
    s32 margin = rds32(GROUND_MARGIN);
    u32 s = rd32(FREE_TRACK_SEGS) + 56 * seg;
    wr32(r + 304, 0); wr32(r + 308, 0); wr32(r + 316, 0); wr32(r + 380, 0);
    wr32(r + 328, 0); wr32(r + 388, 0); wr32(r + 384, 0);
    s32 h = (s32)CALL4(FREE_GROUND_HEIGHT, pos, (u32)seg, p, 1);
    if (rds16(r + 324) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * k);
            if (nb < 0) continue;
            h = (s32)CALL4(FREE_GROUND_HEIGHT, pos, (u32)nb, p, 1);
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
                wr32(r + 18664, 0); wr32(r + 18668, 0); wr32(r + 18672, 0);
            }
        }
    } else flag = -2;
    wr32(ext + 80, (u32)flag);
    return result;
}
static void free_groundContact_(void)   { SP -= 96; V0 = free_groundContact(A0, A1, A2); SP += 96; }


static s32 course_track(void) { return rds16(rd32(FREE_COURSE) + 20); }

/* 0x8005ED54 : vide la liste des objets d'un décor (attribut de chaque objet, compteurs +392 et +3168) */
static void free_reset_objects(u32 o) {
    u32 obj = rd32(o + 484);
    s32 n = rds32(o + 488);
    wr32(o + 392, 0);
    wr32(o + 3168, 0);
    for (s32 i = 0; i < n; i++, obj += 24) wr32(rd32(obj + 4), 0);
}

/* 0x8005ED94 : son de glisse du rider r à la vitesse a1 : angle de la planche par rapport à la trajectoire, au sol
 * ou non, sorte de neige (forcée à 4 sur certaines pistes) */
static void free_rider_slide_sound(u32 r, u32 a1) {
    SP -= 48;
    s32 hidden = rds16(r + 150) == 0 ? -1 : 0;
    s32 style = rds16(r + 1838);
    u32 extra = rd32(r + 1828);
    u32 ang = CALL2(RATAN2, 0u - rd32(r + 18664), 0u - rd32(r + 18672)) - (u32)(s32)rds16(r + 474);
    s32 rel = (s32)(ang << 20) >> 20;                 /* angle sur 12 bits signés */
    s32 track = course_track();
    if ((track == 3 || track == 5 || track == 9) && rds32(r + 328) == -1 && hidden == -1) style = 4;
    if ((u32)rd16(rd32(r + 1752)) - 3 < 2) hidden = 0;
    wr32(SP + 16, extra);
    CALL4(FREE_SLIDE_SOUND, a1, (u32)(s32)(s16)rel, (u32)hidden, (u32)style);
    SP += 48;
}

/* 0x800622FC : limite la vitesse horizontale du rider (+18664 x, +18672 z) : plafond +1788 (moitié si a2, réduit
 * en pourcentage si +3164 < 0), freinage selon l'état +1844 ; a1 : ralentir toujours */
static void free_limit_speed(u32 r, s32 a1, s32 a2, s32 a3) {
    s32 lim = rds32(r + 1788);
    s32 pct = rds16(rd32(r + 3128) + 14);
    s32 sign = rds32(r + 3164);
    s32 braking = rds32(r + 1848);
    u32 state = rd32(r + 1844);
    s32 brake = 117;
    if (a2 != 0) lim >>= 1;
    else if (sign < 0 && a1 == 0) lim = (s32)((u32)lim * (u32)pct) / 100;
    s32 vx = rds32(r + 18664) >> 6, vz = rds32(r + 18672) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
    if (braking != 0) {
        if (state == 3 || state == 4) {
            lim = 0;
            brake = (s32)((u32)rds32(r + 18684) * (a3 ? 4u : 1u)) / 100;
        } else if (state == 1 || state == 2 || speed >= 14723) {
            lim = 0;
            brake = rds32(r + 18684) / 100;
        }
    }
    if (speed < lim && a1 == 0) return;
    s32 target = lim;
    if ((s32)((u32)speed - (u32)lim) >= 1473) {
        wr32(r + 18648, 0); wr32(r + 18656, 0);
        target = a2 ? speed - brake * 8 : speed - brake;
    } else if (a1 != 0) target = speed - 441;
    s32 s = speed >> 6;
    target >>= 6;
    if (s <= 0 || target <= 0) return;
    s32 nx = (s32)((u32)rds32(r + 18664) * (u32)target) / s;
    s32 nz = (s32)((u32)rds32(r + 18672) * (u32)target) / s;
    wr32(r + 18664, (u32)nx);
    wr32(r + 18672, (u32)nz);
}

/* 0x8006256C : tourne la vitesse du rider vers son cap (+474) d'au plus max_turn ; la vitesse perd une part
 * (angle/div)/1024 ; renvoie -1 s'il va vers l'avant (écart < 90°), 0 sinon */
static u32 free_steer_velocity(u32 r, s32 max_turn, s32 div) {
    s32 vx = rds32(r + 18664), vz = rds32(r + 18672);
    s16 heading = (s16)rd16(r + 474);
    u32 sq = (u32)(vx >> 6) * (u32)(vx >> 6) + (u32)(vz >> 6) * (u32)(vz >> 6);
    s32 speed = (s32)CALL1(SQUARE_ROOT12, sq);
    s32 dir = (s32)CALL2(RATAN2, 0u - (u32)vx, 0u - (u32)vz);
    s32 rel = (s32)((u32)(dir - heading) << 20) >> 20;
    s32 a = rel < 0 ? -rel : rel;
    s32 fold = a <= 1024 ? a : 2048 - a;              /* écart à l'axe du cap (avant ou arrière) */
    s32 q = div ? fold / div : 0;                     /* (div nul : break 7 dans le jeu, jamais vu) */
    s32 k = (s32)((u32)speed * (u32)(1024 - q)) >> 10;
    s32 ang;
    if (max_turn < fold) {
        s32 d = rel >= 0 ? max_turn : -max_turn;
        ang = a < 1024 ? dir - d : dir + d;
    } else ang = a < 1024 ? heading : (s32)((u32)(heading - 2048) << 20) >> 20;
    s32 s = (s32)CALL1(RSIN, (u32)ang);
    s32 nx = (s32)(0u - (u32)k * (u32)s);
    s32 c = (s32)CALL1(RCOS, (u32)ang);
    s32 nz = (s32)(0u - (u32)k * (u32)c);
    wr32(r + 18664, (u32)(nx >> 12));
    wr32(r + 18672, (u32)(nz >> 12));
    return a < 1024 ? (u32)-1 : 0;
}

/* 0x80062720 : pente moyenne du sol sous le rider (moyenne glissante sur 16 images, tableaux +136 et +200 de sa
 * caméra) : renvoie (pente avant << 16) | pente de côté, chacune / 16 */
static u32 free_slope_average(u32 r) {
    s32 n = rds32(r + 3264) % 16;
    u32 ground = rd32(r + 328) == 0 ? r + 40 : r + 304;
    s32 head = (s32)((u32)rds16(r + 474) << 20) >> 20;
    u32 cam = rd32(r + 1752);
    u32 fwd = cam + 136, side = cam + 200;
    s32 a = (s16)CALL2(FREE_GROUND_SLOPE, ground, (u32)head);
    s32 b = (s16)CALL2(FREE_GROUND_SLOPE, ground, (u32)((s32)((u32)(head - 1024) << 20) >> 20));
    if (rds16(ground + 22) == 0) { wr32(fwd + 4 * n, (u32)a); wr32(side + 4 * n, (u32)b); }
    else wr32(side + 4 * n, 0);
    u32 sf = 0, ss = 0;
    for (int k = 0; k < 16; k++) { sf += rd32(fwd + 4 * k); ss += rd32(side + 4 * k); }
    s32 mf = (s32)sf / 16;
    s32 ms = (s32)((ss + ((s32)ss < 0 ? 15 : 0)) << 16) >> 20;
    return (u32)((s32)((u32)mf << 20) >> 4) | ((u32)ms & 0xffff);
}

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x800628EC (et sa copie exacte 0x80062A90) : petite poussée du rider (+18648.. : 3 x s32) dans une des 4
 * directions de son repère */
static void free_rider_nudge(u32 r, s32 dir) {
    s32 f = rds16(r + 3156) ? 0x64000 : -0x64000;
    s32 x = 0, z = 0;
    switch (dir) {
    case 0: z = div10000(f); break;
    case 1: z = div10000(-f); break;
    case 2: x = div10000(-f); break;
    case 3: x = div10000(f); break;
    }
    SP -= 32;
    u32 v = SP + 16;
    wr16(v, (u16)x); wr16(v + 2, 0); wr16(v + 4, (u16)z);
    CALL4(FREE_ROTATE_VECTOR, v, v, (u32)f, (u32)x);
    for (int i = 0; i < 3; i++) wr32(r + 18648 + 4 * i, rd32(r + 18648 + 4 * i) + 10000u * (u32)(s32)rds16(v + 2 * i));
    SP += 32;
}

/* 0x80060588 : change le mode de la caméra du rider r (0 à 6 : distance de projection, recul, hauteur…) ; la
 * projection n'est reposée que si +18718 < 1 */
static void free_set_camera_mode(u32 r, u32 mode) {
    u32 c = rd32(r + 1752);
    u32 proj = rds8(r + 18718) < 1 ? (u32)-1 : 0;
    if (mode >= 7) return;
    static const struct { s16 id, h, back, up; s32 v20, v32; } m[7] = {
        { 0, 150, 350, 200, 512, 0 },   { 1, 150, 250, 250, 0, -512 }, { 2, 150, 350, 200, 512, 0 },
        { 3, 150, 350, 200, 512, 0 },   { 0, 150, 350, 200, 512, 0 },  { 5, 600, 350, 200, 0, 0 },
        { 6, 250, 350, 200, 1024, 0 } };
    wr16(c, (u16)m[mode].id);
    wr16(c + 10, (u16)m[mode].h);
    wr16(c + 132, (u16)m[mode].back);
    wr16(c + 134, (u16)m[mode].up);
    if (mode == 5) {                                  /* vue fixe : position tirée du rider */
        wr32(c + 12, rd32(r + 4));
        wr32(c + 16, (u32)((s32)(rd32(r + 8) + rd32(r + 48)) >> 1));
        wr32(c + 20, rd32(r + 12));
        wr32(c + 40, 0);
    } else {
        wr32(c + 12, 0); wr32(c + 16, 0); wr32(c + 20, (u32)m[mode].v20);
        wr32(c + 40, c + 52);
    }
    wr32(c + 24, 0); wr32(c + 28, 0); wr32(c + 32, (u32)m[mode].v32); wr32(c + 36, 0);
    if (proj == (u32)-1) CALL3(GS_SET_PROJECTION, rd16(c + 10), mode, proj);   /* A1, A2 comme dans le jeu */
    if (mode == 2 || mode == 5) { wr16(c + 44, 0); wr16(c + 46, 0); wr16(c + 48, 0); }
    if (mode == 4) wr16(c, 4);                        /* posé à 0 puis 4 après la projection */
}

/* 0x80061F34 : pesanteur du rider (ajoutée à +18648..+18656) ; au sol, ramenée le long de la pente (sol sous le
 * point suivant) ; réduite à 3/10 à l'horizontale si +3164 > 0 */
static void free_apply_gravity(u32 r) {
    s32 slow = rds32(r + 3164);
    s32 st = rds16(r + 150);
    u32 ground = rd32(r + 328);
    SP -= 240;
    u32 g = SP + 208;                                 /* vecteur de pesanteur (3 mots) */
    wr32(g, 0); wr32(g + 8, 0);
    if (st > 0 && st < 3) wr32(g + 4, rd32(FREE_GRAVITY_C));
    else wr32(g + 4, rd32(rds32(r + 18668) > 0xA000 ? FREE_GRAVITY_A : FREE_GRAVITY_B));
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)div10000((s32)(rd32(g + 4 * i) << 4)));
    if (st == 0) {                                    /* au sol */
        u32 a = SP + 32, b = SP + 120;                /* copies du sol (88 octets) */
        u32 src = ground == 0 ? r + 128 : r + 304;
        for (int i = 0; i < 22; i++) wr32(a + 4 * i, rd32(src + 4 * i));
        for (int i = 0; i < 22; i++) wr32(b + 4 * i, rd32(a + 4 * i));
        for (int i = 0; i < 3; i++) wr32(b + 4 + 4 * i, rd32(b + 4 + 4 * i) + rd32(g + 4 * i));
        if ((s32)(rd32(SP + 108) - rd32(b + 8)) < 0) {
            CALL2(FREE_GROUND_HIT, b, SP + 16);
            for (int i = 0; i < 3; i++) wr32(g + 4 * i, rd32(SP + 16 + 4 * i) - rd32(a + 4 + 4 * i));
        }
    }
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)((s32)(rd32(g + 4 * i) * 10000) >> 4));
    if (slow > 0) {
        wr32(g, (u32)((s32)(rd32(g) * 3) / 10));
        wr32(g + 8, (u32)((s32)(rd32(g + 8) * 3) / 10));
    }
    for (int i = 0; i < 3; i++) wr32(r + 18648 + 4 * i, rd32(r + 18648 + 4 * i) + rd32(g + 4 * i));
    SP += 240;
}

/* 0x8005F9C8 : prépare le rider r à partir des données du joueur d (+0 s16 segment de départ) : caméra, modèle,
 * position de départ (start = -1 : au début du segment, vitesse dans l'axe), sol (place = -1 : remis à plat) */
static void free_init_rider(u32 r, u32 d, s32 place, s32 start) {
    s32 seg = rds16(d);
    u32 cam = rd32(r + 1752);
    u32 objs = rd32(FREE_TRACK_SEGS);
    SP -= 96;                                         /* même cadre que le jeu (pile lue par les appelées) */
    wr32(r + 18720, d);
    wr32(r + 3128, rd32(d + 84));
    wr16(r + 18716, rd16(d + 88));
    wr8(r + 18718, rd8(d + 90));
    s32 heading = rds16(r + 3156) != 0 ? 2048 : 0;
    wr8(r + 18719, rd8(d + 91));
    u32 segp = objs + (u32)seg * 56;
    wr32(r + 1824, 0); wr32(r + 1828, 0); wr16(r + 1836, 0);
    wr32(r + 1756, rd32(d + 4));
    wr16(r + 1838, (u16)CALL2(FREE_SEG_INFO, r + 1756, 0));
    CALL1(FREE_RIDER_START, r);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(FREE_INIT_CAMERA, cam, 0, 0, 0);
    wr16(cam + 6, 0); wr16(cam + 8, (u16)-1); wr16(cam + 2, 0); wr16(cam + 4, 0);
    wr32(cam + 420, (u32)seg); wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    CALL3(FREE_ATTACH_CAMERA, r + 484, d, r + 3168);
    wr32(r + 1732, 1);
    u32 p = SP + 24, v = SP + 40;                     /* point de départ, vitesse (4 mots, le dernier jamais écrit) */
    u32 spd = 0;
    if (start == -1) {
        s32 next = -1;
        for (int k = 0; k < 3; k++) { s32 id = rds16(segp + 12 + 2 * k); if (id > next) next = id; }
        wr32(SP + 16, (u32)(s32)rds16(FREE_MIRROR));
        heading = (s16)CALL4(FREE_SEG_START, rd8(d + 3), (u32)seg, (u32)(s32)(s16)next, p);
        wr32(p, rd32(p) - rd32(segp));
        wr32(p + 4, 0);
        wr32(p + 8, rd32(p + 8) - rd32(segp + 8));
        spd = rd32(r + 1756 + 32);
        s32 k = -((s32)spd >> 6);
        wr32(v, (u32)k * (u32)((s32)CALL1(RSIN, (u32)heading) >> 6));
        wr32(v + 4, 0);
        wr32(v + 8, (u32)k * (u32)((s32)CALL1(RCOS, (u32)heading) >> 6));
        if (rds16(r + 62) == 0) wr32(v + 4, rd32(r + 18668));
        if (rds16(r + 3156) != 0) heading = (s32)((u32)(heading + 2048) << 20) >> 20;
    } else {
        wr32(p, 0); wr32(p + 4, 0); wr32(p + 8, 0);
        for (int i = 0; i < 4; i++) wr32(v + 4 * i, rd32(p + 4 * i));
    }
    if (place == -1) {
        CALL1(FREE_USE_MODEL, rd32(r + 18708));
        wr32(r + 312, 2048); wr16(r + 324, (u16)-1); wr32(r + 304, 0); wr32(r + 308, 0); wr32(r + 316, 0);
        wr16(r + 326, 2); wr32(r + 380, 0); wr32(r + 328, 0); wr32(r + 388, 0); wr32(r + 384, 0);
        for (int k = 0; k < 3; k++) {                 /* trois sols (88 octets) remis à plat */
            u32 o = r + 88 * k;
            wr32(o + 40, 0); wr32(o + 44, 0); wr32(o + 48, 2048); wr32(o + 52, 0);
            wr16(o + 60, (u16)-1); wr16(o + 62, 2);
            wr32(o + 116, 0); wr32(o + 64, 0); wr32(o + 124, 0); wr32(o + 120, 0);
        }
        if (rds16(d + 100) < 0) {
            wr32(SP + 16, (u32)(s32)rds16(p + 8));
            CALL4(FREE_RIDER_PLACE_AT, r, (u32)(s32)rds16(d), (u32)(s32)rds16(p), (u32)(s32)rds16(p + 4));
            for (int i = 0; i < 22; i++) wr32(r + 128 + 4 * i, rd32(r + 40 + 4 * i));
        } else {
            s16 n = (s16)rd16(rd32(r + 18720) + 88);
            CALL3(FREE_RIDER_PLACE, r, (u32)course_track(), n % 2 == 0 ? 1 : (u32)-1);
        }
    }
    CALL2(FREE_RESET_RIDER, r, (u32)(s32)rds16(r + 3156));
    wr16(r + 474, (u16)heading);
    wr32(r + 18680, spd);
    for (int i = 0; i < 4; i++) wr32(r + 18664 + 4 * i, rd32(v + 4 * i));
    SP += 96;
}
static void free_reset_objects_(void)     { free_reset_objects(A0); }
static void free_rider_slide_sound_(void)  { free_rider_slide_sound(A0, A1); }
static void free_limit_speed_(void) { FRAME(56, free_limit_speed(A0, (s32)A1, (s32)A2, (s32)A3)); }
static void free_steer_velocity_(void) { FRAME(56, V0 = free_steer_velocity(A0, (s32)A1, (s32)A2)); }
static void free_slope_average_(void) { FRAME(48, V0 = free_slope_average(A0)); }
static void free_rider_nudge_(void)       { free_rider_nudge(A0, (s32)A1); }
static void free_set_camera_mode_(void) { FRAME(24, free_set_camera_mode(A0, A1)); }
static void free_apply_gravity_(void)     { free_apply_gravity(A0); }
static void free_init_rider_(void)        { free_init_rider(A0, A1, (s32)A2, (s32)A3); }


/* ================================================================== glisse du rider sur les rails */

/* Les « éléments particuliers » de la piste (SPECIAL_LISTS, posés par free_setupCourseSpecials) sont des rails :
 * listes de points de 20 octets (+0 s32 segment, +4 x, +8 y, +12 z). Rider : +18694 s16 état de glisse (0 : non,
 * 1 ou 2 : sur le rail, 3 : sortie), +18706 s8 rail, +18707 s8 point courant, +18698 s16 cap du rail, +18700 s16
 * équilibre, +18702 s16 côté de sortie, +18714 s16 bouton qui a lancé la glisse. Sonde du sol : +40 (88 octets :
 * +0 boutons, +4 position, +20 s16 segment, +22 s16 drapeau d'envol, +76 hauteur du sol, +80 contact), copie de
 * l'image précédente en +128, seconde sonde en +304. */

static s32 angle12(u32 a) { return (s32)(a << 20) >> 20; }        /* angle ramené à 12 bits signés */
static s32 iabs(s32 v) { return v < 0 ? -v : v; }
/* écart d'angle replié sur un demi-tour (0..1024 et symétrique) */
static s32 fold_half(s32 d) { return d < 1025 ? d : 2048 - d; }

/* point courant du rail du rider : a = ce point, b = le suivant (vecteurs x, y, z) ; renvoie le cap a -> b */
static u32 rail_points(u32 r, u32 *a, u32 *b) {
    s32 l = rds8(r + 18706), i = rds8(r + 18707);
    u32 list = rd32(SPECIAL_LISTS + 4 * l);
    u32 pa = list + 20 * i, pb = list + 20 * i + 20;
    *a = pa + 4; *b = pb + 4;
    return CALL2(RATAN2, rd32(pb + 4) - rd32(pa + 4), rd32(pb + 12) - rd32(pa + 12));
}

/* 0x8006D66C : pas du rider : glisse sur un rail (accrochage, équilibre, avance, sortie) ou déplacement ordinaire,
 * puis mise à jour de son segment de piste (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) */
static void free_rider_step_rail(u32 r) {
    SP -= 120;
    u32 spd = rd32(r + 18680);
    s32 state = rds16(r + 18694);
    s32 braking = rds32(r + 1848);
    s32 lean = rds16(r + 1856);
    s32 heading = (s32)CALL2(RATAN2, rd32(r + 18664), rd32(r + 18672));
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 held = rd32(probe), held_prev = rd32(prev);
    u32 pa = 0, pb = 0;
    s32 rail_ang = 0, side = 0;
    CALL0(FREE_COLLISION_CLEAR);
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
            s32 v = (s32)CALL4(FREE_RAIL_FIND, r, list, prev + 4, (u32)l);
            if (v >= 0) { wr8(r + 18706, (u8)l); wr8(r + 18707, (u8)v); break; }
        }
        if (l < rds32(SPECIAL_NLISTS)) {
            rail_ang = (s32)rail_points(r, &pa, &pb);
            s32 d = angle12((u32)rail_ang - (u32)heading);
            side = d > 0 ? -1 : 1;
            if (iabs(d) < 342) {
                s32 dr = iabs(angle12((u32)rail_ang - (u32)(s32)rds16(r + 474)));
                if (!(fold_half(dr) < 341)) {
                    state = (s32)CALL4(FREE_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                } else if (rds16(r + 18714) == 0) {
                    /* planche dans l'axe du rail : il faut appuyer sur un des deux boutons de glisse */
                    u32 pressed = (held ^ held_prev) & held;
                    if ((pressed & rd16(KEYMAP + 26)) || (pressed & rd16(KEYMAP + 22))) {
                        state = (s32)CALL4(FREE_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                        if (state == 3) {
                            state = (pressed & rd16(KEYMAP + 26)) ? 1 : 2;
                            wr16(r + 18714, (u16)state);
                        }
                    }
                }
                if (state != 0) { wr16(r + 18704, 0); wr16(r + 18700, (u16)side); }
            }
        }
    }

    if (state == 0) {
        CALL2(FREE_RIDER_MOVE, r, rd32(r + 3164));
    } else {
        /* seconde sonde remise à zéro */
        wr32(probe + 80, 0);
        wr32(probe2 + 8, 2048); wr16(probe2 + 20, 0xFFFF); wr16(probe2 + 22, 2);
        wr32(probe2 + 0, 0); wr32(probe2 + 4, 0); wr32(probe2 + 12, 0); wr32(probe2 + 76, 0);
        wr32(probe2 + 24, 0); wr32(probe2 + 84, 0); wr32(probe2 + 80, 0);
        if (state == 3) {
            /* équilibre : il dérive de lui-même, les commandes gauche / droite le corrigent */
            s32 bal = rds16(r + 18700), d = bal / 32;
            if (bal != 0) d += bal < 0 ? -2 : 2;
            u32 kl = rd16(KEYMAP + 4), kr = rd16(KEYMAP + 6);
            if (held & kl) d = bal >= 0 ? -1 : d - 1;
            else if (held & kr) d = bal <= 0 ? 1 : d + 1;
            else if (d == 0) d = (held_prev & kl) ? -1 : (held_prev & kr) ? 1 : 0;
            wr16(r + 18700, (u16)(bal + d));
        }
        wr16(r + 18698, (u16)rail_ang);
        wr32(SP + 16, spd);
        u32 ang = CALL4(FREE_RAIL_SLIDE, pa, pb, probe + 4, probe + 4);
        wr32(r + 18680, spd);
        s32 s6 = (s32)spd >> 6;
        wr32(r + 18664, (u32)s6 * (u32)((s32)CALL1(RSIN, ang) >> 6));
        wr32(r + 18672, (u32)s6 * (u32)((s32)CALL1(RCOS, ang) >> 6));
        CALL4(FREE_GROUND_PROBE, probe + 4, (u32)(s32)rds16(probe + 20), probe, 0);
        s32 seg = rds16(probe + 20);
        if (seg >= 0) {
            u32 h = CALL4(FREE_GROUND_PROBE, probe + 4, (u32)seg, probe2, 1);
            if (rds16(probe2 + 20) >= 0) {
                /* sol trouvé sous le rail : le rider retombe vers lui s'il était en l'air */
                if (rds16(probe + 22) != 0) {
                    s32 fall = (s32)(rd32(r + 18668) + (u32)(rds32(r + 18652) / 25));
                    wr32(r + 18668, (u32)fall);
                    s32 y = (s32)(rd32(probe + 8) + (u32)((fall >> 4) / 25));
                    wr32(probe + 8, (u32)y);
                    if (!(y < (s32)h)) wr16(probe + 22, 0);
                }
                if (rds16(probe + 22) == 0) { wr32(probe + 8, h); wr32(r + 18668, 0); }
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
                wr32(r + 18668, 0);
            }
            wr32(probe2 + 8, rd32(probe + 8));
            wr16(probe2 + 22, rd16(probe + 22));
            CALL4(FREE_COLLIDE, r, prev + 4, probe + 4, rd32(probe + 76));
            CALL3(FREE_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
        } else {
            /* hors de la piste : on reprend la sonde de l'image précédente */
            wr32(probe2 + 24, 0);
            for (int k = 0; k < 88; k += 4) wr32(probe + k, rd32(prev + k));
        }
        if (rd32(probe + 4) == rd32(pb) && rd32(probe + 12) == rd32(pb + 8)) {
            /* point suivant atteint : segment de rail suivant, ou fin de la glisse au bout */
            s32 i = rds8(r + 18707);
            if (rds16(probe + 22) == 0 && i < rds32(SPECIAL_COUNTS + 4 * rds8(r + 18706)) - 2)
                wr8(r + 18707, (u8)(i + 1));
            else
                state = 0;
        } else if (rds16(probe + 22) == 0) {
            if (state == 3) state = 0;
            s32 d = angle12((u32)rail_ang - (u32)(s32)rds16(r + 474));
            if (d < 0) { d = -d; wr16(r + 18702, 0); }
            else wr16(r + 18702, 0xFFFF);
            if (!(fold_half(d) < 341)) {
                /* planche trop en travers du rail : quart de tour et sortie */
                state = 3;
                wr16(r + 474, (u16)angle12((u32)rail_ang + (rds16(r + 18702) != 0 ? (u32)-1024 : 1024u)));
            }
        }
        wr32(r + 18648, 0); wr32(r + 18652, 0); wr32(r + 18656, 0);
    }

    /* segment de piste du rider */
    wr16(r + 1902, rd16(r + 1904));
    u32 e = rd32(FREE_TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
    wr32(r, e);
    wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
    wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
    if (rd32(probe + 80) == 0) { state = 0; wr16(r + 18698, 0); wr16(r + 18700, 0); }
    wr16(r + 18694, (u16)state);
    wr32(probe, held);
    SP += 120;
}
static void free_rider_step_rail_(void) { free_rider_step_rail(A0); }

/* ================================================================== déplacement ordinaire du rider */


/* copie de la sonde de l'image précédente dans la sonde courante (88 octets) : déplacement annulé */
static void probe_restore(u32 r) { for (int k = 0; k < 88; k += 4) wr32(r + 40 + k, rd32(r + 128 + k)); }

/* collisions du déplacement (ancienne pos -> pos) avec les bords du segment seg (posé un instant comme segment du
 * rider), les deux points décalés de WALL_PROBE_OFS ; renvoie le type du bord heurté (0 : aucun) */
static u32 wall_pass(u32 r, s32 seg, u32 ground) {
    u32 prev = r + 128, probe = r + 40;
    u32 a = SP + 152, b = SP + 168;                  /* deux vecteurs sur la pile du jeu */
    if (rd32(prev + 4) == rd32(probe + 4) && rd32(prev + 12) == rd32(probe + 12)) return 0;   /* pas bougé */
    u32 saved = rd32(r);
    wr32(r, rd32(FREE_TRACK_SEGS) + 56 * (u32)seg);
    u32 hit = 0;
    for (int i = 0; i <= 0; i++) {                    /* une seule paire de décalages dans la table */
        u32 dx = (u32)(s32)rds16(WALL_PROBE_OFS + 4 * i), dz = (u32)(s32)rds16(WALL_PROBE_OFS + 2 + 4 * i);
        for (int k = 0; k < 16; k += 4) wr32(a + k, rd32(prev + 4 + k));
        wr32(a, rd32(a) + dx); wr32(a + 8, rd32(a + 8) + dz);
        for (int k = 0; k < 16; k += 4) wr32(b + k, rd32(probe + 4 + k));
        wr32(b, rd32(b) + dx); wr32(b + 8, rd32(b + 8) + dz);
        hit = CALL4(FREE_COLLIDE, r, a, b, ground);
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

/* 0x8006E068 : déplacement du rider r : vitesse += accélération / 25, pas = vitesse / 400 ; sol sous la nouvelle
 * position, montée trop raide (choc), contact du sol, collisions avec les bords, envol ou atterrissage, puis vitesse
 * recalculée d'après le déplacement réel (même vitesse horizontale). slow > 0 : le rider décolle moins facilement.
 * Renvoie -1 si le déplacement a eu lieu, 0 s'il a été annulé. */
static u32 free_rider_move(u32 r, s32 slow) {
    SP -= 304;
    u32 old = SP + 88, pos = SP + 104, step = SP + 120, step_a = SP + 128, step_b = SP + 136, wall = SP + 144;
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 ret = 0;
    s32 ax = rds32(r + 18648), ay = rds32(r + 18652), az = rds32(r + 18656);
    u32 vx = rd32(r + 18664), vy = rd32(r + 18668), vz = rd32(r + 18672);
    for (int k = 0; k < 16; k += 4) wr32(old + k, rd32(r + 132 + k));
    s32 wallhit = 0;
    u32 ground_old = rd32(r + 204);
    u32 held = rd32(probe);
    wr32(r + 18648, 0); wr32(r + 18652, 0); wr32(r + 18656, 0);
    s32 fly = rds16(r + 62);
    if (rd32(r + 152) == 0)
        ground_old = CALL4(FREE_GROUND_HEIGHT, old, (u32)(s32)rds16(r + 148), prev, 0);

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

    s32 ground = (s32)CALL4(FREE_GROUND_PROBE, pos, (u32)(s32)rds16(r + 148), probe, 0);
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
        CALL2(FREE_GROUND_HIT, probe, pos);
        ground = (s32)CALL4(FREE_GROUND_PROBE, pos, (u32)(s32)rds16(probe + 20), probe, 0);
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
                CALL4(FREE_COL_WALL, r, step_b, wall, 2);
                if (rds32(r + 18616) == -1) wr16(r + 18624, 0xFFFF);
            }
        }
    }

    if (wallhit == -2 || CALL3(FREE_GROUND_CONTACT, r, prev, probe) != 0) { probe_restore(r); goto done; }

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
    wr32(r + 18664, nx); wr32(r + 18668, ny); wr32(r + 18680, spd); wr32(r + 18672, nz);
    wr32(probe + 8, rd32(pos + 4));
    CALL3(FREE_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    if (rds16(prev + 20) != rds16(probe + 20)) {
        /* changement de segment : on le note (r +0, +20..+24, +4..+12) et on refait les bords spéciaux */
        u32 e = rd32(FREE_TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
        wr32(r, e);
        wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
        wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
        CALL3(FREE_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    }
done:
    wr32(probe, held);
    wr32(probe + 24, (u32)-1);
    SP += 304;
    return ret;
}
static void free_rider_move_(void) { V0 = free_rider_move(A0, (s32)A1); }


/* remet les deux palettes gardées (CLUT_SAVE, 2 x 64 octets) en (768,455) et (784,455) : chacune reçoit def, sauf
 * mode 1 : la première reçoit alt, mode 2 : la seconde reçoit alt */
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

/* 0x80075940 : prépare l'enregistrement de la descente du joueur p (REC_SIZE octets en p+3268, position de départ
 * start : 2 x s16) ; si src contient un enregistrement de la même piste avec le même paramètre, il est repris */
static void free_record_init(u32 p, u32 start, u32 src) {
    SP -= 48;
    u32 rec = p + 3268;
    s16 track = rds16(rd32(FREE_COURSE) + 20);
    wr32(p + 3264, 0);
    wr32(p + 3260, 0);
    CALL2(BZERO, rec, REC_SIZE);
    wr32(rec, 0);
    wr8(rec + 8, (u8)rd32(FREE_MIRROR));
    wr8(rec + 9, (u8)track);
    wr16(rec + 10, rd16(start));
    wr16(rec + 14, 0); wr16(rec + 16, 0); wr16(rec + 18, 0);
    wr32(rec + 4, 0);
    wr16(rec + 12, rd16(start + 2));
    for (int i = 0; i < 6; i++) CALL1(FREE_SLOT_CLEAR, rec + 20 + 52 * i);
    CALL1(FREE_SLOT_CLEAR, p + 2132);
    wr32(p + 2128, rec + 20);
    /* rec + 332 + 4 i : somme des i premières valeurs de l'entrée du joueur dans PLAYER_AUX */
    u32 aux = rd32(PLAYER_AUX_CUR);
    for (int i = 0; i < 4; i++) {
        u32 e = rec + 4 * i;
        wr32(e + 332, 0);
        for (int j = 0; j < i; j++) wr32(e + 332, rd32(e + 332) + rd32(aux + 4 * j));
    }
    if (src && rd32(src) && (u32)rd8(src + 9) == (u32)(s32)rds16(rd32(FREE_COURSE) + 20)
        && (u32)(s32)rds8(src + 8) == rd32(FREE_MIRROR)) {
        for (u32 k = 0; k < REC_SIZE; k += 4) wr32(rec + k, rd32(src + k));
    }
    SP += 48;
}

/* sonde du sol sur la pile (cadre de l'appelant, 96 octets en f+24) : remise à l'état « rien trouvé » */
static void probe_reset(u32 f) {
    wr32(f + 28, 0); wr32(f + 32, 2048); wr32(f + 36, 0);
    wr16(f + 44, 0xFFFF); wr16(f + 46, 2);
    wr32(f + 100, 0); wr32(f + 48, 0); wr32(f + 108, 0); wr32(f + 104, 0);
}

/* 0x80074410 : mise à jour d'un rider à chaque image (r : rider ; seg, mode : passage aux objets du segment ;
 * flying = -1 : en l'air, la hauteur n'est pas reprise du sol). Position en r+44 (x, y, z), position précédente en
 * r+132 ; les trois dernières positions (88 octets chacune, r+40, r+128, r+216) sont décalées à la fin */
static void free_rider_update(u32 r, u32 seg, u32 mode, s32 flying) {
    SP -= 160;
    u32 f = SP;
    u32 cam = rd32(r + 1752);
    wr32(r + 18648, 0); wr32(r + 18652, 0); wr32(r + 18656, 0);
    probe_reset(f);
    CALL1(FREE_RIDER_MATRIX, r + 472);
    CALL1(FREE_FIND_SEGMENT, r);
    u32 pos = r + 44, prev = r + 132;
    if (flying == -1) {
        /* vitesse horizontale : racine de la somme des carrés (composantes / 16 / 25 / 64) */
        s32 vx = ((rds32(r + 18664) >> 4) / 25) >> 6, vz = ((rds32(r + 18672) >> 4) / 25) >> 6;
        wr32(r + 18680, CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz));
        CALL1(FREE_APPLY_GRAVITY, r);
        CALL1(FREE_RIDER_STEP_RAIL, r);
    } else {
        /* au sol : hauteur du sol sous le rider, par les deux sous-découpages ; la seconde est prise si elle est
         * plus basse que la première mais pas sous la hauteur actuelle */
        s32 h = (s32)CALL4(FREE_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 24, 0);
        probe_reset(f);
        s32 h2 = (s32)CALL4(FREE_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 24, 1);
        if (rds16(f + 44) >= 0 && h2 < h && !(h2 < rds32(r + 48))) h = h2;
        wr32(pos + 4, (u32)h);
    }
    CALL2(FREE_CAMERA_PUSH, cam, pos);
    CALL4(FREE_ANIM_SET, r + 484, seg, mode, 0);
    u32 keep = rd32(r + 3196);
    wr32(r + 1732, seg);
    for (int i = 0; i < 32; i += 4) wr32(r + 396 + i, rd32(GS_IDMATRIX + i));
    for (int i = 0; i < 32; i += 4) wr32(r + 3172 + i, rd32(GS_IDMATRIX + i));
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), r + 396);      /* orientation du rider */
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3248), r + 3172);
    wr32(r + 3196, keep);
    wr32(r + 392, 0);
    wr32(r + 3168, 0);
    s16 st = rds16(r + 62);
    wr32(f + 16, (st <= 0 || st >= 3) ? 1 : 0);
    CALL4(FREE_PARTICLES_EMIT, rd32(r + 18708), rd32(pos) - rd32(prev), rd32(pos + 4) - rd32(prev + 4),
          rd32(pos + 8) - rd32(prev + 8));
    for (int k = 0; k < 2; k++) {                                 /* historique : r+128 -> r+216, r+40 -> r+128 */
        u32 src = r + 128 - 88 * k, dst = src + 88;
        for (int i = 0; i < 88; i += 4) wr32(dst + i, rd32(src + i));
    }
    SP += 160;
}

/* 0x80071964 : collisions du déplacement du rider r de old à pos (vecteurs s32 x, y, z) avec les faces de son
 * segment de piste (liste de numéros de faces en +24 de la description du segment, nombre en +20) : faces
 * « point » (deux sommets égaux) : déclencheurs, une seule fois par image ; bords (types 1 à 19, 76) : choc,
 * passages (18 : entrée, 19 : sortie). Renvoie le type du bord heurté (0 : aucun). */
static u32 free_collide(u32 r, u32 pos, u32 old, u32 arg) {
    SP -= 176;
    u32 f = SP, ptA = f + 24, ptB = f + 40, hit = f + 56, mv = f + 72, edge = f + 80;
    u16 hit_flag = 0;                                   /* bord de type 17 traversé dans le mauvais sens */
    u32 inside = rd32(r + 18616);
    u32 seg = rd32(r);
    u32 list = rd32(seg + 24);
    u16 cnt = rd16(seg + 20);
    s32 dx = (s32)(rd32(old) - rd32(pos)), dz = (s32)(rd32(old + 8) - rd32(pos + 8));
    wr16(mv, (u16)dx); wr16(mv + 2, 0);
    s16 dir = rds8(r + 18718);
    wr16(mv + 4, (u16)dz);
    u32 trig = r + 1844;                                /* dernier déclencheur : +46 délai, +48 face */
    if (rds16(r + 3156) == 0) CALL2(RATAN2, (u32)-(s32)(s16)dx, (u32)-(s32)(s16)dz);
    else CALL2(RATAN2, (u32)(s32)(s16)dx, (u32)(s32)(s16)dz);
    u32 len = CALL2(FREE_DIST2D, (u32)(s32)rds16(mv), (u32)(s32)rds16(mv + 4));
    u32 x = len * 90000u;                               /* distance x 90000 / 170500 (division du compilateur) */
    s32 d = (s32)(((s64)(s32)x * 0x62666C8D) >> 48) - ((s32)x >> 31);
    if (d < rds32(COL_BEST) && dir <= 0) wr32(COL_BEST, (u32)d);
    u32 type_hit = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 va, vb;                                     /* sommets du bord, dans le sens de la course */
        if (rd32(FREE_MIRROR) == (u32)-1) { va = rd16(face + 2); vb = rd16(face); }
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
            u32 res = CALL4(FREE_COL_TRIGGER, r, pos, old, ptA);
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
        s32 side = (s32)CALL4(FREE_SEGMENT_CROSS, ptA, ptB, pos, old);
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
        CALL4((type == 6 || type == 76) ? FREE_COL_WALL2 : FREE_COL_WALL, r, mv, edge, type);
    }
    if (type_hit == 0) {
        wr16(r + 18624, hit_flag);
        wr32(r + 18616, inside);
        u32 t = rd32(COL_TIMER);
        if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    }
    SP += 176;
    return type_hit;
}
/* 0x80081398 : la première palette gardée par défaut, la seconde échangée ; 0x80081454 : l'inverse */
static void free_clut_restore_(void)  { V0 = clut_restore((s16)A0, CLUT_SAVE, CLUT_SAVE + 64); }
static void free_clut_restore2_(void) { V0 = clut_restore((s16)A0, CLUT_SAVE + 64, CLUT_SAVE); }
static void free_record_init_(void) { free_record_init(A0, A1, A2); }
static void free_rider_update_(void) { free_rider_update(A0, A1, A2, (s32)A3); }
static void free_collide_(void) { V0 = free_collide(A0, A1, A2, A3); }


/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* ================================================================== tri d'un objet proche de la caméra */

/* commandes du GTE (mots d'instruction complets) */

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

/* ================================================================== triangles ombrés texturés (GT3) */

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
 * frame : cadre de 248 octets de free_sort_gt3 ; rend la suite des paquets */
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
    if (otz < rds32(FREE_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(FREE_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            out = CALLR2(0x80092B78u, SUBDIV_GT3_TOP, out, scr);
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

/* 0x80092374 : tri des triangles ombrés texturés éclairés d'un TMD (code 0x34) pour un objet proche : comme la
 * routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la couleur de
 * base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur place.
 * Rend la suite des paquets. */
static u32 free_sort_gt3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 28) {
        out = sort_gt3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void free_sort_gt3_(void) {
    V0 = free_sort_gt3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}


/* exécute le groupe de commandes d'animation keys (+2 : nombre, +4 : instant de départ) par la fonction cmd si
 * l'instant time est atteint ; renvoie la suite */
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
/* 0x80095570 : pose les objets du groupe (OBJ_SPAWN de free_de_sbc1_b.c) ; 0x80095FEC : les retire (OBJ_DESPAWN) */
static void free_anim_group_(void) {
    V0 = anim_group(FREE_ANIM_COMMAND, A0, A1, A2, A3, game_arg(4), game_arg(5));
}
static void free_anim_group_undo_(void) {
    V0 = anim_group(FREE_ANIM_UNDO, A0, A1, A2, A3, game_arg(4), game_arg(5));
}

const GameFn game_free_e[] = {
    { 0x8005ED54,  16, 0xD945A8D5, free_reset_objects_,     "free_reset_objects",     0,      154 },
    { 0x8005ED94,  71, 0x6464A8EC, free_rider_slide_sound_, "free_rider_slide_sound", 0,      1197 },
    { 0x8005F9C8, 262, 0x13C818C0, free_init_rider_,        "free_init_rider",        0,      1757 },
    { 0x80060588, 166, 0x3095C6C4, free_set_camera_mode_,   "free_set_camera_mode",   0,      51 },
    { 0x80061F34, 242, 0x3099C388, free_apply_gravity_,     "free_apply_gravity",     0,      483 },
    { 0x800622FC, 156, 0xDF448389, free_limit_speed_,       "free_limit_speed",       0,      97 },
    { 0x8006256C, 109, 0xE184E7FC, free_steer_velocity_,    "free_steer_velocity",    OUT_V0, 193 },
    { 0x80062720,  90, 0xD334A390, free_slope_average_,     "free_slope_average",     OUT_V0, 730 },
    { 0x800628EC, 105, 0x652DF9DD, free_rider_nudge_,       "free_rider_nudge",       0,      201 },
    { 0x80062A90, 105, 0xE0DD34DE, free_rider_nudge_,       "free_rider_nudge2",      0,      275 },
    { 0x800647F4,  79, 0x0E95C17D, free_resetRider_,        "free_resetRider",        0,      109 },
    { 0x80066DA4,   2, 0xE723A58E, free_nop,                "free_nop",               0,      2 },
    { 0x8006B344, 156, 0x74C5289F, free_readTrickCombos_,   "free_readTrickCombos",   OUT_V0, 604 },
    { 0x8006CBB4,  15, 0x1D651890, free_sort_start_banner_, "free_sort_start_banner", 0,      197 },
    { 0x8006CCD4,  15, 0x6E0E6D36, free_sort_banner_,       "free_sort_banner",       0,      90 },
    { 0x8006D66C, 571, 0xBBDDD979, free_rider_step_rail_,   "free_rider_step_rail",   0,      2616 },
    { 0x8006E068, 840, 0x4EEA8801, free_rider_move_,        "free_rider_move",        OUT_V0, 2236 },
    { 0x8007106C, 147, 0xB8CD6E5B, free_groundContact_,     "free_groundContact",     OUT_V0, 348 },
    { 0x80071964, 336, 0xF0C5EB01, free_collide_,           "free_collide",           OUT_V0, 295 },
    { 0x80074410, 214, 0x45665E18, free_rider_update_,      "free_rider_update",      0,      9631 },
    { 0x80075940, 110, 0xA5BE3887, free_record_init_,       "free_record_init",       0,      61764 },
    { 0x80081398,  47, 0xA5514F05, free_clut_restore_,      "free_clut_restore",      OUT_V0, 792 },
    { 0x80081454,  47, 0xD3CDB412, free_clut_restore2_,     "free_clut_restore2",     OUT_V0, 792 },
    { 0x80092374, 708, 0x72587698, free_sort_gt3_,          "free_sort_gt3",          OUT_V0, 6334 },
    { 0x80095570,  41, 0x8F862E9E, free_anim_group_,        "free_anim_group",        OUT_V0, 9218 },
    { 0x80095FEC,  41, 0x3491E86C, free_anim_group_undo_,   "free_anim_group_undo",   OUT_V0, 6845 },
    { 0 } };
