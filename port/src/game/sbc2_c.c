/* Overlay SBC2.BIN (autre programme de course, chargé à 0x8005AEA8 comme SBC1) : matrices du rider, tableau de bord
 * (chronos, flèche de direction, compteurs clignotants) et contrôle du rider en l'air. */
#include "../game.h"

/* --- fonctions de l'exe */
#define PUSH_MATRIX         0x8001FEACu   /* PushMatrix() */
#define POP_MATRIX          0x8001FF4Cu   /* PopMatrix() */
#define SCALE_MATRIX        0x8002007Cu   /* ScaleMatrix(m, VECTOR *v) */
#define SET_ROT_MATRIX      0x800201ACu   /* SetRotMatrix(m) */
#define ROT_TRANS_PERS      0x8002050Cu   /* RotTransPers(v, &sxy, &p, &flag) */
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) */
#define ROT_MATRIX_Z        0x80020D4Cu   /* RotMatrixZ(angle, m) */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_SET_LIGHT_MATRIX 0x8002E700u   /* GsSetLightMatrix(m) */
#define GS_SET_PROJECTION   0x8002EF10u   /* GsSetProjection(h) */
#define GS_SET_REF_VIEW2    0x8002F830u   /* GsSetRefView2(GsRVIEW2 *) */
#define GS_GET_LW           0x8002FFA4u   /* GsGetLw(coord, m) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, m) */
#define GS_SORT_OBJECT4J    0x800329D8u   /* GsSortObject4J(objet, ot, décalage, scratch) */
#define SPU_GET_KEY_STATUS  0x8003F714u   /* SpuGetKeyStatus(voix) : 0 éteinte, 1 en cours, 2, 3 relâchée */

/* --- fonctions de l'overlay (dessin du tableau de bord) */
#define SBC2_SCORE_OF_COURSE 0x800600C8u  /* convertit le total des figures en score selon la piste */
#define SBC2_HUD_MODE_LABEL  0x80076DB4u  /* affiche l'intitulé du mode (écran, x, y, mode) */
#define SBC2_HUD_COUNTER     0x80076FC4u  /* compteur des passages (écran, n) */
#define SBC2_HUD_BLINK_ITEM  0x80076D44u  /* élément du compteur clignotant (écran, décalage, a2, a3) */
#define SBC2_HUD_ICON_B      0x80076C70u
#define SBC2_HUD_NUMBER      0x80077928u  /* nombre à deux chiffres (table d'ordre, n, a2, x ; nombre de chiffres) */
#define SBC2_HUD_GAUGE_B     0x80077ED0u
#define SBC2_HUD_TIME_BIG    0x800780ECu  /* affiche le temps courant en grand */
#define SBC2_HUD_TIME_SMALL  0x8007886Cu  /* affiche un temps intermédiaire */
#define SBC2_HUD_TOTAL       0x800789DCu  /* affiche un total (écran, x, y, valeur ; couleur) */
#define SBC2_HUD_GAUGE       0x80078DF8u  /* jauge du tableau de bord */
#define SBC2_HUD_ANIM_ICON   0x80078E58u  /* icône animée (écran, x, y, a3 ; image) */
#define SBC2_DRAW_PRIMS_E078 0x8007E078u  /* dessin dans la table d'ordre (primitives prises à GS_PACKET_P) */
#define SBC2_DRAW_PRIMS_1D14 0x80081D14u
#define SBC2_DRAW_PRIMS_1E44 0x80081E44u
#define SBC2_DRAW_TEXT       0x8008AFC8u  /* écrit un texte (table d'ordre, police, texte, x ; y, …) */

/* --- variables de l'exe */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre du tampon de dessin (GsOUT_PACKET_P) */
#define GS_IDMATRIX     0x80059160u   /* MATRIX (32 octets) : matrice unité */
#define GS_WSMATRIX     0x80059220u   /* MATRIX : monde -> écran courante (GsWSMATRIX) */

/* --- variables de l'overlay */
#define SBC2_SCRATCH_IDX 0x8008EC0Cu  /* s32 : indice d'un mot du scratchpad passé au tri des objets */
#define SHADOW_TEXT     0x8009AA20u   /* texte du chrono vide */
#define TRACK_SEGS      0x8009B988u   /* pointeur : segments de la piste (56 octets : +0 x, +8 z, +12 s16[3] suivants) */
#define HUD_GAUGES      0x8009B9A0u   /* pointeur : jauges du tableau de bord (+4 n : par palier, +12, +48) */
#define HUD_SPRITE_A    0x8009BBC0u   /* s32 : numéro du premier sprite du tableau de bord */
#define SBC2_COURSE     0x8009BBFCu   /* u32 : description de la course (+20 s16 numéro de piste) */

/* table d'ordre de l'écran scr (GsOT : +4 début), entrée k */
static u32 ot_entry(u32 scr, u32 k) { return rd32(scr + 4) + 4 * k; }

/* ------------------------------------------------------------------ petites fonctions */

/* 0x8006ABD4 : matrices de rotation du rider (r + 396 : angles x, z, y) et de sa planche (r + 3180 : inclinaison
 * +3256 autour de l'axe tourné de +3260) ; garde la translation y de la planche */
static void sbc2_riderRotMatrices(u32 r) {
    u32 keep_ty = rd32(r + 3204);
    for (u32 k = 0; k < 32; k += 4) wr32(r + 3180 + k, rd32(GS_IDMATRIX + k));
    for (u32 k = 0; k < 32; k += 4) wr32(r + 396 + k, rd32(GS_IDMATRIX + k));
    u32 m = r + 396;
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 472), m);
    CALL2(ROT_MATRIX_Z, (u32)(s32)rds16(r + 476), m);
    CALL2(ROT_MATRIX_Y, (u32)(s32)rds16(r + 474), m);
    m = r + 3180;
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 474) - rds16(r + 3260)), m);
    CALL2(ROT_MATRIX_X, (u32)(s32)rds16(r + 3256), m);
    CALL2(ROT_MATRIX_Y, (u32)(rds16(r + 3260) - rds16(r + 474)), m);
    wr32(r + 3204, keep_ty);
    wr32(r + 3176, 0);
    wr32(r + 392, 0);
}
static void sbc2_riderRotMatrices_(void) { SP -= 32; sbc2_riderRotMatrices(A0); SP += 32; }

/* 0x8006AF14 : -1 si la voix est éteinte ou relâchée (SpuGetKeyStatus 0 ou 3), 0 si elle joue encore */
static u32 sbc2_voiceIsOff(u32 voice) {
    s32 st = (s32)CALL1(SPU_GET_KEY_STATUS, voice);
    return (st == 0 || st == 3) ? (u32)-1 : 0;
}
static void sbc2_voiceIsOff_(void) { SP -= 24; V0 = sbc2_voiceIsOff(A0); SP += 24; }

/* 0x8006BCF8 : affiche un temps en millièmes sous forme de secondes (99 au plus), à x - 120, sur deux chiffres */
static void sbc2_drawSeconds(u32 scr, u32 ms, u32 a2, u32 x) {
    u32 s = ms / 1000;
    if (s >= 100) s = 99;
    wr32(SP + 16, 2);
    CALL4(SBC2_HUD_NUMBER, ot_entry(scr, 3), s, a2, x - 120);
}
static void sbc2_drawSeconds_(void) { SP -= 32; sbc2_drawSeconds(A0, A1, A2, A3); SP += 32; }

/* 0x8006CABC : dessin dans l'entrée 3 de la table d'ordre (a2, drapeau = (5e argument == 1), a3) */
static void sbc2_drawPrims1E44(u32 scr, u32 a2, u32 a3, u32 arg4) {
    wr32(SP + 16, a3);
    wr32(GS_PACKET_P, CALL4(SBC2_DRAW_PRIMS_1E44, ot_entry(scr, 3), rd32(GS_PACKET_P), a2, arg4 == 1));
}
static void sbc2_drawPrims1E44_(void) {
    u32 arg4 = game_arg(4);
    SP -= 32; sbc2_drawPrims1E44(A0, A2, A3, arg4); SP += 32;
}

/* 0x8006CB00 : dessin dans l'entrée 3 de la table d'ordre (a, b, c, d) */
static void sbc2_drawPrimsE078(u32 scr, u32 a, u32 b, u32 c, u32 d) {
    wr32(SP + 16, c);
    wr32(SP + 20, d);
    wr32(GS_PACKET_P, CALL4(SBC2_DRAW_PRIMS_E078, ot_entry(scr, 3), rd32(GS_PACKET_P), a, b));
}
static void sbc2_drawPrimsE078_(void) {
    u32 arg4 = game_arg(4);
    SP -= 32; sbc2_drawPrimsE078(A0, A1, A2, A3, arg4); SP += 32;
}

/* 0x8006CB50 : dessin au début de la table d'ordre (a, b) */
static void sbc2_drawPrims1D14(u32 scr, u32 a, u32 b) {
    wr32(GS_PACKET_P, CALL4(SBC2_DRAW_PRIMS_1D14, rd32(scr + 4), rd32(GS_PACKET_P), a, b));
}
static void sbc2_drawPrims1D14_(void) { SP -= 24; sbc2_drawPrims1D14(A0, A1, A2); SP += 24; }

/* 0x8006CBC8 : jauge (a, b, x - 124, 5e argument + 96) puis l'élément qui l'accompagne (x, 5e argument) */
static void sbc2_drawGaugeB(u32 scr, u32 a, u32 b, u32 x, u32 y) {
    wr32(SP + 16, y + 96);
    CALL4(SBC2_HUD_GAUGE_B, ot_entry(scr, 3), a, b, x - 124);
    CALL3(SBC2_HUD_ICON_B, scr, x, y);
}
static void sbc2_drawGaugeB_(void) {
    u32 arg4 = game_arg(4);
    SP -= 40; sbc2_drawGaugeB(A0, A1, A2, A3, arg4); SP += 40;
}

/* 0x8006CC2C : -1 si le point à la hauteur +18696 au-dessus de l'origine locale (r) se projette dans l'écran
 * (x dans -179..179, y dans -119..149), 0 sinon */
static u32 sbc2_pointOnScreen(u32 r) {
    u32 v = SP + 16, sxy = SP + 24, p = SP + 32, flag = SP + 36;
    wr16(v, 0); wr16(v + 2, (u16)(0u - rd32(r + 18696))); wr16(v + 4, 0); wr16(v + 6, 0);   /* SVECTOR */
    wr32(sxy, rd32(v)); wr32(sxy + 4, rd32(v + 4));        /* (copie gardée telle quelle par l'origine) */
    u32 res = 0;
    CALL0(PUSH_MATRIX);
    CALL1(SET_ROT_MATRIX, GS_WSMATRIX);
    CALL4(ROT_TRANS_PERS, v, sxy, p, flag);
    if (rds32(flag) >= 0) {
        s32 sx = rds16(sxy), sy = rds16(sxy + 2);
        wr32(p, (u32)sx);
        wr32(flag, (u32)sy);
        if ((u32)(sx + 179) < 359 && (u32)(sy + 119) < 269) res = (u32)-1;
    }
    CALL0(POP_MATRIX);
    return res;
}
static void sbc2_pointOnScreen_(void) { SP -= 64; V0 = sbc2_pointOnScreen(A1); SP += 64; }

/* 0x8006CD30 : élément clignotant : *cnt compte les images (affiché pendant period images, caché pendant autant,
 * arrêté si négatif ; figé si hold) ; décalage ±150 proportionnel à value (|value| ramenée à 1024) */
static void sbc2_blinkItem(u32 scr, u32 cnt, u32 hold, s32 period, s32 value) {
    if (rds32(cnt) < 0) return;
    if (rds32(cnt) < period) {
        u32 k = value < 0 ? (u32)-150 : 150;
        u32 m = value < 0 ? 0u - (u32)value : (u32)value;
        if ((s32)m >= 1025) m = 1024;
        s32 prod = (s32)(k * m);
        if (prod < 0) prod += 1023;
        CALL4(SBC2_HUD_BLINK_ITEM, scr, (u32)(prod >> 10), hold, (u32)period);
    }
    if (hold == 0) {
        s32 n = rds32(cnt) + 1;
        wr32(cnt, (u32)n);
        if (n >= 2 * period) wr32(cnt, 0);
    }
}
static void sbc2_blinkItem_(void) {
    s32 value = (s32)game_arg(4);
    SP -= 32; sbc2_blinkItem(A0, A1, A2, (s32)A3, value); SP += 32;
}

/* 0x8006D0C0 : icône animée en bas à gauche (-152, 104) : *cnt tourne sur 48 images (augmente si step == 0),
 * 8 images de 6 */
static void sbc2_animIcon(u32 scr, u32 cnt, u32 frozen, u32 a3) {
    s32 n = rds32(cnt);
    if (frozen == 0) n++;
    n %= 48;
    wr32(SP + 16, (u32)(n / 6));
    CALL4(SBC2_HUD_ANIM_ICON, scr, (u32)-152, 104, a3);
    wr32(cnt, (u32)n);
}
static void sbc2_animIcon_(void) { SP -= 40; sbc2_animIcon(A0, A1, A2, A3); SP += 40; }

/* ------------------------------------------------------------------ flèche de direction (objet 3D du tableau de bord) */

/* 0x8006C0A4 : dessine la flèche qui montre la direction du segment de piste visé par le rider r (le plus avancé
 * de ses segments +148 et +20..+24, puis deux pas en avant dans la piste), vue de la caméra r + 1752 ; elle grandit
 * avec *grow (0 à 4096 en 12 images) ; angle borné à ±91 autour de prev quand la caméra garde son mode. Renvoie
 * l'angle affiché (12 bits). obj : objet à trier (+4 : sa GsCOORDINATE2). */
static u32 sbc2_drawArrow(u32 ot, u32 grow, u32 frozen, u32 r, u32 obj, s32 prev, s32 mode, u32 shift) {
    u32 view = SP + 16, m = SP + 48, scale = SP + 80;
    u32 cam = rd32(r + 1752);
    s32 cam_mode = rds16(cam), cam_mode2 = rds16(cam + 2);
    /* GsRVIEW2 : point de vue (0, 0, 512) vers l'origine */
    wr32(view + 0, 0); wr32(view + 4, 0); wr32(view + 8, 512);
    for (u32 k = 12; k < 32; k += 4) wr32(view + k, 0);
    wr32(0, 0);                                    /* l'origine écrit à l'adresse 0 (registre encore nul) */
    CALL1(GS_SET_PROJECTION, 400);
    CALL1(GS_SET_REF_VIEW2, view);
    /* segment visé */
    s32 seg = rds16(r + 148);
    for (u32 k = 0; k < 3; k++) { s32 v = rds16(r + 20 + 2 * k); if (seg < v) seg = v; }
    for (int pass = 0; pass < 2; pass++) {
        u32 s = rd32(TRACK_SEGS) + 56 * (u32)seg;
        for (u32 k = 0; k < 3; k++) { s32 v = rds16(s + 12 + 2 * k); if (seg < v) seg = v; }
    }
    u32 s = rd32(TRACK_SEGS) + 56 * (u32)seg;
    s32 ang = (s32)CALL2(RATAN2, rd32(r + 132) - rd32(s), rd32(r + 140) - rd32(s + 8));
    ang -= rds16(cam + 46);
    if (cam_mode == 1 || cam_mode == 5) {
        if (rds16(r + 3164) != 0) ang += 2048;
        ang -= rds16(r + 474);
    }
    s32 a = (s32)((u32)(-ang) << 20) >> 20;
    if (cam_mode != cam_mode2) prev = a;
    s32 d = (s32)((u32)(a - prev) << 20) >> 20;
    if (d > 91) a = prev + 91;
    else if (d < -91) a = prev - 91;
    a = (s32)((u32)a << 20) >> 20;
    /* matrices de l'objet */
    u32 coord = rd32(obj + 4);
    for (u32 k = 0; k < 32; k += 4) wr32(coord + 4 + k, rd32(GS_IDMATRIX + k));
    CALL2(ROT_MATRIX_Z, (u32)a, coord + 4);
    CALL2(ROT_MATRIX_X, 648, coord + 4);
    wr32(coord, 0);
    CALL2(GS_GET_LW, coord, m);
    CALL1(GS_SET_LIGHT_MATRIX, m);
    s32 g = rds32(grow), sc;
    s32 full = 0;
    if (g > 0) {
        sc = (s32)((u32)g * 352);
        if (sc >= 4097) { sc = 4096; full = -1; }
    } else {
        wr32(grow, 0);
        sc = 0;
    }
    wr32(scale, (u32)sc); wr32(scale + 4, (u32)sc); wr32(scale + 8, (u32)sc);
    CALL2(SCALE_MATRIX, coord + 4, scale);
    wr32(coord + 24, 3);
    wr32(coord + 28, (u32)-80);
    wr32(coord, 0);
    CALL2(GS_GET_LS, coord, m);
    CALL1(GS_SET_LS_MATRIX, m);
    CALL4(GS_SORT_OBJECT4J, obj, ot, shift, 0x1F800000u + 4 * rd32(SBC2_SCRATCH_IDX));
    if (frozen == 0) {
        if (mode != -1) wr32(grow, rd32(grow) - 1);          /* rétrécit */
        else if (full == -1) wr32(grow, 25);
        else if (rds32(grow) < 25) wr32(grow, rd32(grow) + 1);
    }
    CALL1(GS_SET_PROJECTION, rd16(cam + 10));
    return (u32)a;
}
static void sbc2_drawArrow_(void) {
    u32 obj = game_arg(4), prev = game_arg(5), mode = game_arg(6), shift = game_arg(7);
    SP -= 144;
    V0 = sbc2_drawArrow(A0, A1, A2, A3, obj, (s32)prev, (s32)mode, shift);
    SP += 144;
}

/* ------------------------------------------------------------------ tableau de bord de la course */

/* somme des points (+20) de n figures de 52 octets */
static u32 tricks_total(u32 list, s32 n) {
    u32 s = 0;
    for (s32 k = 0; k < n; k++) s += rd32(list + 52 * (u32)k + 20);
    return s;
}

/* 0x8006CDEC : tableau de bord de la course : temps (times : n temps de passage cumulés), total des figures
 * (list, nlist), selon mode (0 : course ; 2, 3, 4 : épreuves à points ; -1, 1, 5 : rien) ; puis jauge et compteur.
 * Même chose que sbc1_drawRaceHud, sans le total des figures en mode course. */
static void sbc2_drawRaceHud(u32 scr, u32 times, s32 n, u32 list, s32 nlist, s32 x, s32 y, s32 mode, u32 extra) {
    s32 last = n < 4 ? n : 3;
    if (mode == 2 || mode == 3 || mode == 4) {
        u32 score;
        if (mode == 2) score = extra;
        else if (mode == 3) score = tricks_total(list, nlist);
        else score = CALL4(SBC2_SCORE_OF_COURSE, (u32)(s32)rds16(rd32(SBC2_COURSE) + 20), tricks_total(list, nlist),
                           rd32(times + 4 * (u32)last) - rd32(times), extra);
        wr32(SP + 16, (u32)-1);
        CALL4(SBC2_HUD_TOTAL, scr, (u32)(x - 152 - 8), (u32)(y - 47), score);
        CALL4(SBC2_HUD_MODE_LABEL, scr, (u32)(x - 152), (u32)(y - 60), (u32)mode);
    } else if (mode != -1 && mode != 1 && mode != 5) {
        CALL4(SBC2_HUD_TIME_BIG, scr, (u32)(x - 118), (u32)(y - 100), rd32(times + 4 * (u32)last) - rd32(times));
        s32 tx = -124, ty = -87;
        for (int k = 0; k < 3; k++, times += 4, ty += 9) {
            if (k < last || n >= 4)
                CALL4(SBC2_HUD_TIME_SMALL, scr, (u32)tx, (u32)ty, rd32(times + 4) - rd32(times));
            else {                                  /* passage pas encore atteint : chrono vide */
                wr32(SP + 16, (u32)ty);
                wr32(SP + 20, 0);
                CALL4(SBC2_DRAW_TEXT, ot_entry(scr, 3), rd32(HUD_SPRITE_A), SHADOW_TEXT, (u32)tx);
            }
        }
        CALL4(SBC2_HUD_MODE_LABEL, scr, (u32)-152, (u32)ty, (u32)mode);
    }
    if (mode != -1) {
        s32 g = last - 1;
        if (g < 0) g = 0;
        u32 gauges = rd32(HUD_GAUGES);
        wr32(SP + 16, rd32(gauges + 4 * (u32)g));
        wr32(SP + 20, rd32(gauges + 48));
        CALL4(SBC2_HUD_GAUGE, scr, 84, (u32)-99, rd32(gauges + 12));
        CALL2(SBC2_HUD_COUNTER, scr, (u32)n);
    }
}
static void sbc2_drawRaceHud_(void) {
    s32 nlist = (s32)game_arg(4), x = (s32)game_arg(5), y = (s32)game_arg(6), mode = (s32)game_arg(7);
    u32 extra = game_arg(8);
    SP -= 80;
    sbc2_drawRaceHud(A0, A1, (s32)A2, A3, nlist, x, y, mode, extra);
    SP += 80;
}

/* ================================================================== contrôle du rider (sbc2_playerAirControl)
 *
 * Même code que sbc1_playerAirControl (sbc1_g2.c, voir la description des champs du rider), avec le bloc du rider de
 * SBC2 : les champs à partir de +2056 sont 16 octets plus loin que dans SBC1 (+2140 saut en cours, +3136 réglages de
 * la planche, +3140 inclinaison, +3146 figures, +3164 sens inversé, +3172 commande avant / arrière, +3256 angles de
 * la planche, +18672.. vitesse, +18702 grab, +18722 état du grab, +18726 sens, +18727 joueur humain, +18728 données
 * du joueur). Différences : pas de délai +1906 au début ; voix des figures et des chutes décalées de 2 et
 * échantillons propres à SBC2 ; angles x / z du rider posés autrement à la fin (moitié des angles pour les
 * matrices, inclinaison du grab possible). */

/* ---- fonctions de l'exe ---- */
#define CMDQ_ADD             0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */
#define SQUARE_ROOT0         0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define RAND                 0x80044D30u   /* rand() */
/* ---- fonctions de l'overlay ---- */
#define SBC2_APPLY_GRAVITY   0x800638C0u   /* pesanteur (r) */
#define SBC2_LIMIT_SPEED     0x80063C88u   /* vitesse limitée (r, ralentir, moitié, a3 ; 2 mots de pile) */
#define SBC2_STEER_VELOCITY  0x80063EF8u   /* la vitesse suit le cap (r, virage maximal, diviseur) */
#define SBC2_SLOPE_AVERAGE   0x800640ACu   /* (pente avant << 16) | pente de côté sous le rider (r) */
#define SBC2_JUMP_START      0x80064214u   /* départ du saut (r, 0 : saut, 1 : petit saut) */
#define SBC2_RIDER_NUDGE     0x80064278u   /* (r, direction) */
#define SBC2_JUMP_PUSH       0x8006441Cu   /* poussée du saut (r, 0) */
#define SBC2_ANIM_SET        0x80066D50u   /* pose une animation (bloc r + 484, numéro, mode, vitesse) */
#define SBC2_RIDER_STATS     0x80066F90u   /* caractéristiques de conduite du rider pour une classe */
#define SBC2_RIDER_MATRICES  0x8006ABD4u   /* sbc2_riderRotMatrices(r), plus haut */
#define SBC2_PLAY_VOICE      0x8006AF74u   /* joue l'échantillon n (n >= 0) */
#define SBC2_SAY             0x8006AFB8u   /* voix du rider (numéro, jeu de voix) */
#define SBC2_JUMP_SCORE      0x8006AFE0u   /* note du saut qui se termine (r, saut) */
#define SBC2_READ_TRICKS     0x8006B468u   /* figure faite (ou tenue) aux boutons (r, figure en cours), 0 sinon */
#define SBC2_RIDER_AXES      0x8006B6D8u   /* commandes analogiques (r, joueur) */
#define SBC2_GRAB_STEP       0x8006BA54u   /* grab en cours (r) */
#define SBC2_RIDER_STEP_RAIL 0x8006D934u   /* avance le rider (r) */
#define SBC2_CAMERA_PUSH     0x800621C0u   /* (caméra, position) */
#define SBC2_PARTICLES_EMIT  0x8007AB10u   /* traînée de particules (groupe, dx, dy, dz ; 1 mot de pile) */
#define SBC2_SET_ROTATION    0x8008B7E0u   /* nouvelle rotation courante (angles), matrices remises à l'identité */
/* ---- variables ---- */
#define KEYMAP          0x800913C4u   /* u16[] : masque de boutons de chaque commande du rider (décalages ci-dessous) */
#define KEY_UP          0
#define KEY_DOWN        2
#define KEY_LEFT        4
#define KEY_RIGHT       6
#define KEY_JUMP        10
#define KEY_CARVE       12
#define KEY_DEBUG_A     20            /* avec KEY_DEBUG_B : remet à zéro trois variables de la course */
#define KEY_GRAB_B      22
#define KEY_GRAB_A      26
#define KEY_DEBUG_B     30
#define SPIN_MULT_X     0x8008DC10u   /* s32 : multiplicateur du virage sans KEY_CARVE */
#define SPIN_MULT_Y     0x8008DC14u   /* s32 : multiplicateur du virage avec KEY_CARVE */
#define TRICK_LINKS     0x8008F350u   /* (s16 figure, s16 figure qui peut l'enchaîner), fini par 0 */
#define JUMP_VOICES     0x8008F3D4u   /* s16[3] : voix au départ d'un saut */
#define RACE_FLAGS      0x8009B984u   /* u32 : drapeaux d'état de la course */
#define RACE_VAR_1018   0x8009BBD8u
#define RACE_VAR_1078   0x8009BC40u

/* variables locales de sbc2_playerAirControl (dans le code d'origine : registres s1..s7, fp et cadre de pile) */
typedef struct {
    u32 r, trig, ext, stats, jump;    /* rider, r + 1844, r + 484, r + 1756, r + 2140 */
    u32 arg1, arg2;
    u32 pad, prev;                    /* boutons tenus, boutons de l'image précédente */
    u32 cam, board;                   /* r + 1752, r + 3136 */
    s16 dir; u16 human, voice;        /* +18726, +18727, jeu de voix du joueur */
    s32 anim, anim_q, anim_r;         /* animation (ramenée sous 44), (anim - 38) / 2 et reste */
    s32 speed;                        /* +18688 à l'entrée */
    s32 slot;                         /* +3158 */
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
        wr32(r + 18692, rd32(r + 18688));
        if (rds16(r + 18720) != 0 && rds16(rd32(r + 1752)) != 3) wr16(r + 3294, (u16)(rd16(r + 3294) + 1));
    }
    if (rd8(r + 18727) != 0) CALL2(CMDQ_ADD, 7, rd8(r + 18727));
}

/* vitesse (x, y, z et horizontale) ramenée à 35 % */
static void speed_cut(u32 r) {
    for (u32 o = 18672; o <= 18688; o += o == 18680 ? 8 : 4) wr32(r + o, (u32)(mul(rds32(r + o), 35) / 100));
}

/* entrée : variables locales, rotation, figure lue aux boutons */
static void air_begin(Air *a) {
    u32 r = a->r;
    a->save_ax = rd16(r + 472);
    a->slot = rds16(r + 3158);
    a->spin_x = rds32(r + 1824);
    a->dir = rds8(r + 18726);
    a->spin_y = rds32(r + 1828);
    a->zone30 = rds16(r + 1840) == 30 ? -1 : 0;
    a->cam = rd32(r + 1752);
    a->board = rd32(r + 3136);
    a->human = rd8(r + 18727);
    a->voice = rd8(rd32(r + 18728) + 3);
    a->speed = rds32(r + 18688);
    a->pad = rd32(r + 40);
    a->prev = rd32(r + 128);
    a->crashed = 0; a->blend = 1; a->anim_speed = 0; a->turn = 0; a->dang = 0; a->anim_id = 36;
    u16 st = rd16(r + 3262), grab = rd16(r + 18702);
    wr32(r + 64, 0);
    wr16(r + 18632, 0);
    wr16(r + 3264, st);
    wr16(r + 18704, grab);
    wr32(a->trig + 8, rd32(a->trig + 4));
    wr16(r + 472, 0); wr16(r + 476, 0);
    CALL1(SBC2_SET_ROTATION, r + 472);
    s32 an = rds32(a->ext + 1248);
    if (an >= 44) an -= 42;
    a->anim = an;
    a->anim_q = (an - 38) / 2;
    a->anim_r = (an - 38) % 2;
    a->trick = (s32)CALL2(SBC2_READ_TRICKS, r, (u32)(s32)rds16(r + 4 * (u32)a->slot + 3146));
    wr16(r + 1984, (u32)(s32)rds16(r + 3164) != rd32(r + 3168) ? 0xFFFF : 0);
}

/* commande avant / arrière (+3172 : durée de l'appui, signée) */
static void air_pitch_input(Air *a) {
    u32 r = a->r, st = rd16(r + 26);
    if ((a->pad & key(KEY_CARVE)) || st == 1 || st == 2) { wr32(r + 3172, 0); return; }
    if (rds16(r + 62) != 0) return;
    s32 v = rds32(r + 3172);
    if (a->pad & key(KEY_UP)) wr32(r + 3172, (u32)(v < 0 ? 1 : v + 1));
    else if (a->pad & key(KEY_DOWN)) wr32(r + 3172, (u32)(v > 0 ? -1 : v - 1));
    else wr32(r + 3172, 0);
}

/* poussées du saut (sauf zone A 30 ou trop vite) */
static void jump_push(Air *a) {
    if (a->zone30 == 0 && a->speed <= 0x8FC8) { CALL2(SBC2_JUMP_PUSH, a->r, 0); CALL2(SBC2_JUMP_PUSH, a->r, 0); }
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
            CALL2(SBC2_JUMP_START, r, 0);
            wr16(r + 28, 0xFFFF);
            if (a->dir <= 0) CALL2(CMDQ_ADD, 3, a->human);
        }
        wr16(r + 62, 2);
        if (rd32(trig + 20) != 0 || rd32(trig + 16) != 0) {
            s32 k = (s32)CALL0(RAND) % 3;
            s16 n = rds16(JUMP_VOICES + 2 * (u32)k);
            if (a->dir == 0 && a->human != 0) CALL2(SBC2_SAY, (u32)(s32)n, a->voice);
        }
        break;
    case 4:                                         /* petit saut */
        jump_push(a);
        CALL2(SBC2_JUMP_START, r, 1);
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
    CALL1(SBC2_APPLY_GRAVITY, r);
    u32 half = 0;
    if (rd32(a->stats + 64) != 0) half = rds16(r + 1984) != 0 ? (u32)-1 : 0;
    wr32(SP + 16, a->arg1); wr32(SP + 20, a->arg2);
    CALL4(SBC2_LIMIT_SPEED, r, (u32)(s32)rds16(r + 62), half, (a->pad ^ a->prev) & key(KEY_JUMP));
    if (rds16(r + 62) == 0 && rds16(r + 18702) == 3) {
        s32 deg = (s32)((u32)(s32)rds16(r + 18708) << 12) / 360;
        if (iabs32(deg) >= 854) {
            CALL2(SBC2_RIDER_NUDGE, r, 0);
            wr16(r + 18702, 0);
            crash_start(r, 3, 0);
        }
    }
    CALL1(SBC2_RIDER_STEP_RAIL, r);
    CALL2(SBC2_RIDER_AXES, r, 0);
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
        if (rds16(r + 3140) >= 0 && (a->pad & key(KEY_RIGHT)) && !(a->prev & key(KEY_LEFT))) {
            if (a->spin_y > 0) {
                s32 t = mul(a->spin_y, rds32(SPIN_MULT_Y));
                a->turn = t < 137 ? t : 136;
            }
            a->spin_y++;
        } else if (a->spin_y > 0) a->spin_y = 0;
        if (rds16(r + 3140) <= 0 && (a->pad & key(KEY_LEFT)) && !(a->prev & key(KEY_RIGHT))) {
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
        if (rds16(r + 3140) >= 0 && (a->pad & key(KEY_RIGHT)) && !(a->prev & key(KEY_LEFT))) {
            if (a->spin_x > 0) {
                s32 t = mul(a->spin_x, rds32(SPIN_MULT_X));
                s32 lim = turn_limit(a);
                a->turn = lim < t ? lim : t;
            }
            a->spin_x++;
        } else if (a->spin_x > 0) a->spin_x = 0;
        if (rds16(r + 3140) <= 0 && (a->pad & key(KEY_LEFT)) && !(a->prev & key(KEY_RIGHT))) {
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
        if (rds16(r + 3164) == 0) side = -side;
        if ((side < 0 && a->turn < 0) || (side > 0 && a->turn > 0)) {
            s32 m = iabs32(side);
            if (m >= 513) m = 512;
            a->turn += mul(a->turn, m) >> 9;
        }
        if (rds32(r + 3172) < 0) a->turn >>= 2;
    } else {
        s32 v = rds32(trig + 20);
        if (v != 0) {
            s32 t = mul(v, 35) / 25;
            if ((u32)(t + 100) >= 201) t = ssqrt(t);
            else t /= 10;
            s32 p = mul(t, rds32(a->board + 4));
            t = (p < 0 ? p + 4095 : p) >> 12;
            a->turn += rds16(r + 3256) != 0 ? t * 12 : t * 28;
            v = rds32(trig + 20);
            if (v > 0 && a->turn < 0) a->turn = 1;
            else if (v <= 0 && a->turn > 0) a->turn = -1;
            s32 acc = (s32)(rd32(r + 1956) + (u32)a->turn);
            wr32(r + 1956, (u32)acc);
            wr32(trig + 28, (u32)((acc + 512) >> 11));
        }
    }
    if (rds16(r + 18702) == 0) wr16(r + 474, (u16)(rd16(r + 474) + (u32)a->turn));
    if (rds16(r + 62) != 0) {
        s32 v = rds32(trig + 16);
        if (v != 0) {
            s32 t = ssqrt(mul(v, 33) / 25);
            s16 rev = rds16(r + 3164);
            if (rev != 0) t = -t;
            s32 p = mul(t * 12, rds32(a->board + 4));
            a->dang = (p < 0 ? p + 4095 : p) >> 12;
            s32 acc = rds32(r + 1960);
            acc = rev != 0 ? acc - a->dang : acc + a->dang;
            wr32(r + 1960, (u32)acc);
            wr32(trig + 24, (u32)(acc >= 0 ? (acc + 1024) >> 12 : -((-(acc - 1024)) >> 12)));
        }
        wr16(r + 3256, (u16)(rd16(r + 3256) + (u32)a->dang));
    }
    wr16(r + 3256, (u16)sign12(rds16(r + 3256)));
    if (rds16(r + 62) == 0 && rds16(r + 18702) == 0) {
        if (a->pad & key(KEY_CARVE)) CALL3(SBC2_STEER_VELOCITY, r, rd32(a->stats + 52), rd32(a->stats + 56));
        else CALL3(SBC2_STEER_VELOCITY, r, rd32(a->stats + 44), rd32(a->stats + 48));
    }
}

/* virage interdit (chute, élan, grab…) : la vitesse suit le cap ; délai +44 */
static void air_no_turn(Air *a) {
    u32 r = a->r;
    a->spin_x = 0; a->spin_y = 0;
    if (rds16(r + 62) != 0) return;
    u32 fwd = (a->pad & key(KEY_CARVE)) ? CALL3(SBC2_STEER_VELOCITY, r, rd32(a->stats + 52), rd32(a->stats + 56))
                                         : CALL3(SBC2_STEER_VELOCITY, r, rd32(a->stats + 44), rd32(a->stats + 48));
    if ((rds16(r + 3164) != 0) == (fwd != 0)) wr16(a->trig + 44, (u16)(rd16(a->trig + 44) - 1));
    else wr16(a->trig + 44, 15);
}

/* inclinaison (+3140) par la croix, bornée par la planche */
static void air_lean(Air *a) {
    u32 r = a->r;
    s32 lean = rds16(r + 3140);
    if ((a->pad & key(KEY_LEFT)) && lean <= 0) lean--;
    else if (a->pad & key(KEY_RIGHT)) lean++;
    else if (lean != 0) lean += lean > 0 ? -1 : 1;
    s32 lim = rds16(a->board + 12);
    if (lim < lean) lean = lim;
    else if (lean < -lim) lean = -lim;
    wr16(r + 3140, (u16)lean);
}

/* réception (contact avec le sol) : chute si la figure n'est pas finie, si le rider tourne trop ou si la planche
 * est en travers ; note du saut ; fin des rotations */
static void ground_land(Air *a) {
    u32 r = a->r, trig = a->trig, jump = a->jump;
    if (rd32(a->ext + 1256) != 3 && (u32)(a->anim - 23) < 13) {     /* figure pas finie */
        wr16(r + 474, (u16)a->turn);
        wr32(r + 2084, 60);
        if (a->crashed == 0) { crash_start(r, 3, 0); a->crashed = -1; }
    }
    s32 sp = rds32(r + 18688);
    if (rds16(r + 3142) >= 31 && rds32(a->stats + 40) < sp) {        /* long saut, rapide */
        s32 m = iabs32(a->dang);
        if (m >= 1025) m = 2048 - m;
        m += rds16(a->board + 8);
        if (m >= rds32(a->stats + 60)) {                            /* reçu de travers */
            wr32(r + 2084, 60);
            if (a->crashed == 0) { crash_start(r, 3, 0); a->crashed = -1; }
            wr16(r + 474, (u16)a->turn);
            speed_cut(r);
        }
        wr16(r + 3144, 0);
    } else wr16(r + 3144, 0xFFFF);
    if (rds16(trig + 12) != 0 || (u16)(rd16(r + 3256) + 1024) >= 2049) {   /* bascule, ou planche à l'envers */
        wr32(r + 2084, 60);
        if (a->crashed == 0) {
            s16 tip = rds16(trig + 12);
            if (tip != 0) crash_start(r, 1, tip > 0 ? 2 : 1);
            else crash_start(r, 3, 0);
            a->crashed = -1;
        }
        wr16(r + 474, (u16)a->turn);
        speed_cut(r);
    }
    wr32(jump + 20, CALL2(SBC2_JUMP_SCORE, r, jump));
    if (rd32(r + 2196) != 0) {
        if (rd32(trig + 4) != 0) wr32(r + 2012, (u32)-1);
        else if (rd8(jump + 4) != 0 || rds16(jump + 10) != 0 || rds16(jump + 12) != 0) wr32(r + 2012, 1);
        else { wr32(r + 2012, 0); wr32(jump + 20, 0); wr16(jump + 38, 0); }
        wr32(r + 1968, 90);
        wr16(r + 1972, 0xFC00);
        s16 n = rds16(r + 2194);
        if (n < rds16(r + 2192) && rd32(r + 2136) != 0) {
            if (a->dir >= 0) {                                       /* saut noté dans la table */
                u32 dst = rd32(r + 2136) + 52 * (u32)(s32)n;
                for (u32 k = 0; k < 52; k += 4) wr32(dst + k, rd32(jump + k));
                wr16(trig + 56, (u16)(rd16(trig + 56) + rd32(jump + 20)));
            }
            wr16(r + 2194, (u16)(rd16(r + 2194) + 1));
            wr32(r + 2008, 0); wr32(r + 2076, 0);
        }
        wr32(r + 2196, 0);
    }
    wr16(r + 1986, 0);
    wr32(trig + 32, 0); wr32(trig + 20, 0); wr32(trig + 16, 0);
    wr16(r + 3256, 0);
    wr32(r + 1956, 0); wr32(r + 1960, 0);
    wr16(r + 26, 0);
    wr16(trig + 42, 0xFFFF); wr16(trig + 40, 0xFFFF);
    for (u32 i = 0; i < 2; i++)
        for (u32 j = 0; j < 2; j++) wr16(r + 1918 + 24 * i + 12 * j, 0);
    wr16(r + 18700, 0);
    if (rds16(r + 150) == 2) wr32(a->cam + 400, 30);
    wr16(r + 1838, (u16)CALL2(SBC2_RIDER_STATS, a->stats, (u32)(s32)rds16(r + 1836)));
    s32 vol = rds16(r + 3142) * 4 + 48;
    if (vol >= 256) vol = 255;
    if (a->dir <= 0 && a->human != 0) CALL2(CMDQ_ADD, rd32(a->stats + 76), (u32)vol);
}

/* au sol : figures et temps en l'air remis à zéro */
static void ground_reset(Air *a) {
    u32 r = a->r;
    if (rd32(r + 18624) != 0 && rd32(r + 328) == 0) wr16(r + 18632, 0xFFFF);
    a->slot = 0;
    wr32(r + 2072, 0);
    wr16(r + 3142, 0);
    wr16(r + 3160, 0);
    for (u32 i = 0; i < 2; i++) { wr16(r + 3146 + 4 * i, 0); wr16(r + 3148 + 4 * i, 0); wr16(r + 3154 + 2 * i, 0); }
    wr16(r + 3260, rd16(r + 474));
}

/* au sol : saut demandé, rider à rebours (le sens s'inverse), réception d'un saut */
static void air_ground(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (rds16(r + 18722) == 0 && pressed(a, KEY_JUMP)) wr16(r + 26, 1);
    if ((u32)(a->dang + 1024) < 2049) wr16(trig + 44, 15);
    else if (rds16(r + 150) == 0) wr16(trig + 44, (u16)(rd16(trig + 44) - 1));
    else if (rd32(trig) != 4) {
        wr16(r + 3164, rds16(r + 3164) == 0 ? 42 : 0);
        a->turn -= 2048;
        wr16(r + 1984, (u16)~rd16(r + 1984));
    }
    if (rds16(trig + 44) <= 0 && rds32(a->stats + 40) / 2 < a->speed && rd32(a->ext + 1256) != 3) {
        wr16(r + 3164, rds16(r + 3164) == 0 ? 42 : 0);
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
        if (rds16(r + 18722) == 0) { wr16(r + 26, 3); wr16(r + 28, 0xFFFF); }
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
        wr8(jump + 1, (u32)(s32)rds16(r + 3164) != rd32(r + 3168) ? 0x28 : 0);
    }
    if (a->dir < 0 && rd32(r + 2196) != 0) {
        s16 n = rds16(r + 2194);
        if (n < rds16(r + 2192) && rd32(r + 2136) != 0) {
            wr16(r + 2194, (u16)(n + 1));
            wr32(r + 2008, 0); wr32(r + 2076, 0);
        }
        wr32(r + 2196, 0);
    }
    if (rds16(r + 26) != 3) wr16(r + 26, 0);
    if (a->anim == 6) { wr16(trig + 42, 0xFFFF); wr16(trig + 40, 0xFFFF); }
    wr32(r + 2072, (u32)-1);
    if (rds16(r + 18702) == 0) wr16(r + 3142, (u16)(rd16(r + 3142) + 1));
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
        if (talk && a->anim == 10 && rd32(a->ext + 1252) == 20) CALL2(SBC2_SAY, 44, a->voice);
        break;
    case 2:
        a->anim_id = 11;
        if (talk && a->anim == 11 && rd32(a->ext + 1252) == 20) CALL2(SBC2_SAY, 44, a->voice);
        break;
    case 3: case 4:
        if (rds16(r + 62) == 0 && rd32(trig + 4) == 1) {
            a->anim_id = 15;
            if (talk && rd32(a->ext + 1252) == 1) CALL2(SBC2_SAY, 47, a->voice);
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
        if (rds16(r + 4 * (u32)a->slot + 3146) != 0) { a->anim_id = 6; wr16(r + 3162, 0); wr16(r + 3160, 1); }
        return;
    }
    s16 t = (s16)(tip > 0 ? tip - 1 : tip + 1);
    wr16(trig + 12, (u16)t);
    if (t != 0) { a->anim_id = tip > 0 ? 13 : 12; return; }
    wr32(r + 2084, 60);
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
    if (a->trick == 0 || rds16(r + 3160) != 0) return;
    if (rds16(e + 3148) == 0 && rds16(TRICK_LINKS) != 0 && trick_link(cur, a->trick)) {
        wr16(e + 3148, (u16)a->trick);
        if (talk) CALL2(SBC2_SAY, (u32)((s32)CALL0(RAND) % 2 + 42), a->voice);
        return;
    }
    if (a->slot != 0) return;
    if (a->trick == rds16(r + 3146) || a->trick == rds16(r + 3148)) return;
    s16 b = rds16(r + 3150);
    if (b == 0) {
        wr16(r + 3150, (u16)a->trick);
        if (talk) CALL2(SBC2_SAY, (u32)((s32)CALL0(RAND) % 3 + 39), a->voice);
    } else if (rds16(r + 3152) == 0 && rds16(TRICK_LINKS) != 0 && trick_link(b, a->trick)) {
        wr16(r + 3152, (u16)a->trick);
        if (talk) CALL2(SBC2_SAY, (u32)((s32)CALL0(RAND) % 2 + 42), a->voice);
    }
}

/* figures du saut : animation de la figure en cours, passage à la suivante quand elle est finie */
static void anim_tricks(Air *a) {
    u32 r = a->r, trig = a->trig;
    u32 e = r + 4 * (u32)a->slot;
    s16 cur = rds16(e + 3146);
    if (cur == 0) {
        if (a->trick != 0) {                                    /* première figure */
            a->anim_id = a->trick;
            wr16(e + 3146, (u16)a->trick);
            wr16(r + 3162, 0xFFFF);
            if (a->dir == 0 && a->human != 0)
                CALL2(SBC2_SAY, (u32)((s32)CALL0(RAND) % 3 + 39), a->voice);
            return;
        }
        a->anim_id = 6;
        spin_anim(a, 0);
        return;
    }
    if (rds16(r + 3162) != 0) {                                 /* figure tenue */
        if (a->trick != cur) wr16(r + 3162, 0);
        a->anim_id = rds32(a->ext + 1244);
        if (a->anim_id < 0) wr32(trig + 36, rd32(trig + 36) + 1);
        return;
    }
    anim_trick_input(a, cur);
    u32 place = r + 2 * (u32)a->slot + 3154;
    s32 i = rds16(place);
    if (a->anim == rds16(e + 2 * (u32)i + 3146) && rds32(a->ext + 1244) == -1) {   /* figure finie */
        if (rds16(r + 3160) == 0) {
            if (i == 0 && rds16(e + 3148) != 0) { wr16(place, 1); wr32(trig + 36, 0); }
            else if (a->slot == 0 && rds16(r + 3150) != 0) { a->slot = 1; wr16(r + 3154, 0); wr32(trig + 36, 0); }
            else if (a->trick != rds16(e + 2 * (u32)i + 3146)) wr16(r + 3160, 1);
        } else if (i != 0) wr16(place, 0);
        else wr16(r + 3160, (u16)(rd16(r + 3160) + 1));
    }
    if (rds16(r + 3160) == 0 && rds32(a->ext + 1244) < 0) wr32(trig + 36, rd32(trig + 36) + 1);
    if (rd32(a->ext + 1256) == 3 && a->anim == 24 && rd32(a->ext + 1252) == 4) wr16(r + 3160, 2);
    s16 f = rds16(r + 3160);
    if (f == 0 || f == 1) {
        if (f == 1) a->blend = 3;
        u32 e2 = r + 4 * (u32)a->slot;
        a->anim_id = rds16(e2 + 2 * (u32)(s32)rds16(r + 2 * (u32)a->slot + 3154) + 3146);
    } else { a->anim_id = 6; wr16(r + 1986, 0); }
}

/* au sol, sans bascule : glisse, virage, freinage, grab demandé */
static void anim_ground(Air *a) {
    u32 r = a->r;
    if (rds16(r + 150) != 0) { a->anim_id = 2; return; }
    if (a->anim != 2 || rds16(r + 3144) != 0) {
        if (a->spin_x != 0) { a->anim_id = 40 + (a->spin_x >= 0); return; }
        if (a->spin_y != 0) { a->anim_id = 38 + (a->spin_y >= 0); return; }
    }
    if (a->anim == 2) { a->anim_id = 2 + (rds32(a->ext + 1244) == -1); return; }
    if (a->anim == 3 && rds32(a->ext + 1244) != -1) { a->anim_id = 3; return; }
    s32 p = rds32(r + 3172);
    if (p != 0) { a->anim_id = p > 0 ? 42 : 43; a->blend = 1; return; }
    if (a->anim_r >= 0 && a->anim_q >= 0) {                     /* animations 38 et suivantes en cours */
        if (rds32(a->ext + 1244) == -1 && (rd32(a->ext + 1256) == 3 || a->anim == 3)) return;
        a->anim_id = a->anim; a->blend = 3;
        return;
    }
    u32 g = rd16(r + 18702);
    if (g == 1 || g == 2) return;
    switch (rds16(r + 18722)) {                                 /* grab demandé */
    case 0: case 3: case 4:
        if (pressed(a, KEY_GRAB_A) && rds16(r + 18722) != 4) wr16(r + 18722, 1);
        if (pressed(a, KEY_GRAB_B) && rds16(r + 18722) != 3) wr16(r + 18722, 2);
        break;
    case 1:
        if (pressed(a, KEY_GRAB_B)) wr16(r + 18722, 3);
        break;
    default:
        if (pressed(a, KEY_GRAB_A)) wr16(r + 18722, 4);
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
    u32 n = k == 0 ? 44 : k <= 2 ? 0 : 46;                      /* voix */
    u32 smp = k == 0 ? 31 : k <= 2 ? 32 : 5;                    /* échantillon */
    if (n != 0) CALL2(SBC2_SAY, n, a->voice);
    CALL1(SBC2_PLAY_VOICE, smp);
}

/* grab possible (+18702 = 3) au sol : départ d'un grab par KEY_GRAB_A ou KEY_GRAB_B */
static void grab_start(Air *a) {
    u32 r = a->r, ext = a->ext;
    s32 grab = 0;
    if (pressed(a, KEY_GRAB_A)) {
        wr32(ext + 1248, 1);
        s16 st;
        if (rds16(r + 18710) == 0) {
            grab = 86; a->anim_id = 20; a->anim_speed = 8; a->blend = 1;
            wr16(r + 3164, 0);
            st = 1;
        } else {
            grab = 88; a->anim_id = 22; a->anim_speed = 0;
            wr16(r + 3164, 42);
            a->blend = 3;
            CALL4(SBC2_ANIM_SET, ext, 22, 1, rd32(ext + 524));
            wr32(ext + 1248, 22);
            st = 4;
        }
        wr16(r + 18722, (u16)st);
        wr16(r + 18702, 1);
    }
    if (pressed(a, KEY_GRAB_B)) {
        wr32(ext + 1248, 1);
        s16 st;
        if (rds16(r + 18710) == 0) {
            grab = 87; a->anim_id = 63; a->anim_speed = 8; a->blend = 1;
            wr16(r + 3164, 42);
            st = 2;
        } else {
            grab = 89; a->anim_id = 64; a->anim_speed = 0;
            wr16(r + 3164, 0);
            a->blend = 3;
            CALL4(SBC2_ANIM_SET, ext, 64, 1, rd32(ext + 692));
            wr32(ext + 1248, 64);
            st = 3;
        }
        wr16(r + 18722, (u16)st);
        wr16(r + 18702, 2);
    }
    if (grab != 0) {
        s32 h = rds16(r + 18706);
        if ((rds16(r + 18710) == 0) == (rds16(r + 3164) == 0)) h += 2048;
        wr16(r + 474, (u16)sign12(h));
    }
}

/* grab en cours : animation */
static void grab_anim(Air *a) {
    u32 r = a->r;
    s16 st = rds16(r + 18722);
    if (st == 0) return;
    if (st == 1) {
        a->anim_id = rds16(r + 18702) != 0 && rds16(r + 3164) != 0 ? 64 : 20;
        a->blend = 1;
    } else if (st == 2) {
        a->anim_id = rds16(r + 18702) != 0 && rds16(r + 3164) == 0 ? 22 : 21;
        a->blend = 1;
    } else {
        a->anim_id = rds32(a->ext + 1248);
        a->blend = 3;
    }
    a->slope_f = 0;
    CALL1(SBC2_GRAB_STEP, r);
}

/* animation choisie : réglages, sens, grab tenu au sol */
static void anim_adjust(Air *a) {
    u32 r = a->r, trig = a->trig;
    if (a->anim_id == 6) a->blend = 2;
    else if (a->anim_id == 36) { a->blend = 2; a->anim_id = 36 + (rds32(a->stats + 36) < a->speed); }
    u32 g = rd16(r + 18702);
    if ((u32)(a->anim_id - 38) >= 4 && g != 1 && g != 2) a->anim_speed = 0;
    if ((u32)(a->anim_id - 2) < 42 && (a->blend != 3 || (a->anim_id != 22 && a->anim_id != 64)))
        a->anim_id += rds16(r + 3164);                      /* animations du sens inversé : + 42 */
    if (rds16(r + 26) != 0 || rds16(r + 62) != 0 || rds16(r + 18702) != 3 || rd32(trig + 4) != 0 ||
        rds16(trig + 12) != 0)
        return;
    /* grab possible, au sol : animation tenue selon le côté */
    if (rds16(r + 18710) == 0) {
        if (rds16(r + 18708) >= 0) { wr16(r + 3164, 42); a->anim_id = 86; }
        else { wr16(r + 3164, 0); a->anim_id = 87; }
    } else {
        if (rds16(r + 18708) >= 0) { wr16(r + 3164, 0); a->anim_id = 88; }
        else { wr16(r + 3164, 42); a->anim_id = 89; }
    }
    u32 k = rds16(r + 18708) >= 0 ? key(KEY_LEFT) : key(KEY_RIGHT);
    if ((a->pad & k) || rds16(r + 18712) == 0) {
        u32 mode = rd32(a->ext + 1256);
        s32 left = rds32(a->ext + 1244);
        if ((mode == 3 && left > 0) || (mode == 1 && left < 0)) a->blend = 3;
        else { a->blend = 1; wr16(r + 18712, 0xFFFF); }
        if (a->anim_id != rds32(a->ext + 1248)) { wr32(a->ext + 1244, (u32)-1); a->blend = 1; }
    } else a->blend = 0;
    a->anim_speed = 0;
}

/* fin d'un grab (animation finie) ou grab tenu jusqu'à la bonne image : nouveau cap */
static void grab_end(Air *a) {
    u32 r = a->r;
    s32 g = rds16(r + 18722);
    s32 n = a->anim_id;
    if (g == 0 || !((u32)(n - 20) < 2 || (u32)(n - 62) < 2 || n == 22 || n == 64)) { wr16(r + 18722, 0); return; }
    if (rds32(a->ext + 1244) == -1) {
        if ((u32)(g - 1) < 2 || n == 22 || n == 64) {
            wr16(r + 3164, rds16(r + 3164) == 0 ? 42 : 0);
            if ((u32)(g - 1) < 2) wr16(r + 474, (u16)sign12(rds16(r + 474) + 2048));
            if (rds16(r + 62) != 0) wr16(r + 3260, rd16(r + 474));
        }
        wr16(r + 18722, 0);
        wr16(r + 18702, 0);
        return;
    }
    u32 h = rd16(r + 18702);
    if ((h == 1 || h == 2) && rd32(a->ext + 1256) == 1 && rd32(a->ext + 1252) == 7) {
        s32 d = (n == 20 || n == 63) ? 1024 : (n == 22 || n == 64) ? -1024 : g;
        wr16(r + 18702, 3);
        wr16(r + 18722, 0);
        wr16(r + 18712, 0);
        wr16(r + 474, (u16)sign12(rds16(r + 18706) + d));
    }
}

/* fin : animation posée, matrices, chute qui se termine, état du saut, caméra, traînée, enregistrement des
 * boutons, historique des états */
static void air_finish(Air *a) {
    u32 r = a->r, trig = a->trig;
    CALL4(SBC2_ANIM_SET, a->ext, (u32)a->anim_id, (u32)a->blend, (u32)a->anim_speed);
    if (a->anim_id != -1 && a->blend != 0) wr32(a->ext + 1248, (u32)a->anim_id);
    /* angles x et z du rider : au sol, ceux de la pente (ou, grab possible, l'inclinaison du grab en degrés ramenée
     * à 4096 par tour) ; en l'air, x gardé et z nul. Les matrices sont faites avec la moitié des angles. */
    s16 az = 0;
    if (rds16(r + 62) == 0) {
        if (rds16(r + 18702) == 3) {
            s32 t = (s32)((u32)(s32)rds16(r + 18708) << 12) / 360;
            if (rds16(r + 18710) == 0) t = -t;
            a->save_ax = (u16)t;
        } else a->save_ax = (u16)a->slope_f;
        az = (s16)a->slope_s;
    }
    wr16(r + 472, (u16)((s16)a->save_ax / 2));
    wr16(r + 476, (u16)(az / 2));
    CALL1(SBC2_RIDER_MATRICES, r);
    wr16(r + 472, a->save_ax); wr16(r + 476, (u16)az);
    grab_end(a);
    if (rds16(r + 62) == 0 && rds32(a->ext + 1244) == -1) {         /* chute : délai */
        s32 c = rds32(trig + 4);
        if (c != 0) {
            if (rd32(trig) == 3 && c >= 2) { if (rds32(r + 18688) < 14723) wr32(trig + 4, (u32)(c - 1)); }
            else wr32(trig + 4, rd32(trig + 4) - 1);
        }
    }
    s16 st = rds16(r + 26);
    if (st == 1) {                                                  /* accroupi */
        if (rds32(a->ext + 1244) == -1) { wr16(r + 26, 2); wr32(trig + 32, 1); }
        else if ((a->prev ^ a->pad) & a->prev & key(KEY_JUMP)) wr16(r + 26, 4);
    } else if (st == 3) {                                           /* en l'air */
        if (rds32(a->ext + 1244) == -1 && rds16(r + 18722) == 0) {
            if (rd32(a->ext + 1256) == 1 && a->anim != 5) {
                if (rds16(trig + 42) > 0) wr16(trig + 42, (u16)(rd16(trig + 42) - 1));
                if (rds16(trig + 40) > 0) wr16(trig + 40, (u16)(rd16(trig + 40) - 1));
                if (rds16(trig + 42) <= 0 && rds16(trig + 40) <= 0) wr32(a->ext + 1256, 3);
            } else wr16(r + 26, 5);
        }
    }
    if ((a->pad & key(KEY_DEBUG_A)) && (a->pad & key(KEY_DEBUG_B))) {
        wr32(RACE_FLAGS, 0); wr32(RACE_VAR_1018, 0); wr32(RACE_VAR_1078, 0);
    }
    CALL2(SBC2_CAMERA_PUSH, rd32(r + 1752), r + 44);
    wr32(r + 32, (u32)a->slope_f);
    wr32(r + 36, (u32)a->slope_s);
    wr16(r + 3158, (u16)a->slot);
    wr32(a->stats + 68, (u32)a->spin_x);
    wr32(a->stats + 72, (u32)a->spin_y);
    if (rds16(trig + 46) != 0) wr16(trig + 46, (u16)(rd16(trig + 46) - 1));
    s16 air = rds16(r + 62);
    wr32(SP + 16, (air == 0 || air < 0 || air >= 3) ? 1 : 0);
    CALL4(SBC2_PARTICLES_EMIT, rd32(r + 18716), rd32(r + 44) - rd32(r + 132), rd32(r + 48) - rd32(r + 136),
          rd32(r + 52) - rd32(r + 140));
    wr32(r + 3272, rd32(r + 3272) + 1);
    s32 n = rds32(r + 3268);
    if (n < 7500) { wr32(r + 3268, (u32)(n + 1)); wr16(r + 3624 + 2 * (u32)n, (u16)a->pad); }
    for (u32 k = 0; k < 88; k += 4) wr32(r + 216 + k, rd32(r + 128 + k));   /* états des deux images précédentes */
    for (u32 k = 0; k < 88; k += 4) wr32(r + 128 + k, rd32(r + 40 + k));
}

/* 0x8006738C : commande du rider par le joueur, à chaque image : saut (élan, départ, réception), virages et
 * rotations, figures et grabs, chutes, choix de l'animation (nom repris de SBC1) */
static void sbc2_playerAirControl(u32 r, u32 arg1, u32 arg2) {
    SP -= 352;
    Air a = { 0 };
    a.r = r; a.trig = r + 1844; a.ext = r + 484; a.stats = r + 1756; a.jump = r + 2140;
    a.arg1 = arg1; a.arg2 = arg2;
    air_begin(&a);
    air_pitch_input(&a);
    air_jump_state(&a);
    air_move(&a);
    air_spin_keys(&a);
    u32 trig = a.trig;
    if (rd32(trig + 4) != 0 || (rds16(r + 3144) == 0 && a.anim == 2) || rds16(r + 26) == 2 ||
        rds16(r + 18722) != 0)
        air_no_turn(&a);
    else { air_turn_input(&a); air_turn(&a); }
    air_lean(&a);
    /* cap de la vitesse */
    s32 vx = rds32(r + 18672), vz = rds32(r + 18680);
    if (rds16(r + 3164) != 0) a.turn = (s32)CALL2(RATAN2, (u32)vx, (u32)vz);
    else a.turn = (s32)CALL2(RATAN2, 0u - (u32)vx, 0u - (u32)vz);
    a.dang = sign12(a.turn - rds16(r + 474));
    if (rds16(r + 62) == 0) air_ground(&a);
    else air_airborne(&a);
    air_anim_select(&a);
    crash_voice(&a);
    if ((u32)a.anim_id < 2) a.anim_id = 2;
    u32 slope = CALL1(SBC2_SLOPE_AVERAGE, r);
    a.slope_f = (s32)slope >> 16;
    a.slope_s = (s16)slope;
    if (rds16(r + 62) == 0 && rds16(r + 18702) == 3) grab_start(&a);
    grab_anim(&a);
    anim_adjust(&a);
    air_finish(&a);
    SP += 352;
}
static void sbc2_playerAirControl_(void) { sbc2_playerAirControl(A0, A1, A2); }

const GameFn game_sbc2_c[] = {
    { 0x8006ABD4,  75, 0xA2E62978, sbc2_riderRotMatrices_, "sbc2_riderRotMatrices", 0,     616 },
    { 0x8006AF14,  24, 0x1A1B2BD6, sbc2_voiceIsOff_,       "sbc2_voiceIsOff",       OUT_V0, 163 },
    { 0x8006BCF8,  21, 0xB94D31E2, sbc2_drawSeconds_,      "sbc2_drawSeconds",      0,      246 },
    { 0x8006CABC,  17, 0x0672E3B5, sbc2_drawPrims1E44_,    "sbc2_drawPrims1E44",    0,      66 },
    { 0x8006CB00,  20, 0x646F6394, sbc2_drawPrimsE078_,    "sbc2_drawPrimsE078",    0,      59 },
    { 0x8006CB50,  15, 0x54B5C39A, sbc2_drawPrims1D14_,    "sbc2_drawPrims1D14",    0,      48 },
    { 0x8006CBC8,  25, 0x8E49B619, sbc2_drawGaugeB_,       "sbc2_drawGaugeB",       0,      259 },
    { 0x8006CC2C,  65, 0x21585525, sbc2_pointOnScreen_,    "sbc2_pointOnScreen",    OUT_V0, 204 },
    { 0x8006CD30,  47, 0xC2F74F73, sbc2_blinkItem_,        "sbc2_blinkItem",        0,      33 },
    { 0x8006D0C0,  36, 0x99812CF6, sbc2_animIcon_,         "sbc2_animIcon",         0,      216 },
    { 0x8006C0A4, 249, 0xD48AEB58, sbc2_drawArrow_,        "sbc2_drawArrow",        OUT_V0, 2778 },
    { 0x8006CDEC, 181, 0x10917076, sbc2_drawRaceHud_,      "sbc2_drawRaceHud",      0,      5033 },
    { 0x8006738C,3503, 0x3CA91FBA, sbc2_playerAirControl_, "sbc2_playerAirControl", 0,    16645 },
    { 0 } };
