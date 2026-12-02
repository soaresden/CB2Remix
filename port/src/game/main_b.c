/* Exe de Cool Boarders 2 (SCES_009.92), programme main : manettes, câble de liaison (sio), tâches de chargement,
 * fenêtres des menus, police, images TIM, tas, fonctions de calcul 3D de la libgte de Sony (noms de la bibliothèque
 * d'après leur forme), découpage et subdivision des triangles proches de la caméra. */
#include "../game.h"

/* ---------------------------------------------------------------- appels du BIOS et des bibliothèques de Sony */
#define ENTER_CRITICAL 0x8003CBFCu   /* EnterCriticalSection (syscall 1) */
#define EXIT_CRITICAL  0x8003CC0Cu   /* ExitCriticalSection (syscall 2) */
#define BIOS_OPEN      0x8003CC1Cu   /* open(nom, mode) */
#define BIOS_READ      0x8003CC3Cu   /* read(fd, buf, n) */
#define BIOS_WRITE     0x8003CC4Cu   /* write(fd, buf, n) */
#define PAD_INIT       0x8003CD68u   /* initialise les manettes (InitPAD du BIOS entre deux sections critiques) */
#define PAD_START      0x8003CDF4u   /* démarre la lecture des manettes (StartPAD) */
#define PAD_INIT_AUX   0x8003D0A4u   /* second jeu de tampons des manettes (vibrations / multitap ?) */
#define ADD_SIO        0x8003D1C4u   /* AddSIO : installe le pilote « sio: » du port série */
#define CD_QUEUE_FILE  0x80013BD0u   /* met un fichier dans la file de lecture du CD (n°, 0, destination, drapeaux) */
#define LOAD_IMAGE     0x80029B7Cu   /* LoadImage (libgpu) */
#define SIN_1          0x8001F6E8u
#define PATCH_GTE      0x800257B0u   /* _patch_gte : correctif du BIOS pour le GTE */
#define ROT_TRANS      0x800211ACu
#define ROT_TRANS_PERS 0x8002050Cu
#define BLEND_SVECTOR  0x80021B28u
#define BLEND_UV       0x80021C38u
#define BLEND_RGB      0x80021C98u
#define CLIP_TRI_FT    0x80022C08u
#define CLIP_TRI_GT    0x80023998u
#define CLIP_POLY_FT   0x80022F24u   /* découpe un polygone texturé (n sommets, liste) */
#define CLIP_POLY_GT   0x80023D98u   /* découpe un polygone texturé et ombré */
#define GET_GRAPH_TYPE 0x800297A0u   /* GetGraphType (libgpu) */
#define READ_SZFIFO3   0x800249C8u
#define NORMAL_COLOR_COL3 0x80020350u
#define ROT_AVERAGE3   0x800249E8u   /* projette un triangle, profondeur moyenne (sans test de face) */
#define ROT_NCLIP_COL3 0x80024A48u
#define POLY_FT3_SET   0x8002510Cu   /* triangle texturé (a0 primitive, a1 face, t0..t2 sommets) */
#define SUBDIV_GT3     0x80025198u   /* subdivision d'un triangle ombré (comme subdiv_ft3) */
#define SIO_CONTROL    0x8003D804u   /* _sio_control(commande, sous-commande, argument) */

/* ---------------------------------------------------------------- variables du programme main */
#define PAD_BUF        0x80058E98u   /* 2 x 34 octets : tampons de réception des manettes (InitPAD) ; par manette :
                                      * +0 état (0 = branchée), +1 type (0x41 numérique, 0x12 souris),
                                      * +2/+3 boutons (bits à 0 = enfoncé), +4/+5 déplacement de la souris */
#define PAD_LEN        34
#define PAD_AUX_BUF    0x80059240u   /* 2 x 34 octets : second jeu de tampons */
#define PAD_REPEAT     0x80058302u   /* 13 x s16 : réglages de la répétition des touches (délais) */
#define PAD_MISC_0     0x80048058u   /* 2 x u32 : un mot par manette, remis à zéro avec les manettes */
#define TEXT_PARAM   0x8005836Cu   /* u32 : réglage de l'affichage du texte (remis à 0 par font_init) */

#define G_RIDER        0x80057408u   /* s16 : rider (puis 4 s16 : tenue, veste…) */
#define G_COURSE       0x8005741Cu   /* s16 : piste de l'épreuve */
#define G_MODE         0x80057420u   /* u32 : mode de jeu (0 Compétition…) */
#define G_HIDDEN_OUTFIT 0x8005742Au  /* s16 : tenue cachée */
#define G_ROUND        0x80057458u   /* u32 : manche de la Compétition */
#define COURSE_FILES   0x80010C58u   /* 10 x s16 : n° de fichier de chaque piste */
#define FONT_U         0x8005AE68u   /* u32 : u de la police dans sa page de texture */
#define FONT_V         0x8005AE70u   /* u32 : v */
#define FONT_CLUT      0x800592A8u   /* u16 : palette de la police */
#define FONT_TPAGE     0x8005AAF0u   /* u16 : page de texture de la police */
#define FONT_RGB       0x8005AE60u   /* 3 x u8 : couleur du texte */
#define SCREEN_W       0x80058E54u   /* s16 : largeur de l'écran (320) */
#define SCREEN_H       0x80058E56u   /* s16 : hauteur (240) */
#define HEAP_FIRST     0x800592BCu   /* premier bloc du tas */
#define HEAP_LAST      0x8005AE5Cu   /* dernier bloc du tas */
#define HEAP_END       0x8005AB00u   /* fin du tas */
#define HEAP_COUNT     0x80058F54u   /* s32 : nombre de blocs alloués */
#define SIN_TABLE      0x80048138u   /* 1025 x s16 : sinus d'un quart de tour (rsin) */
#define SQRT_TABLE     0x8004897Cu   /* s16 : racines carrées (SquareRoot0, SquareRoot12) */
#define RSQRT_TABLE    0x80048B10u   /* s16 : inverses des racines carrées (normalisation) */
#define RCOSSIN_TABLE  0x80048FACu   /* 4096 x (s16 sinus, s16 cosinus) (RotMatrix…) */
#define INITGEOM_RA    0x8004896Cu   /* adresse de retour gardée par InitGeom */
#define PATCH_GTE_RA   0x800505BCu   /* adresse de retour gardée par _patch_gte */
#define CLIP_BUF_PTR   0x800505B4u   /* pointeur vers les 3 sommets de découpage (gp du jeu) */
#define CLIP_RX        0x8005060Cu   /* s32 : demi-largeur / distance de l'écran (x 4096) (gp + 88) */
#define CLIP_RY        0x80050614u   /* s32 : demi-hauteur / distance (gp + 96) */
#define SEMI_TRANS     0x8005AAE8u   /* u32 : semi-transparence des faces des maillages (bit 1 du code) */
#define LINK_STATE     0x8005AE9Cu   /* s32 : état du câble de liaison (0 libre, 1/2 maître/esclave, 3 attente,
                                      * -1 erreur) */
#define LINK_RFD       0x800509D8u   /* s32 : descripteur « sio: » en lecture */
#define LINK_WFD       0x800509DCu   /* s32 : descripteur « sio: » en écriture */
#define LINK_TX        0x800509E0u   /* 8 octets envoyés (le dernier vaut 0xDD) */
#define LINK_RX        0x800509E8u   /* 8 octets reçus */
#define LINK_TIMEOUT_R 0x800509F0u   /* délais d'attente du câble */
#define LINK_TIMEOUT_W 0x800509F4u
#define LINK_WAIT_CTS  0x8001C014u   /* attend la ligne prête du câble (délai) */
#define LINK_WAIT_DSR  0x8001C0C8u   /* attend la fin du signal de l'autre console */
#define LINK_CALLBACK  0x8001C134u   /* fonction rappelée par le pilote du port série */
#define S_SIO          0x80010C50u   /* "sio:" */

/* ================================================================ manettes */

/* 0x8001B424 : prépare les tampons des manettes et les réglages de répétition, puis lance leur lecture */
static void pads_init(void) {
    for (int i = 0; i < PAD_LEN; i++) { wr8(PAD_AUX_BUF + i, 0); wr8(PAD_AUX_BUF + PAD_LEN + i, 0); }
    for (int i = 0; i < 2; i++) {                      /* un jeu de 4 réglages par manette */
        u32 r = PAD_REPEAT + 8 * i;
        wr16(r, 128); wr16(r + 2, 128); wr16(r + 4, 24); wr16(r + 6, 96);
    }
    wr16(PAD_REPEAT + 16, 128); wr16(PAD_REPEAT + 18, 8); wr16(PAD_REPEAT + 20, 100);
    wr16(PAD_REPEAT + 22, 8); wr16(PAD_REPEAT + 24, 200);
    SP -= 24;                                          /* cadre de pile (sauvé par le BIOS pendant ses appels) */
    CALL4(PAD_INIT, PAD_BUF, PAD_LEN, PAD_BUF + PAD_LEN, PAD_LEN);
    CALL4(PAD_INIT_AUX, PAD_AUX_BUF, PAD_LEN, PAD_AUX_BUF + PAD_LEN, PAD_LEN);
    CALL0(PAD_START);
    SP += 24;
}

/* 0x8001B51C : lit la manette du port (0 ou 1) ; renvoie ses boutons (bits à 1 = enfoncé, 0xFFFF0000 si elle est
 * absente) et, si info n'est pas nul, remplit info : +0/+1 déplacement de la souris, +2/+3 ses boutons, +4 type */
static u32 ReadPads(u32 port, u32 info) {
    u32 pad = PAD_BUF + port * PAD_LEN;
    if (rd8(pad) != 0) {                                   /* rien de branché */
        if (info) for (int i = 0; i < 5; i++) wr8(info + i, 0);
        return 0xFFFF0000u;
    }
    if (info) wr8(info + 4, rd8(pad + 1));
    u32 buttons = 0;
    if (rd8(pad + 1) == 0x41) buttons = ~(rd8(pad + 3) | (u32)rd8(pad + 2) << 8) & 0xffff;
    if (rd8(pad + 1) == 0x12) {                            /* souris */
        if (info) {
            wr8(info, rd8(pad + 4)); wr8(info + 1, rd8(pad + 5));
            wr8(info + 2, (u8)~rd8(pad + 2));
            buttons &= ~3u;
            wr8(info + 3, (u8)~rd8(pad + 3));
        }
    } else if (info) {
        for (int i = 0; i < 4; i++) wr8(info + i, 0);
    }
    return buttons;
}

/* 0x8001B668 : remet à zéro le mot de chaque manette */
static void pad_misc_clear(void) { wr32(PAD_MISC_0, 0); wr32(PAD_MISC_0 + 4, 0); }

/* 0x8001B718 : remet le second jeu de tampons dans son état de départ (1, 0x40, 0) pour les deux manettes */
static void pads_aux_reset(void) {
    for (int i = 0; i < 2; i++) {
        u32 b = PAD_AUX_BUF + i * PAD_LEN;
        wr8(b, 1); wr8(b + 1, 0x40); wr8(b + 2, 0);
        wr32(PAD_MISC_0 + 4 * i, 0);
    }
}

/* ================================================================ câble de liaison (port série) */

/* 0x8001BA70 : ouvre le port série (« sio: » en lecture et en écriture), règle sa vitesse et son format */
static void link_open(void) {
    wr32(LINK_RFD, (u32)-1); wr32(LINK_WFD, (u32)-1);
    wr32(LINK_TIMEOUT_R, 500000); wr32(LINK_TIMEOUT_W, 500000);
    SP -= 24;
    CALL0(ADD_SIO);
    CALL0(ENTER_CRITICAL);
    wr32(LINK_RFD, CALL2(BIOS_OPEN, S_SIO, 1));
    wr32(LINK_WFD, CALL2(BIOS_OPEN, S_SIO, 2));
    CALL0(EXIT_CRITICAL);
    CALL3(SIO_CONTROL, 1, 3, 2073600);           /* vitesse */
    CALL3(SIO_CONTROL, 1, 4, 8);                 /* format des caractères */
    CALL3(SIO_CONTROL, 4, 0, LINK_CALLBACK);
    CALL0(0x8001BFD4u);                          /* link_reset */
    SP += 24;
}

/* 0x8001BD80 : échange un octet avec l'autre console (8 octets envoyés, tous à « val » sauf le dernier 0xDD) ;
 * le maître (état 1) écrit puis lit, l'esclave (état 2) lit puis écrit ; renvoie le premier octet reçu */
static u32 link_exchange(s32 timeout, u32 val) {
    if (timeout < 0) timeout = 5000000;
    for (int i = 7; i >= 0; i--) wr8(LINK_TX + i, (u8)val);
    s32 state = rds32(LINK_STATE);
    wr8(LINK_TX + 7, 0xDD);
    wr32(LINK_TIMEOUT_R, (u32)timeout); wr32(LINK_TIMEOUT_W, (u32)timeout);
    if (state >= 3 || state <= 0) return 0;
    if (state == 1) {
        CALL3(BIOS_WRITE, rd32(LINK_WFD), LINK_TX, 8);
        if (rds32(LINK_STATE) != -1) CALL3(BIOS_READ, rd32(LINK_RFD), LINK_RX, 8);
    } else {
        CALL3(BIOS_READ, rd32(LINK_RFD), LINK_RX, 8);
        if (rds32(LINK_STATE) != -1) CALL3(BIOS_WRITE, rd32(LINK_WFD), LINK_TX, 8);
    }
    return rd8(LINK_RX);
}

/* 0x8001BEA4 : fait avancer la prise de contact du câble (lignes de contrôle du port série) ; renvoie l'état */
static u32 link_connect(s32 timeout) {
    if (timeout < 0) timeout = 500000;
    s32 state = rds32(LINK_STATE);
    if (state == 0) {
        wr32(LINK_STATE, 3);
        if ((CALL3(SIO_CONTROL, 0, 0, 0) & 0x180) == 0x180) {
            CALL3(SIO_CONTROL, 1, 1, 2);
            CALL1(LINK_WAIT_CTS, (u32)timeout);
        } else if ((CALL3(SIO_CONTROL, 0, 0, 0) & 0x180) == 0x100) {
            CALL3(SIO_CONTROL, 1, 1, 1);
            CALL0(LINK_WAIT_DSR);
        } else {
            wr32(LINK_STATE, 0);
            CALL3(SIO_CONTROL, 1, 1, 3);
        }
    } else if (state == 3) {
        if ((CALL3(SIO_CONTROL, 0, 0, 0) & 0x180) == 0x80) CALL1(LINK_WAIT_CTS, (u32)timeout);
    } else if ((CALL3(SIO_CONTROL, 0, 0, 0) & 0x180) == 0x180) {
        wr32(LINK_STATE, 0);
        CALL3(SIO_CONTROL, 1, 1, 3);
    }
    return rd32(LINK_STATE);
}

/* 0x8001BFD4 : libère le câble (état 0, lignes de contrôle remises) */
static void link_reset(void) {
    wr32(LINK_STATE, 0);
    SP -= 24;
    CALL3(SIO_CONTROL, 2, 0, 0);
    CALL3(SIO_CONTROL, 1, 1, 3);
    SP += 24;
}

/* ================================================================ divers */

/* 0x8001C1C0 : remet à zéro une tâche de chargement (16 mots) ; le mot 2 vaut -1 si flag ; renvoie l'étape 3 */
static u32 loadjob_reset(u32 p, u32 flag) {
    for (int i = 15; i >= 0; i--) wr32(p + 4 * i, 0);
    wr32(p, 0); wr32(p + 4, 0);
    wr32(p + 8, flag ? (u32)-1 : 0);
    return 3;
}

/* 0x8001ED38 */
static void text_set_param(u32 v) { wr32(TEXT_PARAM, v); }

/* ================================================================ préparation des chargements (tâches) */
/* Une tâche de chargement est un bloc de 16 mots : +0 étape suivante, +4 taille ou drapeaux, puis les adresses où
 * la file de lecture du CD range les fichiers demandés. Ces fonctions renvoient l'étape suivante. */

/* 0x8001C1FC : fichiers d'un écran de menu (91, 92, 19, 20, 23, 24) */
static u32 loadjob_menu(u32 job, u32 arg) {
    SP -= 32;
    for (int i = 15; i >= 0; i--) wr32(job + 4 * i, 0);
    wr32(job, 1);
    CALL4(CD_QUEUE_FILE, 91, 0, 0, 260);
    CALL4(CD_QUEUE_FILE, 92, 0, job + 8, 1);
    CALL4(CD_QUEUE_FILE, 19, 0, job + 12, 1);
    CALL4(CD_QUEUE_FILE, 20, 0, job + 16, 1);
    wr32(job + 20, (u32)(s32)(s16)arg);
    CALL4(CD_QUEUE_FILE, 23, 0, job + 24, 1);
    CALL4(CD_QUEUE_FILE, 24, 0, job + 28, 1);
    SP += 32;
    return 6;
}

/* 0x8001C2D4 : fichiers d'une épreuve selon le mode de jeu (piste, tenue cachée…) */
static u32 loadjob_event(u32 job, u32 arg) {
    SP -= 56;
    for (int i = 15; i >= 0; i--) wr32(job + 4 * i, 0);
    wr32(job, 2);
    wr32(job + 4, 0x4000);
    if (rd32(G_MODE) == 0) wr16(G_COURSE, (u16)rd32(G_ROUND));     /* Compétition : la piste de la manche */
    CALL4(CD_QUEUE_FILE, 93, 0, 0, 260);
    u32 file = 94;
    if (rds16(G_HIDDEN_OUTFIT) != 0 && rd32(G_MODE) != 0) file = 95;
    CALL4(CD_QUEUE_FILE, file, 0, job + 8, 1);
    int load = 1;
    switch (rd32(G_MODE)) {
    case 0: file = (u32)(s32)rds16(COURSE_FILES + 2 * rds16(G_COURSE)); break;
    case 2: case 3: case 4: file = 96; break;
    case 5: file = 97; break;
    case 7: file = 98; break;
    case 8: file = 99; break;
    default: load = 0; break;
    }
    if (load) CALL4(CD_QUEUE_FILE, file, 0, job + 12, 1);
    wr32(job + 16, (u32)(s32)(s16)arg);
    SP += 56;
    return 6;
}

/* ================================================================ fenêtres des menus */

/* chaîne la primitive p en tête de l'entrée ot (les octets de taille sont gardés) */
static void add_prim(u32 ot, u32 p) {
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(ot) & 0x00ffffffu));
    wr32(ot, (rd32(ot) & 0xff000000u) | (p & 0x00ffffffu));
}

/* 0x8001E09C : fenêtre de menu : cadre en relief (4 lignes : deux polylignes et deux segments, de plus en plus
 * sombres), fond en dégradé (POLY_G4, semi-transparent si flags & 0x80, mode de mélange flags & 3) et
 * changement de page de texture ; prim : tampon des primitives ; col : couleur du fond ; k : luminosité
 * (128 = normale) ; renvoie l'adresse qui suit les primitives */
static u32 draw_window(u32 ot, u32 prim, s32 x, s32 y, s32 w, s32 h, s32 border, u32 col, u32 k, u32 flags) {
    u32 p1 = prim, p2 = prim + 28, p3 = prim + 56, p4 = prim + 72, bg = prim + 88, tp = prim + 124;
    s32 top = y - border, bottom = y + h + border, right = x + w;
    u8 c1 = (u8)((k * 255) >> 7), c2 = (u8)((k * 5) >> 2), c3 = (u8)((k * 13) >> 3);
    /* en-têtes : polylignes (LINE_F, 0x4C, terminées par 0x55555555) et segments (0x40) */
    wr8(p1 + 3, 6); wr8(p1 + 7, 0x4C); wr32(p1 + 24, 0x55555555u);
    wr8(p2 + 3, 6); wr8(p2 + 7, 0x4C); wr32(p2 + 24, 0x55555555u);
    wr8(p3 + 3, 3); wr8(p3 + 7, 0x40);
    wr8(p4 + 3, 3); wr8(p4 + 7, 0x40);
    /* sommets (x, y) */
    wr16(p3 + 8, (u16)(x - 4)); wr16(p1 + 12, (u16)(x - 4)); wr16(p1 + 8, (u16)(x - 4));
    wr16(p3 + 12, (u16)(x - 2)); wr16(p2 + 8, (u16)(x - 2)); wr16(p1 + 16, (u16)(x - 2));
    wr16(p4 + 10, (u16)top); wr16(p1 + 22, (u16)top); wr16(p1 + 18, (u16)top);
    wr16(p4 + 14, (u16)(top + 2)); wr16(p2 + 22, (u16)(top + 2)); wr16(p1 + 14, (u16)(top + 2));
    wr16(p4 + 12, (u16)(right + 4)); wr16(p2 + 20, (u16)(right + 4)); wr16(p2 + 16, (u16)(right + 4));
    wr16(p4 + 8, (u16)(right + 2)); wr16(p2 + 12, (u16)(right + 2)); wr16(p1 + 20, (u16)(right + 2));
    wr16(p3 + 14, (u16)bottom); wr16(p2 + 14, (u16)bottom); wr16(p2 + 10, (u16)bottom);
    wr16(p3 + 10, (u16)(bottom - 2)); wr16(p2 + 18, (u16)(bottom - 2));
    /* couleurs (gris) */
    for (int i = 4; i < 7; i++) wr8(p1 + i, c1);
    wr16(p1 + 10, (u16)(bottom - 2));
    for (int i = 4; i < 7; i++) wr8(p2 + i, c2);
    for (int i = 4; i < 7; i++) { wr8(p3 + i, c3); wr8(p4 + i, c3); }
    add_prim(ot, p3); add_prim(ot, p4); add_prim(ot, p1); add_prim(ot, p2);
    /* fond : POLY_G4, haut à la luminosité k / 128, bas à k / 256 */
    wr16(bg + 8, (u16)(x - 3)); wr16(bg + 10, (u16)(top + 1));
    wr16(bg + 16, (u16)(right + 4)); wr16(bg + 18, (u16)(top + 1));
    wr16(bg + 24, (u16)(x - 3)); wr16(bg + 26, (u16)(bottom + 1));
    wr16(bg + 32, (u16)(right + 4)); wr16(bg + 34, (u16)(bottom + 1));
    wr32(bg + 28, rd32(col)); wr32(bg + 4, rd32(col));
    for (int i = 0; i < 3; i++) { u8 c = (u8)((rd8(col + i) * k) >> 7); wr8(bg + 28 + i, c); wr8(bg + 4 + i, c); }
    for (int i = 0; i < 2; i++) { u8 c = (u8)((rd8(col + i) * k) >> 8); wr8(bg + 20 + i, c); wr8(bg + 12 + i, c); }
    u8 cb = (u8)((rd8(col + 2) * k) >> 8);
    wr8(bg + 3, 8); wr8(bg + 7, 0x38);
    wr8(bg + 22, cb); wr8(bg + 14, cb);
    if (flags & 0x80) wr8(bg + 7, 0x3A);
    add_prim(ot, bg);
    /* page de texture : mode de mélange (bits du « dither » selon le type de GPU) */
    SP -= 48;
    wr8(tp + 3, 1);
    u32 e1 = (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2) ? 0xE1000800u : 0xE1000200u;
    SP += 48;
    wr32(tp + 4, (flags & 3) << 5 | e1);
    add_prim(ot, tp);
    return prim + 132;
}

/* ================================================================ texte, images, mémoire */

/* 0x8001EC64 : place la police (image en mémoire vidéo x, y ; palette cx, cy) et remet l'affichage du texte à
 * zéro (couleur neutre, écran 320 x 240) */
static void font_init(s32 x, s32 y, u32 cx, u32 cy) {
    wr32(FONT_U, (u32)((x % 64) * 4));
    wr32(FONT_V, (u32)(y % 256));
    wr16(FONT_CLUT, (u16)(cy << 6 | (((s32)cx >> 4) & 0x3f)));
    u32 tpage = ((u32)y & 0x100) >> 4 | ((u32)x & 0x3c0) >> 6;
    wr8(FONT_RGB + 2, 128); wr8(FONT_RGB + 1, 128); wr8(FONT_RGB, 128);
    wr16(SCREEN_W, 320);
    wr16(FONT_TPAGE, (u16)tpage);
    wr16(SCREEN_H, 240);
    wr32(TEXT_PARAM, 0);
}

/* lit un rectangle (x, y, w, h) de l'en-tête d'une image vers la pile du jeu */
static void rect_read(u32 rect, u32 src) { for (int i = 0; i < 4; i++) wr16(rect + 2 * i, rd16(src + 2 * i)); }
static u32 rect_bytes(u32 rect) { return (u32)((s32)rds16(rect + 4) * rds16(rect + 6)) * 2; }

/* 0x8001EE44 : envoie une image TIM en mémoire vidéo (palette d'abord si le drapeau 8 est mis) ; les coordonnées
 * positives remplacent celles du fichier (cx, cy : palette ; x, y : image) ; renvoie le nombre d'envois (2 pour la
 * palette, +1 pour l'image) */
static u32 tim_load(u32 tim, s32 cx, s32 cy, s32 x, s32 y) {
    SP -= 48;
    u32 rect = SP + 16, p, n = 0;
    if (rd32(tim + 4) & 8) {
        rect_read(rect, tim + 12);
        if (cx >= 0) wr16(rect, (u16)cx);
        if (cy >= 0) wr16(rect + 2, (u16)cy);
        CALL2(LOAD_IMAGE, rect, tim + 20);
        n = 2;
        p = tim + 20 + rect_bytes(rect);
    } else p = tim + 8;
    rect_read(rect, p + 4);
    p += 12;
    if (x >= 0) wr16(rect, (u16)x);
    if (y >= 0) wr16(rect + 2, (u16)y);
    if (rds16(rect + 4) > 0 && rds16(rect + 6) > 0) { CALL2(LOAD_IMAGE, rect, p); n++; }
    SP += 48;
    return n;
}

/* envoie les deux rectangles (palette puis image) d'une image du jeu : en-tête +4 palette, +12 image, +20 pixels ;
 * renvoie le nombre d'envois (2 pour la palette, +1 pour l'image) ou -1 */
static u32 image2_send(u32 rects, u32 p) {
    u32 n = 0;
    if (rds16(rects + 4) > 0 && rds16(rects + 6) > 0) {
        CALL2(LOAD_IMAGE, rects, p);
        p += rect_bytes(rects);
        n = 2;
    }
    if (rds16(rects + 12) > 0 && rds16(rects + 14) > 0) { CALL2(LOAD_IMAGE, rects + 8, p); n++; }
    return n ? n : (u32)-1;
}

/* 0x8001EFB0 : envoie une image du jeu en mémoire vidéo à sa place */
static u32 image_load(u32 img) {
    SP -= 48;
    u32 rects = SP + 16;
    rect_read(rects, img + 4); rect_read(rects + 8, img + 12);
    u32 n = image2_send(rects, img + 20);
    SP += 48;
    return n;
}

/* 0x8001F0B4 : même chose, les coordonnées positives remplaçant celles du fichier (cx, cy : palette ; x, y : image) */
static u32 UploadImage(u32 img, s32 cx, s32 cy, s32 x, s32 y) {
    SP -= 48;
    u32 rects = SP + 16;
    rect_read(rects, img + 4); rect_read(rects + 8, img + 12);
    if (cx >= 0) wr16(rects, (u16)cx);
    if (cy >= 0) wr16(rects + 2, (u16)cy);
    if (x >= 0) wr16(rects + 8, (u16)x);
    if (y >= 0) wr16(rects + 10, (u16)y);
    u32 n = image2_send(rects, img + 20);
    SP += 48;
    return n;
}

/* Tas du jeu : blocs chaînés, en-tête de 16 octets (+0 précédent, +4 suivant, +8 taille, +12 occupé) */
#define HB_PREV(b) ((b) + 0)
#define HB_NEXT(b) ((b) + 4)
#define HB_SIZE(b) ((b) + 8)
#define HB_USED(b) ((b) + 12)

/* 0x8001F220 : crée le tas entre start et end (alignés sur 16 octets) : un seul bloc libre */
static void heap_init(u32 start, u32 end) {
    start = (start + 15) & ~15u;
    end &= ~15u;
    wr32(HEAP_END, end);
    wr32(HEAP_LAST, start);
    wr32(HEAP_FIRST, start);
    wr32(HB_PREV(start), 0); wr32(HB_NEXT(start), 0);
    wr32(HB_SIZE(start), end - start - 16);
    wr32(HB_USED(start), 0);
    wr32(HEAP_COUNT, 0);
}

/* 0x8001F270 : malloc : premier bloc libre assez grand depuis le début du tas ; renvoie 0 s'il n'y en a pas (le
 * jeu s'arrête alors sur une instruction break, non imitée) */
static u32 heap_alloc(u32 size) {
    u32 b = rd32(HEAP_FIRST);
    size = (size + 15) & ~15u;
    while (rd32(HB_USED(b)) != 0 || rd32(HB_SIZE(b)) < size) {
        b = rd32(HB_NEXT(b));
        if (b == 0) return 0;
    }
    if (size + 16 < rd32(HB_SIZE(b))) {                       /* le reste devient un bloc libre */
        u32 nb = b + size + 16;
        wr32(HB_PREV(nb), b);
        wr32(HB_NEXT(nb), rd32(HB_NEXT(b)));
        wr32(HB_USED(nb), 0);
        wr32(HB_SIZE(nb), rd32(HB_SIZE(b)) - size - 16);
        wr32(HB_NEXT(b), nb);
        wr32(HB_SIZE(b), size);
        u32 next = rd32(HB_NEXT(nb));
        if (next == 0) wr32(HEAP_LAST, nb); else wr32(HB_PREV(next), nb);
    }
    wr32(HB_USED(b), 1);
    wr32(HEAP_COUNT, rd32(HEAP_COUNT) + 1);
    return b + 16;
}

/* 0x8001F35C : même chose depuis la fin du tas (le bloc pris est la fin du bloc libre) */
static u32 heap_alloc_high(u32 size) {
    u32 b = rd32(HEAP_LAST);
    size = (size + 15) & ~15u;
    while (rd32(HB_USED(b)) != 0 || rd32(HB_SIZE(b)) < size) {
        b = rd32(HB_PREV(b));
        if (b == 0) return 0;
    }
    u32 bsize = rd32(HB_SIZE(b));
    if (size + 16 < bsize) {
        u32 nb = b + (bsize - size);
        wr32(HB_PREV(nb), b);
        wr32(HB_SIZE(nb), size);
        wr32(HB_NEXT(nb), rd32(HB_NEXT(b)));
        wr32(HB_NEXT(b), nb);
        wr32(HB_USED(b), 0);
        wr32(HB_SIZE(b), rd32(HB_SIZE(b)) - size - 16);
        u32 next = rd32(HB_NEXT(nb));
        if (next == 0) wr32(HEAP_LAST, nb); else wr32(HB_PREV(next), nb);
        b = nb;
    }
    wr32(HB_USED(b), 1);
    wr32(HEAP_COUNT, rd32(HEAP_COUNT) + 1);
    return b + 16;
}

/* 0x8001F448 : free : rend le bloc, fusionné avec ses voisins libres ; renvoie 0 (-1 pour un pointeur nul) */
static u32 heap_free(u32 p) {
    if (p == 0) return (u32)-1;
    u32 h = p - 16, prev = rd32(HB_PREV(h)), next = rd32(HB_NEXT(h));
    if (prev != 0 && rd32(HB_USED(prev)) == 0) {             /* fusion avec le bloc d'avant */
        u32 after;
        if (next != 0 && rd32(HB_USED(next)) == 0) {         /* ... et celui d'après */
            wr32(HB_NEXT(prev), rd32(HB_NEXT(next)));
            wr32(HB_SIZE(prev), rd32(HB_SIZE(prev)) + 32 + rd32(HB_SIZE(h)) + rd32(HB_SIZE(next)));
            after = rd32(HB_NEXT(next));
        } else {
            u32 psize = rd32(HB_SIZE(prev));
            wr32(HB_NEXT(prev), next);
            wr32(HB_SIZE(prev), psize + 16 + rd32(HB_SIZE(h)));
            after = next;
        }
        if (after != 0) wr32(HB_PREV(after), prev); else wr32(HEAP_LAST, prev);
        wr32(HB_USED(prev), 0);
    } else {
        if (next != 0 && rd32(HB_USED(next)) == 0) {         /* fusion avec le bloc d'après */
            wr32(HB_NEXT(h), rd32(HB_NEXT(next)));
            wr32(HB_SIZE(h), rd32(HB_SIZE(h)) + 16 + rd32(HB_SIZE(next)));
            u32 after = rd32(HB_NEXT(next));
            if (after != 0) wr32(HB_PREV(after), h); else wr32(HEAP_LAST, h);
        }
        wr32(HB_USED(h), 0);
    }
    wr32(HEAP_COUNT, rd32(HEAP_COUNT) - 1);
    return 0;
}

/* 0x8001F578 : realloc sur place : réduit le bloc (ou l'agrandit sur le bloc libre qui suit) ; renvoie p, ou 0 si
 * c'est impossible. Le bloc qui suit le nouveau bloc libre ne reçoit pas de lien arrière (comme dans le jeu). */
static u32 heap_resize(u32 p, u32 newsize) {
    u32 size = (newsize + 15) & ~15u, h = p - 16;
    if (rd32(HB_USED(h)) == 0) return 0;
    u32 hsize = rd32(HB_SIZE(h)), next = rd32(HB_NEXT(h));
    if (newsize == hsize) return p;
    u32 total, tail;
    if (next == 0 || rd32(HB_USED(next)) == 1) {
        if (hsize < newsize) return 0;
        u32 nb = h + size + 16;
        wr32(HB_PREV(nb), h);
        wr32(HB_NEXT(nb), rd32(HB_NEXT(h)));
        wr32(HB_USED(nb), 0);
        wr32(HB_SIZE(nb), rd32(HB_SIZE(h)) - size - 16);
        wr32(HB_NEXT(h), nb);
        wr32(HB_SIZE(h), size);
        if (rd32(HB_NEXT(nb)) == 0) wr32(HEAP_LAST, nb);
        return p;
    }
    tail = rd32(HB_NEXT(next));                                /* en-tête du bloc libre lu avant d'écrire */
    total = hsize + 16 + rd32(HB_SIZE(next));
    if (total < size) return 0;
    u32 nb = h + size + 16;
    wr32(HB_PREV(nb), h);
    wr32(HB_NEXT(nb), tail);
    wr32(HB_USED(nb), 0);
    wr32(HB_SIZE(nb), total - size - 16);
    wr32(HB_NEXT(h), nb);
    wr32(HB_SIZE(h), size);
    return p;
}

/* ================================================================ libgte */

/* 0x800201AC : matrice de rotation du GTE */
static void SetRotMatrix(u32 m) { for (int i = 0; i < 5; i++) gte_write_ctrl(i, rd32(m + 4 * i)); }
/* 0x800201DC : translation du GTE */
static void SetTransMatrix(u32 m) { for (int i = 0; i < 3; i++) gte_write_ctrl(5 + i, rd32(m + 20 + 4 * i)); }
/* 0x800201FC : décalage de l'écran (OFX, OFY en 16.16) */
static void ReadGeomOffset(u32 ofx, u32 ofy) {
    wr32(ofx, (u32)((s32)gte_read_ctrl(24) >> 16));
    wr32(ofy, (u32)((s32)gte_read_ctrl(25) >> 16));
}
/* 0x8002021C : distance de l'écran (H) */
static u32 ReadGeomScreen(void) { return gte_read_ctrl(26); }
/* 0x8002004C : m->t = v ; renvoie m */
static u32 TransMatrix(u32 m, u32 v) {
    u32 x = rd32(v), y = rd32(v + 4), z = rd32(v + 8);
    wr32(m + 20, x); wr32(m + 24, y); wr32(m + 28, z);
    return m;
}
/* 0x80020330 : couleur d'un sommet éclairé (NCCS) */
static void NormalColorCol(u32 v, u32 in, u32 out) {
    gte_load(0, v); gte_load(1, v + 4); gte_load(6, in);
    gte_command(0x4B08041B);
    wr32(out, gte_read_data(22));
}
/* 0x80020350 : même chose pour trois sommets (NCCT) */
static void NormalColorCol3(u32 v0, u32 v1, u32 v2, u32 in, u32 o0, u32 o1, u32 o2) {
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4);
    gte_load(4, v2); gte_load(5, v2 + 4); gte_load(6, in);
    gte_command(0x4B18043F);
    wr32(o0, gte_read_data(20)); wr32(o1, gte_read_data(21)); wr32(o2, gte_read_data(22));
}
/* 0x8002040C : rotation + translation d'un SVECTOR, résultat en SVECTOR (IR1..IR3) ; renvoie le drapeau */
static u32 RotTransSV(u32 v, u32 out, u32 flag) {
    gte_load(0, v); gte_load(1, v + 4);
    gte_command(0x4A480012);
    u32 x = gte_read_data(9), y = gte_read_data(10);
    wr32(out + 4, gte_read_data(11));
    wr16(out, (u16)x); wr16(out + 2, (u16)y);
    u32 f = gte_read_ctrl(31);
    wr32(flag, f);
    return f;
}
/* 0x800211AC : rotation + translation, résultat en VECTOR (MAC1..MAC3) ; renvoie le drapeau */
static u32 RotTrans(u32 v, u32 out, u32 flag) {
    gte_load(0, v); gte_load(1, v + 4);
    gte_command(0x4A480012);
    wr32(out, gte_read_data(25)); wr32(out + 4, gte_read_data(26)); wr32(out + 8, gte_read_data(27));
    u32 f = gte_read_ctrl(31);
    wr32(flag, f);
    return f;
}
/* 0x8002050C : projette un point (RTPS) ; renvoie la profondeur pour la table d'ordre (SZ3 / 4) */
static u32 RotTransPers(u32 v, u32 sxy, u32 p, u32 flag) {
    gte_load(0, v); gte_load(1, v + 4);
    gte_command(0x4A180001);
    wr32(sxy, gte_read_data(14));
    wr32(p, gte_read_data(8));
    wr32(flag, gte_read_ctrl(31));
    return (u32)((s32)gte_read_data(19) >> 2);
}
/* 0x800249C8 : profondeurs des trois derniers points projetés */
static void ReadSZfifo3(u32 sz0, u32 sz1, u32 sz2) {
    wr32(sz0, gte_read_data(17)); wr32(sz1, gte_read_data(18)); wr32(sz2, gte_read_data(19));
}

/* 0x8001F6E8 : sinus d'un angle de 0 à 4095 (4096 = un tour, 1.0 = 4096), par la table d'un quart de tour */
static u32 sin_1(s32 a) {
    if (a <= 2048) return (u32)(s32)(a <= 1024 ? rds16(SIN_TABLE + 2 * a) : rds16(SIN_TABLE + 2 * (2048 - a)));
    if (a <= 3072) return (u32)-(s32)rds16(SIN_TABLE + 2 * (a - 2048));
    return (u32)-(s32)rds16(SIN_TABLE + 2 * (4096 - a));
}

/* 0x8001F6AC : sinus d'un angle quelconque */
static u32 rsin(s32 a) {
    SP -= 24;
    u32 r = a < 0 ? 0u - CALL1(SIN_1, (u32)-a & 0xfff) : CALL1(SIN_1, (u32)a & 0xfff);
    SP += 24;
    return r;
}

/* 0x8001F778 : cosinus d'un angle quelconque */
static u32 rcos(s32 a) {
    if (a < 0) a = -a;
    a &= 0xfff;
    if (a <= 2048) return (u32)(a <= 1024 ? (s32)rds16(SIN_TABLE + 2 * (1024 - a)) : -(s32)rds16(SIN_TABLE + 2 * (a - 1024)));
    if (a <= 3072) return (u32)-(s32)rds16(SIN_TABLE + 2 * (3072 - a));
    return (u32)(s32)rds16(SIN_TABLE + 2 * (a - 3072));
}

/* 0x8001F8F4 : prépare le GTE (correctifs du BIOS, coprocesseur 2 en service, profondeurs, distance de l'écran
 * 1000, brouillard, centre de l'écran à 0) */
static void InitGeom(void) {
    wr32(INITGEOM_RA, RA);
    CALL0(PATCH_GTE);
    wr32(PATCH_GTE_RA, 0x8001F904u);   /* _patch_gte garde son adresse de retour : celle de l'appel d'origine */
    COP0(12) |= 0x40000000u;
    gte_write_ctrl(29, 341);           /* ZSF3 */
    gte_write_ctrl(30, 256);           /* ZSF4 */
    gte_write_ctrl(26, 1000);          /* H */
    gte_write_ctrl(27, (u32)-4194);    /* DQA */
    gte_write_ctrl(28, 0x01400000);    /* DQB */
    gte_write_ctrl(24, 0);             /* OFX */
    gte_write_ctrl(25, 0);             /* OFY */
}

/* racine carrée par la table : x normalisé par le compte des zéros de tête du GTE ; renvoie la valeur de la table
 * pour x et le décalage (pair) dans *lz */
static s32 sqrt_table(u32 table, u32 x, u32 lz) {
    s32 idx = (s32)lz - 24 >= 0 ? (s32)(x << (((s32)lz - 24) & 31)) : (s32)x >> ((24 - (s32)lz) & 31);
    return rds16(table + 2 * (u32)(idx - 64));
}

/* 0x8001F97C : racine carrée entière */
static u32 SquareRoot0(u32 x) {
    gte_write_data(30, x);
    u32 lz = gte_read_data(31);
    if (lz == 32) return 0;
    lz &= ~1u;
    s32 sh = (31 - (s32)lz) >> 1;
    return (u32)sqrt_table(SQRT_TABLE, x, lz) << (sh & 31) >> 12;
}

/* 0x8001FCAC : racine carrée en virgule fixe (1.0 = 4096) */
static u32 SquareRoot12(u32 x) {
    gte_write_data(30, x);
    u32 lz = gte_read_data(31);
    if (lz == 32) return 0;
    lz &= ~1u;
    s32 sh = (19 - (s32)lz) >> 1;
    u32 r = (u32)sqrt_table(SQRT_TABLE, x, lz);
    return sh >= 0 ? r << (sh & 31) : r >> ((u32)-sh & 31);
}

/* 0x8001FB08 : routine en assembleur : normalise le vecteur (t0, t1, t2) (longueur 4096), rendu dans t0..t2 ;
 * v0 = carré de la longueur, v1 = son compte de zéros de tête (pair) */
static void normalize_t012(void) {
    u32 x = T0, y = T1, z = T2;
    gte_write_data(9, x); gte_write_data(10, y); gte_write_data(11, z);
    gte_command(0x4AA00428);                              /* SQR : carrés */
    u32 len2 = gte_read_data(25) + gte_read_data(26) + gte_read_data(27);
    gte_write_data(30, len2);
    u32 lz = gte_read_data(31) & ~1u;
    s32 sh = (31 - (s32)lz) >> 1;
    gte_write_data(8, (u32)sqrt_table(RSQRT_TABLE, len2, lz));   /* 1 / racine */
    gte_write_data(9, x); gte_write_data(10, y); gte_write_data(11, z);
    gte_command(0x4B90003D);                              /* GPF : produit par IR0 */
    T0 = (u32)((s32)gte_read_data(25) >> (sh & 31));
    T1 = (u32)((s32)gte_read_data(26) >> (sh & 31));
    T2 = (u32)((s32)gte_read_data(27) >> (sh & 31));
    V0 = len2; V1 = lz;
}

/* 0x8001FD4C : out = m * v pour un vecteur 32 bits (coupé en deux moitiés de 15 bits pour le GTE) ; renvoie out */
static u32 ApplyMatrixLV(u32 m, u32 v, u32 out) {
    for (int i = 0; i < 5; i++) gte_write_ctrl(i, rd32(m + 4 * i));
    u32 hi[3], lo[3];
    for (int i = 0; i < 3; i++) {
        s32 x = rds32(v + 4 * i);
        if (x < 0) {
            x = (s32)(0u - (u32)x);
            hi[i] = 0u - (u32)(x >> 15); lo[i] = 0u - ((u32)x & 0x7fff);
        } else { hi[i] = (u32)(x >> 15); lo[i] = (u32)x & 0x7fff; }
    }
    for (int i = 0; i < 3; i++) gte_write_data(9 + i, hi[i]);
    gte_command(0x4A41E012);                              /* MVMVA : rotation de IR, sans décalage */
    for (int i = 0; i < 3; i++) hi[i] = gte_read_data(25 + i) << 3;
    for (int i = 0; i < 3; i++) gte_write_data(9 + i, lo[i]);
    gte_command(0x4A49E012);                              /* MVMVA : rotation de IR, / 4096 */
    for (int i = 0; i < 3; i++) wr32(out + 4 * i, gte_read_data(25 + i) + hi[i]);
    return out;
}

/* 0x8002007C : multiplie chaque colonne j de la matrice par v[j] (1.0 = 4096) ; renvoie m */
static u32 ScaleMatrix(u32 m, u32 v) {
    u32 k[3] = { rd32(v), rd32(v + 4), rd32(v + 8) };
    for (int i = 0; i < 9; i++) {
        s32 x = (s32)((u32)(s32)rds16(m + 2 * i) * k[i % 3]) >> 12;
        if (i == 8) wr32(m + 16, (u32)x);                 /* le dernier est écrit sur un mot entier */
        else wr16(m + 2 * i, (u16)x);
    }
    return m;
}

/* 0x8002053C : projette 4 points ; renvoie la profondeur du dernier (SZ / 4) */
static u32 RotTransPers4(u32 v0, u32 v1, u32 v2, u32 v3) {
    u32 sxy0 = game_arg(4), sxy1 = game_arg(5), sxy2 = game_arg(6), sxy3 = game_arg(7), p = game_arg(8),
        flag = game_arg(9);
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(0x4A280030);                              /* RTPT */
    wr32(sxy0, gte_read_data(12)); wr32(sxy1, gte_read_data(13)); wr32(sxy2, gte_read_data(14));
    u32 f = gte_read_ctrl(31);
    gte_load(0, v3); gte_load(1, v3 + 4);
    gte_command(0x4A180001);                              /* RTPS */
    wr32(sxy3, gte_read_data(14)); wr32(p, gte_read_data(8));
    wr32(flag, gte_read_ctrl(31) | f);
    return (u32)((s32)gte_read_data(19) >> 2);
}

/* 0x8002063C : projette un triangle ; s'il est de face (NCLIP > 0) : points, profondeur moyenne (AVSZ3) ;
 * renvoie la valeur de NCLIP */
static u32 RotAverageNclip3(u32 v0, u32 v1, u32 v2, u32 sxy0) {
    u32 sxy1 = game_arg(4), sxy2 = game_arg(5), p = game_arg(6), otz = game_arg(7), flag = game_arg(8);
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(0x4A280030);                              /* RTPT */
    wr32(flag, gte_read_ctrl(31));
    gte_command(0x4B400006);                              /* NCLIP */
    u32 n = gte_read_data(24);
    if ((s32)n > 0) {
        wr32(sxy0, gte_read_data(12)); wr32(sxy1, gte_read_data(13)); wr32(sxy2, gte_read_data(14));
        wr32(p, gte_read_data(8));
        gte_command(0x4B58002D);                          /* AVSZ3 */
        wr32(otz, gte_read_data(7));
    }
    return n;
}

/* 0x800206CC : même chose pour un quadrilatère (AVSZ4) */
static u32 RotAverageNclip4(u32 v0, u32 v1, u32 v2, u32 v3) {
    u32 sxy0 = game_arg(4), sxy1 = game_arg(5), sxy2 = game_arg(6), sxy3 = game_arg(7), p = game_arg(8),
        otz = game_arg(9), flag = game_arg(10);
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(0x4A280030);                              /* RTPT */
    u32 f = gte_read_ctrl(31);
    wr32(flag, f);
    gte_command(0x4B400006);                              /* NCLIP */
    u32 n = gte_read_data(24);
    if ((s32)n > 0) {
        wr32(sxy0, gte_read_data(12)); wr32(sxy1, gte_read_data(13)); wr32(sxy2, gte_read_data(14));
        gte_load(0, v3); gte_load(1, v3 + 4);
        gte_command(0x4A180001);                          /* RTPS */
        wr32(sxy3, gte_read_data(14));
        u32 f2 = gte_read_ctrl(31);
        wr32(p, gte_read_data(8));
        wr32(flag, f2 | f);
        gte_command(0x4B68002E);                          /* AVSZ4 */
        wr32(otz, gte_read_data(7));
    }
    return n;
}

/* sinus et cosinus d'un angle par la table des couples (sinus en bas, cosinus en haut de chaque mot) */
static void sincos(s32 a, s32 *s, s32 *c) {
    u32 w = rd32(RCOSSIN_TABLE + 4 * (((u32)(a < 0 ? -a : a)) & 0xfff));
    *s = (s16)w; *c = (s32)w >> 16;
    if (a < 0) *s = -*s;
}
static s32 mul12(s32 a, s32 b) { return (s32)((u32)a * (u32)b) >> 12; }

/* 0x8002077C : matrice de rotation d'après trois angles (r : SVECTOR x, y, z) ; renvoie m */
static u32 RotMatrix(u32 r, u32 m) {
    s32 sx, cx, sy, cy, sz, cz;
    sincos(rds16(r), &sx, &cx);
    sincos(rds16(r + 2), &sy, &cy);
    sincos(rds16(r + 4), &sz, &cz);
    wr16(m + 4, (u16)sy);
    wr16(m + 10, (u16)((s32)(0u - (u32)cy * (u32)sx) >> 12));
    wr16(m + 16, (u16)mul12(cy, cx));
    wr16(m + 0, (u16)mul12(cz, cy));
    wr16(m + 2, (u16)((s32)(0u - (u32)sz * (u32)cy) >> 12));
    s32 a = mul12(cz, -sy);
    wr16(m + 6, (u16)(mul12(sz, cx) - mul12(a, sx)));
    wr16(m + 12, (u16)(mul12(sz, sx) + mul12(a, cx)));
    s32 b = mul12(sz, -sy);
    wr16(m + 8, (u16)(mul12(cz, cx) + mul12(b, sx)));
    wr16(m + 14, (u16)(mul12(cz, sx) - mul12(b, cx)));
    return m;
}

/* tourne deux lignes (a, b : décalages en octets) de la matrice : a' = c.a - s.b, b' = s.a + c.b */
static void rotate_rows(u32 m, u32 a, u32 b, s32 s, s32 c) {
    s32 ra[3], rb[3];
    for (int i = 0; i < 3; i++) { ra[i] = rds16(m + a + 2 * i); rb[i] = rds16(m + b + 2 * i); }
    for (int i = 0; i < 3; i++) wr16(m + a + 2 * i, (u16)((s32)((u32)c * (u32)ra[i] - (u32)s * (u32)rb[i]) >> 12));
    for (int i = 0; i < 3; i++) wr16(m + b + 2 * i, (u16)((s32)((u32)s * (u32)ra[i] + (u32)c * (u32)rb[i]) >> 12));
}
/* 0x80020A0C, 0x80020BAC, 0x80020D4C : rotation de la matrice autour de x, y, z ; renvoient m */
static u32 RotMatrixX(s32 r, u32 m) { s32 s, c; sincos(r, &s, &c); rotate_rows(m, 6, 12, s, c); return m; }
static u32 RotMatrixY(s32 r, u32 m) { s32 s, c; sincos(r, &s, &c); rotate_rows(m, 0, 12, -s, c); return m; }
static u32 RotMatrixZ(s32 r, u32 m) { s32 s, c; sincos(r, &s, &c); rotate_rows(m, 0, 6, s, c); return m; }

/* ================================================================ découpage des polygones proches */
/* Sommet de découpage (44 octets) : +0 SVECTOR position, +8 VECTOR position vue (z en +16), +20 profondeur,
 * +24 XY à l'écran, +28 couleur, +32 UV, +36 et +40 z rapporté aux bords de la vue (x et y). Les variables sont
 * adressées par gp dans le jeu (gp = CLIP_BUF_PTR). */

static s32 div32(s32 a, s32 b) { return (b == -1 && a == (s32)0x80000000) ? a : a / b; }

/* 0x80020EEC : règle le découpage : tampon de 3 sommets, demi-largeur et demi-hauteur de la vue, distance de
 * l'écran, plans proche et lointain ; renvoie le rapport demi-hauteur / distance */
static u32 clip_setup(u32 buf, s32 w, s32 h, s32 d) {
    u32 gp = P->cpu.r[28];
    s32 hw = w / 2, hh = h / 2;
    s32 kx = div32((s32)((u32)d << 12), hw), ky = div32((s32)((u32)d << 12), hh);
    s32 rx = div32((s32)((u32)hw << 12), d), ry = div32((s32)((u32)hh << 12), d);
    wr32(gp + 0, buf);
    wr32(gp + 108, game_arg(4));
    wr32(gp + 104, game_arg(5));
    wr32(gp + 92, (u32)kx);
    wr32(gp + 100, (u32)ky);
    wr32(gp + 88, (u32)rx);
    wr32(gp + 96, (u32)ry);
    return (u32)ry;
}

/* 0x80021B28 : mélange de deux SVECTOR : out = (a.wa + b.wb) / 4096 ; renvoie LZCR du GTE */
static u32 blend_svector(u32 a, u32 b, u32 wa, u32 wb, u32 out) {
    u32 w0 = rd32(a), w1 = rd32(a + 4);
    gte_write_data(8, wa);
    gte_write_data(9, w0 & 0xffff); gte_write_data(10, (u32)((s32)w0 >> 16)); gte_write_data(11, w1 & 0xffff);
    gte_command(0x4B98003D);                              /* GPF */
    w0 = rd32(b); w1 = rd32(b + 4);
    u32 r = gte_read_data(31);
    gte_write_data(8, wb);
    gte_write_data(9, w0 & 0xffff); gte_write_data(10, (u32)((s32)w0 >> 16)); gte_write_data(11, w1 & 0xffff);
    gte_command(0x4BA8003E);                              /* GPL */
    wr32(out, (gte_read_data(9) & 0xffff) | gte_read_data(10) << 16);
    wr32(out + 4, gte_read_data(11));
    return r;
}

/* 0x80021C38 (n = 2 : UV) et 0x80021C98 (n = 3 : couleur) : même mélange sur des octets */
static u32 blend_bytes(int n, u32 a, u32 b, u32 wa, u32 wb, u32 out) {
    gte_write_data(8, wa);
    for (int i = 0; i < n; i++) gte_write_data(9 + i, rd8(a + i));
    gte_command(0x4B90003D);                              /* GPF */
    u32 r = gte_read_data(31);
    gte_write_data(8, wb);
    for (int i = 0; i < n; i++) gte_write_data(9 + i, rd8(b + i));
    gte_command(0x4BA0003E);                              /* GPL */
    for (int i = 0; i < n; i++) wr8(out + i, (u8)((s32)gte_read_data(25 + i) >> 12));
    return r;
}

/* projette un sommet de découpage dans la vue : position vue, puis z rapporté aux bords ; renvoie le dernier */
static u32 clip_vertex_view(u32 v, u32 flag) {
    CALL3(ROT_TRANS, v, v + 8, flag);
    s32 z = rds32(v + 16);
    wr32(v + 36, (u32)mul12(z, rds32(CLIP_RX)));
    s32 ky = mul12(rds32(v + 16), rds32(CLIP_RY));
    wr32(v + 40, (u32)ky);
    return (u32)ky;
}

/* 0x80023724 (texturé) et 0x80024598 (texturé et ombré) : point du bord a-b à la fraction num / den ; out est
 * un sommet de découpage complet ; renvoie son z rapporté au bord y */
static u32 clip_lerp(int shaded, u32 a, u32 b, u32 out, s32 num, s32 den) {
    s32 t = den != 0 ? div32((s32)((u32)num << 12), den) : 0, u = 4096 - t;
    SP -= 56;
    wr32(SP + 16, out);
    CALL4(BLEND_SVECTOR, a, b, (u32)u, (u32)t);
    wr32(SP + 16, out + 32);
    CALL4(BLEND_UV, a + 32, b + 32, (u32)u, (u32)t);
    if (shaded) { wr32(SP + 16, out + 28); CALL4(BLEND_RGB, a + 28, b + 28, (u32)u, (u32)t); }
    u32 r = clip_vertex_view(out, SP + 24);
    SP += 56;
    return r;
}

/* copie 8 octets (SVECTOR) */
static void copy8(u32 dst, u32 src) { for (int i = 0; i < 8; i++) wr8(dst + i, rd8(src + i)); }

/* remplit les 3 sommets de découpage (positions et UV, couleurs si rgb) et les passe dans la vue ; la liste out
 * reçoit leurs adresses ; renvoie le nombre de sommets après découpage (clipper) */
static u32 clip_triangle(u32 clipper, const u32 pos[3], const u32 uv[3], const u32 *rgb, u32 out, u32 flag) {
    for (int i = 0; i < 3; i++) copy8(rd32(CLIP_BUF_PTR) + 44 * i, pos[i]);
    for (int i = 0; i < 3; i++) wr16(rd32(CLIP_BUF_PTR) + 44 * i + 32, rd16(uv[i]));
    if (rgb) for (int i = 0; i < 3; i++)
        for (int k = 0; k < 4; k++) wr8(rd32(CLIP_BUF_PTR) + 44 * i + 28 + k, rd8(rgb[i] + k));
    for (int i = 0; i < 3; i++) {
        u32 v = rd32(CLIP_BUF_PTR) + 44 * i;
        clip_vertex_view(v, flag);
        wr32(out + 4 * i, v);
    }
    return CALL2(clipper, 3, out);
}

/* 0x80022C08 : triangle texturé (pos a0..a2, UV a3 et args 4, 5, liste de sortie arg 6) */
static u32 clip_tri_ft(u32 p0, u32 p1, u32 p2, u32 uv0) {
    u32 pos[3] = { p0, p1, p2 }, uv[3] = { uv0, game_arg(4), game_arg(5) }, out = game_arg(6);
    SP -= 48;
    u32 r = clip_triangle(CLIP_POLY_FT, pos, uv, 0, out, SP + 16);
    SP += 48;
    return r;
}

/* 0x80023998 : triangle texturé et ombré (couleurs : args 6 à 8, liste de sortie arg 9) */
static u32 clip_tri_gt(u32 p0, u32 p1, u32 p2, u32 uv0) {
    u32 pos[3] = { p0, p1, p2 }, uv[3] = { uv0, game_arg(4), game_arg(5) },
        rgb[3] = { game_arg(6), game_arg(7), game_arg(8) }, out = game_arg(9);
    SP -= 48;
    u32 r = clip_triangle(CLIP_POLY_GT, pos, uv, rgb, out, SP + 16);
    SP += 48;
    return r;
}

/* 0x80022AE8 et 0x80023840 : découpe le triangle puis projette à l'écran chaque sommet obtenu ; nargs : nombre
 * d'arguments sur la pile (3 ou 6, le dernier est la liste des sommets) ; renvoie leur nombre */
static u32 clip_tri_project(u32 clip, int nargs, u32 frame) {
    u32 a0 = A0, a1 = A1, a2 = A2, a3 = A3, args[6], list;
    for (int i = 0; i < nargs; i++) args[i] = game_arg(4 + i);
    list = args[nargs - 1];
    SP -= frame;
    for (int i = 0; i < nargs; i++) wr32(SP + 16 + 4 * i, args[i]);
    s32 n = (s32)CALL4(clip, a0, a1, a2, a3);
    for (s32 i = 0; i < n; i++) {
        u32 v = rd32(list + 4 * (u32)i);
        CALL4(ROT_TRANS_PERS, v, v + 24, v + 20, SP + 16 + 4 * nargs + (nargs == 3 ? 4 : 0));
    }
    SP += frame;
    return (u32)n;
}

/* ================================================================ rendu des maillages proches (subdivision) */

/* 0x80024A48 : projette un triangle ; s'il est de face : points, couleurs éclairées des trois normales (NCCT),
 * profondeur moyenne ; renvoie la valeur de NCLIP */
static u32 RotAverageNclipColorCol3(u32 v0, u32 v1, u32 v2, u32 n0) {
    u32 n1 = game_arg(4), n2 = game_arg(5), in = game_arg(6), sxy0 = game_arg(7), sxy1 = game_arg(8),
        sxy2 = game_arg(9), c0 = game_arg(10), c1 = game_arg(11), c2 = game_arg(12), otz = game_arg(13),
        flag = game_arg(14);
    gte_load(0, v0); gte_load(1, v0 + 4); gte_load(2, v1); gte_load(3, v1 + 4); gte_load(4, v2); gte_load(5, v2 + 4);
    gte_command(0x4A280030);                              /* RTPT */
    wr32(flag, gte_read_ctrl(31));
    gte_command(0x4B400006);                              /* NCLIP */
    u32 n = gte_read_data(24);
    gte_load(0, n0);                                      /* (aussi chargé quand le triangle est de dos) */
    if ((s32)n <= 0) return n;
    gte_load(1, n0 + 4); gte_load(2, n1); gte_load(3, n1 + 4); gte_load(4, n2); gte_load(5, n2 + 4);
    gte_load(6, in);
    gte_command(0x4B18043F);                              /* NCCT */
    wr32(sxy0, gte_read_data(12)); wr32(sxy1, gte_read_data(13)); wr32(sxy2, gte_read_data(14));
    wr32(c0, gte_read_data(20)); wr32(c1, gte_read_data(21)); wr32(c2, gte_read_data(22));
    gte_command(0x4B58002D);                              /* AVSZ3 */
    wr32(otz, gte_read_data(7));
    return n;
}

/* Subdivision d'un triangle texturé trop proche de la caméra. Sommet (24 octets) : +0 SVECTOR, +8 UV, +12 couleur,
 * +16 XY à l'écran, +20 SZ. Zone de travail d'un niveau (88 octets) : 3 milieux (+0, +24, +48), adresses des 3
 * sommets du triangle (+72, +76, +80), adresse de retour gardée (+84). face : +0 profondeur de subdivision,
 * +4 largeur, +8 hauteur de l'écran, puis la face lue par poly_ft3_set. */
static void emit_ft3(u32 *prim, u32 face, u32 a, u32 b, u32 c) {
    T0 = a; T1 = b; T2 = c;                               /* poly_ft3_set prend ses sommets dans t0..t2 */
    CALL2(POLY_FT3_SET, *prim, face);
    *prim = A0;
}

/* 0x80024D98 (routine en assembleur, récursive) : renvoie l'adresse qui suit les primitives (aussi dans a0) ;
 * ra : l'adresse de retour que le jeu garde dans la zone de travail */
static u32 subdiv_ft3(u32 prim, u32 face, u32 depth, u32 w, u32 ra) {
    u32 in[3] = { rd32(w + 72), rd32(w + 76), rd32(w + 80) };
    u32 half = (u32)((s32)gte_read_ctrl(26) >> 1);
    if (rd32(in[0] + 20) < half && rd32(in[1] + 20) < half && rd32(in[2] + 20) < half) return prim;   /* trop près */
    u32 hw = rd32(face + 4) >> 1, hh = rd32(face + 8) >> 1;
    s32 c = (s32)gte_read_ctrl(24) >> 16;                 /* hors de l'écran à droite, à gauche, en bas, en haut */
    s32 lim = c + (s32)hw;
    if (lim < rds16(in[0] + 16) && lim < rds16(in[1] + 16) && lim < rds16(in[2] + 16)) return prim;
    lim = c - (s32)hw;
    if (rds16(in[0] + 16) < lim && rds16(in[1] + 16) < lim && rds16(in[2] + 16) < lim) return prim;
    c = (s32)gte_read_ctrl(25) >> 16;
    lim = c + (s32)hh;
    if (lim < rds16(in[0] + 18) && lim < rds16(in[1] + 18) && lim < rds16(in[2] + 18)) return prim;
    lim = c - (s32)hh;
    if (rds16(in[0] + 18) < lim && rds16(in[1] + 18) < lim && rds16(in[2] + 18) < lim) return prim;
    /* milieux des côtés : m0 = (s0 + s1) / 2, m1 = (s1 + s2) / 2, m2 = (s2 + s0) / 2, projetés par le GTE */
    u32 m[3] = { w, w + 24, w + 48 };
    for (int k = 0; k < 3; k++)
        for (int off = 0; off < 6; off += 2)
            wr16(m[k] + off, (u16)((rds16(in[k] + off) + rds16(in[(k + 1) % 3] + off)) >> 1));
    gte_load(0, m[0]); gte_load(1, m[0] + 4); gte_load(2, m[1]); gte_load(3, m[1] + 4); gte_load(4, m[2]); gte_load(5, m[2] + 4);
    gte_command(0x4A280030);                              /* RTPT */
    for (int off = 8; off < 10; off++)
        for (int k = 0; k < 3; k++) wr8(m[k] + off, (u8)((rd8(in[k] + off) + rd8(in[(k + 1) % 3] + off)) >> 1));
    depth++;
    wr32(m[0] + 16, gte_read_data(12));
    if (rd32(face) == depth) {                            /* dernier niveau : 4 triangles */
        wr32(m[1] + 16, gte_read_data(13)); wr32(m[2] + 16, gte_read_data(14));
        emit_ft3(&prim, face, rd32(w + 76), m[1], m[0]);
        emit_ft3(&prim, face, m[0], m[1], m[2]);
        emit_ft3(&prim, face, rd32(w + 72), m[0], m[2]);
        emit_ft3(&prim, face, rd32(w + 80), m[2], m[1]);
        return prim;
    }
    for (int k = 0; k < 3; k++) wr32(m[k] + 20, gte_read_data(17 + k));
    for (int k = 0; k < 3; k++) wr32(m[k] + 16, gte_read_data(12 + k));
    u32 nw = w + 88;                                      /* niveau suivant : 4 triangles subdivisés */
    wr32(nw + 84, ra);
    static const u32 rets[4] = { 0x80025094u, 0x800250B4u, 0x800250D4u, 0x800250F4u };   /* adresses de retour */
    for (int t = 0; t < 4; t++) {
        u32 a, b, cc;
        switch (t) {
        case 0: a = rd32(w + 72); b = m[0]; cc = m[2]; break;
        case 1: a = rd32(w + 76); b = m[1]; cc = m[0]; break;
        case 2: a = rd32(w + 80); b = m[2]; cc = m[1]; break;
        default: a = m[0]; b = m[1]; cc = m[2]; break;
        }
        wr32(nw + 72, a); wr32(nw + 76, b); wr32(nw + 80, cc);
        prim = subdiv_ft3(prim, face, depth, nw, rets[t]);
    }
    return prim;
}

/* pose la face (couleur, page, profondeur dans la table d'ordre) dans la zone de travail après projection */
static void mesh_face_setup(u32 work, u32 f, u32 s0, u32 s1, u32 s2, u32 ot, u32 shift, u32 otz) {
    CALL3(READ_SZFIFO3, s0 + 20, s1 + 20, s2 + 20);
    u32 z = (rd16(otz) - rd32(ot + 8)) >> (shift & 31);
    wr32(work + 20, rd32(ot + 4) + z * 4);                /* entrée de la table d'ordre */
    wr8(work + 19, (u8)(rd8(f + 3) | rd32(SEMI_TRANS) << 1));
    wr16(work + 12, rd16(f + 6));                         /* palette */
    wr16(work + 14, rd16(f + 10));                        /* page de texture */
    wr32(s0 + 8, rd32(f + 4)); wr32(s1 + 8, rd32(f + 8)); wr32(s2 + 8, rd32(f + 12));   /* UV */
}

/* 0x800246D0 : dessine les faces texturées d'un maillage (24 octets par face : +3 code, +4 UV0, +6 palette,
 * +8 UV1, +10 page, +12 UV2, +16 normale, +18..+22 sommets ; bit 2 de +2 : sans test de face) avec subdivision
 * des triangles proches ; renvoie l'adresse qui suit les primitives */
static u32 draw_mesh_ft3(u32 faces, u32 verts, u32 normals, u32 prim) {
    u32 count = game_arg(4), shift = game_arg(5), ot = game_arg(6), work = game_arg(7);
    SP -= 136;
    u32 s0 = work + 24, s1 = work + 48, s2 = work + 72, otz = SP + 68;
    wr32(SP + 64, 0x24808080u);                           /* couleur de base (code POLY_FT3) */
    wr32(work + 168, s0); wr32(work + 172, s1); wr32(work + 176, s2);
    wr32(SP + 80, work + 96);
    for (u32 i = 0; i < count; i++) {
        u32 f = faces + 24 * i, p = f + 12;
        copy8(s0, verts + 8 * rd16(p + 6)); copy8(s1, verts + 8 * rd16(p + 8)); copy8(s2, verts + 8 * rd16(p + 10));
        u32 n = normals + 8 * rd16(p + 4);
        if (!(rd8(f + 2) & 2)) {
            u32 args[11] = { n, n, SP + 64, s0 + 16, s1 + 16, s2 + 16, work + 16, s1 + 12, s2 + 12, otz, SP + 72 };
            for (int k = 0; k < 11; k++) wr32(SP + 16 + 4 * k, args[k]);
            if ((s32)CALL4(ROT_NCLIP_COL3, s0, s1, s2, n) <= 0) continue;   /* de dos */
        } else {
            wr32(SP + 16, s1 + 16); wr32(SP + 20, s2 + 16); wr32(SP + 24, SP + 76); wr32(SP + 28, SP + 72);
            wr16(otz, (u16)CALL4(ROT_AVERAGE3, s0, s1, s2, s0 + 16));
            wr32(SP + 16, work + 16); wr32(SP + 20, s1 + 12); wr32(SP + 24, s2 + 12);
            CALL4(NORMAL_COLOR_COL3, n, n, n, SP + 64);
        }
        mesh_face_setup(work, f, s0, s1, s2, ot, shift, otz);
        prim = subdiv_ft3(prim, work, 0, rd32(SP + 80), 0x80024978u);
    }
    SP += 136;
    T0 = count;                                           /* le jeu rend t0 = nombre de faces */
    return prim;
}

/* 0x80024B18 : même chose pour des faces ombrées (28 octets : une normale par sommet), subdivision par
 * 0x80025198 */
static u32 draw_mesh_gt3(u32 faces, u32 verts, u32 normals, u32 prim) {
    u32 count = game_arg(4), shift = game_arg(5), ot = game_arg(6), work = game_arg(7);
    SP -= 136;
    u32 s0 = work + 24, s1 = work + 48, s2 = work + 72, otz = SP + 68;
    wr32(SP + 64, 0x34808080u);                           /* couleur de base (code POLY_GT3) */
    wr32(work + 168, s0); wr32(work + 172, s1); wr32(work + 176, s2);
    wr32(SP + 80, work + 96);
    for (u32 i = 0; i < count; i++) {
        u32 f = faces + 28 * i, p = f + 12;
        copy8(s0, verts + 8 * rd16(p + 6)); copy8(s1, verts + 8 * rd16(p + 10)); copy8(s2, verts + 8 * rd16(p + 14));
        u32 args[11] = { normals + 8 * rd16(p + 8), normals + 8 * rd16(p + 12), SP + 64, s0 + 16, s1 + 16, s2 + 16,
                         s0 + 12, s1 + 12, s2 + 12, otz, SP + 72 };
        for (int k = 0; k < 11; k++) wr32(SP + 16 + 4 * k, args[k]);
        if ((s32)CALL4(ROT_NCLIP_COL3, s0, s1, s2, normals + 8 * rd16(p + 4)) <= 0) continue;
        mesh_face_setup(work, f, s0, s1, s2, ot, shift, otz);
        u32 slot = rd32(SP + 80) + 88 + 84;               /* adresse de retour gardée par la subdivision */
        prim = CALL4(SUBDIV_GT3, prim, work, 0, rd32(SP + 80));
        if (rd32(slot) == 0xFFFFFFF0u) wr32(slot, 0x80024D40u);   /* appel depuis le C : l'adresse du jeu */
    }
    SP += 136;
    T0 = count;                                           /* le jeu rend t0 = nombre de faces */
    return prim;
}

/* ---------------------------------------------------------------- registres -> C */
static void pads_init_(void)      { pads_init(); }
static void ReadPads_(void)       { V0 = ReadPads(A0, A1); }
static void pad_misc_clear_(void) { pad_misc_clear(); }
static void pads_aux_reset_(void) { pads_aux_reset(); }
static void link_open_(void)      { link_open(); }
static void link_exchange_(void)  { V0 = link_exchange((s32)A0, A1); }
static void link_connect_(void)   { V0 = link_connect((s32)A0); }
static void link_reset_(void)     { link_reset(); }
static void loadjob_reset_(void)  { V0 = loadjob_reset(A0, A1); }
static void text_set_param_(void)   { text_set_param(A0); }
static void SetRotMatrix_(void)   { SetRotMatrix(A0); }
static void SetTransMatrix_(void) { SetTransMatrix(A0); }
static void loadjob_menu_(void)  { V0 = loadjob_menu(A0, A1); }
static void loadjob_event_(void) { V0 = loadjob_event(A0, A1); }
static void font_init_(void)     { font_init((s32)A0, (s32)A1, A2, A3); }
static void tim_load_(void)      { V0 = tim_load(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }
static void image_load_(void)    { V0 = image_load(A0); }
static void UploadImage_(void)   { V0 = UploadImage(A0, (s32)A1, (s32)A2, (s32)A3, (s32)game_arg(4)); }
static void heap_init_(void)     { heap_init(A0, A1); }
static void heap_alloc_(void)    { V0 = heap_alloc(A0); }
static void heap_alloc_high_(void) { V0 = heap_alloc_high(A0); }
static void heap_free_(void)     { V0 = heap_free(A0); }
static void heap_resize_(void)   { V0 = heap_resize(A0, A1); }
static void ReadGeomOffset_(void) { ReadGeomOffset(A0, A1); }
static void ReadGeomScreen_(void) { V0 = ReadGeomScreen(); }
static void TransMatrix_(void)    { V0 = TransMatrix(A0, A1); }
static void NormalColorCol_(void) { NormalColorCol(A0, A1, A2); }
static void NormalColorCol3_(void){ NormalColorCol3(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void RotTransSV_(void)     { V0 = RotTransSV(A0, A1, A2); }
static void RotTrans_(void)       { V0 = RotTrans(A0, A1, A2); }
static void RotTransPers_(void)   { V0 = RotTransPers(A0, A1, A2, A3); }
static void ReadSZfifo3_(void)    { ReadSZfifo3(A0, A1, A2); }

static void sin_1_(void)         { V0 = sin_1((s32)A0); }
static void rsin_(void)          { V0 = rsin((s32)A0); }
static void rcos_(void)          { V0 = rcos((s32)A0); }
static void InitGeom_(void)      { InitGeom(); }
static void SquareRoot0_(void)   { V0 = SquareRoot0(A0); }
static void SquareRoot12_(void)  { V0 = SquareRoot12(A0); }
static void ApplyMatrixLV_(void) { V0 = ApplyMatrixLV(A0, A1, A2); }
static void ScaleMatrix_(void)   { V0 = ScaleMatrix(A0, A1); }
static void RotTransPers4_(void) { V0 = RotTransPers4(A0, A1, A2, A3); }
static void RotAverageNclip3_(void) { V0 = RotAverageNclip3(A0, A1, A2, A3); }
static void RotAverageNclip4_(void) { V0 = RotAverageNclip4(A0, A1, A2, A3); }
static void RotMatrix_(void)     { V0 = RotMatrix(A0, A1); }
static void RotMatrixX_(void)    { V0 = RotMatrixX((s32)A0, A1); }
static void RotMatrixY_(void)    { V0 = RotMatrixY((s32)A0, A1); }
static void RotMatrixZ_(void)    { V0 = RotMatrixZ((s32)A0, A1); }
static void clip_setup_(void)    { V0 = clip_setup(A0, (s32)A1, (s32)A2, (s32)A3); }
static void blend_svector_(void) { V0 = blend_svector(A0, A1, A2, A3, game_arg(4)); }
static void blend_uv_(void)      { V0 = blend_bytes(2, A0, A1, A2, A3, game_arg(4)); }
static void blend_rgb_(void)     { V0 = blend_bytes(3, A0, A1, A2, A3, game_arg(4)); }
static void clip_lerp_ft_(void)  { V0 = clip_lerp(0, A0, A1, A2, (s32)A3, (s32)game_arg(4)); }
static void clip_lerp_gt_(void)  { V0 = clip_lerp(1, A0, A1, A2, (s32)A3, (s32)game_arg(4)); }
static void clip_tri_ft_(void)   { V0 = clip_tri_ft(A0, A1, A2, A3); }
static void clip_tri_gt_(void)   { V0 = clip_tri_gt(A0, A1, A2, A3); }
static void clip_tri_ft_project_(void) { V0 = clip_tri_project(CLIP_TRI_FT, 3, 64); }
static void clip_tri_gt_project_(void) { V0 = clip_tri_project(CLIP_TRI_GT, 6, 72); }

static void draw_window_(void) {
    V0 = draw_window(A0, A1, (s32)A2, (s32)A3, (s32)game_arg(4), (s32)game_arg(5), (s32)game_arg(6), game_arg(7),
                     game_arg(8), game_arg(9));
}

static void RotAverageNclipColorCol3_(void) { V0 = RotAverageNclipColorCol3(A0, A1, A2, A3); }
static void subdiv_ft3_(void)    { u32 r = subdiv_ft3(A0, A1, A2, A3, RA); V0 = r; A0 = r; }
/* 0x80024D90 : deux instructions (a3 = face + 96, a2 = 0) qui tombent dans subdiv_ft3 : valable tant que le code
 * de 0x80024D98 est celui d'origine (même CRC sur les deux disques) */
static void subdiv_ft3_top_(void) { u32 r = subdiv_ft3(A0, A1, 0, A1 + 96, RA); V0 = r; A0 = r; }
static void draw_mesh_ft3_(void) { V0 = draw_mesh_ft3(A0, A1, A2, A3); }
static void draw_mesh_gt3_(void) { V0 = draw_mesh_gt3(A0, A1, A2, A3); }

const GameFn game_main_b[] = {
    { 0x8001B424, 62, 0xF658DC6B, pads_init_,      "pads_init",      0,      15830 },
    { 0x8001B51C, 83, 0xE9AF8D0E, ReadPads_,       "ReadPads",       OUT_V0, 40 },
    { 0x8001B668,  6, 0x87B2C371, pad_misc_clear_, "pad_misc_clear", 0,      6 },
    { 0x8001B718, 23, 0x7B51CCEF, pads_aux_reset_, "pads_aux_reset", 0,      38 },
    { 0x8001BA70, 53, 0xE161C9BB, link_open_,      "link_open",      0,      4530 },
    { 0x8001BD80, 73, 0xE4C18954, link_exchange_,  "link_exchange",  OUT_V0, 63 },
    { 0x8001BEA4, 76, 0x4FD7046F, link_connect_,   "link_connect",   OUT_V0, 166 },
    { 0x8001BFD4, 16, 0xFA9D6805, link_reset_,     "link_reset",     0,      531 },
    { 0x8001C1C0, 15, 0x86D15F23, loadjob_reset_,  "loadjob_reset",  OUT_V0, 74 },
    { 0x8001C1FC, 54, 0xD62D71C6, loadjob_menu_,   "loadjob_menu",   OUT_V0, 408 },
    { 0x8001C2D4,111, 0xE6A2B7C1, loadjob_event_,  "loadjob_event",  OUT_V0, 304 },
    { 0x8001EC64, 47, 0xFCC1E43D, font_init_,      "font_init",      0,      45 },
    { 0x8001EE44, 91, 0x5098B697, tim_load_,       "tim_load",       OUT_V0, 690 },
    { 0x8001EFB0, 65, 0xBEC75C36, image_load_,     "image_load",     OUT_V0, 537 },
    { 0x8001F0B4, 91, 0x96D42286, UploadImage_,    "UploadImage",    OUT_V0, 742 },
    { 0x8001F220, 20, 0x5C5661D4, heap_init_,      "heap_init",      0,      20 },
    { 0x8001F270, 59, 0xDE19B024, heap_alloc_,     "heap_alloc",     OUT_V0, 77 },
    { 0x8001F35C, 59, 0xB7ED2989, heap_alloc_high_,"heap_alloc_high",OUT_V0, 48 },
    { 0x8001F448, 76, 0x3461DA44, heap_free_,      "heap_free",      OUT_V0, 34 },
    { 0x8001F578, 77, 0xB88F2C1A, heap_resize_,    "heap_resize",    OUT_V0, 51 },
    { 0x8001ED38,  4, 0xF41DBD0A, text_set_param_,   "text_set_param",   0,      4 },
    { 0x800201AC, 12, 0x5CD3BCC1, SetRotMatrix_,   "SetRotMatrix",   0,      12 },
    { 0x800201DC,  8, 0x3749EAAD, SetTransMatrix_, "SetTransMatrix", 0,      8 },
    { 0x800201FC,  8, 0x1DDF544E, ReadGeomOffset_, "ReadGeomOffset", 0,      8 },
    { 0x8002021C,  3, 0x098E22B1, ReadGeomScreen_, "ReadGeomScreen", OUT_V0, 3 },
    { 0x8002004C,  9, 0x3495BCCE, TransMatrix_,    "TransMatrix",    OUT_V0, 9 },
    { 0x80020330,  8, 0xCCDB2A31, NormalColorCol_, "NormalColorCol", 0,      8 },
    { 0x80020350, 17, 0x64B190F3, NormalColorCol3_,"NormalColorCol3",0,      17 },
    { 0x8002040C, 12, 0x57DD4B76, RotTransSV_,     "RotTransSV",     OUT_V0, 12 },
    { 0x8002050C, 12, 0xBA044B32, RotTransPers_,   "RotTransPers",   OUT_V0, 11 },
    { 0x800211AC, 11, 0xE62EFB37, RotTrans_,       "RotTrans",       OUT_V0, 10 },
    { 0x800249C8,  5, 0xC5AE6A0C, ReadSZfifo3_,    "ReadSZfifo3",    0,      5 },
    { 0x8001F6AC, 15, 0xE1FD1756, rsin_,           "rsin",           OUT_V0, 27 },
    { 0x8001F6E8, 36, 0x2E951C75, sin_1_,          "sin_1",          OUT_V0, 16 },
    { 0x8001F778, 40, 0xC986744C, rcos_,           "rcos",           OUT_V0, 17 },
    { 0x8001F8F4, 32, 0xF62A1A37, InitGeom_,       "InitGeom",       0,      1994 },
    { 0x8001F97C, 34, 0xDB420596, SquareRoot0_,    "SquareRoot0",    OUT_V0, 26 },
    { 0x8001FB08, 47, 0xEAE9F64C, normalize_t012,  "normalize_t012", OUT_V0 | OUT_V1 | 7u << 8, 45 },
    { 0x8001FCAC, 38, 0xA417B701, SquareRoot12_,   "SquareRoot12",   OUT_V0, 9 },
    { 0x8001FD4C, 88, 0xF3A914C6, ApplyMatrixLV_,  "ApplyMatrixLV",  OUT_V0, 59 },
    { 0x8002007C, 74, 0x35C2C1ED, ScaleMatrix_,    "ScaleMatrix",    OUT_V0, 73 },
    { 0x8002053C, 31, 0xCD6DE54B, RotTransPers4_,  "RotTransPers4",  OUT_V0, 30 },
    { 0x8002063C, 34, 0x70BDC9E1, RotAverageNclip3_, "RotAverageNclip3", OUT_V0, 31 },
    { 0x800206CC, 44, 0x0013A66E, RotAverageNclip4_, "RotAverageNclip4", OUT_V0, 33 },
    { 0x8002077C,163, 0xA0E7757A, RotMatrix_,      "RotMatrix",      OUT_V0, 126 },
    { 0x80020A0C,102, 0xA0EE356F, RotMatrixX_,     "RotMatrixX",     OUT_V0, 89 },
    { 0x80020BAC,102, 0xD55F973C, RotMatrixY_,     "RotMatrixY",     OUT_V0, 90 },
    { 0x80020D4C,102, 0xEF5615CB, RotMatrixZ_,     "RotMatrixZ",     OUT_V0, 89 },
    { 0x80020EEC, 66, 0x7AEB45FC, clip_setup_,     "clip_setup",     OUT_V0, 50 },
    { 0x80021B28, 34, 0xB4396AD3, blend_svector_,  "blend_svector",  OUT_V0, 34 },
    { 0x80021C38, 24, 0x5ACAF548, blend_uv_,       "blend_uv",       OUT_V0, 24 },
    { 0x80021C98, 31, 0xB029E8FB, blend_rgb_,      "blend_rgb",      OUT_V0, 31 },
    { 0x80022AE8, 34, 0x44C475FF, clip_tri_ft_project_, "clip_tri_ft_project", OUT_V0, 1515 },
    { 0x80022C08, 92, 0x6FDF8019, clip_tri_ft_,    "clip_tri_ft",    OUT_V0, 1605 },
    { 0x80023724, 71, 0xB0E1C828, clip_lerp_ft_,   "clip_lerp_ft",   OUT_V0, 133 },
    { 0x80023840, 40, 0x0B984647, clip_tri_gt_project_, "clip_tri_gt_project", OUT_V0, 1796 },
    { 0x80023998,116, 0x58B2840D, clip_tri_gt_,    "clip_tri_gt",    OUT_V0, 1726 },
    { 0x80024598, 78, 0xE65C1E52, clip_lerp_gt_,   "clip_lerp_gt",   OUT_V0, 171 },
    { 0x8001E09C,274, 0xF85719E7, draw_window_,    "draw_window",    OUT_V0, 278 },
    { 0x80024A48, 50, 0xB9B60802, RotAverageNclipColorCol3_, "RotAverageNclipColorCol3", OUT_V0, 36 },
    { 0x80024D98,221, 0x5183AE7C, subdiv_ft3_,     "subdiv_ft3",     OUT_V0 | OUT_A0, 267 },
    { 0x80024D90,  2, 0x1A4832D7, subdiv_ft3_top_, "subdiv_ft3_top", OUT_V0 | OUT_A0, 269 },
    { 0x800246D0,190, 0x50E32C89, draw_mesh_ft3_,  "draw_mesh_ft3",  OUT_V0 | 1u << 8, 1338 },
    { 0x80024B18,158, 0xCFD00B04, draw_mesh_gt3_,  "draw_mesh_gt3",  OUT_V0 | 1u << 8, 800 },
    { 0 } };
