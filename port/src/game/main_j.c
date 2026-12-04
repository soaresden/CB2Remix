/* Exe (programme main) : file des lectures du CD du jeu (cdq_*), et partie de la libcd qui attend la fin d'une
 * commande (CD_sync), lance une lecture de secteurs (CdRead) et cherche un fichier dans le répertoire du disque
 * (CdSearchFile, CD_cachefile). Les noms de la libcd viennent de ses messages de débogage (« CD_sync », « CdRead:
 * retry... »…) ou du SDK de Sony.
 *
 * Attente : la boucle de CD_sync appelle à chaque tour VSync(-1) (code d'origine, 0x8003BE30, qui lit le matériel) :
 * le temps y avance et les interruptions y sont prises, comme dans la boucle d'origine ; appelée depuis une
 * interruption (CheckCallback), elle lit elle-même les registres du lecteur (CD_getintr). Un appel vérifié qui attend
 * le lecteur est « trop long » (le code d'origine vérifié tourne sans interruption) : seuls les appels qui n'attendent
 * pas sont vérifiés (commande déjà finie, répertoire déjà en mémoire, secteur déjà là…).
 *
 * Écrites mais pas gardées (tous leurs appels vérifiés attendent le lecteur : « trop longue », 0 vérifié) :
 * cd_set_double_speed 0x80013C94 (Setmode 0xA0 jusqu'à ce qu'il passe), cdq_start_read 0x80014028 (Setloc + ReadN),
 * CdControl 0x80040B7C, CdControlB 0x80040DE0, CD_cw 0x80041C00 (envoi d'une commande, attente de l'acquittement),
 * cd_read_sectors 0x80043134, cd_read_callback 0x800431D4 (CdGetSector), CdReadSync 0x800436E4, CdRead2 0x800437C8.
 * Pas faites : cdq_finish 0x80014360 (après Setmode et VSync(3), appelle l'écran de chargement 0x80014450 / 0x80015584
 * qui attend une touche : en C lisible, tout l'écran tournerait dans un seul bloc de la boucle des images, les
 * manettes ne seraient plus lues et le jeu resterait bloqué) ; CdInit 0x800408B8, CdReset 0x80040A00, CD_init
 * 0x800422C8, CD_newmedia 0x80042B00 (un seul appel, qui attend le lecteur). */
#include "../game.h"

/* ---------------------------------------------------------------- fonctions appelées */
#define VSYNC              0x8003BE30u   /* VSync(mode) : -1 = compteur d'images (lit le matériel, sans attendre) */
#define CHECK_CALLBACK     0x8003C168u   /* 1 si on est dans une fonction appelée par une interruption */
#define DRAW_SYNC          0x800298B8u
#define TIM_UPLOAD         0x8001ED48u   /* tim_upload (main_h.c) : image TIM en mémoire vidéo */
#define IMAGE_LOAD         0x8001EFB0u   /* image_load (main_b.c) : image du jeu en mémoire vidéo à sa place */
#define MALLOC             0x8001F270u   /* heap_alloc : bloc pris au début du tas */
#define MALLOC_HIGH        0x8001F35Cu   /* heap_alloc_high : bloc pris à la fin du tas */
#define FREE               0x8001F448u   /* heap_free */
#define PUTS               0x80044C88u
#define PRINTF             0x80044D50u
#define CD_STATUS_FN       0x800409C0u   /* CdStatus() */
#define CD_MODE_FN         0x800409D0u   /* CdMode() */
#define CD_LAST_POS_FN     0x800409F0u   /* CdLastPos() */
#define CD_FLUSH_FN        0x80040A6Cu   /* CdFlush() */
#define CD_SYNC_CALLBACK   0x80040B4Cu   /* CdSyncCallback(f) : renvoie l'ancienne */
#define CD_READY_CALLBACK  0x80040B64u   /* CdReadyCallback(f) : renvoie l'ancienne */
#define CD_CONTROL_F       0x80040CB4u   /* CdControlF(commande, paramètres) : sans attente */
#define CD_GET_SECTOR      0x80040F44u   /* CdGetSector(destination, mots) */
#define CD_INT_TO_POS      0x80040FA8u   /* CdIntToPos(n, CdlLOC *) */
#define CD_POS_TO_INT      0x800410ACu   /* CdPosToInt(CdlLOC *) */
#define CD_GETINTR         0x8004112Cu   /* CD_getintr : interruption en attente du lecteur, traitée */
#define CD_FLUSH           0x800420A4u   /* CD_flush : remet le lecteur à zéro */
#define CD_NEWMEDIA        0x80042B00u   /* CD_newmedia : relit le descripteur et les répertoires du disque */
#define CD_NAMECMP         0x80042AE0u   /* cd_namecmp(a, b) : 1 si les noms sont égaux */
#define CD_SEARCHDIR       0x80042DE0u   /* CD_searchdir(parent, nom) : numéro du répertoire, ou -1 */
#define CD_MEMCPY          0x800431A0u   /* cd_memcpy(destination, source, n) */
#define CDQ_START_READ     0x80014028u   /* cdq_start_read(entrée) : Setloc du fichier, ReadN (attend l'acquittement) */
#define CD_CONTROL         0x80040B7Cu   /* CdControl(commande, paramètres, réponse) : attend l'acquittement ; 1 si bon */
#define CD_CONTROL_B       0x80040DE0u   /* CdControlB : même chose, puis attend la fin de la commande */
#define CD_READ_SECTORS    0x80043134u   /* cd_read_sectors(n, secteur, destination) : Setloc, CdRead, CdReadSync(0) */
#define CD_READ_CB_FN      0x800431D4u   /* cd_read_callback : fonction « secteur prêt » de CdRead */
/* fonctions de ce fichier, appelées par adresse (fonction de rappel, ou pour garder le chemin des appels) */
#define CDQ_READY_CB       0x80014110u
#define CD_CACHEFILE       0x80042E88u
#define CD_READ_RETRY      0x800433E8u

/* ---------------------------------------------------------------- file des lectures du jeu (voir main_a.c) */
#define FILE_TABLE     0x800583E8u   /* {CdlLOC position, u32 taille} par fichier */
#define CDQ            0x80050628u   /* file des lectures du CD : 20 entrées de 32 octets */
#define CDQ_N          20
#define CD_READ_VSYNC  0x80045688u   /* s32 : VSync du dernier secteur demandé (relance après 180 images) */
#define CD_SECTOR      0x8004568Cu   /* s32 : secteur attendu (0 : pas de lecture en cours) */
#define CD_CB_COUNT    0x80045690u   /* s32 : nombre de rappels du CD */
#define CD_ERR_COUNT   0x80045694u   /* s32 : nombre d'erreurs de lecture */
#define CD_RETRY_COUNT 0x80045698u   /* s32 : nombre de relectures (mauvais secteur) */
#define CDQ_CUR_SLOT   0x800456A0u   /* s32 : entrée de la file en cours de lecture */
/* entrée de la file */
#define CDQ_CUR        0             /* u32 : où va le prochain secteur */
#define CDQ_DEST       4             /* u32 : destination (0 : bloc pris dans le tas à la lecture) */
#define CDQ_ARG        8             /* u32 : où écrire la destination (0 : nulle part) */
#define CDQ_FLAGS      12            /* u32 : 0 = libre, drapeaux ci-dessous */
#define CDQ_FILE       16            /* s32 : numéro du fichier (FILE_TABLE) */
#define CDQ_SIZE       20            /* u32 : taille du fichier */
#define CDQ_SECTOR     24            /* s32 : prochain secteur à lire */
#define CDQ_LEFT       28            /* s32 : octets qui restent à lire */
#define CDQ_F_BUSY     0x001         /* lecture pas finie */
#define CDQ_F_TIM      0x002         /* image TIM à envoyer en mémoire vidéo une fois lue */
#define CDQ_F_IMAGE    0x004         /* image du jeu à envoyer en mémoire vidéo une fois lue */
#define CDQ_F_HIGH     0x106         /* bloc à prendre à la fin du tas (temporaire) */
#define CDQ_F_OWNED    0x100         /* bloc rendu au tas une fois l'image envoyée */

/* ---------------------------------------------------------------- variables de la libcd */
#define CD_SYNC_CB     0x80050184u   /* fonction appelée à la fin d'une commande (CdSyncCallback) */
#define CD_READY_CB    0x80050188u   /* fonction appelée quand un secteur est prêt (CdReadyCallback) */
#define CD_DEBUG       0x80050190u   /* s32 : niveau des messages de la libcd */
#define CD_STATUS      0x80050194u   /* u8 : dernier état du lecteur (bit 4 : capot ouvert) */
#define CD_MEDIA_CNT   0x8005019Cu   /* s32 : compteur d'ouvertures du capot (changement de disque) */
#define CD_LAST_POS    0x800501A0u   /* CdlLOC : position de la dernière commande Setloc */
#define CD_MODE        0x800501A4u   /* u8 : mode du lecteur (dernier Setmode) */
#define CD_LAST_COM    0x800501A5u   /* u8 : dernière commande envoyée */
#define CD_COM_NAMES   0x800501A8u   /* table des noms des commandes (pointeurs de chaînes) */
#define CD_INTR_NAMES  0x80050228u   /* table des noms des états (pointeurs de chaînes) */
#define CD_COM_POS     0x800500FCu   /* u32 par commande : non nul si elle prend une position (Setloc d'abord) */
#define CD_COM_READY   0x800502C8u   /* u32 par commande : non nul si elle donne des secteurs (état « prêt » remis) */
#define CD_COM_NPARAM  0x800503C8u   /* s32 par commande : nombre d'octets de paramètres (non nul : obligatoires) */
#define CD_REG0        0x80050448u   /* pointeur vers 0x1F801800 : index et état du lecteur */
#define CD_REG1        0x8005044Cu   /* pointeur vers 0x1F801801 : commande */
#define CD_REG2        0x80050450u   /* pointeur vers 0x1F801802 : paramètres */
#define CD_SYNC_STATE  0x80050460u   /* u8 : état de la commande en cours (0 en cours, 2 finie, 5 erreur…) */
#define CD_READY_ST    0x80050461u   /* u8 : état de la lecture (1 secteur prêt, 4 fin des données, 5 erreur) */
#define CD_CUR_DIR     0x80050490u   /* s32 : répertoire dont la liste des fichiers est en mémoire */
#define CD_DIR_MEDIA   0x80050494u   /* s32 : CD_MEDIA_CNT quand les répertoires ont été lus */
#define CD_READ_CB     0x80050498u   /* fonction appelée à la fin d'une lecture (CdReadCallback) */
#define CD_SYNC_RES    0x80054FD0u   /* 8 octets : dernière réponse d'une commande */
#define CD_READY_RES   0x80054FD8u   /* 8 octets : dernière réponse « secteur prêt » */
#define CD_TIMEOUT_VS  0x80054FE8u   /* VSync limite d'une attente */
#define CD_TIMEOUT_CNT 0x80054FECu   /* tours d'attente */
#define CD_TIMEOUT_NAME 0x80054FF0u  /* nom de la fonction qui attend (message) */
#define CD_FILES       0x80054FF8u   /* fichiers du répertoire en mémoire : 64 CdlFILE de 24 octets */
#define CDF_POS        0             /*   CdlLOC position */
#define CDF_SIZE       4             /*   u32 taille */
#define CDF_NAME       8             /*   nom (16 octets ; 0 au premier : fin de la liste) */
#define CD_FILES_N     64
#define CD_DIRS        0x800555F8u   /* 128 répertoires de 44 octets : +0 numéro, +4 parent, +8 position, +12 nom */
#define CD_DIRBUF      0x80056BF8u   /* secteur du répertoire lu (2048 octets) */
/* état de CdRead */
#define RD_COUNT       0x8005049Cu   /* s32 : secteurs demandés */
#define RD_BUF         0x800504A0u   /* destination */
#define RD_PTR         0x800504A4u   /* destination du prochain secteur */
#define RD_MODE        0x800504A8u   /* mode du lecteur pour la lecture (Setmode) */
#define RD_SECTOR_WORDS 0x800504ACu  /* taille d'un secteur en mots (512, 582 ou 585) */
#define RD_LEFT        0x800504B0u   /* s32 : secteurs restants (négatif : erreur, à reprendre) */
#define RD_LAST_VS     0x800504B4u   /* VSync du dernier secteur reçu */
#define RD_START_VS    0x800504B8u   /* VSync du début de la lecture */
#define RD_POS         0x800504BCu   /* numéro du secteur attendu */
#define RD_OLD_SYNC_CB 0x800504C0u   /* fonctions de l'utilisateur gardées pendant la lecture */
#define RD_OLD_READY_CB 0x800504C4u

/* ---------------------------------------------------------------- chaînes (messages de la libcd) */
#define S_CD_TIMEOUT   0x80011CFCu   /* "CD timeout: " */
#define S_CD_TIMEOUT2  0x80011D0Cu   /* "%s:(%s) Sync=%s, Ready=%s\n" */
#define S_CD_SYNC      0x80011D84u   /* "CD_sync" */
#define S_COM_DOTS     0x80011D98u   /* "%s...\n" */
#define S_NO_PARAM     0x80011DA0u   /* "%s: no param\n" */
#define S_CD_CW        0x80011DB0u   /* "CD_cw" */
#define S_PATH_LEVEL   0x80011E10u   /* "%s: path level (%d) error\n" */
#define S_DIR_NOT_FOUND 0x80011E2Cu  /* "%s: dir was not found\n" */
#define S_DISC_ERROR   0x80011E44u   /* "CdSearchFile: disc error\n" */
#define S_SEARCHING    0x80011E60u   /* "CdSearchFile: searching %s...\n" */
#define S_FOUND        0x80011E80u   /* "%s:  found\n" */
#define S_NOT_FOUND    0x80011E8Cu   /* "%s: not found\n" */
#define S_CF_NOT_FOUND 0x80011F7Cu   /* "CD_cachefile: dir not found\n" */
#define S_CF_SEARCHING 0x80011F9Cu   /* "CD_cachefile: searching...\n" */
#define S_DOT          0x80011FB8u   /* nom du répertoire lui-même (2 octets) */
#define S_DOTDOT       0x80011FBCu   /* nom du répertoire parent (3 octets) */
#define S_CF_ENTRY     0x80011FC0u   /* "\t(%02x:%02x:%02x) %8d %s\n" */
#define S_CF_COUNT     0x80011FDCu   /* "CD_cachefile: %d files found\n" */
#define S_SECTOR_ERROR 0x80011FFCu   /* "CdRead: sector error\n" */
#define S_SHELL_OPEN   0x80012014u   /* "CdRead: Shell open...\n" */
#define S_RETRY        0x8001202Cu   /* "CdRead: retry...\n" */

/* commandes du lecteur et états */
enum { CdlGetstat = 1, CdlSetloc = 2, CdlReadN = 6, CdlPause = 9, CdlSetmode = 14, CdlReadS = 27 };
enum { CdlDataReady = 1, CdlComplete = 2, CdlDiskError = 5 };

static u32 vsync_count(void) { return CALL1(VSYNC, (u32)-1); }
static void cd_reg_w(u32 reg, u8 v) { wr8(rd32(reg), v); }
static u8 cd_reg_r(u32 reg) { return rd8(rd32(reg)); }
static void copy8(u32 dst, u32 src) { for (int i = 0; i < 8; i++) wr8(dst + i, rd8(src + i)); }

/* ================================================================ libcd : attente du lecteur */

/* début d'une attente : délai de 960 VBlank (ou 0x3C0000 tours) */
static void cd_timeout_start(u32 name) {
    wr32(CD_TIMEOUT_VS, vsync_count() + 960);
    wr32(CD_TIMEOUT_CNT, 0);
    wr32(CD_TIMEOUT_NAME, name);
}
/* 1 (après le message et la remise à zéro du lecteur) si le délai est passé ; le cadre de l'appelant est déjà sur la
 * pile (5e argument du message en SP + 16) */
static int cd_timeout(void) {
    if (!(rds32(CD_TIMEOUT_VS) < (s32)vsync_count())) {
        s32 n = rds32(CD_TIMEOUT_CNT);
        wr32(CD_TIMEOUT_CNT, (u32)n + 1);
        if (n <= 0x3C0000) return 0;
    }
    CALL1(PUTS, S_CD_TIMEOUT);
    wr32(SP + 16, rd32(CD_INTR_NAMES + 4 * rd8(CD_READY_ST)));
    CALL4(PRINTF, S_CD_TIMEOUT2, rd32(CD_TIMEOUT_NAME), rd32(CD_COM_NAMES + 4 * rd8(CD_LAST_COM)),
          rd32(CD_INTR_NAMES + 4 * rd8(CD_SYNC_STATE)));
    CALL0(CD_FLUSH);
    return 1;
}
/* dans une fonction appelée par une interruption, les interruptions du lecteur ne viennent pas : on les traite ici,
 * en appelant les fonctions de l'utilisateur (secteur prêt, commande finie) ; l'index des registres est rendu */
static void cd_poll_intr(void) {
    u8 index = cd_reg_r(CD_REG0) & 3;
    u32 ev;
    while ((ev = CALL0(CD_GETINTR)) != 0) {
        if ((ev & 4) && rd32(CD_READY_CB)) CALL2(rd32(CD_READY_CB), rd8(CD_READY_ST), CD_READY_RES);
        if ((ev & 2) && rd32(CD_SYNC_CB)) CALL2(rd32(CD_SYNC_CB), rd8(CD_SYNC_STATE), CD_SYNC_RES);
    }
    cd_reg_w(CD_REG0, index);
}
/* un tour d'attente : 1 si le délai est passé */
static int cd_wait_step(void) {
    if (cd_timeout()) return 1;
    if (CALL0(CHECK_CALLBACK)) cd_poll_intr();
    return 0;
}

/* 0x800416B4 : attend la fin de la commande en cours (mode 1 : sans attendre) ; renvoie son état (2 finie, 5 erreur,
 * l'état est remis à « finie »), 0 si elle n'est pas finie, -1 si le délai est passé ; copie la réponse */
static u32 CD_sync(u32 mode, u32 result) {
    cd_timeout_start(S_CD_SYNC);
    for (;;) {
        if (cd_wait_step()) return (u32)-1;
        u8 st = rd8(CD_SYNC_STATE);
        if (st == CdlComplete || st == CdlDiskError) {
            wr8(CD_SYNC_STATE, CdlComplete);
            if (result) copy8(result, CD_SYNC_RES);
            return st;
        }
        if (mode) return 0;
    }
}

/* ================================================================ libcd : répertoire du disque */

/* 0x80042E88 : met en mémoire (CD_FILES) la liste des fichiers du répertoire dir (numéro dans CD_DIRS, à partir de
 * 1) ; 1 si elle y est, -1 si le secteur du répertoire n'a pas pu être lu */
static u32 CD_cachefile(u32 dir) {
    if (dir == rd32(CD_CUR_DIR)) return 1;
    if (CALL3(CD_READ_SECTORS, 1, rd32(CD_DIRS + 44 * (dir - 1) + 8), CD_DIRBUF) != 1) {
        if (rds32(CD_DEBUG) > 0) CALL1(PRINTF, S_CF_NOT_FOUND);
        return (u32)-1;
    }
    if (rds32(CD_DEBUG) >= 2) CALL1(PRINTF, S_CF_SEARCHING);
    s32 i = 0;
    /* enregistrements ISO 9660 : +0 longueur, +2 secteur (petit-boutiste), +10 taille, +32 longueur du nom, +33 nom */
    for (u32 rec = CD_DIRBUF; rec < CD_DIRBUF + 2048; ) {
        if (rd8(rec) == 0) break;
        u32 f = CD_FILES + 24 * i, name = f + CDF_NAME;
        u32 lba = rd8(rec + 2) | rd8(rec + 3) << 8 | rd8(rec + 4) << 16 | (u32)rd8(rec + 5) << 24;
        wr32(SP + 24, lba);
        CALL2(CD_INT_TO_POS, lba, f + CDF_POS);
        wr32(f + CDF_SIZE, rd8(rec + 10) | rd8(rec + 11) << 8 | rd8(rec + 12) << 16 | (u32)rd8(rec + 13) << 24);
        if (i == 0) wr16(name, rd16(S_DOT));
        else if (i == 1) { wr16(name, (u16)rds16(S_DOTDOT)); wr8(name + 2, (u8)rds8(S_DOTDOT + 2)); }
        else { CALL3(CD_MEMCPY, name, rec + 33, rd8(rec + 32)); wr8(name + rd8(rec + 32), 0); }
        if (rds32(CD_DEBUG) >= 2) {
            wr32(SP + 16, rd32(f + CDF_SIZE)); wr32(SP + 20, name);
            CALL4(PRINTF, S_CF_ENTRY, rd8(f), rd8(f + 1), rd8(f + 2));
        }
        rec += rd8(rec);
        if (++i >= CD_FILES_N) break;
    }
    wr32(CD_CUR_DIR, dir);
    if (i < CD_FILES_N) wr8(CD_FILES + 24 * i + CDF_NAME, 0);
    if (rds32(CD_DEBUG) >= 2) CALL2(PRINTF, S_CF_COUNT, (u32)i);
    return 1;
}

/* 0x80042814 : CdSearchFile(CdlFILE *fp, chemin « \DOSSIER\FICHIER;1 ») : cherche le fichier sur le disque (8
 * niveaux au plus), copie sa description dans fp ; renvoie l'entrée trouvée (dans CD_FILES), 0 sinon. Les
 * répertoires sont relus si le capot a été ouvert. Le cadre (72 octets) est sur la pile : nom en cours en SP + 16 */
static u32 CdSearchFile(u32 fp, u32 path) {
    if (rd32(CD_DIR_MEDIA) != rd32(CD_MEDIA_CNT)) {
        if (CALL0(CD_NEWMEDIA) == 0) return 0;
        wr32(CD_DIR_MEDIA, rd32(CD_MEDIA_CNT));
    }
    if (rd8(path) != '\\') return 0;
    u32 buf = SP + 16, end = buf;
    wr8(buf, 0);
    /* descend les répertoires : chaque nom suivi d'un « \ » en est un ; le dernier nom est celui du fichier */
    u32 dir = 1, p = path;
    s32 level = 0;
    while (level < 8) {
        u8 ch = rd8(p);
        end = buf;
        while (ch != '\\') {
            if (ch == 0) goto name_done;
            p++; wr8(end++, ch); ch = rd8(p);
        }
        p++; wr8(end, 0);
        dir = CALL2(CD_SEARCHDIR, dir, buf);
        if (dir == (u32)-1) { wr8(buf, 0); goto name_done; }
        level++;
    }
name_done:
    if (level >= 8) {
        if (rds32(CD_DEBUG) > 0) CALL3(PRINTF, S_PATH_LEVEL, path, (u32)level);
        return 0;
    }
    if (rd8(buf) == 0) {
        if (rds32(CD_DEBUG) > 0) CALL2(PRINTF, S_DIR_NOT_FOUND, path);
        return 0;
    }
    wr8(end, 0);
    if (CALL1(CD_CACHEFILE, dir) == 0) {
        if (rds32(CD_DEBUG) > 0) CALL1(PRINTF, S_DISC_ERROR);
        return 0;
    }
    if (rds32(CD_DEBUG) >= 2) CALL2(PRINTF, S_SEARCHING, buf);
    for (s32 i = 0; i < CD_FILES_N; i++) {
        u32 f = CD_FILES + 24 * i;
        if (rd8(f + CDF_NAME) == 0) break;
        if (CALL2(CD_NAMECMP, f + CDF_NAME, buf)) {
            if (rds32(CD_DEBUG) >= 2) CALL2(PRINTF, S_FOUND, buf);
            for (int k = 0; k < 24; k += 4) wr32(fp + k, rd32(f + k));
            return f;
        }
    }
    if (rds32(CD_DEBUG) > 0) CALL2(PRINTF, S_NOT_FOUND, buf);
    return 0;
}

/* ================================================================ libcd : lecture de secteurs (CdRead) */

/* 0x800433E8 : (re)lance la lecture de CdRead (retry : relance après une erreur, depuis la dernière position) ;
 * renvoie les secteurs qui restent (-1 : erreur, à reprendre plus tard). Capot ouvert : on demande seulement l'état */
static u32 cd_read_retry(u32 retry) {
    u32 mode = SP + 16;
    CALL1(CD_SYNC_CALLBACK, 0);
    CALL1(CD_READY_CALLBACK, 0);
    if (CALL0(CD_STATUS_FN) & 0x10) {
        if ((vsync_count() & 0x3f) == 0) CALL1(PUTS, S_SHELL_OPEN);
        CALL2(CD_CONTROL_F, CdlGetstat, 0);
        wr32(RD_START_VS, vsync_count());
        wr32(RD_LEFT, (u32)-1);
        return rd32(RD_LEFT);
    }
    if (retry) {
        CALL1(PUTS, S_RETRY);
        CALL3(CD_CONTROL, CdlPause, 0, 0);
        if (CALL3(CD_CONTROL, CdlSetloc, CALL0(CD_LAST_POS_FN), 0) == 0) {
            wr32(RD_LEFT, (u32)-1);
            return rd32(RD_LEFT);
        }
    }
    CALL0(CD_FLUSH_FN);
    u8 m = (u8)rd32(RD_MODE);
    wr8(mode, m);
    if ((m != CALL0(CD_MODE_FN) || retry) && CALL3(CD_CONTROL, CdlSetmode, mode, 0) == 0) {
        wr32(RD_LEFT, (u32)-1);
        return rd32(RD_LEFT);
    }
    wr32(RD_POS, CALL1(CD_POS_TO_INT, CALL0(CD_LAST_POS_FN)));
    CALL1(CD_READY_CALLBACK, CD_READ_CB_FN);
    wr32(RD_PTR, rd32(RD_BUF));
    CALL2(CD_CONTROL_F, CdlReadN, 0);
    wr32(RD_LEFT, rd32(RD_COUNT));
    wr32(RD_LAST_VS, vsync_count());
    return rd32(RD_LEFT);
}

/* 0x80043604 : CdRead(n, buf, mode) : lance la lecture de n secteurs depuis la dernière position (Setloc) ; 1 si
 * elle est partie */
static u32 CdRead(u32 n, u32 buf, u32 mode) {
    wr32(RD_MODE, mode);
    u32 size = rd32(RD_MODE) & 0x30;
    wr32(RD_SECTOR_WORDS, size == 0 ? 512 : size == 0x20 ? 585 : 582);
    wr32(RD_MODE, rd32(RD_MODE) | 0x20);
    wr32(RD_BUF, buf);
    wr32(RD_COUNT, n);
    wr32(RD_OLD_SYNC_CB, CALL1(CD_SYNC_CALLBACK, 0));
    wr32(RD_OLD_READY_CB, CALL1(CD_READY_CALLBACK, 0));
    wr32(RD_START_VS, vsync_count());
    if (CALL0(CD_STATUS_FN) & 0xE0) CALL3(CD_CONTROL_B, CdlPause, 0, 0);   /* lecteur en marche : pause d'abord */
    return (s32)CALL1(CD_READ_RETRY, 0) > 0;
}

/* ================================================================ file des lectures du jeu */

static u32 cdq_entry(void) { return CDQ + 32 * rd32(CDQ_CUR_SLOT); }
static u32 cdq_count(void) {
    u32 n = 0;
    for (int i = 0; i < CDQ_N; i++) if (rd32(CDQ + 32 * i + CDQ_FLAGS)) n++;
    return n;
}

/* 0x80014110 : fonction « secteur prêt » de la file : vérifie le numéro du secteur (sinon relit depuis le bon), copie
 * ses données à la suite, et à la fin du fichier libère l'entrée et met le lecteur en pause ; une erreur relance le
 * fichier. Le cadre (2088 octets) est sur la pile : position en SP + 16, en-tête du secteur en SP + 24 */
static void cdq_ready_callback(u32 intr) {
    CALL1(CD_READY_CALLBACK, 0);
    wr32(CD_CB_COUNT, rd32(CD_CB_COUNT) + 1);
    intr &= 0xff;
    if (intr == CdlDiskError) {
        wr32(CD_ERR_COUNT, rd32(CD_ERR_COUNT) + 1);
        CALL1(CDQ_START_READ, rd32(CDQ_CUR_SLOT));
        return;
    }
    if (intr != CdlDataReady) return;
    u32 loc = SP + 16, hdr = SP + 24;
    CALL2(CD_GET_SECTOR, hdr, 3);
    u32 pos = CALL1(CD_POS_TO_INT, hdr);
    u32 e = cdq_entry();
    u32 want = rd32(e + CDQ_SECTOR);
    if (pos != want) {
        CALL2(CD_INT_TO_POS, want, loc);
        CALL1(CD_READY_CALLBACK, CDQ_READY_CB);
        CALL3(CD_CONTROL, CdlReadN, loc, 0);
        wr32(CD_RETRY_COUNT, rd32(CD_RETRY_COUNT) + 1);
        return;
    }
    u32 n = rd32(e + CDQ_LEFT);
    if (n > 2048) n = 2048;
    u32 words = (n + 3) >> 2;
    CALL2(CD_GET_SECTOR, rd32(e + CDQ_CUR), words);
    e = cdq_entry();
    wr32(e + CDQ_CUR, rd32(e + CDQ_CUR) + 4 * words);
    s32 left = (s32)(rd32(e + CDQ_LEFT) - n);
    wr32(e + CDQ_LEFT, (u32)left);
    if (left > 0) {
        CALL1(CD_READY_CALLBACK, CDQ_READY_CB);
        e = cdq_entry();
        u32 s = rd32(e + CDQ_SECTOR) + 1;
        wr32(e + CDQ_SECTOR, s);
        wr32(CD_SECTOR, s);
        wr32(CD_READ_VSYNC, vsync_count());
    } else {
        wr32(e + CDQ_FLAGS, rd32(e + CDQ_FLAGS) & 0xFFFE);
        CALL3(CD_CONTROL, CdlPause, 0, 0);
        wr32(CD_SECTOR, 0);
    }
}

/* entrée en cours lue : son image envoyée en mémoire vidéo (fn), son bloc rendu au tas s'il lui appartient, libérée */
static void cdq_upload(u32 fn) {
    CALL1(fn, rd32(cdq_entry() + CDQ_DEST));
    CALL1(DRAW_SYNC, 0);
    if (rd32(cdq_entry() + CDQ_FLAGS) & CDQ_F_OWNED) CALL1(FREE, rd32(cdq_entry() + CDQ_DEST));
    wr32(cdq_entry() + CDQ_FLAGS, 0);
}

/* 0x80013CE0 : avance la file des lectures (à chaque image) : lecture en cours relancée après 180 images sans
 * secteur ; sinon, fin de l'entrée lue (images envoyées) et lecture de la suivante (bloc pris dans le tas si elle
 * n'a pas de destination ; sa destination écrite où elle le demande). Renvoie le nombre d'entrées occupées, 0 si la
 * file est vide, -2 si le tas est plein */
static u32 cdq_update(void) {
    u32 flags = rd32(cdq_entry() + CDQ_FLAGS);
    if (flags & CDQ_F_BUSY) {
        s32 dt = (s32)(vsync_count() - rd32(CD_READ_VSYNC));
        if (rd32(CD_SECTOR) != 0 && dt > 180) CALL1(CDQ_START_READ, rd32(CDQ_CUR_SLOT));
        return cdq_count();
    }
    if (flags & CDQ_F_TIM) cdq_upload(TIM_UPLOAD);
    if (rd32(cdq_entry() + CDQ_FLAGS) & CDQ_F_IMAGE) cdq_upload(IMAGE_LOAD);
    s32 next = ((s32)rd32(CDQ_CUR_SLOT) + 1) % CDQ_N;
    u32 e = CDQ + 32 * next;
    if (rd32(e + CDQ_FLAGS) == 0) return 0;
    u32 dest = rd32(e + CDQ_DEST);
    wr32(CDQ_CUR_SLOT, (u32)next);
    if (dest == 0) {
        u32 size = rd32(FILE_TABLE + 8 * rd32(e + CDQ_FILE) + 4);
        u32 p = (rd32(e + CDQ_FLAGS) & CDQ_F_HIGH) ? CALL1(MALLOC_HIGH, size) : CALL1(MALLOC, size);
        e = cdq_entry();
        wr32(e + CDQ_CUR, p);
        wr32(e + CDQ_DEST, p);
        if (rd32(e + CDQ_DEST) == 0) return (u32)-2;
    }
    e = cdq_entry();
    u32 arg = rd32(e + CDQ_ARG);
    if (arg) wr32(arg, rd32(e + CDQ_DEST));
    CALL1(CDQ_START_READ, rd32(CDQ_CUR_SLOT));
    return cdq_count();
}

/* ================================================================ adaptateurs (cadre de pile d'origine) */
static void CD_sync_(void)            { SP -= 56; V0 = CD_sync(A0, A1); SP += 56; }
static void CD_cachefile_(void)       { SP -= 64; V0 = CD_cachefile(A0); SP += 64; }
static void CdSearchFile_(void)       { SP -= 72; V0 = CdSearchFile(A0, A1); SP += 72; }
static void cd_read_retry_(void)      { SP -= 40; V0 = cd_read_retry(A0); SP += 40; }
static void CdRead_(void)             { SP -= 24; V0 = CdRead(A0, A1, A2); SP += 24; }
static void cdq_ready_callback_(void) { SP -= 2088; cdq_ready_callback(A0); SP += 2088; }
static void cdq_update_(void)         { SP -= 24; V0 = cdq_update(); SP += 24; }

const GameFn game_main_j[] = {
    { 0x80013CE0, 210, 0xB342DD95, cdq_update_,          "cdq_update",          OUT_V0, 255 },
    { 0x80014110, 148, 0x5D3D0EA9, cdq_ready_callback_,  "cdq_ready_callback",  0, 301 },
    { 0x800416B4, 160, 0x9AEC9451, CD_sync_,             "CD_sync",             OUT_V0, 155 },
    { 0x80042814, 179, 0xFA3CDF82, CdSearchFile_,        "CdSearchFile",        OUT_V0, 1586 },
    { 0x80042E88, 171, 0x15BB0711, CD_cachefile_,        "CD_cachefile",        OUT_V0, 25 },
    { 0x800433E8, 115, 0x2F776835, cd_read_retry_,       "cd_read_retry",       OUT_V0, 455 },
    { 0x80043604,  56, 0xF2DFF8B5, CdRead_,              "CdRead",              OUT_V0, 545 },
    { 0 } };
