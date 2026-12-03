/* Exe (programme main) : subdivision récursive des quadrilatères ombrés proches de la caméra (libgs), état d'une voix
 * du SPU (libspu), et partie haute de la libcd : envoi d'une commande au lecteur sans attente (CdControlF), position
 * en BCD (CdIntToPos). Les noms viennent du SDK de Sony ; l'état de CdRead est nommé plus bas pour les autres lots.
 *
 * Non faites (le code d'origine attend le lecteur de CD ou une interruption : « origine trop longue » dès le premier
 * appel vérifié) : CdControl 0x80040B7C (attend l'acquittement), CdControlB 0x80040DE0 (attend la fin, CD_sync),
 * CdInit 0x800408B8 et CdReset 0x80040A00 (CD_init 0x800422C8), CdRead 0x80043604, CdReadSync 0x800436E4,
 * cd_read_retry 0x800433E8 ((re)lance la lecture : Setmode attend l'acquittement au premier appel),
 * cd_read_callback 0x800431D4 (fonction « secteur prêt » de CdRead : pause du lecteur à la fin), cd_read_sectors
 * 0x80043134 (Setloc + CdRead + CdReadSync(0)), CdRead2 0x800437C8 (Setmode + ReadS), CD_sync 0x800416B4, CD_cw
 * 0x80041C00, CD_newmedia 0x80042B00, CD_cachefile 0x80042E88 et CdSearchFile 0x80042814 (relisent le répertoire
 * du disque), _bu_init 0x8003CB4C (BIOS A0:70, long dans le BIOS) ; trapIntr 0x8003C288 ne revient pas
 * (ReturnFromException). printf 0x80044D50 est déjà dans main_g.c (4 mots ; le découpage à 539 mots englobe
 * sprintf). */
#include "../game.h"

/* ---------------------------------------------------------------- fonctions appelées */
#define VSYNC              0x8003BE30u   /* VSync(-1) : compteur de VBlank, sans attendre */
#define POLY_G4_SET        0x800392C4u   /* poly_g4_set (main_e.c) : a0 primitive, a1 face, t0..t3 sommets */
#define POLY_GT4_SET       0x800398A4u   /* poly_gt4_set (prims.c) */
#define PUTS               0x80044C88u
#define CD_STATUS_FN       0x800409C0u   /* CdStatus() */
#define CD_MODE_FN         0x800409D0u   /* CdMode() */
#define CD_LAST_POS_FN     0x800409F0u   /* CdLastPos() */
#define CD_FLUSH           0x80040A6Cu   /* CdFlush() */
#define CD_SYNC_CALLBACK   0x80040B4Cu   /* CdSyncCallback(f) : renvoie l'ancienne */
#define CD_READY_CALLBACK  0x80040B64u   /* CdReadyCallback(f) */
#define CD_CONTROL         0x80040B7Cu   /* CdControl(commande, paramètres, résultat) : attend l'acquittement */
#define CD_CONTROL_F       0x80040CB4u   /* CdControlF (ici) */
#define CD_POS_TO_INT      0x800410ACu   /* CdPosToInt(CdlLOC *) */
#define CD_CW              0x80041C00u   /* CD_cw(commande, paramètres, résultat, sans attendre) */
#define CD_READ_CB_FN      0x800431D4u   /* cd_read_callback : fonction « secteur prêt » de CdRead */

/* ---------------------------------------------------------------- variables */
#define SPU_REGS_PTR       0x8004FC08u   /* pointeur vers les registres du SPU (0x1F801C00) */
#define SPU_VOICES_ON      0x8004F7A0u   /* bits des voix en marche */

#define CD_SYNC_CB         0x80050184u   /* fonction appelée à la fin d'une commande (CdSyncCallback) */
#define CD_STATUS          0x80050194u   /* u8 : dernier état du lecteur (bit 4 : capot ouvert) */
#define CD_COM_POS         0x800500FCu   /* u32 par commande : non nul si elle prend une position (Setloc d'abord) */
/* état de CdRead */
#define RD_COUNT           0x8005049Cu   /* s32 : secteurs demandés */
#define RD_BUF             0x800504A0u   /* destination */
#define RD_PTR             0x800504A4u   /* destination du prochain secteur */
#define RD_MODE            0x800504A8u   /* mode du lecteur pour la lecture (Setmode) */
#define RD_SECTOR_WORDS    0x800504ACu   /* taille d'un secteur en mots (512, 582 ou 585) */
#define RD_LEFT            0x800504B0u   /* s32 : secteurs restants (négatif : erreur, à reprendre) */
#define RD_LAST_VS         0x800504B4u   /* VSync du dernier secteur reçu */
#define RD_START_VS        0x800504B8u   /* VSync du début de la lecture */
#define RD_POS             0x800504BCu   /* numéro du secteur attendu */
#define RD_OLD_SYNC_CB     0x800504C0u   /* fonctions de l'utilisateur gardées pendant la lecture */
#define RD_OLD_READY_CB    0x800504C4u

/* chaînes */
#define S_SHELL_OPEN       0x80012014u   /* "CdRead: Shell open..." */
#define S_RETRY            0x8001202Cu   /* "CdRead: retry..." */

/* commandes du lecteur */
enum { CdlGetstat = 1, CdlSetloc = 2, CdlReadN = 6, CdlPause = 9, CdlSetmode = 14 };

/* ================================================================ libgs : subdivision des quadrilatères */

/* Zone de travail d'un niveau (140 octets) : sommets de 24 octets (+0 SVECTOR, +8 UV, +12 couleur, +16 XY à l'écran,
 * +20 Z) pour les milieux des côtés fr+0 (v0 v1), fr+24 (v0 v2), fr+48 (v1 v3), fr+72 (v2 v3) et le centre fr+96 ;
 * adresses des 4 sommets du quadrilatère en +120..+132 ; adresse de retour gardée en +136. Face f : +0 profondeur
 * de subdivision, +4 largeur, +8 hauteur de l'écran, puis la face lue par poly_g4_set / poly_gt4_set (+19 code,
 * +20 entrée de la table d'ordre). Comme div_emit_ft4 (main_d.c). */

/* 1 si le quadrilatère est à jeter : tous ses sommets trop près, ou tous du même côté hors de l'écran */
static int quad_rejected(u32 f, const u32 v[4]) {
    u32 half = (u32)((s32)gte_read_ctrl(26) >> 1);           /* H / 2 */
    if (rd32(v[0] + 20) < half && rd32(v[1] + 20) < half && rd32(v[2] + 20) < half && rd32(v[3] + 20) < half)
        return 1;
    u32 w2 = rd32(f + 4) >> 1, h2 = rd32(f + 8) >> 1;
    for (int axis = 0; axis < 2; axis++) {                   /* x puis y */
        s32 c = (s32)gte_read_ctrl(24 + axis) >> 16;         /* centre de l'écran (OFX, OFY) */
        s32 hi = (s32)((u32)c + (axis ? h2 : w2)), lo = (s32)((u32)c - (axis ? h2 : w2));
        int beyond = 1, before = 1;
        for (int k = 0; k < 4; k++) {
            s32 p = rds16(v[k] + 16 + 2 * axis);
            beyond &= hi < p;
            before &= p < lo;
        }
        if (beyond || before) return 1;
    }
    return 0;
}

/* milieux et centre d'une composante (signée sur 16 bits à l'offset c) */
static void quad_mid16(u32 fr, const u32 v[4], int c) {
    s32 a = rds16(v[0] + c), b = rds16(v[1] + c), cc = rds16(v[2] + c), d = rds16(v[3] + c);
    wr16(fr + 48 + c, (u16)((d + b) >> 1));
    wr16(fr + 24 + c, (u16)((a + cc) >> 1));
    wr16(fr + 0 + c,  (u16)((a + b) >> 1));
    wr16(fr + 72 + c, (u16)((d + cc) >> 1));
    wr16(fr + 96 + c, (u16)(((a + b) + (d + cc)) >> 2));
}
/* même chose pour un octet (UV, couleur) */
static void quad_mid8(u32 fr, const u32 v[4], int c) {
    s32 a = rd8(v[0] + c), b = rd8(v[1] + c), cc = rd8(v[2] + c), d = rd8(v[3] + c);
    wr8(fr + 48 + c, (u8)((d + b) >> 1));
    wr8(fr + 24 + c, (u8)((a + cc) >> 1));
    wr8(fr + 0 + c,  (u8)((a + b) >> 1));
    wr8(fr + 72 + c, (u8)((d + cc) >> 1));
    wr8(fr + 96 + c, (u8)(((a + b) + (d + cc)) >> 2));
}

/* projette les milieux haut et gauche et le centre (RTPT), range leurs XY et Z ; puis charge les milieux droit et
 * bas, à projeter avec le centre (encore dans V2) */
static void quad_project_first(u32 fr) {
    gte_load(0, fr + 0);  gte_load(1, fr + 4);
    gte_load(2, fr + 24); gte_load(3, fr + 28);
    gte_load(4, fr + 96); gte_load(5, fr + 100);
    gte_command(0x4A280030);                                 /* RTPT */
}
static void quad_store_first(u32 fr) {
    wr32(fr + 16, gte_read_data(12)); wr32(fr + 40, gte_read_data(13)); wr32(fr + 112, gte_read_data(14));
    wr32(fr + 20, gte_read_data(17)); wr32(fr + 44, gte_read_data(18)); wr32(fr + 116, gte_read_data(19));
}
static void quad_project_second(u32 fr) {
    gte_load(0, fr + 48); gte_load(1, fr + 52);
    gte_load(2, fr + 72); gte_load(3, fr + 76);
    gte_command(0x4A280030);                                 /* RTPT */
}

/* les 4 quadrilatères d'un niveau : sommet d'origine, deux milieux, centre */
static void quad_children(u32 fr, const u32 v[4], u32 q[4][4]) {
    const u32 m[4][3] = { { fr + 0, fr + 24, fr + 96 }, { fr + 48, fr + 0, fr + 96 },
                          { fr + 24, fr + 72, fr + 96 }, { fr + 72, fr + 48, fr + 96 } };
    for (int i = 0; i < 4; i++) { q[i][0] = v[i]; q[i][1] = m[i][0]; q[i][2] = m[i][1]; q[i][3] = m[i][2]; }
}

/* émet les 4 quadrilatères du dernier niveau par la routine de remplissage (sommets dans t0..t3) */
static u32 quad_emit(u32 set, u32 pkt, u32 f, u32 q[4][4]) {
    for (int i = 0; i < 4; i++) {
        T0 = q[i][0]; T1 = q[i][1]; T2 = q[i][2]; P->cpu.r[11] = q[i][3];
        CALL2(set, pkt, f);
        pkt = A0;
    }
    return pkt;
}

/* 0x80038DF0 : découpe un quadrilatère ombré (POLY_G4) en 4 jusqu'à la profondeur voulue ; ret : adresse de retour
 * de cet appel (le code d'origine la garde dans le cadre suivant) ; renvoie la primitive suivante */
static u32 div_emit_g4(u32 pkt, u32 f, u32 depth, u32 fr, u32 ret) {
    u32 v[4] = { rd32(fr + 120), rd32(fr + 124), rd32(fr + 128), rd32(fr + 132) };
    if (quad_rejected(f, v)) return pkt;
    for (int c = 0; c < 6; c += 2) quad_mid16(fr, v, c);    /* x, y, z */
    quad_project_first(fr);
    quad_mid8(fr, v, 12); quad_mid8(fr, v, 13);              /* rouge, vert */
    quad_store_first(fr);
    quad_project_second(fr);
    quad_mid8(fr, v, 14);                                    /* bleu */
    u32 q[4][4];
    quad_children(fr, v, q);
    wr32(fr + 64, gte_read_data(12)); wr32(fr + 88, gte_read_data(13));
    if (rd32(f) == ++depth) return quad_emit(POLY_G4_SET, pkt, f, q);
    wr32(fr + 68, gte_read_data(17)); wr32(fr + 92, gte_read_data(18));
    u32 sub = fr + 140;                                      /* niveau suivant */
    wr32(sub + 136, ret);
    static const u32 back[4] = { 0x80039230u, 0x80039258u, 0x80039280u, 0x800392A8u };   /* retours des 4 appels */
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 4; k++) wr32(sub + 120 + 4 * k, q[i][k]);
        pkt = div_emit_g4(pkt, f, depth, sub, back[i]);
    }
    return pkt;
}

/* 0x80039340 : même chose pour un quadrilatère texturé ombré (POLY_GT4) */
static u32 div_emit_gt4(u32 pkt, u32 f, u32 depth, u32 fr, u32 ret) {
    u32 v[4] = { rd32(fr + 120), rd32(fr + 124), rd32(fr + 128), rd32(fr + 132) };
    if (quad_rejected(f, v)) return pkt;
    for (int c = 0; c < 6; c += 2) quad_mid16(fr, v, c);    /* x, y, z */
    quad_project_first(fr);
    quad_mid8(fr, v, 8); quad_mid8(fr, v, 9);                /* u, v */
    quad_store_first(fr);
    quad_project_second(fr);
    for (int c = 12; c < 15; c++) quad_mid8(fr, v, c);      /* couleur */
    wr32(fr + 64, gte_read_data(12)); wr32(fr + 88, gte_read_data(13));
    wr32(fr + 68, gte_read_data(17)); wr32(fr + 92, gte_read_data(18));
    u32 q[4][4];
    quad_children(fr, v, q);
    if (rd32(f) == ++depth) return quad_emit(POLY_GT4_SET, pkt, f, q);
    u32 sub = fr + 140;
    wr32(sub + 136, ret);
    static const u32 back[4] = { 0x80039814u, 0x8003983Cu, 0x80039864u, 0x8003988Cu };
    for (int i = 0; i < 4; i++) {
        for (int k = 0; k < 4; k++) wr32(sub + 120 + 4 * k, q[i][k]);
        pkt = div_emit_gt4(pkt, f, depth, sub, back[i]);
    }
    return pkt;
}

/* ================================================================ libspu */

/* 0x8003F714 : SpuGetKeyStatus : état de la première voix demandée (bits 0..23) : -1 aucune ; 1 en marche,
 * 3 en marche mais enveloppe éteinte, 2 arrêtée mais enveloppe encore active, 0 arrêtée */
static u32 SpuGetKeyStatus(u32 voices) {
    int v = -1;
    for (int i = 0; i < 24; i++)
        if (voices & (1u << i)) { v = i; break; }
    if (v < 0) return (u32)-1;
    u16 env = rd16(rd32(SPU_REGS_PTR) + 16 * v + 12);       /* volume courant de l'enveloppe */
    if (rd32(SPU_VOICES_ON) & (1u << v)) return env ? 1 : 3;
    return env ? 2 : 0;
}

/* ================================================================ libcd */

/* 0x80040CB4 : CdControlF(commande, paramètres) : envoie une commande au lecteur sans attendre son acquittement,
 * 4 essais : relit l'état si le capot a été ouvert, pose d'abord la position (Setloc, en attendant celle-là) pour une
 * commande qui en prend une ; la fonction de fin de commande de l'utilisateur est retirée pendant les commandes
 * intermédiaires. 1 si la commande est passée */
static u32 CdControlF(u32 com, u32 param) {
    SP -= 48;
    u32 cb = rd32(CD_SYNC_CB), ok = 0;
    u8 c = (u8)com;
    for (int tries = 4; tries > 0 && !ok; tries--) {
        wr32(CD_SYNC_CB, 0);
        if (c != CdlGetstat && (rd8(CD_STATUS) & 0x10)) CALL4(CD_CW, CdlGetstat, 0, 0, 0);
        if (param && rd32(CD_COM_POS + 4 * c) && CALL4(CD_CW, CdlSetloc, param, 0, 0)) continue;
        wr32(CD_SYNC_CB, cb);
        ok = CALL4(CD_CW, c, param, 0, 1) == 0;
    }
    wr32(CD_SYNC_CB, cb);
    SP += 48;
    return ok;
}

/* 0x80040FA8 : CdIntToPos : numéro de secteur -> minute, seconde, secteur en BCD (75 secteurs par seconde, 2 s
 * d'amorce) ; renvoie p */
static u8 to_bcd(s32 x) { return (u8)((x / 10) * 16 + x % 10); }
static u32 CdIntToPos(s32 i, u32 p) {
    s32 t = (s32)((u32)i + 150);
    s32 sec = t / 75, frame = t - sec * 75;
    s32 min = sec / 60;
    sec -= min * 60;
    wr8(p + 2, to_bcd(frame));
    wr8(p + 1, to_bcd(sec));
    wr8(p, to_bcd(min));
    return p;
}

/* ================================================================ adaptateurs */
static void div_emit_g4_(void)     { V0 = A0 = div_emit_g4(A0, A1, A2, A3, RA); }
static void div_emit_gt4_(void)    { V0 = A0 = div_emit_gt4(A0, A1, A2, A3, RA); }
static void SpuGetKeyStatus_(void) { V0 = SpuGetKeyStatus(A0); }
static void CdControlF_(void)      { V0 = CdControlF(A0, A1); }
static void CdIntToPos_(void)      { V0 = CdIntToPos((s32)A0, A1); }

const GameFn game_main_i[] = {
    { 0x80038DF0, 309, 0x952F38FE, div_emit_g4_,      "div_emit_g4",      OUT_V0 | OUT_A0, 325 },
    { 0x80039340, 345, 0x1D251BDF, div_emit_gt4_,     "div_emit_gt4",     OUT_V0 | OUT_A0, 359 },
    { 0x8003F714,  37, 0x04C6C087, SpuGetKeyStatus_,  "SpuGetKeyStatus",  OUT_V0, 147 },
    { 0x80040CB4,  75, 0x0A743869, CdControlF_,       "CdControlF",       OUT_V0, 259 },
    { 0x80040FA8,  65, 0xA5F632DC, CdIntToPos_,       "CdIntToPos",       OUT_V0, 65 },
    { 0 } };
