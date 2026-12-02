/* Bibliothèques de Sony liées dans l'exe (programme main) : lecteur de CD (libcd : registres du lecteur, conversion
 * des positions, répertoire du disque, flux continu « St* »), carte mémoire (libcard), DMA, et les petites fonctions
 * de la libc qui ne font que sauter dans le BIOS (table A0 ou B0). Les noms viennent des messages de débogage de la
 * libcd (« CD_init: », « CdRead: retry... »…) ou de la bibliothèque de Sony correspondante. */
#include "../game.h"

/* ---------------------------------------------------------------- variables de la libcd (exe) */
#define CD_REG0       0x80050448u   /* pointeur vers 0x1F801800 : index et état du lecteur */
#define CD_REG1       0x8005044Cu   /* pointeur vers 0x1F801801 : commande / réponse */
#define CD_REG2       0x80050450u   /* pointeur vers 0x1F801802 : paramètres / masque d'interruption */
#define CD_REG3       0x80050454u   /* pointeur vers 0x1F801803 : demande / interruption en attente */
#define CD_COM_DELAY  0x80050458u   /* pointeur vers 0x1F801020 (COM_DELAY) */
#define CD_SPU_BASE   0x8005045Cu   /* pointeur vers 0x1F801C00 (SPU) */
#define CD_DELAY      0x8005047Cu   /* pointeur vers 0x1F801018 (délai du bus du lecteur) */
#define CD_DPCR       0x80050480u   /* pointeur vers 0x1F8010F0 (DPCR : canaux DMA en service) */
#define CD_DMA_MADR   0x80050484u   /* pointeur vers 0x1F8010B0 (DMA 3 : adresse) */
#define CD_DMA_BCR    0x80050488u   /* pointeur vers 0x1F8010B4 (DMA 3 : taille) */
#define CD_DMA_CHCR   0x8005048Cu   /* pointeur vers 0x1F8010B8 (DMA 3 : contrôle) */
#define CD_SYNC_CB    0x80050184u   /* fonction appelée à la fin d'une commande (CdSyncCallback) */
#define CD_READY_CB   0x80050188u   /* fonction appelée quand un secteur est prêt (CdReadyCallback) */
#define CD_DEBUG      0x80050190u   /* s32 : niveau des messages de la libcd */
#define CD_STATUS     0x80050194u   /* u32 : dernier octet d'état du lecteur (CdStatus) */
#define CD_STATUS2    0x80050198u   /* u32 : second octet de la dernière réponse */
#define CD_MEDIA_CNT  0x8005019Cu   /* s32 : compteur d'ouvertures du capot (changement de disque) */
#define CD_LAST_COM   0x800501A5u   /* u8 : dernière commande envoyée */
#define CD_COM_NAMES  0x800501A8u   /* table des noms des commandes (pointeurs de chaînes) */
#define CD_INTR_NAMES 0x80050228u   /* table des noms des états (pointeurs de chaînes) */
#define CD_COM_ACK2   0x80050248u   /* u32 par commande : non nul si la commande attend une seconde réponse */
#define CD_COM_STAT   0x80050348u   /* u32 par commande : non nul si la réponse d'acquittement donne l'état */
#define CD_SYNC_STATE 0x80050460u   /* u8 : état de la commande en cours (2 fini, 3 acquittée, 5 erreur) */
#define CD_READY_ST   0x80050461u   /* u8 : état de la lecture (1 secteur prêt, 4 fin des données, 5 erreur) */
#define CD_DATAEND_ST 0x80050462u   /* u8 : fin des données vue */
#define CD_SYNC_RES   0x80054FD0u   /* 8 octets : dernière réponse d'une commande */
#define CD_READY_RES  0x80054FD8u   /* 8 octets : dernière réponse « secteur prêt » */
#define CD_END_RES    0x80054FE0u   /* 8 octets : dernière réponse « fin des données » */
#define CD_DIRS       0x800555F8u   /* 128 répertoires du disque de 44 octets : u32 numéro, u32 parent, u32 position, nom */
#define CD_READ_CB    0x80050498u   /* fonction appelée à la fin d'une lecture (CdReadCallback) */

/* ---------------------------------------------------------------- flux continu (St*) de la libcd */
#define ST_RING       0x8005AE90u   /* adresse de l'anneau : en-têtes de 32 octets, puis les secteurs de 2016 octets */
#define ST_RING_SIZE  0x8005AEA0u   /* nombre de secteurs de l'anneau */
#define ST_READ_IDX   0x8005AB04u   /* prochain secteur à rendre (StGetNext) */
#define ST_WRITE_IDX  0x8005AAFCu   /* secteur en cours de réception */
#define ST_NEXT_IDX   0x8005AAF4u   /* secteur suivant à recevoir */
#define ST_DMA_BUSY   0x80059180u   /* transfert d'un secteur en cours */
#define ST_FUNC1      0x80058E10u   /* fonction appelée à la réception de chaque secteur (StSetStream) */
#define ST_FUNC2      0x80058E18u   /* seconde fonction de StSetStream */
#define ST_MODE       0x80058390u   /* mode de StSetStream (bit 0) */
#define ST_MASK       0x8005AE88u   /* StSetMask : masque */
#define ST_START      0x80058E94u   /* StSetMask : première image */
#define ST_END        0x8005AE80u   /* StSetMask : dernière image (non nul : l'en-tête de fin est effacé) */
#define ST_HDR_COPY   0x800573F8u   /* copie de deux mots de l'en-tête du secteur reçu */

/* ---------------------------------------------------------------- fonctions appelées */
#define VSYNC          0x8003BE30u
#define DMA_CALLBACK   0x8003C074u   /* DMACallback(canal, fonction) */
#define ENTER_CRITICAL 0x8003CBFCu   /* EnterCriticalSection */
#define EXIT_CRITICAL  0x8003CC0Cu   /* ExitCriticalSection */
#define FLUSH_CACHE    0x8003CB2Cu
#define CHANGE_CLEAR_PAD 0x8003CC9Cu
#define CD_READY_CALLBACK 0x80040B64u
#define CD_DATA_CALLBACK  0x80040F64u
#define CD_VOL         0x8004201Cu
#define CD_GETSECTOR   0x80042620u
#define CD_GETINTR     0x8004112Cu
#define ST_SET_MASK    0x80043C64u
#define ST_CLEAR_STATUS 0x80043B64u
#define ST_CD_INTERRUPT 0x80043C84u
#define INIT_CARD2     0x80044918u
#define START_CARD2    0x80044928u
#define PATCH_CARD     0x800449A0u
#define PATCH_CARD2    0x80044A58u
#define PUTS           0x80044C88u
#define STRCMP         0x80044CC0u
#define STRNCMP        0x80044CD0u
#define PRINTF         0x80044D50u

#define S_DMA_ERROR    0x80012040u   /* "DMA STATUS ERROR %x\n" */
#define S_DISK_ERROR   0x80011D28u   /* "DiskError: " */
#define S_DISK_ERR_COM 0x80011D34u   /* "com=%s,code=(%02x:%02x)\n" */
#define S_UNKNOWN_INTR 0x80011D50u   /* "CDROM: unknown intr" */
#define S_INTR_NUM     0x80011D64u   /* "(%d)\n" */

static void cd_reg_w(u32 reg, u8 v) { wr8(rd32(reg), v); }
static u8 cd_reg_r(u32 reg) { return rd8(rd32(reg)); }

/* ================================================================ libcd : registres du lecteur */

/* 0x8004201C : règle le mélange du son du CD vers le SPU (vol : 4 octets, gauche->gauche, gauche->droite,
 * droite->droite, droite->gauche) puis l'applique */
static u32 CD_vol(u32 vol) {
    cd_reg_w(CD_REG0, 2); cd_reg_w(CD_REG2, rd8(vol)); cd_reg_w(CD_REG3, rd8(vol + 1));
    cd_reg_w(CD_REG0, 3); cd_reg_w(CD_REG1, rd8(vol + 2)); cd_reg_w(CD_REG2, rd8(vol + 3));
    cd_reg_w(CD_REG3, 0x20);
    return 0;
}

/* 0x80040F24 */
static u32 CdMix(u32 vol) { CALL1(CD_VOL, vol); return 1; }

/* 0x800420A4 : acquitte toutes les interruptions en attente du lecteur et remet les états à zéro */
static void CD_flush(void) {
    cd_reg_w(CD_REG0, 1);
    while (cd_reg_r(CD_REG3) & 7) { cd_reg_w(CD_REG0, 1); cd_reg_w(CD_REG3, 7); cd_reg_w(CD_REG2, 7); }
    wr8(CD_DATAEND_ST, 0);
    wr8(CD_READY_ST, rd8(CD_DATAEND_ST));
    wr8(CD_SYNC_STATE, 2);
    cd_reg_w(CD_REG0, 0);
    cd_reg_w(CD_REG3, 0);
    wr32(rd32(CD_COM_DELAY), 0x1325);
}

/* 0x80042184 : volumes du SPU pour le son du CD (le volume général est mis au maximum s'il est nul), puis mélange
 * gauche->gauche et droite->droite à 0x80 */
static u32 CD_initvol(void) {
    u32 spu = rd32(CD_SPU_BASE);
    if (rd16(spu + 0x1B8) == 0 && rd16(spu + 0x1BA) == 0) {   /* volume général courant nul */
        wr16(spu + 0x180, 0x3FFF); wr16(spu + 0x182, 0x3FFF);
    }
    wr16(spu + 0x1B0, 0x3FFF); wr16(spu + 0x1B2, 0x3FFF);     /* volume du CD */
    wr16(spu + 0x1AA, 0xC001);                                /* SPU en marche, entrée du CD active */
    cd_reg_w(CD_REG0, 2); cd_reg_w(CD_REG2, 0x80); cd_reg_w(CD_REG3, 0);
    cd_reg_w(CD_REG0, 3); cd_reg_w(CD_REG1, 0x80); cd_reg_w(CD_REG2, 0);
    cd_reg_w(CD_REG3, 0x20);
    return 0;
}

/* 0x80042620 : copie les données du secteur reçu en RAM par le DMA 3 (size mots) ; attend la fin du transfert */
static u32 CD_getsector(u32 madr, u32 size) {
    cd_reg_w(CD_REG0, 0);
    cd_reg_w(CD_REG3, 0x80);                       /* demande des données */
    wr32(rd32(CD_DELAY), 0x20943);
    wr32(rd32(CD_COM_DELAY), 0x1323);
    u32 dpcr = rd32(CD_DPCR);
    wr32(dpcr, rd32(dpcr) | 0x8000);               /* DMA 3 en service */
    wr32(rd32(CD_DMA_MADR), madr);
    wr32(rd32(CD_DMA_BCR), size | 0x10000);
    while (!(cd_reg_r(CD_REG0) & 0x40)) { }        /* données prêtes dans le tampon du lecteur */
    wr32(rd32(CD_DMA_CHCR), 0x11000000);
    u32 chcr = rd32(CD_DMA_CHCR);
    while (rd32(chcr) & 0x01000000) { }
    wr32(rd32(CD_COM_DELAY), 0x1325);
    return 0;
}

/* 0x80040F44 : 1 si la copie a réussi */
static u32 CdGetSector(u32 madr, u32 size) { return CALL2(CD_GETSECTOR, madr, size) == 0; }

/* 0x80040F64 : fonction appelée à la fin de chaque copie d'un secteur (DMA 3) */
static u32 CdDataCallback(u32 func) { return CALL2(DMA_CALLBACK, 3, func); }

/* 0x8004112C : lit l'interruption du lecteur et sa réponse, l'acquitte, met à jour les états ; renvoie les
 * événements : 2 = une commande est finie (CD_SYNC_STATE), 4 = la lecture a avancé (CD_READY_ST), 0 = rien */
static void cd_copy8(u32 dst, const u8 *src) { for (int i = 0; i < 8; i++) wr8(dst + i, src[i]); }
static u32 CD_getintr(void) {
    u8 res[8];
    cd_reg_w(CD_REG0, 1);
    u8 intr = cd_reg_r(CD_REG3) & 7;
    if (intr == 0) return 0;
    while ((cd_reg_r(CD_REG3) & 7) != intr) intr = cd_reg_r(CD_REG3) & 7;   /* deux lectures égales */
    int n = 0;
    while (n < 8 && (cd_reg_r(CD_REG0) & 0x20)) res[n++] = cd_reg_r(CD_REG1);   /* réponse */
    for (int i = n; i < 8; i++) res[i] = 0;
    cd_reg_w(CD_REG0, 1); cd_reg_w(CD_REG3, 7); cd_reg_w(CD_REG2, 7);         /* acquittement */

    u32 err = 0;
    if (intr != 3 || rd32(CD_COM_STAT + 4 * rd8(CD_LAST_COM))) {             /* la réponse commence par l'état */
        if (!(rd32(CD_STATUS) & 0x10) && (res[0] & 0x10)) wr32(CD_MEDIA_CNT, rd32(CD_MEDIA_CNT) + 1);   /* capot ouvert */
        err = res[0] & 0x1d;
        wr32(CD_STATUS, res[0]);
        wr32(CD_STATUS2, res[1]);
    }
    if (intr == 5 && rds32(CD_DEBUG) > 0) {
        CALL1(PRINTF, S_DISK_ERROR);
        if (rds32(CD_DEBUG) > 0)
            CALL4(PRINTF, S_DISK_ERR_COM, rd32(CD_COM_NAMES + 4 * rd8(CD_LAST_COM)), rd32(CD_STATUS), rd32(CD_STATUS2));
    }
    switch (intr) {
    case 3:                                        /* acquittement */
        if (err) { wr8(CD_SYNC_STATE, 5); cd_copy8(CD_SYNC_RES, res); return 2; }
        if (rd32(CD_COM_ACK2 + 4 * rd8(CD_LAST_COM))) { wr8(CD_SYNC_STATE, 3); cd_copy8(CD_SYNC_RES, res); return 1; }
        wr8(CD_SYNC_STATE, 2); cd_copy8(CD_SYNC_RES, res); return 2;
    case 2:                                        /* commande terminée */
        wr8(CD_SYNC_STATE, err ? 5 : 2); cd_copy8(CD_SYNC_RES, res); return 2;
    case 1:                                        /* secteur prêt */
        if (n == 1) err = 0;
        wr8(CD_READY_ST, err ? 5 : 1); cd_copy8(CD_READY_RES, res);
        cd_reg_w(CD_REG0, 0); cd_reg_w(CD_REG3, 0);
        return 4;
    case 4:                                        /* fin des données */
        wr8(CD_DATAEND_ST, 4); wr8(CD_READY_ST, rd8(CD_DATAEND_ST));
        cd_copy8(CD_END_RES, res); cd_copy8(CD_READY_RES, res);
        return 4;
    case 5:                                        /* erreur du disque */
        wr8(CD_READY_ST, 5); wr8(CD_SYNC_STATE, rd8(CD_READY_ST));
        cd_copy8(CD_SYNC_RES, res); cd_copy8(CD_READY_RES, res);
        return 6;
    default:
        CALL1(PUTS, S_UNKNOWN_INTR);
        CALL2(PRINTF, S_INTR_NUM, intr);
        return 0;
    }
}

/* traite les interruptions en attente du lecteur et appelle les fonctions de l'utilisateur (secteur prêt, commande
 * finie) avec l'état et la réponse ; l'index des registres du lecteur est rendu tel quel */
static void cd_poll_intr(void) {
    u8 index = cd_reg_r(CD_REG0) & 3;
    u32 ev;
    while ((ev = CALL0(CD_GETINTR)) != 0) {
        if ((ev & 4) && rd32(CD_READY_CB)) CALL2(rd32(CD_READY_CB), rd8(CD_READY_ST), CD_READY_RES);
        if ((ev & 2) && rd32(CD_SYNC_CB)) CALL2(rd32(CD_SYNC_CB), rd8(CD_SYNC_STATE), CD_SYNC_RES);
    }
    cd_reg_w(CD_REG0, index);
}

/* 0x80042730 : gestionnaire de l'interruption du lecteur */
static void CD_intr_handler(void) { cd_poll_intr(); }

/* attente d'un état du lecteur (CD_sync, CD_ready, CD_cw) : délai de 960 VBlank (ou 0x3C0000 tours) */
#define CD_TIMEOUT_VS   0x80054FE8u   /* VSync limite */
#define CD_TIMEOUT_CNT  0x80054FECu   /* tours d'attente */
#define CD_TIMEOUT_NAME 0x80054FF0u   /* nom de la fonction qui attend (message) */
#define CHECK_CALLBACK  0x8003C168u   /* 1 si on est dans une fonction appelée par une interruption */
#define S_CD_TIMEOUT    0x80011CFCu   /* "CD timeout: " */
#define S_CD_TIMEOUT2   0x80011D0Cu   /* "%s:(%s) Sync=%s, Ready=%s
" */
#define S_CD_READY      0x80011D8Cu   /* "CD_ready" */
#define CD_FLUSH        0x800420A4u
static void cd_timeout_start(u32 name) {
    wr32(CD_TIMEOUT_VS, CALL1(VSYNC, (u32)-1) + 960);
    wr32(CD_TIMEOUT_CNT, 0);
    wr32(CD_TIMEOUT_NAME, name);
}
/* 1 (après le message et la remise à zéro du lecteur) si le délai est passé ; le cadre de l'appelant est déjà sur la
 * pile (5e argument du message en SP + 16) */
static int cd_timeout(void) {
    if (!(rds32(CD_TIMEOUT_VS) < (s32)CALL1(VSYNC, (u32)-1))) {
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
static void cd_copy_res(u32 dst, u32 src) { for (int i = 0; i < 8; i++) wr8(dst + i, rd8(src + i)); }

/* (0x800416B4 CD_sync, même forme, attend la fin d'une commande : pas réécrite, elle attend une interruption) */

/* 0x80041934 : attend un secteur prêt ou la fin des données (mode 1 : sans attendre) ; renvoie l'état (1 prêt,
 * 4 fin, 5 erreur), 0 si rien, -1 si le délai est passé */
static u32 CD_ready(u32 mode, u32 result) {
    cd_timeout_start(S_CD_READY);
    for (;;) {
        if (cd_timeout()) return (u32)-1;
        if (CALL0(CHECK_CALLBACK)) cd_poll_intr();
        u8 st = rd8(CD_DATAEND_ST);
        if (st) {
            wr8(CD_DATAEND_ST, 0);
            if (result) cd_copy_res(result, CD_END_RES);
            return st;
        }
        st = rd8(CD_READY_ST);
        if (st) {
            wr8(CD_READY_ST, 0);
            if (result) cd_copy_res(result, CD_READY_RES);
            return st;
        }
        if (mode) return 0;
    }
}

/* ================================================================ libcd : positions sur le disque */

static u8 to_bcd(s32 x) { return (u8)((x / 10) * 16 + x % 10); }
static s32 from_bcd(u8 x) { return (x >> 4) * 10 + (x & 15); }

/* 0x80040FA8 : numéro de secteur -> minute, seconde, secteur en BCD (75 secteurs par seconde, 2 s d'amorce) */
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

/* 0x800410AC : l'inverse */
static u32 CdPosToInt(u32 p) {
    return (u32)((from_bcd(rd8(p)) * 60 + from_bcd(rd8(p + 1))) * 75 + from_bcd(rd8(p + 2)) - 150);
}

/* ================================================================ libcd : répertoire du disque */

/* 0x80042AE0 : 1 si les deux noms de fichier sont égaux (12 caractères au plus) */
static u32 cd_namecmp(u32 a, u32 b) { return CALL3(STRNCMP, a, b, 12) == 0; }

/* 0x80042DE0 : cherche le répertoire « name » dans le répertoire parent ; renvoie son numéro, ou -1 */
static u32 CD_searchdir(u32 parent, u32 name) {
    for (int i = 0; i < 128; i++) {
        u32 d = CD_DIRS + 44 * i;
        if (rd32(d + 4) == 0) break;
        if (rd32(d + 4) == parent && CALL2(STRCMP, name, d + 12) == 0) return i + 1;
    }
    return (u32)-1;
}

/* 0x800431A0 : copie de n octets */
static void cd_memcpy(u32 dst, u32 src, u32 n) {
    while (n--) wr8(dst++, rd8(src++));
}

/* 0x800437B0 : fonction appelée à la fin d'une lecture ; renvoie l'ancienne */
static u32 CdReadCallback(u32 func) {
    u32 old = rd32(CD_READ_CB);
    wr32(CD_READ_CB, func);
    return old;
}

/* ================================================================ libcd : flux continu (St*) */

static u32 st_entry(u32 i) { return rd32(ST_RING) + i * 32; }

/* 0x8004385C : fonction « secteur prêt » du flux continu */
static void st_ready_callback(void) { CALL0(ST_CD_INTERRUPT); }

/* 0x80043934 : fin de la copie d'un secteur du flux : le marque prêt, garde deux mots de son en-tête, passe au
 * suivant et appelle la fonction de l'utilisateur */
static void st_data_callback(void) {
    u32 e = st_entry(rd32(ST_WRITE_IDX));
    wr16(e, 2);
    wr32(ST_HDR_COPY, rd8(e + 28) | (u32)rd8(e + 29) << 8 | (u32)rd8(e + 30) << 16 | (u32)rd8(e + 31) << 24);
    wr32(ST_HDR_COPY + 4, rd32(e + 8));
    wr32(ST_WRITE_IDX, rd32(ST_NEXT_IDX));
    u32 f = rd32(ST_FUNC1);
    if (f) CALL0(f);
    wr32(ST_DMA_BUSY, 0);
}

/* 0x80043A24 : StSetStream(mode, début, fin, fonction1, fonction2) */
static void StSetStream(u32 mode, u32 start, u32 end, u32 func1, u32 func2) {
    CALL3(ST_SET_MASK, 1, start, end);
    wr32(0x8005AE74, 0);
    wr32(ST_FUNC1, func1);
    wr32(ST_MODE, mode & 1);
    wr32(0x80059048, 0);
    wr32(0x80058E90, 0);
    wr16(0x8005838C, 0);
    wr32(0x80058368, 0);
    wr32(ST_FUNC2, func2);
}

/* 0x80043AAC : rend à l'anneau les secteurs de la donnée lue à l'adresse base ; 1 si ce n'était pas une donnée
 * rendue par StGetNext */
static u32 StFreeRing(u32 base) {
    s32 off = (s32)(base - st_entry(rd32(ST_RING_SIZE)));
    s32 idx = (off >> 2) / 504;                    /* secteurs de 2016 octets */
    u32 e = st_entry((u32)idx);
    if (rds16(e) != 4) return 1;
    s32 n = rds16(e + 6), i;
    for (i = 0; i < n; i++) wr16(st_entry((u32)(idx + i)), 0);
    wr32(ST_READ_IDX, (u32)(idx + i));
    return 0;
}

/* 0x80043B64 : efface l'état de n secteurs de l'anneau à partir de start */
static void st_clear_status(u32 start, u32 n) {
    for (u32 i = 0; i < n; i++) wr32(st_entry(start + i), 0);
}

/* 0x80043BA0 : prochaine donnée reçue : *addr = ses secteurs, *header = son en-tête ; 1 s'il n'y en a pas encore */
static u32 StGetNext(u32 addr, u32 header) {
    u32 e = st_entry(rd32(ST_READ_IDX));
    if (rd16(e) == 1) {                            /* fin de l'anneau : on repart au début */
        wr32(ST_READ_IDX, 0);
        if (rd32(ST_END)) wr16(e, 0);
        e = st_entry(rd32(ST_READ_IDX));
    }
    if (rd16(e) != 2) return 1;
    wr16(e, 4);                                    /* rendue à l'utilisateur */
    wr32(addr, st_entry(rd32(ST_RING_SIZE)) + rd32(ST_READ_IDX) * 2016);
    wr32(header, e);
    return 0;
}

/* 0x80043C64 */
static void StSetMask(u32 mask, u32 start, u32 end) {
    wr32(ST_MASK, mask); wr32(ST_START, start); wr32(ST_END, end);
}

/* 0x8004387C : vide l'anneau */
static void StClearRing(void) {
    u32 n = rd32(ST_RING_SIZE);
    wr32(ST_READ_IDX, 0); wr32(ST_WRITE_IDX, 0); wr32(ST_NEXT_IDX, 0); wr32(ST_DMA_BUSY, 0);
    CALL2(ST_CLEAR_STATUS, 0, n);
    wr32(0x80058E48, 0);
    wr16(0x8005838C, 0);
    wr32(0x80058368, 0);
}

/* 0x800438DC : arrête le flux : retire les fonctions de la libcd et coupe les demandes au lecteur */
static void StUnSetRing(void) {
    CALL0(ENTER_CRITICAL);
    CALL1(CD_DATA_CALLBACK, 0);
    CALL1(CD_READY_CALLBACK, 0);
    wr8(rd32(0x800504D8), 0);                      /* 0x1F801800 */
    wr8(rd32(0x800504E4), 0);                      /* 0x1F801803 */
    CALL0(EXIT_CRITICAL);
}

/* ================================================================ DMA */

/* 0x80044628 : lance un transfert DMA sur le canal ch (adresse, nombre de blocs, taille d'un bloc, mot de contrôle,
 * interruption de fin si irq = 1) après avoir attendu la fin du précédent ; attend que le lecteur de CD ait des
 * données ; renvoie le registre de contrôle relu */
#define DMA_BUSY 0x01000000u
static u32 dma_start(u32 ch, u32 madr, u32 count, u32 blk, u32 chcr, u8 irq) {
    u32 ctrl = 0x1F801088u + ch * 16;
    if (rd32(ctrl) & DMA_BUSY) {
        for (u32 i = 0;; ) {
            if (i == 0x10000) { CALL2(PRINTF, S_DMA_ERROR, rd32(ctrl)); break; }
            i++;
            if (!(rd32(ctrl) & DMA_BUSY)) break;
        }
    }
    u32 dicr = rd32(0x80050564), dpcr = rd32(0x80050560);       /* 0x1F8010F4, 0x1F8010F0 */
    u8 bit = (u8)(1u << (ch & 31));
    if (irq == 1) wr8(dicr + 2, rd8(dicr + 2) | bit);
    else wr8(dicr + 2, rd8(dicr + 2) & (u8)~bit);
    (void)rd32(dicr);
    wr32(dpcr, rd32(dpcr) | 1u << ((ch * 4 + 3) & 31));
    wr32(0x1F801080u + ch * 16, madr);
    wr32(0x1F801084u + ch * 16, count << 16 | blk);
    u32 cd = rd32(0x80050548);                                    /* 0x1F801800 */
    while (!(rd8(cd) & 0x40)) { }
    wr32(ctrl, chcr);
    return rd32(ctrl);
}

/* ================================================================ libc : memmove */

/* 0x800455CC : copie qui supporte le recouvrement ; renvoie dst, ou dst + n quand la copie va vers l'avant */
static u32 memmove_(u32 dst, u32 src, s32 n) {
    if (dst >= src) {
        for (s32 i = n - 1; i >= 0; i--) wr8(dst + i, rd8(src + i));
        return dst;
    }
    for (s32 i = 0; i < n; i++) wr8(dst++, rd8(src++));
    return dst;
}


/* ================================================================ libcard : carte mémoire */

#define CARD_SAVE_RA   0x800505ECu   /* adresse de retour gardée pendant les appels au BIOS */
#define CARD_PATCH_END 0x800505F0u   /* fin du code ajouté au gestionnaire de la carte (C0) */
#define CARD_PATCH1    0x80044948u   /* 5 mots de code de l'exe copiés dans le noyau */
#define CARD_PATCH2    0x80044A28u   /* 5 mots de code de l'exe échangés avec ceux du noyau */

/* saut dans une fonction du BIOS par sa table (0xA0, 0xB0 ou 0xC0) : t1 = numéro de la fonction ; les arguments
 * restent dans A0..A3 ; le BIOS revient directement à l'appelant (ra) */
static u32 bios(u32 table, u32 n) { T2 = table; T1 = n; return game_call_ra(RA, table, 0, 0, 0, 0, 0); }
/* appel d'une fonction du BIOS (jalr) depuis l'adresse ret - 8 */
static u32 bios_call(u32 ret, u32 table, u32 n) { T2 = table; T1 = n; return game_call_ra(ret, table, 0, 0, 0, 0, 0); }

/* 0x800449A0 : ajoute 5 instructions au gestionnaire de la carte mémoire du noyau (table C0, fonction 6), à
 * l'adresse que le noyau compose avec un lui/ori de ce gestionnaire, + 40 octets */
static void _patch_card(void) {
    wr32(CARD_SAVE_RA, RA);
    CALLR0(0x800449B0, ENTER_CRITICAL);
    u32 handler = rd32(bios_call(0x800449BC, 0xB0, 0x56) + 24);    /* GetC0Table */
    u32 dst = ((rd32(handler + 0x70) & 0xffff) << 16) + (rd32(handler + 0x74) & 0xffff) + 40;
    for (u32 src = CARD_PATCH1; src != CARD_PATCH1 + 20; src += 4, dst += 4) wr32(dst, rd32(src));
    wr32(CARD_PATCH_END, dst);
    CALLR0(0x80044A14, FLUSH_CACHE);
}

/* 0x80044A58 : échange 5 mots du noyau (table B0, fonction 0x5B, + 2504 octets) avec 5 mots de l'exe */
static void _patch_card2(void) {
    wr32(CARD_SAVE_RA, RA);
    CALLR0(0x80044A68, ENTER_CRITICAL);
    u32 k = rd32(bios_call(0x80044A74, 0xB0, 0x57) + 364) + 2504;   /* GetB0Table */
    for (u32 src = CARD_PATCH2; src != CARD_PATCH2 + 20; src += 4, k += 4) {
        u32 old = rd32(k), mine = rd32(src);
        wr32(src, old);
        wr32(k, mine);
    }
    CALLR0(0x80044AB0, FLUSH_CACHE);
}

/* 0x8004485C : prépare la carte mémoire (val : partage avec les manettes) */
static void InitCARD(u32 val) {
    CALLR1(0x80044874, CHANGE_CLEAR_PAD, 0);
    CALLR0(0x8004487C, ENTER_CRITICAL);
    CALLR1(0x80044884, INIT_CARD2, val);
    CALLR0(0x8004488C, PATCH_CARD);
    CALLR0(0x80044894, PATCH_CARD2);
    CALLR0(0x8004489C, EXIT_CRITICAL);
}

/* 0x800448B0 */
static void StartCARD(void) {
    CALLR0(0x800448C0, ENTER_CRITICAL);
    CALLR0(0x800448C8, START_CARD2);
    CALLR1(0x800448D0, CHANGE_CLEAR_PAD, 0);
    CALLR0(0x800448D8, EXIT_CRITICAL);
}

/* ================================================================ libc et libcard : sauts dans le BIOS */
static void _card_info_(void) { V0 = bios(0xA0, 0xAB); }
static void InitCARD2_(void)  { V0 = bios(0xB0, 0x4A); }
static void StartCARD2_(void) { V0 = bios(0xB0, 0x4B); }
static void puts_(void)       { V0 = bios(0xB0, 0x3F); }
static void strcat_(void)     { V0 = bios(0xA0, 0x15); }
static void strcmp_(void)     { V0 = bios(0xA0, 0x17); }
static void strncmp_(void)    { V0 = bios(0xA0, 0x18); }
static void strcpy_(void)     { V0 = bios(0xA0, 0x19); }
static void strlen_(void)     { V0 = bios(0xA0, 0x1B); }
static void bzero_(void)      { V0 = bios(0xA0, 0x28); }
static void memcpy_(void)     { V0 = bios(0xA0, 0x2A); }
static void memset_(void)     { V0 = bios(0xA0, 0x2B); }
static void rand_(void)       { V0 = bios(0xA0, 0x2F); }
static void srand_(void)      { V0 = bios(0xA0, 0x30); }

static void setjmp_(void)     { V0 = bios(0xA0, 0x13); }   /* 0x80044CA0 : le BIOS garde ra, sp, fp, s0..s7, gp */

/* ================================================================ adaptateurs */
static void CD_vol_(void)          { V0 = CD_vol(A0); }
static void CdMix_(void) { SP -= 24; V0 = CdMix(A0); SP += 24; }
static void CD_flush_(void)        { CD_flush(); }
static void CD_initvol_(void) { SP -= 8; V0 = CD_initvol(); SP += 8; }
static void CD_getsector_(void)    { V0 = CD_getsector(A0, A1); }
static void CdGetSector_(void) { SP -= 24; V0 = CdGetSector(A0, A1); SP += 24; }
static void CdDataCallback_(void) { SP -= 24; V0 = CdDataCallback(A0); SP += 24; }
static void CD_getintr_(void) { SP -= 48; V0 = CD_getintr(); SP += 48; }
static void CD_intr_handler_(void) { SP -= 40; CD_intr_handler(); SP += 40; }
static void CD_ready_(void)        { SP -= 64; V0 = CD_ready(A0, A1); SP += 64; }
static void CdIntToPos_(void)      { V0 = CdIntToPos((s32)A0, A1); }
static void CdPosToInt_(void)      { V0 = CdPosToInt(A0); }
static void cd_namecmp_(void) { SP -= 24; V0 = cd_namecmp(A0, A1); SP += 24; }
static void CD_searchdir_(void) { SP -= 40; V0 = CD_searchdir(A0, A1); SP += 40; }
static void cd_memcpy_(void) { SP -= 8; cd_memcpy(A0, A1, A2); SP += 8; }
static void CdReadCallback_(void)  { V0 = CdReadCallback(A0); }
static void st_ready_callback_(void) { SP -= 24; st_ready_callback(); SP += 24; }
static void st_data_callback_(void) { SP -= 24; st_data_callback(); SP += 24; }
static void StSetStream_(void)     { u32 f2 = game_arg(4); SP -= 32; StSetStream(A0, A1, A2, A3, f2); SP += 32; }
static void StFreeRing_(void) { SP -= 8; V0 = StFreeRing(A0); SP += 8; }
static void st_clear_status_(void) { SP -= 8; st_clear_status(A0, A1); SP += 8; }
static void StGetNext_(void)       { V0 = StGetNext(A0, A1); }
static void StSetMask_(void)       { StSetMask(A0, A1, A2); }
static void StClearRing_(void) { SP -= 24; StClearRing(); SP += 24; }
static void StUnSetRing_(void) { SP -= 24; StUnSetRing(); SP += 24; }
static void dma_start_(void)       { u32 c = game_arg(4), q = game_arg(5); SP -= 56; V0 = dma_start(A0, A1, A2, A3, c, (u8)q); SP += 56; }
static void memmove__(void)        { V0 = memmove_(A0, A1, (s32)A2); }
static void _patch_card_(void)     { _patch_card(); }
static void _patch_card2_(void)    { _patch_card2(); }
static void InitCARD_(void) { SP -= 24; InitCARD(A0); SP += 24; }
static void StartCARD_(void) { SP -= 24; StartCARD(); SP += 24; }

const GameFn game_main_f[] = {
    { 0x80040F24,   8, 0x3A52EF44, CdMix_,            "CdMix",            OUT_V0, 42 },
    { 0x80040F44,   8, 0x2AEF5E8B, CdGetSector_,      "CdGetSector",      OUT_V0, 66 },
    { 0x80040F64,   9, 0x415576AB, CdDataCallback_,   "CdDataCallback",   OUT_V0, 40 },
    /* 0x80040FA8 CdIntToPos (65 mots, CRC A5F632DC) : écrite plus haut mais pas dans la table, son premier appel
     * vérifié est déclaré « origine trop longue » (outil), elle ne serait donc jamais vérifiée */
    { 0x800410AC,  32, 0xD053DA84, CdPosToInt_,       "CdPosToInt",       OUT_V0, 32 },
    { 0x8004112C, 354, 0x79EC0742, CD_getintr_,       "CD_getintr",       OUT_V0, 66 },
    { 0x80041934, 179, 0x0C35B517, CD_ready_,         "CD_ready",         OUT_V0, 141 },
    { 0x8004201C,  34, 0x5A566FEF, CD_vol_,           "CD_vol",           OUT_V0, 34 },
    { 0x800420A4,  56, 0xF1CF63B7, CD_flush_,         "CD_flush",         0,      35 },
    { 0x80042184,  61, 0x803BC1E2, CD_initvol_,       "CD_initvol",       OUT_V0, 61 },
    { 0x80042620,  64, 0x4F79CEFF, CD_getsector_,     "CD_getsector",     OUT_V0, 58 },
    { 0x80042730,  57, 0x232CB043, CD_intr_handler_,  "CD_intr_handler",  0,      334 },
    { 0x80042AE0,   8, 0x315C0A9F, cd_namecmp_,       "cd_namecmp",       OUT_V0, 70 },
    { 0x80042DE0,  42, 0x7DB1C008, CD_searchdir_,     "CD_searchdir",     OUT_V0, 100 },
    { 0x800431A0,  13, 0xA3FA1FFC, cd_memcpy_,        "cd_memcpy",        0,      32 },
    { 0x800437B0,   6, 0xC277CF98, CdReadCallback_,   "CdReadCallback",   OUT_V0, 6 },
    { 0x8004385C,   8, 0xB40DFA32, st_ready_callback_, "st_ready_callback", 0,    737 },
    { 0x8004387C,  24, 0x22B20E3F, StClearRing_,      "StClearRing",      0,      462 },
    { 0x800438DC,  22, 0x15971EC7, StUnSetRing_,      "StUnSetRing",      0,      480 },
    { 0x80043934,  36, 0xDD040AD9, st_data_callback_, "st_data_callback", 0,      34 },
    { 0x80043A24,  34, 0xFE2E197D, StSetStream_,      "StSetStream",      0,      42 },
    { 0x80043AAC,  46, 0x9337155C, StFreeRing_,       "StFreeRing",       OUT_V0, 82 },
    { 0x80043B64,  15, 0x5BC3F2E1, st_clear_status_,  "st_clear_status",  0,      438 },
    { 0x80043BA0,  49, 0xE6FB5943, StGetNext_,        "StGetNext",        OUT_V0, 19 },
    { 0x80043C64,   8, 0x17769F5B, StSetMask_,        "StSetMask",        0,      8 },
    { 0x80044628, 111, 0xCE4F8BAD, dma_start_,        "dma_start",        OUT_V0, 79 },
    { 0x800447E4,   4, 0x6D2D60EF, _card_info_,       "_card_info",       OUT_V0, 87 },
    { 0x8004485C,  21, 0x37DB2AE9, InitCARD_,         "InitCARD",         0,      5461 },
    { 0x800448B0,  14, 0x4C145224, StartCARD_,        "StartCARD",        0,      1164 },
    { 0x80044918,   4, 0xC4707B8E, InitCARD2_,        "InitCARD2",        OUT_V0, 1557 },
    { 0x80044928,   4, 0x08DA7B10, StartCARD2_,       "StartCARD2",       OUT_V0, 725 },
    { 0x800449A0,  34, 0x7928BC7C, _patch_card_,      "_patch_card",      0,      1732 },
    { 0x80044A58,  27, 0xFAFE2039, _patch_card2_,     "_patch_card2",     0,      1733 },
    { 0x80044C88,   4, 0x20C0E47A, puts_,             "puts",             OUT_V0, 2062 },
    { 0x80044CA0,   4, 0x683EADFD, setjmp_,           "setjmp",           OUT_V0, 29 },
    { 0x80044CB0,   4, 0xAE51A47A, strcat_,           "strcat",           OUT_V0, 106 },
    { 0x80044CC0,   4, 0xEC74A307, strcmp_,           "strcmp",           OUT_V0, 30 },
    { 0x80044CD0,   4, 0x3554B1AB, strncmp_,          "strncmp",          OUT_V0, 65 },
    { 0x80044CE0,   4, 0xF9FEB135, strcpy_,           "strcpy",           OUT_V0, 74 },
    { 0x80044CF0,   4, 0xBBDBB648, strlen_,           "strlen",           OUT_V0, 143 },
    { 0x80044D00,   4, 0xB099E2D6, bzero_,            "bzero",            OUT_V0, 61415 },
    { 0x80044D10,   4, 0xF2BCE5AB, memcpy_,           "memcpy",           OUT_V0, 141 },
    { 0x80044D20,   4, 0x3E16E535, memset_,           "memset",           OUT_V0, 503 },
    { 0x80044D30,   4, 0xBA5CEBCF, rand_,             "rand",             OUT_V0, 26 },
    { 0x80044D40,   4, 0x1FC7C848, srand_,            "srand",            OUT_V0, 17 },
    { 0x800455CC,  27, 0x6C2E932E, memmove__,         "memmove",          OUT_V0, 95 },
    { 0 } };
