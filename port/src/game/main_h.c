/* Programme principal de Cool Boarders 2 (exe SCES_009.92), suite : file des lectures du CD, lecture en continu des
 * sons (CD -> SPU), musique du CD-DA, petites primitives 2D, carte mémoire, préparation des courses, découpe des
 * triangles plats. Complète main_a.c (mêmes variables globales). */
#include "../game.h"

/* ------------------------------------------------------------------ variables globales */
/* fichiers du CD (voir main_a.c) */
#define FILE_TABLE     0x800583E8u   /* {CdlLOC position, u32 taille} par fichier */
#define CDQ            0x80050628u   /* file des lectures du CD : 20 entrées de 32 octets */
#define CDQ_CUR_SLOT   0x800456A0u   /* s32 : entrée de la file en cours de lecture */
#define CD_SECTOR      0x8004568Cu   /* s32 : secteur attendu (0 : pas de lecture en cours) */
#define CD_READ_VSYNC  0x80045688u   /* s32 : VSync du début de la lecture */
#define CD_CB_COUNT    0x80045690u   /* s32 : nombre de rappels du CD */
#define CD_ERR_COUNT   0x80045694u   /* s32 : nombre d'erreurs de lecture */
#define CD_RETRY_COUNT 0x80045698u   /* s32 : nombre de relectures (mauvais secteur) */
/* entrée de la file des lectures du CD */
#define CDQ_CUR        0             /* u32 : où va le prochain secteur */
#define CDQ_DEST       4             /* u32 : adresse de destination (0 : à réserver sur le tas) */
#define CDQ_ARG        8             /* u32 : où écrire l'adresse des données à la fin (ou 0) */
#define CDQ_FLAGS      12            /* u32 : bit 0 occupée, bit 1 image TIM, bit 2 image, bit 8 rendre au tas
                                      * après envoi, bits 1-2-8 : réserver en haut du tas */
#define CDQ_FILE       16            /* s32 : numéro du fichier (FILE_TABLE) */
#define CDQ_SIZE       20            /* u32 : taille du fichier */
#define CDQ_SECTOR     24            /* s32 : prochain secteur */
#define CDQ_LEFT       28            /* u32 : octets qui restent à lire */
/* sons */
#define SND_STREAM     0x800508A8u   /* u16 : lecture en continu en cours (CD -> SPU) : les bruitages sont coupés */
#define STREAM         0x8004802Cu   /* u32 : bloc de la lecture en continu (STR_*) */
#define SOUND_MUTE     0x80047C08u   /* u16 : non nul : sons coupés */
#define SND_FILES      0x80047C0Cu   /* 16 octets par banque : +0 fichier, +4 table des décalages, +8 nombre de
                                      * sons, +12 hauteur */
#define SND_BANKS      0x800592C4u   /* banques chargées, 20 octets : +0 adresse en SPU, +4 taille, +8 table, +12
                                      * nombre de sons (le s16 juste avant : numéro de la banque) */
#define SFX_PITCH      0x80058300u   /* u16 : hauteur par défaut des bruitages */
#define VOL_VOICE23    0x800582FEu   /* s16 : volume de la voix 23 */
#define VOICES_OFF     0x8005AE6Cu   /* u32 : voix à couper avant de lancer les sons de CMDQ */
#define SNDQ           0x80059008u   /* u8[64] : file des sons à jouer sur la voix 17 (0xFF = vide) */
#define SNDQ_TAIL      0x8005AAF8u   /* s32 : queue de SNDQ */
#define CMDQ           0x80058F88u   /* 16 entrées de 8 octets : +0 s32 voix (0xFF = libre), +4 u8 son, +5 u8 */
#define CMDQ_TAIL      0x8005AAECu   /* s32 : prochaine entrée libre de CMDQ */
/* bloc de la lecture en continu (pris sur le tas, 2076 octets) */
#define STR_SECOND     0             /* s16 : 1 s'il reste un second fichier à lire, puis -1 à la fin */
#define STR_SOUND      2             /* u8 : son à jouer (banque 0) une fois tout chargé */
#define STR_STARTED    3             /* u8 : 1 dès qu'un premier secteur a été envoyé au SPU */
#define STR_LOC        4             /* 2 x CdlLOC : position des deux fichiers */
#define STR_SIZE       12            /* 2 x u32 : taille des deux fichiers */
#define STR_LAST       20            /* s32 : dernier secteur lu */
#define STR_LEFT       24            /* s32 : secteurs qui restent */
#define STR_BUF        28            /* tampon d'un secteur (2048 octets) */
/* musique du CD-DA (voir main_a.c) */
#define CDDA_TRACKS    0x800508B0u   /* CdlLOC[] : début de chaque plage (octet +3 : numéro de la plage) */
#define CDDA_TRACK_ENDS 0x80050918u  /* CdlLOC[] : fin de chaque plage */
#define CDDA_PLAYLIST  0x80050980u   /* s32[9] : liste de lecture (mélangée) */
#define CDDA_POS       0x800509ACu   /* CdlLOC : position absolue de lecture */
#define CDDA_REL       0x800509B0u   /* CdlLOC : position relative */
#define CDDA_TRACK     0x800509B4u   /* CdlLOC : fin de la plage en cours (octet +3 : son numéro) */
#define CDDA_TRACK_END 0x800509B8u   /* s32 : secteur de fin de la plage en cours */
#define CDDA_MODE      0x800509BCu   /* s32 : mode de la musique (0 arrêtée, 1 une fois, 2 en boucle, 3 fondu,
                                      * 5 liste, 6 pause) */
#define CDDA_PLAY_IDX  0x800509C0u   /* s32 : place dans la liste de lecture */
#define CDDA_FADE_STEP 0x800509C4u   /* s32 : pas du fondu de sortie */
#define CDDA_FADE_VOL  0x800509C8u   /* s32 : volume pendant le fondu */
#define CDDA_RESUME    0x800509CCu   /* CdlLOC : position gardée pendant une pause */
#define CDDA_PREV_MODE 0x800509D0u   /* s32 : mode d'avant la pause */
#define CDDA_NTRACKS   0x80058388u   /* s32 : nombre de plages */
#define CDDA_EARLY_END 0x80048044u   /* s32 : finir les plages une seconde (75 secteurs) plus tôt */
#define CDDA_DEF_LIST  0x80048030u   /* s16[9] : liste de lecture par défaut */
#define VOL_CD         0x800582F8u   /* s16 : volume du CD (musique) */
/* GPU */
#define GPU_GP0        0x8004E460u   /* -> 1F801810 : données / commandes du GPU */
#define GPU_GP1        0x8004E464u   /* -> 1F801814 : contrôle / état du GPU */
/* GTE / libgs */
#define GS_OBJ_ALPHA   0x8005AAE8u   /* s32 : semi-transparence (bit 1 du code des primitives) */
/* carte mémoire */
#define S_BU_ALL       0x80048048u   /* "bu00:*" (le 2e chiffre est remplacé par le port) */
/* joueurs (bloc des choix, 10 octets par joueur) */
#define G_RIDER        0x80057408u   /* s16 : rider du joueur 1 (+2 planche, +4 veste, +6 ?, +8 modèle) */
#define G_RIDER2       0x80057412u   /* s16 : rider du joueur 2 */
#define GAME_MODE      0x80057420u   /* u32 : mode de jeu */

/* ------------------------------------------------------------------ fonctions appelées */
#define CD_SEARCH_FILE   0x80042814u   /* CdSearchFile(CdlFILE *, nom) */
#define CD_READY_CB      0x80040B64u   /* CdReadyCallback */
#define CD_CONTROL       0x80040B7Cu   /* CdControl(commande, paramètre, résultat) */
#define CD_CONTROL_F     0x80040CB4u   /* CdControlF (commande, paramètres) : n'attend pas la fin */
#define CD_GET_SECTOR    0x80040F44u   /* CdGetSector(dest, mots) */
#define CD_INT_TO_POS    0x80040FA8u   /* CdIntToPos(n, CdlLOC *) */
#define CD_POS_TO_INT    0x800410ACu   /* CdPosToInt(CdlLOC *) */
#define SPU_SET_KEY      0x8003F4E4u   /* SpuSetKey(marche, voix) */
#define SPU_KEY_ON_ATTR  0x8003F6E0u   /* SpuSetKeyOnWithAttr(attr) */
#define SPU_SET_TADDR    0x8003F808u   /* SpuSetTransferStartAddr */
#define SPU_WRITE_PARTLY 0x8003F894u   /* SpuWritePartly(p, n) */
#define SPU_IS_DONE      0x8003F920u   /* SpuIsTransferCompleted(attente) */
#define INIT_CARD        0x8004485Cu
#define START_CARD       0x800448B0u
#define BU_INIT          0x8003CB4Cu   /* _bu_init */
#define FIRSTFILE        0x8003CC7Cu   /* firstfile(nom, struct DIRENTRY *) */
#define NEXTFILE         0x8003CC8Cu   /* nextfile(struct DIRENTRY *) */
#define VSYNC            0x8003BE30u
#define DRAW_SYNC        0x800298B8u
#define LOAD_IMAGE       0x80029B7Cu
#define MALLOC           0x8001F270u   /* réserve un bloc du tas */
#define MALLOC_HIGH      0x8001F35Cu   /* réserve un bloc en haut du tas */
#define FREE             0x8001F448u   /* rend un bloc au tas */
#define IMAGE_LOAD       0x8001EFB0u   /* envoie une image en mémoire vidéo */
#define RAND             0x80044D30u
#define CMDQ_ADD         0x800168ECu

/* ------------------------------------------------------------------ outils */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* chaîne la primitive p en tête de l'entrée ot (en gardant les octets de taille) */
static void ot_link(u32 ot, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
}

/* ================================================================== GPU */

/* 0x8002B920 : demande au GPU l'information n (commande 0x10 de GP1) et renvoie sa réponse (24 bits) */
static u32 gpu_get_info(u32 n) {
    wr32(rd32(GPU_GP1), n | 0x10000000);
    return rd32(rd32(GPU_GP0)) & 0x00ffffff;
}

/* ================================================================== sons */

/* 0x80015FF4 : coupe les sons ; renvoie 0, ou -1 s'ils l'étaient déjà */
static u32 sound_mute(void) {
    if (rd16(SOUND_MUTE) != 0) return (u32)-1;
    wr16(SOUND_MUTE, 1);
    return 0;
}

/* 0x80016024 : remet les sons ; renvoie 0, ou -1 s'ils n'étaient pas coupés */
static u32 sound_unmute(void) {
    if (rd16(SOUND_MUTE) == 0) return (u32)-1;
    wr16(SOUND_MUTE, 0);
    return 0;
}

/* 0x80016768 : ajoute le son n à la file de la voix 17 ; renvoie 0, ou -1 si la file est pleine */
static u32 sndq_add(u32 n) {
    u32 e = SNDQ + rd32(SNDQ_TAIL);
    if (rd8(e) != 0xFF) return (u32)-1;
    wr8(e, (u8)n);
    wr32(SNDQ_TAIL, (u32)(((s32)rd32(SNDQ_TAIL) + 1) % 64));
    return 0;
}

/* 0x80016AB0 : ajoute à la file CMDQ le son n de la banque 1 sur les voix données (marqué 0x80) ; renvoie 0, ou -1
 * (lecture en continu, son inconnu, file pleine) */
static u32 cmdq_add_bank1(u32 voices, s32 n) {
    if (rd16(SND_STREAM) != 0 || n >= rds32(SND_BANKS + 20 + 12)) return (u32)-1;
    u32 e = CMDQ + 8 * rd32(CMDQ_TAIL);
    if (rd32(e) != 0xFF) return (u32)-1;
    wr8(e + 4, (u8)n);
    wr32(e, voices);
    wr8(CMDQ + 8 * rd32(CMDQ_TAIL) + 5, 0x80);
    wr32(CMDQ_TAIL, (u32)(((s32)rd32(CMDQ_TAIL) + 1) % 16));
    return 0;
}

/* ================================================================== musique du CD-DA */

/* 0x80017564 : lance le fondu de sortie de la musique (pas step par image), si elle joue (modes 1 et 2) */
static void cdda_fade_out(u32 step) {
    if (rd32(CDDA_MODE) - 1 >= 2) return;
    wr32(CDDA_FADE_STEP, step);
    wr32(CDDA_MODE, 3);
    wr32(CDDA_FADE_VOL, (u32)(s32)rds16(VOL_CD));
}

/* ================================================================== primitives 2D */

/* 0x80012B58 : ajoute un sprite 16 x 16 (SPRT_16) dans l'entrée ot ; img : u8 u, u8 v, u16 CLUT ; shade : gris ;
 * renvoie l'adresse qui suit */
static u32 sprite16_add(u32 ot, u32 p, s16 x, s16 y, u32 img, u8 shade) {
    wr8(p + 3, 3);
    wr8(p + 7, 0x7C);
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y);
    wr8(p + 6, shade); wr8(p + 5, shade); wr8(p + 4, shade);
    wr8(p + 12, rd8(img)); wr8(p + 13, rd8(img + 1)); wr16(p + 14, rd16(img + 2));
    ot_link(ot, p);
    return p + 16;
}

/* ================================================================== calculs */

/* 0x8001F818 : arc tangente de y / 4096 par CORDIC (12 pas, table des angles en 0x8004893C) */
#define CORDIC_ANGLES 0x8004893Cu
static u32 cordic_atan(s32 y) {
    s32 x = 4096, a = 0;
    for (int i = 0; i < 12; i++) {
        s32 t = rds32(CORDIC_ANGLES + 4 * i);
        s32 nx, ny;
        if (y < 0) { nx = (s32)((u32)x - (u32)(y >> i)); ny = (s32)((u32)y + (u32)(x >> i)); a = (s32)((u32)a - (u32)t); }
        else       { nx = (s32)((u32)x + (u32)(y >> i)); ny = (s32)((u32)y - (u32)(x >> i)); a = (s32)((u32)a + (u32)t); }
        x = nx; y = ny;
    }
    return (u32)a;
}

/* ================================================================== images */

/* 0x8001ED48 : envoie une image TIM en mémoire vidéo (sa palette d'abord, s'il y en a une) ; renvoie le nombre de
 * blocs envoyés (palette comptée 2) */
static u32 tim_upload(u32 tim) {
    SP -= 40;
    u32 rect = SP + 16, p = tim + 8;
    u32 n = 0;
    if (rd32(tim + 4) & 8) {                            /* palette : taille, x, y, w, h, données */
        p += 4;
        for (int i = 0; i < 4; i++, p += 2) wr16(rect + 2 * i, rd16(p));
        CALL2(LOAD_IMAGE, rect, p);
        n = 2;
        p += 2 * (u32)((s32)rds16(rect + 6) * (s32)rds16(rect + 4));
    }
    p += 4;                                             /* image : taille, x, y, w, h, pixels */
    for (int i = 0; i < 4; i++, p += 2) wr16(rect + 2 * i, rd16(p));
    if (rds16(rect + 4) > 0 && rds16(rect + 6) > 0) {
        CALL2(LOAD_IMAGE, rect, p);
        n++;
    }
    SP += 40;
    return n;
}

/* ================================================================== sprites tournés et penchés (POLY_FT4) */
#define RSIN 0x8001F6ACu
#define RCOS 0x8001F778u

/* en-tête d'un POLY_FT4 texturé ; img : u8 u, u8 v, s16 largeur, s16 hauteur, u16 CLUT, u16 page */
static void ft4_head(u32 q, u32 img) {
    wr8(q + 3, 9); wr8(q + 7, 0x2C);
    wr16(q + 14, rd16(img + 6)); wr16(q + 22, rd16(img + 8));
}

/* 0x800133B0 : ajoute l'image img centrée en (x, y), tournée de angle (4096 = un tour) et agrandie de scale / 256 ;
 * rgb : 3 octets de couleur (et un 4e : non nul = semi-transparent), ou nul : gris moyen ; renvoie la suite */
static u32 sprite_rot_add(u32 ot, u32 p, u32 img, u32 x, u32 y, u32 angle, u32 scale, u32 rgb) {
    SP -= 72;
    s32 w = rds16(img + 2), h = rds16(img + 4);
    s32 l = (s32)(0u - (u32)(w / 2) * scale) >> 8, r = (s32)((u32)((w + 1) / 2) * scale) >> 8;   /* demi-côtés */
    s32 t = (s32)(0u - (u32)(h / 2) * scale) >> 8, b = (s32)((u32)((h + 1) / 2) * scale) >> 8;
    u32 s = CALL1(RSIN, angle), c = CALL1(RCOS, angle);
    ft4_head(p, img);
    if (rgb == 0) { wr8(p + 6, 128); wr8(p + 5, 128); wr8(p + 4, 128); }
    else {
        wr8(p + 4, rd8(rgb)); wr8(p + 5, rd8(rgb + 1)); wr8(p + 6, rd8(rgb + 2));
        if (rd8(rgb + 3)) wr8(p + 7, rd8(p + 7) | 2);
    }
    u8 u = rd8(img), v = rd8(img + 1);
    wr8(p + 12, u); wr8(p + 28, u); wr8(p + 20, (u8)(u + rd8(img + 2))); wr8(p + 36, (u8)(u + rd8(img + 2)));
    wr8(p + 13, v); wr8(p + 21, v); wr8(p + 29, (u8)(v + rd8(img + 4))); wr8(p + 37, (u8)(v + rd8(img + 4)));
    /* coins (l ou r, t ou b) tournés : x' = X cos - Y sin, y' = X sin + Y cos */
    const s32 cx[4] = { l, r, l, r }, cy[4] = { t, t, b, b };
    for (int k = 0; k < 4; k++) {
        u32 X = (u32)cx[k], Y = (u32)cy[k];
        wr16(p + 8 + 8 * k, (u16)(x + (u32)((s32)(X * c - Y * s) >> 12)));
        wr16(p + 10 + 8 * k, (u16)(y + (u32)((s32)(X * s + Y * c) >> 12)));
    }
    ot_link(ot, p);
    SP += 72;
    return p + 40;
}

/* 0x800136C4 : ajoute l'image img en 3 bandes horizontales (du bas vers le haut : hauteurs h/2, h/6, h/3), chacune
 * décalée de step en x de plus que la précédente et penchée (son haut décalé d'un step de plus) : texte en italique
 * qui s'étire ; renvoie la suite */
static u32 sprite_skew3_add(u32 ot, u32 p, u32 step, u32 x, u32 y, u32 img) {
    s32 h = rds16(img + 4);
    u32 q = p;
    for (s32 i = 0; i < 3; i++, q += 40) {
        wr8(q + 3, 9); wr8(q + 7, 0x2C);
        wr16(q + 8, (u16)(x + (u32)(i + 1) * step));                /* haut : un step de plus */
        wr16(q + 24, (u16)(x + (u32)i * step));
        wr16(q + 32, (u16)(rd16(q + 24) + rd16(img + 2)));
        wr16(q + 16, (u16)(rd16(q + 8) + rd16(img + 2)));
        u32 top = i < 2 ? y + (u32)(h / (i + 2)) : y;
        wr16(q + 18, (u16)top); wr16(q + 10, (u16)top);
        u32 bot = y + (u32)(h / (i + 1));
        wr16(q + 34, (u16)bot); wr16(q + 26, (u16)bot);
        u8 u = rd8(img);
        wr8(q + 28, u); wr8(q + 12, u);
        wr8(q + 36, (u8)(u + rd8(img + 2))); wr8(q + 20, (u8)(u + rd8(img + 2)));
        u8 v = rd8(img + 1);
        wr8(q + 21, i < 2 ? (u8)(v + h / (i + 2)) : v);
        wr8(q + 13, rd8(q + 21));
        u8 vb = (u8)(rd8(img + 1) + h / (i + 1));
        wr8(q + 37, vb); wr8(q + 29, vb);
        wr16(q + 14, rd16(img + 6));
        wr8(q + 6, 128); wr8(q + 5, 128); wr8(q + 4, 128);
        wr16(q + 22, rd16(img + 8));
        ot_link(ot, q);
    }
    return q;
}

/* ================================================================== modèles 3D (assembleur dans le jeu) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */

static void gte_load_vec(int r, u32 a) { gte_load(2 * r, a); gte_load(2 * r + 1, a + 4); }

/* 0x80025ACC : triangles plats éclairés d'un TMD (16 octets : +4 couleur et code, +8 sommet 0 << 16 | normale,
 * +12 sommet 2 << 16 | sommet 1) -> POLY_F3 en out ; faces cachées ou mal projetées sautées ; ot : +4 table,
 * +8 décalage de la profondeur ; rend la fin des paquets */
static u32 tmd_sort_f3(u32 src, u32 vert, u32 norm, u32 out, u32 n, u32 shift, u32 ot) {
    u32 table = rd32(ot + 4), base = rd32(ot + 8);
    for (; n; n--, src += 16) {
        u32 a = rd32(src + 8), b = rd32(src + 12);
        gte_load_vec(0, vert + (a >> 16) * 8);
        gte_load_vec(1, vert + (b & 0xffff) * 8);
        gte_load_vec(2, vert + (b >> 16) * 8);
        gte_command(GTE_RTPT);
        gte_write_data(6, rd32(src + 4) | rd32(GS_OBJ_ALPHA) << 25);
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_NCLIP);
        if ((s32)gte_read_data(24) <= 0) continue;
        gte_command(GTE_AVSZ3);
        gte_load_vec(0, norm + (a & 0xffff) * 8);
        u32 e = table + (((gte_read_data(7) - base) >> (shift & 31)) & 0xffff) * 4;
        gte_command(GTE_NCCS);
        u32 next = rd32(e);
        wr32(out, 0x04000000u | (next & 0x00ffffff));
        wr32(e, (next & 0xff000000) | (out & 0x00ffffff));
        wr32(out + 8, gte_read_data(12)); wr32(out + 12, gte_read_data(13)); wr32(out + 16, gte_read_data(14));
        wr32(out + 4, gte_read_data(22));
        out += 20;
    }
    return out;
}

/* ---------------------------------------------------------------- division récursive d'un triangle plat
 * Registres : a0 paquet courant (rendu avancé dans a0 et v0), a1 paramètres f (+0 profondeur voulue, +4/+8 largeur et
 * hauteur de l'écran, +16 couleur et code, +20 entrée de la table d'ordre), a2 profondeur actuelle, a3 cadre.
 * Sommet de travail (24 octets) : +0 SVECTOR, +16 XY projeté, +20 Z. (Comme div_emit_g3, main_d.c.) */
#define POLY_F3_SET 0x80037FE8u    /* (assembleur) t0, t1, t2 = sommets : POLY_F3 en a0, avance a0 */

/* vrai si le triangle est entièrement trop près ou entièrement hors de l'écran */
static int div_reject3(u32 f, const u32 *v) {
    s32 half = (s32)gte_read_ctrl(26) >> 1;       /* H / 2 */
    int all = 1;
    for (int k = 0; k < 3; k++) all &= rd32(v[k] + 20) < (u32)half;
    if (all) return 1;
    s32 ofx = (s32)gte_read_ctrl(24) >> 16, ofy = (s32)gte_read_ctrl(25) >> 16;
    u32 w2 = rd32(f + 4) >> 1, h2 = rd32(f + 8) >> 1;
    int right = 1, left = 1, below = 1, above = 1;
    for (int k = 0; k < 3; k++) {
        s32 x = rds16(v[k] + 16), y = rds16(v[k] + 18);
        right &= (s32)(ofx + w2) < x;
        left  &= x < (s32)(ofx - w2);
        below &= (s32)(ofy + h2) < y;
        above &= y < (s32)(ofy - h2);
    }
    return right || left || below || above;
}

/* 0x80037CD0 : découpe un triangle plat en 4 (milieux des côtés), jusqu'à la profondeur voulue, puis émet les
 * POLY_F3 ; ret : adresse de retour de cet appel (le code d'origine la garde dans le cadre suivant) */
static u32 div_emit_f3(u32 pkt, u32 f, u32 depth, u32 fr, u32 ret) {
    u32 v[3] = { rd32(fr + 72), rd32(fr + 76), rd32(fr + 80) };
    if (div_reject3(f, v)) return pkt;
    /* milieux : fr+0 = (v0+v1)/2, fr+24 = (v1+v2)/2, fr+48 = (v2+v0)/2 */
    for (int c = 0; c < 6; c += 2)
        for (int k = 0; k < 3; k++)
            wr16(fr + 24 * k + c, (u16)((rds16(v[k] + c) + rds16(v[(k + 1) % 3] + c)) >> 1));
    for (int k = 0; k < 3; k++) gte_load_vec(k, fr + 24 * k);
    gte_command(GTE_RTPT);
    depth++;
    if (rd32(f) == depth) {                       /* dernier niveau : les 4 triangles */
        for (int k = 0; k < 3; k++) wr32(fr + 24 * k + 16, gte_read_data(12 + k));
        const u32 tri[4][3] = { { v[1], fr + 24, fr }, { fr, fr + 24, fr + 48 }, { v[0], fr, fr + 48 },
                                { v[2], fr + 48, fr + 24 } };
        for (int t = 0; t < 4; t++) {
            T0 = tri[t][0]; T1 = tri[t][1]; T2 = tri[t][2];
            CALL2(POLY_F3_SET, pkt, f);
            pkt = A0;
        }
        return pkt;
    }
    for (int k = 0; k < 3; k++) { wr32(fr + 24 * k + 20, gte_read_data(17 + k)); wr32(fr + 24 * k + 16, gte_read_data(12 + k)); }
    u32 sub = fr + 88;                            /* cadre du niveau suivant */
    wr32(sub + 84, ret);
    const u32 tri[4][3] = { { v[0], fr, fr + 48 }, { v[1], fr + 24, fr }, { v[2], fr + 48, fr + 24 },
                            { fr, fr + 24, fr + 48 } };
    const u32 back[4] = { 0x80037F70u, 0x80037F90u, 0x80037FB0u, 0x80037FD0u };   /* retours des 4 appels */
    for (int t = 0; t < 4; t++) {
        wr32(sub + 72, tri[t][0]); wr32(sub + 76, tri[t][1]); wr32(sub + 80, tri[t][2]);
        pkt = div_emit_f3(pkt, f, depth, sub, back[t]);
    }
    return pkt;
}

/* ================================================================== courses */
#define CDQ_ADD        0x80013BD0u   /* cdq_add(fichier, destination, paramètre, drapeaux) */
#define RIDER_FILES_A  0x80011158u   /* s32[7] : fichier de base de chaque rider (planches, etc.) */
#define RIDER_FILES_B  0x80011174u   /* s32[5] : idem pour les 5 premiers riders en mode 3 */
#define RIDER_SFX_BASE 0x80010CE4u   /* s16[] : groupe de fichiers de voix de chaque rider */
#define TWO_P_MODE     0x8005AE9Cu   /* u32 : variante du jeu à deux (1..3) (probablement) */
#define G_742A         0x8005742Au   /* s16 : option (choix des fichiers des tenues) */

/* fichier du modèle d'un joueur (rider own, tenue file) : riders 4 à 6 : fichier fixe (le 2e si alt) ; sinon, avec
 * l'option G_742A, si le rider du joueur alt (0 ou 1) est 2 ou 3 : d'après sa veste */
static u32 rider_model_file(u32 pl, u32 r, s32 own, s32 rider1, s32 rider2, u32 alt, u32 file) {
    switch (own) {
    case 4: return alt + 216;
    case 5: return alt + 218;
    case 6: return alt + 220;
    }
    if (rd32(r + 44) >= 2 || rds16(G_742A) == 0) return file;
    s32 who = alt ? rider2 : rider1;
    if (who == 2) return (u32)(s32)rds16(pl + 10 * alt + 4) + 222;
    if (who == 3) return (u32)(s32)rds16(pl + 10 * alt + 4) + 225;
    return file;
}

/* 0x8001D1B8 : met dans la file du CD les fichiers d'une course à deux (bloc r : adresses rendues en +12..+40 ;
 * pl : choix des joueurs, 10 octets chacun, +20 piste, +24 genre d'épreuve) */
static void race_queue_files_2p(u32 r, u32 pl) {
    SP -= 128;
    s32 course = rds16(pl + 20), rider1 = rds16(pl), rider2 = rds16(pl + 10);
    u32 file1 = (u32)(rider1 * 9 + rds16(pl + 4) * 3 + rds16(pl + 6) + 180);   /* tenue de chaque joueur */
    u32 file2 = (u32)(rider2 * 9 + rds16(pl + 14) * 3 + rds16(pl + 16) + 180);
    s32 rnd = (s32)CALL0(RAND);
    u32 voice = (u32)(rds16(RIDER_SFX_BASE + 2 * rider1) * 4 + rnd % 4 + 229);
    u32 f = (u32)(course + 257);
    if (rd32(pl + 24) == 3 && (course == 0 || course == 9)) f = course != 0 ? 294 : 293;
    CALL4(CDQ_ADD, f, 0, 0, 260);
    CALL4(CDQ_ADD, 297, 0, 0, 260);
    if (rd32(pl + 24) == 3) {
        CALL4(CDQ_ADD, (u32)(course + 283), 0, r + 12, 1);
        CALL4(CDQ_ADD, rider1 < 5 ? rd32(RIDER_FILES_B + 4 * rider1) : rd32(RIDER_FILES_A + 4 * rider1), 0, r + 16, 1);
        CALL4(CDQ_ADD, rider2 < 5 ? rd32(RIDER_FILES_B + 4 * rider2) + 5 : rd32(RIDER_FILES_A + 4 * rider2) + 7, 0,
              r + 20, 1);
        CALL4(CDQ_ADD, 238, 0, r + 24, 1);
    } else {
        CALL4(CDQ_ADD, (u32)(course + 239), 0, r + 12, 1);
        CALL4(CDQ_ADD, rd32(RIDER_FILES_A + 4 * rider1), 0, r + 16, 1);
        CALL4(CDQ_ADD, rd32(RIDER_FILES_A + 4 * rider2) + 7, 0, r + 20, 1);
        CALL4(CDQ_ADD, voice, 0, r + 24, 1);
    }
    CALL4(CDQ_ADD, 237, 0, r + 28, 1);
    u32 m = rd32(TWO_P_MODE);
    CALL4(CDQ_ADD, rider_model_file(pl, r, rider1, rider1, rider2, m < 2 ? 0 : m != 3, file1), 0, r + 36, 1);
    CALL4(CDQ_ADD, rider_model_file(pl, r, rider2, rider1, rider2, rd32(TWO_P_MODE) != 2, file2), 0, r + 40, 1);
    CALL4(CDQ_ADD, 228, 0, r + 32, 1);
    SP += 128;
}

/* ================================================================== sauvegarde automatique */
#define CARD_LOADED    0x80058050u   /* u16 : 1 si la partie a été chargée depuis la carte */
#define AUTOSAVE_ON    0x80058054u   /* u32 : sauvegarde automatique en service */
#define AS_FONT        0x80010250u   /* 8 octets : police (x, y, largeur, hauteur) copiée sur la pile */
#define AS_RGB         0x80010258u   /* 8 octets : deux couleurs de texte (blanc, rouge…) copiées sur la pile */
#define S_AS_SAVING    0x80010260u   /* "Auto saving..." */
#define S_AS_NOCARD    0x80010270u   /* "No Memory card!" */
#define S_AS_OTHER     0x80010280u   /* "Another Memory card is inserted." */
#define S_AS_ERROR     0x800102A4u   /* "Write error!" */
#define S_AS_NOTSAVED  0x800102B4u   /* "Did not save." */
#define S_AS_OFF       0x800102C4u   /* "Auto save off." */
#define S_AS_OK        0x800102D4u   /* "Save successful." */
#define FONT_CLUT_AS   29502         /* palette de la police */
#define SET_DEF_DRAWENV 0x80027F6Cu
#define SET_DEF_DISPENV 0x8002803Cu
#define PUT_DRAWENV    0x80029F2Cu
#define PUT_DISPENV    0x8002A184u
#define CLEAR_OTAG     0x80029D08u
#define DRAW_OTAG      0x80029EB8u
#define SET_DISP_MASK  0x8002981Cu
#define TEXT_ADD       0x80012CA0u   /* text_add (main_a.c) */
#define READ_PADS      0x8001B51Cu
#define AS_FRAME       0x800187E8u   /* dessine le cadre de l'écran de sauvegarde (ot, p) */
#define CARD_AUTOSAVE  0x800189ECu   /* écrit la sauvegarde ; renvoie 0 ou un code d'erreur négatif */

/* écrit un texte avec text_add (police et couleur sur la pile) ; renvoie la suite */
static u32 as_text(u32 ot, u32 p, u32 x, u32 y, u32 str, u32 rgb) {
    wr32(SP + 16, x); wr32(SP + 20, y); wr32(SP + 24, str); wr32(SP + 28, rgb); wr32(SP + 32, 0);
    return CALL4(TEXT_ADD, ot, p, SP + 4256, FONT_CLUT_AS);
}
/* affiche la table d'ordre ot (une entrée) terminée par le cadre */
static void as_show(u32 ot, u32 p) {
    CALL2(AS_FRAME, ot, p);
    CALL1(DRAW_OTAG, ot);
    CALL1(DRAW_SYNC, 0);
    CALL1(SET_DISP_MASK, 1);
}

/* 0x80018460 : sauvegarde automatique (si la partie vient de la carte et que l'option est en service) : écran
 * « Auto saving... », écriture, puis message du résultat affiché 2 s (3 s en cas d'échec) ou jusqu'à un bouton */
static void autosave(void) {
    SP -= 4304;
    copy_bytes(SP + 4256, AS_FONT, 8);
    copy_bytes(SP + 4264, AS_RGB, 8);
    if (rd16(CARD_LOADED) != 0 && rd32(AUTOSAVE_ON) != 0) {
        u32 draw = SP + 40, disp = SP + 136, ot = SP + 4272, prim = SP + 160;
        wr32(SP + 16, 256); CALL4(SET_DEF_DRAWENV, draw, 0, 0, 320);
        wr8(draw + 22, 0);                              /* dtd */
        wr8(draw + 24, 1); wr8(draw + 25, 0); wr8(draw + 26, 0); wr8(draw + 27, 0);   /* fond effacé en noir */
        wr32(SP + 16, 256); CALL4(SET_DEF_DISPENV, disp, 0, 0, 320);
        CALL1(PUT_DRAWENV, draw);
        CALL1(PUT_DISPENV, disp);
        CALL2(CLEAR_OTAG, ot, 1);
        as_show(ot, as_text(ot, prim, 176, 192, S_AS_SAVING, SP + 4264));
        s32 r = (s32)CALL0(CARD_AUTOSAVE);
        CALL2(CLEAR_OTAG, ot, 1);
        u32 p;
        s32 frames;
        if (r >= 0) {
            p = as_text(ot, prim, 160, 192, S_AS_OK, SP + 4264);
            frames = 120;
        } else {
            u32 msg, x;
            if (r == -1) { msg = S_AS_NOCARD; x = 100; }
            else if ((r < -1 && r >= -3) || r == -7) { msg = S_AS_OTHER; x = 32; }
            else { msg = S_AS_ERROR; x = 112; }
            p = as_text(ot, prim, x, 114, msg, SP + 4268);
            p = as_text(ot, p, 108, 138, S_AS_NOTSAVED, SP + 4268);
            p = as_text(ot, p, 104, 162, S_AS_OFF, SP + 4268);
            frames = 180;
        }
        as_show(ot, p);
        u32 prev = (u32)-1;
        for (s32 n = frames - 1; n > 0; n--) {          /* attente, écourtée par un nouveau bouton */
            u32 cur = CALL2(READ_PADS, 0, 0);
            if ((prev & cur) != cur) break;
            prev = cur;
            CALL1(VSYNC, 0);
        }
    }
    SP += 4304;
}

/* ================================================================== jeu par câble */

/* 0x8001D980 : reprend les choix du joueur 2 reçus par le câble (bloc r : +0 reçu, +4 posé à 1, +9 résultat,
 * +10 rider, +12 planche) ; renvoie le résultat, ou -1 si rien n'est reçu */
static u32 link_apply_p2(u32 r) {
    u16 rider = rd16(r + 10), board = rd16(r + 12);
    if (rd32(r) == 0) return (u32)-1;
    wr32(r + 4, 1);
    u32 res = rd8(r + 9);
    wr16(G_RIDER2, rider); wr16(G_RIDER2 + 2, board);
    wr16(G_RIDER2 + 4, 0); wr16(G_RIDER2 + 6, 0);
    u32 design;
    if ((s16)rider < 5) {                               /* modèle de la planche : type * 6, ou 18 + type cachée */
        s16 b = (s16)board;
        s32 type = b / 4;
        design = (s16)(b - type * 4) == 3 ? (u32)(type + 18) : (u32)(type * 6);
    } else design = rider + 16u;
    wr16(G_RIDER2 + 8, (u16)design);
    return res;
}

/* ------------------------------------------------------------------ registres -> C */
static void gpu_get_info_(void)     { V0 = gpu_get_info(A0); }
static void sound_mute_(void)       { V0 = sound_mute(); }
static void sound_unmute_(void)     { V0 = sound_unmute(); }
static void sndq_add_(void)         { V0 = sndq_add(A0); }
static void cmdq_add_bank1_(void)   { V0 = cmdq_add_bank1(A0, (s32)A1); }
static void cdda_fade_out_(void)    { cdda_fade_out(A0); }
static void sprite16_add_(void)     { V0 = sprite16_add(A0, A1, (s16)A2, (s16)A3, game_arg(4), (u8)game_arg(5)); }
static void cordic_atan_(void)      { V0 = cordic_atan((s32)A0); }
static void tim_upload_(void)       { V0 = tim_upload(A0); }
static void sprite_rot_add_(void)   { V0 = sprite_rot_add(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7)); }
static void sprite_skew3_add_(void) { V0 = sprite_skew3_add(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void tmd_sort_f3_(void)      { V0 = tmd_sort_f3(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void div_emit_f3_(void)      { V0 = A0 = div_emit_f3(A0, A1, A2, A3, RA); }
static void race_queue_files_2p_(void) { race_queue_files_2p(A0, A1); }
static void autosave_(void)         { autosave(); }
static void link_apply_p2_(void)    { V0 = link_apply_p2(A0); }

const GameFn game_main_h[] = {
    { 0x8002B920, 12, 0xAED02252, gpu_get_info_,     "gpu_get_info",     OUT_V0, 12 },
    { 0x80015FF4, 12, 0x2B7C7D0A, sound_mute_,       "sound_mute",       OUT_V0, 11 },
    { 0x80016024, 12, 0xA07B2AD1, sound_unmute_,     "sound_unmute",     OUT_V0, 11 },
    { 0x80016768, 27, 0xE728EF4C, sndq_add_,         "sndq_add",         OUT_V0, 24 },
    { 0x80016AB0, 50, 0x50D70B16, cmdq_add_bank1_,   "cmdq_add_bank1",   OUT_V0, 47 },
    { 0x80017564, 17, 0x3F689486, cdda_fade_out_,    "cdda_fade_out",    0,      12 },
    { 0x80012B58, 33, 0x43E5E5F4, sprite16_add_,     "sprite16_add",     OUT_V0, 33 },
    { 0x8001F818, 53, 0x75C86442, cordic_atan_,      "cordic_atan",      OUT_V0, 315 },
    { 0x8001ED48, 63, 0xF45B8AAE, tim_upload_,       "tim_upload",       OUT_V0, 725 },
    { 0x800133B0, 197, 0xFBD11AD0, sprite_rot_add_,  "sprite_rot_add",   OUT_V0, 227 },
    { 0x800136C4, 159, 0x48ABD6B3, sprite_skew3_add_, "sprite_skew3_add", OUT_V0, 359 },
    { 0x80025ACC, 82, 0x75412F5B, tmd_sort_f3_,      "tmd_sort_f3",      OUT_V0, 350 },
    { 0x80037CD0, 198, 0x0A85B24C, div_emit_f3_,     "div_emit_f3",      OUT_V0 | OUT_A0, 34 },
    { 0x8001D1B8, 311, 0xEF715BB6, race_queue_files_2p_, "race_queue_files_2p", 0, 717 },
    { 0x80018460, 226, 0x0191ED23, autosave_,        "autosave",         0,      42 },
    { 0x8001D980, 45, 0x8A82C2F0, link_apply_p2_,    "link_apply_p2",    OUT_V0, 9 },
    { 0 } };
