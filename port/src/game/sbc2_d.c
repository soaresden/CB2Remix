/* Overlay SBC2.BIN (course de l'autre série de pistes, chargée à la même adresse que SBC1) : affichage du tableau de
 * bord (sprites de l'interface, chiffres, temps, jauge), et quelques routines de la course.
 *
 * L'interface est faite de modèles de primitives gardés par l'overlay : SPRT de 20 octets (+8 x, +10 y, +12 u, +13 v,
 * +16 largeur, +18 hauteur) et DR_MODE de 12 octets ; chaque élément affiché est une copie d'un modèle chaînée dans
 * l'entrée 3 de la table d'ordre (GsOT : +4 début de la table). */
#include "../game.h"

/* ------------------------------------------------------------------ variables */
#define GS_PACKET_P     0x80058E0Cu   /* u32 : prochaine primitive libre (GsOUT_PACKET_P) */
#define HUD_SPRT        0x8009ABD8u   /* u32 : modèles de SPRT de l'interface (20 octets chacun) */
#define HUD_MODE        0x8009ABDCu   /* u32 : modèles de DR_MODE de l'interface (12 octets chacun) */
#define DIGIT_SPRT      0x8009ABE0u   /* u32 : SPRT des chiffres (u du chiffre 0 ; u += chiffre * largeur) */
#define DIGIT_MODE      0x8009ABE4u   /* u32 : DR_MODE des chiffres */
#define DIGIT_DIM       0x8009ABE8u   /* u32 : s16[] : pas entre deux chiffres, tailles de la jauge… */
#define GAUGE_POLY      0x8009ABECu   /* POLY_GT4 (52 octets) : modèle de la jauge */
#define HUD_FONT        0x8009BBC0u   /* u32 : police du texte de l'interface */

/* ------------------------------------------------------------------ fonctions de cet overlay */
#define SBC2_PRINT       0x8008AFC8u  /* écrit un texte (entrée de table d'ordre, police, texte, x, y, 0) */
#define SBC2_ADD_SPRT    0x8008BE2Cu  /* copie un SPRT (20 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define SBC2_ADD_MODE    0x8008BEB0u  /* copie un DR_MODE (12 octets) à GS_PACKET_P et le chaîne dans l'entrée */
#define SBC2_DRAW_TIME_TEXT 0x8007886Cu /* sbc2_draw_time_text */


/* entrée 3 de la table d'ordre du GsOT ot (celle de l'interface) */
static u32 hud_entry(u32 ot) { return rd32(ot + 4) + 12; }
static u32 hud_sprt(int i) { return rd32(HUD_SPRT) + 20 * i; }
static u32 hud_mode(int i) { return rd32(HUD_MODE) + 12 * i; }

/* affiche le sprite i de l'interface puis son mode i */
static void hud_draw(u32 e, int i) {
    CALL2(SBC2_ADD_SPRT, e, hud_sprt(i));
    CALL2(SBC2_ADD_MODE, e, hud_mode(i));
}

/* ================================================================== chiffres */

/* découpe value (valeur absolue) en chiffres, poids faible d'abord, au plus width ; au moins un chiffre (0) ; les
 * places restantes jusqu'à width reçoivent pad */
static void split_digits(s16 *d, s32 value, s32 width, s16 pad) {
    s32 n = value < 0 ? (s32)(0u - (u32)value) : value;
    s32 i = 0;
    while (n > 0 && i < width) { d[i++] = (s16)(n % 10); n /= 10; }
    if (i == 0) { i = 1; d[0] = 0; }
    for (; i < width; i++) d[i] = pad;
}

/* affiche les width chiffres de d (poids fort d'abord) avec le sprite spr placé en (x, y) : chaque chiffre décale u
 * de chiffre * largeur ; une place vide (< 0) avance aussi quand blank >= 0. Renvoie le nombre de places occupées */
static u32 draw_digits(u32 e, u32 spr, u32 x, u32 y, const s16 *d, s32 width, s32 blank, s32 step) {
    u32 count = 0;
    wr16(spr + 8, (u16)x); wr16(spr + 10, (u16)y);
    for (s32 i = width - 1; i >= 0; i--) {
        s16 v = d[i];
        if (v >= 0) {
            u8 u = rd8(spr + 12);
            wr8(spr + 12, (u8)(u + rds16(spr + 16) * v));
            CALL2(SBC2_ADD_SPRT, e, spr);
            wr8(spr + 12, u);
        } else if (blank < 0) continue;
        wr16(spr + 8, (u16)(rd16(spr + 8) + step));
        count++;
    }
    return count;
}

/* nombre complet : découpe puis affiche */
static u32 draw_number(u32 e, u32 spr, u32 x, u32 y, s32 value, s32 width, s16 pad, s32 blank, s32 step) {
    s16 d[32];
    split_digits(d, value, width, pad);
    return draw_digits(e, spr, x, y, d, width, blank, step);
}

/* ================================================================== éléments de l'interface */

/* 0x80076C70 : affiche le sprite 1 décalé de (dx, dy) (sa place est rendue ensuite) */
static void sbc2_hud_draw_offset(u32 ot, u32 dx, u32 dy) {
    SP -= 40;
    u32 e = hud_entry(ot), s = hud_sprt(1);
    s16 x = rds16(s + 8), y = rds16(s + 10);
    wr16(s + 8, (u16)(x + dx)); wr16(s + 10, (u16)(y + dy));
    CALL2(SBC2_ADD_SPRT, e, s);
    CALL2(SBC2_ADD_MODE, e, hud_mode(1));
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    SP += 40;
}

/* 0x80076CF8 : place le sprite 0 en (x, y) et l'affiche dans l'entrée e */
static void sbc2_hud_draw_at(u32 e, u32 x, u32 y) {
    SP -= 24;
    u32 s = hud_sprt(0);
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    CALL2(SBC2_ADD_SPRT, e, s);
    CALL2(SBC2_ADD_MODE, e, hud_mode(0));
    SP += 24;
}

/* 0x80076D44 : affiche le sprite 2 centré sur x */
static void sbc2_hud_draw_centered(u32 ot, u32 x) {
    SP -= 24;
    u32 e = hud_entry(ot), s = hud_sprt(2);
    wr16(s + 8, (u16)(x - rds16(s + 16) / 2));
    CALL2(SBC2_ADD_SPRT, e, s);
    CALL2(SBC2_ADD_MODE, e, hud_mode(2));
    SP += 24;
}

/* 0x80076DB4 : panneau à plusieurs sprites ; kind 0 : le fond (sprites 9, 5, 6, 7) ; sinon un ou trois sprites
 * posés en (x, y) selon kind */
static void sbc2_hud_draw_panel(u32 ot, u32 x, u32 y, u32 kind) {
    SP -= 40;
    u32 e = hud_entry(ot);
    if (kind == 0) {
        hud_draw(e, 9); hud_draw(e, 5); hud_draw(e, 6); hud_draw(e, 7);
    }
    switch (kind) {
    case 0: case 3: case 4:
        break;
    case 2:
        wr16(hud_sprt(11) + 8, (u16)x); wr16(hud_sprt(11) + 10, (u16)y);
        hud_draw(e, 11);
        break;
    case 5:
        for (int k = 0; k < 3; k++) {
            int i = k == 0 ? 9 : 13 + k;          /* sprites 9, 14, 15 l'un sous l'autre */
            wr16(hud_sprt(i) + 8, (u16)x); wr16(hud_sprt(i) + 10, (u16)(y + 16 * k));
            hud_draw(e, i);
        }
        break;
    default:
        wr16(hud_sprt(9) + 8, (u16)x); wr16(hud_sprt(9) + 10, (u16)y);
        hud_draw(e, 9);
        break;
    }
    SP += 40;
}

/* 0x80076FC4 : sprites 3 et 4, puis un sprite selon le genre (2 : 6 ; < 0 ou >= 3 : 7 ; sinon 5) affiché en
 * (60, -90) le temps de le copier */
static void sbc2_hud_draw_kind(u32 ot, s32 kind) {
    SP -= 40;
    u32 e = hud_entry(ot);
    hud_draw(e, 3);
    hud_draw(e, 4);
    int i = kind == 2 ? 6 : (kind < 0 || kind >= 3) ? 7 : 5;
    u32 s = hud_sprt(i);
    s16 x = rds16(s + 8), y = rds16(s + 10);
    wr16(s + 8, 60); wr16(s + 10, (u16)-90);
    hud_draw(e, i);
    wr16(s + 8, (u16)x); wr16(s + 10, (u16)y);
    SP += 40;
}

/* 0x80077928 : nombre avec le 2e sprite des chiffres, en (x - 24, y), sur width places (5e argument ; < 0 : 16
 * places, sans avancer sur les places vides) ; renvoie le nombre de places occupées */
static u32 sbc2_draw_number(u32 e, s32 value, u32 x, u32 y, s32 width) {
    SP -= 80;
    s32 blank = width;
    if (width < 0) { blank = -1; width = 16; }
    u32 n = draw_number(e, rd32(DIGIT_SPRT) + 20, x - 24, y, value, width, -1, blank,
                        rds16(rd32(DIGIT_DIM) + 4));
    CALL2(SBC2_ADD_MODE, e, rd32(DIGIT_MODE) + 12);
    SP += 80;
    return n;
}

/* 0x80077AE4 : nombre de 3 chiffres en rouge (couleur 128, 64, 64 le temps de l'affichage) ; renvoie le nombre de
 * places occupées */
static u32 sbc2_draw_number3_red(u32 e, s32 value, u32 x, u32 y) {
    SP -= 80;
    u32 s = rd32(DIGIT_SPRT);
    wr8(s + 4, 128); wr8(s + 5, 64); wr8(s + 6, 64);
    u32 n = draw_number(e, s, x, y, value, 3, -1, 3, rds16(rd32(DIGIT_DIM)));
    CALL2(SBC2_ADD_MODE, e, rd32(DIGIT_MODE));
    wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
    SP += 80;
    return n;
}

/* 0x80077ED0 : jauge à cases (POLY_GT4 copié du modèle) : case n (1 à 8) de la texture, centrée sur x, posée sur
 * y (5e argument : bas) ; jaune et rouge si 0 < level < n, sinon bleu et vert */
static void sbc2_draw_gauge(u32 e, s32 n, s32 level, s32 x, s32 bottom) {
    u32 t = GAUGE_POLY, p = rd32(GS_PACKET_P);
    s32 du = (s32)rd8(t + 24) - (s32)rd8(t + 12);     /* largeur d'une case dans la texture */
    s32 dv = (s32)rd8(t + 37) - (s32)rd8(t + 13);
    u8 u0 = rd8(t + 12), v0 = rd8(t + 13);
    s32 w = rds16(rd32(DIGIT_DIM) + 12), h = rds16(rd32(DIGIT_DIM) + 14);
    for (int i = 0; i < 13; i++) wr32(p + 4 * i, rd32(t + 4 * i));
    x -= w / 2;
    s32 y = bottom - h;
    if (n <= 0) n = 1;
    if (n >= 9) n = 8;
    static const u8 lit[4][3] = { { 128, 128, 0 }, { 128, 128, 0 }, { 128, 0, 0 }, { 128, 0, 0 } };
    static const u8 off[4][3] = { { 0, 48, 128 }, { 0, 48, 128 }, { 0, 128, 32 }, { 0, 128, 32 } };
    const u8 (*c)[3] = (level <= 0 || level >= n) ? off : lit;
    for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) wr8(p + 4 + 12 * k + j, c[k][j]);
    u8 u = (u8)(u0 + (n - 1) * du);
    wr16(p + 8, (u16)x);       wr16(p + 10, (u16)y);       wr8(p + 12, u);              wr8(p + 13, v0);
    wr16(p + 20, (u16)(x + w)); wr16(p + 22, (u16)y);      wr8(p + 24, (u8)(u + du));   wr8(p + 25, v0);
    wr16(p + 32, (u16)x);       wr16(p + 34, (u16)(y + h)); wr8(p + 36, u);             wr8(p + 37, (u8)(v0 + dv));
    wr16(p + 44, (u16)(x + w)); wr16(p + 46, (u16)(y + h)); wr8(p + 48, (u8)(u + du)); wr8(p + 49, (u8)(v0 + dv));
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(e) & 0x00ffffffu));
    wr32(e, (rd32(e) & 0xff000000u) | (p & 0x00ffffffu));
    wr32(GS_PACKET_P, p + 52);
}

/* 0x800780EC : temps (ms) en chiffres : M:SS.mmm (le deux-points et le point sont les glyphes 10 et 11), en vert
 * pâle (96, 128, 96), en (x, y - 4) */
static void sbc2_draw_time(u32 ot, u32 x, u32 y, u32 ms) {
    SP -= 104;
    u32 e = hud_entry(ot), s = rd32(DIGIT_SPRT);
    s32 step = rds16(rd32(DIGIT_DIM));
    wr8(s + 4, 96); wr8(s + 5, 128); wr8(s + 6, 96);
    u8 u = rd8(s + 12);
    u8 usep = (u8)(u + rds16(s + 16) * 10);          /* glyphes après le 9 : « : » puis « . » */
    y -= 4;
    draw_number(e, s, x, y, (s32)(ms / 60000 % 10), 1, -1, 1, step);
    x += step;
    wr8(s + 12, usep);
    draw_number(e, s, x, y, 0, 1, -1, 1, step);
    x += step;
    wr8(s + 12, u);
    draw_number(e, s, x, y, (s32)(ms / 1000 % 60), 2, 0, 2, step);
    x += 2 * step;
    wr8(s + 12, usep);
    draw_number(e, s, x, y, 1, 1, -1, 1, step);
    x += step;
    wr8(s + 12, u);
    draw_number(e, s, x, y, (s32)(ms % 1000), 3, 0, 3, step);
    CALL2(SBC2_ADD_MODE, e, rd32(DIGIT_MODE));
    wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
    SP += 104;
}

/* 0x8007886C : temps (ms) en texte M'SS"mmm écrit avec la police de l'interface en (x, y) */
static void sbc2_draw_time_text(u32 ot, u32 x, u32 y, u32 ms) {
    SP -= 48;
    u32 str = SP + 24, sec = ms / 1000 % 60, m = ms % 1000;
    wr8(str + 0, (u8)('0' + ms / 60000 % 10));
    wr8(str + 1, '\'');
    wr8(str + 2, (u8)('0' + sec / 10));
    wr8(str + 3, (u8)('0' + sec % 10));
    wr8(str + 4, '"');
    wr8(str + 5, (u8)('0' + m / 100));
    wr8(str + 6, (u8)('0' + m / 10 % 10));
    wr8(str + 7, (u8)('0' + m % 10));
    wr8(str + 8, 0);
    wr32(SP + 16, y);
    wr32(SP + 20, 0);
    CALL4(SBC2_PRINT, hud_entry(ot), rd32(HUD_FONT), str, x);
    SP += 48;
}

/* 0x80078DF8 : deux temps l'un sous l'autre (y et y + 9) */
static void sbc2_draw_two_times(u32 ot, u32 x, u32 y, u32 t1) {
    SP -= 40;
    u32 t2 = rd32(SP + 56);
    CALL4(SBC2_DRAW_TIME_TEXT, ot, x, y, t1);
    CALL4(SBC2_DRAW_TIME_TEXT, ot, x, y + 9, t2);
    SP += 40;
}

/* 0x80078E58 : valeur affichée deux fois avec deux sprites de chiffres (14e et 16e modèles : +140, +160) ; layout :
 * dizaines = places du 1er affichage, unités = places du 2nd (< 0 : 16 places sans avance sur les vides) ; une
 * place vide reçoit la valeur elle-même. Le 2nd est décalé de (places * pas, dimensions +30 - +34) */
static void sbc2_draw_value_pair(u32 ot, u32 x, u32 y, s32 layout, s32 value) {
    SP -= 136;
    u32 e = hud_entry(ot), dim = rd32(DIGIT_DIM), base = rd32(DIGIT_SPRT);
    s32 step1 = rds16(dim + 28), dy1 = rds16(dim + 30), step2 = rds16(dim + 32), dy2 = rds16(dim + 34);
    s32 w1 = layout / 10, w2 = layout - 10 * w1;
    s32 width = w1, blank = w1; s16 pad = (s16)value;
    if (w1 < 0) { blank = -1; width = 16; pad = -1; }
    draw_number(e, base + 140, x, y, value, width, pad, blank, step1);
    x += (u32)(w1 * step1);
    y += (u32)(dy1 - dy2);
    width = w2; blank = w2; pad = (s16)value;
    if (w2 < 0) { blank = -1; width = 16; pad = -1; }
    draw_number(e, base + 160, x, y, value, width, pad, blank, step2);
    CALL2(SBC2_ADD_MODE, e, rd32(DIGIT_MODE) + 96);
    SP += 136;
}


/* ================================================================== course */

#define RAND             0x80044D30u   /* rand() */
#define CMDQ_ADD         0x800168ECu   /* cmdq_add(son, paramètre) : joue un effet sonore */
#define SBC2_CLUT_RESTORE 0x80081230u  /* sbc2_clut_restore (sbc2_f.c) */
#define SBC2_CLUT_RESTORE2 0x800812ECu /* sbc2_clut_restore2 (sbc2_f.c), au départ */
#define SBC2_RIDER_STEP  0x8008B7E0u   /* (rider + 472) */
#define SBC2_RIDER_GO    0x80064278u   /* (rider, 0) : lâche le rider au départ */
#define SBC2_PLAY_VOICE  0x8006AF74u   /* joue l'échantillon n sur la voix 17 (sbc1_play_voice) */
#define SBC2_RIDER_UPDATE 0x8007439Cu  /* mise à jour du rider (rider, segment, mode, en l'air) (sbc1_rider_update) */
#define SBC2_SEGMENT_CROSS32 0x80073120u /* croisement de deux segments, vecteurs s32 (p1, p2, q1, q2, &point) */
#define SBC2_SLOT_CLEAR  0x80075AD0u   /* remet à zéro un emplacement de 52 octets */
#define SBC2_RIDER_STATS 0x80066F90u   /* caractéristiques de conduite pour une classe (r + 1756, classe) */

#define MUSIC_NUM        0x8009B9B4u   /* s16 : musique choisie pour la course (1 ou 2) */
#define MIRROR           0x8008F2E4u   /* s32 : -1 si la piste est en miroir */
#define COL_VERTS        0x8009AA50u   /* u32 : sommets du maillage de collision (8 octets : s32 x, s32 z) */
#define COL_FACES        0x8009AA54u   /* u32 : faces (6 octets : u16 sommet a, u16 sommet b, u16 type) */
#define COL_TIMER        0x8009AA60u   /* u32 : compte à rebours de la collision en cours */
#define COL_BEST         0x8009AA64u   /* s32 : plus grande distance trouvée */
#define COL_LAST         0x8009AA68u   /* s32 : dernière face touchée (-1 : aucune) */
#define COL_FLAGS        0x8009AA6Cu   /* s32 : numéro du point de départ en cours (0 ou 1) */
#define COL_START_PAIR   0x8009AA70u   /* u32 : paire de points de départ (6 octets : s16 distance, s16 voix, s16) */
#define COL_MODE_A       0x8009BBB8u   /* s32 : zone A par défaut de la course */
#define COL_MODE_B       0x8009BBC8u   /* s32 : zone B par défaut */
#define SBC2_COURSE      0x8009BBFCu   /* u32 : description de la course (+20 s16 : numéro de piste) */
#define ZONE_SOUNDS      0x8008E100u   /* s16[3] : effets sonores tirés au hasard sur la piste 8 */

/* champs du rider (bloc de l'overlay ; décalés de 16 octets à partir de +2080 par rapport à SBC1) */
#define R_SEGMENT       0       /* u32 : segment de piste (+22 u16 : nombre de bords spéciaux, +28 : leurs numéros) */
#define R_FLAG62        62      /* s16 */
#define R_STATS         1756    /* caractéristiques de conduite */
#define R_CLASS         1836    /* s16 : classe de conduite (0 à 3) */
#define R_CLASS_STATS   1838    /* s16 */
#define R_ZONE_A        1840    /* s16 : zone A (bords 25 à 31) */
#define R_ZONE_B        1842    /* s16 : zone B (bords 33 à 36) */
#define R_TRIG          1844    /* dernier déclencheur (+4 u32) */
#define R_RUN_FLAG      1992    /* u32 : remis à zéro à 70 du compte à rebours */
#define R_SEEN          2096    /* s16[12] : bords 51 déjà passés, +24 s16 : leur nombre ; +26 s16[5] bords 55,
                                   +36 s16 : leur nombre */
#define R_SPLITS        2136    /* u32 : table des sauts notés du rider (52 octets par entrée) */
#define R_SPLITS_MAX    2192    /* s16 */
#define R_SPLITS_N      2194    /* s16 */
#define R_SPLITS_FULL   2196    /* u32 : -1 quand il n'y a plus de place */
#define R_COUNT_ON      3164    /* s16 : numéro de base des derniers chiffres du compte à rebours */
#define R_STAGE         3262    /* s16 : étape franchie (bords 49, 50, 52 : 1 -> 2 -> 3 -> 4) */
#define R_DIR           18726   /* s8 : > 0 : rider qui ne compte pas les passages (sinon joueur) */
#define R_HUMAN         18727   /* u8 : paramètre des sons (non nul : joueur humain) */
#define R_PLAYER_DATA   18728   /* u32 : données du joueur (+88 u16 options, +102 s16) */

/* division du MIPS (div, quotient dans LO) ; le diviseur n'est jamais nul ici (testé avant) */
static s32 mips_div(s32 a, s32 b) { return b == -1 ? (s32)(0u - (u32)a) : a / b; }
static s32 mul32(s32 a, s32 b) { return (s32)((u32)a * (u32)b); }
static s32 min32(s32 a, s32 b) { return b < a ? b : a; }
static s32 max32(s32 a, s32 b) { return b < a ? a : b; }

/* 0x800741E8 : compte à rebours du départ (t : images restantes ; -1 : début à 130, -2 : reprise à 70) : le rider
 * reste immobile, la musique est choisie à 70 et lancée à 30 (le rider part), puis les chiffres s'affichent ;
 * renvoie t - 1 (t sans changement à 71 quand hold est posé) */
static s32 sbc2_start_countdown(u32 r, s32 t, u32 hold) {
    SP -= 40;
    s8 dir = rds8(r + R_DIR);
    if (t == -1) t = 130;
    else if (t == -2) t = 70;
    if (t >= 71) {
        CALL4(SBC2_RIDER_UPDATE, r, 96, 1, 0);
        SP += 40;
        return (hold != 0 && t < 72) ? t : t - 1;
    }
    if (t >= 41) {
        if (t == 70) {
            wr32(r + R_RUN_FLAG, 0);
            if (dir <= 0) {
                CALL2(CMDQ_ADD, 16, 128);
                CALL1(SBC2_PLAY_VOICE, 0);
                wr16(MUSIC_NUM, (rd16(rd32(r + R_PLAYER_DATA) + 88) & 1) ? 1 : 2);
                CALL1(SBC2_CLUT_RESTORE, (u32)(s32)rds16(MUSIC_NUM));
            }
        }
        CALL4(SBC2_RIDER_UPDATE, r, 97, 1, 0);
    } else if (t < 31) {
        if (t == 30) {
            CALL1(SBC2_CLUT_RESTORE2, (u32)(s32)rds16(MUSIC_NUM));
            CALL1(SBC2_RIDER_STEP, r + 472);
            CALL2(SBC2_RIDER_GO, r, 0);
            if (dir <= 0) {
                CALL2(CMDQ_ADD, 25, 128);
                CALL1(SBC2_PLAY_VOICE, 1);
            }
        }
        u32 seg = t < 11 ? (u32)(rds16(r + R_COUNT_ON) + 36) : 98;
        CALL4(SBC2_RIDER_UPDATE, r, seg, 1, (u32)-1);
    }
    SP += 40;
    return t - 1;
}

/* 0x80073414 : croisement, vu de dessus (x en +0, z en +4 : vecteurs s16), du segment p1-p2 et du segment q1-q2.
 * Renvoie 0 s'ils ne se croisent pas ; sinon pose le point de croisement (s16, y = 0) dans out et renvoie -1 ou -2
 * selon le côté de q1-q2 d'où vient p1 (même calcul que sbc1_segment_cross, en s16) */
static u32 sbc2_segment_cross16(u32 p1, u32 p2, u32 q1, u32 q2, u32 out) {
    s32 p1x = rds16(p1), p1z = rds16(p1 + 4), p2x = rds16(p2), p2z = rds16(p2 + 4);
    s32 q1x = rds16(q1), q1z = rds16(q1 + 4), q2x = rds16(q2), q2z = rds16(q2 + 4);
    s32 ax0 = min32(p1x, p2x), ax1 = max32(p1x, p2x), az0 = min32(p1z, p2z), az1 = max32(p1z, p2z);
    s32 bx0 = min32(q1x, q2x), bx1 = max32(q1x, q2x), bz0 = min32(q1z, q2z), bz1 = max32(q1z, q2z);
    if (bx1 < ax0 || ax1 < bx0 || bz1 < az0 || az1 < bz0) return 0;       /* boîtes disjointes */
    s32 dza = p2z - p1z, ndxa = p1x - p2x, dxb = q2x - q1x, dzb = q2z - q1z;
    s32 num = (s32)((u32)mul32(dza, p1x - q1x) + (u32)mul32(ndxa, p1z - q1z));
    s32 den = (s32)((u32)mul32(dza, dxb) + (u32)mul32(ndxa, dzb));
    if (den == 0) return 0;                                                 /* parallèles */
    s32 ix = mips_div(mul32(dxb, num), den), iz = mips_div(mul32(dzb, num), den);
    wr16(out + 2, 0);
    wr16(out, (u16)(q1x + ix));
    s32 x = rds16(out);
    s32 z = (s16)(u16)(rd16(q1 + 4) + (u32)iz);
    wr16(out + 4, (u16)z);
    if (x < ax0 || ax1 < x || z < az0 || az1 < z) return 0;
    if (x < bx0 || bx1 < x || z < bz0 || bz1 < z) return 0;
    s32 s1 = (s32)(0u - (u32)num);
    s32 s2 = (s32)((u32)mul32(dza, q2x - p1x) + (u32)mul32(ndxa, q2z - p1z));
    if (s1 > 0 && s2 <= 0) return (u32)-1;
    if (s1 < 0 || s2 >= 0) return (u32)-2;
    return (u32)-1;
}

/* cherche face dans la liste de n numéros (s16) ; renvoie sa place, ou n si elle n'y est pas */
static s32 find_face(u32 list, s32 n, u16 face) {
    s32 k = 0;
    while (k < n && (u32)(s32)rds16(list + 2 * (u32)k) != (u32)face) k++;
    return k;
}

/* bord 51 franchi (une seule fois par bord) : nouvelle entrée de la table des sauts du rider */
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
            CALL1(SBC2_SLOT_CLEAR, rd32(r + R_SPLITS) + off);
            wr32(rd32(r + R_SPLITS) + off + 40, rd32(pos));
            wr32(rd32(r + R_SPLITS) + off + 44, rd32(pos + 8));
            wr16(rd32(r + R_SPLITS) + off + 38, 0);
        }
    }
    s16 n = rds16(seen + 24);
    wr16(seen + 2 * (u32)(s32)n, face);
    if (n < 11) wr16(seen + 24, (u16)(n + 1));
}

/* bord 55 franchi : effet sonore propre à la piste (piste 2 : voix 34 après 5 bords différents ; piste 8 : un son
 * au hasard parmi trois) */
static void zone_sound(u32 r, u16 face, s16 dir, u16 human) {
    s32 snd = 32;
    s16 track = rds16(rd32(SBC2_COURSE) + 20);
    if (track == 2) {
        u32 seen = r + R_SEEN + 26;
        s16 n = rds16(seen + 10);
        if (n < 5) {
            s32 k = find_face(seen, n, face);
            if (k == rds16(seen + 10)) {
                wr16(seen + 2 * (u32)k, face);
                wr16(seen + 10, (u16)(rd16(seen + 10) + 1));
            }
            if (dir == 0 && human != 0 && rds16(seen + 10) == 5) CALL1(SBC2_PLAY_VOICE, 34);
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
        CALL1(SBC2_PLAY_VOICE, (u32)(s32)rds16(e + 2));
    s32 k = rds32(COL_FLAGS);
    u32 e2 = rd32(COL_START_PAIR) + (u32)k * 6;
    wr32(COL_FLAGS, (u32)(k + 1));
    wr16(e2 + 4, 0);
    if (k + 1 >= 2) wr32(COL_FLAGS, 1);
}

/* 0x8007216C : bords spéciaux (types 25 à 55) du segment du rider r franchis par son déplacement de old à pos
 * (vecteurs s32 x, y, z) ; comme sbc1_zone_edges, avec les étapes 49, 50, 52 (R_STAGE 1 -> 2 -> 3 -> 4) */
static void sbc2_zone_edges(u32 r, u32 pos, u32 old) {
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
        if (type < 25 || type > 55) continue;
        if (type == 32 || (type >= 37 && type <= 40) || (type >= 44 && type <= 48)) continue;
        wr32(ptA, rd32(pa)); wr32(ptA + 4, 0); wr32(ptA + 8, rd32(pa + 4));
        wr32(ptB, rd32(pb)); wr32(ptB + 4, 0); wr32(ptB + 8, rd32(pb + 4));
        wr32(SP + 16, hit);
        s32 side = (s32)CALL4(SBC2_SEGMENT_CROSS32, ptA, ptB, pos, old);
        if (side == -1) {
            /* franchi dans le sens de la course */
            if (type <= 31) wr16(r + R_ZONE_A, (u16)type);
            else if (type >= 33 && type <= 36) wr16(r + R_ZONE_B, (u16)type);
            else switch (type) {
            case 41: wr16(r + R_CLASS, 2); break;
            case 42: wr16(r + R_CLASS, 1); break;
            case 43: wr16(r + R_CLASS, 3); break;
            case 49: if (rds16(r + R_STAGE) == 1) wr16(r + R_STAGE, 2); break;
            case 50: if (rds16(r + R_STAGE) == 2) wr16(r + R_STAGE, 3); break;
            case 51: if (dir <= 0) zone_jump_entry(r, pos, rd16(fi)); break;
            case 52: {
                if (rds16(r + R_STAGE) == 3) wr16(r + R_STAGE, 4);
                u32 pd = rd32(r + R_PLAYER_DATA);
                if (rds16(pd + 102) < 0) wr16(pd + 102, 0);
                break;
            }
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
        wr16(r + R_CLASS_STATS, (u16)CALL2(SBC2_RIDER_STATS, r + R_STATS, (u32)(s32)rds16(r + R_CLASS)));
    u32 t = rd32(COL_TIMER);
    if (t != 0 && dir <= 0) wr32(COL_TIMER, t - 1);
    SP += 208;
}

#define SBC2_SEGMENT_CROSS16 0x80073414u /* sbc2_segment_cross16 */
#define SBC2_MODEL_EDGE_HIT  0x800702B4u
#define SBC2_BUMP_SOFT   0x80074088u   /* réaction au choc contre un objet des zones 6, 30 et 76 (rider, d, bord, zone) */
#define SBC2_BUMP        0x80073714u   /* sbc2_racerBumpResponse : réaction à un choc (rider, d, bord, zone) */
#define SBC2_OBJECTS     0x8009B988u   /* u32 : objets du décor (56 octets : +0 s32 x, y, z ; +12 s16[3] voisins ;
                                          +32 u32 objet affiché (+8 modèle) ; +44 u32 objet de collision (+8 modèle)) */

/* copie de 8 octets (lwl/lwr : adresses pas forcément alignées) */
static void copy8(u32 dst, u32 src) { for (int i = 0; i < 8; i++) wr8(dst + i, rd8(src + i)); }

/* sommets des triangles des primitives de modèle (type en +3, de 32 à 61) : places des trois numéros de sommets
 * (u16) et taille de la primitive ; taille 0 : type sans triangle (la primitive n'est pas passée) */
static const u8 prim_tri[30][4] = {
    { 10, 12, 14, 16 }, {  8, 10, 12, 16 }, { 0 }, { 0 },
    { 18, 20, 22, 24 }, { 20, 22, 24, 28 }, { 0 }, { 0 },
    { 10, 12, 14, 20 }, {  8, 10, 12, 16 }, { 0 }, { 0 },
    { 22, 24, 26, 32 }, { 24, 26, 28, 32 }, { 0 }, { 0 },
    { 10, 14, 18, 20 }, { 16, 18, 20, 24 }, { 0 }, { 0 },
    { 18, 22, 26, 28 }, { 28, 30, 32, 36 }, { 0 }, { 0 },
    { 10, 14, 18, 24 }, { 20, 22, 24, 28 }, { 0 }, { 0 },
    { 18, 22, 26, 36 }, { 36, 38, 40, 44 } };

/* 0x800702B4 : côtés des triangles du modèle m (+0 sommets de 8 octets, +16 primitives, +20 leur nombre) coupés
 * par le déplacement p1-p2 (vecteurs s16) ; garde le côté le plus long (longest = 1) ou le plus court (0, pris à
 * l'envers) : ses deux sommets sont copiés dans outA et outB. Renvoie le carré de sa longueur (vue de dessus), -1
 * si aucun */
static s32 sbc2_model_edge_hit(u32 m, u32 p1, u32 p2, u32 outA, u32 outB, s32 longest) {
    SP -= 136;
    u32 hit = SP + 24;                      /* point de croisement (écrit par sbc2_segment_cross16) */
    s32 best = -1;
    u32 prim = rd32(m + 16), n = rd32(m + 20), verts = rd32(m);
    u32 v[4] = { 0, 0, 0, 0 };
    for (u32 k = 0; k < n; k++) {
        u32 type = rd8(prim + 3) - 32u;
        if (type < 30 && prim_tri[type][3] != 0) {
            const u8 *t = prim_tri[type];
            for (int j = 0; j < 3; j++) v[j] = verts + 8 * rd16(prim + t[j]);
            prim += t[3];
        }
        v[3] = v[0];
        for (int j = 0; j < 3; j++) {
            u32 a = longest == 1 ? v[j] : v[j + 1], b = longest == 1 ? v[j + 1] : v[j];
            wr32(SP + 16, hit);
            if ((s32)CALL4(SBC2_SEGMENT_CROSS16, a, b, p1, p2) != -1) continue;
            s32 dx = rds16(v[j]) - rds16(v[j + 1]), dz = rds16(v[j] + 4) - rds16(v[j + 1] + 4);
            s32 d = (s32)((u32)mul32(dx, dx) + (u32)mul32(dz, dz));
            if (longest == 1 ? (best < d || best < 0) : (d < best || best < 0)) {
                copy8(outA, a);
                copy8(outB, b);
                best = d;
            }
        }
    }
    SP += 136;
    return best;
}

/* 0x8006FF5C : chocs du rider r (déplacement de old à pos, vecteurs s32) contre l'objet du décor idx et ses trois
 * voisins : modèles affichés (mode 0 : côté le plus long, zone A du rider) ou de collision (mode 1 : le plus court,
 * zone B) ; le côté retenu fait réagir le rider. Renvoie la zone (0 : pas de choc) */
static s32 sbc2_object_collide(u32 r, u32 pos, u32 old, s32 idx, u32 mode) {
    SP -= 176;
    u32 d1 = SP + 40, d2 = SP + 48, outA = SP + 56, outB = SP + 88, dv = SP + 120, edge = SP + 128;
    s32 best = -1, which = -1, zone = 0;
    u32 objs = rd32(SBC2_OBJECTS);
    s32 list[4] = { idx, rds16(objs + (u32)idx * 56 + 12), rds16(objs + (u32)idx * 56 + 14),
                    rds16(objs + (u32)idx * 56 + 16) };
    for (int k = 0; k < 4; k++) {
        if (list[k] < 0) continue;
        u32 e = rd32(SBC2_OBJECTS) + (u32)list[k] * 56;
        for (int c = 0; c < 3; c++) {
            wr16(d1 + 2 * c, (u16)(rd32(pos + 4 * c) - rd32(e + 4 * c)));
            wr16(d2 + 2 * c, (u16)(rd32(old + 4 * c) - rd32(e + 4 * c)));
        }
        if (mode == 0) {
            wr32(SP + 16, outB + 8 * k); wr32(SP + 20, 1);
            s32 h = (s32)CALL4(SBC2_MODEL_EDGE_HIT, rd32(rd32(e + 32) + 8), d1, d2, outA + 8 * k);
            if (h >= 0 && best < h) { best = h; which = k; }
            zone = rds16(r + 1840);
        } else if (mode == 1) {
            u32 o = rd32(e + 44), model = o ? rd32(o + 8) : 0;
            if (model == 0) continue;
            wr32(SP + 16, outB + 8 * k); wr32(SP + 20, 0);
            s32 h = (s32)CALL4(SBC2_MODEL_EDGE_HIT, model, d1, d2, outA + 8 * k);
            if (h >= 0 && (best < 0 || h < best)) { best = h; which = k; }
            zone = rds16(r + 1842);
        }
    }
    if (which < 0) { SP += 176; return 0; }
    for (int c = 0; c < 3; c++) {
        wr16(dv + 2 * c, (u16)(rd32(old + 4 * c) - rd32(pos + 4 * c)));
        wr16(edge + 2 * c, (u16)(rd16(outB + 8 * which + 2 * c) - rd16(outA + 8 * which + 2 * c)));
    }
    if (zone == 30 || zone == 6 || zone == 76) CALL4(SBC2_BUMP_SOFT, r, dv, edge, (u32)zone);
    else CALL4(SBC2_BUMP, r, dv, edge, (u32)zone);
    SP += 176;
    return zone;
}

#define VSYNC            0x8003BE30u   /* VSync(-1) : compteur d'images */
#define GET_TPAGE        0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define SET_DRAW_MODE    0x8002A7C4u   /* SetDrawMode(p, dfe, dtd, tpage, tw) */
#define SBC2_TRACK_DIST  0x8007E4B0u   /* avancée sur la piste (piste, segment) : 0 à 255 */
#define SBC2_FONT_COLOR  0x8008B354u   /* couleur du texte (police, r, v, b) */
#define PLAYER_COLORS    0x8008DD88u   /* 8 x { r, v, b, - } : couleur de chaque rider sur la barre */
#define S_START          0x8008DDA8u   /* "S" (départ) */
#define S_FINISH         0x8008DDACu   /* "F" (arrivée) */

/* chaîne la primitive p dans l'entrée e d'une table d'ordre */
static void link_prim(u32 e, u32 p) {
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(e) & 0x00ffffffu));
    wr32(e, (rd32(e) & 0xff000000u) | (p & 0x00ffffffu));
}

/* TILE (16 octets) en (x, y), w x h, couleur (r, v, b), code 0x60 (+2 : semi-transparent) */
static void tile_set(u32 p, s16 x, s16 y, s16 w, s16 h, u8 r, u8 g, u8 b) {
    wr8(p + 3, 3);
    wr8(p + 7, 0x60);
    wr8(p + 4, r); wr8(p + 5, g); wr8(p + 6, b);
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y); wr16(p + 12, (u16)w); wr16(p + 14, (u16)h);
}

/* 0x8006D2A4 : barre d'avancée de la course en haut à gauche (de « S » à « F ») : un carré de 4 x 4 par rider (8,
 * 4744 octets chacun : +0 s16 segment, +3 u8 couleur), placé selon son avancée sur la piste ; celui du joueur
 * (rider 0) clignote ; fond blanc semi-transparent */
static void sbc2_draw_progress_bar(u32 ot, u32 riders) {
    SP -= 168;
    const s16 x0 = -144, y0 = -120, w = 112, h = 13, mw = 4, mh = 4;
    s32 track = rds16(rd32(SBC2_COURSE) + 20);
    u32 p = rd32(GS_PACKET_P);
    s32 t = (s32)CALL1(VSYNC, (u32)-1);
    int blink = t % 25 - 12 > 0;
    u32 entry = 3;                                    /* entrées 3, 4… de la table d'ordre, une par carré */
    for (int i = 0; i < 8; i++) {
        u32 rd = riders + 4744 * (u32)i;
        if (i == 0 && !blink) continue;
        u8 c = rd8(rd + 3);
        s32 v = (s32)CALL2(SBC2_TRACK_DIST, (u32)track, (u32)(s32)rds16(rd));
        s32 x = mul32(w - mw, v) / 255;
        u32 col = PLAYER_COLORS + 4 * (u32)c;
        tile_set(p, (s16)(x0 + x), (s16)(y0 + c + 1), mw, mh, rd8(col), rd8(col + 1), rd8(col + 2));
        link_prim(rd32(ot + 4) + 4 * entry++, p);
        p += 16;
    }
    tile_set(p, x0, y0, w, h, 255, 255, 255);
    wr8(p + 7, 0x62);
    link_prim(rd32(ot + 4) + 4 * entry, p);
    wr32(GS_PACKET_P, p + 16);
    u32 tp = CALL4(GET_TPAGE, 0, 0, 0, 0);
    wr32(SP + 16, 0);
    CALL4(SET_DRAW_MODE, SP + 80, 0, 0, tp & 0xffff);
    CALL2(SBC2_ADD_MODE, rd32(ot + 4) + 4 * entry, SP + 80);
    s32 ty = y0 + (h - 8) / 2;
    CALL4(SBC2_FONT_COLOR, rd32(HUD_FONT), 32, 255, 32);
    wr32(SP + 16, (u32)ty); wr32(SP + 20, 0);
    CALL4(SBC2_PRINT, rd32(ot + 4) + 12, rd32(HUD_FONT), S_START, (u32)(x0 - 8));
    CALL4(SBC2_FONT_COLOR, rd32(HUD_FONT), 32, 32, 255);
    wr32(SP + 16, (u32)ty); wr32(SP + 20, 0);
    CALL4(SBC2_PRINT, rd32(ot + 4) + 12, rd32(HUD_FONT), S_FINISH, (u32)(x0 + w));
    CALL4(SBC2_FONT_COLOR, rd32(HUD_FONT), 128, 128, 128);
    SP += 168;
}

#define MEMSET           0x80044D20u
#define SQUARE_ROOT0     0x8001F97Cu   /* SquareRoot0(x) : racine carrée entière */
#define RATAN2           0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define BUMP_SPIN        0x8009BBA8u   /* s32 : rotation imposée par le choc en cours (lue par sbc2_racerBumpResponse) */

/* SQR du GTE sur le VECTOR (3 x s32) v du jeu, carrés rendus en place ; renvoie la racine de x² + z² */
static s32 gte_len_xz(u32 v) {
    gte_load(9, v); gte_load(10, v + 4); gte_load(11, v + 8);
    gte_command(0x4AA00428);                        /* SQR : carrés des composantes */
    wr32(v, gte_read_data(25)); wr32(v + 4, gte_read_data(26)); wr32(v + 8, gte_read_data(27));
    return (s32)CALL1(SQUARE_ROOT0, rd32(v) + rd32(v + 8));
}

/* 0x80072860 : choc du rider r (position pos, vecteurs s32) contre un bord court du décor de s à e (genre kind 57
 * à 60 : rayons d'approche et de choc, hauteur), vu de dessus. Si le rider est assez près du bord (et pas trop
 * près de s), il est repoussé (sbc2_racerBumpResponse, sauf genre 60) ; renvoie -1 (choc de côté), -2 (de face) ou
 * 0. Un frôlement fait un bruit (31) */
static s32 sbc2_short_edge_hit(u32 r, u32 s, u32 e, u32 pos, s32 kind) {
    SP -= 176;
    u32 edge = SP + 48, push = SP + 56, v = SP + 64;
    s32 result = 0, side = -1, sound = -1, near, hit;
    s8 dir = rds8(r + R_DIR);
    s32 y = rds32(pos + 4);
    s16 track = rds16(rd32(SBC2_COURSE) + 20);
    /* bord (s16 x, 0, z) et sa normale vue de dessus (s32 z, 0, -x) */
    s16 ex = (s16)(rd32(e) - rd32(s)), ez = (s16)(rd32(e + 8) - rd32(s + 8));
    wr16(edge, (u16)ex); wr16(edge + 2, 0); wr16(edge + 4, (u16)ez); wr16(edge + 6, 0);
    wr32(push, rd32(edge)); wr32(push + 4, rd32(edge + 4));
    switch (kind) {
    case 57:
        if (track == 9) { near = 512; hit = 512; kind = 1; } else { near = 768; hit = 256; }
        y -= 3328;
        break;
    case 58: near = 256; hit = 256; y -= 3328; if (track == 9) kind = 1; break;
    case 59: near = 1536; hit = 768; y -= 10240; if (track == 9) kind = 1; break;
    case 60: near = 128; hit = 128; y -= 3328; break;
    default: SP += 176; return 0;
    }
    if (max32(rds32(s + 4), rds32(e + 4)) < y) { SP += 176; return 0; }   /* rider au-dessus du bord */
    /* distance à la droite du bord */
    s32 nx = ez, nz = -ex;
    s32 dist = (s32)((u32)mul32(nx, (s32)(rd32(pos) - rd32(s))) + (u32)mul32(nz, (s32)(rd32(pos + 8) - rd32(s + 8))));
    if (dist < 0) { side = 1; dist = -dist; }
    wr32(v, (u32)nx); wr32(v + 4, 0); wr32(v + 8, (u32)nz);
    s32 len = gte_len_xz(v);
    if (len == 0) { SP += 176; return 0; }
    dist = mips_div(dist, len);
    if (near < dist) { SP += 176; return 0; }
    /* au-delà d'un bout : distance à e */
    s32 ds = (s32)((u32)mul32(ex, (s32)(rd32(pos) - rd32(s))) + (u32)mul32(ez, (s32)(rd32(pos + 8) - rd32(s + 8))));
    s32 de = (s32)((u32)mul32(ex, (s32)(rd32(pos) - rd32(e))) + (u32)mul32(ez, (s32)(rd32(pos + 8) - rd32(e + 8))));
    s32 dline = dist;
    if ((ds > 0 && de > 0) || (ds < 0 && de < 0)) {
        s32 dx = (s32)(rd32(pos) - rd32(e)), dz = (s32)(rd32(pos + 8) - rd32(e + 8));
        s32 d = (s32)((u32)mul32(dx, dx) + (u32)mul32(dz, dz));
        dist = d < 0 ? (s32)(0u - (u32)d) : d;
        wr32(v, (u32)dx); wr32(v + 8, (u32)dz);
        len = gte_len_xz(v);
        if (len != 0) dist = mips_div(dist, len);
        if (near < dist) { SP += 176; return 0; }
    }
    /* distance à s */
    s32 dx = (s32)(rd32(pos) - rd32(s)), dz = (s32)(rd32(pos + 8) - rd32(s + 8));
    s32 d = (s32)((u32)mul32(dx, dx) + (u32)mul32(dz, dz));
    s32 dist_s = d < 0 ? (s32)(0u - (u32)d) : d;
    wr32(v, (u32)dx); wr32(v + 8, (u32)dz);
    len = gte_len_xz(v);
    if (len != 0) dist_s = mips_div(dist_s, len);
    if (hit < dist_s && dist <= hit) {
        s32 spin;
        if (dline < hit / 4) {                        /* de face : repoussé selon la normale */
            result = -2;
            spin = 0;
            wr16(push, (u16)ez); wr16(push + 2, 0); wr16(push + 4, (u16)(0u - (u32)(u16)ex));
        } else {                                      /* de côté : le long du bord, un peu vers l'extérieur */
            result = -1;
            s32 px = (s32)((u32)ex + (u32)mul32((s16)(ez / 3), side));
            s32 pz = (s32)((u32)(u16)ez + (u32)mul32(-ex / 3, side));
            if (side < 0) { px = (s32)(0u - (u32)px); pz = (s32)(0u - (u32)pz); }
            wr16(push, (u16)px); wr16(push + 2, 0); wr16(push + 4, (u16)pz);
            s32 a = (s32)CALL2(RATAN2, (u32)(hit - dline), (u32)hit);
            if (a < 0) a = -a;
            s32 k = a <= 1024 ? 3 * a : 3 * (2048 - a);
            spin = k * 30 / 1024 + 15;
        }
        if (kind != 60) {
            wr32(BUMP_SPIN, (u32)spin);
            CALL4(SBC2_BUMP, r, edge, push, (u32)kind);
            wr32(BUMP_SPIN, 0);
        }
    } else if (near < dist_s && track != 8) {
        sound = 31;
    }
    if (sound >= 0 && dir == 0) CALL2(CMDQ_ADD, (u32)sound, rd8(r + R_HUMAN));
    SP += 176;
    return result;
}

#define SQUARE_ROOT12    0x8001FCACu   /* SquareRoot12(x) : racine carrée en virgule fixe */
#define RSIN             0x8001F6ACu   /* rsin(a) (4096 = un tour, résultat sur 4096) */
#define RCOS             0x8001F778u   /* rcos(a) */
#define SBC2_PLAY_REACTION 0x8006AFB8u /* voix de réaction du rider (échantillon, couleur du rider) */
#define BUMP_SLOW        0x8008E280u   /* s16[5][3] : freinage selon la classe de bord et la force du choc */
#define BUMP_LIMITS      0x8008E2A0u   /* s16[5][3] : seuils de violence du choc, selon la classe de bord */

/* champs du rider pour les chocs */
#define R_HEADING       474     /* s16 : cap (12 bits) */
#define R_CAMERA        1752    /* u32 : caméra du rider (+0 s16 : mode, 3 = vue de loin) */
#define R_FALL          1844    /* u32 : chute (1 ou 2 : glissade, 3, 4 : chute) */
#define R_FALLING       1848    /* u32 : chute en cours */
#define R_WOBBLE        1856    /* s16 x 2 : déséquilibre (+1856, +1858) */
#define R_BUMP_LOCK     1888    /* s16 : posé à 90 par un choc de face */
#define R_HEAD_LOCK     1902    /* s16 : non nul : le cap n'est pas changé par le choc */
#define R_BUMP_LAST     1904    /* s16 : -1 après un choc */
#define R_FALLS         3294    /* u16 : nombre de chutes */
#define R_VX            18672   /* s32 : vitesse x */
#define R_VZ            18680   /* s32 : vitesse z */
#define R_SPEED         18688   /* s32 : vitesse au sol */
#define R_SPEED_FALL    18692   /* s32 : vitesse au moment de la chute */
#define R_COUNTS_FALLS  18720   /* s16 : non nul : les chutes sont comptées */

/* classe de bord (ligne des tables de choc) et son : 1 (bruit 11 ; 30 sur la piste 5), 2 et 3 (30), 4 (12) ;
 * autres zones : 0 (10) */
static int bump_class(s32 zone, s32 *snd) {
    switch (zone) {
    case 5: case 7: case 29: case 34: case 35:
        *snd = rds16(rd32(SBC2_COURSE) + 20) == 5 ? 30 : 11; return 1;
    case 3: case 9: case 10: case 27: case 30: *snd = 11; return 1;
    case 4: *snd = 30; return 2;
    case 11: case 12: case 28: case 31: case 33: case 57: case 58: case 59: *snd = 30; return 3;
    case 70: *snd = 12; return 4;
    default: *snd = 10; return 0;
    }
}

/* son du choc (une fois tous les 12 tours de COL_TIMER), seulement pour le joueur hors de la vue de loin */
static void bump_sound(u32 r, s32 snd, s8 dir, s16 cam) {
    if (dir == 0 && cam != 3) {
        CALL2(CMDQ_ADD, (u32)snd, rd8(r + R_HUMAN));
        wr32(COL_TIMER, 12);
    }
}

/* chute (fall : 2 ou 1 selon le côté pour une glissade, 3 ou 4) si elle n'est pas déjà en cours */
static void bump_fall(u32 r, u32 falling, u32 fall) {
    if (rd32(r + R_FALLING) != 0) return;
    wr32(r + R_FALLING, falling);
    wr32(r + R_FALL, fall);
    wr32(r + R_SPEED_FALL, rd32(r + R_SPEED));
    if (rds16(r + R_COUNTS_FALLS) != 0 && rds16(rd32(r + R_CAMERA)) != 3)
        wr16(r + R_FALLS, (u16)(rd16(r + R_FALLS) + 1));
}

/* 0x80073714 : réaction du rider r à un choc contre un bord de zone zone (d : déplacement, edge : bord, vecteurs
 * s16 x en +0, z en +4) : selon la vitesse et l'angle d'attaque, rien, déséquilibre, glissade ou chute ; le rider
 * repart le long du bord (ou à rebours), freiné ; sons et voix */
static void sbc2_racerBumpResponse(u32 r, u32 d, u32 edge, s32 zone) {
    SP -= 168;
    s16 cam = rds16(rd32(r + R_CAMERA));
    u8 human = rd8(r + R_HUMAN);
    s8 dir = rds8(r + R_DIR);
    u8 color = rd8(rd32(r + R_PLAYER_DATA) + 3);
    s32 dx = rds16(d), dz = rds16(d + 4);
    /* angle du déplacement par rapport au cap : choc vers l'arrière ? */
    s32 a = rds16(r + 3164) == 0 ? (s32)CALL2(RATAN2, (u32)-dx, (u32)-dz) : (s32)CALL2(RATAN2, (u32)dx, (u32)dz);
    a = (s32)((u32)(a - rds16(r + R_HEADING)) << 20) >> 20;
    int backward = (u32)(a + 1024) >= 2049;
    s32 force = 400 * (s32)CALL1(SQUARE_ROOT0, (u32)mul32(dx, dx) + (u32)mul32(dz, dz));
    s32 a_edge = (s32)CALL2(RATAN2, (u32)(s32)rds16(edge), (u32)(s32)rds16(edge + 4));
    s32 a_move = (s32)CALL2(RATAN2, (u32)dx, (u32)dz);
    s32 vx = rds32(r + R_VX) >> 6, vz = rds32(r + R_VZ) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT12, (u32)mul32(vx, vx) + (u32)mul32(vz, vz));
    s32 rel = (s32)((u32)(a_move - a_edge) << 20) >> 20;   /* angle d'attaque */
    s32 out_dir = a_edge - rel;                              /* direction de rebond */
    s32 arel = rel < 0 ? -rel : rel;
    s32 attack = arel <= 1024 ? arel : 2048 - arel;
    s32 snd;
    int cls = bump_class(zone, &snd);
    if (snd >= 0 && rd32(COL_TIMER) == 0) { bump_sound(r, snd, dir, cam); snd = -1; }
    /* violence du choc : force et angle d'attaque */
    s32 f = (36 * force / 10) * 17 / 45056;
    s32 ang = attack * 90 / 1024;
    s32 spin = rds32(BUMP_SPIN);
    if (spin == 0) spin = ang;
    s32 score = 75 * (f - 40) + 100 * (spin - 15);
    int lvl = 0;
    while (lvl < 3 && !(score < rds16(BUMP_LIMITS + 6 * (u32)cls + 2 * (u32)lvl))) lvl++;
    int react;
    switch (lvl) {
    case 0: react = 0; break;
    case 1: react = 1; break;
    case 2: react = 3; snd = 8; break;
    default:
        if (zone == 70) { react = 3; snd = 8; } else { react = 4; snd = 7; }
        break;
    }
    if (f >= 41 && ang >= 76 && zone != 70) { snd = 9; react = 5; }
    if (spin < 16 || f < 40) react = 0;
    /* freinage */
    s32 col = f / 40;
    if (col >= 3) col = 2;
    s32 slow = 9000 - mul32(ang / 5, rds16(BUMP_SLOW + 6 * (u32)cls + 2 * (u32)col));
    if (slow < 100) slow = 100;
    /* nouveau cap : inchangé (1), le long du bord (2) ou à rebours (3) */
    int turn = col == 2 ? (ang < 45 ? 2 : 3) : ang >= 60 ? 3 : col != 0 ? 2 : 1;
    s32 head;
    if (turn == 1) head = rds16(r + R_HEADING);
    else {
        head = out_dir;
        if (turn == 3) { wr16(r + R_BUMP_LOCK, 90); head -= 2048; }
        if (rds16(r + 3164) == 0) head -= 2048;
        if (backward) head -= 2048;
    }
    if (rds16(r + R_HEAD_LOCK) == 0) wr16(r + R_HEADING, (u16)((s32)((u32)head << 20) >> 20));
    s32 voice = -1;
    switch (react) {
    case 1: case 2: {
        s16 w = react == 1 ? 30 : 15;
        if (arel > 1024) w = (s16)-w;
        wr16(r + R_WOBBLE + 2, (u16)w);
        wr16(r + R_WOBBLE, (u16)w);
        voice = 45;
        break;
    }
    case 3:
        if (rd32(r + R_FALLING) == 0) bump_fall(r, 1, arel <= 1024 ? 2 : 1);
        if (human != 0) CALL2(CMDQ_ADD, 7, human);
        voice = 45;
        break;
    case 4: case 5:
        bump_fall(r, 2, react == 4 ? 3 : 4);
        if (human != 0) CALL2(CMDQ_ADD, 8, human);
        break;
    default: break;
    }
    if (dir == 0 && human != 0 && cam != 3 && voice >= 0) CALL2(SBC2_PLAY_REACTION, (u32)voice, color);
    wr32(r + R_TRIG + 20, 0);
    wr32(r + R_TRIG + 16, 0);
    if (rds16(r + R_HEAD_LOCK) == 0) wr32(r + R_TRIG + 32, 0);
    /* vitesse après le choc, dans la direction de rebond */
    speed = mul32(speed, slow) / 10000;
    if (speed < 14724) speed = 14723;
    s32 s = speed >> 6;
    wr32(r + R_VX, (u32)mul32(s, (s32)CALL1(RSIN, (u32)out_dir) >> 6));
    s32 nvz = mul32(s, (s32)CALL1(RCOS, (u32)out_dir) >> 6);
    s32 qx = rds32(r + R_VX) >> 6, qz = nvz >> 6;
    wr32(r + R_VZ, (u32)nvz);
    wr32(r + R_SPEED, CALL1(SQUARE_ROOT12, (u32)mul32(qx, qx) + (u32)mul32(qz, qz)));
    if (snd >= 0 && rd32(COL_TIMER) == 0) bump_sound(r, snd, dir, cam);
    if (dir <= 0) wr32(COL_LAST, 0);
    wr16(r + R_BUMP_LAST, 0xFFFF);
    SP += 168;
}

/* ------------------------------------------------------------------ adaptateurs */
static void sbc2_hud_draw_offset_(void)   { sbc2_hud_draw_offset(A0, A1, A2); }
static void sbc2_hud_draw_at_(void)       { sbc2_hud_draw_at(A0, A1, A2); }
static void sbc2_hud_draw_centered_(void) { sbc2_hud_draw_centered(A0, A1); }
static void sbc2_hud_draw_panel_(void)    { sbc2_hud_draw_panel(A0, A1, A2, A3); }
static void sbc2_hud_draw_kind_(void)     { sbc2_hud_draw_kind(A0, (s32)A1); }
static void sbc2_draw_number_(void)       { V0 = sbc2_draw_number(A0, (s32)A1, A2, A3, (s32)game_arg(4)); }
static void sbc2_draw_number3_red_(void)  { V0 = sbc2_draw_number3_red(A0, (s32)A1, A2, A3); }
static void sbc2_draw_gauge_(void)        { sbc2_draw_gauge(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }
static void sbc2_draw_time_(void)         { sbc2_draw_time(A0, A1, A2, A3); }
static void sbc2_draw_time_text_(void)    { sbc2_draw_time_text(A0, A1, A2, A3); }
static void sbc2_draw_two_times_(void)    { sbc2_draw_two_times(A0, A1, A2, A3); }
static void sbc2_draw_value_pair_(void)   { sbc2_draw_value_pair(A0, A1, A2, (s32)A3, (s32)game_arg(4)); }
static void sbc2_start_countdown_(void)  { V0 = (u32)sbc2_start_countdown(A0, (s32)A1, A2); }
static void sbc2_segment_cross16_(void) { V0 = sbc2_segment_cross16(A0, A1, A2, A3, game_arg(4)); }
static void sbc2_zone_edges_(void)      { sbc2_zone_edges(A0, A1, A2); }
static void sbc2_model_edge_hit_(void)  { V0 = (u32)sbc2_model_edge_hit(A0, A1, A2, A3, game_arg(4), (s32)game_arg(5)); }
static void sbc2_object_collide_(void)  { V0 = (u32)sbc2_object_collide(A0, A1, A2, (s32)A3, game_arg(4)); }
static void sbc2_draw_progress_bar_(void) { sbc2_draw_progress_bar(A0, A1); }
static void sbc2_short_edge_hit_(void)  { V0 = (u32)sbc2_short_edge_hit(A0, A1, A2, A3, (s32)game_arg(4)); }
static void sbc2_racerBumpResponse_(void) { sbc2_racerBumpResponse(A0, A1, A2, (s32)A3); }

const GameFn game_sbc2_d[] = {
    { 0x80076C70,  34, 0x043F9544, sbc2_hud_draw_offset_,   "sbc2_hud_draw_offset",   0,      95 },
    { 0x80076CF8,  19, 0x183A813E, sbc2_hud_draw_at_,       "sbc2_hud_draw_at",       0,      80 },
    { 0x80076D44,  28, 0x6BF4D0D6, sbc2_hud_draw_centered_, "sbc2_hud_draw_centered", 0,      89 },
    { 0x80076DB4, 132, 0x0C5D2689, sbc2_hud_draw_panel_,    "sbc2_hud_draw_panel",    0,      313 },
    { 0x80076FC4,  76, 0xA59D295D, sbc2_hud_draw_kind_,     "sbc2_hud_draw_kind",     0,      255 },
    { 0x80077928, 111, 0x376711A1, sbc2_draw_number_,       "sbc2_draw_number",       OUT_V0, 226 },
    { 0x80077AE4, 128, 0x85CF94DC, sbc2_draw_number3_red_,  "sbc2_draw_number3_red",  OUT_V0, 215 },
    { 0x80077ED0, 135, 0x46A8ECE3, sbc2_draw_gauge_,        "sbc2_draw_gauge",        0,      139 },
    { 0x800780EC, 480, 0x1C88A8F7, sbc2_draw_time_,         "sbc2_draw_time",         0,      780 },
    { 0x8007886C,  92, 0x0B75AFCB, sbc2_draw_time_text_,    "sbc2_draw_time_text",    0,      738 },
    { 0x80078DF8,  24, 0xA7FACBE3, sbc2_draw_two_times_,    "sbc2_draw_two_times",    0,      1500 },
    { 0x80078E58, 239, 0x00A4D39A, sbc2_draw_value_pair_,   "sbc2_draw_value_pair",   0,      170 },
    { 0x800741E8, 109, 0xAD4C4710, sbc2_start_countdown_,   "sbc2_start_countdown",   OUT_V0, 8265 },
    { 0x80073414, 192, 0xD63E9A9E, sbc2_segment_cross16_,   "sbc2_segment_cross16",   OUT_V0, 62 },
    { 0x8007216C, 445, 0xEA1E987D, sbc2_zone_edges_,        "sbc2_zone_edges",        0,      320 },
    { 0x800702B4, 390, 0xC2CEACA2, sbc2_model_edge_hit_,    "sbc2_model_edge_hit",    OUT_V0, 4481 },
    { 0x8006FF5C, 214, 0xDBCA4BFD, sbc2_object_collide_,    "sbc2_object_collide",    OUT_V0, 14450 },
    { 0x8006D2A4, 287, 0x7D634F40, sbc2_draw_progress_bar_, "sbc2_draw_progress_bar", 0,      1545 },
    { 0x80072860, 459, 0x3E53F539, sbc2_short_edge_hit_,    "sbc2_short_edge_hit",    OUT_V0, 317 },
    { 0x80073714, 605, 0x84AA05DA, sbc2_racerBumpResponse_, "sbc2_racerBumpResponse", 0,      700 },
    { 0 } };
