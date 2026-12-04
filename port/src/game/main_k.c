/* Exe (programme main), suite : tri des modèles PMD et TMD dans la table d'ordre (assembleur de libgs), primitive
 * POLY_G3, découpage des triangles ombrés proches, lecture en continu des sons (CD -> SPU : rappel « secteur prêt » du
 * lecteur), préparation des courses. Complète main_a.c, main_b.c, main_d.c, main_g.c, main_h.c (mêmes variables).
 *
 * Non faites : le code d'origine attend le lecteur de CD, la carte mémoire ou la VSync (« origine trop longue ») :
 * essayées, aucun appel vérifié : 0x800143F8 (attend la file des lectures : VSync(0) par tour), 0x800174F8 (reprise de
 * la musique : CdControl) ; pas essayées (attente à chaque appel d'après le code) : 0x800173F0 (pause de la musique), 0x800171B4 (lance une plage du CD-DA),
 * 0x80016054 / 0x8001609C / 0x80016304 (arrêt et départ de la lecture en continu : CdControl), 0x800159D4 (envoi de
 * deux banques de sons au SPU : VSync(0)), 0x8001E990 (CdInit), 0x8001E9B0 / 0x8001EA38 / 0x8001EB24 / 0x8001EBF8 /
 * 0x80015828 / 0x80013B10 / 0x80016F70 (lectures synchrones du CD : CdSearchFile, CdControlB, CdReadSync),
 * 0x8001CCE0 (prologue de 24 mots qui tombe dans LoadRaceRiders 0x8001CD40 : lit des fichiers du CD de façon
 * synchrone), 0x800179B4 (InitCARD, StartCARD, _bu_init), 0x80017C9C / 0x8001A60C / 0x80019138 / 0x8001837C (carte
 * mémoire : attente des événements, firstfile/nextfile), 0x800122CC (démarrage de la machine : CdInit…),
 * 0x80014450 / 0x80015584 (écrans de chargement : boucles sur la VSync). printf 0x80044D50 est déjà dans main_g.c. */
#include "../game.h"

/* ---------------------------------------------------------------- fonctions appelées */
#define RAND               0x80044D30u   /* rand() */
#define CD_READY_CALLBACK  0x80040B64u   /* CdReadyCallback(f) */
#define CD_CONTROL         0x80040B7Cu   /* CdControl(commande, paramètres, résultat) : attend l'acquittement */
#define CD_GET_SECTOR      0x80040F44u   /* CdGetSector(dest, mots) */
#define CD_INT_TO_POS      0x80040FA8u   /* CdIntToPos(n, CdlLOC *) */
#define CD_POS_TO_INT      0x800410ACu   /* CdPosToInt(CdlLOC *) */
#define SPU_SET_TADDR      0x8003F808u   /* SpuSetTransferStartAddr(adresse) */
#define SPU_WRITE_PARTLY   0x8003F894u   /* SpuWritePartly(source, octets) */
#define SPU_IS_DONE        0x8003F920u   /* SpuIsTransferCompleted(0) */
#define SPU_KEY_ON_ATTR    0x8003F6E0u   /* SpuSetKeyOnWithAttr(SpuVoiceAttr *) */
#define STREAM_CD_READY    0x800163E0u   /* stream_cd_ready (ici) : rappel du lecteur pendant la lecture en continu */

/* ---------------------------------------------------------------- variables */
#define GS_TMD_SEMI        0x8005AAE8u   /* u32 : 1 = primitives semi-transparentes (bit 1 du code) */
/* sons : lecture en continu (CD -> SPU) */
#define STREAM             0x8004802Cu   /* u32 : bloc de la lecture en continu (STR_*), pris sur le tas */
#define SND_STREAM         0x800508A8u   /* u16 : lecture en continu en cours (2) : les bruitages sont coupés */
#define SND_BANKS          0x800592C4u   /* banques chargées, 20 octets : +0 adresse en SPU, +4 taille, +8 table des
                                          * positions des sons, +12 nombre de sons */
#define VOL_VOICE23        0x800582FEu   /* s16 : volume de la voix 23 */
/* bloc de la lecture en continu (voir main_h.c) */
#define STR_SECOND         0             /* s16 : fichier en cours (1 : il reste le second ; -1 à la fin) */
#define STR_SOUND          2             /* u8 : son de la banque 0 à jouer une fois tout chargé */
#define STR_STARTED        3             /* u8 : 1 dès qu'un premier secteur a été reçu */
#define STR_LOC            4             /* 2 x CdlLOC : position des deux fichiers */
#define STR_SIZE           12            /* 2 x u32 : taille des deux fichiers */
#define STR_LAST           20            /* s32 : dernier secteur lu */
#define STR_LEFT           24            /* s32 : secteurs qui restent */
#define STR_BUF            28            /* tampon d'un secteur (2048 octets) */

/* commandes du lecteur */
enum { CdlReadN = 6, CdlPause = 9 };
/* raisons d'appel du rappel « prêt » */
enum { CdlDataReady = 1, CdlDiskError = 5 };

/* commandes du GTE */
#define GTE_RTPS  0x4A180001u      /* projette un sommet */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_AVSZ4 0x4B68002Eu      /* profondeur moyenne de 4 sommets */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */

/* copie n octets (adresses quelconques) */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* ================================================================ primitives */

/* 0x80028E68 : SetPolyG3 : longueur 6 mots, code 0x30 (triangle ombré) */
static void SetPolyG3(u32 p) { wr8(p + 3, 6); wr8(p + 7, 0x30); }

/* ================================================================ modèles PMD (paquets déjà prêts)
 * Comme pmd_sort_gt3 / pmd_sort_gt4 (main_d.c) : chaque face porte ses primitives en double (un exemplaire par tampon
 * d'affichage) puis ses sommets ; zshift = 14 - décalage de la profondeur ; buf : tampon courant ; both : faces
 * dessinées des deux côtés. */

/* chaîne le paquet pkt (len mots) dans la table d'ordre ot, à la profondeur OTZ du GTE réduite de shift bits */
static void pmd_link(u32 ot, u32 shift, u32 pkt, u32 len) {
    u32 e = ot + 4 * (u32)((s32)gte_read_data(7) >> (shift & 31));
    wr32(pkt, rd32(e) | len << 24);
    wr32(e, pkt & 0x00ffffff);
}
/* face visible ? (NCLIP) : avec both, seules les faces vues par la tranche sont écartées */
static int pmd_visible(u32 both) {
    gte_command(GTE_NCLIP);
    s32 area = (s32)gte_read_data(24);
    return both ? area != 0 : area > 0;
}

/* triangles : size octets par face, sommets à +vofs, second exemplaire de la primitive à +bufofs, primitive de len
 * mots (XY des sommets en +8, +16, +24) ; nclip_both : faire le test du sens même pour les faces doubles */
static void pmd_sort_tri(u32 rec, u32 ot, u32 zshift, u32 buf, u32 both,
                         u32 size, u32 vofs, u32 bufofs, u32 len, int nclip_both) {
    s32 n = rd16(rec);
    u32 shift = 14 - zshift;
    rec += 4;
    u32 pkt = rec + (buf ? bufofs : 0);
    for (int r = 0; r < 6; r++) gte_load(r, rec + vofs + 4 * r);
    for (;;) {
        gte_command(GTE_RTPT);
        for (int r = 0; r < 6; r++) gte_load(r, rec + size + vofs + 4 * r);   /* sommets de la face suivante */
        if (!(gte_read_ctrl(31) & 0x60000) && ((both && !nclip_both) || pmd_visible(both))) {
            wr32(pkt + 8, gte_read_data(12)); wr32(pkt + 16, gte_read_data(13)); wr32(pkt + 24, gte_read_data(14));
            gte_command(GTE_AVSZ3);
            pmd_link(ot, shift, pkt, len);
        }
        rec += size; pkt += size;
        if (n < 2) break;
        n--;
    }
}

/* 0x8003183C : PMD, triangles ombrés (POLY_G3 doublés + 3 sommets : 80 octets par face) ; les faces doubles ne
 * passent pas par le test du sens */
static void pmd_sort_g3(u32 rec, u32 ot, u32 zshift, u32 buf, u32 both) {
    pmd_sort_tri(rec, ot, zshift, buf, both, 80, 56, 28, 6, 0);
}
/* 0x8003192C : PMD, triangles texturés (POLY_FT3 doublés + 3 sommets : 88 octets par face) */
static void pmd_sort_ft3(u32 rec, u32 ot, u32 zshift, u32 buf, u32 both) {
    pmd_sort_tri(rec, ot, zshift, buf, both, 88, 64, 32, 7, 1);
}

/* 0x80031D14 : PMD, quadrilatères texturés (POLY_FT4 doublés + 4 sommets : 112 octets par face) */
static void pmd_sort_ft4(u32 rec, u32 ot, u32 zshift, u32 buf, u32 both) {
    s32 n = rd16(rec);
    rec += 4;
    for (;;) {
        for (int r = 0; r < 6; r++) gte_load(r, rec + 80 + 4 * r);
        gte_command(GTE_RTPT);
        u32 pkt = rec + (buf ? 40 : 0);
        if (!(gte_read_ctrl(31) & 0x60000) && pmd_visible(both)) {
            wr32(pkt + 8, gte_read_data(12)); wr32(pkt + 16, gte_read_data(13)); wr32(pkt + 24, gte_read_data(14));
            gte_load(0, rec + 104); gte_load(1, rec + 108);
            gte_command(GTE_RTPS);                /* 4e sommet */
            wr32(pkt + 32, gte_read_data(14));
            gte_command(GTE_AVSZ4);
            pmd_link(ot, 14 - zshift, pkt, 9);
        }
        rec += 112;
        if (n < 2) break;
        n--;
    }
}

/* ================================================================ modèles TMD */

static void gte_load_vec(int r, u32 a) { gte_load(2 * r, a); gte_load(2 * r + 1, a + 4); }

/* 0x800272DC : quadrilatères texturés éclairés à plat d'un TMD (32 octets : +3 code, +4..+16 UV/CLUT/page, +20
 * sommet 0 << 16 | normale, +24 sommet 2 << 16 | sommet 1, +28 sommet 3) -> POLY_FT4 en out (couleur de base gris
 * moyen, éclairée par la normale) ; faces cachées ou mal projetées sautées ; ot : +4 table, +8 décalage de la
 * profondeur ; rend la fin des paquets */
static u32 tmd_sort_ft4_lit(u32 src, u32 vert, u32 norm, u32 out, u32 n, u32 shift, u32 ot) {
    u32 table = rd32(ot + 4), base = rd32(ot + 8);
    for (; n; n--) {
        u32 a = rd32(src + 20), b = rd32(src + 24);
        gte_load_vec(0, vert + (a >> 16) * 8);
        gte_load_vec(1, vert + (b & 0xffff) * 8);
        gte_load_vec(2, vert + (b >> 16) * 8);
        gte_command(GTE_RTPT);
        gte_write_data(6, ((u32)(s32)rds8(src + 3) | rd32(GS_TMD_SEMI) << 1) << 24 | 0x00808080u);
        u32 nrm = norm + (a & 0xffff) * 8;
        u32 v3 = vert + rd16(src + 28) * 8;
        u32 s = src;
        src += 32;
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_NCLIP);
        gte_load_vec(0, v3);
        if ((s32)gte_read_data(24) <= 0) continue;
        wr32(out + 8, gte_read_data(12)); wr32(out + 16, gte_read_data(13)); wr32(out + 24, gte_read_data(14));
        gte_command(GTE_RTPS);
        wr32(out + 12, rd32(s + 4)); wr32(out + 20, rd32(s + 8)); wr32(out + 28, rd32(s + 12)); wr32(out + 36, rd32(s + 16));
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_AVSZ4);
        gte_load_vec(0, nrm);
        u32 e = table + (((gte_read_data(7) - base) >> (shift & 31)) & 0xffff) * 4;
        gte_command(GTE_NCCS);
        u32 next = rd32(e);
        wr32(out, 0x09000000u | (next & 0x00ffffff));
        wr32(e, (next & 0xff000000) | (out & 0x00ffffff));
        wr32(out + 32, gte_read_data(14));
        wr32(out + 4, gte_read_data(22));
        out += 40;
    }
    return out;
}

/* ================================================================ découpage des triangles ombrés proches
 * Comme clip_tri_ft / clip_poly_ft (main_b.c, main_g.c), pour les triangles ombrés sans texture. Sommet de découpage
 * (44 octets) : +0 SVECTOR, +8 x, +12 y, +16 z dans la vue, +20 profondeur, +24 XY à l'écran, +28 couleur, +36 et
 * +40 : z rapporté aux bords de la vue en x et en y. */
#define CLIP_BUF_PTR    0x800505B4u   /* pointeur vers le tampon des sommets de découpage */
#define CLIP_RX         0x8005060Cu   /* s32 : demi-largeur / distance de l'écran (x 4096) */
#define CLIP_KX         0x80050610u   /* s32 : distance de l'écran / demi-largeur (x 4096) */
#define CLIP_RY         0x80050614u   /* s32 : demi-hauteur / distance (x 4096) */
#define CLIP_KY         0x80050618u   /* s32 : distance de l'écran / demi-hauteur (x 4096) */
#define CLIP_FAR        0x8005061Cu   /* s32 : plan lointain (z) */
#define CLIP_NEAR       0x80050620u   /* s32 : plan proche (z) */
#define CLIP_LERP_G     0x800229CCu   /* point d'un bord (couleur seulement) */
#define CLIP_TRI_G      0x80021E38u   /* clip_tri_g (ici) */
#define CLIP_POLY_G     0x800221CCu   /* clip_poly_g (ici) */
#define ROT_TRANS       0x800211ACu   /* RotTrans(v, VECTOR *out, &flag) */
#define ROT_TRANS_PERS  0x8002050Cu   /* RotTransPers(v, &sxy, &p, &flag) */

/* les six plans de découpage, dans l'ordre du jeu */
enum { PL_FAR, PL_NEAR, PL_TOP, PL_BOTTOM, PL_LEFT, PL_RIGHT };

static s32 neg(s32 x) { return (s32)(0u - (u32)x); }
static s32 mul_lo12(s32 k, s32 x) { return (s32)((u32)k * (u32)x) >> 12; }

/* le sommet v est-il du bon côté du plan ? */
static int clip_inside(int plane, u32 v) {
    s32 x = rds32(v + 8), y = rds32(v + 12), z = rds32(v + 16), wx = rds32(v + 36), wy = rds32(v + 40);
    switch (plane) {
    case PL_FAR:    return z < rds32(CLIP_FAR);
    case PL_NEAR:   return z >= rds32(CLIP_NEAR);
    case PL_TOP:    return y >= neg(wy);
    case PL_BOTTOM: return y <= wy;
    case PL_LEFT:   return x >= neg(wx);
    default:        return x <= wx;
    }
}

/* distance signée au plan (plans des bords : z + ou - k.x) */
static s32 clip_dist(int plane, u32 v) {
    s32 z = rds32(v + 16);
    switch (plane) {
    case PL_TOP:    return z + mul_lo12(rds32(CLIP_KY), rds32(v + 12));
    case PL_BOTTOM: return z - mul_lo12(rds32(CLIP_KY), rds32(v + 12));
    case PL_LEFT:   return z + mul_lo12(rds32(CLIP_KX), rds32(v + 8));
    default:        return z - mul_lo12(rds32(CLIP_KX), rds32(v + 8));
    }
}

/* 0x800221CC : découpe le polygone ombré de n sommets (liste de leurs adresses, de 10 places, suivie d'une seconde
 * liste de travail) par les six plans de la vue (Sutherland-Hodgman) ; chaque bord qui traverse un plan donne un
 * nouveau sommet, pris à la suite dans le tampon ; renvoie le nombre de sommets restants (dans la première liste) */
static u32 clip_poly_g(s32 n, u32 list) {
    u32 lists[2] = { list, list + 40 };
    u32 fresh = (u32)n;                                   /* prochain sommet libre du tampon */
    SP -= 112;
    for (int plane = PL_FAR; plane <= PL_RIGHT; plane++) {
        u32 in = lists[plane & 1], out = lists[(plane & 1) ^ 1];
        s32 cnt = 0;
        for (s32 i = 0; i < n; i++) {
            u32 cur = rd32(in + 4 * (u32)i), nxt = rd32(i + 1 == n ? in : in + 4 * (u32)(i + 1));
            u32 a, b;                                     /* a : sommet dehors, b : sommet dedans */
            if (clip_inside(plane, cur)) {
                wr32(out + 4 * (u32)cnt++, cur);
                if (clip_inside(plane, nxt)) continue;
                a = nxt; b = cur;
            } else {
                if (!clip_inside(plane, nxt)) continue;
                a = cur; b = nxt;
            }
            s32 num, den;                                 /* fraction du bord a-b où il traverse le plan */
            if (plane == PL_FAR || plane == PL_NEAR) {
                s32 k = rds32(plane == PL_FAR ? CLIP_FAR : CLIP_NEAR);
                num = k - rds32(a + 16);
                den = rds32(b + 16) - rds32(a + 16);
            } else {
                num = clip_dist(plane, a);
                den = num - clip_dist(plane, b);
            }
            wr32(SP + 16, (u32)den);
            CALL4(CLIP_LERP_G, a, b, rd32(CLIP_BUF_PTR) + 44 * fresh, (u32)num);
            wr32(out + 4 * (u32)cnt++, rd32(CLIP_BUF_PTR) + 44 * fresh);
            fresh++;
        }
        n = cnt;
    }
    SP += 112;
    return (u32)n;
}

/* 0x80021E38 : triangle ombré : positions p0..p2 (SVECTOR) et couleurs c0 (a3), c1, c2 (args 4, 5) copiées dans les
 * 3 premiers sommets de découpage, passés dans la vue ; la liste out (arg 6) reçoit leurs adresses ; renvoie le
 * nombre de sommets après découpage */
static u32 clip_tri_g(u32 p0, u32 p1, u32 p2, u32 c0) {
    u32 pos[3] = { p0, p1, p2 }, rgb[3] = { c0, game_arg(4), game_arg(5) }, out = game_arg(6);
    SP -= 48;
    for (u32 i = 0; i < 3; i++) copy_bytes(rd32(CLIP_BUF_PTR) + 44 * i, pos[i], 8);
    for (u32 i = 0; i < 3; i++) copy_bytes(rd32(CLIP_BUF_PTR) + 44 * i + 28, rgb[i], 4);
    for (u32 i = 0; i < 3; i++) {
        u32 v = rd32(CLIP_BUF_PTR) + 44 * i;
        CALL3(ROT_TRANS, v, v + 8, SP + 16);
        wr32(v + 36, (u32)mul_lo12(rds32(v + 16), rds32(CLIP_RX)));
        wr32(v + 40, (u32)mul_lo12(rds32(v + 16), rds32(CLIP_RY)));
        wr32(out + 4 * i, v);
    }
    u32 n = CALL2(CLIP_POLY_G, 3, out);
    SP += 48;
    return n;
}

/* 0x80021D18 : découpe le triangle ombré (mêmes arguments que clip_tri_g) puis projette à l'écran chaque sommet
 * obtenu ; renvoie leur nombre */
static u32 clip_tri_g_project(u32 p0, u32 p1, u32 p2, u32 c0) {
    u32 c1 = game_arg(4), c2 = game_arg(5), list = game_arg(6);
    SP -= 64;
    wr32(SP + 16, c1); wr32(SP + 20, c2); wr32(SP + 24, list);
    s32 n = (s32)CALL4(CLIP_TRI_G, p0, p1, p2, c0);
    for (s32 i = 0; i < n; i++) {
        u32 v = rd32(list + 4 * (u32)i);
        CALL4(ROT_TRANS_PERS, v, v + 24, v + 20, SP + 32);
    }
    SP += 64;
    return (u32)n;
}

/* ================================================================ lecture en continu des sons (CD -> SPU)
 * Un ou deux fichiers sont lus secteur par secteur et envoyés dans la mémoire du SPU (banque du fichier en cours) ;
 * à la fin, le son STR_SOUND de la banque 0 est lancé sur la voix 23. */

/* lance la lecture du fichier STR_SECOND (même code que 0x80016304) */
static void stream_start_file(void) {
    u32 s = rd32(STREAM);
    u32 first = CALL1(CD_POS_TO_INT, s + STR_LOC + 4 * (u32)(s32)rds16(s + STR_SECOND));
    s = rd32(STREAM);
    s32 k = rds16(s + STR_SECOND);
    wr32(s + STR_LAST, first - 1);
    u32 size = rd32(s + STR_SIZE + 4 * (u32)k);
    wr8(s + STR_STARTED, 0);
    wr32(s + STR_LEFT, (size + 2047) >> 11);
    k = rds16(rd32(STREAM) + STR_SECOND);
    wr16(SND_STREAM, 2);
    CALL1(SPU_SET_TADDR, rd32(SND_BANKS + 20 * (u32)k));          /* adresse de la banque k en SPU */
    CALL1(CD_READY_CALLBACK, STREAM_CD_READY);
    s = rd32(STREAM);
    CALL3(CD_CONTROL, CdlReadN, s + STR_LOC + 4 * (u32)(s32)rds16(s + STR_SECOND), 0);
}

/* fin de la lecture : lance le son STR_SOUND de la banque 0 sur la voix 23 (attributs posés en SP+24) */
static void stream_play_sound(void) {
    u32 s = rd32(STREAM);
    wr16(SND_STREAM, 0);
    u32 snd = rd8(s + STR_SOUND);
    if (rd16(SND_STREAM) != 0 || (s32)snd >= rds32(SND_BANKS + 12)) return;
    u32 attr = SP + 24;                                    /* SpuVoiceAttr */
    wr32(attr + 0, 0x00800000u);                           /* voix 23 */
    wr32(attr + 4, 147);                                   /* volume, hauteur, adresse */
    u32 vol = ((u32)(s32)rds16(VOL_VOICE23) << 5) - 1;
    wr16(attr + 20, 4096);                                 /* hauteur normale */
    if ((s16)vol > 0) wr16(attr + 8, (s16)vol >= 16384 ? 16383 : (u16)vol);
    else wr16(attr + 8, 0);
    u16 v = rd16(attr + 8);
    wr16(attr + 8, v); wr16(attr + 10, v);
    wr32(attr + 28, rd32(SND_BANKS) + rd32(rd32(SND_BANKS + 8) + 4 * snd));
    CALL1(SPU_KEY_ON_ATTR, attr);
}

/* 0x800163E0 : rappel « prêt » du lecteur pendant la lecture en continu : un secteur est arrivé (raison 1) : si c'est
 * le bon et que le SPU a fini le précédent, l'envoie au SPU, sinon relit depuis le secteur attendu ; à la fin d'un
 * fichier, met le lecteur en pause et passe au second fichier ou joue le son final. Raison 5 (erreur) : relance le
 * fichier en cours. */
static void stream_cd_ready(u32 intr) {
    SP -= 96;
    CALL1(CD_READY_CALLBACK, 0);
    intr &= 0xff;
    if (intr == CdlDataReady) {
        u32 s = rd32(STREAM);
        CALL2(CD_GET_SECTOR, s + STR_BUF, 3);                 /* en-tête du secteur : sa position */
        s = rd32(STREAM);
        for (int i = 0; i < 4; i++) wr8(SP + 16 + i, rd8(s + STR_BUF + i));
        u32 pos = CALL1(CD_POS_TO_INT, rd32(STREAM) + STR_BUF);
        s = rd32(STREAM);
        int ok = !(rd8(s + STR_STARTED) != 0 && CALL1(SPU_IS_DONE, 0) == 0);
        if (ok) {
            s = rd32(STREAM);
            ok = pos == rd32(s + STR_LAST) + 1;
        }
        if (!ok) {                                            /* SPU occupé ou mauvais secteur : relire */
            s = rd32(STREAM);
            CALL2(CD_INT_TO_POS, rd32(s + STR_LAST) + 1, SP + 16);
            CALL1(CD_READY_CALLBACK, STREAM_CD_READY);
            CALL3(CD_CONTROL, CdlReadN, SP + 16, 0);
        } else {
            CALL2(CD_GET_SECTOR, s + STR_BUF, 512);           /* les 2048 octets */
            CALL2(SPU_WRITE_PARTLY, rd32(STREAM) + STR_BUF, 2048);
            s = rd32(STREAM);
            u32 left = rd32(s + STR_LEFT) - 1;
            wr32(s + STR_LEFT, left);
            if (left != 0) {
                wr32(s + STR_LAST, rd32(s + STR_LAST) + 1);
                CALL1(CD_READY_CALLBACK, STREAM_CD_READY);
            } else {
                u16 f = (u16)(rd16(s + STR_SECOND) - 1);
                wr16(s + STR_SECOND, f);
                CALL3(CD_CONTROL, CdlPause, 0, 0);
                if ((s16)f < 0) stream_play_sound();          /* tout est chargé */
                else stream_start_file();                     /* fichier suivant */
            }
        }
    } else if (intr == CdlDiskError) {
        stream_start_file();
    }
    wr8(rd32(STREAM) + STR_STARTED, 1);
    SP += 96;
}

/* ================================================================ préparation des courses */
#define CDQ_ADD            0x80013BD0u   /* cdq_add(fichier, destination, paramètre, drapeaux) */
#define RACE_QUEUE_FILES_2P 0x8001D1B8u  /* race_queue_files_2p(r, pl) (main_h.c) */
#define RACE_QUEUE_FILES   0x8001D694u   /* race_queue_files(r, pl, course) (ici) */
#define RACE_SETUP         0x8001C7B8u   /* race_setup(r, côté) (ici) */
#define LOAD_RACE_RIDERS   0x8001CCE0u   /* prépare les riders d'une course d'un joueur (r, pl, manche, côté) : ses
                                          * 24 mots tombent dans LoadRaceRiders 0x8001CD40 */
#define LINK_APPLY_P2      0x8001D980u   /* link_apply_p2(bloc) (main_h.c) : choix du joueur 2 reçus par le câble */
#define LINK_SEND_P1       0x8001DA34u   /* côté 2 du câble : échange les choix (renvoie une valeur inversée en +44) */
#define LINK_RESET         0x8001BFD4u   /* link_reset : après un échange par câble sans liaison */

#define PLAYERS            0x80057408u   /* choix des joueurs, 10 octets chacun : +0 rider, +2 planche, +4 veste,
                                          * +6 ?, +8 modèle ; puis +20 s16 piste, +24 u32 GAME_MODE */
#define GAME_MODE          0x80057420u   /* u32 : mode de jeu (0 Compétition…) */
#define G_HIDDEN_OUTFIT    0x8005742Au   /* s16 : tenue cachée débloquée (fichiers des tenues de 2 et 3) */
#define G_742C             0x8005742Cu   /* s16 : option secrète (L1) : autre barème de qualification */
#define G_ROUND            0x80057458u   /* u32 : manche de la Compétition */
#define G_745C             0x8005745Cu   /* u32 : remis à 0 au début d'une Compétition */
#define FINAL_PLACE        0x80057460u   /* u32 : place finale (7 au début) */
#define SLOTS              0x80057464u   /* 8 fiches de 168 octets (une par rider) : +0 s16 planche, +2 s16[2],
                                          * +6 et +40 (x 2, 68 octets) noms, +142 s16, +144 u32, +148 s16[10] place
                                          * de chaque manche (-1 = pas courue) */
#define SLOT_SIZE          168
#define TWO_P_MODE         0x8005AE9Cu   /* u32 : variante du jeu à deux (1..3) */
#define LINK_BUF           0x801EDE00u   /* bloc d'échange du câble (fin du tas 0x801F1E00 - 16 Ko) */
/* tables du jeu (exe) */
#define COMP_ROUND_KIND    0x80010D3Cu   /* s16[10] : épreuve de chaque manche de la Compétition (+10 = piste) */
#define POINTS_BY_PLACE    0x80010CD4u   /* s16[8] : points gagnés selon la place */
#define RIDER_FILES_A      0x80011158u   /* s32[7] : fichier de base de chaque rider */
#define RIDER_SFX_BASE     0x80010CE4u   /* s16[] : groupe de fichiers de voix de chaque rider */
#define QUALIF_POINTS      0x80048060u   /* s16[2][10] : points à avoir à chaque manche (2e ligne : option G_742C) */
/* état de la Compétition pour l'écran des résultats */
#define COMP_ROUND         0x800583D0u   /* u32 : manche */
#define COMP_PLAYER_MODE   0x800583D4u   /* u32 : 0 en Compétition, 1 sinon */
#define COMP_NEEDED        0x800583D8u   /* s32 : points à avoir après cette manche */
#define COMP_POINTS        0x800583DCu   /* s32 : points du joueur avant cette manche */
#define COMP_PLACE         0x800583E0u   /* u32 : copie de FINAL_PLACE */
#define COMP_PLACE_NEEDED  0x800583E4u   /* s32 : dernière place (0..6) qui rapporte assez de points, -1 si toutes */

/* 0x8001D694 : met dans la file du CD les fichiers d'une course d'un joueur (bloc r : adresses rendues en +12..+32 ;
 * pl : choix des joueurs ; course : piste) */
static void race_queue_files(u32 r, u32 pl, u32 course) {
    SP -= 80;
    s32 rider = rds16(pl);
    u32 outfit = (u32)(rider * 9 + rds16(pl + 4) * 3 + rds16(pl + 6) + 180);   /* tenue du joueur */
    for (int i = 0; i < 7; i++) wr32(SP + 16 + 4 * i, rd32(RIDER_FILES_A + 4 * i));
    s32 rnd = (s32)CALL0(RAND);
    u32 voice = (u32)(rds16(RIDER_SFX_BASE + 2 * rider) * 4 + rnd % 4 + 229);
    CALL4(CDQ_ADD, course + 257, 0, 0, 260);
    u32 kind = rd32(pl + 24), f;
    switch (kind) {
    case 5: CALL4(CDQ_ADD, 296, 0, 0, 260); f = 295; break;
    case 6: f = 298; break;
    case 7: f = 299; break;
    case 8: f = 300; break;
    default: f = 297; break;
    }
    CALL4(CDQ_ADD, f, 0, 0, 260);
    CALL4(CDQ_ADD, course + 239, 0, r + 12, 1);
    CALL4(CDQ_ADD, rd32(SP + 16 + 4 * (u32)rider), 0, r + 16, 1);
    kind = rd32(pl + 24);
    if (kind == 6 || (kind == 8 && rider < 6)) {
        CALL4(CDQ_ADD, voice, 0, r + 20, 1);
    } else if (kind == 8) {
        CALL4(CDQ_ADD, 237, 0, r + 24, 1);
    } else {
        CALL4(CDQ_ADD, voice, 0, r + 20, 1);
        CALL4(CDQ_ADD, 237, 0, r + 24, 1);
    }
    u32 model;
    switch (rider) {                                          /* modèle du rider */
    case 4: model = 216; break;
    case 5: model = 218; break;
    case 6: model = 220; break;
    default:
        model = outfit;
        if (rds16(G_HIDDEN_OUTFIT) != 0) {
            if (rider == 2) model = (u32)(s32)rds16(pl + 4) + 222;
            else if (rider == 3) model = (u32)(s32)rds16(pl + 4) + 225;
        }
    }
    CALL4(CDQ_ADD, model, 0, r + 32, 1);
    CALL4(CDQ_ADD, 228, 0, r + 28, 1);
    SP += 80;
}

/* 0x8001C7B8 : prépare la course selon le mode de jeu (bloc r : +0 état suivant, +4 taille, +44 côté du câble) ;
 * en Compétition, remet les fiches à zéro à la première manche et note les points pour l'écran des résultats ;
 * renvoie 7 (course d'un joueur avec riders adverses : modes 0 et 1) ou 6 */
static u32 race_setup(u32 r, u32 side) {
    SP -= 80;
    copy_bytes(SP + 16, COMP_ROUND_KIND, 20);
    u32 ret = 6;
    u32 round16 = rd16(G_ROUND);
    wr32(r + 4, 4);
    u32 mode = rd32(GAME_MODE);
    u32 secret = rds16(G_742C) != 0;
    switch (mode) {
    case 0: {                                                 /* Compétition */
        wr32(G_745C, 0);
        for (u32 k = 0; k < 8; k++) {
            u32 s = SLOTS + SLOT_SIZE * k;
            wr16(s, rd16(PLAYERS + 2));
            for (u32 j = 0; j < 2; j++) {
                wr16(s + 2 + 2 * j, 0xFFFF);
                wr8(s + 6 + 68 * j, 0);
                wr8(s + 40 + 68 * j, 0);
                wr16(s + 142, 0);
                wr32(s + 144, 0);
            }
            if (rd32(G_ROUND) == 0) {                         /* première manche : places effacées */
                wr32(FINAL_PLACE, 7);
                for (s32 i = 9; i >= 0; i--) wr16(s + 148 + 2 * (u32)i, 0xFFFF);
            }
        }
        u32 round = rd32(G_ROUND);
        u32 course = (u32)(s32)rds16(SP + 16 + 2 * round) + 10;
        wr16(PLAYERS + 20, round == 1 ? 16 : round == 6 ? 17 : course);
        ret = 7;
        CALL4(LOAD_RACE_RIDERS, r, PLAYERS, rd32(G_ROUND), side);
        wr16(PLAYERS + 20, course);
        wr32(r, 5); wr32(r + 4, 0x6BA70);
        break;
    }
    case 1:
        ret = 7;
        wr16(PLAYERS + 20, round16);
        CALL4(LOAD_RACE_RIDERS, r, PLAYERS, rd32(G_ROUND), side);
        wr32(r, 6); wr32(r + 4, 0x5CA70);
        break;
    case 5: case 6: case 7: case 8:
        CALL3(RACE_QUEUE_FILES, r, PLAYERS, (u32)(s32)rds16(PLAYERS + 20));
        wr32(r, mode + 4);                                    /* 9, 10, 11, 12 */
        wr32(r + 4, mode == 7 ? 0xBE00 : 16384);
        break;
    case 4: {
        wr32(r + 44, 0);
        CALL2(RACE_QUEUE_FILES_2P, r, PLAYERS);
        u32 next = 8;
        if (rd32(TWO_P_MODE) - 1 >= 2) { wr32(GAME_MODE, 2); next = 7; }
        wr32(r, next); wr32(r + 4, 16384);
        break;
    }
    case 3:
        wr32(r + 44, 0);
        CALL2(RACE_QUEUE_FILES_2P, r, PLAYERS);
        wr32(r, 4); wr32(r + 4, 0xBE00);
        break;
    default: {                                                /* 2 et plus : jeu à deux par le câble */
        wr32(r + 4, 16384);
        wr32(r, 7);
        wr32(r + 44, side);
        u32 res = CALL1(LINK_APPLY_P2, 0x801F1E00u - rd32(r + 4));
        if (side == 1) {                                      /* reçoit les choix du joueur 2 à la place du 1 */
            copy_bytes(PLAYERS, PLAYERS + 10, 8);
            wr16(PLAYERS + 8, rd16(PLAYERS + 18));
            wr16(PLAYERS + 20, (u16)res);
        } else if (side == 2) {
            wr32(r + 44, ~CALL0(LINK_SEND_P1));
            copy_bytes(PLAYERS + 10, PLAYERS, 8);
            wr16(PLAYERS + 18, rd16(PLAYERS + 8));
        }
        CALL2(RACE_QUEUE_FILES_2P, r, PLAYERS);
        break;
    }
    }
    if (rd32(r) != 8) CALL0(LINK_RESET);
    if (rd32(GAME_MODE) < 2) {                                /* Compétition (ou mode 1) : points de la manche */
        u32 round = rd32(G_ROUND);
        u32 s = SLOTS + SLOT_SIZE * (u32)(s32)rds16(PLAYERS);
        s32 points = 0;
        for (s32 i = 0; i < (s32)round; i++) {
            s32 place = rds16(s + 148 + 2 * (u32)i);
            if (place >= 0) points += rds16(POINTS_BY_PLACE + 2 * (u32)place);
        }
        s32 needed = rds16(QUALIF_POINTS + 20 * secret + 2 * round);
        wr32(COMP_ROUND, round);
        wr32(COMP_POINTS, (u32)points);
        wr32(COMP_NEEDED, (u32)needed);
        wr32(COMP_PLACE, rd32(FINAL_PLACE));
        s32 missing = needed - points, k;
        for (k = 0; k < 7; k++)
            if (rds16(POINTS_BY_PLACE + 2 + 2 * (u32)k) < missing) break;
        wr32(COMP_PLACE_NEEDED, k < 7 ? (u32)k : 0xFFFFFFFFu);
        wr32(COMP_PLAYER_MODE, rd32(GAME_MODE) != 0);
    }
    SP += 80;
    return ret;
}

/* 0x8001C748 : vide le bloc r (16 mots ; en mode 6, remet aussi le choix du joueur 1 à zéro) puis prépare la
 * course (race_setup) */
static u32 race_init(u32 r, u32 side) {
    SP -= 24;
    if (rd32(GAME_MODE) == 6)
        for (u32 i = 0; i < 5; i++) wr16(PLAYERS + 2 * i, 0);
    for (s32 i = 15; i >= 0; i--) wr32(r + 4 * (u32)i, 0);
    u32 ret = CALL2(RACE_SETUP, r, side);
    SP += 24;
    return ret;
}

/* ---------------------------------------------------------------- adaptateurs */
static void SetPolyG3_(void)        { SetPolyG3(A0); }
static void pmd_sort_g3_(void)      { pmd_sort_g3(A0, A1, A2, A3, game_arg(4)); }
static void pmd_sort_ft3_(void)     { pmd_sort_ft3(A0, A1, A2, A3, game_arg(4)); }
static void pmd_sort_ft4_(void)     { pmd_sort_ft4(A0, A1, A2, A3, game_arg(4)); }
static void tmd_sort_ft4_lit_(void) { V0 = tmd_sort_ft4_lit(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void stream_cd_ready_(void)  { stream_cd_ready(A0); }
static void race_queue_files_(void) { race_queue_files(A0, A1, A2); }
static void race_setup_(void)       { V0 = race_setup(A0, A1); }
static void race_init_(void)        { V0 = race_init(A0, A1); }
static void clip_poly_g_(void)      { V0 = clip_poly_g((s32)A0, A1); }
static void clip_tri_g_(void)       { V0 = clip_tri_g(A0, A1, A2, A3); }
static void clip_tri_g_project_(void) { V0 = clip_tri_g_project(A0, A1, A2, A3); }

const GameFn game_main_k[] = {
    { 0x80028E68,   5, 0x843CA758, SetPolyG3_,        "SetPolyG3",        0,      5 },
    { 0x8003183C,  60, 0x33155828, pmd_sort_g3_,      "pmd_sort_g3",      0,    40 },
    { 0x8003192C,  66, 0x193ECD57, pmd_sort_ft3_,     "pmd_sort_ft3",     0,     92 },
    { 0x80031D14,  65, 0xE28380DF, pmd_sort_ft4_,     "pmd_sort_ft4",     0,     100 },
    { 0x800272DC, 107, 0xF3894479, tmd_sort_ft4_lit_, "tmd_sort_ft4_lit", OUT_V0, 190 },
    { 0x800163E0, 212, 0x1FE6C70F, stream_cd_ready_,  "stream_cd_ready",  0,    560 },
    { 0x8001D694, 187, 0x0ADD2D7D, race_queue_files_, "race_queue_files", 0,    529 },
    { 0x8001C7B8, 330, 0xB370584D, race_setup_,       "race_setup",       OUT_V0, 1170 },
    { 0x8001C748,  28, 0x9E71CB96, race_init_,        "race_init",        OUT_V0, 1340 },
    { 0x800221CC, 512, 0xBE39E7A2, clip_poly_g_,      "clip_poly_g",      OUT_V0, 270 },
    { 0x80021E38, 105, 0x598EBB01, clip_tri_g_,       "clip_tri_g",       OUT_V0, 470 },
    { 0x80021D18,  34, 0xE7A8B401, clip_tri_g_project_, "clip_tri_g_project", OUT_V0, 490 },
    { 0 } };
