/* Overlay SBC2.BIN (autre programme de course, chargé à 0x8005AEA8 comme SBC1) : fonctions au même code que celles
 * de SBC1 déjà réécrites (sbc1_a.c, sbc1_b.c, sbc1_c.c, sbc1_d.c, sbc1_g1.c, sbc1_g3.c), reprises à la main :
 * adresses de l'overlay remplacées par leurs équivalentes, et champs du rider à partir de +2056 décalés de 16 octets
 * (SBC2 a 16 octets de plus avant eux) : saut en cours +2140, réglages de la planche +3136, à l'envers +3164,
 * poussée +18656.., vitesse +18672.., état de glisse sur rail +18702, sens +18726, joueur humain +18727,
 * données du joueur +18728. Les champs sous +2056 ne bougent pas.
 * Objets du décor, physique du rider (pesanteur, vitesse, pente, rails, déplacement, sol, collisions), caméra,
 * enregistrement de la descente, sprites de l'écran de course, palettes, tri des triangles proches (FT3, GT3). */
#include "../game.h"

#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) : matrice local -> écran dans le GTE */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, ls) */
#define GS_GET_LWS          0x8003053Cu   /* GsGetLws(coord, lw, ls) */
#define GS_SORT_OBJECT4     0x80031414u   /* GsSortObject4(objet, ot, décalage) */

/* ---- fonctions de l'overlay (pas encore lisibles) ---- */
#define SBC2_DRAW_RIDER_PARTS   0x8006BE34u   /* trie les morceaux du rider (ot, rider, décalage) */

/* fonctions de ce fichier, appelées par leur adresse (version lisible ou code d'origine) */
#define SBC2_RESET_OBJECTS       0x8005F0F8u
#define SBC2_OT_SHIFT       0x8008EB88u   /* s32 : précision de la table d'ordre (décalage = valeur + 3) */

#define GSOT_ORG 4                        /* GsOT : +4 début de la table */

/* 0x8005EC04 : affiche les objets d'un décor (dans l'ordre ou à l'envers selon +3164), puis les morceaux du rider */
static void sbc2_draw_objects(u32 ot, u32 o) {
    s32 shift = rds32(SBC2_OT_SHIFT) + 3;
    s32 n = rds32(o + 488);
    u32 objs = rd32(o + 484);
    s16 forward = rds16(o + 3164);
    SP -= 128;
    CALL1(SBC2_RESET_OBJECTS, o);
    u32 ls = SP + 16, lw = SP + 48;                   /* deux matrices sur la pile */
    for (s32 i = 0; i < n; i++) {
        u32 obj = objs + 24 * (u32)(forward ? i : n - 1 - i);    /* objet : +0 attribut, +4 repère, +8 modèle */
        if (rds32(obj + 20) == -1 || rd32(obj + 8) == 0) continue;
        u32 coord = rd32(obj + 4);
        wr32(obj, 0);
        CALL3(GS_GET_LWS, coord, lw, ls);
        CALL1(GS_SET_LS_MATRIX, ls);
        CALL3(GS_SORT_OBJECT4, obj, ot, (u32)shift);
    }
    CALL2(GS_GET_LS, o + 392, ls);
    CALL1(GS_SET_LS_MATRIX, ls);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) + 16);     /* 4 entrées plus loin dans la table */
    CALL3(SBC2_DRAW_RIDER_PARTS, ot, o, (u32)shift);
    wr32(ot + GSOT_ORG, rd32(ot + GSOT_ORG) - 16);
    SP += 128;
}
static void sbc2_draw_objects_(void)      { sbc2_draw_objects(A0, A1); }

/* 0x8005F0F8 : vide la liste des objets d'un décor (attribut de chaque objet, compteurs +392 et +3176) */
static void sbc2_reset_objects(u32 o) {
    u32 obj = rd32(o + 484);
    s32 n = rds32(o + 488);
    wr32(o + 392, 0);
    wr32(o + 3176, 0);
    for (s32 i = 0; i < n; i++, obj += 24) wr32(rd32(obj + 4), 0);
}
static void sbc2_reset_objects_(void)     { sbc2_reset_objects(A0); }
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define SBC2_SLIDE_SOUND        0x8007EA90u   /* son de la glisse, sbc2_c.c */
#define SBC2_COURSE         0x8009BBFCu   /* u32 : description de la course (+20 s16 numéro de piste, +24 s32 genre) */

static s32 course_track(void) { return rds16(rd32(SBC2_COURSE) + 20); }

/* 0x8005F138 : son de glisse du rider r à la vitesse a1 : angle de la planche par rapport à la trajectoire, au sol
 * ou non, sorte de neige (forcée à 4 sur certaines pistes) */
static void sbc2_rider_slide_sound(u32 r, u32 a1) {
    SP -= 48;
    s32 hidden = rds16(r + 150) == 0 ? -1 : 0;
    s32 style = rds16(r + 1838);
    u32 extra = rd32(r + 1828);
    u32 ang = CALL2(RATAN2, 0u - rd32(r + 18672), 0u - rd32(r + 18680)) - (u32)(s32)rds16(r + 474);
    s32 rel = (s32)(ang << 20) >> 20;                 /* angle sur 12 bits signés */
    s32 track = course_track();
    if ((track == 3 || track == 5 || track == 9) && rds32(r + 328) == -1 && hidden == -1) style = 4;
    if ((u32)rd16(rd32(r + 1752)) - 3 < 2) hidden = 0;
    wr32(SP + 16, extra);
    CALL4(SBC2_SLIDE_SOUND, a1, (u32)(s32)(s16)rel, (u32)hidden, (u32)style);
    SP += 48;
}
static void sbc2_rider_slide_sound_(void)  { sbc2_rider_slide_sound(A0, A1); }
#define SBC2_INIT_CAMERA         0x80061D9Cu
#define SBC2_ATTACH_CAMERA       0x80060548u
#define SBC2_FX_PARAM       0x8008F2E4u   /* s16 : paramètre des effets (passé à plusieurs routines de tri) */
#define RSIN                0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS                0x8001F778u   /* rcos(a) */
#define SBC2_USE_MODEL      0x8007B4C0u
#define SBC2_COURSE_OBJS    0x8009B988u   /* u32 : table des objets par décor (56 octets : +12 3 x s16 numéros) */
#define SBC2_RIDER_START    0x8006545Cu
#define SBC2_RIDER_PLACE    0x800657E0u   /* place le rider sur la piste (rider, piste, sens) */
#define SBC2_RIDER_PLACE_AT 0x8006AD00u   /* place le rider à un point donné */
#define SBC2_RIDER_HEADING  0x80065DACu   /* (rider, à l'envers) */
#define SBC2_SEG_START      0x8007FA2Cu   /* point et cap de départ d'un segment ; renvoie le cap */
#define SBC2_SEG_INFO       0x80066F90u

/* 0x80060130 : prépare le rider r à partir des données du joueur d (+0 s16 segment de départ) : caméra, modèle,
 * position de départ (start = -1 : au début du segment, vitesse dans l'axe), sol (place = -1 : remis à plat) */
static void sbc2_init_rider(u32 r, u32 d, s32 place, s32 start) {
    s32 seg = rds16(d);
    u32 cam = rd32(r + 1752);
    u32 objs = rd32(SBC2_COURSE_OBJS);
    SP -= 96;                                         /* même cadre que le jeu (pile lue par les appelées) */
    wr32(r + 18728, d);
    wr32(r + 3136, rd32(d + 84));
    wr16(r + 18724, rd16(d + 88));
    wr8(r + 18726, rd8(d + 90));
    s32 heading = rds16(r + 3164) != 0 ? 2048 : 0;
    wr8(r + 18727, rd8(d + 91));
    u32 segp = objs + (u32)seg * 56;
    wr32(r + 1824, 0); wr32(r + 1828, 0); wr16(r + 1836, 0);
    wr32(r + 1756, rd32(d + 4));
    wr16(r + 1838, (u16)CALL2(SBC2_SEG_INFO, r + 1756, 0));
    CALL1(SBC2_RIDER_START, r);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(SBC2_INIT_CAMERA, cam, 0, 0, 0);
    wr16(cam + 6, 0); wr16(cam + 8, (u16)-1); wr16(cam + 2, 0); wr16(cam + 4, 0);
    wr32(cam + 420, (u32)seg); wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    CALL3(SBC2_ATTACH_CAMERA, r + 484, d, r + 3176);
    wr32(r + 1732, 1);
    u32 p = SP + 24, v = SP + 40;                     /* point de départ, vitesse (4 mots, le dernier jamais écrit) */
    u32 spd = 0;
    if (start == -1) {
        s32 next = -1;
        for (int k = 0; k < 3; k++) { s32 id = rds16(segp + 12 + 2 * k); if (id > next) next = id; }
        wr32(SP + 16, (u32)(s32)rds16(SBC2_FX_PARAM));
        heading = (s16)CALL4(SBC2_SEG_START, rd8(d + 3), (u32)seg, (u32)(s32)(s16)next, p);
        wr32(p, rd32(p) - rd32(segp));
        wr32(p + 4, 0);
        wr32(p + 8, rd32(p + 8) - rd32(segp + 8));
        spd = rd32(r + 1756 + 32);
        s32 k = -((s32)spd >> 6);
        wr32(v, (u32)k * (u32)((s32)CALL1(RSIN, (u32)heading) >> 6));
        wr32(v + 4, 0);
        wr32(v + 8, (u32)k * (u32)((s32)CALL1(RCOS, (u32)heading) >> 6));
        if (rds16(r + 62) == 0) wr32(v + 4, rd32(r + 18676));
        if (rds16(r + 3164) != 0) heading = (s32)((u32)(heading + 2048) << 20) >> 20;
    } else {
        wr32(p, 0); wr32(p + 4, 0); wr32(p + 8, 0);
        for (int i = 0; i < 4; i++) wr32(v + 4 * i, rd32(p + 4 * i));
    }
    if (place == -1) {
        CALL1(SBC2_USE_MODEL, rd32(r + 18716));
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
            CALL4(SBC2_RIDER_PLACE_AT, r, (u32)(s32)rds16(d), (u32)(s32)rds16(p), (u32)(s32)rds16(p + 4));
            for (int i = 0; i < 22; i++) wr32(r + 128 + 4 * i, rd32(r + 40 + 4 * i));
        } else {
            s16 n = (s16)rd16(rd32(r + 18728) + 88);
            CALL3(SBC2_RIDER_PLACE, r, (u32)course_track(), n % 2 == 0 ? 1 : (u32)-1);
        }
    }
    CALL2(SBC2_RIDER_HEADING, r, (u32)(s32)rds16(r + 3164));
    wr16(r + 474, (u16)heading);
    wr32(r + 18688, spd);
    for (int i = 0; i < 4; i++) wr32(r + 18672 + 4 * i, rd32(v + 4 * i));
    SP += 96;
}
static void sbc2_init_rider_(void)        { sbc2_init_rider(A0, A1, (s32)A2, (s32)A3); }

#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) : distance de projection */

/* cadre de pile du code d'origine, posé autour de l'appel : les appelées trouvent la pile aux mêmes adresses (elles
 * lisent parfois des mots jamais écrits, comme le bourrage des SVECTOR) */
#define FRAME(n, call) do { SP -= (n); call; SP += (n); } while (0)

/* 0x80061F28 : change le mode de la caméra du rider r (0 à 6 : distance de projection, recul, hauteur…) ; la
 * projection n'est reposée que si +18726 < 1 */
static void sbc2_set_camera_mode(u32 r, u32 mode) {
    u32 c = rd32(r + 1752);
    u32 proj = rds8(r + 18726) < 1 ? (u32)-1 : 0;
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
static void sbc2_set_camera_mode_(void) { FRAME(24, sbc2_set_camera_mode(A0, A1)); }
#define SBC2_GROUND_HIT     0x80070AACu   /* sol sous un point (sol, &résultat) */
#define SBC2_GRAVITY_A      0x8008D4F0u   /* s32 : pesanteur en l'air au-delà de 0xA000 de vitesse verticale */
#define SBC2_GRAVITY_B      0x8008D4F4u   /* s32 : pesanteur ordinaire */
#define SBC2_GRAVITY_C      0x8008D4F8u   /* s32 : pesanteur des états 1 et 2 */

/* division par 10000 telle que le compilateur l'écrit ((x / 16) / 625, arrondi vers zéro) */
static s32 div10000(s32 x) { return (s32)(((s64)(x >> 4) * 0x68DB8BAD) >> 40) - (x >> 31); }

/* 0x800638C0 : pesanteur du rider (ajoutée à +18640..+18664) ; au sol, ramenée le long de la pente (sol sous le
 * point suivant) ; réduite à 3/10 à l'horizontale si +3172 > 0 */
static void sbc2_apply_gravity(u32 r) {
    s32 slow = rds32(r + 3172);
    s32 st = rds16(r + 150);
    u32 ground = rd32(r + 328);
    SP -= 240;
    u32 g = SP + 208;                                 /* vecteur de pesanteur (3 mots) */
    wr32(g, 0); wr32(g + 8, 0);
    if (st > 0 && st < 3) wr32(g + 4, rd32(SBC2_GRAVITY_C));
    else wr32(g + 4, rd32(rds32(r + 18676) > 0xA000 ? SBC2_GRAVITY_A : SBC2_GRAVITY_B));
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)div10000((s32)(rd32(g + 4 * i) << 4)));
    if (st == 0) {                                    /* au sol */
        u32 a = SP + 32, b = SP + 120;                /* copies du sol (88 octets) */
        u32 src = ground == 0 ? r + 128 : r + 304;
        for (int i = 0; i < 22; i++) wr32(a + 4 * i, rd32(src + 4 * i));
        for (int i = 0; i < 22; i++) wr32(b + 4 * i, rd32(a + 4 * i));
        for (int i = 0; i < 3; i++) wr32(b + 4 + 4 * i, rd32(b + 4 + 4 * i) + rd32(g + 4 * i));
        if ((s32)(rd32(SP + 108) - rd32(b + 8)) < 0) {
            CALL2(SBC2_GROUND_HIT, b, SP + 16);
            for (int i = 0; i < 3; i++) wr32(g + 4 * i, rd32(SP + 16 + 4 * i) - rd32(a + 4 + 4 * i));
        }
    }
    for (int i = 0; i < 3; i++) wr32(g + 4 * i, (u32)((s32)(rd32(g + 4 * i) * 10000) >> 4));
    if (slow > 0) {
        wr32(g, (u32)((s32)(rd32(g) * 3) / 10));
        wr32(g + 8, (u32)((s32)(rd32(g + 8) * 3) / 10));
    }
    for (int i = 0; i < 3; i++) wr32(r + 18656 + 4 * i, rd32(r + 18656 + 4 * i) + rd32(g + 4 * i));
    SP += 240;
}
static void sbc2_apply_gravity_(void)     { sbc2_apply_gravity(A0); }
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */

/* 0x80063C88 : limite la vitesse horizontale du rider (+18672 x, +18680 z) : plafond +1788 (moitié si a2, réduit
 * en pourcentage si +3172 < 0), freinage selon l'état +1844 ; a1 : ralentir toujours */
static void sbc2_limit_speed(u32 r, s32 a1, s32 a2, s32 a3) {
    s32 lim = rds32(r + 1788);
    s32 pct = rds16(rd32(r + 3136) + 14);
    s32 sign = rds32(r + 3172);
    s32 braking = rds32(r + 1848);
    u32 state = rd32(r + 1844);
    s32 brake = 117;
    if (a2 != 0) lim >>= 1;
    else if (sign < 0 && a1 == 0) lim = (s32)((u32)lim * (u32)pct) / 100;
    s32 vx = rds32(r + 18672) >> 6, vz = rds32(r + 18680) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
    if (braking != 0) {
        if (state == 3 || state == 4) {
            lim = 0;
            brake = (s32)((u32)rds32(r + 18692) * (a3 ? 4u : 1u)) / 100;
        } else if (state == 1 || state == 2 || speed >= 14723) {
            lim = 0;
            brake = rds32(r + 18692) / 100;
        }
    }
    if (speed < lim && a1 == 0) return;
    s32 target = lim;
    if ((s32)((u32)speed - (u32)lim) >= 1473) {
        wr32(r + 18656, 0); wr32(r + 18664, 0);
        target = a2 ? speed - brake * 8 : speed - brake;
    } else if (a1 != 0) target = speed - 441;
    s32 s = speed >> 6;
    target >>= 6;
    if (s <= 0 || target <= 0) return;
    s32 nx = (s32)((u32)rds32(r + 18672) * (u32)target) / s;
    s32 nz = (s32)((u32)rds32(r + 18680) * (u32)target) / s;
    wr32(r + 18672, (u32)nx);
    wr32(r + 18680, (u32)nz);
}
static void sbc2_limit_speed_(void) { FRAME(56, sbc2_limit_speed(A0, (s32)A1, (s32)A2, (s32)A3)); }

/* 0x80063EF8 : tourne la vitesse du rider vers son cap (+474) d'au plus max_turn ; la vitesse perd une part
 * (angle/div)/1024 ; renvoie -1 s'il va vers l'avant (écart < 90°), 0 sinon */
static u32 sbc2_steer_velocity(u32 r, s32 max_turn, s32 div) {
    s32 vx = rds32(r + 18672), vz = rds32(r + 18680);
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
    wr32(r + 18672, (u32)(nx >> 12));
    wr32(r + 18680, (u32)(nz >> 12));
    return a < 1024 ? (u32)-1 : 0;
}
static void sbc2_steer_velocity_(void) { FRAME(56, V0 = sbc2_steer_velocity(A0, (s32)A1, (s32)A2)); }
#define SBC2_GROUND_SLOPE   0x80071114u   /* pente du sol dans une direction (sol, angle) */

/* 0x800640AC : pente moyenne du sol sous le rider (moyenne glissante sur 16 images, tableaux +136 et +200 de sa
 * caméra) : renvoie (pente avant << 16) | pente de côté, chacune / 16 */
static u32 sbc2_slope_average(u32 r) {
    s32 n = rds32(r + 3272) % 16;
    u32 ground = rd32(r + 328) == 0 ? r + 40 : r + 304;
    s32 head = (s32)((u32)rds16(r + 474) << 20) >> 20;
    u32 cam = rd32(r + 1752);
    u32 fwd = cam + 136, side = cam + 200;
    s32 a = (s16)CALL2(SBC2_GROUND_SLOPE, ground, (u32)head);
    s32 b = (s16)CALL2(SBC2_GROUND_SLOPE, ground, (u32)((s32)((u32)(head - 1024) << 20) >> 20));
    if (rds16(ground + 22) == 0) { wr32(fwd + 4 * n, (u32)a); wr32(side + 4 * n, (u32)b); }
    else wr32(side + 4 * n, 0);
    u32 sf = 0, ss = 0;
    for (int k = 0; k < 16; k++) { sf += rd32(fwd + 4 * k); ss += rd32(side + 4 * k); }
    s32 mf = (s32)sf / 16;
    s32 ms = (s32)((ss + ((s32)ss < 0 ? 15 : 0)) << 16) >> 20;
    return (u32)((s32)((u32)mf << 20) >> 4) | ((u32)ms & 0xffff);
}
static void sbc2_slope_average_(void) { FRAME(48, V0 = sbc2_slope_average(A0)); }
#define SBC2_ROTATE_VECTOR  0x8008B6B8u   /* tourne un vecteur s16 (entrée, sortie) par la matrice du rider */

/* 0x80064278 (et sa copie 0x8006441C, poussée du saut) : petite poussée du rider (+18640.. : 3 x s32) dans une des 4 directions de son repère */
static void sbc2_rider_nudge(u32 r, s32 dir) {
    s32 f = rds16(r + 3164) ? 0x64000 : -0x64000;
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
    CALL4(SBC2_ROTATE_VECTOR, v, v, (u32)f, (u32)x);
    for (int i = 0; i < 3; i++) wr32(r + 18656 + 4 * i, rd32(r + 18656 + 4 * i) + 10000u * (u32)(s32)rds16(v + 2 * i));
    SP += 32;
}
static void sbc2_rider_nudge_(void)       { sbc2_rider_nudge(A0, (s32)A1); }

#define AT     (P->cpu.r[1])
#define OUT_AT (1u << 1)

/* --- fonctions de l'exe */
#define MALLOC          0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */

/* --- variables de l'overlay */
#define COURSE_INFO     0x8009A974u   /* pointeur : description de la piste (+8 : nombre de segments) */
#define RACE_INFO       0x8009A978u   /* pointeur : description de la course (+4 : nombre de …) */
#define SEG_BUF         0x8009B9A4u   /* tampon réservé : 16 octets par segment de piste */
#define SEG_BUF2        0x8009BBB0u   /* tampon réservé : 80 octets par … */

/* 0x800650F4 : réserve les deux tampons de la piste ; renvoie -1 si tout est réservé, 0 sinon */
static u32 sbc2_allocTrackBuffers(void) {
    u32 nseg = rd32(rd32(COURSE_INFO) + 8);
    u32 n = rd16(rd32(RACE_INFO) + 4);
    u32 p = CALL1(MALLOC, nseg << 4);
    wr32(SEG_BUF, p);
    if (!p) return 0;
    p = CALL1(MALLOC, n * 80);
    wr32(SEG_BUF2, p);
    return p ? (u32)-1 : 0;
}
static void sbc2_allocTrackBuffers_(void) {
    SP -= 24;                  /* cadre de pile de l'origine */
    V0 = sbc2_allocTrackBuffers();
    SP += 24;
    AT = 0x800A0000u;          /* l'origine laisse at sur la page des variables de l'overlay (lui at, 0x800A) */
}

/* 0x80065DAC : remet à zéro l'état d'un rider (début de course) ; flag : orientation de départ */
static void sbc2_resetRider(u32 r, u32 flag) {
    wr16(r + 472, 0);
    wr16(r + 474, flag ? 2048 : 0);
    wr32(r + 18696, 460);
    wr16(r + 1888, 15);
    wr16(r + 476, 0);
    wr16(r + 3256, 0); wr16(r + 3258, 0); wr16(r + 3260, 0);
    static const u16 zw[] = { 18656, 18660, 18664, 18672, 18676, 18680, 18688, 18692, 480, 1956, 1960,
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
    for (int o = 18700; o <= 18712; o += 2) wr16(r + o, 0);
    wr8(r + 18714, 0); wr8(r + 18715, 0);
}
static void sbc2_resetRider_(void)        { sbc2_resetRider(A0, A1); }

/* 0x80066F88 : fonction vide */
static void sbc2_nop(void) { }
#define KEYMAP          0x800913C4u   /* u16[] : masque de boutons de chaque commande du rider */
#define TRICK_LINKS     0x8008F350u   /* 5 x (s16 figure, s16 figure qui peut l'enchaîner) */

/* 0x8006B468 : suit les 13 combinaisons de boutons des figures (chacune : +0 u8 attente, +1 u8 attente maximale,
 * +2 u8 étape, +3 u8 nombre d'étapes, +4 s16 état (-1 : faite), +6 s16 figure, +8 u32 boutons de chaque étape) ;
 * renvoie la figure faite (ou tenue), 0 sinon. Une figure faite efface les combinaisons en cours, sauf celles qui
 * peuvent l'enchaîner (TRICK_LINKS). */
static u32 sbc2_readTrickCombos(u32 r) {
    u32 held = rd32(r + 40), prev = rd32(r + 128);
    SP -= 16;
    u32 keep = SP;                                  /* 4 figures gardées, sur la pile du jeu comme l'origine */
    for (int k = 3; k >= 0; k--) wr32(keep + 4 * k, (u32)-1);
    u32 found = 0;
    int purge = rds16(r + 62) == 0;
    if (!purge) {
        u32 pressed = (held ^ prev) & held;
        for (int c = 0; c < 13; c++) {
            u32 e = r + 2200 + 72 * c;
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
            u32 e = r + 2200 + 72 * c;
            s32 id = rds16(e + 6);
            int k = 0;
            while (k < 4 && id != rds32(keep + 4 * k)) k++;
            if (k >= 4) { wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0); }
        }
    }
    SP += 16;
    return found;
}
static void sbc2_readTrickCombos_(void) { V0 = sbc2_readTrickCombos(A0); }
/* --- fonctions de l'overlay */
#define SBC2_BANNER_DRAW   0x8007B568u   /* dessin (primitives prises à GS_PACKET_P) */

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */

/* 0x8006CA80 : dessine un élément dans l'entrée 3 de la table d'ordre de l'écran courant */
static void sbc2_banner_sort(u32 screen, u32 a, u32 b) {
    wr32(GS_PACKET_P, CALL4(SBC2_BANNER_DRAW, rd32(screen + 4) + 12, rd32(GS_PACKET_P), a, b));
}
static void sbc2_banner_sort_(void)          { SP -= 24; sbc2_banner_sort(A0, A1, A2); SP += 24; }

/* ------------------------------------------------------------------ piste : segments et hauteur du sol
 * Segments de la piste : TRACK_SEGS, 56 octets chacun : +0/+4/+8 origine x/y/z, +12/+14/+16 s16 segments voisins
 * (-1 : aucun), +32 et +44 pointeurs vers des sous-découpages (+8 : table).
 * Sonde (p) : +4..+16 position cherchée, +20 s16 segment trouvé (-1 : aucun), +22 s16, +28 triangle du sol (4 coins
 * de 8 octets : x, y, z s16, le 4e = le 1er), +60 normale du plan (nx, ny, nz), +76 hauteur trouvée, +84 s16. */
#define TRACK_SEGS      0x8009B988u   /* pointeur : segments de la piste (56 octets) ; SBC2_COURSE_OBJS dans sbc2_*.c */
#define LAND_ON_TRACK   0x8006FF5Cu
#define GROUND_MARGIN   0x8009AA38u   /* s32 : marge de hauteur sous le sol */

/* 0x80071334 : contact du rider r avec le sol (sonde du rider en +304, à la position de la sonde ext) ; renvoie -1
 * si le rider touche le sol (vitesse +18656..+18680 annulée) ou le résultat de LAND_ON_TRACK */
static u32 sbc2_groundContact(u32 r, u32 cur, u32 ext) {
    u32 pos = ext + 4, p = r + 304;
    s32 seg = rds16(cur + 20);
    s32 state = rds32(cur + 80);
    s32 lift = rds32(r + 18696);
    u32 result = 0;
    wr32(ext + 80, 0);
    wr32(r + 312, 2048);
    wr16(r + 324, 0xFFFF);
    wr16(r + 326, 2);
    s32 margin = rds32(GROUND_MARGIN);
    u32 s = rd32(TRACK_SEGS) + 56 * seg;
    wr32(r + 304, 0); wr32(r + 308, 0); wr32(r + 316, 0); wr32(r + 380, 0);
    wr32(r + 328, 0); wr32(r + 388, 0); wr32(r + 384, 0);
    s32 h = (s32)CALL4(0x8006F050u, pos, (u32)seg, p, 1);
    if (rds16(r + 324) < 0) {
        for (int k = 0; k < 3; k++) {
            s32 nb = rds16(s + 12 + 2 * k);
            if (nb < 0) continue;
            h = (s32)CALL4(0x8006F050u, pos, (u32)nb, p, 1);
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
                wr32(r + 18672, 0); wr32(r + 18676, 0); wr32(r + 18680, 0);
            }
        }
    } else flag = -2;
    wr32(ext + 80, (u32)flag);
    return result;
}
static void sbc2_groundContact_(void)   { SP -= 96; V0 = sbc2_groundContact(A0, A1, A2); SP += 96; }

/* ================================================================== glisse du rider sur les rails */

/* Les « éléments particuliers » de la piste (SPECIAL_LISTS, posés par sbc2_setupCourseSpecials) sont des rails :
 * listes de points de 20 octets (+0 s32 segment, +4 x, +8 y, +12 z). Rider : +18702 s16 état de glisse (0 : non,
 * 1 ou 2 : sur le rail, 3 : sortie), +18714 s8 rail, +18715 s8 point courant, +18706 s16 cap du rail, +18708 s16
 * équilibre, +18710 s16 côté de sortie, +18722 s16 bouton qui a lancé la glisse. Sonde du sol : +40 (88 octets :
 * +0 boutons, +4 position, +20 s16 segment, +22 s16 drapeau d'envol, +76 hauteur du sol, +80 contact), copie de
 * l'image précédente en +128, seconde sonde en +304. */
#define SBC2_RAIL_FIND      0x8006E220u   /* cherche un point du rail près du rider (rider, rail, pos, numéro, segment) */
#define SBC2_RAIL_CATCH     0x80071580u   /* le rider attrape-t-il le segment de rail a..b ? (a, b, pos, pos) : état */
#define SBC2_RAIL_SLIDE     0x800717DCu   /* avance sur le rail a..b (a, b, ancienne pos, pos, vitesse) : cap */
#define SBC2_GROUND_PROBE   0x800709B8u   /* hauteur du sol sous pos dans le segment seg ou ses voisins */
#define SBC2_COLLIDE        0x80071C2Cu   /* collisions du déplacement du rider (rider, ancienne pos, pos, sol) */
#define SBC2_COLLIDE_SPECIAL 0x8007216Cu  /* bords spéciaux franchis par le déplacement (rider, ancienne pos, pos) */
#define SBC2_RIDER_MOVE     0x8006E330u   /* déplacement ordinaire du rider (rider, ralentissement +3172) */
#define SBC2_COLLISION_CLEAR 0x80072F8Cu  /* vide la liste des faces déjà touchées */
#define SPECIAL_NLISTS      0x8009AA3Cu   /* s32 : nombre de rails de la piste (0..2) */
#define SPECIAL_LISTS       0x8009AA40u   /* 2 pointeurs : points des rails (20 octets) */
#define SPECIAL_COUNTS      0x8009AA48u   /* 2 x s32 : nombre de points de chaque rail */

static s32 angle12(u32 a) { return (s32)(a << 20) >> 20; }        /* angle ramené à 12 bits signés */
static s32 iabs(s32 v) { return v < 0 ? -v : v; }
/* écart d'angle replié sur un demi-tour (0..1024 et symétrique) */
static s32 fold_half(s32 d) { return d < 1025 ? d : 2048 - d; }

/* point courant du rail du rider : a = ce point, b = le suivant (vecteurs x, y, z) ; renvoie le cap a -> b */
static u32 rail_points(u32 r, u32 *a, u32 *b) {
    s32 l = rds8(r + 18714), i = rds8(r + 18715);
    u32 list = rd32(SPECIAL_LISTS + 4 * l);
    u32 pa = list + 20 * i, pb = list + 20 * i + 20;
    *a = pa + 4; *b = pb + 4;
    return CALL2(RATAN2, rd32(pb + 4) - rd32(pa + 4), rd32(pb + 12) - rd32(pa + 12));
}

/* 0x8006D934 : pas du rider : glisse sur un rail (accrochage, équilibre, avance, sortie) ou déplacement ordinaire,
 * puis mise à jour de son segment de piste (+0 pointeur, +60 numéro, +4..+12 origine, +20..+24 voisins) */
static void sbc2_rider_step_rail(u32 r) {
    SP -= 120;
    u32 spd = rd32(r + 18688);
    s32 state = rds16(r + 18702);
    s32 braking = rds32(r + 1848);
    s32 lean = rds16(r + 1856);
    s32 heading = (s32)CALL2(RATAN2, rd32(r + 18672), rd32(r + 18680));
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 held = rd32(probe), held_prev = rd32(prev);
    u32 pa = 0, pb = 0;
    s32 rail_ang = 0, side = 0;
    CALL0(SBC2_COLLISION_CLEAR);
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
            s32 v = (s32)CALL4(SBC2_RAIL_FIND, r, list, prev + 4, (u32)l);
            if (v >= 0) { wr8(r + 18714, (u8)l); wr8(r + 18715, (u8)v); break; }
        }
        if (l < rds32(SPECIAL_NLISTS)) {
            rail_ang = (s32)rail_points(r, &pa, &pb);
            s32 d = angle12((u32)rail_ang - (u32)heading);
            side = d > 0 ? -1 : 1;
            if (iabs(d) < 342) {
                s32 dr = iabs(angle12((u32)rail_ang - (u32)(s32)rds16(r + 474)));
                if (!(fold_half(dr) < 341)) {
                    state = (s32)CALL4(SBC2_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                } else if (rds16(r + 18722) == 0) {
                    /* planche dans l'axe du rail : il faut appuyer sur un des deux boutons de glisse */
                    u32 pressed = (held ^ held_prev) & held;
                    if ((pressed & rd16(KEYMAP + 26)) || (pressed & rd16(KEYMAP + 22))) {
                        state = (s32)CALL4(SBC2_RAIL_CATCH, pa, pb, prev + 4, probe + 4);
                        if (state == 3) {
                            state = (pressed & rd16(KEYMAP + 26)) ? 1 : 2;
                            wr16(r + 18722, (u16)state);
                        }
                    }
                }
                if (state != 0) { wr16(r + 18712, 0); wr16(r + 18708, (u16)side); }
            }
        }
    }

    if (state == 0) {
        CALL2(SBC2_RIDER_MOVE, r, rd32(r + 3172));
    } else {
        /* seconde sonde remise à zéro */
        wr32(probe + 80, 0);
        wr32(probe2 + 8, 2048); wr16(probe2 + 20, 0xFFFF); wr16(probe2 + 22, 2);
        wr32(probe2 + 0, 0); wr32(probe2 + 4, 0); wr32(probe2 + 12, 0); wr32(probe2 + 76, 0);
        wr32(probe2 + 24, 0); wr32(probe2 + 84, 0); wr32(probe2 + 80, 0);
        if (state == 3) {
            /* équilibre : il dérive de lui-même, les commandes gauche / droite le corrigent */
            s32 bal = rds16(r + 18708), d = bal / 32;
            if (bal != 0) d += bal < 0 ? -2 : 2;
            u32 kl = rd16(KEYMAP + 4), kr = rd16(KEYMAP + 6);
            if (held & kl) d = bal >= 0 ? -1 : d - 1;
            else if (held & kr) d = bal <= 0 ? 1 : d + 1;
            else if (d == 0) d = (held_prev & kl) ? -1 : (held_prev & kr) ? 1 : 0;
            wr16(r + 18708, (u16)(bal + d));
        }
        wr16(r + 18706, (u16)rail_ang);
        wr32(SP + 16, spd);
        u32 ang = CALL4(SBC2_RAIL_SLIDE, pa, pb, probe + 4, probe + 4);
        wr32(r + 18688, spd);
        s32 s6 = (s32)spd >> 6;
        wr32(r + 18672, (u32)s6 * (u32)((s32)CALL1(RSIN, ang) >> 6));
        wr32(r + 18680, (u32)s6 * (u32)((s32)CALL1(RCOS, ang) >> 6));
        CALL4(SBC2_GROUND_PROBE, probe + 4, (u32)(s32)rds16(probe + 20), probe, 0);
        s32 seg = rds16(probe + 20);
        if (seg >= 0) {
            u32 h = CALL4(SBC2_GROUND_PROBE, probe + 4, (u32)seg, probe2, 1);
            if (rds16(probe2 + 20) >= 0) {
                /* sol trouvé sous le rail : le rider retombe vers lui s'il était en l'air */
                if (rds16(probe + 22) != 0) {
                    s32 fall = (s32)(rd32(r + 18676) + (u32)(rds32(r + 18660) / 25));
                    wr32(r + 18676, (u32)fall);
                    s32 y = (s32)(rd32(probe + 8) + (u32)((fall >> 4) / 25));
                    wr32(probe + 8, (u32)y);
                    if (!(y < (s32)h)) wr16(probe + 22, 0);
                }
                if (rds16(probe + 22) == 0) { wr32(probe + 8, h); wr32(r + 18676, 0); }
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
                wr32(r + 18676, 0);
            }
            wr32(probe2 + 8, rd32(probe + 8));
            wr16(probe2 + 22, rd16(probe + 22));
            CALL4(SBC2_COLLIDE, r, prev + 4, probe + 4, rd32(probe + 76));
            CALL3(SBC2_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
        } else {
            /* hors de la piste : on reprend la sonde de l'image précédente */
            wr32(probe2 + 24, 0);
            for (int k = 0; k < 88; k += 4) wr32(probe + k, rd32(prev + k));
        }
        if (rd32(probe + 4) == rd32(pb) && rd32(probe + 12) == rd32(pb + 8)) {
            /* point suivant atteint : segment de rail suivant, ou fin de la glisse au bout */
            s32 i = rds8(r + 18715);
            if (rds16(probe + 22) == 0 && i < rds32(SPECIAL_COUNTS + 4 * rds8(r + 18714)) - 2)
                wr8(r + 18715, (u8)(i + 1));
            else
                state = 0;
        } else if (rds16(probe + 22) == 0) {
            if (state == 3) state = 0;
            s32 d = angle12((u32)rail_ang - (u32)(s32)rds16(r + 474));
            if (d < 0) { d = -d; wr16(r + 18710, 0); }
            else wr16(r + 18710, 0xFFFF);
            if (!(fold_half(d) < 341)) {
                /* planche trop en travers du rail : quart de tour et sortie */
                state = 3;
                wr16(r + 474, (u16)angle12((u32)rail_ang + (rds16(r + 18710) != 0 ? (u32)-1024 : 1024u)));
            }
        }
        wr32(r + 18656, 0); wr32(r + 18660, 0); wr32(r + 18664, 0);
    }

    /* segment de piste du rider */
    wr16(r + 1902, rd16(r + 1904));
    u32 e = rd32(TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
    wr32(r, e);
    wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
    wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
    if (rd32(probe + 80) == 0) { state = 0; wr16(r + 18706, 0); wr16(r + 18708, 0); }
    wr16(r + 18702, (u16)state);
    wr32(probe, held);
    SP += 120;
}
static void sbc2_rider_step_rail_(void) { sbc2_rider_step_rail(A0); }

/* ================================================================== déplacement ordinaire du rider */

#define SQUARE_ROOT0        0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define SQUARE_ROOT12       0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */
#define SBC2_GROUND_HEIGHT  0x8006F050u   /* sbc2_groundHeight(pos, seg, sonde, sub) */
#define SBC2_GROUND_CONTACT 0x80071334u   /* contact du rider avec le sol (rider, sonde précédente, sonde) */
#define SBC2_COL_WALL       0x80073714u   /* choc contre un bord (rider, déplacement, bord, type) */
#define WALL_PROBE_OFS      0x8008F4BCu   /* 2 x s16 : décalage (x, z) des points testés contre les bords */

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
        hit = CALL4(SBC2_COLLIDE, r, a, b, ground);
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

/* 0x8006E330 : déplacement du rider r : vitesse += accélération / 25, pas = vitesse / 400 ; sol sous la nouvelle
 * position, montée trop raide (choc), contact du sol, collisions avec les bords, envol ou atterrissage, puis vitesse
 * recalculée d'après le déplacement réel (même vitesse horizontale). slow > 0 : le rider décolle moins facilement.
 * Renvoie -1 si le déplacement a eu lieu, 0 s'il a été annulé. */
static u32 sbc2_rider_move(u32 r, s32 slow) {
    SP -= 304;
    u32 old = SP + 88, pos = SP + 104, step = SP + 120, step_a = SP + 128, step_b = SP + 136, wall = SP + 144;
    u32 probe = r + 40, prev = r + 128, probe2 = r + 304;
    u32 ret = 0;
    s32 ax = rds32(r + 18656), ay = rds32(r + 18660), az = rds32(r + 18664);
    u32 vx = rd32(r + 18672), vy = rd32(r + 18676), vz = rd32(r + 18680);
    for (int k = 0; k < 16; k += 4) wr32(old + k, rd32(r + 132 + k));
    s32 wallhit = 0;
    u32 ground_old = rd32(r + 204);
    u32 held = rd32(probe);
    wr32(r + 18656, 0); wr32(r + 18660, 0); wr32(r + 18664, 0);
    s32 fly = rds16(r + 62);
    if (rd32(r + 152) == 0)
        ground_old = CALL4(SBC2_GROUND_HEIGHT, old, (u32)(s32)rds16(r + 148), prev, 0);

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

    s32 ground = (s32)CALL4(SBC2_GROUND_PROBE, pos, (u32)(s32)rds16(r + 148), probe, 0);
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
        CALL2(SBC2_GROUND_HIT, probe, pos);
        ground = (s32)CALL4(SBC2_GROUND_PROBE, pos, (u32)(s32)rds16(probe + 20), probe, 0);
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
                CALL4(SBC2_COL_WALL, r, step_b, wall, 2);
                if (rds32(r + 18624) == -1) wr16(r + 18632, 0xFFFF);
            }
        }
    }

    if (wallhit == -2 || CALL3(SBC2_GROUND_CONTACT, r, prev, probe) != 0) { probe_restore(r); goto done; }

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
    wr32(r + 18672, nx); wr32(r + 18676, ny); wr32(r + 18688, spd); wr32(r + 18680, nz);
    wr32(probe + 8, rd32(pos + 4));
    CALL3(SBC2_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    if (rds16(prev + 20) != rds16(probe + 20)) {
        /* changement de segment : on le note (r +0, +20..+24, +4..+12) et on refait les bords spéciaux */
        u32 e = rd32(TRACK_SEGS) + 56 * (u32)(s32)rds16(probe + 20);
        wr32(r, e);
        wr16(r + 20, rd16(e + 12)); wr16(r + 22, rd16(e + 14)); wr16(r + 24, rd16(e + 16));
        wr32(r + 4, rd32(e)); wr32(r + 8, rd32(e + 4)); wr32(r + 12, rd32(e + 8));
        CALL3(SBC2_COLLIDE_SPECIAL, r, prev + 4, probe + 4);
    }
done:
    wr32(probe, held);
    wr32(probe + 24, (u32)-1);
    SP += 304;
    return ret;
}
static void sbc2_rider_move_(void) { V0 = sbc2_rider_move(A0, (s32)A1); }
#define COL_VERTS       0x8009AA50u   /* u32 : sommets (8 octets chacun) */
#define COL_FACES       0x8009AA54u   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_TIMER       0x8009AA60u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST        0x8009AA64u   /* s32 : plus grande distance trouvée */
#define COL_SEEN_N      0x8009AA74u   /* s32 : nombre de faces déjà traitées cette image */
#define COL_SEEN        0x8009AA78u   /* s32[64] : faces déjà traitées (-1 : libre) */

#define RATAN2          0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define SBC2_DIST2D     0x8008A6C0u   /* sbc2_dist2d(dx, dz) : longueur arrondie du vecteur */
#define SBC2_SEGMENT_CROSS 0x80073120u
#define SBC2_COL_TRIGGER   0x80072860u /* passage sur une face « point » (rider, pos, ancienne pos, point) */
#define SBC2_COL_WALL2     0x80074088u /* choc contre un bord des types 6 et 76 */

/* 0x80071C2C : collisions du déplacement du rider r de old à pos (vecteurs s32 x, y, z) avec les faces de son
 * segment de piste (liste de numéros de faces en +24 de la description du segment, nombre en +20) : faces
 * « point » (deux sommets égaux) : déclencheurs, une seule fois par image ; bords (types 1 à 19, 76) : choc,
 * passages (18 : entrée, 19 : sortie). Renvoie le type du bord heurté (0 : aucun). */
static u32 sbc2_collide(u32 r, u32 pos, u32 old, u32 arg) {
    SP -= 176;
    u32 f = SP, ptA = f + 24, ptB = f + 40, hit = f + 56, mv = f + 72, edge = f + 80;
    u16 hit_flag = 0;                                   /* bord de type 17 traversé dans le mauvais sens */
    u32 inside = rd32(r + 18624);
    u32 seg = rd32(r);
    u32 list = rd32(seg + 24);
    u16 cnt = rd16(seg + 20);
    s32 dx = (s32)(rd32(old) - rd32(pos)), dz = (s32)(rd32(old + 8) - rd32(pos + 8));
    wr16(mv, (u16)dx); wr16(mv + 2, 0);
    s16 dir = rds8(r + 18726);
    wr16(mv + 4, (u16)dz);
    u32 trig = r + 1844;                                /* dernier déclencheur : +46 délai, +48 face */
    if (rds16(r + 3164) == 0) CALL2(RATAN2, (u32)-(s32)(s16)dx, (u32)-(s32)(s16)dz);
    else CALL2(RATAN2, (u32)(s32)(s16)dx, (u32)(s32)(s16)dz);
    u32 len = CALL2(SBC2_DIST2D, (u32)(s32)rds16(mv), (u32)(s32)rds16(mv + 4));
    u32 x = len * 90000u;                               /* distance x 90000 / 170500 (division du compilateur) */
    s32 d = (s32)(((s64)(s32)x * 0x62666C8D) >> 48) - ((s32)x >> 31);
    if (d < rds32(COL_BEST) && dir <= 0) wr32(COL_BEST, (u32)d);
    u32 type_hit = 0;
    for (u32 i = 0; i < cnt; i++) {
        u32 fi = list + 2 * i;
        u32 face = rd32(COL_FACES) + rd16(fi) * 6;
        u32 va, vb;                                     /* sommets du bord, dans le sens de la course */
        if (rd32(SBC2_FX_PARAM) == (u32)-1) { va = rd16(face + 2); vb = rd16(face); }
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
            u32 res = CALL4(SBC2_COL_TRIGGER, r, pos, old, ptA);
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
        s32 side = (s32)CALL4(SBC2_SEGMENT_CROSS, ptA, ptB, pos, old);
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
        CALL4((type == 6 || type == 76) ? SBC2_COL_WALL2 : SBC2_COL_WALL, r, mv, edge, type);
    }
    if (type_hit == 0) {
        wr16(r + 18632, hit_flag);
        wr32(r + 18624, inside);
        u32 t = rd32(COL_TIMER);
        if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    }
    SP += 176;
    return type_hit;
}
static void sbc2_collide_(void) { V0 = sbc2_collide(A0, A1, A2, A3); }

#define SQUARE_ROOT12   0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe (1.0 = 4096) */
#define ROT_MATRIX_X    0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y    0x80020BACu   /* RotMatrixY(angle, m) */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets, exe) : matrice unité */
#define SBC2_FIND_SEGMENT   0x800708CCu   /* sbc2_findSegment(o) */
#define SBC2_ANIM_SET 0x80066D50u   /* sbc2_anim_set(m, n, mode, upto), sbc2_b.c */
#define SBC2_CAMERA_PUSH    0x800621C0u   /* sbc2_camera_push(cam, pos) */
#define SBC2_RIDER_STEP_A   0x8008B7E0u
#define SBC2_RIDER_STEP_B   0x800638C0u
#define SBC2_RIDER_STEP_C   0x8006D934u
#define SBC2_PARTICLES_EMIT 0x8007AB10u

/* sonde du sol sur la pile (cadre de l'appelant, 96 octets en f+24) : remise à l'état « rien trouvé » */
static void probe_reset(u32 f) {
    wr32(f + 28, 0); wr32(f + 32, 2048); wr32(f + 36, 0);
    wr16(f + 44, 0xFFFF); wr16(f + 46, 2);
    wr32(f + 100, 0); wr32(f + 48, 0); wr32(f + 108, 0); wr32(f + 104, 0);
}

/* 0x8007439C : mise à jour d'un rider à chaque image (r : rider ; seg, mode : passage aux objets du segment ;
 * flying = -1 : en l'air, la hauteur n'est pas reprise du sol). Position en r+44 (x, y, z), position précédente en
 * r+132 ; les trois dernières positions (88 octets chacune, r+40, r+128, r+216) sont décalées à la fin */
static void sbc2_rider_update(u32 r, u32 seg, u32 mode, s32 flying) {
    SP -= 160;
    u32 f = SP;
    u32 cam = rd32(r + 1752);
    wr32(r + 18656, 0); wr32(r + 18660, 0); wr32(r + 18664, 0);
    probe_reset(f);
    CALL1(SBC2_RIDER_STEP_A, r + 472);
    CALL1(SBC2_FIND_SEGMENT, r);
    u32 pos = r + 44, prev = r + 132;
    if (flying == -1) {
        /* vitesse horizontale : racine de la somme des carrés (composantes / 16 / 25 / 64) */
        s32 vx = ((rds32(r + 18672) >> 4) / 25) >> 6, vz = ((rds32(r + 18680) >> 4) / 25) >> 6;
        wr32(r + 18688, CALL1(SQUARE_ROOT12, (u32)vx * (u32)vx + (u32)vz * (u32)vz));
        CALL1(SBC2_RIDER_STEP_B, r);
        CALL1(SBC2_RIDER_STEP_C, r);
    } else {
        /* au sol : hauteur du sol sous le rider, par les deux sous-découpages ; la seconde est prise si elle est
         * plus basse que la première mais pas sous la hauteur actuelle */
        s32 h = (s32)CALL4(SBC2_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 24, 0);
        probe_reset(f);
        s32 h2 = (s32)CALL4(SBC2_GROUND_HEIGHT, pos, (u32)(s32)rds16(r + 60), f + 24, 1);
        if (rds16(f + 44) >= 0 && h2 < h && !(h2 < rds32(r + 48))) h = h2;
        wr32(pos + 4, (u32)h);
    }
    CALL2(SBC2_CAMERA_PUSH, cam, pos);
    CALL4(SBC2_ANIM_SET, r + 484, seg, mode, 0);
    u32 keep = rd32(r + 3204);
    wr32(r + 1732, seg);
    for (int i = 0; i < 32; i += 4) wr32(r + 396 + i, rd32(GS_IDMATRIX + i));
    for (int i = 0; i < 32; i += 4) wr32(r + 3180 + i, rd32(GS_IDMATRIX + i));
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), r + 396);      /* orientation du rider */
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3256), r + 3180);
    wr32(r + 3204, keep);
    wr32(r + 392, 0);
    wr32(r + 3176, 0);
    s16 st = rds16(r + 62);
    wr32(f + 16, (st <= 0 || st >= 3) ? 1 : 0);
    CALL4(SBC2_PARTICLES_EMIT, rd32(r + 18716), rd32(pos) - rd32(prev), rd32(pos + 4) - rd32(prev + 4),
          rd32(pos + 8) - rd32(prev + 8));
    for (int k = 0; k < 2; k++) {                                 /* historique : r+128 -> r+216, r+40 -> r+128 */
        u32 src = r + 128 - 88 * k, dst = src + 88;
        for (int i = 0; i < 88; i += 4) wr32(dst + i, rd32(src + i));
    }
    SP += 160;
}
static void sbc2_rider_update_(void) { sbc2_rider_update(A0, A1, A2, (s32)A3); }
#define SBC2_SLOT_CLEAR      0x80075AD0u
#define PLAYER_AUX_CUR  0x8009B980u   /* u32 : entrée de PLAYER_AUX du joueur en cours */

#define BZERO           0x80044D00u   /* bzero(p, n) */
#define REC_SIZE        15348u        /* enregistrement de la descente (dans le joueur, en +3276) */

/* 0x80075918 : prépare l'enregistrement de la descente du joueur p (REC_SIZE octets en p+3276, position de départ
 * start : 2 x s16) ; si src contient un enregistrement de la même piste avec le même paramètre, il est repris */
static void sbc2_record_init(u32 p, u32 start, u32 src) {
    SP -= 48;
    u32 rec = p + 3276;
    s16 track = rds16(rd32(SBC2_COURSE) + 20);
    wr32(p + 3272, 0);
    wr32(p + 3268, 0);
    CALL2(BZERO, rec, REC_SIZE);
    wr32(rec, 0);
    wr8(rec + 8, (u8)rd32(SBC2_FX_PARAM));
    wr8(rec + 9, (u8)track);
    wr16(rec + 10, rd16(start));
    wr16(rec + 14, 0); wr16(rec + 16, 0); wr16(rec + 18, 0);
    wr32(rec + 4, 0);
    wr16(rec + 12, rd16(start + 2));
    for (int i = 0; i < 6; i++) CALL1(SBC2_SLOT_CLEAR, rec + 20 + 52 * i);
    CALL1(SBC2_SLOT_CLEAR, p + 2140);
    wr32(p + 2136, rec + 20);
    /* rec + 332 + 4 i : somme des i premières valeurs de l'entrée du joueur dans PLAYER_AUX */
    u32 aux = rd32(PLAYER_AUX_CUR);
    for (int i = 0; i < 4; i++) {
        u32 e = rec + 4 * i;
        wr32(e + 332, 0);
        for (int j = 0; j < i; j++) wr32(e + 332, rd32(e + 332) + rd32(aux + 4 * j));
    }
    if (src && rd32(src) && (u32)rd8(src + 9) == (u32)(s32)rds16(rd32(SBC2_COURSE) + 20)
        && (u32)(s32)rds8(src + 8) == rd32(SBC2_FX_PARAM)) {
        for (u32 k = 0; k < REC_SIZE; k += 4) wr32(rec + k, rd32(src + k));
    }
    SP += 48;
}
static void sbc2_record_init_(void) { sbc2_record_init(A0, A1, A2); }
/* images de l'écran de course (tampons en RAM pour la mémoire vidéo) */
#define BUF_360         0x8009ABD8u   /* u32 : tampon de 360 octets */

/* pose les arguments 5 et suivants d'un appel dans le cadre (même cadre pour tous les appels, comme l'origine :
 * les mots non reposés restent ceux de l'appel précédent) */
static void stack_args(u32 frame, int n, const u32 *v) { for (int i = 0; i < n; i++) wr32(frame + 16 + 4 * i, v[i]); }

#define SBC2_SCREEN_SPRITE2_SET 0x80076ABCu

/* 0x80076688 : prépare les 18 sprites de l'écran de course (tampons BUF_360 / BUF_216) : image (u, v), palette
 * (cx, cy), taille, position à l'écran (par rapport au centre) ; le sprite 0 est teinté */
static void sbc2_hud2_init(void) {
    static const s16 s[18][9] = {
        /* u,   v,   cx,  cy,  w,   h,   x,    y */
        { 362, 400, 784, 460,  24, 16,  112,   96 }, { 376, 400, 880, 460,  16, 16, -112,   80 },
        { 428, 400, 976, 460,  16, 16, -132,  104 }, { 420, 256, 944, 460,  48, 12,   84, -112 },
        { 426, 292, 960, 460,  24,  8,   60,  -99 }, { 426, 300, 960, 460,  24,  8, -152,  -87 },
        { 426, 308, 960, 460,  24,  8, -152,  -78 }, { 412, 308, 960, 460,  24,  8, -152,  -69 },
        { 420, 292, 960, 460,  24,  8,   60,  -81 }, { 404, 304, 848, 460,  32, 12, -152, -100 },
        { 400, 388, 912, 460,  64, 12, -144,  -60 }, { 320, 176, 848, 467,  64, 12, -144, -100 },
        { 320, 228, 912, 467,  64, 12, -144, -100 }, { 352, 400, 832, 464,  40, 12,    0,    0 },
        { 320,   0, 768, 466,  40, 12, -152,  -87 }, { 330,   0, 784, 466,  64, 12, -152,  -74 },
        { 330, 112, 944, 466,  88, 24,   64, -120 }, { 336, 228, 928, 467, 108, 20,  -54,   24 } };
    SP -= 80;
    for (u32 n = 0; n < 18; n++) {
        const s16 *a = s[n];
        stack_args(SP, 6, (const u32[]){ (u32)a[3], (u32)a[4], (u32)a[5], (u32)(s32)a[6], (u32)(s32)a[7], 0 });
        CALL4(SBC2_SCREEN_SPRITE2_SET, n, (u32)a[0], (u32)a[1], (u32)a[2]);
        if (n == 0) {
            wr8(rd32(BUF_360) + 4, 44); wr8(rd32(BUF_360) + 5, 100); wr8(rd32(BUF_360) + 6, 60);
        }
    }
    SP += 80;
}
static void sbc2_hud2_init_(void) { sbc2_hud2_init(); }
#define LOAD_IMAGE    0x80029B7Cu   /* LoadImage(rect, pixels) */
#define CLUT_SAVE       0x8009AF58u   /* palettes gardées (2 x 64 octets : 16 couleurs en (768,455) et (784,455)) */

/* 0x80081230 : remet les deux palettes gardées par sbc2_clut_save : 1 = échangées, 2 = chacune à sa place, autre :
 * la première aux deux places */
static u32 sbc2_clut_restore(s16 mode) {
    SP -= 32;
    u32 r = SP + 16;
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    u32 a = CLUT_SAVE, b = CLUT_SAVE;
    if (mode == 1) a = CLUT_SAVE + 64;
    else if (mode == 2) b = CLUT_SAVE + 64;
    CALL2(LOAD_IMAGE, r, a);
    wr16(r, 784);
    u32 v = CALL2(LOAD_IMAGE, r, b);
    SP += 32;
    return v;
}
static void sbc2_clut_restore_(void)      { V0 = sbc2_clut_restore((s16)A0); }

/* 0x800812EC : même chose à partir de la seconde palette gardée : 1 = chacune à sa place, 2 = échangées, autre : la
 * seconde aux deux places */
static u32 sbc2_clut_restore2(s16 mode) {
    SP -= 32;
    u32 r = SP + 16;
    wr16(r, 768); wr16(r + 2, 455); wr16(r + 4, 16); wr16(r + 6, 1);
    u32 a = CLUT_SAVE + 64, b = CLUT_SAVE + 64;
    if (mode == 1) a = CLUT_SAVE;
    else if (mode == 2) b = CLUT_SAVE;
    CALL2(LOAD_IMAGE, r, a);
    wr16(r, 784);
    u32 v = CALL2(LOAD_IMAGE, r, b);
    SP += 32;
    return v;
}
static void sbc2_clut_restore2_(void)     { V0 = sbc2_clut_restore2((s16)A0); }
#define SET_POLY_FT3      0x80028E54u   /* libgpu SetPolyFT3(p) */
#define SET_POLY_FT4      0x80028EA4u   /* libgpu SetPolyFT4(p) */
#define CLIP_TRIANGLE_FT  0x80022AE8u   /* clip_tri_ft_project (v0..v2, uv0..uv2, tableau) */
#define SUBDIV_FT3_TOP    0x80024D90u   /* subdiv_ft3_top(p, face) : subdivision récursive (range ra en RAM) */
#define SBC2_POINTS_CLOSE 0x80087234u   /* -1 si les trois points tiennent dans 1024 x 512, sinon 0 */
#define GS_DIV          0x8005AE98u   /* u32 : subdivision (bits 9-11 de l'attribut) */
#define SCREEN_W        0x80059150u   /* s32 : largeur de l'écran */
#define SCREEN_H        0x80059158u   /* s32 : hauteur */
#define VIEW_CLIP       0x8009B9BCu   /* s32[4] : x0, y0, x1, y1 de l'écran (codes de sortie) */
#define SBC2_NEAR_Z     0x8009B98Cu   /* s32 : profondeur (OTZ) en deçà de laquelle une face n'est pas tracée
                                       * (VIEW_ARG0 : 1er argument de sbc2_set_view) */

/* copie de n octets (le code d'origine recopie mot à mot, aligné ou non) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* ================================================================== tri d'un objet proche de la caméra */

/* commandes du GTE (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */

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

/* ================================================================== triangles texturés plats sans éclairage (FT3) */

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
 * sommets) ; frame : cadre de 264 octets de sbc2_sort_ft3_nl ; rend la suite des paquets */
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
    if (otz < rds32(SBC2_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(SBC2_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            return CALLR2(0x8008779Cu, SUBDIV_FT3_TOP, out, scr);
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
            out = CALLR2(0x80087C8Cu, SUBDIV_FT3_TOP, out, scr);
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

/* 0x800873E0 : tri des triangles texturés plats sans éclairage d'un TMD (code 0x25) pour un objet proche, avec
 * découpe par le plan proche et rejet par les codes de sortie de l'écran ; rend la suite des paquets */
static u32 sbc2_sort_ft3_nl(u32 prim, u32 vert, u32 out, u32 n, u32 shift, u32 ot, u32 scr) {
    SP -= 264;
    u32 frame = SP;
    for (; n != 0; n--, prim += 28) out = sort_ft3_nl_one(prim, vert, out, shift, ot, scr, frame);
    SP += 264;
    return out;
}
static void sbc2_sort_ft3_nl_(void) {
    V0 = sbc2_sort_ft3_nl(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6));
}
#define SET_POLY_GT3      0x80028E7Cu   /* libgpu SetPolyGT3(p) */
#define SET_POLY_GT4      0x80028ECCu   /* libgpu SetPolyGT4(p) */
#define CLIP_TRIANGLE_GT  0x80023840u   /* même découpe avec UV et couleurs (v0..v2, uv0..uv2, rgb0..rgb2, tableau) ;
                                         * sommets rendus : +0 xyz, +16 z écran, +24 xy, +28 couleur, +32 UV */
#define TMD_DIV_GT3       0x80024B18u   /* triangles GT3 éclairés subdivisés (mêmes arguments + face de subdivision) */
#define SUBDIV_GT3_TOP    0x80025190u   /* subdiv_gt3_top(p, face) : subdivision récursive (range ra en RAM) */
#define GTE_NCCT  0x4B18043Fu      /* éclairage de 3 normales */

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
 * frame : cadre de 248 octets de sbc2_sort_gt3 ; rend la suite des paquets */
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
    if (otz < rds32(SBC2_NEAR_Z)) return out;                   /* trop proche */
    int clipped;
    if (flag >= 0) clipped = (s32)CALL3(SBC2_POINTS_CLOSE, scr, scr + 4, scr + 8) != -1;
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
            out = CALLR2(0x8008985Cu, SUBDIV_GT3_TOP, out, scr);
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

/* 0x80089058 : tri des triangles ombrés texturés éclairés d'un TMD (code 0x34) pour un objet proche : comme la
 * routine de libgs, avec découpe par le plan proche et rejet par les codes de sortie de l'écran ; la couleur de
 * base est un gris moyen. Le nombre de faces (5e argument, sur la pile de l'appelant) est décompté sur place.
 * Rend la suite des paquets. */
static u32 sbc2_sort_gt3(u32 prim, u32 vert, u32 norm, u32 out, u32 count_at, u32 shift, u32 ot, u32 scr) {
    SP -= 248;
    u32 frame = SP;
    for (; rd32(count_at) != 0; prim += 28) {
        out = sort_gt3_one(prim, vert, norm, out, shift, ot, scr, frame);
        wr32(count_at, rd32(count_at) - 1);
    }
    SP += 248;
    return out;
}
static void sbc2_sort_gt3_(void) {
    V0 = sbc2_sort_gt3(A0, A1, A2, A3, SP + 16, game_arg(5), game_arg(6), game_arg(7));
}
#define SBC2_ANIM_COMMAND   0x8008C2F8u   /* une commande d'animation (sbc2_de_sbc1_d.c) ; renvoie la suite */
#define SBC2_ANIM_UNDO      0x8008CD74u   /* même rôle pour sbc2_anim_group_undo (objets retirés, OBJ_DESPAWN) */

/* exécute le groupe de commandes d'animation keys (+2 : nombre, +4 : instant de départ) si l'instant
 * time est atteint ; renvoie la suite */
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
/* 0x8008C254 : groupe de commandes SBC2_ANIM_COMMAND (pose les objets d'une entrée, OBJ_SPAWN) */
static void sbc2_anim_group_(void) { V0 = anim_group(SBC2_ANIM_COMMAND, A0, A1, A2, A3, game_arg(4), game_arg(5)); }
/* 0x8008CCD0 : même code, commandes SBC2_ANIM_UNDO (retire les objets d'une entrée, OBJ_DESPAWN) */
static void sbc2_anim_group_undo_(void) { V0 = anim_group(SBC2_ANIM_UNDO, A0, A1, A2, A3, game_arg(4), game_arg(5)); }

const GameFn game_sbc2_f[] = {
    { 0x8005EC04, 84, 0x59A87281, sbc2_draw_objects_,       "sbc2_draw_objects",       0,      19148 },
    { 0x8005F0F8, 16, 0xA336292A, sbc2_reset_objects_,      "sbc2_reset_objects",      0,      154 },
    { 0x8005F138, 71, 0x0D248906, sbc2_rider_slide_sound_,   "sbc2_rider_slide_sound",   0,      1177 },
    { 0x80060130, 262, 0x243D997D, sbc2_init_rider_,       "sbc2_init_rider",         0,      3016 },
    { 0x80061F28, 166, 0xF467BD3D, sbc2_set_camera_mode_,  "sbc2_set_camera_mode",    0,      56 },
    { 0x800638C0, 242, 0x1668827D, sbc2_apply_gravity_,    "sbc2_apply_gravity",      0,      481 },
    { 0x80063C88, 156, 0xB14AF9C3, sbc2_limit_speed_,      "sbc2_limit_speed",        0,      98 },
    { 0x80063EF8, 109, 0xAA7207E6, sbc2_steer_velocity_,   "sbc2_steer_velocity",     OUT_V0, 194 },
    { 0x800640AC, 90, 0xD858BED5, sbc2_slope_average_,     "sbc2_slope_average",      OUT_V0, 733 },
    { 0x80064278, 105, 0xFB729882, sbc2_rider_nudge_,      "sbc2_rider_nudge",        0,      201 },
    { 0x8006441C, 105, 0x23B4E127, sbc2_rider_nudge_,      "sbc2_jump_push",          0,      239 },
    { 0x800650F4, 30, 0x94133409, sbc2_allocTrackBuffers_, "sbc2_allocTrackBuffers", OUT_V0 | OUT_AT, 194 },
    { 0x80065DAC, 79, 0xD6F2C201, sbc2_resetRider_,        "sbc2_resetRider",        0,      109 },
    { 0x80066F88,  2, 0xE723A58E, sbc2_nop,                "sbc2_nop",               0,      2 },
    { 0x8006B468,156, 0xCBB94B97, sbc2_readTrickCombos_,   "sbc2_readTrickCombos",   OUT_V0, 622 },
    { 0x8006CA80, 15, 0x12222AC5, sbc2_banner_sort_,          "sbc2_banner_sort",          0,      122 },
    { 0x80071334,147, 0x31794028, sbc2_groundContact_,     "sbc2_groundContact",     OUT_V0, 457 },
    { 0x8006D934, 571, 0xD336CD10, sbc2_rider_step_rail_, "sbc2_rider_step_rail", 0, 3241 },
    { 0x8006E330, 840, 0x3B97D958, sbc2_rider_move_, "sbc2_rider_move", OUT_V0, 2844 },
    { 0x80071C2C, 336, 0xA06D2253, sbc2_collide_, "sbc2_collide", OUT_V0, 494 },
    { 0x8007439C, 214, 0x8EE7B046, sbc2_rider_update_, "sbc2_rider_update", 0, 8141 },
    { 0x80075918, 110, 0xE57F1935, sbc2_record_init_,       "sbc2_record_init",        0,      61762 },
    { 0x80076688, 269, 0x9882F913, sbc2_hud2_init_, "sbc2_hud2_init", 0, 3491 },
    { 0x80081230, 47, 0x67AA000B, sbc2_clut_restore_,      "sbc2_clut_restore",      OUT_V0, 792 },
    { 0x800812EC, 47, 0xA89197FC, sbc2_clut_restore2_,     "sbc2_clut_restore2",     OUT_V0, 792 },
    { 0x800873E0, 713, 0x0D428ECD, sbc2_sort_ft3_nl_,     "sbc2_sort_ft3_nl",     OUT_V0, 3013 },
    { 0x80089058, 708, 0x24BE9717, sbc2_sort_gt3_,        "sbc2_sort_gt3",        OUT_V0, 13542 },
    { 0x8008C254,  41, 0xE2243522, sbc2_anim_group_,     "sbc2_anim_group",      OUT_V0, 11206 },
    { 0x8008CCD0,  41, 0x3EA601B5, sbc2_anim_group_undo_, "sbc2_anim_group_undo",  OUT_V0, 5812 },
    { 0 } };
