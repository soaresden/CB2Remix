/* Overlay INIT.BIN (programme « init », chargé à 0x8005AEA8) : premier programme lancé par main() au démarrage.
 * Ici : petits outils d'image (décompression « LzP1 », envoi d'images en mémoire vidéo, palette en négatif) et choix
 * au hasard du motif de l'animation de présentation.
 * Pas réécrites : init_entry (0x8005AEAC) et l'écran d'avertissement (0x8005AF54) : elles attendent le CD (lecture de
 * fichiers), la vérification ne peut pas les exécuter d'un bloc. */
#include "../game.h"

/* exe : bibliothèques de Sony et fonctions du jeu appelées ici */
#define VSYNC           0x8003BE30u   /* VSync(mode) : -1 = compteur d'images, 1 = position dans l'image */
#define RAND            0x80044D30u
#define DRAW_SYNC       0x800298B8u
#define LOAD_IMAGE      0x80029B7Cu
#define STORE_IMAGE     0x80029BE0u
#define RSIN            0x8001F6ACu   /* sinus, 4096 = un tour, résultat sur 4096 */
#define RCOS            0x8001F778u
#define MALLOC          0x8001F270u   /* réserve un bloc dans le tas du jeu (aligné sur 16 octets) */

/* 0x8005C6C0 : choisit au hasard (compteur d'images + position du balayage, modulo 7) un des motifs de départ des n
 * points de l'animation de présentation ; out : n x { s32 x, y, z, vitesse } ; *kind reçoit le type de motif ;
 * renvoie la durée de l'animation (en images) */
static u32 init_pick_pattern(u32 out, u32 kind, s32 n) {
    wr32(kind, 11);
    s32 seed = (s32)(CALL1(VSYNC, (u32)-1) + CALL1(VSYNC, 1));
    s32 i;
    switch (seed % 7) {
    case 1: {                                               /* cercle */
        wr32(kind, 9);
        s32 a3 = seed * 19;
        for (i = 0; i < n; i++, out += 16) {
            s32 a = (s32)((u32)seed << 12);
            seed++;
            wr32(out + 0, (u32)(((s32)(CALL1(RSIN, (u32)(a / 48)) * 384u) >> 12) + 320));
            wr32(out + 4, (u32)(((s32)(CALL1(RCOS, (u32)(a / 34)) * 384u) >> 12) + 240));
            wr32(out + 8, CALL1(RSIN, (u32)a3));
            a3 += 19;
            wr32(out + 12, 512);
        }
        return 960;
    }
    case 2:                                                 /* ligne, profondeur fixe */
        wr32(kind, 7);
        for (i = 0; i < n; i++, out += 16) {
            s32 q = 672 / rds32(kind);
            wr32(out + 4, 240); wr32(out + 8, 4096); wr32(out + 12, 512);
            wr32(out + 0, (u32)(i - (q - 160)));
        }
        return 672;
    case 3: {                                               /* ligne de droite à gauche, vitesse au hasard */
        wr32(kind, 7);
        s32 r = (s32)CALL0(RAND);
        u32 speed = (u32)(r % 2) << 9;
        for (i = 0; i < n; i++, out += 16) {
            wr32(out + 0, (u32)(n - (i - 160)));
            wr32(out + 4, 240); wr32(out + 8, 0); wr32(out + 12, speed);
        }
        return 720;
    }
    case 4:                                                 /* ligne, profondeur alternée */
        wr32(kind, 7);
        for (i = 0; i < n; i++, out += 16) {
            s32 q = 752 / rds32(kind);
            wr32(out + 4, 240);
            wr32(out + 0, (u32)(i - (q - 160)));
            wr32(out + 8, (i & 1) ? 1024 : (u32)-1024);
            wr32(out + 12, 512);
        }
        return 752;
    case 5: {                                               /* vague horizontale */
        wr32(kind, 7);
        s32 a = seed * 57;
        for (i = 0; i < n; i++, out += 16) {
            s32 s = (s32)CALL1(RSIN, (u32)a);
            a += 57;
            wr32(out + 0, (u32)(i + (s >> 5) + 160));
            wr32(out + 4, 240); wr32(out + 8, 0); wr32(out + 12, 512);
        }
        return 720;
    }
    case 6: {                                               /* vague dans les deux sens */
        wr32(kind, 7);
        s32 a = seed * 57, b = seed * 72;
        for (i = 0; i < n; i++, out += 16) {
            wr32(out + 0, (u32)(i + ((s32)CALL1(RSIN, (u32)a) >> 5) + 160));
            s32 s = (s32)CALL1(RSIN, (u32)b);
            b += 72; a += 57;
            wr32(out + 4, (u32)((s >> 5) + 240));
            wr32(out + 8, 0); wr32(out + 12, 512);
        }
        return 720;
    }
    default:                                                /* points au hasard dans l'écran */
        wr32(kind, 7);
        for (i = 0; i < n; i++, out += 16) {
            wr32(out + 0, (u32)((s32)CALL0(RAND) % 640));
            wr32(out + 4, (u32)((s32)CALL0(RAND) % 480));
            wr32(out + 8, (u32)((s32)CALL0(RAND) % 8192 - 4096));
            wr32(out + 12, (u32)((s32)CALL0(RAND) % 512 + 4));
        }
        return 880;
    }
}

/* 0x8005CBDC : lit la ligne de palette (768, 511) en mémoire vidéo, en fait le négatif (couleurs non nulles, bit de
 * transparence mis) et l'écrit dans la ligne (768, 510) */
static void init_make_negative_clut(void) {
    SP -= 544;
    u32 rect = SP + 16, buf = SP + 24;
    wr16(rect, 768); wr16(rect + 2, 511); wr16(rect + 4, 256); wr16(rect + 6, 1);
    CALL2(STORE_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    for (int i = 0; i < 256; i++) {
        u16 c = rd16(buf + 2 * i);
        if (c) wr16(buf + 2 * i, (u16)((0x7FFF - (c & 0x7FFF)) | 0x8000));
    }
    wr16(rect, 768); wr16(rect + 2, 510); wr16(rect + 4, 256); wr16(rect + 6, 1);
    CALL2(LOAD_IMAGE, rect, buf);
    CALL1(DRAW_SYNC, 0);
    SP += 544;
}

/* 0x8005CC98 : envoie en mémoire vidéo une image du jeu (mot d'en-tête, deux rectangles x, y, w, h, puis les pixels
 * des deux images) ; la première a le bit de transparence mis sur ses pixels non nuls ; x0, y0, x1, y1 >= 0
 * remplacent les positions du fichier ; renvoie le nombre d'envois (2 + 1) ou -1 si aucun */
static u32 init_upload_image(u32 data, s32 x0, s32 y0, s32 x1, s32 y1) {
    SP -= 56;
    u32 r0 = SP + 16, r1 = SP + 24, p = data + 4;
    for (int k = 0; k < 8; k++, p += 2) wr16(r0 + 2 * k, rd16(p));
    if (x0 >= 0) wr16(r0, (u16)x0);
    if (y0 >= 0) wr16(r0 + 2, (u16)y0);
    if (x1 >= 0) wr16(r1, (u16)x1);
    if (y1 >= 0) wr16(r1 + 2, (u16)y1);
    s32 count = 0;
    if (rds16(r0 + 4) > 0 && rds16(r0 + 6) > 0) {
        for (s32 k = 0; k < rds16(r0 + 4) * rds16(r0 + 6); k++) {
            u16 c = rd16(p + 2 * k);
            if (c) wr16(p + 2 * k, c | 0x8000);
        }
        CALL2(LOAD_IMAGE, r0, p);
        count += 2;
        p += 2 * (u32)(rds16(r0 + 4) * rds16(r0 + 6));
    }
    if (rds16(r1 + 4) > 0 && rds16(r1 + 6) > 0) {
        CALL2(LOAD_IMAGE, r1, p);
        count += 1;
    }
    SP += 56;
    return count ? (u32)count : (u32)-1;
}

/* 0x8005CE50 : décompresse un bloc « LzP1 » (en-tête : 'L' 'z' 'P' '1', taille décompressée) dans un bloc pris dans
 * le tas (adresse rendue dans *out) ; codes : bit 7 mis = copie de 2 à 65 octets déjà écrits (distance 1 à 512),
 * sinon 1 à 128 octets littéraux ; renvoie la taille, -1 (pas LzP / pas de mémoire) ou -2 (mauvaise version) */
static u32 init_lzp_unpack(u32 src, u32 out) {
    if (rd8(src) != 'L' || rd8(src + 1) != 'z' || rd8(src + 2) != 'P') return (u32)-1;
    if (rd8(src + 3) != '1') return (u32)-2;
    u32 size = rd32(src + 4);
    u32 dst = CALL1(MALLOC, size + 1024);
    src += 8;
    if (!dst) return (u32)-1;
    wr32(out, dst);
    for (u32 done = 0; done < size; ) {
        u8 c = rd8(src++);
        u32 len;
        if (c & 0x80) {
            u32 dist = (rd8(src++) | ((u32)c << 8 & 0x100)) + 1;
            len = ((c >> 1) & 0x3f) + 2;
            for (u32 from = dst - dist, k = 0; k < len; k++) wr8(dst++, rd8(from++));
        } else {
            len = (c & 0x7f) + 1;
            for (u32 k = 0; k < len; k++) wr8(dst++, rd8(src++));
        }
        done += len;
    }
    return size;
}

static void init_pick_pattern_(void)      { V0 = init_pick_pattern(A0, A1, (s32)A2); }
static void init_make_negative_clut_(void) { init_make_negative_clut(); }
static void init_upload_image_(void)      { V0 = init_upload_image(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }
static void init_lzp_unpack_(void)        { V0 = init_lzp_unpack(A0, A1); }

const GameFn game_init[] = {
    { 0x8005C6C0, 327, 0xD733C15A, init_pick_pattern_,       "init_pick_pattern",       OUT_V0, 3349 },
    { 0x8005CBDC,  47, 0xD34A0C6E, init_make_negative_clut_, "init_make_negative_clut", 0,      2991 },
    { 0x8005CC98, 110, 0x01930063, init_upload_image_,       "init_upload_image",       OUT_V0, 1018 },
    { 0x8005CE50,  85, 0x28CA82D4, init_lzp_unpack_,         "init_lzp_unpack",         OUT_V0, 1054695 },
    { 0 } };
