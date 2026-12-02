/* Overlay INIT.BIN (programme « init », chargé à 0x8005AEA8) : remise à zéro des réglages de la partie et des tables
 * de records (valeurs par défaut lues dans les tables de l'overlay), au premier démarrage.
 * Pas réécrite ici : 0x8005BA0C (présentation « PRESENTS » : lit des fichiers sur le CD et attend la VSync). */
#include "../game.h"

/* --- réglages de la partie (exe, bloc 0x80057408..0x80057463) */
#define PLAYER_SLOT(i)   (0x80057408u + 10u * (i))   /* fiche de 10 octets du joueur i : rider, ?, veste, copie de la
                                                        veste, ? (s16 chacun) */
#define G_COURSE         0x8005741Cu   /* s16 : piste / élément choisi */
#define G_CHOICE         0x8005741Eu   /* s16 : choix de la ligne à flèches */
#define G_MODE           0x80057420u   /* u32 : mode de jeu */
#define G_7424           0x80057424u   /* s16 */
#define G_HIDDEN_OUTFIT  0x8005742Au   /* s16 : tenue cachée débloquée */
#define G_742C           0x8005742Cu   /* s16 : option secrète (L1) */
#define G_MIRROR         0x8005742Eu   /* s16 : pistes en miroir */
#define G_SQUARE_SECRET  0x80057430u   /* s16 : code « carré x4 » */
#define G_7432           0x80057432u   /* s16 : 9 par défaut */
#define G_743C           0x8005743Cu   /* s16 : 3 par défaut */
#define G_7440           0x80057440u   /* s16 : 15 par défaut */
#define G_UNLOCK_MIRROR  0x80057444u   /* s16 : mode miroir débloqué */
#define G_UNLOCK_742C    0x80057446u   /* s16 : option de G_742C débloquée */
#define G_7452           0x80057452u   /* s16 : -1 = pas de modèle 23 */
#define G_7454           0x80057454u   /* s16 : -1 par défaut */
#define G_ROUND          0x80057458u   /* u32 : manche de la Compétition */

/* --- 8 fiches de 168 octets (exe) : +0 s16, +2 s16, +4 s16, +6 quatre noms de 34 octets, +142 s16, +144 u32,
 * +148 dix s16 (-1 = vide) */
#define SLOTS            0x80057464u
#define SLOT_SIZE        168
#define SLOT_COUNT       8

/* --- records par piste (exe) : 10 fiches de 192 octets ; +0 trois u32 (meilleurs temps), +12 / +48 / +84 trois
 * classements de 3 entrées de 12 octets (u32 score, 4 lettres des initiales, 2 octets rider/planche), +120 u32 score
 * de la meilleure figure, +124 son nom (34 octets) et un second texte de 34 octets */
#define COURSE_RECORDS   0x800579A4u
#define COURSE_REC_SIZE  192
#define COURSE_COUNT     10
/* --- records de trois épreuves de figures (exe) : 3 fiches de 104 octets ; +0 classement de 3 entrées de 12 octets,
 * +36 nom de la meilleure figure (34 octets) et second texte de 34 octets */
#define TRICK_RECORDS    0x80058124u
#define TRICK_REC_SIZE   104
/* --- autre classement (exe) : 3 entrées de 12 octets, score et nom de la meilleure figure */
#define BEST_RANKING     0x8005825Cu
#define BEST_TRICK_SCORE 0x80058280u   /* u32 : 800 par défaut */
#define BEST_TRICK_NAME  0x80058284u   /* 34 octets, puis second texte de 34 octets */
#define RANKING_16       0x800582C8u   /* 3 entrées de 16 octets (4 lettres, 3 s16, u32 score) */
#define G_831C           0x8005831Cu   /* u32 puis 8 u32 */
#define G_8340           0x80058340u   /* u32 puis 8 u32 */

/* --- valeurs par défaut (tables de l'overlay init) */
#define DEF_BEST_TIMES   0x8005F0F8u   /* 10 x trois u32 */
#define DEF_RANK_A       0x8005F170u   /* 10 x 3 entrées de 12 octets */
#define DEF_RANK_B       0x8005F2D8u
#define DEF_RANK_C       0x8005F440u
#define DEF_TRICK_SCORE  0x8005F5A8u   /* 10 x u32 */
#define DEF_TRICK_NAME   0x8005F5D0u   /* 10 x pointeur vers le nom d'une figure */
#define DEF_TRICK_RANK   0x8005F5F8u   /* 3 x 3 entrées de 12 octets */
#define DEF_TRICK_NAME3  0x8005F664u   /* 3 x pointeur vers un nom de figure */
#define DEF_BEST_RANK    0x8005F670u   /* 3 entrées de 12 octets */
#define DEF_BEST_NAME    0x8005F694u   /* pointeur vers un nom de figure */
#define DEF_RANKING_16   0x8005F698u   /* 3 entrées de 16 octets */

static void fill8(u32 dst, u8 v, u32 n)  { for (u32 k = 0; k < n; k++) wr8(dst + k, v); }
static void copy8(u32 dst, u32 src, u32 n) { for (u32 k = 0; k < n; k++) wr8(dst + k, rd8(src + k)); }

/* copie une entrée de classement de 12 octets (score, 4 lettres, rider, planche ; les 2 derniers octets ne sont pas
 * copiés) */
static void copy_rank_entry(u32 dst, u32 src) {
    wr32(dst, rd32(src));
    copy8(dst + 4, src + 4, 4);
    wr8(dst + 8, rd8(src + 8));
    wr8(dst + 9, rd8(src + 9));
}
static void copy_ranking(u32 dst, u32 src) {
    for (int j = 0; j < 3; j++) copy_rank_entry(dst + 12 * j, src + 12 * j);
}

/* efface les deux textes de 34 octets à dst et recopie le nom (34 caractères au plus) */
static void set_name(u32 dst, u32 name) {
    for (int k = 0; k < 34; k++) { wr8(dst + k, 0); wr8(dst + 34 + k, 0); }
    for (int k = 0; k < 34; k++) {
        u8 c = rd8(name + k);
        if (!c) break;
        wr8(dst + k, c);
    }
}

/* 0x8005B13C : réglages de la partie et tables de records à leurs valeurs par défaut */
static void init_reset_game_data(void) {
    wr32(G_MODE, 1);
    wr16(G_CHOICE, 0);
    wr16(G_COURSE, 0);
    for (u32 i = 0; i < 2; i++) {
        u32 s = PLAYER_SLOT(i);
        wr16(s + 0, 0); wr16(s + 2, 0);
        wr16(s + 4, (u16)i); wr16(s + 6, (u16)i);
        wr16(s + 8, 0);
    }

    wr16(G_7424, 0);
    wr16(G_7432, 9); wr16(G_743C, 3); wr16(G_7440, 15);
    for (u32 a = 0x80057426u; a <= 0x80057430u; a += 2) wr16(a, 0);   /* 7426..7430 */
    fill8(0x80057434u, 0, 4);
    wr16(0x80057438u, 0); wr16(0x8005743Au, 0); wr16(0x8005743Eu, 0);
    for (u32 a = 0x80057442u; a <= 0x80057450u; a += 2) wr16(a, 0);   /* 7442..7450 */
    wr16(G_7452, 0xFFFF); wr16(G_7454, 0xFFFF);
    wr32(G_ROUND, 0); wr32(0x8005745Cu, 0); wr32(0x80057460u, 0);

    for (u32 k = 0; k < SLOT_COUNT; k++) {
        u32 s = SLOTS + SLOT_SIZE * k;
        wr16(s + 0, 0); wr16(s + 4, 0xFFFF); wr16(s + 2, 0xFFFF);
        fill8(s + 6, 0, 4 * 34);
        wr16(s + 142, 0); wr32(s + 144, 0);
        for (int j = 0; j < 10; j++) wr16(s + 148 + 2 * j, 0xFFFF);
    }

    for (u32 k = 0; k < COURSE_COUNT; k++) {
        u32 r = COURSE_RECORDS + COURSE_REC_SIZE * k;
        for (int j = 0; j < 3; j++) wr32(r + 4 * j, rd32(DEF_BEST_TIMES + 12 * k + 4 * j));
        copy_ranking(r + 12, DEF_RANK_A + 36 * k);
        copy_ranking(r + 48, DEF_RANK_B + 36 * k);
        copy_ranking(r + 84, DEF_RANK_C + 36 * k);
        wr32(r + 120, rd32(DEF_TRICK_SCORE + 4 * k));
        set_name(r + 124, rd32(DEF_TRICK_NAME + 4 * k));
    }

    for (u32 k = 0; k < 3; k++) {
        u32 r = TRICK_RECORDS + TRICK_REC_SIZE * k;
        copy_ranking(r, DEF_TRICK_RANK + 36 * k);
        set_name(r + 36, rd32(DEF_TRICK_NAME3 + 4 * k));
    }

    copy_ranking(BEST_RANKING, DEF_BEST_RANK);
    wr32(BEST_TRICK_SCORE, 800);
    set_name(BEST_TRICK_NAME, rd32(DEF_BEST_NAME));

    for (u32 j = 0; j < 3; j++) {               /* entrées de 16 octets (les octets 10 et 11 ne sont pas copiés) */
        u32 d = RANKING_16 + 16 * j, s = DEF_RANKING_16 + 16 * j;
        copy8(d, s, 4);
        wr16(d + 4, rd16(s + 4)); wr16(d + 6, rd16(s + 6)); wr16(d + 8, rd16(s + 8));
        wr32(d + 12, rd32(s + 12));
    }
    for (u32 j = 0; j < 9; j++) wr32(G_831C + 4 * j, 0);
    for (u32 j = 0; j < 9; j++) wr32(G_8340 + 4 * j, 0);
}
static void init_reset_game_data_(void) { init_reset_game_data(); }

const GameFn game_init_g[] = {
    { 0x8005B13C, 564, 0x426A47DF, init_reset_game_data_, "init_reset_game_data", 0, 17311 },
    { 0 } };
