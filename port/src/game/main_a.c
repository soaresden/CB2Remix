/* Programme principal de Cool Boarders 2 (exe SCES_009.92), début du code : démarrage, initialisation du système,
 * chargement des programmes (overlays) et des fichiers du CD, environnement d'affichage de la libgs, sons et
 * musique (libspu, CD-XA), carte mémoire. */
#include "../game.h"

/* ------------------------------------------------------------------ variables globales */
/* libgs */
#define GS_DRAWENV     0x80058EE0u   /* DRAWENV (92 octets) : environnement de dessin courant de la libgs */
#define GS_DISPENV     0x80058F40u   /* DISPENV (20 octets) : environnement d'affichage courant */
#define GS_DRAWENV_SV  0x800591A8u   /* copie gardée de GS_DRAWENV */
#define GS_DISPENV_SV  0x80059208u   /* copie gardée de GS_DISPENV */
#define PSDOFSX        0x80058370u   /* s16[2] : x des deux tampons d'affichage (GsDefDispBuff) */
#define PSDOFSY        0x80058374u   /* s16[2] : y des deux tampons */
#define PSDOFS_SV      0x80058E1Cu   /* copie gardée de PSDOFSX (2 x s16) */
#define PSDOFSY_SV     0x80058E40u   /* copie gardée de PSDOFSY (2 x s16) */
#define GS_CLIP        0x800592B0u   /* RECT (8 octets) : rectangle de découpe de la libgs (w en +4, h en +6) */
#define GS_CLIP_SV     0x8005ADD0u   /* copie gardée de GS_CLIP */
#define GS_RES_W       0x80059150u   /* s32 : largeur de l'écran (GsInit3D en tire le centre) */
#define GS_RES_H       0x80059158u   /* s32 : hauteur de l'écran */
/* fichiers du CD */
#define FILE_TABLE     0x800583E8u   /* {CdlLOC position, u32 taille} par fichier (0 : INIT.BIN) */
#define OVL_FILE_IDX   0x80010078u   /* s32[14] : numéro de fichier de chaque programme (overlay) */
#define OVL_HEAP_START 0x800100B0u   /* u32[14] : début du tas de chaque programme */
#define OVL_LOAD_ADDR  0x80010030u   /* u32 : adresse de chargement des programmes */
#define OVL_HEAP_END   0x801F1E00u   /* fin du tas (moins la place demandée) */
#define CDQ            0x80050628u   /* file des lectures du CD : 20 entrées de 32 octets (voir cdq_*) */
#define CDQ_LAST       0x8004569Cu   /* s32 : dernière entrée ajoutée à la file */
#define CD_SECTOR      0x8004568Cu   /* s32 : secteur en cours de lecture */
#define CDQ_CUR_SLOT   0x800456A0u   /* s32 : entrée de la file en cours de lecture */
#define CD_CB_COUNT    0x80045690u   /* s32 : nombre de rappels du CD */
#define CD_ERR_COUNT   0x80045694u   /* s32 : nombre d'erreurs de lecture */
#define CD_RETRY_COUNT 0x80045698u   /* s32 : nombre de relectures (mauvais secteur) */
#define CD_READ_VSYNC  0x80045688u   /* s32 : VSync du début de la lecture */
/* entrée de la file des lectures du CD */
#define CDQ_CUR        0             /* u32 : où va le prochain secteur */
#define CDQ_DEST       4             /* u32 : adresse de destination */
#define CDQ_ARG        8             /* u32 : paramètre de l'appelant */
#define CDQ_FLAGS      12            /* u32 : 0 = libre, bit 0 = occupée */
#define CDQ_FILE       16            /* s32 : numéro du fichier (FILE_TABLE) */
#define CDQ_SIZE       20            /* u32 : taille du fichier */
#define CDQ_SECTOR     24            /* s32 : premier secteur */
#define CDQ_LEFT       28            /* u32 : octets qui restent à lire */
/* sons (libspu) et musique (CD-XA) */
#define SND_STREAM     0x800508A8u   /* u16 : lecture en continu en cours (CD -> SPU) : les bruitages sont coupés */
#define STREAM_BUF     0x8004802Cu   /* u32 : tampon de la lecture en continu (rendu au tas à la fin) */
#define SFX_VOICE      0x80047C04u   /* s32 : prochaine voix (0..7) pour un bruitage */
#define VOL_CD         0x800582F8u   /* s16 : volume du CD (musique) */
#define VOL_BANK1      0x800582FAu   /* s16 : volume des sons de la banque 1 */
#define VOL_SFX        0x800582FCu   /* s16 : volume des bruitages */
#define VOL_VOICE23    0x800582FEu   /* s16 : volume de la voix 23 */
#define SFX_PITCH      0x80058300u   /* u16 : hauteur par défaut des bruitages */
#define SND_BANKS      0x800592C4u   /* banques de sons, 20 octets chacune : +0 adresse en SPU, +8 table des
                                      * décalages des sons, +12 nombre de sons */
#define BANK_BASE      0
#define BANK_TABLE     8
#define BANK_COUNT     12
#define SPU_COMMON     0x800583A8u   /* SpuCommonAttr du jeu */
#define SNDQ           0x80059008u   /* u8[64] : file des sons à jouer sur la voix 17 (0xFF = vide) */
#define SNDQ_HEAD      0x80058E50u   /* s32 : tête de SNDQ */
#define SNDQ_TAIL      0x8005AAF8u   /* s32 : queue de SNDQ */
#define CMDQ           0x80058F88u   /* 16 entrées de 8 octets : +0 s32 état (0xFF = libre), +4 u8, +5 u8 */
#define CMDQ_TAIL      0x8005AAECu   /* s32 : prochaine entrée libre de CMDQ */
#define CMDQ_HEAD      0x80058E4Cu   /* s32 : prochaine entrée à traiter */
#define VOICES_OFF     0x8005AE6Cu   /* u32 : voix à couper avant de lancer les sons de CMDQ */
#define CDDA_TRACKS    0x800508B0u   /* CdlLOC[] : début de chaque plage (octet +3 : numéro de la plage) */
#define CDDA_TRACK_ENDS 0x80050918u  /* CdlLOC[] : fin de chaque plage */
#define CDDA_PLAYLIST  0x80050980u   /* s32[9] : liste de lecture (mélangée) */
#define CDDA_REPORT    0x800509A4u   /* u8[8] : dernier rapport du lecteur */
#define CDDA_POS       0x800509ACu   /* CdlLOC : position absolue de lecture */
#define CDDA_REL       0x800509B0u   /* CdlLOC : position relative (rapport marqué 0x80) */
#define CDDA_TRACK     0x800509B4u   /* CdlLOC : fin de la plage en cours (octet +3 : son numéro) */
#define CDDA_TRACK_END 0x800509B8u   /* s32 : secteur de fin de la plage en cours */
#define CDDA_PLAY_IDX  0x800509C0u   /* s32 : place dans la liste de lecture (ou nombre de boucles) */
#define CDDA_FADE_STEP 0x800509C4u   /* s32 : pas du fondu de sortie */
#define CDDA_FADE_VOL  0x800509C8u   /* s32 : volume pendant le fondu */
#define CDDA_RESUME    0x800509CCu   /* CdlLOC : position gardée pendant une pause */
#define CDDA_PREV_MODE 0x800509D0u   /* s32 : mode d'avant la pause */
#define CDDA_EARLY_END 0x80048044u   /* s32 : finir les plages une seconde (75 secteurs) plus tôt */
#define CDDA_MODE      0x800509BCu   /* s32 : mode de la musique du CD-DA en cours (0 = arrêtée) */

/* ------------------------------------------------------------------ fonctions appelées */
#define CD_POS_TO_INT    0x800410ACu   /* CdPosToInt (probablement) */
#define ENTER_CRITICAL   0x8003CBFCu   /* EnterCriticalSection */
#define EXIT_CRITICAL    0x8003CC0Cu   /* ExitCriticalSection */
#define OPEN_EVENT       0x8003CB7Cu
#define ENABLE_EVENT     0x8003CBACu
#define CLOSE_EVENT      0x8003CB8Cu
#define CD_READY_CB      0x80040B64u   /* CdReadyCallback (probablement) */
#define CD_CONTROL       0x80040B7Cu   /* CdControl(commande, paramètre, résultat) (probablement) */
#define CD_CONTROL_F     0x80040CB4u   /* CdControlF (commande, paramètres) : n'attend pas la fin */
#define CD_MIX           0x80040F24u   /* CdMix(CdlATV *) (probablement) */
#define SET_DEF_DRAWENV  0x80027F6Cu   /* SetDefDrawEnv(env, x, y, w, h) */
#define SET_DEF_DISPENV  0x8002803Cu   /* SetDefDispEnv(env, x, y, w, h) */
#define GS_INIT_3D       0x8002EE20u   /* GsInit3D */
#define SPU_SET_VOICE_ATTR 0x8003FD5Cu /* SpuSetVoiceAttr (probablement) */
#define SPU_KEY_ON_ATTR  0x8003F6E0u   /* SpuSetKeyOnWithAttr (probablement) */
#define SPU_SET_KEY      0x8003F4E4u   /* SpuSetKey(marche, voix) (probablement) */
#define SPU_GET_KEY_STATUS 0x8003F714u /* SpuGetKeyStatus (probablement) */
#define HEAP_INIT        0x8001F220u   /* prépare le tas du jeu (début, fin) */
#define MALLOC           0x8001F270u   /* réserve un bloc du tas */
#define FREE             0x8001F448u   /* rend un bloc au tas */
#define CMDQ_ADD_BANK1   0x80016AB0u   /* cmdq_add_bank1 (main_h.c) : son de la banque 1 ajouté à la file CMDQ */
#define GET_GRAPH_TYPE   0x800297A0u
#define SPRITE_ADD       0x800129C0u   /* sprite_add (prims.c) */
#define TPAGE_ADD        0x80012BDCu   /* tpage_add (prims.c) */
#define SPU_SET_COMMON_ATTR 0x8003F9C8u /* SpuSetCommonAttr (probablement) */
#define SOUND_SET_VOLUMES 0x80015F54u

/* ------------------------------------------------------------------ outils */
static void copy_bytes(u32 dst, u32 src, u32 n) { for (u32 i = 0; i < n; i++) wr8(dst + i, rd8(src + i)); }

/* volume des sons : (v >> 2) - 1, borné à 0..0x3FFF (comparé sur 16 bits signés) */
static u16 sfx_volume(u32 v) {
    u32 x = (u32)((s32)v >> 2) - 1;
    s16 s = (s16)x;
    if (s <= 0) return 0;
    return s < 0x4000 ? (u16)x : 0x3FFF;
}

/* ================================================================== démarrage */

/* 0x80012134 : appelée au début de main (initialisations du compilateur) : rien */
static void __main_(void) { }

/* 0x80012448 : prépare le chargement du programme n (overlay) : met la lecture de son fichier dans la file du CD
 * et place le tas du jeu entre le début propre à ce programme et la fin de la mémoire moins `reserve` ;
 * renvoie la fin du tas */
static u32 program_load(s32 n, u32 reserve) {
    CALL4(0x80013BD0u, rd32(OVL_FILE_IDX + 4 * n), rd32(OVL_LOAD_ADDR), 0, 1);
    u32 end = OVL_HEAP_END - reserve;
    CALL2(HEAP_INIT, rd32(OVL_HEAP_START + 4 * n), end);
    return end;
}

/* 0x80012558 : garde l'environnement d'affichage de la libgs (dessin, affichage, découpe, tampons) */
static void gs_env_save(void) {
    copy_bytes(GS_DRAWENV_SV, GS_DRAWENV, 92);
    copy_bytes(GS_DISPENV_SV, GS_DISPENV, 20);
    copy_bytes(GS_CLIP_SV, GS_CLIP, 8);
    wr16(PSDOFS_SV, rd16(PSDOFSX)); wr16(PSDOFS_SV + 2, rd16(PSDOFSX + 2));
    wr16(PSDOFSY_SV, rd16(PSDOFSY)); wr16(PSDOFSY_SV + 2, rd16(PSDOFSY + 2));
}

/* 0x8001268C : le reprend */
static void gs_env_restore(void) {
    copy_bytes(GS_DRAWENV, GS_DRAWENV_SV, 92);
    copy_bytes(GS_DISPENV, GS_DISPENV_SV, 20);
    copy_bytes(GS_CLIP, GS_CLIP_SV, 8);
    wr16(PSDOFSX, rd16(PSDOFS_SV)); wr16(PSDOFSX + 2, rd16(PSDOFS_SV + 2));
    wr16(PSDOFSY, rd16(PSDOFSY_SV)); wr16(PSDOFSY + 2, rd16(PSDOFSY_SV + 2));
}

/* 0x800127C0 : change la définition de l'écran (w x h ; entrelacé au-delà de 256 lignes, avec un seul tampon
 * d'affichage) sans refaire GsInitGraph */
static void gs_set_resolution(s32 w, s32 h) {
    int inter = h > 256;
    wr16(GS_DISPENV + 10, 16); wr16(GS_DISPENV + 8, 6); wr16(GS_DISPENV + 14, 255);
    wr16(GS_DRAWENV + 8, (u16)(w / 2)); wr16(GS_DRAWENV + 10, (u16)(h / 2));   /* ofs */
    wr16(GS_DISPENV + 4, (u16)w); wr16(GS_DISPENV + 6, (u16)h);               /* disp.w, disp.h */
    wr8(GS_DISPENV + 16, inter);                                              /* isinter */
    wr16(GS_DRAWENV + 4, (u16)w); wr16(GS_DRAWENV + 6, (u16)h);               /* clip.w, clip.h */
    wr8(GS_DRAWENV + 22, 1); wr8(GS_DRAWENV + 23, 0);                         /* dtd, dfe */
    wr32(GS_RES_W, (u32)w); wr32(GS_RES_H, (u32)h);
    wr16(GS_CLIP + 4, (u16)w); wr16(GS_CLIP + 6, (u16)h);
    wr16(PSDOFSX + 2, 0); wr16(PSDOFSX, 0); wr16(PSDOFSY, 0);
    wr16(PSDOFSY + 2, inter ? 0 : 256);                                       /* 2e tampon (sauf entrelacé) */
    CALL0(GS_INIT_3D);
}

/* 0x800128C8 : prépare les deux tampons d'un double tampon (124 octets chacun : DRAWENV, DISPENV, +116 table
 * d'ordre de ot_size octets prise sur le tas) ; on dessine dans un tampon pendant que l'autre s'affiche */
static void db_init(u32 db, u32 ot_size) {
    SP -= 40;
    wr32(SP + 16, 256); CALL4(SET_DEF_DRAWENV, db, 0, 256, 320);
    wr32(SP + 16, 256); CALL4(SET_DEF_DRAWENV, db + 124, 0, 0, 320);
    for (int i = 0; i < 2; i++) {                 /* fond effacé en noir */
        u32 d = db + 124 * i;
        wr8(d + 27, 0); wr8(d + 26, 0); wr8(d + 25, 0); wr8(d + 24, 1);
    }
    wr32(SP + 16, 256); CALL4(SET_DEF_DISPENV, db + 92, 0, 0, 320);
    wr32(SP + 16, 256); CALL4(SET_DEF_DISPENV, db + 216, 0, 256, 320);
    for (int i = 0; i < 2; i++) {                 /* cadrage PAL */
        u32 d = db + 92 + 124 * i;
        wr16(d + 14, 255); wr16(d + 10, 16); wr16(d + 8, 6);
    }
    wr32(db + 116, CALL1(MALLOC, ot_size));
    wr32(db + 240, CALL1(MALLOC, ot_size));
    SP += 40;
}

/* 0x80012A58 : ajoute un sprite 16 bits (SPRT) dans l'entrée ot, comme sprite_add, avec une couleur (rgb : 3 octets,
 * ou gris moyen si nul) et la semi-transparence au choix ; renvoie l'adresse qui suit le sprite */
static u32 sprite_add_rgb(u32 ot, u32 p, s16 x, s16 y, u32 img, u32 rgb, u32 semi) {
    wr8(p + 3, 4); wr8(p + 7, 0x64);
    wr16(p + 16, rd16(img + 2)); wr16(p + 18, rd16(img + 4));
    if (rgb) { wr8(p + 4, rd8(rgb)); wr8(p + 5, rd8(rgb + 1)); wr8(p + 6, rd8(rgb + 2)); }
    else     { wr8(p + 6, 128); wr8(p + 5, 128); wr8(p + 4, 128); }
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y);
    wr8(p + 12, rd8(img)); wr8(p + 13, rd8(img + 1)); wr16(p + 14, rd16(img + 6));
    wr8(p + 7, semi ? rd8(p + 7) | 2 : rd8(p + 7) & 0xFD);
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
    return p + 20;
}

/* ================================================================== fichiers du CD */

/* 0x80013BD0 : ajoute la lecture du fichier n (vers dest) à la file du CD ; renvoie sa taille, ou -1 si la file est
 * pleine */
static u32 cdq_add(s32 file, u32 dest, u32 arg, u32 flags) {
    s32 slot = ((s32)rd32(CDQ_LAST) + 1) % 20;
    u32 e = CDQ + 32 * slot;
    if (rd32(e + CDQ_FLAGS)) return (u32)-1;
    wr32(e + CDQ_FLAGS, flags | 1);
    wr32(e + CDQ_FILE, (u32)file);
    wr32(CDQ_LAST, (u32)slot);
    wr32(e + CDQ_DEST, dest);
    wr32(e + CDQ_ARG, arg);
    wr32(e + CDQ_SIZE, rd32(FILE_TABLE + 8 * file + 4));
    return rd32(FILE_TABLE + 8 * file + 4);
}

/* ================================================================== écrans */

/* 0x800150E8 : prépare deux DRAWENV (draw, draw + 92) et deux DISPENV (disp, disp + 20) pour un double tampon */
static void db_init2(u32 draw, u32 disp) {
    SP -= 40;
    wr32(SP + 16, 256); CALL4(SET_DEF_DRAWENV, draw, 0, 256, 320);
    wr32(SP + 16, 256); CALL4(SET_DEF_DRAWENV, draw + 92, 0, 0, 320);
    for (int i = 0; i < 2; i++) {
        u32 d = draw + 92 * i;
        wr8(d + 27, 0); wr8(d + 26, 0); wr8(d + 25, 0); wr8(d + 24, 1);
    }
    wr32(SP + 16, 256); CALL4(SET_DEF_DISPENV, disp, 0, 0, 320);
    wr32(SP + 16, 256); CALL4(SET_DEF_DISPENV, disp + 20, 0, 256, 320);
    for (int i = 0; i < 2; i++) {
        u32 d = disp + 20 * i;
        wr16(d + 14, 256); wr16(d + 10, 16); wr16(d + 8, 6);
    }
    SP += 40;
}

/* ================================================================== sons */

/* 0x80015BFC : joue le bruitage n de la banque 0 au volume vol, sur la voix suivante (8 voix tournantes) ;
 * renvoie la voix suivante */
static u32 sfx_play(s32 n, s32 vol) {
    SP -= 88;
    if (rd16(SND_STREAM) == 0 && n < rds32(SND_BANKS + BANK_COUNT)) {
        u32 a = SP + 16;                                  /* SpuVoiceAttr */
        wr32(a + 4, 0x93);                                /* volume g/d, hauteur, adresse */
        wr16(a + 20, 1486);
        wr32(a, 1u << rd32(SFX_VOICE));
        u16 v = sfx_volume((u32)(vol * rds16(VOL_SFX)));
        wr16(a + 8, v); wr16(a + 10, v);
        wr32(a + 28, rd32(SND_BANKS + BANK_BASE) + rd32(rd32(SND_BANKS + BANK_TABLE) + 4 * n));
        CALL1(SPU_KEY_ON_ATTR, a);
        wr32(SFX_VOICE, (u32)(((s32)rd32(SFX_VOICE) + 1) % 8));
    }
    SP += 88;
    return rd32(SFX_VOICE);
}

/* 0x80015D18 : joue le bruitage n de la banque 0 sur les voix données, à la hauteur pitch (0 : celle par défaut) et au
 * volume vol */
static void sfx_play_on(u32 pitch, u32 voices, s32 n, s32 vol) {
    SP -= 88;
    if (rd16(SND_STREAM) == 0 && n < rds32(SND_BANKS + BANK_COUNT)) {
        u32 a = SP + 16;
        wr32(a, voices);
        wr32(a + 4, 0x93);
        wr16(a + 20, pitch ? (u16)pitch : rd16(SFX_PITCH));
        u16 v = sfx_volume((u32)(vol * rds16(voices == 0x800000 ? VOL_VOICE23 : VOL_SFX)));
        wr16(a + 8, v); wr16(a + 10, v);
        wr32(a + 28, rd32(SND_BANKS + BANK_BASE) + rd32(rd32(SND_BANKS + BANK_TABLE) + 4 * n));
        CALL1(SPU_KEY_ON_ATTR, a);
    }
    SP += 88;
}

/* 0x80015E10 : change le volume des voix données */
static void voice_set_volume(u32 voices, s32 vol) {
    SP -= 88;
    u32 a = SP + 16;
    wr32(a + 4, 3);                                       /* volume gauche et droit */
    wr32(a, voices);
    u16 v = sfx_volume((u32)(vol * rds16(voices == 0x800000 ? VOL_VOICE23 : VOL_SFX)));
    wr16(a + 8, v); wr16(a + 10, v);
    CALL1(SPU_SET_VOICE_ATTR, a);
    SP += 88;
}

/* 0x80015EA4 : joue le son n de la banque 1 sur les voix données */
static void bank1_play(u32 voices, s32 n) {
    SP -= 88;
    if (rd16(SND_STREAM) == 0) {
        u32 a = SP + 16;
        wr16(a + 20, rd16(SFX_PITCH));
        wr32(a, voices);
        wr32(a + 4, 0x93);
        u16 v = sfx_volume((u32)rds16(VOL_BANK1) << 7);   /* (vol << 5) - 1, borné */
        wr16(a + 8, v); wr16(a + 10, v);
        wr32(a + 28, rd32(SND_BANKS + 20 + BANK_BASE) + rd32(rd32(SND_BANKS + 20 + BANK_TABLE) + 4 * n));
        CALL1(SPU_KEY_ON_ATTR, a);
    }
    SP += 88;
}

/* 0x80015F54 : règle les volumes (bruitages, banque 1, CD et voix 23 ; 256 ou plus : inchangé) et le mixage du CD */
static void sound_set_volumes(u32 sfx, u32 bank1, u32 cd) {
    SP -= 32;
    if ((u16)sfx < 256) wr16(VOL_SFX, (u16)sfx);
    if ((u16)bank1 < 256) wr16(VOL_BANK1, (u16)bank1);
    if ((u16)cd < 256) { wr16(VOL_VOICE23, (u16)cd); wr16(VOL_CD, (u16)cd); }
    u32 atv = SP + 16;                                    /* CdlATV : gauche et droite à moitié du volume */
    u8 half = (u8)(rds16(VOL_CD) / 2);
    wr8(atv + 3, 0); wr8(atv + 1, 0); wr8(atv + 2, half); wr8(atv, half);
    CALL1(CD_MIX, atv);
    SP += 32;
}

/* 0x800162AC : à chaque image : une fois la lecture en continu finie, rend son tampon au tas ; renvoie l'état de la
 * lecture en continu */
static u32 stream_poll(void) {
    SP -= 24;
    if (rd16(SND_STREAM) == 0 && rd32(STREAM_BUF)) {
        CALL1(FREE, rd32(STREAM_BUF));
        wr32(STREAM_BUF, 0);
    }
    SP += 24;
    return (u32)(s32)rds16(SND_STREAM);
}

/* 0x80016730 : vide la file des sons de la voix 17 */
static void sndq_clear(void) {
    wr32(SNDQ_HEAD, 0);
    wr32(SNDQ_TAIL, 0);
    for (int i = 63; i >= 0; i--) wr8(SNDQ + i, 0xFF);
}

/* 0x800167D4 : si la voix 17 est libre, joue le son en tête de la file */
static void sndq_update(void) {
    SP -= 32;
    if (rd8(SNDQ + rd32(SNDQ_HEAD)) != 0xFF && CALL1(SPU_GET_KEY_STATUS, 0x20000) != 1) {
        CALL2(CMDQ_ADD_BANK1, 0x20000, rd8(SNDQ + rd32(SNDQ_HEAD)));
        wr8(SNDQ + rd32(SNDQ_HEAD), 0xFF);
        wr32(SNDQ_HEAD, (u32)(((s32)rd32(SNDQ_HEAD) + 1) % 64));
    }
    SP += 32;
}

/* 0x80016890 : vide la file CMDQ */
static void cmdq_clear(void) {
    wr32(CMDQ_TAIL, 0);
    wr32(CMDQ_HEAD, 0);
    for (int i = 0; i < 16; i++) {
        u32 e = CMDQ + 8 * i;
        wr32(e, 0xFF); wr8(e + 4, 0xFF); wr8(e + 5, 0);
    }
    wr32(VOICES_OFF, 0);
}

/* 0x800168EC : ajoute (son n, paramètre b) à la file CMDQ ; renvoie 0, ou -1 (lecture en continu, son inconnu, file
 * pleine) */
static u32 cmdq_add(s32 n, u32 b) {
    if (rd16(SND_STREAM) != 0 || n >= rds32(SND_BANKS + BANK_COUNT)) return (u32)-1;
    u32 e = CMDQ + 8 * rd32(CMDQ_TAIL);
    if (rd32(e) != 0xFF) return (u32)-1;
    wr8(e + 4, (u8)n);
    wr32(e, 0);
    wr8(e + 5, (u8)b);
    wr32(CMDQ_TAIL, (u32)(((s32)rd32(CMDQ_TAIL) + 1) % 16));
    return 0;
}

/* 0x800173C4 : arrête la musique du CD-DA (CdlPause) */
static void cdda_stop(void) {
    SP -= 24;
    CALL2(CD_CONTROL_F, 9, 0);
    wr32(CDDA_MODE, 0);
    SP += 24;
}

/* ================================================================== texte (police en sprites) */
/* Une police : +0 s16 x de la page de texture (en mots de 16 bits), +2 s16 y, +4 s16 largeur d'un caractère,
 * +6 s16 hauteur ; 16 caractères par ligne dans la page. */

/* chaîne la primitive p en tête de l'entrée ot (en gardant les octets de taille) */
static void ot_link(u32 ot, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
}

/* un caractère (SPRT) de la police en (x, y), à la place (u, v) de la page ; rgb : 3 octets, ou gris moyen si nul */
static void font_sprite(u32 p, u32 font, u32 clut, u32 x, u32 y, u32 rgb, u32 u, u32 v) {
    wr8(p + 3, 4); wr8(p + 7, 0x64);
    wr16(p + 16, rd16(font + 4)); wr16(p + 18, rd16(font + 6));
    wr16(p + 8, (u16)x); wr16(p + 10, (u16)y);
    if (rgb) { wr8(p + 4, rd8(rgb)); wr8(p + 5, rd8(rgb + 1)); wr8(p + 6, rd8(rgb + 2)); }
    else     { wr8(p + 6, 128); wr8(p + 5, 128); wr8(p + 4, 128); }
    wr8(p + 12, (u8)u); wr8(p + 13, (u8)v); wr16(p + 14, (u16)clut);
}

/* termine un texte : changement de page de texture (commande E1, mode de semi-transparence abr), dessiné avant
 * les caractères ; renvoie l'adresse qui suit */
static u32 font_tpage(u32 ot, u32 p, u32 font, u32 abr) {
    wr8(p + 3, 1);
    u32 tp = abr << 5 | ((rd16(font + 2) >> 4) & 0x10) | ((rd16(font) & 0x3ff) >> 6);
    if (CALL0(GET_GRAPH_TYPE) != 1) CALL0(GET_GRAPH_TYPE);   /* le résultat ne change rien */
    wr32(p + 4, 0xE1000000u | tp);
    ot_link(ot, p);
    return p + 8;
}

/* u et v du coin de la police dans sa page */
static u32 font_u0(u32 font) { return (u32)((s32)(s16)(rds16(font) % 64) * 4); }
static u32 font_v0(u32 font) { return (u32)(s32)(s16)(rds16(font + 2) % 256); }

/* 0x80012CA0 : écrit la chaîne str (terminée par 0) en (x, y) ; rgb : 3 octets de couleur et un 4e octet retranché
 * aux codes des caractères (ou nul : gris, codes tels quels) ; mode : 128 ou plus = semi-transparent, bits 0-1 =
 * mode de semi-transparence ; renvoie l'adresse qui suit les primitives */
static u32 text_add(u32 ot, u32 p, u32 font, u32 clut, u32 x, u32 y, u32 str, u32 rgb, u16 mode) {
    u32 u0 = font_u0(font), v0 = font_v0(font);
    for (u8 c; (c = rd8(str)) != 0; str++, p += 20) {
        if (rgb) c -= rd8(rgb + 3);
        font_sprite(p, font, clut, x, y, rgb,
                    u0 + (c & 15) * (u32)rds16(font + 4), v0 + (c >> 4) * (u32)rds16(font + 6));
        wr8(p + 7, mode < 128 ? rd8(p + 7) & 0xFD : rd8(p + 7) | 2);
        ot_link(ot, p);
        x += (u32)rds16(font + 4);
    }
    return font_tpage(ot, p, font, mode & 3);
}

/* 0x80012F10 : écrit le nombre n (sans signe) en (x, y) ; renvoie l'adresse qui suit */
static u32 number_add(u32 ot, u32 p, u32 font, u32 clut, u32 x, u32 y, u32 n, u32 rgb) {
    u32 digit[10]; int count = 0;
    do { digit[count++] = n % 10; n /= 10; } while (n);
    u32 u0 = font_u0(font), v0 = font_v0(font);
    for (int i = count - 1; i >= 0; i--, p += 20) {           /* du chiffre de poids fort au plus faible */
        font_sprite(p, font, clut, x, y, rgb, u0 + digit[i] * (u32)rds16(font + 4), v0);
        ot_link(ot, p);
        x += (u32)rds16(font + 4);
    }
    return font_tpage(ot, p, font, 0);
}

/* 0x80013160 : écrit le nombre n (sans signe) aligné à droite dans une case de width chiffres commençant en x
 * (pas de zéros à gauche) ; renvoie l'adresse qui suit */
static u32 number_add_right(u32 ot, u32 p, u32 font, u32 clut, u32 x, u32 y, u32 n, s32 width, u32 rgb) {
    u32 u0 = font_u0(font), v0 = font_v0(font);
    x += (u32)rds16(font + 4) * (u32)width;
    for (s32 i = 0; i < width; i++) {
        x -= (u32)rds16(font + 4);
        font_sprite(p, font, clut, x, y, rgb, u0 + (n % 10) * (u32)rds16(font + 4), v0);
        n /= 10;
        ot_link(ot, p);
        p += 20;
        if (n == 0) break;
    }
    return font_tpage(ot, p, font, 0);
}

/* 0x800151C8 : texte qui apparaît lettre par lettre en se resserrant : la lettre i commence au temps i * step et
 * met `dur` à se poser ; pendant ce temps elle est dessinée 6 fois (POLY_FT4 semi-transparents, de plus en plus
 * grands, dans l'entrée ot + 4), ensuite en sprite normal. img : u8 u, u8 v, s16 largeur, s16 hauteur, u16 CLUT,
 * u16 page ; str : couples (code du caractère, décalage en x) ; renvoie l'adresse qui suit les primitives */
static u32 text_reveal(u32 ot, u32 p, u32 img, s32 step, s32 dur, u32 x, u32 y, u32 str, s32 count, s32 time) {
    SP -= 104;
    u32 im = SP + 24;                                   /* copie de img, modifiée pour chaque lettre */
    copy_bytes(im, img, 8); wr16(im + 8, rd16(img + 8));
    for (s32 i = 0, start = 0; i < count; i++, start += step) {
        s32 t = time - start;
        if (t < 0) break;
        u8 c = rd8(str), dx = rd8(str + 1);
        str += 2;
        wr8(im, (u8)(rd8(img) + (c & 15) * (u32)rds16(img + 2)));
        wr8(im + 1, (u8)(rd8(img + 1) + (c >> 4) * (u32)rds16(img + 4)));
        s32 left = dur - t;
        u32 lx = x + dx;
        if (left < 0) {                                 /* lettre posée */
            wr32(SP + 16, im); wr32(SP + 20, 128);
            p = CALL4(SPRITE_ADD, ot, p, lx, y);
            p = CALL3(TPAGE_ADD, ot, p, rd16(im + 8));
            continue;
        }
        for (s32 k = 0; k < 6; k++, p += 40) {          /* 6 copies agrandies (POLY_FT4) */
            s32 gw = (s32)((u32)rds16(img + 2) * (u32)k * (u32)left) / dur;
            s32 gh = (s32)((u32)rds16(img + 4) * (u32)k * (u32)left) / dur;
            u32 x0 = lx - (u32)((gw + 1) / 2), y0 = y - (u32)((gh + 1) / 2);
            u32 x1 = x0 + rd16(img + 2) + (u32)gw, y1 = y0 + rd16(img + 4) + (u32)gh;
            u8 u = rd8(im), v = rd8(im + 1);
            u8 u1 = (u8)(u + rd8(img + 2) - 1), v1 = (u8)(v + rd8(img + 4) - 1);
            wr8(p + 3, 9); wr8(p + 7, 0x2C);
            wr16(p + 8, (u16)x0);  wr16(p + 10, (u16)y0); wr8(p + 12, u);  wr8(p + 13, v);  wr16(p + 14, rd16(im + 6));
            wr16(p + 16, (u16)x1); wr16(p + 18, (u16)y0); wr8(p + 20, u1); wr8(p + 21, v);  wr16(p + 22, rd16(im + 8));
            wr16(p + 24, (u16)x0); wr16(p + 26, (u16)y1); wr8(p + 28, u);  wr8(p + 29, v1);
            wr16(p + 32, (u16)x1); wr16(p + 34, (u16)y1); wr8(p + 36, u1); wr8(p + 37, v1);
            wr8(p + 4, 128 / 6 + 3); wr8(p + 5, 128 / 6 + 3); wr8(p + 6, 128 / 6 + 3);
            wr8(p + 7, rd8(p + 7) | 2);
            ot_link(ot + 4, p);
        }
    }
    SP += 104;
    return p;
}

/* ================================================================== sons (initialisation) */

/* 0x800158A0 : initialise la libspu : réglages communs (volume principal, CD), toutes les voix (enveloppe), volumes du
 * jeu à 192, files de sons vides */
static void sound_init(void) {
    SP -= 112;
    CALL0(0x8003F184u);                                 /* SpuInit ? */
    CALL0(0x8003F164u);
    CALL1(0x8003F210u, 0);
    CALL1(0x8003F860u, 0);
    wr32(SPU_COMMON, 0x23CF);                           /* masque */
    wr16(SPU_COMMON + 4, 0x3FFF); wr16(SPU_COMMON + 6, 0x3FFF);   /* volume principal */
    wr16(SPU_COMMON + 8, 0); wr16(SPU_COMMON + 10, 0);
    wr16(SPU_COMMON + 16, 0x7FFF); wr16(SPU_COMMON + 18, 0x7FFF); /* volume du CD */
    wr32(SPU_COMMON + 20, 0);                           /* réverbération du CD */
    wr32(SPU_COMMON + 24, 1);                           /* CD mixé */
    wr32(SPU_COMMON + 36, 0);
    CALL1(SPU_SET_COMMON_ATTR, SPU_COMMON);
    u32 a = SP + 16;                                    /* SpuVoiceAttr pour toutes les voix */
    wr32(a + 4, 0xFF1F);
    wr16(a + 8, 0x2FFF); wr16(a + 10, 0x2FFF);
    wr16(a + 20, 0x1000);
    wr32(a + 44, 3);
    wr32(a, 0xFFFFFF);
    wr16(a + 12, 0); wr16(a + 14, 0);
    wr32(a + 36, 1); wr32(a + 40, 1);
    wr16(a + 48, 0); wr16(a + 50, 0); wr16(a + 52, 0); wr16(a + 54, 0);
    wr16(a + 56, 15);
    CALL1(SPU_SET_VOICE_ATTR, a);
    CALL2(0x8003F268u, 0, 0xFFFFFF);
    CALL3(SOUND_SET_VOLUMES, 192, 192, 192);
    wr32(VOICES_OFF, 0);
    wr16(SND_STREAM, 0);
    SP += 112;
}

/* ================================================================== carte mémoire */

/* ================================================================== sons (file CMDQ) */

/* volume borné à 0..0x3FFF (comparé sur 32 bits) */
static u16 vol_clamp(s32 v) { return v <= 0 ? 0 : v < 0x4000 ? (u16)v : 0x3FFF; }

/* 0x80016B78 : à chaque image : joue les sons de la file CMDQ. Toutes les voix demandées sont d'abord coupées, puis
 * réglées une à une (SpuSetVoiceAttr) et lancées ensemble. Genre d'une entrée : 0 = bruitage de la banque 0 sur la
 * voix suivante, 1 = bruitage sur la voix 15 à la hauteur de l'entrée (+6), 16 et plus = son de la banque 1 sur ces
 * voix ; +4 numéro du son, +5 volume. */
static void cmdq_process(void) {
    SP -= 96;
    u32 keys = 0;
    s32 voice = (s32)rd32(SFX_VOICE);
    for (s32 i = (s32)rd32(CMDQ_HEAD); i != (s32)rd32(CMDQ_TAIL); i = (i + 1) % 16) {   /* voix à couper */
        u32 k = rd32(CMDQ + 8 * i), m;
        if (k == 0xFF) continue;
        if (k >= 16) m = k;
        else if (k == 0) { voice = (voice + 1) % 8; m = 1u << voice; }
        else if (k == 1) m = 0x8000;
        else continue;
        keys |= m;
        wr32(VOICES_OFF, rd32(VOICES_OFF) | m);
    }
    CALL2(SPU_SET_KEY, 0, rd32(VOICES_OFF));
    u32 a = SP + 16;                                    /* SpuVoiceAttr */
    while (rd32(CMDQ_HEAD) != rd32(CMDQ_TAIL)) {
        u32 e = CMDQ + 8 * rd32(CMDQ_HEAD), k = rd32(e);
        if (k != 0xFF) {
            u32 bank = SND_BANKS;
            if (k >= 16) {
                wr32(a, k); wr32(a + 4, 0x93);
                wr16(a + 20, rd16(SFX_PITCH));
                u16 v = vol_clamp((s32)((u32)rds16(VOL_BANK1) << 5) - 1);
                wr16(a + 8, v); wr16(a + 10, v);
                bank = SND_BANKS + 20;
            } else if (k <= 1) {
                if (k == 0) {
                    s32 vc = ((s32)rd32(SFX_VOICE) + 1) % 8;
                    wr32(a, 1u << vc);
                    wr32(SFX_VOICE, (u32)vc);
                    wr32(a + 4, 0x93);
                    wr16(a + 20, 1486);
                } else {
                    wr32(a, 0x8000); wr32(a + 4, 0x93);
                    wr16(a + 20, rd16(e + 6));
                }
                u16 v = vol_clamp(((s32)((u32)rd8(e + 5) * (u32)rds16(VOL_SFX)) >> 2) - 1);
                wr16(a + 8, v); wr16(a + 10, v);
            }
            if (k >= 16 || k <= 1) {
                u32 n = rd8(CMDQ + 8 * rd32(CMDQ_HEAD) + 4);
                wr32(a + 28, rd32(bank + BANK_BASE) + rd32(rd32(bank + BANK_TABLE) + 4 * n));
                CALL1(SPU_SET_VOICE_ATTR, a);
            }
            keys |= rd32(a);                            /* (genres 2 à 15 : reste de la pile, comme le jeu) */
            wr32(CMDQ + 8 * rd32(CMDQ_HEAD), 0xFF);
        }
        wr32(CMDQ_HEAD, (u32)(((s32)rd32(CMDQ_HEAD) + 1) % 16));
    }
    CALL2(SPU_SET_KEY, 1, keys);
    wr32(VOICES_OFF, 0);
    SP += 96;
}

/* ================================================================== musique du CD-DA */

/* 0x800175A8 : rappel du CD (CdReadyCallback) pendant la musique : suit la position de lecture (rapports du lecteur),
 * baisse le volume pendant un fondu (mode 3), et en fin de plage : rejoue la plage (mode 2), s'arrête (modes 1 et 3)
 * ou passe à la plage suivante de la liste (mode 5) ; mode 6 : pause en gardant la position */
static void cdda_report(u32 status, u32 res) {
    SP -= 40;
    s32 mode = (s32)rd32(CDDA_MODE);
    if (mode == 0) { CALL2(CD_CONTROL_F, 9, 0); goto out; }
    if (mode == 6) {                                    /* pause en gardant la position */
        u32 r = SP + 24;
        if (CALL3(CD_CONTROL, 1, 0, r) == 1 && (rd8(r) & 0x80)) {
            if (CALL3(CD_CONTROL, 0x11, 0, r) == 1) {   /* CdlGetlocP */
                wr8(CDDA_RESUME, rd8(r + 5)); wr8(CDDA_RESUME + 1, rd8(r + 6));
                wr8(CDDA_RESUME + 2, rd8(r + 7)); wr8(CDDA_RESUME + 3, rd8(r));
                CALL2(CD_CONTROL_F, 9, 0);
            } else {                                    /* position inconnue : début de la plage */
                copy_bytes(CDDA_RESUME, CDDA_TRACKS + 4 * rd8(CDDA_TRACK + 3), 4);
                CALL3(CD_CONTROL_F, 9, 0, CDDA_RESUME); /* (le jeu laisse cette adresse en 3e paramètre) */
            }
        }
        if (rd32(CDDA_MODE) != 6) { wr32(CDDA_PREV_MODE, rd32(CDDA_MODE)); wr32(CDDA_MODE, 6); }
        goto out;
    }
    if (mode == 3) {                                    /* fondu de sortie */
        u32 atv = SP + 16;
        u8 half = (u8)(rds32(CDDA_FADE_VOL) / 2);
        wr8(atv + 3, 0); wr8(atv + 1, 0); wr8(atv + 2, half); wr8(atv, half);
        CALL1(CD_MIX, atv);
        s32 vol = rds32(CDDA_FADE_VOL);
        vol -= vol < 33 ? rds32(CDDA_FADE_STEP) / 2 : rds32(CDDA_FADE_STEP);
        wr32(CDDA_FADE_VOL, (u32)vol);
        if (vol <= 0) { CALL2(CD_CONTROL_F, 9, 0); wr32(CDDA_MODE, 0); }
    }
    copy_bytes(CDDA_REPORT, res, 8);
    if (rd8(res + 4) & 0x80) {                          /* position relative */
        wr8(CDDA_REL, rd8(res + 3)); wr8(CDDA_REL + 1, rd8(res + 4));
        wr8(CDDA_REL + 2, rd8(res + 5)); wr8(CDDA_REL + 3, rd8(res + 1));
        goto out;
    }
    wr8(CDDA_POS, rd8(res + 3)); wr8(CDDA_POS + 1, rd8(res + 4));
    wr8(CDDA_POS + 2, rd8(res + 5)); wr8(CDDA_POS + 3, rd8(res + 1));
    if (rds32(CDDA_TRACK_END) >= (s32)CALL1(CD_POS_TO_INT, CDDA_POS)) goto out;
    switch (rd32(CDDA_MODE)) {                          /* fin de la plage */
    case 2:                                             /* en boucle */
        CALL2(CD_CONTROL_F, 3, CDDA_TRACKS + 4 * rd8(CDDA_TRACK + 3));
        wr32(CDDA_PLAY_IDX, rd32(CDDA_PLAY_IDX) + 1);
        break;
    case 1: case 3:                                     /* une fois */
        CALL2(CD_CONTROL_F, 9, 0);
        wr32(CDDA_MODE, 0);
        break;
    case 5: {                                           /* liste de lecture (9 plages) */
        s32 i = (s32)rd32(CDDA_PLAY_IDX) + 1;
        wr32(CDDA_PLAY_IDX, (u32)i);
        if (i >= 9) wr32(CDDA_PLAY_IDX, 0);
        u32 t = rd32(CDDA_PLAYLIST + 4 * rd32(CDDA_PLAY_IDX));
        copy_bytes(CDDA_TRACK, CDDA_TRACK_ENDS + 4 * t, 4);
        wr8(CDDA_TRACK + 3, (u8)t);
        u32 end = CALL1(CD_POS_TO_INT, CDDA_TRACK);
        wr32(CDDA_TRACK_END, end);
        if (rd32(CDDA_EARLY_END)) wr32(CDDA_TRACK_END, end - 75);
        CALL2(CD_CONTROL_F, 3, CDDA_TRACKS + 4 * rd8(CDDA_TRACK + 3));
        break;
    }
    }
out:
    SP += 40;
}

/* ================================================================== carte mémoire (événements) */

/* 0x80017A04 : ouvre et active les 8 événements de la carte mémoire, rangés dans ev : fin d'opération, erreur,
 * délai dépassé, nouvelle carte (4, 0x8000, 0x100, 0x2000), pour la bibliothèque (SwCARD) puis le matériel (HwCARD) */
static void card_open_events(u32 ev) {
    static const u32 spec[4] = { 0x0004, 0x8000, 0x0100, 0x2000 };
    SP -= 32;
    CALL0(ENTER_CRITICAL);
    for (int i = 0; i < 8; i++)
        wr32(ev + 4 * i, CALL4(OPEN_EVENT, i < 4 ? 0xF4000001u : 0xF0000011u, spec[i & 3], 0x2000, 0));
    CALL0(EXIT_CRITICAL);
    for (int i = 0; i < 8; i++) CALL1(ENABLE_EVENT, rd32(ev + 4 * i));
    SP += 32;
}

/* 0x80017B38 : ferme les 8 événements de la carte mémoire (tableau ev) */
static void card_close_events(u32 ev) {
    SP -= 32;
    CALL0(ENTER_CRITICAL);
    for (int i = 0; i < 8; i++) CALL1(CLOSE_EVENT, rd32(ev + 4 * i));
    CALL0(EXIT_CRITICAL);
    SP += 32;
}

/* ------------------------------------------------------------------ registres -> C */
static void program_load_(void)       { V0 = program_load((s32)A0, A1); }
static void gs_env_save_(void)        { gs_env_save(); }
static void gs_env_restore_(void)     { gs_env_restore(); }
static void gs_set_resolution_(void)  { gs_set_resolution((s32)A0, (s32)A1); }
static void db_init_(void)            { db_init(A0, A1); }
static void sprite_add_rgb_(void)     { V0 = sprite_add_rgb(A0, A1, (s16)A2, (s16)A3, game_arg(4), game_arg(5), game_arg(6)); }
static void cdq_add_(void)            { V0 = cdq_add((s32)A0, A1, A2, A3); }
static void db_init2_(void)           { db_init2(A0, A1); }
static void sfx_play_(void)           { V0 = sfx_play((s32)A0, (s32)A1); }
static void sfx_play_on_(void)        { sfx_play_on(A0, A1, (s32)A2, (s32)A3); }
static void voice_set_volume_(void)   { voice_set_volume(A0, (s32)A1); }
static void bank1_play_(void)         { bank1_play(A0, (s32)A1); }
static void sound_set_volumes_(void)  { sound_set_volumes(A0, A1, A2); }
static void stream_poll_(void)        { V0 = stream_poll(); }
static void sndq_clear_(void)         { sndq_clear(); }
static void sndq_update_(void)        { sndq_update(); }
static void cmdq_clear_(void)         { cmdq_clear(); }
static void cmdq_add_(void)           { V0 = cmdq_add((s32)A0, A1); }
static void cdda_stop_(void)          { cdda_stop(); }
static void text_add_(void)           { V0 = text_add(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7), (u16)game_arg(8)); }
static void number_add_(void)         { V0 = number_add(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), game_arg(7)); }
static void number_add_right_(void)   { V0 = number_add_right(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6), (s32)game_arg(7), game_arg(8)); }
static void text_reveal_(void)        { V0 = text_reveal(A0, A1, A2, (s32)A3, (s32)game_arg(4), game_arg(5), game_arg(6), game_arg(7), (s32)game_arg(8), (s32)game_arg(9)); }
static void sound_init_(void)         { sound_init(); }
static void cmdq_process_(void)       { cmdq_process(); }
static void cdda_report_(void)        { cdda_report(A0, A1); }
static void card_open_events_(void)   { card_open_events(A0); }
static void card_close_events_(void)  { card_close_events(A0); }

const GameFn game_main_a[] = {
    { 0x80012134,   2, 0xE723A58E, __main_,               "__main",              0,      2 },
    { 0x80012448,  68, 0x428C917A, program_load_,         "program_load",        OUT_V0, 181 },
    { 0x80012558,  77, 0x3925C50A, gs_env_save_,          "gs_env_save",         0,      121 },
    { 0x8001268C,  77, 0x9FAEFA91, gs_env_restore_,       "gs_env_restore",      0,      121 },
    { 0x800127C0,  66, 0xB406380B, gs_set_resolution_,    "gs_set_resolution",   0,      597 },
    { 0x800128C8,  62, 0x5E74CE91, db_init_,              "db_init",             0,      684 },
    { 0x80012A58,  64, 0xD5D9844C, sprite_add_rgb_,       "sprite_add_rgb",      OUT_V0, 57 },
    { 0x80012CA0, 156, 0xEA843EAD, text_add_,             "text_add",            OUT_V0, 1031 },
    { 0x80012F10, 148, 0xF5C2E8F6, number_add_,           "number_add",          OUT_V0, 151 },
    { 0x80013160, 148, 0xAC9E28D8, number_add_right_,     "number_add_right",    OUT_V0, 147 },
    { 0x80013BD0,  49, 0xA9745A9D, cdq_add_,              "cdq_add",             OUT_V0, 49 },
    { 0x800150E8,  56, 0xD59D139C, db_init2_,             "db_init2",            0,      212 },
    { 0x800151C8, 239, 0x4E955A2D, text_reveal_,          "text_reveal",         OUT_V0, 585 },
    { 0x800158A0,  77, 0xF7B99912, sound_init_,           "sound_init",          0,      54319 },
    { 0x80015BFC,  71, 0x35741D98, sfx_play_,             "sfx_play",            OUT_V0, 554 },
    { 0x80015D18,  62, 0x622FF0A2, sfx_play_on_,          "sfx_play_on",         0,      364 },
    { 0x80015E10,  37, 0x7AC9E373, voice_set_volume_,     "voice_set_volume",    0,      432 },
    { 0x80015EA4,  44, 0x8323720F, bank1_play_,           "bank1_play",          0,      528 },
    { 0x80015F54,  40, 0x95AE8C6C, sound_set_volumes_,    "sound_set_volumes",   0,      74 },
    { 0x800162AC,  22, 0xF939BF06, stream_poll_,          "stream_poll",         OUT_V0, 13 },
    { 0x80016730,  14, 0xDE7E623E, sndq_clear_,           "sndq_clear",          0,      266 },
    { 0x800167D4,  47, 0x68132E71, sndq_update_,          "sndq_update",         0,      18 },
    { 0x80016890,  23, 0xE8F73191, cmdq_clear_,           "cmdq_clear",          0,      218 },
    { 0x800168EC,  50, 0x4A4E3AFD, cmdq_add_,             "cmdq_add",            OUT_V0, 47 },
    { 0x80016B78, 254, 0x7F8773B6, cmdq_process_,         "cmdq_process",        0,      91 },
    { 0x800173C4,  11, 0xFC791D9B, cdda_stop_,            "cdda_stop",           0,      268 },
    { 0x800175A8, 259, 0x80CBE96E, cdda_report_,          "cdda_report",         0,      120 },
    { 0x80017A04,  77, 0xC8931C7E, card_open_events_,     "card_open_events",    0,      1674 },
    { 0x80017B38,  22, 0x96864E8A, card_close_events_,    "card_close_events",   0,      675 },
    { 0 } };
