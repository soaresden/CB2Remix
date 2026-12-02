/* Bibliothèques système de Sony liées dans l'exe (programme main) : appels au BIOS (libapi), interruptions, DMA et
 * VSync (libetc), manettes et cartes, port série, son (libspu), lecteur de CD (libcd), plus quatre routines de
 * rendu 3D du jeu. Les noms viennent du SDK de Sony quand une chaîne de débogage ou un appel au BIOS les donne.
 *
 * Non faites : VSync (0x8003BE30) et son attente (0x8003BF78) attendent le VBlank ; trapIntr (0x8003C288) ne
 * revient pas ; CdInit, CdReset, CdControl, CdControlF et CdControlB attendent le lecteur ; les subdivisions de
 * quadrilatères 0x80038DF0 et 0x80039340 ont leur propre convention d'appel (arguments dans t0..t3).
 *
 * Appels au BIOS : le BIOS se rejoint en sautant en 0xA0, 0xB0 ou 0xC0 avec le numéro de la fonction dans t1
 * (t2 = adresse de la table) ; ces deux registres sont posés comme le fait le code d'origine.
 * Les fonctions qui appellent réservent sur la pile du jeu un cadre de la taille d'origine : le noyau garde le SP
 * de l'appelant pendant un appel système (EnterCriticalSection), il doit être le même. */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions appelées */
#define ENTER_CRITICAL  0x8003CBFCu   /* EnterCriticalSection (appel système 1) */
#define EXIT_CRITICAL   0x8003CC0Cu   /* ExitCriticalSection (appel système 2) */
#define FLUSH_CACHE     0x8003CB2Cu
#define OPEN_EVENT      0x8003CB7Cu
#define CLOSE_EVENT     0x8003CB8Cu
#define ENABLE_EVENT    0x8003CBACu
#define DISABLE_EVENT   0x8003F200u
#define DELIVER_EVENT   0x8003E3F0u
#define ADD_DRV         0x8003E400u
#define INIT_PAD_BIOS   0x8003CFB4u
#define START_PAD_BIOS  0x8003CFC4u
#define CHANGE_CLEAR_PAD  0x8003CC9Cu
#define CHANGE_CLEAR_RCNT 0x8003CCACu
#define SYS_ENQ_INTRP   0x8003CFF4u
#define SYS_DEQ_INTRP   0x8003D004u
#define INTERRUPT_CALLBACK 0x8003C044u
#define DMA_CALLBACK    0x8003C074u
#define RESET_CALLBACK  0x8003C014u
#define MEMCLR_VSYNC    0x8003C820u   /* memclr du module VSync */
#define MEMCLR_DMA      0x8003CAC8u   /* memclr du module DMA */
#define PRINTF          0x80044D50u

/* ------------------------------------------------------------------ BIOS */

#define BIOS_A 0xA0u
#define BIOS_B 0xB0u
#define BIOS_C 0xC0u

/* saute dans une table de fonctions du BIOS (A0..A3 : arguments laissés tels quels) ; renvoie V0 */
static u32 bios_call(u32 table, u32 num) {
    T2 = table;
    T1 = num;
    return CALL0(table);
}

/* 0x8003CB1C .. : petites fonctions qui ne font que sauter dans le BIOS */
static void InitHeap_(void)          { V0 = bios_call(BIOS_A, 0x39); }
static void FlushCache_(void)        { V0 = bios_call(BIOS_A, 0x44); }
static void GPU_cw_(void)            { V0 = bios_call(BIOS_A, 0x49); }
static void CdRemove_(void)          { V0 = bios_call(BIOS_A, 0x72); }
static void OpenEvent_(void)         { V0 = bios_call(BIOS_B, 0x08); }
static void CloseEvent_(void)        { V0 = bios_call(BIOS_B, 0x09); }
static void TestEvent_(void)         { V0 = bios_call(BIOS_B, 0x0B); }
static void EnableEvent_(void)       { V0 = bios_call(BIOS_B, 0x0C); }
static void DisableEvent_(void)      { V0 = bios_call(BIOS_B, 0x0D); }
static void DeliverEvent_(void)      { V0 = bios_call(BIOS_B, 0x07); }
static void SetCustomExit_(void)     { V0 = bios_call(BIOS_B, 0x19); }
static void open_(void)              { V0 = bios_call(BIOS_B, 0x32); }
static void AddDrv_(void)            { V0 = bios_call(BIOS_B, 0x47); }
static void InitPAD_bios_(void)      { V0 = bios_call(BIOS_B, 0x12); }
static void StartPAD_bios_(void)     { V0 = bios_call(BIOS_B, 0x13); }
static void ChangeClearPad_(void)    { V0 = bios_call(BIOS_B, 0x5B); }
static void ChangeClearRCnt_(void)   { V0 = bios_call(BIOS_C, 0x0A); }
static void SysEnqIntRP_(void)       { V0 = bios_call(BIOS_C, 0x02); }
static void SysDeqIntRP_(void)       { V0 = bios_call(BIOS_C, 0x03); }

/* ------------------------------------------------------------------ libapi : manettes et cartes mémoire
 * InitPAD (0x8003CD68) et la mise en place des cartes (0x8003D0A4) retouchent le code du BIOS (routines de
 * ChangeClearPad, entrée 0x5B de la table B0) et gardent l'adresse de deux de ses routines. */
#define PAD_HOOK        0x800505D4u   /* routine du BIOS appelée par StartPAD (gardée par patch_pad 0x8003D03C) */
#define CARD_HOOK       0x800505E0u   /* routine du BIOS des cartes (gardée par patch_card 0x8003D12C) */
#define PAD_SIO_PTR     0x8004F6FCu   /* pointeur vers les registres du port des manettes */
#define PAD_ISTAT_PTR   0x8004F700u   /* pointeur vers I_STAT (I_MASK à +4) */
#define PAD_HOOK_CALL   0x8003D014u

/* 0x8003D014 : saute dans la routine du BIOS gardée par patch_pad */
static u32 pad_hook(void) { return CALL0(rd32(PAD_HOOK)); }

/* 0x8003D104 : appelle la routine du BIOS des cartes (arguments transmis) */
static u32 card_hook(u32 a, u32 b, u32 c, u32 d) {
    SP -= 24;
    u32 r = CALL4(rd32(CARD_HOOK), a, b, c, d);
    SP += 24;
    return r;
}

/* 0x8003CF0C : gestionnaire de l'interruption VBlank des manettes : courte attente puis remise à zéro du registre
 * de contrôle du port ; renvoie 0 */
static u32 pad_vblank_handler(void) {
    wr16(rd32(PAD_SIO_PTR) + 10, 0);
    return 0;
}

/* 0x8003CF74 : test de ce gestionnaire : 1 si l'interruption VBlank est permise et en cours */
static u32 pad_vblank_test(void) {
    u32 p = rd32(PAD_ISTAT_PTR);
    if (!(rd32(p + 4) & 1)) return 0;
    return (rd32(p) & 1) ? 1 : 0;
}

/* 0x8003CDF4 : StartPAD de la libapi */
static u32 StartPAD(void) {
    SP -= 24;
    CALL0(START_PAD_BIOS);
    CALL1(CHANGE_CLEAR_PAD, 0);
    u32 r = CALL0(PAD_HOOK_CALL);
    SP += 24;
    return r;
}

/* 0x8003CBFC / 0x8003CC0C : sections critiques (appel système 1 : interruptions coupées, 2 : rétablies) */
static u32 EnterCriticalSection(void) { return game_syscall(1); }
static u32 ExitCriticalSection(void)  { return game_syscall(2); }

#define PATCH_SAVE_RA   0x800505CCu   /* adresse de retour gardée pendant patch_pad */
#define PAD_HOOK2       0x800505D8u   /* autre routine du BIOS des manettes (gardée, pas appelée ici) */
#define PATCH2_SAVE_RA  0x800505DCu   /* adresse de retour gardée pendant patch_card */
#define CARD_PATCH_CODE 0x8003D1A8u   /* 4 mots de code de l'exe recopiés dans le BIOS */
#define PAD_FLAG        0x8004F6F8u   /* s32 : 1 quand InitPAD est passé */
#define PAD_INTRP       0x80054F88u   /* maillon pour SysEnqIntRP : suivant, gestionnaire, test, - */
#define PAD_HANDLER     0x8003CF0Cu
#define PAD_TEST        0x8003CF74u
#define PATCH_PAD       0x8003D03Cu
#define PAD_INTR_INSTALL 0x8003CE54u
#define PATCH_CARD      0x8003D12Cu
#define CARD_HOOK_CALL  0x8003D104u
#define DRV_INFO        0x8004F744u   /* description du pilote installé par add_driver */
#define B0_CHANGE_CLEAR_PAD 0x16Cu    /* entrée 0x5B de la table B0 : code de ChangeClearPad dans le BIOS */

/* 0x8003D03C : retouche le code du BIOS des manettes (11 mots mis à zéro), garde deux adresses de ses routines */
static void patch_pad(void) {
    wr32(PATCH_SAVE_RA, RA);
    CALL0(ENTER_CRITICAL);
    u32 code = rd32(bios_call(BIOS_B, 0x57) + B0_CHANGE_CLEAR_PAD);   /* GetB0Table */
    wr32(PAD_HOOK, code + 2180);
    wr32(PAD_HOOK2, code + 2196);
    for (int i = 0; i < 11; i++) wr32(code + 0x594 + 4 * i, 0);
    CALL0(FLUSH_CACHE);
}

/* 0x8003D12C : retouche le code du BIOS des cartes mémoire (4 mots de l'exe recopiés à deux endroits) ; renvoie
 * l'adresse de la routine du BIOS gardée dans CARD_HOOK */
static u32 patch_card(void) {
    wr32(PATCH2_SAVE_RA, RA);
    CALL0(ENTER_CRITICAL);
    u32 code = rd32(bios_call(BIOS_B, 0x57) + B0_CHANGE_CLEAR_PAD);
    wr32(CARD_HOOK, code + 1952);
    for (int i = 0; i < 4; i++) {
        u32 w = rd32(CARD_PATCH_CODE + 4 * i);
        wr32(code + 984 + 4 * i, w);
        wr32(code + 1248 + 4 * i, w);
    }
    CALL0(FLUSH_CACHE);
    CALL0(EXIT_CRITICAL);
    return rd32(CARD_HOOK);
}

/* 0x8003CD68 : InitPAD de la libapi : retouche le BIOS, installe le gestionnaire VBlank puis appelle InitPAD du
 * BIOS (tampons a, b et leurs tailles c, d) ; renvoie 1. patch_pad garde son adresse de retour en RAM : il est
 * appelé avec la vraie adresse de retour (après le jal en 0x8003CD94). */
static u32 InitPAD(u32 buf1, u32 len1, u32 buf2, u32 len2) {
    SP -= 40;
    CALL0(ENTER_CRITICAL);
    CALLR0(0x8003CD9Cu, PATCH_PAD);
    CALL0(EXIT_CRITICAL);
    CALL1(CHANGE_CLEAR_PAD, 0);
    CALL0(PAD_INTR_INSTALL);
    CALL4(INIT_PAD_BIOS, buf1, len1, buf2, len2);
    wr32(PAD_FLAG, 1);
    SP += 40;
    return 1;
}

/* 0x8003D0A4 : mise en place des cartes mémoire : retouche le BIOS (patch_card, appelé avec la vraie adresse de
 * retour 0x8003D0D0) puis appelle la routine des cartes du BIOS avec les quatre arguments */
static u32 card_start(u32 a, u32 b, u32 c, u32 d) {
    SP -= 40;
    CALLR0(0x8003D0D0u, PATCH_CARD);
    u32 r = CALL4(CARD_HOOK_CALL, a, b, c, d);
    SP += 40;
    return r;
}

/* 0x8003D1C4 : installe un pilote de périphérique (AddDrv) sous section critique */
static void add_driver(void) {
    SP -= 24;
    CALL0(ENTER_CRITICAL);
    CALL1(ADD_DRV, DRV_INFO);
    CALL0(EXIT_CRITICAL);
    SP += 24;
}

/* 0x8003CE54 : (ré)installe le gestionnaire VBlank des manettes dans la chaîne de priorité 1 du BIOS ; renvoie 1 */
static u32 pad_intr_install(void) {
    SP -= 24;
    CALL0(ENTER_CRITICAL);
    wr32(PAD_INTRP + 4, PAD_HANDLER);
    wr32(PAD_INTRP + 8, PAD_TEST);
    wr32(PAD_INTRP, 0);
    wr32(PAD_INTRP + 12, 0);
    CALL2(SYS_DEQ_INTRP, 1, PAD_INTRP);
    CALL2(SYS_ENQ_INTRP, 1, PAD_INTRP);
    CALL0(EXIT_CRITICAL);
    SP += 24;
    return 1;
}


/* ------------------------------------------------------------------ libetc : interruptions, DMA, VSync */
#define INTR_ENV      0x8004E608u   /* u16 : 1 quand ResetCallback a installé le gestionnaire */
#define INTR_IN_CB    0x8004E60Au   /* u16 : 1 pendant le traitement d'une interruption */
#define INTR_HANDLERS 0x8004E60Cu   /* 11 fonctions, une par source d'interruption */
#define INTR_ENABLED  0x8004E638u   /* u16 : sources dont une fonction est installée */
#define INTR_CB_TABLE 0x8004F690u   /* pointeur vers la table des fonctions de la libetc (+4 DMACallback,
                                       +8 InterruptCallback, +12 ResetCallback, +20 VSyncCallbacks) */
#define I_STAT_PTR    0x8004F694u   /* pointeur vers le registre des interruptions en cours (0x1F801070) */
#define I_MASK_PTR    0x8004F698u   /* pointeur vers le masque des interruptions (0x1F801074) */
#define VSYNC_CBS     0x8004F6A4u   /* 8 fonctions appelées à chaque VBlank */
#define VSYNC_COUNT   0x8004F6C4u   /* s32 : nombre de VBlank depuis ResetCallback */
#define VSYNC_RCNT_PTR 0x8004F6C8u  /* pointeur vers un registre de compteur (mode posé à 0x107) */
#define DICR_PTR      0x8004F6CCu   /* pointeur vers le registre des interruptions du DMA (0x1F8010F4) */
#define DMA_CBS       0x8004F6D0u   /* 7 fonctions, une par canal de DMA */
#define DMA_MADR_PTR  0x8004F6F0u   /* pointeur vers l'adresse du canal 0 du DMA (canaux tous les 16 octets) */
#define VIDEO_MODE    0x8004F6F4u   /* s32 : mode vidéo (0 NTSC, 1 PAL) */
#define VSYNC_HANDLER 0x8003C77Cu
#define VSYNC_CALLBACKS 0x8003C7F4u
#define DMA_HANDLER   0x8003C89Cu
#define DMA_SET_CB    0x8003CA20u
#define S_DMA_BUS_ERR 0x80011A10u   /* message d'erreur de bus du DMA (code) */
#define S_MADR        0x80011A2Cu   /* message : adresse d'un canal du DMA */

/* 0x8003C014 / 0x8003C044 / 0x8003C074 : passent par la table de la libetc */
static u32 ResetCallback(void) {
    SP -= 24;
    u32 r = CALL0(rd32(rd32(INTR_CB_TABLE) + 12));
    SP += 24;
    return r;
}
static u32 InterruptCallback(u32 irq, u32 fn) {
    SP -= 24;
    u32 r = CALL2(rd32(rd32(INTR_CB_TABLE) + 8), irq, fn);
    SP += 24;
    return r;
}
static u32 DMACallback(u32 dma, u32 fn) {
    SP -= 24;
    u32 r = CALL2(rd32(rd32(INTR_CB_TABLE) + 4), dma, fn);
    SP += 24;
    return r;
}

/* 0x8003C168 : 1 si l'on est dans le traitement d'une interruption */
static u32 CheckCallback(void) { return rd16(INTR_IN_CB); }

/* 0x8003C190 : pose le masque des interruptions, renvoie l'ancien */
static u32 SetIntrMask(u32 mask) {
    u32 reg = rd32(I_MASK_PTR);
    u32 old = rd16(reg);
    wr16(reg, (u16)mask);
    return old;
}

/* 0x8003C470 : installe (ou retire, fn = 0) la fonction d'une source d'interruption ; renvoie l'ancienne.
 * Les sources VBlank (0) et compteurs (4, 5, 6) disent au BIOS s'il doit encore les acquitter lui-même. */
static u32 setIntr(u32 irq, u32 fn) {
    SP -= 40;
    u32 slot = INTR_HANDLERS + 4 * irq;
    u32 old = rd32(slot);
    if (fn == old || rd16(INTR_ENV) == 0) { SP += 40; return old; }
    u32 reg = rd32(I_MASK_PTR);
    u32 mask = rd16(reg);
    wr16(reg, 0);                                  /* interruptions coupées pendant le changement */
    u32 bit = 1u << irq;
    wr32(slot, fn);
    if (fn) { mask |= bit; wr16(INTR_ENABLED, rd16(INTR_ENABLED) | bit); }
    else    { mask &= ~bit; wr16(INTR_ENABLED, rd16(INTR_ENABLED) & ~bit); }
    u32 bios_clears = fn == 0;
    switch (irq) {
    case 0: CALL1(CHANGE_CLEAR_PAD, bios_clears); CALL2(CHANGE_CLEAR_RCNT, 3, bios_clears); break;
    case 4: CALL2(CHANGE_CLEAR_RCNT, 0, bios_clears); break;
    case 5: CALL2(CHANGE_CLEAR_RCNT, 1, bios_clears); break;
    case 6: CALL2(CHANGE_CLEAR_RCNT, 2, bios_clears); break;
    }
    wr16(rd32(I_MASK_PTR), (u16)mask);
    SP += 40;
    return old;
}

/* 0x8003C6F8, 0x8003C820, 0x8003CAC8 : met n mots à zéro (une copie par module de la libetc) */
static void memclr(u32 p, u32 n) {
    for (; n; n--, p += 4) wr32(p, 0);
}

/* 0x8003C724 : démarre le module VSync : compteur à zéro, fonctions vidées, gestionnaire du VBlank installé ;
 * renvoie la fonction VSyncCallbacks du module */
static u32 startIntrVSync(void) {
    SP -= 24;
    wr32(rd32(VSYNC_RCNT_PTR), 0x107);
    wr32(VSYNC_COUNT, 0);
    CALL2(MEMCLR_VSYNC, VSYNC_CBS, 8);
    CALL2(INTERRUPT_CALLBACK, 0, VSYNC_HANDLER);
    SP += 24;
    return VSYNC_CALLBACKS;
}

/* 0x8003C77C : interruption VBlank : compte l'image et appelle les fonctions installées */
static void trapVSync(void) {
    SP -= 32;
    wr32(VSYNC_COUNT, rd32(VSYNC_COUNT) + 1);
    for (int i = 0; i < 8; i++) {
        u32 fn = rd32(VSYNC_CBS + 4 * i);
        if (fn) CALL0(fn);
    }
    SP += 32;
}

/* 0x8003C84C : démarre le module DMA : fonctions vidées, interruptions du DMA coupées, gestionnaire installé ;
 * renvoie la fonction DMACallback du module */
static u32 startIntrDMA(void) {
    SP -= 24;
    CALL2(MEMCLR_DMA, DMA_CBS, 8);
    wr32(rd32(DICR_PTR), 0);
    CALL2(INTERRUPT_CALLBACK, 3, DMA_HANDLER);
    SP += 24;
    return DMA_SET_CB;
}

/* 0x8003C89C : interruption du DMA : pour chaque canal signalé, acquitte et appelle sa fonction ; signale une
 * erreur de bus */
static void trapDMA(void) {
    SP -= 48;
    u32 pending = (rd32(rd32(DICR_PTR)) >> 24) & 0x7f;
    while (pending) {
        for (int ch = 0; pending && ch < 7; ch++, pending >>= 1) {
            if (!(pending & 1)) continue;
            u32 dicr = rd32(DICR_PTR);
            wr32(dicr, rd32(dicr) & ((1u << (ch + 24)) | 0x00ffffff));   /* acquitte ce canal seul */
            u32 fn = rd32(DMA_CBS + 4 * ch);
            if (fn) CALL0(fn);
        }
        pending = (rd32(rd32(DICR_PTR)) >> 24) & 0x7f;
    }
    u32 dicr = rd32(DICR_PTR);
    if ((rd32(dicr) & 0xff000000) == 0x80000000 || (rd32(dicr) & 0x8000)) {
        CALL2(PRINTF, S_DMA_BUS_ERR, rd32(dicr));
        for (u32 ch = 0; ch < 7; ch++) CALL3(PRINTF, S_MADR, ch, rd32(rd32(DMA_MADR_PTR) + 16 * ch));
    }
    SP += 48;
}

/* 0x8003CA20 : installe (ou retire) la fonction d'un canal de DMA et règle son interruption ; renvoie l'ancienne */
static u32 setDMA(u32 ch, u32 fn) {
    u32 slot = DMA_CBS + 4 * ch;
    u32 old = rd32(slot);
    if (fn == old) return old;
    u32 dicr = rd32(DICR_PTR);
    wr32(slot, fn);
    u32 v = (rd32(dicr) & 0x00ffffff) | 0x00800000;            /* interruptions du DMA permises */
    if (fn) v |= 1u << (ch + 16);
    else    v &= ~(1u << (ch + 16));
    wr32(dicr, v);
    return old;
}

/* 0x8003CAF4 : change le mode vidéo, renvoie l'ancien ; 0x8003CB0C : le lit */
static u32 SetVideoMode(u32 mode) { u32 old = rd32(VIDEO_MODE); wr32(VIDEO_MODE, mode); return old; }
static u32 GetVideoMode(void)     { return rd32(VIDEO_MODE); }

/* 0x8003E24C : fonction vide qui renvoie 0 */
static u32 return_zero(void) { return 0; }

/* 0x8003C1AC : ResetCallback de la libetc (appelé par la table) : une seule fois, coupe et vide les
 * interruptions, met l'état de la libetc à zéro, prépare la sortie d'exception du BIOS (setjmp ; un retour par
 * longjmp mène à trapIntr) sur une pile à elle, puis démarre les modules VSync et DMA. Renvoie l'adresse de l'état
 * (0 si déjà fait). */
#define DPCR_PTR         0x8004F69Cu   /* pointeur vers le registre des priorités du DMA (DPCR) */
#define INTR_JMPBUF      0x8004E640u   /* jmp_buf de la sortie d'exception : ra, sp, fp, s0..s7, gp */
#define INTR_STACK       0x8004F620u   /* haut de la pile de la sortie d'exception (dans la zone de l'état) */
#define MEMCLR           0x8003C6F8u
#define SETJMP           0x80044CA0u
#define TRAP_INTR        0x8003C288u
#define SET_CUSTOM_EXIT  0x8003CBECu
#define START_INTR_VSYNC 0x8003C724u
#define START_INTR_DMA   0x8003C84Cu
#define CD_REMOVE        0x8003CB64u
static u32 ResetCallback_impl(void) {
    SP -= 24;
    if (rd16(INTR_ENV) != 0) { SP += 24; return 0; }
    wr16(rd32(I_MASK_PTR), 0);
    wr16(rd32(I_STAT_PTR), rd16(rd32(I_MASK_PTR)));
    wr32(rd32(DPCR_PTR), 0x33333333u);
    CALL2(MEMCLR, INTR_ENV, 1050);
    /* setjmp garde l'adresse de retour (0x8003C214, où reprend un longjmp) ; le code d'origine y a s0 = INTR_ENV,
     * que le jmp_buf doit porter pour ce retour */
    if (CALLR1(0x8003C214u, SETJMP, INTR_JMPBUF) != 0) CALL0(TRAP_INTR);
    wr32(INTR_JMPBUF + 12, INTR_ENV);
    wr32(INTR_JMPBUF + 4, INTR_STACK);
    CALL1(SET_CUSTOM_EXIT, INTR_JMPBUF);
    wr16(INTR_ENV, 1);
    u32 vsync = CALL0(START_INTR_VSYNC);
    wr32(rd32(INTR_CB_TABLE) + 20, vsync);
    u32 dma = CALL0(START_INTR_DMA);
    wr32(rd32(INTR_CB_TABLE) + 4, dma);
    CALL0(CD_REMOVE);
    CALL0(EXIT_CRITICAL);
    SP += 24;
    return INTR_ENV;
}

/* ------------------------------------------------------------------ port série (SIO1, 0x1F801050) : pilote du
 * câble de liaison. Registres (demi-mots) : +4 état, +8 mode, +10 contrôle (bit 1 DTR, 4 acquittement, 5 RTS,
 * 6 remise à zéro, 10/11 interruptions), +14 diviseur de la vitesse. */
#define SIO_REGS_PTR   0x8004F70Cu   /* pointeur vers les registres du SIO1 */
#define SIO_ISTAT_PTR  0x8004F724u   /* pointeur vers I_STAT (I_MASK à +4) */
#define SIO_INTRP      0x8004F714u   /* maillon de la chaîne d'interruptions de priorité 3 */
#define SIO_MODE       0x80054FA0u   /* u16 : copie du registre de mode */
#define SIO_CTRL       0x80054FA2u   /* u16 : copie du registre de contrôle */
#define SIO_BAUD       0x80054FA6u   /* u16 : copie du diviseur */
#define SIO_CALLBACK   0x80054FA8u   /* fonction appelée par l'interruption du port */
#define SIO_RX_BUSY    0x80054FACu   /* s32 : réception en cours (reçu / attendu : +0x8, +0x10) */
#define SIO_RX_COUNT   0x80054FB4u
#define SIO_TX_BUSY    0x80054FBCu   /* s32 : émission en cours */
#define SIO_TX_COUNT   0x80054FC4u
#define SIO_CHAR_LEN   0x8004F728u   /* s16 par réglage 1..8 : bits du mode pour la longueur des caractères */
#define RESET_GRAPH    0x800293F8u   /* ResetGraph, appelée par _sio_control(5, 0) */

static u32 sio_reg(u32 off) { return rd32(SIO_REGS_PTR) + off; }
static void sio_ctrl_or(u32 bits)  { u32 r = sio_reg(10); wr16(r, rd16(r) | bits); }
static void sio_ctrl_and(u32 keep) { u32 r = sio_reg(10); wr16(r, rd16(r) & keep); }

/* 0x8003D804 : _sio_control(cmd, sub, arg) : lecture (0), réglage (1), remise à zéro et arrêts (2), lignes (3),
 * fonction de l'interruption (4) du port série */
static u32 _sio_control(u32 cmd, u32 sub, u32 arg) {
    s32 r = 0;
    SP -= 24;
    switch (cmd) {
    case 0:                                             /* lecture */
        switch (sub) {
        case 0: r = rd16(sio_reg(4)); break;            /* état */
        case 1: {                                       /* lignes DTR (bit 0) et RTS (bit 1) */
            u32 a = rd16(sio_reg(10)), b = rd16(sio_reg(10));
            r = (a >> 1) & 1;
            if (b & 0x20) r |= 2;
            break;
        }
        case 2: r = rd16(SIO_MODE); break;
        case 3: if (rd16(SIO_BAUD)) r = 0x1FA400 / (s32)rd16(SIO_BAUD); break;   /* vitesse (diviseur nul : break 7) */
        case 4: r = 1; break;
        case 5: r = rds32(arg ? SIO_TX_COUNT : SIO_RX_COUNT); break;
        case 6: r = rd32(arg ? SIO_TX_BUSY : SIO_RX_BUSY) != 0; break;
        }
        break;
    case 1:                                             /* réglage */
        switch (sub) {
        case 1: {                                       /* lignes DTR / RTS */
            u32 ctrl = (rd16(sio_reg(10)) & 0xffdd) | (arg & 1) << 1;
            if (arg & 2) ctrl |= 0x20;
            wr16(SIO_CTRL, (u16)ctrl);
            wr16(sio_reg(10), rd16(SIO_CTRL));
            break;
        }
        case 2:                                         /* mode */
            wr16(SIO_MODE, (u16)arg);
            wr16(sio_reg(8), rd16(SIO_MODE));
            break;
        case 3:                                         /* vitesse : doit diviser 2073600 */
            if (arg == 0 || 0x1FA400u % arg) { r = arg ? -1 : 0; break; }   /* (arg nul : break 7) */
            wr16(SIO_BAUD, (u16)(0x1FA400u / arg));
            wr16(sio_reg(14), rd16(SIO_BAUD));
            sio_ctrl_or(0x10);
            break;
        case 4:                                         /* longueur des caractères */
            if (arg == 0 || arg >= 9) break;
            r = rds16(SIO_CHAR_LEN + 2 * arg);
            if (r < 0) break;
            wr16(SIO_CTRL, rd16(SIO_CTRL) & 0xfcff);
            wr16(SIO_CTRL, rd16(SIO_CTRL) | (u32)r);
            wr16(sio_reg(10), rd16(SIO_CTRL));
            break;
        }
        break;
    case 2:                                             /* remise à zéro, arrêts */
        switch (sub) {
        case 0:
            CALL0(ENTER_CRITICAL);
            sio_ctrl_or(0x50);
            wr16(sio_reg(8), rd16(SIO_MODE));
            wr16(sio_reg(10), rd16(SIO_CTRL));
            wr16(sio_reg(14), rd16(SIO_BAUD));
            sio_ctrl_or(0x10);
            CALL0(EXIT_CRITICAL);
            break;
        case 1: sio_ctrl_or(0x10); break;               /* acquitte */
        case 2:                                         /* arrête la réception */
            CALL0(ENTER_CRITICAL);
            sio_ctrl_and(0xfbff);
            wr32(SIO_RX_BUSY, 0); wr32(SIO_RX_COUNT, 0);
            CALL0(EXIT_CRITICAL);
            break;
        case 3:                                         /* arrête l'émission */
            CALL0(ENTER_CRITICAL);
            sio_ctrl_and(0xf7df);
            wr32(SIO_TX_BUSY, 0); wr32(SIO_TX_COUNT, 0);
            CALL0(EXIT_CRITICAL);
            break;
        }
        break;
    case 3:                                             /* lignes */
        if (sub == 0) { if (arg) sio_ctrl_or(0x20); else sio_ctrl_and(0xffdf); }
        else if (sub == 1) r = (rd16(sio_reg(4)) & 0x100) != 0;
        break;
    case 4:                                             /* fonction de l'interruption */
        if (sub == 0) { r = rds32(SIO_CALLBACK); wr32(SIO_CALLBACK, arg); }
        break;
    case 5:
        if (sub == 0) CALL1(RESET_GRAPH, 5);
        break;
    }
    SP += 24;
    return (u32)r;
}

/* 0x8003DD18 : test de l'interruption du port série (chaîne du BIOS) : 1 si elle est permise et en cours ;
 * pendant une réception, coupe l'interruption de réception quand un octet est là */
static u32 sio_intr_test(void) {
    u32 p = rd32(SIO_ISTAT_PTR);
    u32 pending = rd32(p);
    if (!(pending & rd32(p + 4) & 0x100)) return 0;
    if (rd32(SIO_RX_BUSY) == 0) return 1;
    u32 sio = rd32(SIO_REGS_PTR);
    if (rd16(sio + 4) & 1) wr16(sio + 10, rd16(sio + 10) & 0xfbff);
    return 1;
}

/* 0x8003E12C : _sio_init : 9600 bauds (diviseur 0xD8), 8 bits, puis installe le test d'interruption (priorité 3) ;
 * renvoie 0 */
static u32 _sio_init(void) {
    SP -= 24;
    u32 sio = rd32(SIO_REGS_PTR);
    wr16(SIO_CTRL, 5);
    wr16(SIO_MODE, 0xCE);
    wr16(SIO_BAUD, 0xD8);
    wr16(sio + 10, 0x50);                               /* remise à zéro */
    wr16(sio + 8, rd16(SIO_MODE));
    wr16(sio + 14, rd16(SIO_BAUD));
    wr16(sio + 10, rd16(sio + 10) | 0x10);
    wr16(sio + 10, rd16(SIO_CTRL));
    CALL2(SYS_DEQ_INTRP, 3, SIO_INTRP);
    CALL2(SYS_ENQ_INTRP, 3, SIO_INTRP);
    u32 p = rd32(SIO_ISTAT_PTR);
    wr32(p + 4, rd32(p + 4) | 0x100);                    /* interruption du port permise */
    wr32(SIO_TX_BUSY, 0); wr32(SIO_RX_BUSY, 0);
    wr32(0x80054FC0u, 0); wr32(SIO_CALLBACK, 0); wr32(0x80054FB0u, 0);
    wr32(SIO_TX_COUNT, 0); wr32(SIO_RX_COUNT, 0);
    SP += 24;
    return 0;
}

static void _sio_control_(void)  { V0 = _sio_control(A0, A1, A2); }
static void sio_intr_test_(void) { V0 = sio_intr_test(); }
static void _sio_init_(void)     { V0 = _sio_init(); }

/* ------------------------------------------------------------------ libspu
 * Registres du SPU (demi-mots, depuis 0x1F801C00) : +0x180/+0x182 volume principal, +0x188/+0x18A KEY ON,
 * +0x18C/+0x18E KEY OFF, +0x194/+0x196 bruit, +0x1A6 adresse de transfert, +0x1A8 donnée, +0x1AA contrôle
 * (bits 4-5 : mode de transfert, 8-13 : horloge du bruit, 14 : son coupé, 15 : marche), +0x1AE état. */
#define SPU_INIT          0x8003E420u
#define SPU_REGS_PTR      0x8004FC08u   /* pointeur vers les registres du SPU (0x1F801C00) */
#define SPU_DMA_MADR_PTR  0x8004FC0Cu   /* pointeurs vers les registres du canal 4 du DMA : adresse, */
#define SPU_DMA_BCR_PTR   0x8004FC10u   /*   taille en blocs, */
#define SPU_DMA_CHCR_PTR  0x8004FC14u   /*   commande */
#define SPU_DPCR_PTR      0x8004FC18u   /* pointeur vers le registre des priorités du DMA (0x1F8010F0) */
#define SPU_DELAY_PTR     0x8004FC1Cu   /* pointeur vers le réglage du bus du SPU (0x1F801014) */
#define SPU_XFER_ADDR     0x8004FC20u   /* u16 : adresse du prochain transfert (unités du SPU) */
#define SPU_XFER_BY_IO    0x8004FC24u   /* s32 : 1 transfert par le processeur, 0 par DMA */
#define SPU_ALIGN_ON      0x8004FC2Cu   /* s32 : adresses arrondies */
#define SPU_ADDR_SHIFT    0x8004FC30u   /* s32 : décalage des adresses (3 : unités de 8 octets) */
#define SPU_ALIGN         0x8004FC34u   /* s32 : granularité (8) */
#define SPU_ALIGN_MASK    0x8004FC38u   /* s32 : 7 */
#define SPU_XFER_DONE     0x8004FC3Cu   /* s32 : 1 quand le dernier transfert est fini */
#define SPU_DMA_DONE_CB   0x8004FC40u   /* fonction appelée à la fin d'un transfert (sinon : événement) */
#define SPU_DMA_DONE_CB2  0x8004FC44u
#define SPU_ZERO_BUF      0x8004FC48u   /* 16 octets nuls écrits en tête de la mémoire du son */
#define SPU_DMA_READ      0x8004FC58u   /* s32 : 1 transfert du SPU vers la RAM, 0 vers le SPU */
#define SPU_DMA_ADDR      0x8004FC5Cu   /* adresse en RAM du transfert en cours */
#define SPU_DMA_BLOCKS    0x8004FC60u   /* nombre de blocs de 64 octets */
#define SPU_DMA_EVENT     0x8004F79Cu   /* événement « transfert vers le SPU fini » */
#define SPU_XFER_MODE     0x8004F7A4u   /* s32 : mode demandé par SpuSetTransferMode */
#define SPU_ENV_FLAGS     0x8004FC00u   /* s32 : bit 0 : touches (KEY ON/OFF) gardées pour la prochaine image */
#define SPU_VOICES_ON     0x8004F7A0u   /* bits des voix en marche (touches écrites tout de suite) */
#define SPU_KEYS_PENDING  0x8004F7CCu   /* s32 : bit 0 : touches en attente */
#define SPU_KEYS_ON       0x8004F7C8u   /* bits des voix en marche (touches gardées) */
#define SPU_KEYON_SHADOW  0x80058E58u   /* u16 x2 : KEY ON gardé ; +4 : KEY OFF gardé */
#define SPU_KEYOFF_SHADOW 0x80058E5Cu
#define SPU_FW1TS         0x8003F0E0u   /* courte attente entre deux accès au SPU */
#define SPU_SET_DELAY_R   0x8003F0B4u
#define SPU_SET_DELAY_W   0x8003F088u
#define SPU_SET_ADDR_REG  0x8003EF48u
#define SPU_T             0x8003EB80u
#define SPU_WRITE         0x8003EE10u
#define SPU_WRITE_IO      0x8003E828u
#define SPU_SET_ANY_VOICE 0x8003F28Cu
#define SPU_SET_VOICE_ATTR_ 0x8003FD84u
#define SPU_SET_VOICE_ATTR  0x8003FD5Cu
#define SPU_SET_KEY       0x8003F4E4u
#define TEST_EVENT        0x8003CB9Cu
#define S_SPU_TIMEOUT     0x80011A98u   /* message : attente du SPU trop longue (étape) */
#define S_WAIT_RESET      0x80011AA8u   /* étape : remise à zéro */
#define S_WAIT_WRDY       0x80011AB8u   /* étape : écriture prête */
#define S_WAIT_DMAF       0x80011ACCu   /* étape : fin du DMA */

static u32 spu_reg(u32 off) { return rd32(SPU_REGS_PTR) + off; }
static u32 spu_shift(void)  { return rd32(SPU_ADDR_SHIFT) & 31; }

/* attente bornée (3841 lectures au plus) qu'un registre du SPU, masqué, vaille want ; 0 si le délai est passé */
static int spu_poll(u32 reg, u32 mask, u32 want) {
    if ((rd16(reg) & mask) == want) return 1;
    for (u32 n = 1; n < 3841; n++) if ((rd16(reg) & mask) == want) return 1;
    return 0;
}

/* 0x8003E594 : _spu_init : remet le SPU à zéro (à froid, hot = 0 : aussi les 24 voix et le début de la mémoire du
 * son) ; renvoie 0 */
static u32 _spu_init(u32 hot) {
    SP -= 32;
    u32 dpcr = rd32(SPU_DPCR_PTR);
    wr32(dpcr, rd32(dpcr) | 0x000B0000);             /* canal 4 du DMA en marche */
    wr32(SPU_XFER_BY_IO, 0);
    wr32(0x8004FC28u, 0);
    wr16(SPU_XFER_ADDR, 0);
    wr16(spu_reg(0x180), 0); wr16(spu_reg(0x182), 0);
    wr16(spu_reg(0x1AA), 0);                        /* SPU arrêté */
    CALL0(SPU_FW1TS);
    wr16(spu_reg(0x180), 0); wr16(spu_reg(0x182), 0);
    if (!spu_poll(spu_reg(0x1AE), 0x7ff, 0)) CALL2(PRINTF, S_SPU_TIMEOUT, S_WAIT_RESET);
    wr32(SPU_ALIGN_ON, 2);
    wr32(SPU_ADDR_SHIFT, 3);
    wr32(SPU_ALIGN, 8);
    wr32(SPU_ALIGN_MASK, 7);
    u32 spu = rd32(SPU_REGS_PTR);
    wr16(spu + 0x1AC, 4);
    wr16(spu + 0x184, 0); wr16(spu + 0x186, 0);     /* volume de l'écho */
    wr16(spu + 0x18C, 0xffff); wr16(spu + 0x18E, 0xffff);   /* toutes les voix relâchées */
    wr16(spu + 0x198, 0); wr16(spu + 0x19A, 0);     /* écho coupé */
    for (int i = 0; i < 10; i++) wr16(SPU_KEYON_SHADOW + 2 * i, 0);
    if (hot == 0) {
        wr16(SPU_XFER_ADDR, 0x200);
        for (u32 r = 0x190; r < 0x198; r += 2) wr16(spu + r, 0);   /* modulation, bruit */
        for (u32 r = 0x1B0; r < 0x1B8; r += 2) wr16(spu + r, 0);   /* volumes du CD et externe */
        CALL2(SPU_WRITE_IO, SPU_ZERO_BUF, 16);
        u32 v = rd32(SPU_REGS_PTR);
        for (int voice = 0; voice < 24; voice++, v += 16) {
            wr16(v + 0, 0); wr16(v + 2, 0);             /* volumes */
            wr16(v + 4, 0x3fff);                        /* hauteur */
            wr16(v + 6, 0x200);                         /* adresse de départ */
            wr16(v + 8, 0); wr16(v + 10, 0);            /* enveloppe */
        }
        spu = rd32(SPU_REGS_PTR);
        wr16(spu + 0x188, 0xffff); wr16(spu + 0x18A, 0xff);     /* toutes les voix lancées… */
        for (int i = 0; i < 4; i++) CALL0(SPU_FW1TS);
        spu = rd32(SPU_REGS_PTR);
        wr16(spu + 0x18C, 0xffff); wr16(spu + 0x18E, 0xff);     /* …puis relâchées */
        for (int i = 0; i < 4; i++) CALL0(SPU_FW1TS);
    }
    wr32(SPU_XFER_DONE, 1);
    wr16(spu_reg(0x1AA), 0xc000);                   /* SPU en marche, son ouvert */
    wr32(SPU_DMA_DONE_CB, 0);
    wr32(SPU_DMA_DONE_CB2, 0);
    SP += 32;
    return 0;
}

/* 0x8003E828 : _spu_writeByIO : écrit size octets dans la mémoire du son par le processeur, 64 à la fois */
static void _spu_writeByIO(u32 buf, u32 size) {
    SP -= 48;
    u32 spu = rd32(SPU_REGS_PTR);
    u32 status = rd16(spu + 0x1AE) & 0x7ff;          /* état avant le transfert */
    wr16(spu + 0x1A6, rd16(SPU_XFER_ADDR));
    CALL0(SPU_FW1TS);
    while (size) {
        u32 n = size < 65 ? size : 64;
        u32 data = spu_reg(0x1A8);
        for (u32 i = 0; i < n; i += 2, buf += 2) wr16(data, rd16(buf));
        u32 ctrl = spu_reg(0x1AA);
        wr16(ctrl, (rd16(ctrl) & 0xffcf) | 0x10);    /* écriture par le processeur */
        CALL0(SPU_FW1TS);
        if (!spu_poll(spu_reg(0x1AE), 0x400, 0)) CALL2(PRINTF, S_SPU_TIMEOUT, S_WAIT_WRDY);
        size -= n;
        CALL0(SPU_FW1TS);
        CALL0(SPU_FW1TS);
    }
    u32 ctrl = spu_reg(0x1AA);
    wr16(ctrl, rd16(ctrl) & 0xffcf);
    if (!spu_poll(spu_reg(0x1AE), 0x7ff, status)) CALL2(PRINTF, S_SPU_TIMEOUT, S_WAIT_DMAF);
    SP += 48;
}

/* 0x8003EB80 : _spu_t(mode, ...) : prépare et lance un transfert par DMA.
 * mode 2 : pose l'adresse (arg1, en octets) ; 1 : sens RAM -> SPU ; 0 : sens SPU -> RAM ; 3 : lance le DMA de
 * arg2 octets depuis arg1. Renvoie 0, ou -2 si le SPU ne répond pas. Fonction à arguments variables : ses quatre
 * registres d'arguments sont rangés dans la zone de l'appelant. */
static u32 spu_t_body(u32 mode, u32 arg1, u32 arg2) {
    u32 ctrl = spu_reg(0x1AA);
    switch ((s32)mode) {
    case 2: {
        u32 a = arg1 >> spu_shift();
        wr16(SPU_XFER_ADDR, (u16)a);
        wr16(spu_reg(0x1A6), (u16)a);
        return 0;
    }
    case 1:
    case 0:
        wr32(SPU_DMA_READ, mode == 0);
        if (!spu_poll(spu_reg(0x1A6), 0xffff, rd16(SPU_XFER_ADDR))) return (u32)-2;
        if (mode == 1) wr16(ctrl, (rd16(ctrl) & 0xffcf) | 0x20);   /* DMA vers le SPU */
        else           wr16(ctrl, rd16(ctrl) | 0x30);              /* DMA depuis le SPU */
        return 0;
    case 3: {
        u32 want = rd32(SPU_DMA_READ) == 1 ? 0x30 : 0x20;
        if (!spu_poll(ctrl, 0x30, want)) return (u32)-2;
        CALL0(rd32(SPU_DMA_READ) == 1 ? SPU_SET_DELAY_R : SPU_SET_DELAY_W);
        wr32(SPU_DMA_ADDR, arg1);
        wr32(SPU_DMA_BLOCKS, (arg2 >> 6) + ((arg2 & 0x3f) != 0));
        wr32(rd32(SPU_DMA_MADR_PTR), rd32(SPU_DMA_ADDR));
        wr32(rd32(SPU_DMA_BCR_PTR), rd32(SPU_DMA_BLOCKS) << 16 | 0x10);   /* blocs de 16 mots */
        wr32(rd32(SPU_DMA_CHCR_PTR), rd32(SPU_DMA_READ) == 1 ? 0x01000200u : 0x01000201u);
        return 0;
    }
    default:
        return 0;
    }
}
static u32 _spu_t(u32 mode, u32 arg1, u32 arg2, u32 arg3) {
    wr32(SP, mode); wr32(SP + 4, arg1); wr32(SP + 8, arg2); wr32(SP + 12, arg3);   /* arguments variables */
    SP -= 24;
    u32 r = spu_t_body(mode, arg1, arg2);
    SP += 24;
    return r;
}

/* 0x8003EE10 : _spu_write : envoie size octets de buf dans la mémoire du son, par DMA ou par le processeur ;
 * renvoie size */
static u32 _spu_write(u32 buf, u32 size) {
    SP -= 32;
    if (rd32(SPU_XFER_BY_IO) == 0) {
        CALL2(SPU_T, 2, (u32)rd16(SPU_XFER_ADDR) << spu_shift());
        CALL1(SPU_T, 1);
        CALL3(SPU_T, 3, buf, size);
    } else {
        CALL2(SPU_WRITE_IO, buf, size);
    }
    SP += 32;
    return size;
}

/* 0x8003EF00 : écrit un registre du SPU (index en demi-mots) ; une adresse est d'abord ramenée en unités du SPU */
static void spu_write_reg(u32 index, u32 value, u32 is_addr) {
    u32 reg = rd32(SPU_REGS_PTR) + 2 * index;
    if (is_addr) value >>= spu_shift();
    wr16(reg, (u16)value);
}

/* 0x8003EF48 : arrondit une adresse de la mémoire du son et la convertit en unités du SPU ; index >= 0 : l'écrit
 * dans ce registre et renvoie l'adresse ; -1 : renvoie les unités ; -2 : renvoie l'adresse arrondie */
static u32 spu_set_addr_reg(s32 index, u32 addr) {
    if (rd32(SPU_ALIGN_ON)) {
        u32 align = rd32(SPU_ALIGN);
        if (align && addr % align) addr = (addr + align) & ~rd32(SPU_ALIGN_MASK);   /* (align nul : break 7) */
    }
    u32 units = addr >> spu_shift();
    if (index == -2) return addr;
    if (index == -1) return units & 0xffff;
    wr16(rd32(SPU_REGS_PTR) + 2 * (u32)index, (u16)units);
    return addr;
}

/* 0x8003F088 : règle le bus du SPU pour l'écriture */
static void spu_set_delay_write(void) {
    u32 p = rd32(SPU_DELAY_PTR);
    wr32(p, (rd32(p) & 0xF0FFFFFFu) | 0x20000000u);
}

/* 0x8003F140 : installe la fonction de fin de transfert du DMA 4 (SPU) */
static u32 spu_set_dma_callback(u32 fn) {
    SP -= 24;
    u32 r = CALL2(DMA_CALLBACK, 4, fn);
    SP += 24;
    return r;
}

/* 0x8003F164 : SpuInit */
static u32 SpuInit(void) {
    SP -= 24;
    u32 r = CALL1(SPU_INIT, 0);
    SP += 24;
    return r;
}

/* 0x8003E9F4 : fin d'un transfert par DMA vers le SPU : remet le SPU hors mode DMA (attente bornée), puis appelle
 * la fonction installée ou signale l'événement */
static void spu_dma_done(void) {
    SP -= 24;
    if (rd32(SPU_DMA_READ) == 0) { CALL0(SPU_FW1TS); CALL0(SPU_FW1TS); CALL0(SPU_FW1TS); }
    u32 ctrl = spu_reg(0x1AA);
    wr16(ctrl, rd16(ctrl) & 0xffcf);
    spu_poll(ctrl, 0x30, 0);
    if (rd32(SPU_DMA_DONE_CB)) CALL1(rd32(SPU_DMA_DONE_CB), 0xF0000000u);
    else CALL2(DELIVER_EVENT, 0xF0000009u, 0x20);
    SP += 24;
}

/* 0x8003F210 : SpuSetMute (1 : son coupé, 0 : rétabli) ; renvoie on */
static u32 SpuSetMute(u32 on) {
    u32 ctrl = spu_reg(0x1AA);
    if (on == 0) wr16(ctrl, rd16(ctrl) | 0x4000);
    else if (on == 1) wr16(ctrl, rd16(ctrl) & 0xbfff);
    return on;
}

/* 0x8003F268 : SpuSetNoiseVoice : bruit sur les voix choisies (registres 0xCA/0xCB) */
static u32 SpuSetNoiseVoice(u32 on, u32 voices) {
    SP -= 24;
    u32 r = CALL4(SPU_SET_ANY_VOICE, on, voices, 0xCA, 0xCB);
    SP += 24;
    return r;
}

/* 0x8003F494 : SpuSetNoiseClock (0..63) ; renvoie l'horloge posée */
static u32 SpuSetNoiseClock(s32 clock) {
    if (clock < 0) clock = 0;
    else if (clock >= 64) clock = 63;
    u32 ctrl = spu_reg(0x1AA);
    wr16(ctrl, (rd16(ctrl) & 0xc0ff) | (u32)(clock & 0x3f) << 8);
    return (u32)clock;
}

/* 0x8003F4E4 : SpuSetKey : lance (on = 1) ou relâche (on = 0) les voix choisies (24 bits) ; en mode « touches
 * gardées », les écrit dans les copies qui seront envoyées à la prochaine image */
static void SpuSetKey(u32 on, u32 voices) {
    voices &= 0x00ffffff;
    u16 lo = (u16)voices, hi = (u16)(voices >> 16);
    int deferred = rd32(SPU_ENV_FLAGS) & 1;
    if (on == 1) {
        if (deferred) {
            wr16(SPU_KEYON_SHADOW, lo); wr16(SPU_KEYON_SHADOW + 2, hi);
            wr32(SPU_KEYS_PENDING, rd32(SPU_KEYS_PENDING) | 1);
            wr32(SPU_KEYS_ON, rd32(SPU_KEYS_ON) | voices);
            if (rd16(SPU_KEYOFF_SHADOW) & voices) wr16(SPU_KEYOFF_SHADOW, rd16(SPU_KEYOFF_SHADOW) & ~voices);
            if (rd16(SPU_KEYOFF_SHADOW + 2) & hi) wr16(SPU_KEYOFF_SHADOW + 2, rd16(SPU_KEYOFF_SHADOW + 2) & ~hi);
        } else {
            u32 spu = rd32(SPU_REGS_PTR);
            wr16(spu + 0x188, lo); wr16(spu + 0x18A, hi);
            wr32(SPU_VOICES_ON, rd32(SPU_VOICES_ON) | voices);
        }
    } else if (on == 0) {
        if (deferred) {
            wr16(SPU_KEYOFF_SHADOW, lo); wr16(SPU_KEYOFF_SHADOW + 2, hi);
            wr32(SPU_KEYS_PENDING, rd32(SPU_KEYS_PENDING) | 1);
            wr32(SPU_KEYS_ON, rd32(SPU_KEYS_ON) & ~voices);
            if (rd16(SPU_KEYON_SHADOW) & voices) wr16(SPU_KEYON_SHADOW, rd16(SPU_KEYON_SHADOW) & ~voices);
            if (rd16(SPU_KEYON_SHADOW + 2) & hi) wr16(SPU_KEYON_SHADOW + 2, rd16(SPU_KEYON_SHADOW + 2) & ~hi);
        } else {
            u32 spu = rd32(SPU_REGS_PTR);
            wr16(spu + 0x18C, lo); wr16(spu + 0x18E, hi);
            wr32(SPU_VOICES_ON, rd32(SPU_VOICES_ON) & ~voices);
        }
    }
}

/* 0x8003F6E0 : SpuSetKeyOnWithAttr : règle une voix puis la lance (attr : +0 bits des voix) */
static void SpuSetKeyOnWithAttr(u32 attr) {
    SP -= 24;
    CALL1(SPU_SET_VOICE_ATTR, attr);
    CALL2(SPU_SET_KEY, 1, rd32(attr));
    SP += 24;
}

/* 0x8003F7A8 : SpuWrite : envoie size octets (0x7EFF0 au plus) dans la mémoire du son ; renvoie la taille */
static u32 SpuWrite(u32 buf, u32 size) {
    SP -= 24;
    if (size > 0x7EFF0) size = 0x7EFF0;
    CALL2(SPU_WRITE, buf, size);
    if (rd32(SPU_DMA_DONE_CB) == 0) wr32(SPU_XFER_DONE, 0);
    SP += 24;
    return size;
}

/* 0x8003F808 : SpuSetTransferStartAddr ; renvoie l'adresse arrondie (0 si hors de la mémoire du son) */
static u32 SpuSetTransferStartAddr(u32 addr) {
    SP -= 24;
    if (addr - 0x1010 > 0x7EFE8) { SP += 24; return 0; }
    u32 units = CALL2(SPU_SET_ADDR_REG, (u32)-1, addr);
    wr16(SPU_XFER_ADDR, (u16)units);
    SP += 24;
    return (units & 0xffff) << spu_shift();
}

/* 0x8003F860 : SpuSetTransferMode (0 : DMA, 1 : processeur) */
static u32 SpuSetTransferMode(u32 mode) {
    u32 by_io = mode == 1;
    wr32(SPU_XFER_MODE, mode);
    wr32(SPU_XFER_BY_IO, by_io);
    return by_io;
}

/* 0x8003F894 : SpuWritePartly : comme SpuWrite, et avance l'adresse du prochain transfert */
static u32 SpuWritePartly(u32 buf, u32 size) {
    SP -= 32;
    if (size > 0x7EFF0) size = 0x7EFF0;
    u32 start = (u32)rd16(SPU_XFER_ADDR) << spu_shift();
    CALL2(SPU_WRITE, buf, size);
    wr16(SPU_XFER_ADDR, (u16)CALL2(SPU_SET_ADDR_REG, (u32)-1, start + size));
    if (rd32(SPU_DMA_DONE_CB) == 0) wr32(SPU_XFER_DONE, 0);
    SP += 32;
    return size;
}

/* 0x8003F920 : SpuIsTransferCompleted (flag 1 : attend la fin) ; renvoie 1 si le transfert est fini */
static u32 SpuIsTransferCompleted(u32 flag) {
    SP -= 32;
    if (rd32(SPU_XFER_MODE) == 1 || rd32(SPU_XFER_DONE) == 1) { SP += 32; return 1; }
    u32 done = CALL1(TEST_EVENT, rd32(SPU_DMA_EVENT));
    if (flag == 1) {
        while (done == 0) done = CALL1(TEST_EVENT, rd32(SPU_DMA_EVENT));
        done = 1;
    }
    if (done == 1) wr32(SPU_XFER_DONE, 1);
    SP += 32;
    return done;
}

/* 0x8003FD5C : SpuSetVoiceAttr : tous les champs de la voix (masque 0) */
static u32 SpuSetVoiceAttr(u32 attr) {
    SP -= 24;
    u32 r = CALL4(SPU_SET_VOICE_ATTR_, attr, 0, 23, 0);
    SP += 24;
    return r;
}

/* 0x8003E518 : installe la fin de transfert du DMA 4 et ouvre son événement (une seule fois) */
#define SPU_DMA_ON      0x8004FC04u   /* s32 : 1 quand la fonction du DMA 4 est installée */
#define SPU_SET_DMA_CB  0x8003F140u
#define SPU_DMA_HANDLER 0x8003E9F4u
static void spu_dma_open(void) {
    SP -= 24;
    if (rd32(SPU_DMA_ON) != 0) { SP += 24; return; }
    wr32(SPU_DMA_ON, 1);
    CALL0(ENTER_CRITICAL);
    CALL1(SPU_SET_DMA_CB, SPU_DMA_HANDLER);
    u32 ev = CALL4(OPEN_EVENT, 0xF0000009u, 0x20, 0x2000, 0);
    wr32(SPU_DMA_EVENT, ev);
    CALL1(ENABLE_EVENT, ev);
    CALL0(EXIT_CRITICAL);
    SP += 24;
}

/* 0x8003F184 : l'inverse : retire la fonction du DMA 4 et ferme l'événement */
static void spu_dma_close(void) {
    SP -= 24;
    if (rd32(SPU_DMA_ON) != 1) { SP += 24; return; }
    wr32(SPU_DMA_ON, 0);
    CALL0(ENTER_CRITICAL);
    wr32(SPU_DMA_DONE_CB, 0);
    wr32(SPU_DMA_DONE_CB2, 0);
    CALL1(SPU_SET_DMA_CB, 0);
    CALL1(CLOSE_EVENT, rd32(SPU_DMA_EVENT));
    CALL1(DISABLE_EVENT, rd32(SPU_DMA_EVENT));
    CALL0(EXIT_CRITICAL);
    SP += 24;
}

/* 0x8003E420 : _SpuInit(hot) : interruptions, remise à zéro du SPU, DMA, puis état de la libspu à zéro */
#define SPU_INIT_HW      0x8003E594u
#define SPU_DMA_OPEN     0x8003E518u
#define SPU_WRITE_REG    0x8003EF00u
#define SPU_VOICE_ADSR   0x8004F7D0u   /* 24 x u16 : réglage gardé par voix (0xC000 au départ) */
#define SPU_REVERB_ADDR  0x8004FC70u   /* adresse de la zone de travail de l'écho */
#define SPU_REVERB_KEEP  0x8004F7B0u
static void _SpuInit(u32 hot) {
    SP -= 24;
    CALL0(RESET_CALLBACK);
    CALL1(SPU_INIT_HW, hot);
    if (hot == 0) for (int i = 0; i < 24; i++) wr16(SPU_VOICE_ADSR + 2 * i, 0xC000);
    CALL0(SPU_DMA_OPEN);
    u32 reverb = rd32(SPU_REVERB_ADDR);
    wr32(0x8004F7A8u, 0); wr32(0x8004F7ACu, 0); wr32(0x8004F7B8u, 0);
    wr16(0x8004F7BCu, 0); wr16(0x8004F7BEu, 0);
    wr32(0x8004F7C0u, 0); wr32(0x8004F7C4u, 0);
    wr32(SPU_REVERB_KEEP, reverb);
    CALL3(SPU_WRITE_REG, 0xD1, reverb, 0);          /* registre 0x1A2 : début de la zone de l'écho */
    wr32(0x8004FC64u, 0); wr32(0x8004FC68u, 0); wr32(0x8004FC6Cu, 0);
    wr32(SPU_XFER_MODE, 0);
    wr32(SPU_XFER_BY_IO, 0);
    wr32(SPU_VOICES_ON, 0);
    wr32(SPU_KEYS_PENDING, 0);
    wr32(SPU_KEYS_ON, 0);
    wr32(SPU_ENV_FLAGS, 0);
    SP += 24;
}

/* 0x8003F28C : _SpuSetAnyVoice : allume (on = 1) ou éteint (on = 0) un réglage par voix (24 bits) réparti sur deux
 * registres du SPU (reg_lo : voix 0-15, reg_hi : voix 16-23) ; en mode « touches gardées », dans les copies des
 * registres. Renvoie les bits de toutes les voix ainsi réglées (avant le changement pour on hors de 0/1). */
#define SPU_REG_SHADOW 0x80058CD0u   /* copies des registres du SPU (mode « touches gardées ») */
static u32 _SpuSetAnyVoice(u32 on, u32 voices, u32 reg_lo, u32 reg_hi) {
    int deferred = rd32(SPU_ENV_FLAGS) & 1;
    u32 base = deferred ? SPU_REG_SHADOW : rd32(SPU_REGS_PTR);
    u32 hi_addr = base + 2 * reg_hi, lo_addr = base + 2 * reg_lo;
    u32 bits = (u32)(rd16(hi_addr) & 0xff) << 16;
    bits |= rd16(lo_addr);
    if (on != 0 && on != 1) return bits & 0x00ffffff;
    u32 hi = (voices >> 16) & 0xff;
    if (on == 1) {
        wr16(lo_addr, rd16(lo_addr) | voices);
        wr16(hi_addr, rd16(hi_addr) | hi);
        bits |= voices & 0x00ffffff;
    } else {
        wr16(lo_addr, rd16(lo_addr) & ~voices);
        wr16(hi_addr, rd16(hi_addr) & ~hi);
        bits &= ~(voices & 0x00ffffff);
    }
    if (deferred)                                   /* registre à renvoyer à la prochaine image */
        wr32(SPU_KEYS_PENDING, rd32(SPU_KEYS_PENDING) | 1u << (((s32)reg_lo - 198) >> 1 & 31));
    return bits & 0x00ffffff;
}
static void _SpuSetAnyVoice_(void) { V0 = _SpuSetAnyVoice(A0, A1, A2, A3); }

/* volume principal d'un côté : direct (mode 0 ou mode non demandé) sur 15 bits, ou balayage (modes 1..7 : bits
 * 15-12 = 0x8..0xE) avec une valeur bornée à 0..127 */
static u16 spu_master_volume(u32 vol, u32 mode_field, int use_mode) {
    u32 sweep = 0;
    if (use_mode) {
        u32 mode = (u32)(s32)rds16(mode_field);
        if (mode >= 1 && mode < 8) sweep = 0x8000 + 0x1000 * (mode - 1);
    }
    if (!sweep) return rd16(vol) & 0x7fff;
    s32 v = rds16(vol);
    if (v >= 128) v = 127;
    else if (v < 0) v = 0;
    return (u16)(sweep | (v & 0x7fff));
}

/* met un bit du registre de contrôle du SPU selon un booléen */
static void spu_ctrl_bit(u32 bit, u32 on) {
    u32 ctrl = spu_reg(0x1AA);
    wr16(ctrl, on ? rd16(ctrl) | bit : rd16(ctrl) & ~bit);
}

/* 0x8003F9C8 : SpuSetCommonAttr : volume principal, volumes et réglages du CD et de l'entrée externe, selon le
 * masque (+0 ; 0 = tout). attr : +4/+6 volume principal, +8/+10 son mode, +16/+18 volume du CD, +20 écho du CD,
 * +24 CD en marche, +28/+30 volume externe, +32 écho externe, +36 entrée externe en marche */
static void SpuSetCommonAttr(u32 attr) {
    u32 mask = rd32(attr);
    int all = mask == 0;
    #define WANT(bit) (all || (mask & (bit)))
    if (WANT(0x1)) wr16(spu_reg(0x180), spu_master_volume(attr + 4, attr + 8, WANT(0x4)));
    if (WANT(0x2)) wr16(spu_reg(0x182), spu_master_volume(attr + 6, attr + 10, WANT(0x8)));
    if (WANT(0x40))  wr16(spu_reg(0x1B0), rd16(attr + 16));
    if (WANT(0x80))  wr16(spu_reg(0x1B2), rd16(attr + 18));
    if (WANT(0x400)) wr16(spu_reg(0x1B4), rd16(attr + 28));
    if (WANT(0x800)) wr16(spu_reg(0x1B6), rd16(attr + 30));
    if (WANT(0x100))  spu_ctrl_bit(0x4, rd32(attr + 20));
    if (WANT(0x200))  spu_ctrl_bit(0x1, rd32(attr + 24));
    if (WANT(0x1000)) spu_ctrl_bit(0x8, rd32(attr + 32));
    if (WANT(0x2000)) spu_ctrl_bit(0x2, rd32(attr + 36));
    #undef WANT
}
static void SpuSetCommonAttr_(void) { SpuSetCommonAttr(A0); }

/* ------------------------------------------------------------------ libcd */
#define CD_SYNC_CB      0x80050184u   /* fonction appelée à la fin d'une commande (CdSyncCallback) */
#define CD_READY_CB     0x80050188u   /* fonction appelée quand une donnée est prête (CdReadyCallback) */
#define CD_STATUS       0x80050194u   /* u8 : dernier état du lecteur (bit 4 : capot ouvert) */
#define CD_LAST_POS     0x800501A0u   /* position (CdlLOC) de la dernière commande */
#define CD_MODE         0x800501A4u   /* u8 : mode du lecteur */
#define CD_RING_ADDR    0x8005AE90u   /* anneau de lecture en continu (StSetRing) : adresse, */
#define CD_RING_SIZE    0x8005AEA0u   /*   taille */
#define CD_SYNC_IMPL    0x80041934u
#define CD_FLUSH_IMPL   0x800420A4u
#define ST_CLEAR_RING   0x8004387Cu

/* 0x80040948 / 0x80040998 : fonctions par défaut du lecteur : événement « fini » (0x20) ou « donnée prête » (0x40) */
static u32 cd_def_sync(void)  { SP -= 24; u32 r = CALL2(DELIVER_EVENT, 0xF0000003u, 0x20); SP += 24; return r; }
static u32 cd_def_data(void)  { SP -= 24; u32 r = CALL2(DELIVER_EVENT, 0xF0000003u, 0x40); SP += 24; return r; }

/* 0x800409C0 / 0x800409D0 / 0x800409F0 */
static u32 CdStatus(void)  { return rd8(CD_STATUS); }
static u32 CdMode(void)    { return rd8(CD_MODE); }
static u32 CdLastPos(void) { return CD_LAST_POS; }



/* 0x80040A6C / 0x80040B2C : CdFlush, CdSync (arguments transmis) */
static u32 CdFlush(void) { SP -= 24; u32 r = CALL0(CD_FLUSH_IMPL); SP += 24; return r; }
static u32 CdSync(void)  { SP -= 24; u32 r = CALL0(CD_SYNC_IMPL);  SP += 24; return r; }

/* 0x80040B4C / 0x80040B64 : CdSyncCallback, CdReadyCallback : posent la fonction, renvoient l'ancienne */
static u32 CdSyncCallback(u32 fn)  { u32 old = rd32(CD_SYNC_CB);  wr32(CD_SYNC_CB, fn);  return old; }
static u32 CdReadyCallback(u32 fn) { u32 old = rd32(CD_READY_CB); wr32(CD_READY_CB, fn); return old; }





/* 0x80040640 : StSetRing : anneau de la lecture en continu (adresse, taille en secteurs), puis le vide */
static u32 StSetRing(u32 addr, u32 size) {
    SP -= 24;
    wr32(CD_RING_ADDR, addr);
    wr32(CD_RING_SIZE, size);
    u32 r = CALL0(ST_CLEAR_RING);
    SP += 24;
    return r;
}

/* ------------------------------------------------------------------ rendu 3D (routines en assembleur du jeu)
 * Listes de faces : chaque face donne ses sommets par index (16 bits, sommets de 8 octets : x, y, z en s16 pour
 * lwc2), son code de primitive (+3), sa texture (+4 : UV0 + CLUT, +8 : UV1 + page, +12 : UV2) et ses normales
 * (index dans la table des normales, 8 octets chacune). Les routines projettent les trois sommets (RTPT), sautent
 * les faces en erreur ou vues de dos (NCLIP), éclairent au besoin, et chaînent la primitive dans la table d'ordre à
 * l'entrée ((OTZ - zoff) >> shift). Arguments sur la pile : nombre de faces, décalage, vue (+4 table d'ordre,
 * +8 zoff). */
#define RENDER_SEMI_TRANS 0x8005AAE8u   /* s32 : 1 -> primitives semi-transparentes (bit 1 du code) */

#define GTE_RTPT  0x0280030u
#define GTE_NCLIP 0x1400006u
#define GTE_AVSZ3 0x158002Du
#define GTE_NCCS  0x108041Bu
#define GTE_NCCT  0x118043Fu
#define GTE_RGBC  6
#define GTE_OTZ   7
#define GTE_SXY0  12
#define GTE_RGB0  20
#define GTE_RGB2  22
#define GTE_MAC0  24
#define GTE_FLAG  31

/* charge les trois vecteurs V0..V2 du GTE (8 octets chacun) */
static void gte_load_v(int n, u32 v) { gte_load(2 * n, v); gte_load(2 * n + 1, v + 4); }

/* code de la primitive : celui de la face, avec le bit « semi-transparent » demandé par le rendu */
static u32 render_code(u32 face) { return ((u32)(s32)rds8(face + 3) | rd32(RENDER_SEMI_TRANS) << 1) & 0xff; }

/* projette les trois sommets déjà chargés ; 1 si la face est à dessiner (pas d'erreur, vue de face) */
static int render_visible(void) {
    if ((s32)gte_read_ctrl(GTE_FLAG) < 0) return 0;
    gte_command(GTE_NCLIP);
    return (s32)gte_read_data(GTE_MAC0) > 0;
}

/* entrée de la table d'ordre pour la profondeur moyenne (OTZ) ; à lire après AVSZ3 */
static u32 render_ot_entry(u32 view, u32 shift) {
    u32 z = (gte_read_data(GTE_OTZ) - rd32(view + 8)) >> (shift & 31);
    return rd32(view + 4) + 4 * (z & 0xffff);
}

/* chaîne la primitive p (len mots après l'en-tête) en tête de l'entrée ot */
static void render_link(u32 ot, u32 p, u32 len) {
    u32 next = rd32(ot);
    wr32(p, len << 24 | (next & 0x00ffffff));
    wr32(ot, (next & 0xff000000) | (p & 0x00ffffff));
}

/* 0x800392C4 : quadrilatère ombré sans texture (POLY_G4, 9 mots) ; mêmes registres que poly_gt4_set (prims.c) :
 * a0 = primitive, a1 = face, t0..t3 = sommets projetés ; rend a0 avancé */
static void poly_g4_set(void) {
    u32 p = A0, f = A1, v0 = T0, v1 = T1, v2 = T2, v3 = P->cpu.r[11];
    wr8(v0 + 15, rd8(f + 19));                       /* code dans la couleur du 1er sommet */
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 16, rd32(v1 + 16)); wr32(p + 24, rd32(v2 + 16)); wr32(p + 32, rd32(v3 + 16));
    u32 ot = rd32(f + 20), next = rd32(ot);
    wr32(ot, p & 0x00ffffff);
    wr32(p + 4, rd32(v0 + 12)); wr32(p + 12, rd32(v1 + 12)); wr32(p + 20, rd32(v2 + 12)); wr32(p + 28, rd32(v3 + 12));
    wr32(p, next | 8u << 24);
    A0 = p + 36;
}

/* 0x80039958 : triangles texturés sans éclairage (faces de 28 octets : +20 index des sommets 0 et 1, +24 du
 * sommet 2, +16 couleur) -> POLY_FT3 ; renvoie la primitive suivante */
static u32 render_ft3(u32 face, u32 verts, u32 prim, u32 n, u32 shift, u32 view) {
    for (; n; n--, face += 28) {
        u32 idx = rd32(face + 20);
        gte_load_v(0, verts + 8 * (idx & 0xffff));
        gte_load_v(1, verts + 8 * (idx >> 16));
        gte_load_v(2, verts + 8 * rd16(face + 24));
        gte_command(GTE_RTPT);
        gte_write_data(GTE_RGB2, (render_code(face) & 0xfe) << 24 | (rd32(face + 16) & 0x00ffffff));
        wr32(prim + 12, rd32(face + 4)); wr32(prim + 20, rd32(face + 8)); wr32(prim + 28, rd32(face + 12));
        if (!render_visible()) continue;
        gte_command(GTE_AVSZ3);
        render_link(render_ot_entry(view, shift), prim, 7);
        wr32(prim + 4, gte_read_data(GTE_RGB2));
        wr32(prim + 8, gte_read_data(GTE_SXY0)); wr32(prim + 16, gte_read_data(GTE_SXY0 + 1));
        wr32(prim + 24, gte_read_data(GTE_SXY0 + 2));
        prim += 32;
    }
    return prim;
}

/* 0x80039C28 : triangles texturés éclairés par une normale (faces de 24 octets : +16 index du sommet 0 (haut) et
 * de la normale (bas), +20 index des sommets 1 et 2) -> POLY_FT3 éclairé (NCCS, couleur de base gris moyen) */
static u32 render_ft3_lit(u32 face, u32 verts, u32 normals, u32 prim, u32 n, u32 shift, u32 view) {
    for (; n; n--, face += 24) {
        u32 a = rd32(face + 16), b = rd32(face + 20);
        gte_load_v(0, verts + 8 * (a >> 16));
        gte_load_v(1, verts + 8 * (b & 0xffff));
        gte_load_v(2, verts + 8 * (b >> 16));
        gte_command(GTE_RTPT);
        gte_write_data(GTE_RGBC, render_code(face) << 24 | 0x808080);
        wr32(prim + 12, rd32(face + 4)); wr32(prim + 20, rd32(face + 8)); wr32(prim + 28, rd32(face + 12));
        if (!render_visible()) continue;
        gte_command(GTE_AVSZ3);
        gte_load_v(0, normals + 8 * (a & 0xffff));
        u32 ot = render_ot_entry(view, shift);
        gte_command(GTE_NCCS);
        render_link(ot, prim, 7);
        wr32(prim + 8, gte_read_data(GTE_SXY0)); wr32(prim + 16, gte_read_data(GTE_SXY0 + 1));
        wr32(prim + 24, gte_read_data(GTE_SXY0 + 2));
        wr32(prim + 4, gte_read_data(GTE_RGB2));
        prim += 32;
    }
    return prim;
}

/* 0x8003A1DC : triangles texturés éclairés par sommet (faces de 28 octets : +16/+20/+24 index d'un sommet (haut)
 * et de sa normale (bas)) -> POLY_GT3 (NCCT) */
static u32 render_gt3_lit(u32 face, u32 verts, u32 normals, u32 prim, u32 n, u32 shift, u32 view) {
    for (; n; n--, face += 28) {
        u32 a = rd32(face + 16), b = rd32(face + 20), c = rd32(face + 24);
        gte_load_v(0, verts + 8 * (a >> 16));
        gte_load_v(1, verts + 8 * (b >> 16));
        gte_load_v(2, verts + 8 * (c >> 16));
        gte_command(GTE_RTPT);
        gte_write_data(GTE_RGBC, render_code(face) << 24 | 0x808080);
        if (!render_visible()) continue;
        gte_command(GTE_AVSZ3);
        gte_load_v(0, normals + 8 * (a & 0xffff));
        gte_load_v(1, normals + 8 * (b & 0xffff));
        gte_load_v(2, normals + 8 * (c & 0xffff));
        u32 ot = render_ot_entry(view, shift);
        gte_command(GTE_NCCT);
        render_link(ot, prim, 9);
        wr32(prim + 12, rd32(face + 4)); wr32(prim + 24, rd32(face + 8)); wr32(prim + 36, rd32(face + 12));
        for (int i = 0; i < 3; i++) {
            wr32(prim + 8 + 12 * i, gte_read_data(GTE_SXY0 + i));
            wr32(prim + 4 + 12 * i, gte_read_data(GTE_RGB0 + i));
        }
        prim += 40;
    }
    return prim;
}

/* ------------------------------------------------------------------ adaptateurs */
static void pad_hook_(void)          { V0 = pad_hook(); }
static void card_hook_(void)         { V0 = card_hook(A0, A1, A2, A3); }
static void pad_vblank_handler_(void){ V0 = pad_vblank_handler(); }
static void pad_vblank_test_(void)   { V0 = pad_vblank_test(); }
static void StartPAD_(void)          { V0 = StartPAD(); }
static void ResetCallback_(void)     { V0 = ResetCallback(); }
static void InterruptCallback_(void) { V0 = InterruptCallback(A0, A1); }
static void DMACallback_(void)       { V0 = DMACallback(A0, A1); }
static void CheckCallback_(void)     { V0 = CheckCallback(); }
static void SetIntrMask_(void)       { V0 = SetIntrMask(A0); }
static void setIntr_(void)           { V0 = setIntr(A0, A1); }
static void memclr_(void)            { memclr(A0, A1); }
static void startIntrVSync_(void)    { V0 = startIntrVSync(); }
static void trapVSync_(void)         { trapVSync(); }
static void startIntrDMA_(void)      { V0 = startIntrDMA(); }
static void trapDMA_(void)           { trapDMA(); }
static void setDMA_(void)            { V0 = setDMA(A0, A1); }
static void SetVideoMode_(void)      { V0 = SetVideoMode(A0); }
static void GetVideoMode_(void)      { V0 = GetVideoMode(); }
static void return_zero_(void)       { V0 = return_zero(); }
static void spu_write_reg_(void)     { spu_write_reg(A0, A1, A2); }
static void spu_set_dma_callback_(void) { V0 = spu_set_dma_callback(A0); }
static void SpuInit_(void)           { V0 = SpuInit(); }
static void spu_dma_done_(void)      { spu_dma_done(); }

static void _spu_init_(void)         { V0 = _spu_init(A0); }
static void _spu_writeByIO_(void)    { _spu_writeByIO(A0, A1); }
static void _spu_t_(void)            { V0 = _spu_t(A0, A1, A2, A3); }
static void _spu_write_(void)        { V0 = _spu_write(A0, A1); }
static void spu_set_addr_reg_(void)  { V0 = spu_set_addr_reg((s32)A0, A1); }
static void spu_set_delay_write_(void) { spu_set_delay_write(); }
static void SpuSetMute_(void)        { V0 = SpuSetMute(A0); }
static void SpuSetNoiseVoice_(void)  { V0 = SpuSetNoiseVoice(A0, A1); }
static void SpuSetNoiseClock_(void)  { V0 = SpuSetNoiseClock((s32)A0); }
static void SpuSetKey_(void)         { SpuSetKey(A0, A1); }
static void SpuSetKeyOnWithAttr_(void) { SpuSetKeyOnWithAttr(A0); }
static void SpuWrite_(void)          { V0 = SpuWrite(A0, A1); }
static void SpuSetTransferStartAddr_(void) { V0 = SpuSetTransferStartAddr(A0); }
static void SpuSetTransferMode_(void) { V0 = SpuSetTransferMode(A0); }
static void SpuWritePartly_(void)    { V0 = SpuWritePartly(A0, A1); }
static void SpuIsTransferCompleted_(void) { V0 = SpuIsTransferCompleted(A0); }
static void SpuSetVoiceAttr_(void)   { V0 = SpuSetVoiceAttr(A0); }
static void cd_def_sync_(void)       { V0 = cd_def_sync(); }
static void cd_def_data_(void)       { V0 = cd_def_data(); }
static void CdStatus_(void)          { V0 = CdStatus(); }
static void CdMode_(void)            { V0 = CdMode(); }
static void CdLastPos_(void)         { V0 = CdLastPos(); }
static void CdFlush_(void)           { V0 = CdFlush(); }
static void CdSync_(void)            { V0 = CdSync(); }
static void CdSyncCallback_(void)    { V0 = CdSyncCallback(A0); }
static void CdReadyCallback_(void)   { V0 = CdReadyCallback(A0); }
static void StSetRing_(void)         { V0 = StSetRing(A0, A1); }

static void poly_g4_set_(void)    { poly_g4_set(); }
static void render_ft3_(void)     { V0 = render_ft3(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void render_ft3_lit_(void) { V0 = render_ft3_lit(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void render_gt3_lit_(void) { V0 = render_gt3_lit(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void EnterCriticalSection_(void) { V0 = EnterCriticalSection(); }
static void ExitCriticalSection_(void)  { V0 = ExitCriticalSection(); }
static void patch_pad_(void)         { patch_pad(); }
static void patch_card_(void)        { V0 = patch_card(); }
static void ResetCallback_impl_(void) { V0 = ResetCallback_impl(); }
static void InitPAD_(void)           { V0 = InitPAD(A0, A1, A2, A3); }
static void card_start_(void)        { V0 = card_start(A0, A1, A2, A3); }
static void add_driver_(void)        { add_driver(); }
static void pad_intr_install_(void)  { V0 = pad_intr_install(); }
static void spu_dma_open_(void)      { spu_dma_open(); }
static void spu_dma_close_(void)     { spu_dma_close(); }
static void _SpuInit_(void)          { _SpuInit(A0); }

const GameFn game_main_e[] = {
    /* BIOS */
    { 0x8003CB1C, 4, 0x0088D363, InitHeap_,        "InitHeap",        OUT_V0, 28 },
    { 0x8003CB2C, 4, 0x37DD5722, FlushCache_,      "FlushCache",      OUT_V0, 1459 },
    { 0x8003CB3C, 4, 0xACD842F3, GPU_cw_,          "GPU_cw",          OUT_V0, 52 },
    { 0x8003CB64, 4, 0x747F0DD8, CdRemove_,        "CdRemove",        OUT_V0, 530 },
    { 0x8003CB7C, 4, 0xAFC8BE1E, OpenEvent_,       "OpenEvent",       OUT_V0, 113 },
    { 0x8003CB8C, 4, 0x6362BE80, CloseEvent_,      "CloseEvent",      OUT_V0, 25 },
    { 0x8003CB9C, 4, 0x2147B9FD, TestEvent_,       "TestEvent",       OUT_V0, 29 },
    { 0x8003CBAC, 4, 0x2B82B0E4, EnableEvent_,     "EnableEvent",     OUT_V0, 30 },
    { 0x8003F200, 4, 0xE728B07A, DisableEvent_,    "DisableEvent",    OUT_V0, 28 },
    { 0x8003E3F0, 4, 0x76E8ACB2, DeliverEvent_,    "DeliverEvent",    OUT_V0, 235 },
    { 0x8003CBEC, 4, 0x1FD98FAB, SetCustomExit_,   "SetCustomExitFromException", OUT_V0, 18 },
    { 0x8003CC1C, 4, 0xBBC5F1AB, open_,            "open",            OUT_V0, 412 },
    { 0x8003E400, 4, 0x5F756E5F, AddDrv_,          "AddDrv",          OUT_V0, 2168 },
    { 0x8003CFB4, 4, 0x42B393FD, InitPAD_bios_,    "InitPAD_bios",    OUT_V0, 10044 },
    { 0x8003CFC4, 4, 0x8E199363, StartPAD_bios_,   "StartPAD_bios",   OUT_V0, 708 },
    { 0x8003CC9C, 4, 0x74614A3B, ChangeClearPad_,  "ChangeClearPad",  OUT_V0, 21 },
    { 0x8003CCAC, 8, 0xDACDB662, ChangeClearRCnt_, "ChangeClearRCnt", OUT_V0, 23 },
    { 0x8003CFF4, 4, 0xE16E11CF, SysEnqIntRP_,     "SysEnqIntRP",     OUT_V0, 24 },
    { 0x8003D004, 4, 0x2DC41151, SysDeqIntRP_,     "SysDeqIntRP",     OUT_V0, 60 },
    /* libapi : manettes, cartes */
    { 0x8003D014, 5, 0xF4E86AA7, pad_hook_,          "pad_hook",           OUT_V0, 9 },
    { 0x8003D104, 10, 0x82FBAA4F, card_hook_,        "card_hook",          OUT_V0, 18 },
    { 0x8003CF0C, 26, 0xB33E6030, pad_vblank_handler_, "pad_vblank_handler", OUT_V0, 98 },
    { 0x8003CF74, 16, 0xE37731F4, pad_vblank_test_,  "pad_vblank_test",    OUT_V0, 16 },
    { 0x8003CDF4, 12, 0xF6B88A85, StartPAD_,         "StartPAD",           OUT_V0, 750 },
    /* libetc */
    { 0x8003C014, 12, 0xD9F278B8, ResetCallback_,     "ResetCallback",     OUT_V0, 914 },
    { 0x8003C044, 12, 0xA8786292, InterruptCallback_, "InterruptCallback", OUT_V0, 70 },
    { 0x8003C074, 12, 0x3AE64CEC, DMACallback_,       "DMACallback",       OUT_V0, 36 },
    { 0x8003C168, 4, 0x0E48C94C, CheckCallback_,   "CheckCallback",   OUT_V0, 4 },
    { 0x8003C190, 7, 0xF0133502, SetIntrMask_,     "SetIntrMask",     OUT_V0, 7 },
    { 0x8003C470, 85, 0xEACACB7F, setIntr_,        "setIntr",         OUT_V0, 58 },
    { 0x8003C6F8, 11, 0x2AB7E9A7, memclr_,         "memclr",          0, 4207 },
    { 0x8003C820, 11, 0x2AB7E9A7, memclr_,         "memclr2",         0, 39 },
    { 0x8003CAC8, 11, 0x2AB7E9A7, memclr_,         "memclr3",         0, 39 },
    { 0x8003C724, 22, 0x1BD81391, startIntrVSync_, "startIntrVSync",  OUT_V0, 182 },
    { 0x8003C77C, 30, 0xA4459BD5, trapVSync_,      "trapVSync",       0, 84 },
    { 0x8003C84C, 20, 0x9CECD02B, startIntrDMA_,   "startIntrDMA",    OUT_V0, 129 },
    { 0x8003C89C, 97, 0xFAFE970D, trapDMA_,        "trapDMA",         0, 3921 },
    { 0x8003CA20, 42, 0x8BB2539A, setDMA_,         "setDMA",          OUT_V0, 24 },
    { 0x8003CAF4, 6, 0x54D982DD, SetVideoMode_,    "SetVideoMode",    OUT_V0, 6 },
    { 0x8003CB0C, 4, 0x1A1AD0E4, GetVideoMode_,    "GetVideoMode",    OUT_V0, 4 },
    { 0x8003E24C, 2, 0xE38BCEA5, return_zero_,     "return_zero",     OUT_V0, 2 },
    /* libspu */
    { 0x8003EF00, 18, 0xA1829C32, spu_write_reg_,  "spu_write_reg",   0, 11 },
    { 0x8003F140, 9, 0xA011D038, spu_set_dma_callback_, "spu_set_dma_callback", OUT_V0, 48 },
    { 0x8003F164, 8, 0xB7C7F7B6, SpuInit_,         "SpuInit",         OUT_V0, 48340 },
    { 0x8003E9F4, 52, 0x6A1C67EA, spu_dma_done_,   "spu_dma_done",    0, 11122 },
    { 0x8003E594, 165, 0x274A25CB, _spu_init_,     "_spu_init",       OUT_V0, 47550 },
    { 0x8003E828, 115, 0x67BB2064, _spu_writeByIO_, "_spu_writeByIO", 0, 14581 },
    { 0x8003EB80, 164, 0x7480352C, _spu_t_,        "_spu_t",          OUT_V0, 52 },
    { 0x8003EE10, 34, 0xCC492516, _spu_write_,     "_spu_write",      OUT_V0, 187 },
    { 0x8003EF48, 41, 0xC736E98F, spu_set_addr_reg_, "spu_set_addr_reg", OUT_V0, 28 },
    { 0x8003F088, 11, 0xE1868E2A, spu_set_delay_write_, "spu_set_delay_write", 0, 11 },
    { 0x8003F210, 22, 0x1E53CF0F, SpuSetMute_,     "SpuSetMute",      OUT_V0, 11 },
    { 0x8003F268, 9, 0x107C7129, SpuSetNoiseVoice_, "SpuSetNoiseVoice", OUT_V0, 59 },
    { 0x8003F494, 20, 0xB51E6A85, SpuSetNoiseClock_, "SpuSetNoiseClock", OUT_V0, 17 },
    { 0x8003F4E4, 127, 0x1C4F21CF, SpuSetKey_,     "SpuSetKey",       0, 27 },
    { 0x8003F6E0, 13, 0x272C0D94, SpuSetKeyOnWithAttr_, "SpuSetKeyOnWithAttr", 0, 498 },
    { 0x8003F7A8, 24, 0xFFDF4207, SpuWrite_,       "SpuWrite",        OUT_V0, 209 },
    { 0x8003F808, 22, 0xFF89AB29, SpuSetTransferStartAddr_, "SpuSetTransferStartAddr", OUT_V0, 49 },
    { 0x8003F860, 13, 0xABD0B09F, SpuSetTransferMode_, "SpuSetTransferMode", OUT_V0, 9 },
    { 0x8003F894, 35, 0x1A254ADB, SpuWritePartly_, "SpuWritePartly",  OUT_V0, 248 },
    { 0x8003F920, 42, 0xAA76E2D2, SpuIsTransferCompleted_, "SpuIsTransferCompleted", OUT_V0, 60 },
    { 0x8003FD5C, 10, 0xC9D319BA, SpuSetVoiceAttr_, "SpuSetVoiceAttr", OUT_V0, 746 },
    /* libcd */
    { 0x80040948, 10, 0x4ECFB293, cd_def_sync_,    "cd_def_sync",     OUT_V0, 245 },
    { 0x80040998, 10, 0x61CB428E, cd_def_data_,    "cd_def_data",     OUT_V0, 245 },
    { 0x800409C0, 4, 0xD8447F66, CdStatus_,        "CdStatus",        OUT_V0, 4 },
    { 0x800409D0, 4, 0xCC6D4962, CdMode_,          "CdMode",          OUT_V0, 4 },
    { 0x800409F0, 4, 0xDAE3E38C, CdLastPos_,       "CdLastPos",       OUT_V0, 4 },
    { 0x80040A6C, 8, 0x10B95E22, CdFlush_,         "CdFlush",         OUT_V0, 43 },
    { 0x80040B2C, 8, 0x4CC6F5EE, CdSync_,          "CdSync",          OUT_V0, 149 },
    { 0x80040B4C, 6, 0xB748D8D3, CdSyncCallback_,  "CdSyncCallback",  OUT_V0, 6 },
    { 0x80040B64, 6, 0x6174A8B9, CdReadyCallback_, "CdReadyCallback", OUT_V0, 6 },
    { 0x80040640, 12, 0x16D9FD82, StSetRing_,      "StSetRing",       OUT_V0, 474 },
    { 0x8003CBFC, 4, 0xAFB343DA, EnterCriticalSection_, "EnterCriticalSection", OUT_V0, 208 },
    { 0x8003CC0C, 4, 0x867BF728, ExitCriticalSection_,  "ExitCriticalSection",  OUT_V0, 197 },
    { 0x8003D03C, 26, 0x9D5D78F4, patch_pad_,        "patch_pad",          0,      1737 },
    { 0x8003D12C, 31, 0xB31EACB3, patch_card_,       "patch_card",         OUT_V0, 1913 },
    { 0x8003C1AC, 55, 0x6B2D350C, ResetCallback_impl_, "ResetCallback_impl", OUT_V0, 902 },
    { 0x8003CD68, 35, 0xFC96C580, InitPAD_,          "InitPAD",            OUT_V0, 12733 },
    { 0x8003D0A4, 24, 0x8FC1D066, card_start_,       "card_start",         OUT_V0, 1955 },
    { 0x8003D1C4, 14, 0xABC0DECA, add_driver_,       "add_driver",         0,      2586 },
    { 0x8003CE54, 32, 0x167F379E, pad_intr_install_, "pad_intr_install",   OUT_V0, 506 },
    { 0x8003E518, 31, 0x127C1CC2, spu_dma_open_,     "spu_dma_open",       0,      591 },
    { 0x8003F184, 31, 0xE2D7AD44, spu_dma_close_,    "spu_dma_close",      0,      361 },
    { 0x8003E420, 62, 0x96B2C60E, _SpuInit_,         "_SpuInit",           0,      48332 },
    /* rendu 3D */
    { 0x800392C4, 29, 0x191E542A, poly_g4_set_,      "poly_g4_set",        OUT_A0, 29 },
    { 0x80039958, 91, 0x13F119D6, render_ft3_,       "render_ft3",         OUT_V0, 724 },
    { 0x80039C28, 92, 0x309F3067, render_ft3_lit_,   "render_ft3_lit",     OUT_V0, 162 },
    { 0x8003A1DC, 109, 0xC299BD95, render_gt3_lit_,  "render_gt3_lit",     OUT_V0, 665 },
    /* port série, libspu (suite) */
    { 0x8003D804, 325, 0xE34BB5C5, _sio_control_,     "_sio_control",       OUT_V0, 53 },
    { 0x8003DD18, 31, 0x8A04E364, sio_intr_test_,     "sio_intr_test",      OUT_V0, 12 },
    { 0x8003E12C, 72, 0x50207CE1, _sio_init_,         "_sio_init",          OUT_V0, 129 },
    { 0x8003F28C, 130, 0xBB46FF6C, _SpuSetAnyVoice_,  "_SpuSetAnyVoice",    OUT_V0, 50 },
    { 0x8003F9C8, 229, 0x5158E8A8, SpuSetCommonAttr_, "SpuSetCommonAttr",   0,      134 },
    { 0 } };
