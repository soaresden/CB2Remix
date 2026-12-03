/* Overlay SBC2.BIN (course contre 7 concurrents, chargé à la même adresse que SBC1) : les 8 concurrents de la course
 * sont des fiches (SBC2_PLAYER_DATA) ; seuls 3 sont affichés comme riders (le joueur et les deux concurrents les
 * plus proches de lui, qui changent de fiche en route) ; les autres avancent d'un segment toutes les +96 images.
 * Ici : avancée et classement des concurrents, podium, préparation de la course, des riders et des fiches,
 * chargement des données et des textures, caméra du rider (départ, suivi, mise à jour).
 *
 * Rider (u32 de SBC2_RIDERS) : comme celui de SBC1 avec 16 octets de plus à partir de +2044 environ : +60 s16
 * segment de la piste, +474 s16 cap, +1752 caméra, +3164 s16 à l'envers, +3262 s16 état (3 -> 4 à l'arrivée),
 * +18724 s16 place, +18728 fiche du concurrent qu'il représente.
 * Fiche (4744 octets) : +0 s16 segment, +3 u8 numéro du concurrent, +88 s16 place, +92 s16 dernier segment (arrivée),
 * +94 s16 niveau, +96 s16 images par segment, +98 s16 images passées dans le segment, +100 s16 compte à rebours du
 * départ (-1 : parti), +102 s16 image de l'arrivée (-1 : pas arrivé), +104 s32 vitesse de base.
 * Les fonctions qui appellent gardent le cadre de pile du code d'origine (SP abaissé d'autant dès l'entrée). */
#include "../game.h"

/* ---- fonctions de l'exe ---- */
/* 0x80061D10 (fin de pause : SOUND_UNMUTE puis CDDA_RESUME) et 0x80066BE0 (chargement des voix) : attendent le
 * CD, pas vérifiables. */
#define SOUND_UNMUTE        0x80016024u   /* rend le son s'il était coupé (SOUND_MUTE) ; 0 s'il l'était, -1 sinon */
#define CDDA_RESUME         0x800174F8u   /* relance la musique du CD-DA mise en pause (mode 6) */
#define SOUND_START         0x80016890u   /* lance les sons de la course (après chargement des voix) */
#define DRAW_SYNC           0x800298B8u   /* DrawSync(mode) */
#define LOAD_IMAGE          0x80029B7Cu   /* LoadImage(rect, pixels) */
#define STORE_IMAGE         0x80029BE0u   /* StoreImage(rect, pixels) */
#define FLIP_IMAGE8         0x80013A34u   /* retourne une image 8 bits de 8 Ko (miroir) */

/* ---- fonctions de l'overlay ---- */
#define SBC2_RACE_STEP      0x80060748u   /* avance les 8 concurrents d'une image (en pause, avance rapide) */
#define SBC2_RANK_AHEAD     0x80060CACu
#define SBC2_RANK_RACE      0x80060FB8u
#define SBC2_RIDER_RANK     0x80061214u   /* choisit le concurrent d'un rider affiché (rider, n1, n2, proche) */
#define SBC2_MODEL_SETUP    0x8008C0E0u   /* prépare un modèle (objet, +16, +20, +24 ; 32, +12 sur la pile) */
#define SBC2_MODEL_FINISH   0x800667CCu   /* fin de la préparation d'un modèle (objet, b, 1, -120 ; 120 sur la pile) */
#define SBC2_PLACE_IN_SEGMENT 0x8006AD00u /* pose l'objet sur le sol (objet, segment, dx, dy ; dz sur la pile) */

/* ---- variables de l'overlay ---- */
#define SBC2_COURSE         0x8009BBFCu   /* u32 : description de la course (+0 s16 genre, +20 s16 piste,
                                             +22 s16 plage du CD-DA, -1 : aucune) */
#define SBC2_RIDERS         0x8009B9A8u   /* u32[3] : riders de la course */
#define SBC2_PLAYER_DATA    0x8009146Cu   /* 8 fiches de 4744 octets (voir plus haut) */
#define SBC2_WAIT0          0x800914D0u   /* s16 : compte à rebours du départ de la fiche 0 (+100) */
#define SBC2_FINISH0        0x800914D2u   /* s16 : image d'arrivée de la fiche 0 (+102) */
#define SBC2_CLOCK          0x80091454u   /* s32 : images depuis le départ (négatif avant) */
#define SBC2_RIDER_STATE    0x80091438u   /* u8[] : état de chaque concurrent (par numéro, +3 de la fiche) */
#define SBC2_MIRROR         0x8008F2E4u   /* s32 : -1 : piste en miroir */
#define SBC2_START_OFS_X    0x8008D66Cu   /* s32[16][3] : décalage x du point de départ (piste, variante) */
#define SBC2_START_OFS_Z    0x8008D72Cu   /* s32[16][3] : décalage z */
#define SBC2_MIRROR_RECT    0x8008DBE0u   /* RECT de la texture à retourner pour le miroir */
#define SBC2_MODEL_FILES    0x8009A968u   /* u32 : listes des objets (paquet files +20 relogé ; +3 u8 nombre,
                                             +4… pointeurs ; 100 morceaux du modèle d'un rider) */
#define SBC2_MODEL_TEX      0x8009A980u   /* u32 : paquet des textures des riders (files +16 ; une par numéro) */
#define SBC2_MODEL_ANIM     0x8008F1ACu   /* données d'animation données aux modèles (+432) */

#define SBC2_START_CAMERA   0x80063208u
#define SBC2_RIDER_TAKE     0x80060130u   /* donne à un rider (affiché) la fiche d'un concurrent (rider, fiche, -1, x) */
#define SBC2_PLACE_BOOST    0x80091448u   /* u32 : s16[] par place du joueur : % de vitesse en plus (devant lui) ou en
                                             moins (derrière lui, valeur négative) pour les concurrents */
#define SBC2_SEG_LINKS      0x8009A958u   /* u32 : embranchements de la piste, 8 octets { s16 segment, s16 suivant,
                                             s16 suivant pour les concurrents de niveau non nul (-1 : aucun) } */
#define SBC2_SEG_LINKS_N    0x8009A95Cu   /* s32 : nombre d'embranchements */
#define SBC2_TRACK_SPEEDS   0x8008EBC0u   /* u32[] par piste : s16[] diviseur de vitesse par niveau de concurrent */

#define PD_SIZE 4744
static u32 fiche(int i) { return SBC2_PLAYER_DATA + (u32)i * PD_SIZE; }
static u32 rider_fiche(int i) { return rd32(rd32(SBC2_RIDERS + 4 * i) + 18728); }

/* segment qui suit seg pour le concurrent f (embranchements de la piste, sinon seg + 1) */
static s32 next_segment(u32 f, s32 seg) {
    s32 n = rds32(SBC2_SEG_LINKS_N);
    u32 t = rd32(SBC2_SEG_LINKS);
    for (int i = 0; i < n; i++, t += 8) {
        if (seg != rds16(t)) continue;
        s32 s = rds16(t + 4);
        if (s < 0 || rds16(f + 94) == 0) s = rds16(t + 2);
        return s;
    }
    return seg + 1;
}

/* 0x80060748 : avance d'une image les 8 concurrents de la course (fiches) : nombre d'images par segment (+96)
 * d'après la vitesse de chacun, ajustée selon la place du joueur ; les fiches des riders affichés suivent leur
 * rider ; les autres avancent d'un segment toutes les +96 images, jusqu'au dernier (arrivée notée en +102).
 * paused != 0 : seulement le calcul des vitesses (pas de compte à rebours ni d'avancée) ; ff != 0 : avance
 * rapide (fiches des riders affichés non mises à jour, ni classement). Puis replace les riders affichés. */
static void sbc2_race_step(s32 paused, s32 ff) {
    u32 r0 = rd32(SBC2_RIDERS), course = rd32(SBC2_COURSE);
    s32 place = rds16(r0 + 18724), seg0 = rds16(r0 + 60);
    s32 boost = rds16(rd32(SBC2_PLACE_BOOST) + 2 * place - 2);
    for (int i = 0; i < 8; i++) {
        u32 f = fiche(i);
        s32 p = rds16(f + 88);
        u32 speed = rd32(f + 104);
        s32 adj = 0;
        if ((boost > 0 && p < place) || (boost < 0 && place < p)) {
            if (boost > 0) { speed += speed * (u32)boost / 100; adj = 1; }
            else { speed -= speed * (u32)-boost / 100; adj = -1; }
        }
        u32 div = (u32)(s32)rds16(rd32(SBC2_TRACK_SPEEDS + 4 * rds16(course + 20)) + 2 * rds16(f + 94));
        s32 q = (s32)(speed * 25 / div);    /* diviseur nul : break 7 dans l'origine */
        wr16(f + 96, (u16)(q / 1000 + adj));
    }
    u32 shown[3];                                  /* numéros des riders affichés */
    if (ff == 0) {
        for (int j = 0; j < 3; j++) {
            u32 r = rd32(SBC2_RIDERS + 4 * j), f = rd32(r + 18728);
            wr16(f + 0, rd16(r + 60));
            s32 v = rds16(f + 96);
            wr16(f + 98, (u16)(v / 2));
            wr16(f + 88, rd16(r + 18724));
            shown[j] = rd8(f + 3);
            s32 fin = rds16(f + 102);
            if (fin != 0 && (rds16(f + 0) < rds16(f + 92) || fin > 0)) continue;
            if (rds16(SBC2_FINISH0) >= 0 && j != 0) continue;
            wr16(f + 102, (u16)rd32(SBC2_CLOCK));  /* arrivée */
            if (j == 0 && rds16(r + 3262) == 3) wr16(r + 3262, 4);
        }
    }
    for (int i = 0; i < 8; i++) {
        u32 f = fiche(i);
        if (paused == 0) {
            s32 w = rds16(f + 100);
            if (w >= 0) wr16(f + 100, (u16)(w - 1));
            else if (rds32(SBC2_CLOCK) < 0 && rds16(f + 88) == 1) wr32(SBC2_CLOCK, 0);
        }
        int k = 3;
        if (ff == 0)
            for (k = 0; k < 3; k++) if (rd8(f + 3) == shown[k]) break;
        if (paused != 0 || k < 3 || rds16(f + 100) >= 0) continue;
        s32 n = rds16(f + 98);
        if (ff == 0 && rd8(SBC2_RIDER_STATE + rd8(f + 3)) < 3) {
            /* concurrent proche du joueur : tenu entre 2 segments derrière et 3 devant lui */
            s32 s, goal = rds16(f + 92);
            if (rds16(f + 88) < place) s = goal < seg0 + 3 ? goal - 1 : seg0 + 3;
            else s = seg0 - 2 >= 0 ? seg0 - 2 : 0;
            if (rds16(f + 0) < goal && s >= goal) { n = rds16(f + 96); wr16(f + 0, (u16)goal); }
            else { wr16(f + 0, (u16)s); n = 0; }
        }
        if (n < rds16(f + 96)) { wr16(f + 98, (u16)(n + 1)); continue; }
        s32 s = next_segment(f, rds16(f + 0));
        if (s >= rds16(f + 92)) {
            if (rds16(f + 102) <= 0) wr16(f + 102, (u16)rd32(SBC2_CLOCK));
            s = rds16(f + 92);
        }
        wr16(f + 0, (u16)s);
        wr16(f + 98, 0);
    }
    if (rds16(SBC2_WAIT0) < 0) CALL0(SBC2_RANK_RACE);
    else CALL0(SBC2_RANK_AHEAD);
}

/* 0x80060CAC : avant le départ : classe les 8 concurrents par place, prend les deux qui précèdent (ou suivent) le
 * premier encore en attente, sans la fiche du joueur, et les donne aux riders 1 et 2 (chacun garde le sien s'il en
 * fait partie). Tableaux sur la pile du jeu, comme l'origine (qui y relit parfois au-delà de ses tableaux). */
static void sbc2_rank_ahead(void) {
    u32 place = SP + 16, work = SP + 48, of_rider = SP + 80, order = SP + 96, pick = SP + 128, pick_n = SP + 136;
    u32 f0 = rider_fiche(0);
    for (int i = 0; i < 8; i++) {
        u32 v = (u32)(s32)rds16(fiche(i) + 88);
        wr32(place + 4 * i, v);
        wr32(work + 4 * i, v);
        for (int j = 0; j < 3; j++) if (rider_fiche(j) == fiche(i)) wr32(of_rider + 4 * j, (u32)i);
    }
    for (int k = 0; k < 8; k++) {                  /* tri par place croissante */
        s32 best = 256, bi = -1;
        for (int i = 0; i < 8; i++) {
            s32 v = rds32(work + 4 * i);
            if (v < best) { best = v; bi = i; }
        }
        wr32(order + 4 * k, (u32)bi);
        wr32(work + 4 * bi, 4096);
    }
    for (int s = 0; s < 8; s++) {
        if (rds16(fiche(rds32(order + 4 * s)) + 100) < 0) continue;
        if (s > 0) s--;
        int n = 0;
        for (int k = 0; k < 3; k++) {
            s32 idx = rds32(order + 4 * (s + k));
            u32 f = fiche(idx);
            if (f == f0) continue;
            wr32(pick + 4 * n, f);
            wr32(pick_n + 4 * n, rd32(order + 4 * (s + k)));   /* relu : peut être pick[1] */
            if (++n >= 2) break;
        }
        break;
    }
    for (int j = 1; j < 3; j++) {                  /* le rider j garde sa fiche : la mettre à sa place j - 1 */
        u32 f = rider_fiche(j);
        for (int s = 0; s < 2; s++) {
            if (rd32(pick + 4 * s) != f) continue;
            if (j != s + 1) {
                u32 o = (u32)((s + 1) % 2);
                u32 a = rd32(pick_n + 4 * s), b = rd32(pick_n + 4 * o);
                wr32(pick_n + 4 * s, b); wr32(pick_n + 4 * o, a);
                a = rd32(pick + 4 * s); b = rd32(pick + 4 * o);
                wr32(pick + 4 * s, b); wr32(pick + 4 * o, a);
            }
            break;
        }
    }
    for (int j = 1; j < 3; j++) {
        if (rds32(pick_n + 4 * (j - 1)) < 0) continue;
        u32 r = rd32(SBC2_RIDERS + 4 * j), f = rd32(pick + 4 * (j - 1));
        if (f != rd32(r + 18728)) CALL4(SBC2_RIDER_TAKE, r, f, (u32)-1, 0);
    }
}

/* 0x80061214 : cherche pour le rider affiché r un concurrent pas encore arrivé, autre que n1 et n2 (numéros des deux
 * autres riders) : en course (near == 0) ceux dont l'état est au plus 64, sinon ceux à moins de +92 segments du
 * joueur ; préfère un état différent, puis la place la plus proche de celle du joueur. Le rider prend sa fiche (le
 * concurrent passe d'abord au segment suivant s'il est derrière le joueur), sauf caméra 3 ou 4. */
static void sbc2_rider_rank(u32 r, u32 n1, u32 n2, s32 near) {
    u32 f0 = rider_fiche(0);
    s32 place0 = rds16(f0 + 88), seg0 = rds16(f0 + 0);
    s32 lim = near == 0 ? 64 : rds16(rd32(r + 18728) + 92);
    s32 bp = 8, best = -1;
    for (int i = 0; i < 8; i++) {
        u32 f = fiche(i), num = rd8(f + 3);
        if (rds16(f + 102) >= 0 || num == n1 || num == n2) continue;
        if (near == 0) { if (lim < (s32)rd8(SBC2_RIDER_STATE + num)) continue; }
        else {
            s32 d = rds16(f + 0) - seg0;
            if (d < 0) d = -d;
            if (lim < d) continue;
        }
        s32 st = rd8(SBC2_RIDER_STATE + num), p = rds16(f + 88);
        if (st == lim) {
            if (place0 < p) { if (bp < p || bp < place0) continue; }
            else if (bp < place0 && p < bp) continue;
        }
        lim = st; bp = p; best = i;
    }
    if (best < 0) return;
    u32 f = fiche(best);
    if (rd32(r + 18728) == f) return;
    if (place0 < rds16(f + 88)) wr16(f + 0, (u16)next_segment(f, rds16(f + 0)));
    if ((u32)(rd16(rd32(r + 1752)) - 3) < 2) return;
    CALL4(SBC2_RIDER_TAKE, r, f, (u32)-1, (u32)-1);
}

/* 0x800616C8 : fait avancer le classement sans faire tourner le jeu jusqu'à la fin de l'attente du premier rider
 * (fiche 0 : +100 vaut 180) ; le compteur d'images avance avec, une fois le départ donné */
static void sbc2_race_fast_forward(void) {
    for (;;) {
        CALL2(SBC2_RACE_STEP, 0, (u32)-1);
        if (rds16(SBC2_WAIT0) == 180) break;
        s32 c = rds32(SBC2_CLOCK);
        if (c >= 0) wr32(SBC2_CLOCK, (u32)(c + 1));
    }
}

/* 0x80060FB8 : pour les riders 1 et 2 de la course, les place par rapport aux deux autres (leurs numéros), sauf
 * pendant les 25 images qui suivent l'arrivée d'un rider encore en course */
static void sbc2_rank_race(void) {
    for (int i = 1; i < 3; i++) {
        u32 others[2], mine = 0;
        int k = 0;
        for (int j = 0; j < 3; j++) {
            u32 num = rd8(rd32(rd32(SBC2_RIDERS + 4 * j) + 18728) + 3);
            if (j == i) mine = num; else others[k++] = num;
        }
        u32 rider = rd32(SBC2_RIDERS + 4 * i);
        s32 finish = rds16(rd32(rider + 18728) + 102);
        s32 since = finish >= 0 ? rds32(SBC2_CLOCK) - finish : 0;
        int recent = since < 26;
        if (recent && rd8(SBC2_RIDER_STATE + mine) < 3) continue;
        CALL4(SBC2_RIDER_RANK, rider, others[0], others[1], recent ? 0 : (u32)-1);
    }
}

/* 0x800657E0 : place le rider au point de départ de la piste (variante start : 0 = milieu, -1 = première, autre =
 * troisième ; décalage x opposé sur la piste en miroir), puis garde sa sonde du sol (+40, 88 octets) en +128 */
static void sbc2_place_at_start(u32 r, u32 track, s32 start) {
    u32 var = start == 0 ? 1 : (start != -1 ? 2 : 0);
    u32 e = 12 * track + 4 * var;
    u32 dx = rd32(SBC2_START_OFS_X + e), dz = rd32(SBC2_START_OFS_Z + e);
    if (rds32(SBC2_MIRROR) == -1) dx = (u32)-(s32)dx;
    wr32(SP + 16, (u32)(s32)(s16)dz);
    CALL4(SBC2_PLACE_IN_SEGMENT, r, 1, (u32)(s32)(s16)dx, 0);
    for (int o = 0; o < 88; o += 4) wr32(r + 128 + o, rd32(r + 40 + o));
}

/* 0x800666A4 : prépare le modèle d'un rider : 100 morceaux, texture du rider n (tex), animations */
static void sbc2_loadRacerModels(u32 m, u32 b, u32 tex) {
    u32 files = rd32(SBC2_MODEL_FILES);
    u32 t = rd32(rd32(SBC2_MODEL_TEX) + 4 * tex);
    for (int i = 1; i <= 100; i++) wr32(m + 28 + 4 * i, rd32(files + 4 * i));
    wr32(m + 1244, (u32)-1);
    wr32(m + 1248, (u32)-1);
    wr32(m + 1256, 1);
    wr32(m + 12, t);
    wr32(m + 432, SBC2_MODEL_ANIM);
    wr32(m + 1252, 0);
    wr32(SP + 16, 32);
    wr32(SP + 20, rd32(m + 12));
    CALL4(SBC2_MODEL_SETUP, m, rd32(m + 16), rd32(m + 20), rd32(m + 24));
    for (int i = 1; i <= 100; i++) {
        u32 e = m + 4 * i, p = rd32(e + 28);
        wr32(e + 436, rd32(p + 4));
        u32 q = rd32(rd32(e + 28) + 8);
        wr32(e + 28, rd32(e + 28) + 8);
        wr32(e + 840, rd32(q + 4));
    }
    wr32(SP + 16, 120);
    CALL4(SBC2_MODEL_FINISH, m, b, 1, (u32)-120);
}

/* 0x800669A8 : piste en miroir (a == -1) : retourne la texture du décor (copie en RAM, retournement, renvoi) */
static void sbc2_mirror_texture(s32 a) {
    u32 rect = SP + 16, buf = SP + 24;            /* RECT copié sur la pile, puis 8 Ko de tampon */
    for (int k = 0; k < 8; k++) wr8(rect + k, rd8(SBC2_MIRROR_RECT + k));
    if (a != -1) return;
    CALL2(STORE_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    CALL1(FLIP_IMAGE8, buf);
    CALL2(LOAD_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
}

/* ------------------------------------------------------------------ textures des riders, podium, caméra du départ */
#define UPLOAD_TIM          0x8001EE44u   /* envoie une image d'un paquet en VRAM (image, x et y de la palette, x, y) */
#define FLIP_IMAGE4         0x80013A90u   /* retourne une image 4 bits (quartets échangés) */
#define MEMSET              0x80044D20u
#define ROT_MATRIX_X        0x80020A0Cu   /* RotMatrixX(angle, m) */
#define ROT_MATRIX_Z        0x80020D4Cu   /* RotMatrixZ(angle, m) */
#define GS_IDMATRIX         0x80059160u   /* MATRIX (exe) : matrice unité */
#define POINTS_BY_PLACE     0x80010CD4u   /* s16[] (exe) : points gagnés selon la place */
#define SBC2_STANDINGS      0x8009BBACu   /* u32 : classement de la compétition (+0 s32 manche, 8 x 168 octets :
                                             +160 s16[] place de chaque manche, -1 : pas courue) */
#define SBC2_START_ANGLES   0x8008D4C0u   /* 4 x s32 : angles x, y, z de la caméra du compte à rebours */

/* 0x80066A38 : envoie en VRAM les deux images (planche et tenue ?) du rider de la case slot (0..7) : images
 * pack[25 + 2 * (3 * (n / 4) + n % 4)] et la suivante ; mirror == -1 : retourne aussi la première (4 bits) */
static void sbc2_upload_rider_tex(s32 slot, s32 n, u32 pack, s32 mirror) {
    static const u16 clut_x[2] = { 864, 880 }, ys[2] = { 192, 224 };
    s32 c = slot < 4 ? slot : (slot == 7 ? 4 : slot + 1);
    s32 clut_y = 494 + 2 * c;
    s32 x = 384 + 32 * (slot < 4 ? slot + 4 : slot - 4);
    s32 base = 2 * (3 * (n / 4) + n % 4) + 25;
    for (int k = 0; k < 2; k++) {
        wr32(SP + 16, ys[k]);
        CALL4(UPLOAD_TIM, rd32(pack + 4 * (u32)(base + k)), clut_x[k], (u32)clut_y, (u32)x);
        CALL1(DRAW_SYNC, 0);
    }
    if (mirror == -1) {
        u32 rect = SP + 4136, buf = SP + 40;
        wr16(rect + 0, (u16)x); wr16(rect + 2, ys[0]); wr16(rect + 4, 32); wr16(rect + 6, 64);
        CALL2(STORE_IMAGE, rect, buf);
        CALL1(FLIP_IMAGE4, buf);
        CALL2(LOAD_IMAGE, rect, buf);
    }
    CALL1(DRAW_SYNC, 0);
}

/* 0x80061734 : podium de la compétition : points de chacun des 8 (somme sur les nb manches), puis les 3 premiers
 * dans out (s16[3]) avec le joueur (case +0 de la course) placé à son rang ; renvoie ce rang (0 : premier). Tableaux
 * sur la pile du jeu, comme l'origine. */
static s32 sbc2_podium(u32 out) {
    u32 pts = SP + 32, order = SP + 64, rank = SP + 96, tmp = SP;
    u32 c = rd32(SBC2_COURSE), t = rd32(SBC2_STANDINGS);
    s32 rounds = rds16(c + 42), me = rds16(c + 0);
    for (int i = 0; i < 8; i++, t += 168) {
        wr32(tmp + 4 * i, 0);
        for (int j = 0; j < rounds; j++) {
            s32 p = rds16(t + 160 + 2 * j);
            if (p >= 0) wr32(tmp + 4 * i, rd32(tmp + 4 * i) + (u32)(s32)rds16(POINTS_BY_PLACE + 2 * p));
        }
        wr32(pts + 4 * i, rd32(tmp + 4 * i));
    }
    s32 mine = rds32(pts + 4 * me), r = 0;
    for (int i = 0; i < 8; i++) if (i != me && mine < rds32(pts + 4 * i)) r++;
    for (int k = 0; k < 7; k++) {                   /* les 7 autres par points décroissants */
        s32 best = -1, bi = -1;
        for (int i = 0; i < 8; i++) {
            if (i == me) continue;
            s32 v = rds32(pts + 4 * i);
            if (best < v) { best = v; bi = i; }
        }
        wr32(order + 4 * k, (u32)bi);
        wr32(rank + 4 * bi, (u32)k);
        wr32(pts + 4 * bi, (u32)-2);
    }
    wr32(order + 28, (u32)me);
    wr32(rank + 4 * me, 7);
    if (r < 3) {
        int k = 0;
        for (int i = 0; i < 3; i++) wr16(out + 2 * i, (u16)(i == r ? (u32)me : rd32(order + 4 * k++)));
    } else
        for (int i = 0; i < 3; i++) wr16(out + 2 * i, (u16)rd32(order + 4 * i));
    return r;
}

/* 0x80063208 : caméra du compte à rebours (attente +100 de la fiche du rider) : au-dessus de 70, recule et tourne
 * autour de l'axe z ; en dessous, se redresse (angle x, au plus 1024) ; matrice de la caméra (+56) et vue */
static void sbc2_start_camera(u32 r) {
    u32 f = rd32(r + 18728), cam = rd32(r + 1752);
    s32 w = rds16(f + 100);
    CALL3(MEMSET, SP + 32, 0, 16);
    s32 vx = 0, vy = -rds16(cam + 132), vz = 0;
    s32 ax = rds32(SBC2_START_ANGLES), ay = rds32(SBC2_START_ANGLES + 4), az = rds32(SBC2_START_ANGLES + 8);
    for (int k = 0; k < 32; k += 4) wr32(cam + 56 + k, rd32(GS_IDMATRIX + k));
    if (70 < w) {
        vy -= (w - 70) * 100;
        az = (w - 70) * 17;
    } else {
        s32 d = (70 - w) * 3072 / 70;
        ax -= d > 1024 ? 1024 : d;
    }
    CALL2(ROT_MATRIX_Z, (u32)az, cam + 56);
    CALL2(ROT_MATRIX_X, (u32)ax, cam + 56);
    wr32(cam + 76, (u32)vx); wr32(cam + 80, (u32)vy); wr32(cam + 84, (u32)vz);
    wr32(cam + 124, 0);
    wr32(cam + 52, 0);
    wr16(cam + 44, (u16)ax); wr16(cam + 46, (u16)ay);
    wr32(cam + 36, 0);
    wr16(cam + 48, (u16)az);
    wr32(cam + 420, (u32)(s32)rds16(r + 60));
}

/* ------------------------------------------------------------------ préparation de la course */
#define RIDER_FLIPPED       0x80010CE4u   /* s16 par rider (exe) : texture à retourner en miroir */
#define SBC2_RACE_OPTIONS   0x8009BBE8u   /* u32 : options (+0 s16, +2 s16 : ombres ?) */
#define SBC2_LIGHTS         0x8009BB70u   /* 3 GsF_LIGHT de 16 octets */
#define SBC2_EXTRA_MODEL    0x8009A9ECu   /* modèle particulier des pistes 3 et 4 (0 : aucun) */
#define SBC2_EXTRA_DONE     0x8008F278u   /* s32 : modèle particulier déjà préparé */
#define SBC2_B9B4           0x8009B9B4u   /* s16 : mis à 1 au début de la course */

/* 0x800649E8 : prépare la course (prm : paramètres, +0 rider du joueur, +10 riders de l'ordinateur, +20 piste ;
 * mode : mode de jeu) : enregistrement, lumières, noms des riders (« USER », « CPU »), riders, ombre, affichage,
 * objets particuliers de la piste, sons. Comme sbc1_initRace (sbc1_b.c) avec trois riders. */
static void sbc2_initRace(u32 prm, s32 mode, u32 two, u32 x) {
    s32 course = rds16(prm + 20);
    u32 flip = rds16(RIDER_FLIPPED + 2 * rds16(prm + 0)) ? (u32)-1 : 0;
    u32 opt0 = two ? (u32)-1 : (rds16(rd32(SBC2_RACE_OPTIONS) + 0) ? (u32)-1 : 0);
    u32 opt1 = rds16(rd32(SBC2_RACE_OPTIONS) + 2) ? (u32)-1 : 0;
    u32 cpu = (u32)-1;
    CALL1(0x800651A4u, (u32)course);                /* état de l'enregistrement (sbc1_resetRecord) */
    CALL1(0x800651ECu, (u32)course);                /* lumières de la piste (sbc1_setupLights) */
    CALL3(0x8008C1ACu, SBC2_LIGHTS, SBC2_LIGHTS + 16, SBC2_LIGHTS + 32);
    switch (mode) {
    case 2: case 3: case 4: case 5: case 7: case 8: case 9:
        for (int i = 0; i < 3; i++) {
            u32 r = rd32(SBC2_RIDERS + 4 * i);
            CALL3(0x80075918u, r, i == 0 ? prm : prm + 10, 0);
            static const char user[4] = { 'U', 'S', 'E', 'R' }, cpu_name[4] = { 'C', 'P', 'U', ' ' };
            for (int k = 0; k < 4; k++) wr8(rd32(SBC2_RIDERS + 4 * i) + 3276 + k, (u8)(i == 0 ? user[k] : cpu_name[k]));
        }
        break;
    case 6: cpu = 0; break;
    }
    CALL0(0x80071AE0u);
    wr32(SP + 16, cpu);
    CALL4(0x8005B2ACu, (u32)course, flip, (u32)(s32)(s16)opt0, x);
    CALL1(0x80066F88u, two);
    CALL1(0x8006BA88u, (u32)(s32)(s16)opt1);        /* modèle de l'ombre (sbc1_initShadowPrim) */
    CALL0(0x80074D88u);
    CALL1(0x80075870u, (u32)course);
    CALL0(0x800765ACu);
    wr16(SBC2_B9B4, 1);
    CALL1(0x80081230u, 1);
    if (course >= 3 && course < 5 && rd32(SBC2_EXTRA_MODEL) != 0) {
        CALL4(0x800813A8u, rd32(SBC2_EXTRA_MODEL), (u32)course, (u32)(s32)rds16(SBC2_EXTRA_DONE),
              (u32)(s32)rds16(SBC2_MIRROR));
        wr32(SBC2_EXTRA_DONE, 1);
    }
    CALL1(0x800803B0u, (u32)(s32)rds16(SBC2_MIRROR));
    CALL0(0x80016730u);
    CALL0(SOUND_START);
}

/* ------------------------------------------------------------------ préparation d'un rider */
#define GS_INIT_COORD2      0x8002E628u   /* libgs GsInitCoordinate2(super, coord) */
#define GS_SET_VIEW_INIT    0x8002F830u   /* pose la vue de la caméra (libgs, à préciser) */
#define SBC2_INIT_CAMERA    0x80061D9Cu   /* prépare une caméra (cam, a1, a2, a3, arg4, arg5) */
#define SBC2_SET_CAMERA_MODE 0x80061F28u  /* mode de caméra (rider, mode) */
#define SBC2_RIDER_HEADING  0x80065DACu   /* cap du rider (rider, à l'envers) */
#define SBC2_SEG_INFO       0x80066F90u
#define SBC2_CAM_FLAG       0x8009BD98u   /* s32 : remis à 0 avec la caméra */
#define SBC2_COL_MODE_A     0x8009BBB8u   /* dépend de la course */
#define SBC2_COL_MODE_B     0x8009BBC8u
#define SBC2_TRACK_DOBJ     0x8009A98Cu   /* GsDOBJ2 du décor */
#define SBC2_TRACK_COORD    0x8009A99Cu   /* GsCOORDINATE2 du décor */
#define SBC2_START_SLOTS    0x8008F1F8u   /* 16 octets par place de départ */
#define SBC2_KEYMAP         0x800913C4u   /* u16[] : masque de boutons de chaque commande du rider */

/* combinaisons de figures du rider (13 x 72 octets en +2200) : numéro de figure, puis commandes (indices dans
 * SBC2_KEYMAP, en octets) ; les mêmes que dans SBC1 */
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

/* 0x80065EE8 : prépare le rider r et sa caméra cam (comme sbc1_rider_setup, sbc1_g1.c, avec le rider de SBC2 :
 * 16 octets de plus à partir de +2044 environ) : repères, sondes du sol, placement au départ de la piste
 * (variante start : 0 = milieu, -1 = première, autre = troisième), caméra, figures et commandes, compteurs ;
 * reverse : descente à l'envers ; n : numéro (+2192) ; flag : +18720 */
static void sbc2_rider_setup(u32 r, u32 cam, u32 reverse, u32 n, s32 start, u32 flag) {
    CALL2(GS_INIT_COORD2, 0, r + 392);
    CALL2(GS_INIT_COORD2, r + 392, r + 3176);
    wr32(r + 3204, (u32)-120);
    probe_clear(r + 304);
    wr32(r + 3176, 0);
    for (int i = 0; i < 3; i++) probe_clear(r + 40 + 88 * (u32)i);   /* sonde, sonde précédente, troisième */

    /* point de départ */
    s32 track = rds16(rd32(SBC2_COURSE) + 20);
    u32 var = start == 0 ? 1 : start == -1 ? 0 : 2;
    u32 k = 12 * (u32)track + 4 * var;
    s32 dx = rds32(SBC2_START_OFS_X + k), dz = rds32(SBC2_START_OFS_Z + k);
    if (rds32(SBC2_MIRROR) == -1) dx = -dx;
    wr32(SP + 16, (u32)(s32)(s16)dz);
    CALL4(SBC2_PLACE_IN_SEGMENT, r, 1, (u32)(s32)(s16)dx, 0);
    for (int i = 0; i < 88; i += 4) wr32(r + 128 + i, rd32(r + 40 + i));

    /* repère et caméra */
    wr32(r + 416, 0); wr32(r + 420, 0); wr32(r + 424, 0); wr32(r + 392, 0);
    wr32(r + 1752, cam);
    wr32(SBC2_CAM_FLAG, 0);
    CALL2(GS_INIT_COORD2, 0, cam + 52);
    CALL2(SBC2_SET_CAMERA_MODE, r, 0);
    CALL1(GS_SET_VIEW_INIT, cam + 12);
    wr32(SP + 16, 0); wr32(SP + 20, 0);
    CALL4(SBC2_INIT_CAMERA, cam, 0, 0, 0);
    u16 c0 = rd16(cam);
    wr16(cam + 6, 0); wr16(cam + 8, 0xFFFF); wr16(cam + 2, c0); wr16(cam + 4, c0);
    wr32(cam + 424, 0); wr32(cam + 428, 0); wr32(cam + 432, 0);
    wr32(cam + 420, (u32)(s32)rds16(r + 60));

    /* zone de collision */
    wr16(r + 1836, 0); wr16(r + 1838, 0);
    wr16(r + 1842, (u16)rd32(SBC2_COL_MODE_B));
    wr32(r + 1756, 0); wr32(r + 1824, 0); wr32(r + 1828, 0);
    wr16(r + 1840, (u16)rd32(SBC2_COL_MODE_A));
    wr16(r + 1838, (u16)CALL2(SBC2_SEG_INFO, r + 1756, (u32)(s32)rds16(r + 1836)));

    /* état du rider */
    wr8(r + 1964, 0); wr16(r + 1974, 0); wr32(r + 1968, (u32)-1);
    wr16(r + 1976, 1024); wr16(r + 1972, (u16)-1024); wr16(r + 1978, 1024); wr16(r + 1980, 1024);
    for (u32 o = 1982; o <= 1990; o += 2) wr16(r + o, 0);
    static const u16 m1[] = { 1992, 1996, 2004, 2008, 2016, 2020, 2028, 2032, 2036, 2064, 2076 };
    static const u16 z0[] = { 2000, 2024, 2040, 2060, 2068, 2072, 2080, 2084, 2088 };
    for (unsigned i = 0; i < sizeof m1 / sizeof *m1; i++) wr32(r + m1[i], (u32)-1);
    for (unsigned i = 0; i < sizeof z0 / sizeof *z0; i++) wr32(r + z0[i], 0);
    for (int i = 0; i < 2; i++) { wr32(r + 2044 + 8 * i, (u32)-1); wr16(r + 2048 + 8 * i, 25); wr16(r + 2050 + 8 * i, 0); }
    wr32(r + 2092, SBC2_TRACK_DOBJ);
    CALL2(GS_INIT_COORD2, 0, SBC2_TRACK_COORD);
    wr16(r + 2120, 0);
    for (int i = 11; i >= 0; i--) wr16(r + 2096 + 2 * (u32)i, 0xFFFF);
    wr16(r + 2132, 0);
    for (int i = 4; i >= 0; i--) wr16(r + 2122 + 2 * (u32)i, 0xFFFF);
    run_clear(r + 2140);
    wr16(r + 2192, (u16)n); wr16(r + 2194, 0); wr32(r + 2196, 0);

    /* combinaisons de figures */
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2200 + 72 * (u32)i;
        wr8(e, 0); wr8(e + 2, 0); wr16(e + 4, 0);
    }
    for (int i = 0; i < 13; i++) {
        u32 e = r + 2200 + 72 * (u32)i;
        int nk = COMBOS[i][3] >= 0 ? 3 : COMBOS[i][2] >= 0 ? 2 : 1;
        wr8(e + 1, 15); wr8(e + 3, (u8)nk);
        wr16(e + 6, (u16)COMBOS[i][0]);
        for (int j = 0; j < nk; j++) wr32(e + 8 + 4 * (u32)j, rd16(SBC2_KEYMAP + (u32)COMBOS[i][1 + j]));
    }

    wr32(r + 3136, SBC2_START_SLOTS);
    wr16(r + 3140, 0); wr16(r + 3142, 0); wr16(r + 3144, 0xFFFF);
    for (u32 o = 3146; o <= 3160; o += 2) wr16(r + o, 0);
    wr16(r + 3162, 0xFFFF);
    wr32(r + 3172, 0);
    wr16(r + 3164, reverse ? 42 : 0);
    wr16(r + 18724, 1);
    wr32(r + 18624, 0); wr32(r + 18628, 0); wr16(r + 18632, 0); wr32(r + 18636, 0); wr32(r + 18640, 0);
    wr32(r + 18644, 0); wr32(r + 18652, 0);
    wr16(r + 18720, (u16)flag); wr16(r + 18722, 0);
    wr32(r + 2136, r + 3296);
    wr8(r + 18726, 0); wr8(r + 18727, 0);
    wr16(r + 3262, 0); wr16(r + 3264, 0);
    wr32(r + 18728, 0);
    wr32(r + 3168, (u32)(s32)rds16(r + 3164));
    CALL2(SBC2_RIDER_HEADING, r, reverse);
}

/* ------------------------------------------------------------------ fiches des concurrents */
#define MALLOC              0x8001F270u   /* réserve n octets dans le tas du jeu (arrondi à 16) ; 0 si plein */
#define FREE                0x8001F448u   /* rend un bloc au tas du jeu */
#define RAND                0x80044D30u   /* rand() */
#define SBC2_RACER_SET      0x8008F2E8u   /* s32 : jeu de tables des concurrents (0 ou 1) */
#define SBC2_TBL_GOAL       0x8008D7ECu   /* s16[16] par piste : dernier segment (+92 de la fiche) */
#define SBC2_TBL_SPEED      0x8008D80Cu   /* 2 x 16 pistes x 8 places : s32 vitesse de base */
#define SBC2_TBL_LEVEL      0x8008DA8Cu   /* 2 x 16 pistes x 8 places : s16 niveau (+94 de la fiche) */
#define SBC2_TBL_SPEED_PCT  0x8008DBCCu   /* s16[10] par piste : pourcentage de la vitesse de base */
#define SBC2_LOAD_RACER_MODELS 0x800666A4u

/* 0x80065944 : prépare la fiche f d'un concurrent (slot : place de départ, négative = concurrent de l'ordinateur
 * n° -slot ; id : numéro du personnage) : dernier segment, niveau, vitesse (images par segment, ± 1 au hasard),
 * attente (arg4, 0 : -1) ; modèle du rider (arg5..7). Comme sbc1_initRacers (sbc1_b.c). */
static void sbc2_initRacers(u32 f, s32 slot, u32 id, u32 a4, u32 a5, u32 a6, u32 a7) {
    /* l'origine copie ses tables sur sa pile et lit les copies : de même (piste hors table = lecture plus loin) */
    u32 ta = SP + 16, tsp = SP + 48, tb = SP + 688, tpct = SP + 1008;
    for (int k = 0; k < 32; k++) wr8(ta + k, rd8(SBC2_TBL_GOAL + k));
    for (int k = 0; k < 640; k += 4) wr32(tsp + k, rd32(SBC2_TBL_SPEED + k));
    for (int k = 0; k < 320; k++) wr8(tb + k, rd8(SBC2_TBL_LEVEL + k));
    for (int k = 0; k < 20; k++) wr8(tpct + k, rd8(SBC2_TBL_SPEED_PCT + k));
    s32 course = rds16(rd32(SBC2_COURSE) + 20);
    u32 objs = CALL1(MALLOC, 1268);
    s32 cpu = 0;
    if (slot < 0) { cpu = -slot; slot = ~slot; }
    s32 set = rds32(SBC2_RACER_SET);
    s16 level = rds16(tb + 160 * set + 16 * course + 2 * slot);
    u32 speed = rd32(tsp + 320 * set + 32 * course + 4 * slot);
    wr16(f + 0, 1);
    wr8(f + 2, 255);
    wr32(f + 84, SBC2_START_SLOTS + 16 * (u32)slot);
    wr16(f + 102, 0xFFFF);
    wr8(f + 3, (u8)slot);
    wr16(f + 88, (u16)(cpu + 1));
    wr8(f + 90, (u8)cpu);
    wr8(f + 91, 0);
    wr32(f + 4, id);
    wr32(f + 4 + 68, 0);
    wr32(f + 4 + 72, 0);
    CALL2(SBC2_SEG_INFO, f + 4, 0);
    wr16(f + 92, rd16(ta + 2 * course));
    wr16(f + 94, (u16)level);
    s32 v = (s32)(speed * (u32)(s32)rds16(tpct + 2 * course));
    wr32(f + 108, 0);
    wr32(f + 104, (u32)(v / 100));
    u32 sp = rd32(f + 104);
    u32 div = (u32)(s32)rds16(rd32(SBC2_TRACK_SPEEDS + 4 * course) + 2 * rds16(f + 94));
    s32 n = (s32)(sp * 25 / div) / 1000;           /* diviseur nul : break 7 dans l'origine */
    s32 rnd = (s32)CALL0(RAND);
    wr16(f + 96, (u16)(n - 1 + rnd % 2));
    wr16(f + 98, 0);
    wr16(f + 100, a4 ? (u16)a4 : 0xFFFF);
    wr32(objs + 16, a5);
    wr32(objs + 20, a6);
    wr32(objs + 24, a7);
    CALL4(SBC2_LOAD_RACER_MODELS, objs, 0, (u32)(slot + 1), 0);
    for (int k = 0; k < 16; k += 4) wr32(f + 112 + k, rd32(objs + k));
    wr16(f + 4740, rd16(objs + 1260));
    wr32(f + 4736, rd32(objs + 1264));
    CALL1(FREE, objs);
}

/* ------------------------------------------------------------------ caméra du rider */
#define SQUARE_ROOT_B       0x8001F97Cu   /* racine carrée (autre routine de l'exe) */
#define SQUARE_ROOT0        0x8001FCACu   /* SquareRoot0(x) : racine carrée entière (par le GTE) */
#define RATAN2              0x80025630u   /* ratan2(y, x) : angle (4096 = un tour) */
#define ROT_MATRIX_Y        0x80020BACu   /* RotMatrixY(angle, m) */
#define GS_SET_REF_VIEW2    0x80030984u   /* GsSetRefView2(v) : vue {vp xyz, vr xyz, rz, super} */
#define SBC2_CAMERA_FILTER  0x8006220Cu   /* filtre du tangage de la caméra (cam, tangage, précédent) */
#define SBC2_CAMERA_FIRST   0x800623FCu   /* caméra subjective (rider, valeur gardée +400, actif) */
#define SBC2_CAMERA_FOLLOW  0x80062A28u
#define SBC2_RIDER_MATRIX   0x8008B7E0u   /* matrice du rider d'après ses angles (+472 : x, y, z) */

/* division par 3600 telle que le compilateur l'écrit (multiplication par l'inverse) */
static s32 div3600(s32 x) {
    u32 hi = (u32)(((s64)x * (s32)0x91A2B3C5u) >> 32);
    return ((s32)(hi + (u32)x) >> 11) - (x >> 31);
}

/* 0x80062A28 : caméra qui suit le rider r (modes 0 et 6) : comme sbc1_camera_follow (sbc1_a.c), sauf le cap : vers
 * le rider seulement quand il est à moins de dist (+1796), sinon celui du rider (+474, retourné à l'envers).
 * on : garder les valeurs de l'image précédente */
static void sbc2_camera_follow(u32 r, s32 dist, u32 on) {
    u32 cam = rd32(r + 1752);
    u16 seg = rd16(r + 60);
    s32 pitch = rd16(cam + 276);
    s32 yaw = rds32(cam + 280);
    s32 height = rds32(cam + 284);
    u16 jump = rd16(r + 62);
    u32 pos = r + 44;
    wr16(SP + 32, seg);
    wr16(SP + 40, jump);
    if (on == 0) {
        s32 i = rds32(cam + 396), j = i - 3;
        if (j < 0) j = i + 1;                         /* position la plus ancienne de l'historique */
        u32 e0 = cam + 300 + 24 * (u32)i, e1 = cam + 300 + 24 * (u32)j;
        u32 dx = rd32(e0) - rd32(e1), dz = rd32(e0 + 8) - rd32(e1 + 8);
        s32 a = (s32)CALL1(SQUARE_ROOT_B, dx * dx + dz * dz);
        a = a < 11 ? 0 : (s32)CALL2(RATAN2, rd32(e0 + 4) - rd32(e1 + 4), (u32)a);
        s32 p = (s32)((u32)a * 3600) >> 12;
        if (p > 800) p = 800;
        if (p < -800) p = -800;
        pitch = (s32)CALL3(SBC2_CAMERA_FILTER, cam, (u32)p, (u32)(s32)(s16)pitch);
        s32 k = rds32(cam + 396) + 1;
        u32 e = cam + 300 + (k < 4 ? 24 * (u32)k : 0);
        wr32(SP + 16, rd32(e) - rd32(pos));
        wr32(SP + 20, rd32(e + 4) - rd32(pos + 4));
        wr32(SP + 24, rd32(e + 8) - rd32(pos + 8));
        s32 to;
        if (rds32(r + 1796) < dist) to = (s32)CALL2(RATAN2, rd32(SP + 16), rd32(SP + 24));
        else to = rds16(r + 3164) == 0 ? rds16(r + 474) : rds16(r + 474) - 2048;
        s32 d = (s32)((u32)(to - yaw) << 20) >> 20;
        if ((u32)(d + 91) < 183) yaw = to;
        else yaw += d > 0 ? 91 : -91;
        yaw = (s32)((u32)yaw << 20) >> 20;
        if (rds32(r + 18676) < 0 && jump != 0) {      /* en l'air : la caméra monte */
            height += 10;
            if (-rds16(cam + 134) < height) height = -rds16(cam + 134);
        } else {
            height -= 5;
            if (height < -rds16(cam + 132)) height = -rds16(cam + 132);
        }
    }
    s32 rx = div3600((s32)((u32)pitch << 16) >> 4);
    for (int i = 0; i < 8; i++) wr32(cam + 56 + 4 * i, rd32(GS_IDMATRIX + 4 * i));
    CALL3(ROT_MATRIX_X, (u32)rx, cam + 56, GS_IDMATRIX);
    CALL2(ROT_MATRIX_Y, (u32)yaw, cam + 56);
    wr32(cam + 80, (u32)height);
    wr32(cam + 124, 0);
    wr32(cam + 52, 0);
    wr16(cam + 44, (u16)rx); wr16(cam + 46, (u16)yaw); wr16(cam + 48, 0);
    wr16(cam + 276, (u16)pitch);
    wr32(cam + 280, (u32)yaw);
    wr32(cam + 284, (u32)height);
    wr32(cam + 420, (u32)(s32)(s16)seg);
}

/* distance de recul de la caméra d'après la vitesse du rider */
static u32 follow_distance(u32 r) {
    s32 vx = rds32(r + 18672) >> 6, vz = rds32(r + 18680) >> 6;
    s32 speed = (s32)CALL1(SQUARE_ROOT0, (u32)vx * (u32)vx + (u32)vz * (u32)vz);
    s32 d = (s32)((u32)speed * 36) / 10;
    return (u32)((s32)((u32)d * 17) / 11);
}

/* 0x80063430 : caméra du rider r à chaque image (comme sbc1_update_camera, sbc1_a.c) : pendant le compte à
 * rebours (+100 de la fiche >= 0), caméra du départ ; sinon transition en 4 étapes vers le mode 1, puis selon le
 * mode (+0) : 0 et 6 suivre (6 : plus haut), 1 subjective, 2 fixe en hauteur ; roulis de la vue subjective.
 * Renvoie -1 (0 pendant le compte à rebours) */
static u32 sbc2_update_camera(u32 r, u32 on) {
    u32 cam = rd32(r + 1752);
    s32 lean = rds16(r + 1858), lean0 = rds16(r + 1856);
    s32 cmode = rds16(cam);
    u32 ret = 0, roll = 0;
    if (rds16(rd32(r + 18728) + 100) >= 0) {
        CALL2(SBC2_START_CAMERA, r, on);
        goto view;
    }
    s32 step = rds16(cam + 8);
    if (step >= 0) {                                  /* transition en 4 étapes */
        step++;
        if (step < 4) {
            s32 t = cmode == 0 ? step : 4 - step;
            wr16(cam + 132, (u16)(t * 100 / 4 + 250));
            wr32(cam + 20, (u32)(t << 7));
            wr32(cam + 32, 0);
            cmode = 1;
            wr16(cam + 134, rd16(cam + 132));
        } else {
            CALL2(SBC2_SET_CAMERA_MODE, r, (u32)cmode);
            step = -1;
        }
        wr16(cam + 8, (u16)step);
    }
    s32 zone = rds32(r + 1732);
    if (zone >= 44) zone -= 42;
    ret = (u32)-1;
    switch (cmode) {
    case 0:                                           /* derrière le rider, recul selon la vitesse */
    case 6:                                           /* (6 : plus haut, la hauteur monte de 50) */
        CALL3(SBC2_CAMERA_FOLLOW, r, follow_distance(r), on);
        wr32(cam + 400, 0);
        if (cmode == 6) wr32(cam + 80, rd32(cam + 80) + 50);
        break;
    case 1: {                                         /* vue subjective : cap +3258 selon la zone */
        if (zone == 7) wr16(r + 3258, (u16)(rds16(r + 3164) ? rds16(r + 3258) - 170 : rds16(r + 3258) + 170));
        else if (zone == 8) {
            u16 a = rd16(r + 3256), b = rd16(r + 3258);
            wr16(r + 3258, (u16)((u32)a + b - (((s32)(s16)a + (s16)b) >> 2)));
        } else wr16(r + 3258, rd16(r + 3256));
        s16 keep = rds16(r + 3256);
        s32 v = (s32)((u32)rds16(r + 3258) << 20) >> 20;
        u16 ax = rd16(r + 472), az = rd16(r + 476);  /* matrice du rider avec le seul cap */
        wr16(r + 472, 0); wr16(r + 476, 0);
        wr16(r + 3258, (u16)v);
        wr16(r + 3256, (u16)v);
        CALL1(SBC2_RIDER_MATRIX, r + 472);
        wr16(r + 472, ax); wr16(r + 476, az);
        wr32(cam + 400, CALL3(SBC2_CAMERA_FIRST, r, rd32(cam + 400), on));
        wr16(r + 3256, (u16)keep);
        break;
    }
    case 2: {                                         /* vue fixe en hauteur : matrice unité tournée de 90° */
        u32 c = rd32(r + 1752);
        for (int i = 0; i < 8; i++) wr32(c + 56 + 4 * i, rd32(GS_IDMATRIX + 4 * i));
        CALL3(ROT_MATRIX_X, 1024, c + 56, GS_IDMATRIX);   /* A2 comme dans le jeu */
        wr32(c + 80, (u32)-1000);
        wr32(c + 124, 0);
        wr32(c + 52, 0);
        wr32(c + 420, (u32)(s32)rds16(r + 60));
        wr32(cam + 400, 0);
        break;
    }
    case 5:
        wr32(cam + 400, 0);
        break;
    default:
        break;
    }
    if (on != 0) roll = rd32(cam + 36);
    else if (rds16(cam) == 1) {                       /* roulis de la vue subjective */
        s32 v = rds16(r + 3164) ? rds32(r + 36) : -rds32(r + 36);
        s32 rz = (s32)((u32)v * 360);
        if (lean0 != 0) {
            s32 t = (rz < 0 ? rz + 4095 : rz) >> 12;
            rz = (s32)((u32)rz + (((u32)(lean - lean0) * (u32)(90 - t)) << 7));
        }
        roll = (u32)rz;
        wr32(cam + 36, roll);
    } else if (rds16(cam) == 5) roll = rd32(cam + 36);
    else wr32(cam + 36, 0);
view:
    wr32(rd32(cam + 40), 0);
    CALL1(GS_SET_REF_VIEW2, cam + 12);
    wr32(cam + 36, roll);
    return ret;
}

/* ------------------------------------------------------------------ chargement des données de la course */
#define UPLOAD_IMAGE        0x8001F0B4u   /* envoie une image en VRAM (image, x et y de la palette, x et y) */
#define UPLOAD_IMAGE2       0x8001EFB0u   /* envoie en VRAM une image qui porte sa position */
#define GS_MAP_MODELING_DATA 0x8002EE98u  /* libgs GsMapModelingData(p) */
#define GS_LINK_OBJECT4     0x8003285Cu   /* libgs GsLinkObject4(adresse, GsDOBJ2 *, n) */
#define SBC2_RELOCATE       0x8008655Cu   /* rend absolus les pointeurs d'un paquet chargé */
#define SBC2_RELOC_OFFSETS  0x8008CC7Cu
#define SBC2_SET_TRACK_SEGS 0x80071A94u   /* segments de la piste (paquet +8, +12) */
#define SBC2_MIRROR_TEXTURE 0x800669A8u
#define SBC2_UPLOAD_RIDER_TEX 0x80066A38u
#define SBC2_OBJ_LISTS2     0x8009A984u   /* u32 : paquet des listes d'objets (files +20) */
#define SBC2_OBJ_LIST2      0x8009A96Cu
#define SBC2_TRACK_PACK     0x8009A970u   /* u32 : paquet de la piste (+4, +8, +12, +16, +20, +24, +108) */
#define SBC2_COURSE_INFO    0x8009A974u   /* u32 : description de la piste */
#define SBC2_RACE_INFO      0x8009A978u   /* u32 : description de la course */
#define SBC2_TRACK_C        0x8009A97Cu
#define SBC2_TRACK_MODEL    0x8009A988u   /* u32 : modèle du décor (TMD) */
#define SBC2_TRACK_COORDP   0x8009A990u   /* u32 : repère du décor (pointe SBC2_TRACK_COORD) */
#define SBC2_SKY_MODEL      0x8009BD54u
#define SBC2_EXTRA_MODEL2   0x8009BBC4u   /* modèle particulier des pistes 9 et 13 */

/* 0x80064C9C : charge les données de la course (comme sbc1_loadRaceData, sbc1_b.c) : textures du rider du joueur
 * (rider prm +0, planche +8) et des 7 autres concurrents (numéros du classement), miroir, paquets des objets et de
 * la piste, modèles du décor */
static void sbc2_loadRaceData(u32 files, u32 prm) {
    s32 course = rds16(prm + 20), me = rds16(prm + 0), board = rds16(prm + 8);
    u32 rect = SP + 56;
    u32 flip1 = rds16(RIDER_FLIPPED + 2 * me) ? (u32)-1 : 0;
    u32 flip2 = rds16(RIDER_FLIPPED + 2 * rds16(prm + 10)) ? (u32)-1 : 0;
    wr32(SP + 16, 0);
    CALL4(UPLOAD_IMAGE, rd32(files + 36), 768, (u32)(493 + 2 * me), (u32)(512 + 32 * me));
    CALL1(DRAW_SYNC, 0);
    CALL1(FREE, rd32(files + 36));
    wr32(files + 36, 0);
    CALL1(UPLOAD_IMAGE2, rd32(files + 40));
    CALL1(DRAW_SYNC, 0);
    CALL1(FREE, rd32(files + 40));
    u32 pack = rd32(files + 32);
    wr32(files + 40, 0);
    CALL1(SBC2_RELOCATE, pack);
    wr32(SP + 16, 0);
    CALL4(UPLOAD_TIM, rd32(pack + 4 * (u32)(board + 4)), 768, 509, 320);
    CALL1(DRAW_SYNC, 0);
    for (int i = 0; i < 8; i++)
        if (i != me)
            CALL4(SBC2_UPLOAD_RIDER_TEX, (u32)i, (u32)(s32)rds16(rd32(SBC2_STANDINGS) + 168 * i + 12), pack, flip1);
    CALL1(FREE, rd32(files + 32));
    wr32(files + 32, 0);
    if (rds16(prm + 8) == 23) {                     /* planche 23 : palette et image prises en RAM */
        wr16(rect + 4, 256); wr16(rect + 6, 1); wr16(rect + 0, 768); wr16(rect + 2, 509);
        CALL2(LOAD_IMAGE, rect, 0x801F1E00u);
        wr16(rect + 4, 64); wr16(rect + 6, 64); wr16(rect + 0, 320); wr16(rect + 2, 0);
        CALL2(LOAD_IMAGE, rect, 0x801F2000u);
    }
    CALL2(SBC2_MIRROR_TEXTURE, flip1, flip2);
    wr32(SBC2_MODEL_TEX, rd32(files + 16));
    CALL1(SBC2_RELOCATE, rd32(files + 16));
    wr32(SBC2_OBJ_LISTS2, rd32(files + 20));
    CALL1(SBC2_RELOCATE, rd32(files + 20));
    u32 lists = rd32(SBC2_OBJ_LISTS2);
    wr32(SBC2_OBJ_LIST2, 0);
    wr32(SBC2_MODEL_FILES, lists);
    if (lists != 0) {
        u32 n = rd8(lists + 3);
        for (u32 k = 1; k <= n && n != 0; k++) CALL1(SBC2_RELOC_OFFSETS, rd32(rd32(SBC2_MODEL_FILES) + 4 * k));
    }
    wr32(SBC2_TRACK_PACK, rd32(files + 12));
    CALL1(SBC2_RELOCATE, rd32(files + 12));
    u32 tp = rd32(SBC2_TRACK_PACK);
    wr32(SBC2_COURSE_INFO, rd32(tp + 4));
    wr32(SBC2_RACE_INFO, rd32(tp + 8));
    wr32(SBC2_TRACK_C, rd32(tp + 12));
    CALL2(SBC2_SET_TRACK_SEGS, rd32(tp + 8), rd32(tp + 12));
    u32 model = rd32(rd32(SBC2_TRACK_PACK) + 24);
    wr32(SBC2_TRACK_MODEL, model);
    CALL1(GS_MAP_MODELING_DATA, model + 4);
    CALL3(GS_LINK_OBJECT4, rd32(SBC2_TRACK_MODEL) + 12, SBC2_TRACK_DOBJ, 0);
    tp = rd32(SBC2_TRACK_PACK);
    wr32(SBC2_TRACK_COORDP, SBC2_TRACK_COORD);
    wr32(SBC2_TRACK_DOBJ, 0);
    u32 sky = rd32(tp + 20);
    wr32(SBC2_SKY_MODEL, sky);
    CALL1(GS_MAP_MODELING_DATA, sky + 4);
    if (course == 9 || course == 13) {
        wr32(SBC2_EXTRA_MODEL, 0);
        wr32(SBC2_EXTRA_MODEL2, rd32(rd32(SBC2_TRACK_PACK) + (course == 9 ? 16 : 108)));
    } else if (course >= 3 && course < 5) {
        u32 m = rd32(rd32(SBC2_TRACK_PACK) + 16);
        wr32(SBC2_EXTRA_MODEL2, 0);
        wr32(SBC2_EXTRA_MODEL, m);
    } else {
        wr32(SBC2_EXTRA_MODEL, 0);
        wr32(SBC2_EXTRA_MODEL2, 0);
    }
    if (rd32(SBC2_EXTRA_MODEL) != 0) CALL1(GS_MAP_MODELING_DATA, rd32(SBC2_EXTRA_MODEL) + 4);
    CALL1(0x8007F368u, rd32(files + 24));
    CALL0(0x800650F4u);
}

static void sbc2_race_step_(void)         { SP -= 80; sbc2_race_step((s32)A0, (s32)A1); SP += 80; }
static void sbc2_rank_ahead_(void)        { SP -= 168; sbc2_rank_ahead(); SP += 168; }
static void sbc2_rider_rank_(void)        { SP -= 40; sbc2_rider_rank(A0, A1, A2, (s32)A3); SP += 40; }
static void sbc2_upload_rider_tex_(void)  { SP -= 4184; sbc2_upload_rider_tex((s32)A0, (s32)A1, A2, (s32)A3); SP += 4184; }
static void sbc2_podium_(void)            { SP -= 136; V0 = (u32)sbc2_podium(A0); SP += 136; }
static void sbc2_start_camera_(void)      { SP -= 72; sbc2_start_camera(A0); SP += 72; }
static void sbc2_initRace_(void)          { SP -= 88; sbc2_initRace(A0, (s32)A1, A2, A3); SP += 88; }
static void sbc2_rider_setup_(void) {
    s32 start = (s32)game_arg(4); u32 flag = game_arg(5);
    SP -= 440; sbc2_rider_setup(A0, A1, A2, A3, start, flag); SP += 440;
}
static void sbc2_initRacers_(void) {
    u32 a4 = game_arg(4), a5 = game_arg(5), a6 = game_arg(6), a7 = game_arg(7);
    SP -= 1072; sbc2_initRacers(A0, (s32)A2, A3, a4, a5, a6, a7); SP += 1072;
}
static void sbc2_camera_follow_(void)     { SP -= 88; sbc2_camera_follow(A0, (s32)A1, A2); SP += 88; }
static void sbc2_update_camera_(void)     { SP -= 56; V0 = sbc2_update_camera(A0, A1); SP += 56; }
static void sbc2_loadRaceData_(void)      { SP -= 120; sbc2_loadRaceData(A0, A1); SP += 120; }
static void sbc2_race_fast_forward_(void) { SP -= 24; sbc2_race_fast_forward(); SP += 24; }
static void sbc2_rank_race_(void)         { SP -= 48; sbc2_rank_race(); SP += 48; }
static void sbc2_place_at_start_(void)    { SP -= 416; sbc2_place_at_start(A0, A1, (s32)A2); SP += 416; }
static void sbc2_loadRacerModels_(void)   { SP -= 40; sbc2_loadRacerModels(A0, A1, A2); SP += 40; }
static void sbc2_mirror_texture_(void)    { SP -= 8232; sbc2_mirror_texture((s32)A0); SP += 8232; }

const GameFn game_sbc2_b[] = {
    { 0x80064C9C, 278, 0x17B7377C, sbc2_loadRaceData_,     "sbc2_loadRacerTextures", 0, 19857 },
    { 0x80062A28, 227, 0x32F84C61, sbc2_camera_follow_,    "sbc2_camera_follow",     0, 516 },
    { 0x80063430, 292, 0xC76C62FC, sbc2_update_camera_,    "sbc2_update_camera",     OUT_V0, 1625 },
    { 0x80065944, 282, 0xF8A9EB68, sbc2_initRacers_,       "sbc2_initRacers",        0, 40257 },
    { 0x80065EE8, 495, 0x09F08F1B, sbc2_rider_setup_,      "sbc2_rider_setup",       0, 3917 },
    { 0x800649E8, 173, 0x64F13A31, sbc2_initRace_,         "sbc2_initRace",          0, 1814655 },
    { 0x80066A38, 106, 0x01F4D1EB, sbc2_upload_rider_tex_, "sbc2_upload_rider_tex",  0, 1975 },
    { 0x80061734, 120, 0xDAF33F82, sbc2_podium_,           "sbc2_podium",            OUT_V0, 1503 },
    { 0x80063208, 138, 0x83F403BF, sbc2_start_camera_,     "sbc2_start_camera",      0, 377 },
    { 0x80060748, 345, 0xD82D6049, sbc2_race_step_,        "sbc2_race_step",         0, 2190 },
    { 0x80060CAC, 195, 0xE4252E63, sbc2_rank_ahead_,       "sbc2_rank_ahead",        0, 1424 },
    { 0x80061214, 159, 0x5399FC36, sbc2_rider_rank_,       "sbc2_rider_rank",        0, 263 },
    { 0x800616C8, 27, 0xE34DE3AB, sbc2_race_fast_forward_, "sbc2_race_fast_forward", 0, 1264895 },
    { 0x80060FB8, 74, 0xCC8CE304, sbc2_rank_race_,         "sbc2_rank_race",         0, 645 },
    { 0x800657E0, 89, 0x2866FAB2, sbc2_place_at_start_,    "sbc2_place_at_start",    0, 1801 },
    { 0x800666A4, 74, 0xECAF8EFB, sbc2_loadRacerModels_,   "sbc2_loadRacerModels",   0, 38933 },
    { 0x800669A8, 36, 0xED4716AD, sbc2_mirror_texture_,    "sbc2_mirror_texture",    0, 23 },
    { 0 } };
