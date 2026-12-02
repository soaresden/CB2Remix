/* Overlay MODE_SEL.BIN (écran de choix du mode) : texte « Press X Button or Start Button », échange par le câble
 * de liaison, et lecteur de film (séquences .STR du CD) : boucle de décodage façon exemple de Sony (DECENV, strNext,
 * strNextVlc, strCallback) et bibliothèque de décompression d'images de Sony (libpress : DecDCT*, MDEC_*), dont les
 * noms viennent de ses messages de débogage (« MDEC_in_sync », « MDEC_rest:bad option(%d) »). */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions de l'exe */
#define MALLOC          0x8001F270u   /* réserve dans le tas de l'exe */
#define GET_DISP_BUFFER 0x8002E228u   /* numéro du tampon d'affichage (0/1) */
#define GET_TPAGE       0x80028B0Cu
#define GET_CLUT        0x80028BDCu
#define GET_GRAPH_TYPE  0x800297A0u
#define CLEAR_IMAGE     0x80029A4Cu
#define LOAD_IMAGE      0x80029B7Cu
#define RESET_CALLBACK  0x8003C014u   /* libetc (par la table des interruptions) */
#define DMA_CALLBACK    0x8003C074u   /* libetc : DMACallback(canal, fonction) */
#define ST_FREE_RING    0x80043AACu   /* libcd (flux) : rend une image lue */
#define ST_GET_NEXT     0x80043BA0u   /* libcd (flux) : image suivante lue du CD ; 0 si prête */
#define ST_CD_INTERRUPT 0x80043C84u
#define STRLEN          0x80044CF0u
#define PRINTF          0x80044D50u
#define LINK_CONNECT    0x8001BEA4u   /* câble de liaison : tente la connexion (renvoie l'état) */
#define LINK_TRANSFER   0x8001BBC8u   /* câble de liaison : échange un paquet (taille, paquet, marque) */

/* ------------------------------------------------------------------ variables */
#define ST_CD_INTR_FLAG 0x80058E48u   /* u32 : interruption du CD en attente pour le flux */
#define LINK_STATE      0x8005AE9Cu   /* s32 : état du câble (0 absent, 1 maître, 2 esclave, 3 ?, -1 erreur) */
#define BLINK_TIMER     0x80072238u   /* s16 : compteur du clignotement de « Press X Button » */
#define STR_FRAMES_LEFT 0x80072240u   /* s32 : images du film restant à lire */
#define STR_FRAMES      0x80072244u   /* s32 : nombre d'images du film */
#define DEC             0x80072248u   /* DECENV du lecteur de film (voir ci-dessous) */
#define VLC_TABLE       0x80072280u   /* table de décodage de Huffman (construite par DecDCTvlcBuild) */
#define STR_WIDTH       0x80083280u   /* u32 : largeur de l'image du film en cours */
#define STR_HEIGHT      0x80083284u   /* u32 : hauteur */
#define LINK_RX_TAG     0x80083288u   /* u8 : 1er octet du dernier paquet reçu par le câble */
#define LINK_RESULT     0x8008328Cu   /* u8 : résultat du dernier échange (187 = bon) */
#define VLC_PACKED      0x80070C78u   /* table de Huffman compressée (libpress) */
/* DECENV : +0 vlcbuf[2], +8 vlcid, +12 imgbuf[2], +20 imgid, +24 rect[2] (RECT), +40 rectid, +44 slice (RECT),
 * +52 isdone */
#define DEC_VLCBUF      (DEC + 0)
#define DEC_IMGBUF      (DEC + 12)
#define DEC_IMGID       (DEC + 20)
#define DEC_RECT        (DEC + 24)
#define DEC_RECTID      (DEC + 40)
#define DEC_SLICE       (DEC + 44)
#define DEC_ISDONE      (DEC + 52)
/* pointeurs vers les registres du matériel (libpress) */
#define P_D0_MADR       0x80070C3Cu   /* DMA 0 (MDEC entrée) : adresse */
#define P_D0_BCR        0x80070C40u
#define P_D0_CHCR       0x80070C44u
#define P_D1_MADR       0x80070C48u   /* DMA 1 (MDEC sortie) */
#define P_D1_BCR        0x80070C4Cu
#define P_D1_CHCR       0x80070C50u
#define P_MDEC0         0x80070C6Cu   /* commande / données du MDEC */
#define P_MDEC1         0x80070C70u   /* contrôle / état du MDEC */
#define P_DPCR          0x80070C74u   /* priorités des canaux DMA */
#define MDEC_QTAB_Y     0x80070B34u   /* tables de quantification par défaut (32 mots chacune) */
#define MDEC_QTAB_C     0x80070BB8u
/* chaînes */
#define S_PRESS_START   0x80070604u   /* "Press X Button or Start Button" */
#define S_RESET_BAD     0x80070A80u   /* "MDEC_rest:bad option(%d)\n" */
#define S_IN_SYNC       0x80070A9Cu   /* "MDEC_in_sync" */
#define S_OUT_SYNC      0x80070AACu   /* "MDEC_out_sync" */

/* fonctions de cet overlay */
#define DRAW_TEXT       0x80067880u
#define STR_NEXT        0x80068FA0u
#define DECDCT_IN       0x8006F728u
#define DECDCT_OUT      0x8006F7A4u
#define MDEC_RESET      0x8006F884u
#define MDEC_IN         0x8006F980u
#define MDEC_OUT        0x8006FA14u
#define MDEC_IN_SYNC    0x8006FAA4u
#define MDEC_OUT_SYNC   0x8006FB3Cu
#define MDEC_TIMEOUT    0x8006FBECu   /* affiche « %s timeout » et l'état des DMA */
#define DECDCT_VLC2     0x8006FD50u

static u32 hw(u32 p) { return rd32(p); }   /* adresse du registre rangée dans le pointeur p */

/* chaîne la primitive p en tête de l'entrée ot (24 bits d'adresse, longueur gardée) */
static void link_prim(u32 ot, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
}

/* ================================================================== texte de l'écran */

/* 0x80067880 : écrit une ligne de texte en sprites 8x12 (police en VRAM, CLUT 992,460), puis le changement de page
 * de texture ; tout est chaîné dans la table d'ordre du tampon affiché (ots : 20 octets par tampon, table en +4,
 * entrée 1). x, y : position par rapport au centre de l'écran (160, 112). Renvoie la place libre qui suit. */
static u32 mode_sel_draw_text(u32 ots, u32 p, u32 str, u16 x, u16 y) {
    s16 n = (s16)CALL1(STRLEN, str);
    s16 buf = (s16)CALL0(GET_DISP_BUFFER);
    u32 ot = ots + (u32)(s32)buf * 20 + 4;           /* pointeur vers la table d'ordre de ce tampon */
    for (s16 i = 0; i < n; i++) {
        s32 c = (s32)rd8(str + i) - 32;               /* la police commence à l'espace */
        if (c == 0) continue;
        u32 s = p; p += 20;                           /* SPRT : 5 mots */
        wr8(s + 3, 4); wr8(s + 7, 0x64);
        wr8(s + 4, 128); wr8(s + 5, 128); wr8(s + 6, 128);
        wr16(s + 14, (u16)CALL2(GET_CLUT, 992, 460));
        wr8(s + 12, (u8)((c % 16) * 8));              /* 16 caractères par ligne de la police */
        wr8(s + 13, (u8)((c / 16) * 12 + 48));
        wr16(s + 8, (u16)(i * 8 + x - 160));
        wr16(s + 10, (u16)(y - 112));
        wr16(s + 16, 8); wr16(s + 18, 12);
        link_prim(rd32(ot) + 4, s);
    }
    u32 t = p; p += 8;                                /* DR_TPAGE */
    wr8(t + 3, 1);
    u32 tp;
    if (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2) tp = CALL4(GET_TPAGE, 0, 0, 512, 0) & 0x27ff;
    else tp = CALL4(GET_TPAGE, 0, 0, 512, 0) & 0x9ff;
    wr32(t + 4, tp | 0xE1000000u);
    link_prim(rd32(ot) + 4, t);
    return p;
}
static void mode_sel_draw_text_(void) { V0 = mode_sel_draw_text(A0, A1, A2, (u16)A3, (u16)game_arg(4)); }

/* 0x80068740 : « Press X Button or Start Button » qui clignote (20 images affiché, 20 images caché) */
static u32 mode_sel_blink_press_start(u32 ots, u32 p) {
    u16 t = rd16(BLINK_TIMER) + 1;
    wr16(BLINK_TIMER, t);
    if ((s16)t < 21) {
        SP -= 32;
        wr32(SP + 16, 176);                           /* y */
        u32 r = CALL4(DRAW_TEXT, ots, p, S_PRESS_START, 40);
        SP += 32;
        return r;
    }
    if ((s16)t >= 41) wr16(BLINK_TIMER, 0);
    return p;
}
static void mode_sel_blink_press_start_(void) { V0 = mode_sel_blink_press_start(A0, A1); }

/* ================================================================== câble de liaison */

/* 0x8006F448 : échange avec l'autre console par le câble : envoie tag, les 5 valeurs de send et value ; reçoit
 * celles de l'autre dans recv. Renvoie value (le maître) ou celle reçue (l'esclave). */
static s16 mode_sel_link_exchange(u32 value, u32 send, u32 recv, u8 tag) {
    s32 state = rds32(LINK_STATE);
    u32 v1;
    wr8(LINK_RX_TAG, 0);
    wr8(LINK_RESULT, 0);
    if (state == 0 || state == 3) state = (s32)CALL1(LINK_CONNECT, 255);
    if ((u32)(state - 1) < 2) {                       /* connecté : maître ou esclave */
        SP -= 48;
        u32 pkt = SP + 16;
        wr8(pkt, tag);
        for (int i = 0; i < 5; i++) wr8(pkt + 1 + i, (u8)rd16(send + 2 * i));
        wr8(pkt + 6, (u8)value);
        wr8(pkt + 7, 187);
        u8 r = (u8)CALL3(LINK_TRANSFER, 8, pkt, 187);
        wr8(LINK_RESULT, r);
        if (r == 187) {
            state = rds32(LINK_STATE);
            v1 = (u32)state;
            for (int i = 0; i < 5; i++) wr16(recv + 2 * i, rd8(pkt + 1 + i));
            if (state != 1) value = rd8(pkt + 6);
            wr8(LINK_RX_TAG, rd8(pkt));
        } else { wr32(LINK_STATE, (u32)-1); v1 = 187; }
        SP += 48;
    } else v1 = (u32)state;
    V1 = v1;                                          /* l'origine y laisse l'état (ou la marque) */
    return (s16)value;
}
static void mode_sel_link_exchange_(void) { V0 = (u32)(s32)mode_sel_link_exchange(A0, A1, A2, (u8)A3); }

/* 0x8006F5AC */
static u32 mode_sel_link_rx_tag(void) { return rd8(LINK_RX_TAG); }
static void mode_sel_link_rx_tag_(void) { V0 = mode_sel_link_rx_tag(); }

/* ================================================================== lecteur de film */

/* 0x80068BB0 : prépare le DECENV : tampons du flux compressé (2 x 64 Ko) et des tranches décodées (2 x 12 Ko), deux
 * zones d'affichage 480x240 (y = 0 et 256), tranche de 24 pixels de large */
static void mode_sel_dec_init(u32 dec) {
    wr32(dec + 0, CALL1(MALLOC, 0x10000));
    wr32(dec + 4, CALL1(MALLOC, 0x10000));
    wr32(dec + 12, CALL1(MALLOC, 0x3000));
    wr32(dec + 16, CALL1(MALLOC, 0x3000));
    wr32(dec + 8, 0); wr32(dec + 20, 0); wr32(dec + 40, 0); wr32(dec + 52, 0);
    wr16(dec + 24, 0); wr16(dec + 26, 0);   wr16(dec + 28, 480); wr16(dec + 30, 240);   /* rect[0] */
    wr16(dec + 32, 0); wr16(dec + 34, 256); wr16(dec + 36, 480); wr16(dec + 38, 240);   /* rect[1] */
    wr16(dec + 44, 0); wr16(dec + 46, 8);   wr16(dec + 48, 24);  wr16(dec + 50, 240);   /* slice */
}
static void mode_sel_dec_init_(void) { mode_sel_dec_init(A0); }

/* 0x80068D94 : fin du décodage d'une tranche par le MDEC (appelée par l'interruption du DMA 1) : lance la tranche
 * suivante, ou note l'image finie et change de zone d'affichage ; envoie la tranche décodée en VRAM */
static void mode_sel_str_callback(void) {
    if (rd32(ST_CD_INTR_FLAG)) { CALL0(ST_CD_INTERRUPT); wr32(ST_CD_INTR_FLAG, 0); }
    SP -= 32;
    u32 snap = SP + 16;                               /* RECT de la tranche qui vient d'être décodée */
    wr32(snap, rd32(DEC_SLICE)); wr32(snap + 4, rd32(DEC_SLICE + 4));
    u32 done = rd32(DEC_IMGID);
    wr32(DEC_IMGID, done == 0);
    u32 rid = rd32(DEC_RECTID);
    u16 sw = rd16(DEC_SLICE + 4);
    u16 x = rd16(DEC_SLICE) + sw;
    wr16(DEC_SLICE, x);
    if ((s16)x < rds16(DEC_RECT + rid * 8) + rds16(DEC_RECT + rid * 8 + 4)) {
        s32 words = (s32)(s16)sw * rds16(DEC_SLICE + 6) / 2;
        CALL2(DECDCT_OUT, rd32(DEC_IMGBUF + rd32(DEC_IMGID) * 4), (u32)words);
    } else {
        wr32(DEC_ISDONE, 1);
        u32 r = rid == 0;
        wr32(DEC_RECTID, r);
        wr16(DEC_SLICE, rd16(DEC_RECT + r * 8));
        wr16(DEC_SLICE + 2, rd16(DEC_RECT + r * 8 + 2) + 8);
    }
    CALL2(LOAD_IMAGE, snap, rd32(DEC_IMGBUF + done * 4));
    SP += 32;
}

/* 0x80068FA0 : image suivante du flux (2000 essais) ; tient le compte des images restantes, efface l'écran si la
 * taille change, règle les zones d'affichage (largeur x 3/2 : couleurs 24 bits) ; renvoie l'adresse des données */
static u32 mode_sel_str_next(u32 dec) {
    SP -= 48;
    u32 addr = SP + 16, sector = SP + 20, r = 0;
    u32 cnt = 2000;
    int ok = 1;
    while (CALL2(ST_GET_NEXT, addr, sector)) if (--cnt == 0) { ok = 0; break; }
    if (ok) {
        u32 h = rd32(sector);                         /* en-tête du secteur (StHEADER) */
        wr32(STR_FRAMES_LEFT, rd32(STR_FRAMES) - rd32(h + 8));
        if (rd32(STR_WIDTH) != rd16(h + 16) || rd32(STR_HEIGHT) != rd16(h + 18)) {
            u32 rect = SP + 24;
            wr16(rect, 0); wr16(rect + 2, 0); wr16(rect + 4, 480); wr16(rect + 6, 512);
            CALL4(CLEAR_IMAGE, rect, 0, 0, 0);
            h = rd32(sector);
            wr32(STR_WIDTH, rd16(h + 16));
            wr32(STR_HEIGHT, rd16(h + 18));
        }
        h = rd32(sector);
        u16 w = (u16)(((u32)rd16(h + 16) * 3) >> 1);
        wr16(dec + 36, w); wr16(dec + 28, w);
        wr16(dec + 38, rd16(h + 18)); wr16(dec + 30, rd16(h + 18));
        wr16(dec + 50, rd16(h + 18));
        r = rd32(addr);
    }
    SP += 48;
    return r;
}
static void mode_sel_str_next_(void) { V0 = mode_sel_str_next(A0); }

/* ================================================================== libpress */

/* 0x8006F5BC */
static void DecDCTReset(u32 mode) {
    if (mode == 0) CALL0(RESET_CALLBACK);
    CALL1(MDEC_RESET, mode);
}
static void DecDCTReset_(void) { DecDCTReset(A0); }

/* 0x8006F728 : envoie au MDEC un flux de mots déjà décodé (mode : bit 0 = 24 bits, bit 1 = sortie signée) */
static void DecDCTin(u32 buf, u32 mode) {
    if (mode & 1) wr32(buf, rd32(buf) & ~0x08000000u);
    else          wr32(buf, rd32(buf) | 0x08000000u);
    if (mode & 2) wr32(buf, rd32(buf) | 0x02000000u);
    else          wr32(buf, rd32(buf) & ~0x02000000u);
    CALL2(MDEC_IN, buf, rd16(buf));
}
static void DecDCTin_(void) { DecDCTin(A0, A1); }

/* 0x8006F7A4 : reçoit du MDEC size mots d'image décodée */
static void DecDCTout(u32 buf, u32 size) { CALL2(MDEC_OUT, buf, size); }
static void DecDCTout_(void) { DecDCTout(A0, A1); }

/* 0x8006F860 : fonction appelée à la fin de chaque réception (DMA 1) */
static u32 DecDCToutCallback(u32 fn) { return CALL2(DMA_CALLBACK, 1, fn); }
static void DecDCToutCallback_(void) { V0 = DecDCToutCallback(A0); }

/* 0x8006F884 : remise à zéro du MDEC (0 : complète, avec les tables de quantification ; 1 : arrêt des DMA) */
static void MDEC_reset(u32 option) {
    switch (option) {
    case 0:
        wr32(hw(P_MDEC1), 0x80000000u);
        wr32(hw(P_D0_CHCR), 0);
        wr32(hw(P_D1_CHCR), 0);
        wr32(hw(P_MDEC1), 0x60000000u);
        CALL2(MDEC_IN, MDEC_QTAB_Y, 32);
        CALL2(MDEC_IN, MDEC_QTAB_C, 32);
        break;
    case 1:
        wr32(hw(P_MDEC1), 0x80000000u);
        wr32(hw(P_D0_CHCR), 0);
        wr32(hw(P_D1_CHCR), 0);
        (void)rd32(hw(P_D1_CHCR));
        wr32(hw(P_MDEC1), 0x60000000u);
        break;
    default:
        CALL2(PRINTF, S_RESET_BAD, option);
    }
}
static void MDEC_reset_(void) { MDEC_reset(A0); }

/* 0x8006F980 : lance l'envoi de size mots au MDEC par le DMA 0 (le 1er mot est la commande) */
static void MDEC_in(u32 adr, u32 size) {
    CALL0(MDEC_IN_SYNC);
    wr32(hw(P_DPCR), rd32(hw(P_DPCR)) | 0x88);
    wr32(hw(P_D0_MADR), adr + 4);
    wr32(hw(P_D0_BCR), (size >> 5) << 16 | 0x20);
    wr32(hw(P_MDEC0), rd32(adr));
    wr32(hw(P_D0_CHCR), 0x01000201);
}
static void MDEC_in_(void) { MDEC_in(A0, A1); }

/* 0x8006FA14 : lance la réception de size mots du MDEC par le DMA 1 */
static void MDEC_out(u32 adr, u32 size) {
    CALL0(MDEC_OUT_SYNC);
    wr32(hw(P_DPCR), rd32(hw(P_DPCR)) | 0x88);
    wr32(hw(P_D1_CHCR), 0);
    wr32(hw(P_D1_MADR), adr);
    wr32(hw(P_D1_BCR), (size >> 5) << 16 | 0x20);
    wr32(hw(P_D1_CHCR), 0x01000200);
}
static void MDEC_out_(void) { MDEC_out(A0, A1); }

/* attend que bit tombe dans le registre (pointeur p) ; 0, ou -1 après 0x100000 essais (message d'erreur) */
static s32 mdec_wait(u32 p, u32 bit, u32 name) {
    s32 cnt = 0x100000;
    if (!(rd32(hw(p)) & bit)) return 0;
    for (;;) {
        if (--cnt == -1) { CALL1(MDEC_TIMEOUT, name); return -1; }
        if (!(rd32(hw(p)) & bit)) return 0;
    }
}
/* 0x8006FAA4 : attend la fin de l'envoi (MDEC occupé à recevoir) */
static void MDEC_in_sync_(void)  { V0 = (u32)mdec_wait(P_MDEC1, 0x20000000u, S_IN_SYNC); }
/* 0x8006FB3C : attend la fin de la réception (DMA 1 actif) */
static void MDEC_out_sync_(void) { V0 = (u32)mdec_wait(P_D1_CHCR, 0x01000000u, S_OUT_SYNC); }

/* 0x8006FD50 : décodage de Huffman d'une image du flux (bs) en mots pour le MDEC (out), avec la table construite par
 * DecDCTvlcBuild ; écrit en assembleur. S'arrête quand la sortie atteint DecDCTvlcSize mots : l'état est alors
 * gardé (VLC_STATE) et l'appel suivant avec bs = 0 reprend (renvoie 1) ; 0 quand l'image est finie (fin marquée
 * par 65 codes 0xFE00). Version 2 : coefficient continu sur 10 bits ; version 3 : codé par différence (Cr, Cb, Y).
 * Seuls 207 mots sont décrits : le 208e sert à garder l'état (il change donc dès la première pause). */
#define VLC_SIZE   0x8006FD1Cu    /* u32 : DecDCTvlcSize (taille maximale de la sortie, en mots) */
#define VLC_STATE  0x8007008Cu    /* 9 mots : état du décodeur pour la reprise */
#define VLC_ESCAPE 0x7C1Fu        /* code d'échappement : 16 bits bruts suivent */
#define VLC_EOB    0xFE00u        /* fin de bloc */
static u32 DecDCTvlc2(u32 bs, u32 out, u32 table) {
    u32 size2 = rd32(VLC_SIZE) * 2;
    u32 tab = table + 0x800, tab2 = tab + 0x10000;   /* table courte (13 bits), table longue (9 bits après 8) */
    u32 bits, nb, qs, blk, dcr, dcb, dcy, end;       /* tampon de bits, bits consommés du demi-mot, échelle << 10,
                                                        bloc (1..6, 0 en version 2), prédictions du continu */
    int resume = bs == 0;
    if (resume) {
        bs = rd32(VLC_STATE);      out = rd32(VLC_STATE + 4); bits = rd32(VLC_STATE + 8); nb = rd32(VLC_STATE + 12);
        qs = rd32(VLC_STATE + 16); blk = rd32(VLC_STATE + 20); dcr = rd32(VLC_STATE + 24); dcb = rd32(VLC_STATE + 28);
        dcy = rd32(VLC_STATE + 32);
        end = out + size2;
    } else {
        blk = dcr = dcb = dcy = 0;
        end = out + size2;
        u16 h0 = rd16(bs), h1 = rd16(bs + 2);         /* taille et 0x3800 : en-tête du flux pour le MDEC */
        qs = (u32)rd16(bs + 4) << 10;
        if ((s32)rd16(bs + 6) - 3 >= 0) blk = 1;      /* version */
        bits = (u32)rd16(bs + 8) << 16 | rd16(bs + 10);
        nb = 0;
        bs += 12;
        wr16(out, h0); wr16(out + 2, h1);
        out += 2;
    }
#define REFILL() do { if (nb & 0x10) { nb &= 0xf; bits |= (u32)rd16(bs) << nb; bs += 2; } else nb &= 0xf; } while (0)
#define ESCAPE() do { wr16(out, (u16)(bits >> 16)); out += 2; u32 w_ = rd16(bs); bs += 2; \
                      bits = bits << 16 | w_ << (nb & 31); } while (0)
    for (;;) {
        if (!resume) {                                /* coefficient continu, début d'un bloc */
            u32 c = bits >> 22;
            out += 2;
            if (blk == 0) {
                if (c == 0x1ff) break;
                bits <<= 10; nb += 10; REFILL();
                wr16(out, (u16)(qs | c));
            } else {
                if (c == 0x3ff) break;
                u32 t = (blk < 3 ? tab - 1024 : tab - 2048) + (bits >> 24) * 4;
                u32 len = rd16(t), sz = rd16(t + 2), diff = 0;
                bits <<= len & 31;
                if (sz) {
                    u32 sh = (32 - sz) & 31;
                    diff = bits >> sh;
                    int neg = (s32)bits < 0;
                    bits <<= sz & 31;
                    if (!neg) diff -= 0xFFFFFFFFu >> sh;
                    nb += sz;
                }
                nb += len; REFILL();
                u32 dc;
                if (blk > 2) dc = dcy += diff;
                else if (blk == 2) dc = dcb += diff;
                else dc = dcr += diff;
                blk = blk + 1 == 7 ? 1 : blk + 1;
                wr16(out, (u16)(qs | ((dc << 2) & 0x3ff)));
            }
            if ((s32)(out - end) >= 0) {              /* sortie pleine : pause */
                out += 2;
                wr32(VLC_STATE, bs);       wr32(VLC_STATE + 4, out);  wr32(VLC_STATE + 8, bits);
                wr32(VLC_STATE + 12, nb);  wr32(VLC_STATE + 16, qs);  wr32(VLC_STATE + 20, blk);
                wr32(VLC_STATE + 24, dcr); wr32(VLC_STATE + 28, dcb); wr32(VLC_STATE + 32, dcy);
                return 1;
            }
            out += 2;
        }
        resume = 0;
        for (;;) {                                    /* coefficients alternatifs, jusqu'à la fin du bloc */
            u32 t = (bits >> 19) * 8 + tab;
            u32 e = rd32(t), e2;
            if (e) e2 = rd32(t + 4);
            else {                                    /* code long */
                bits <<= 8; nb += 8; REFILL();
                e = rd32((bits >> 23) * 4 + tab2);
                e2 = 0;
            }
            u32 len = e & 0xff;
            bits <<= len & 31; nb += len; REFILL();
            u32 code = e >> 16;                       /* jusqu'à 3 codes par entrée de la table */
            if (code == VLC_ESCAPE) { ESCAPE(); continue; }
            wr16(out, (u16)code);
            if (code == VLC_EOB) break;
            out += 2;
            if (!e2) continue;
            code = e2 & 0xffff;
            if (code == VLC_ESCAPE) { ESCAPE(); continue; }
            wr16(out, (u16)code);
            if (code == VLC_EOB) break;
            code = e2 >> 16;
            out += 2;
            if (!code) continue;
            if (code == VLC_ESCAPE) { ESCAPE(); continue; }
            wr16(out, (u16)code);
            if (code == VLC_EOB) break;
            out += 2;
        }
    }
#undef REFILL
#undef ESCAPE
    for (int i = 0; i < 65; i++, out += 2) wr16(out, VLC_EOB);   /* fin de l'image */
    COP0(12) |= 0x20000;
    return 0;
}
static void DecDCTvlc2_(void) { V0 = DecDCTvlc2(A0, A1, A2); }

/* 0x800700B0 : construit la table de Huffman du décodage (34 Ko) à partir de sa forme compressée : octets < 240 =
 * n+1 octets littéraux, ou recopiés de plus haut si une distance est en cours ; 240 = fin de la distance ;
 * au-delà, une distance sur deux octets (0xF00 : fin). Puis chaque mot devient la différence (xor) avec celui
 * situé 8 octets avant. */
static void DecDCTvlcBuild(u32 table) {
    u32 src = VLC_PACKED, dst = table, dist = 0;
    do {
        u32 b = rd8(src++);
        if (b < 240) {
            if (dist) for (s32 n = (s32)b; n >= 0; n--, dst++) wr8(dst, rd8(dst - dist));
            else      for (s32 n = (s32)b; n >= 0; n--) wr8(dst++, rd8(src++));
        } else if (b == 240) dist = 0;
        else dist = (b << 8 | rd8(src++)) - 0xF0FF;
    } while (dist != 0xF00);
    for (u32 k = 4, p = table + 8; k <= 0x87FF; k++, p += 2) wr16(p, rd16(p) ^ rd16(p - 8));
}
static void DecDCTvlcBuild_(void) { DecDCTvlcBuild(A0); }

const GameFn game_mode_sel_b[] = {
    { 0x80067880, 177, 0xDA7C673D, mode_sel_draw_text_,         "mode_sel_draw_text",         OUT_V0, 2457 },
    { 0x80068740,  28, 0xE2317D96, mode_sel_blink_press_start_, "mode_sel_blink_press_start", OUT_V0, 1248 },
    { 0x8006F448,  89, 0x0D1EF202, mode_sel_link_exchange_,     "mode_sel_link_exchange",     OUT_V0 | OUT_V1, 200 },
    { 0x8006F5AC,   4, 0x6994B05F, mode_sel_link_rx_tag_,       "mode_sel_link_rx_tag",       OUT_V0, 4 },
    { 0x80068BB0,  42, 0xC469FD6A, mode_sel_dec_init_,          "mode_sel_dec_init",          0,      350 },
    { 0x80068D94,  95, 0x39805872, mode_sel_str_callback,       "mode_sel_str_callback",      0,      458 },
    { 0x80068FA0,  74, 0xA04A342D, mode_sel_str_next_,          "mode_sel_str_next",          OUT_V0, 47528 },
    { 0x8006F5BC,  14, 0xF0B7D4CF, DecDCTReset_,               "DecDCTReset",                0,      177 },
    { 0x8006F728,  31, 0xCAA62A78, DecDCTin_,                   "DecDCTin",                   0,      76 },
    { 0x8006F7A4,   8, 0xFD143D1D, DecDCTout_,                  "DecDCTout",                  0,      59 },
    { 0x8006F860,   9, 0x8B9B0027, DecDCToutCallback_,          "DecDCToutCallback",          OUT_V0, 48 },
    { 0x8006F884,  63, 0x540AEE4A, MDEC_reset_,                 "MDEC_reset",                 0,      137 },
    { 0x8006F980,  37, 0x9988F3C1, MDEC_in_,                    "MDEC_in",                    0,      52 },
    { 0x8006FA14,  36, 0x4CD7E525, MDEC_out_,                   "MDEC_out",                   0,      51 },
    { 0x8006FAA4,  38, 0x715EBE78, MDEC_in_sync_,               "MDEC_in_sync",               OUT_V0, 15 },
    { 0x8006FB3C,  38, 0x2209DC4E, MDEC_out_sync_,              "MDEC_out_sync",              OUT_V0, 15 },
    { 0x8006FD50, 207, 0xAAC38FE8, DecDCTvlc2_,                 "DecDCTvlc2",                 OUT_V0, 119356 },
    { 0x800700B0,  58, 0x942C94FF, DecDCTvlcBuild_,             "DecDCTvlcBuild",             0,      727104 },
    { 0 } };
