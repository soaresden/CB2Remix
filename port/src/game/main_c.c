/* Exe de Cool Boarders 2 (programme main), suite de la bibliothèque graphique de Sony (libgpu : environnements de
 * dessin et d'affichage, file d'attente du GPU, accès bas niveau), bibliothèque 3D haut niveau (libgs : tampons
 * d'affichage, coordonnées, tri des modèles TMD) et quelques routines de la libgte.
 * Les noms de la libgpu et de la libgs sont ceux du SDK de Sony (messages de débogage, rôle reconnu). */
#include "../game.h"

/* ------------------------------------------------------------------ variables de la libgpu (exe) */
#define GPU_TABLE    0x8004E388u   /* pointeur vers la table des fonctions bas niveau */
#define GPU_PRINTF   0x8004E38Cu   /* pointeur vers la fonction d'affichage des messages (printf) */
#define GPU_TYPE     0x8004E390u   /* u8 : type de GPU (1, 2 : nouveaux GPU, champs 12 bits) */
#define GPU_DEBUG    0x8004E392u   /* u8 : niveau de débogage (SetGraphDebug) */
#define GPU_VRAM_W   0x8004E394u   /* s16 : largeur de la mémoire vidéo */
#define GPU_VRAM_H   0x8004E396u   /* s16 : hauteur */
#define GPU_DRAWENV  0x8004E3A0u   /* copie du dernier DRAWENV posé (PutDrawEnv, 92 octets) */
#define GPU_DISPENV  0x8004E3FCu   /* copie du dernier DISPENV posé (PutDispEnv, 20 octets) */
#define GPU_MOVE_PKT 0x8004E438u   /* paquet de MoveImage (en-tête, commande 80, xy source, xy dest, wh) */
/* fonctions bas niveau (table GPU_TABLE) */
#define GT_ADDQUE2   0x08          /* ajoute une commande à la file du GPU (fonction, argument, taille, données) */
#define GT_CLEAR_CMD 0x0C          /* commande « remplir un rectangle » */
#define GT_CTL       0x10          /* écrit un mot de contrôle (GP1) */
#define GT_CWB       0x14          /* envoie un bloc de mots au GPU (GP0) */
#define GT_OTAG_CMD  0x18          /* commande « dessiner une liste de primitives » */
#define GT_STORE_CMD 0x1C          /* commande « lire une image » */
#define GT_SYNC      0x3C          /* attend / teste la fin du dessin */
/* chaînes de la libgpu (exe) */
#define S_CLEARIMAGE 0x80011504u   /* "ClearImage" */
#define S_STOREIMAGE 0x8001151Cu   /* "StoreImage" */
#define S_MOVEIMAGE  0x80011528u   /* "MoveImage" */
#define S_SETDISPMSK 0x800114B8u   /* "SetDispMask(%d)..." */
#define S_DRAWSYNC   0x800114CCu   /* "DrawSync(%d)..." */
#define S_PUTDRAWENV 0x80011578u   /* "PutDrawEnv(%08x)..." */
/* fonctions appelées */
#define GET_GRAPH_TYPE 0x800297A0u
#define CHECK_RECT     0x80029924u
#define GET_VIDEO_MODE 0x8003CB0Cu /* libetc : 0 NTSC, 1 PAL */
#define SET_ROT_MATRIX   0x800201ACu
#define SET_TRANS_MATRIX 0x800201DCu

static u32 gpu_fn(u32 off) { return rd32(rd32(GPU_TABLE) + off); }
static int gpu_new(void) { return (u32)rd8(GPU_TYPE) - 1 < 2; }   /* GPU de type 1 ou 2 */

/* ------------------------------------------------------------------ primitives et paquets */

/* 0x80028BDC : identifiant de palette (CLUT) à la position (x, y) de la mémoire vidéo */
static u32 GetClut(s32 x, s32 y) { return (((u32)y << 6) | ((u32)(x >> 4) & 0x3f)) & 0xffff; }

/* 0x80028B0C : identifiant de page de texture (mode de couleur tp, transparence abr, position x, y) */
static u32 GetTPage(u32 tp, u32 abr, u32 x, u32 y) {
    if (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2)
        return (tp & 3) << 9 | (abr & 3) << 7 | (y & 0x300) >> 3 | (x & 0x3ff) >> 6;
    return ((tp & 3) << 7 | (abr & 3) << 5 | (y & 0x100) >> 4 | (x & 0x3ff) >> 6 | (y & 0x200) << 2) & 0xffff;
}

/* 0x80028D3C : chaîne la primitive p en tête de l'entrée ot de la table d'ordre */
static void AddPrim(u32 ot, u32 p) {
    wr32(p, (rd32(p) & 0xff000000) | (rd32(ot) & 0x00ffffff));
    wr32(ot, (rd32(ot) & 0xff000000) | (p & 0x00ffffff));
}

/* 0x80028EA4, 0x80028ECC, 0x80028F08 : en-têtes (longueur, code) des primitives POLY_FT4, POLY_GT4 et SPRT */
static void SetPolyFT4(u32 p) { wr8(p + 3, 9); wr8(p + 7, 0x2c); }
static void SetPolyGT4(u32 p) { wr8(p + 3, 12); wr8(p + 7, 0x3c); }
static void SetSprt(u32 p)    { wr8(p + 3, 4); wr8(p + 7, 0x64); }

/* 0x8002ACC4 : mot E1 (mode de dessin) : tramage dtd, dessin dans la zone affichée dfe, page de texture */
static u32 get_mode(u32 dfe, u32 dtd, u32 tpage) {
    if (gpu_new()) return (dtd ? 0xE1000800u : 0xE1000000u) | (tpage & 0x27ff) | (dfe ? 0x1000 : 0);
    return (dtd ? 0xE1000200u : 0xE1000000u) | (tpage & 0x9ff) | (dfe ? 0x400 : 0);
}

/* bornes d'un point de la mémoire vidéo (0..largeur-1, 0..hauteur-1) */
static u32 clamp_vram(u32 v, s16 lim) {
    s16 s = (s16)v;
    if (s < 0) return 0;
    if (lim - 1 < s) return (u32)(lim - 1);
    return v;
}
/* 0x8002AD1C, 0x8002ADE8 : mots E3 / E4 (coin haut-gauche / bas-droit de la zone de dessin) */
static u32 get_area(u32 cmd, u32 x, u32 y) {
    x = clamp_vram(x, rds16(GPU_VRAM_W));
    y = clamp_vram(y, rds16(GPU_VRAM_H));
    if (gpu_new()) return (y & 0xfff) << 12 | cmd | (x & 0xfff);
    return (y & 0x3ff) << 10 | cmd | (x & 0x3ff);
}
static u32 get_cs(u32 x, u32 y) { return get_area(0xE3000000u, x, y); }
static u32 get_ce(u32 x, u32 y) { return get_area(0xE4000000u, x, y); }

/* 0x8002AEB4 : mot E5 (décalage du dessin) */
static u32 get_ofs(u32 x, u32 y) {
    if (gpu_new()) return (y & 0xfff) << 12 | 0xE5000000u | (x & 0xfff);
    return (y & 0x7ff) << 11 | 0xE5000000u | (x & 0x7ff);
}

/* 0x8002AEF8 : mot E2 (fenêtre de texture) depuis un RECT (0 si pas de RECT) */
static u32 get_tw(u32 rect) {
    if (!rect) return 0;
    u32 x = rd8(rect) >> 3, y = rd8(rect + 2) >> 3;
    u32 w = (u32)((-(s32)rds16(rect + 4)) & 0xff) >> 3, h = (u32)((-(s32)rds16(rect + 6)) & 0xff) >> 3;
    return y << 15 | x << 10 | 0xE2000000u | h << 5 | w;
}

/* 0x80029014 : paquet DR_TPAGE (changement de page de texture) */
static void SetDrawTPage(u32 p, u32 dfe, u32 dtd, u32 tpage) {
    wr8(p + 3, 1);
    u32 w;
    if (CALL0(GET_GRAPH_TYPE) == 1 || CALL0(GET_GRAPH_TYPE) == 2)
        w = (dtd ? 0xE1000800u : 0xE1000000u) | (tpage & 0x27ff) | (dfe ? 0x1000 : 0);
    else
        w = (dtd ? 0xE1000200u : 0xE1000000u) | (tpage & 0x9ff) | (dfe ? 0x400 : 0);
    wr32(p + 4, w);
}

/* 0x8002A7C4 : paquet DR_MODE (mode de dessin et fenêtre de texture) */
#define GET_MODE 0x8002ACC4u
#define GET_TW   0x8002AEF8u
static void SetDrawMode(u32 p, u32 dfe, u32 dtd, u32 tpage, u32 tw) {
    wr8(p + 3, 2);
    wr32(p + 4, CALL3(GET_MODE, dfe, dtd, tpage & 0xffff));
    wr32(p + 8, CALL1(GET_TW, tw));
}

/* 0x8002803C : DISPENV par défaut (zone affichée x, y, w, h ; le reste à zéro) */
static u32 SetDefDispEnv(u32 env, u32 x, u32 y, u32 w, u32 h) {
    wr16(env, x); wr16(env + 2, y); wr16(env + 4, w);
    for (int i = 8; i < 16; i += 2) wr16(env + i, 0);
    wr8(env + 17, 0); wr8(env + 16, 0); wr8(env + 19, 0); wr8(env + 18, 0);
    wr16(env + 6, h);
    return env;
}

/* 0x80027F6C : DRAWENV par défaut (zone de dessin x, y, w, h ; tramage ; dessin dans la zone affichée si la hauteur
 * tient dans un écran, 256 lignes en NTSC, 288 en PAL) */
static u32 SetDefDrawEnv(u32 env, u32 x, u32 y, u32 w, s32 h) {
    u32 pal = CALL0(GET_VIDEO_MODE);
    wr16(env, x); wr16(env + 2, y); wr16(env + 4, w);
    wr16(env + 12, 0); wr16(env + 14, 0); wr16(env + 16, 0); wr16(env + 18, 0);   /* fenêtre de texture */
    wr8(env + 25, 0); wr8(env + 26, 0); wr8(env + 27, 0);                          /* couleur de fond */
    wr8(env + 22, 1);                                                              /* tramage */
    wr16(env + 6, (u16)h);
    wr8(env + 23, pal ? h < 289 : h < 257);
    wr16(env + 8, x); wr16(env + 10, y);                                           /* décalage */
    if (CALL0(GET_GRAPH_TYPE) != 1) CALL0(GET_GRAPH_TYPE);                         /* appels sans effet (restes) */
    wr16(env + 20, 10);                                                            /* page de texture */
    wr8(env + 24, 0);                                                              /* pas d'effacement */
    return env;
}

/* 0x8002AA34 : remplit le paquet DR_ENV dr d'après le DRAWENV env (zone, décalage, mode, fenêtre de texture et,
 * si demandé, effacement du fond) */
#define GET_CS   0x8002AD1Cu
#define GET_CE   0x8002ADE8u
#define GET_OFS  0x8002AEB4u
static void SetDrawEnv(u32 dr, u32 env) {
    wr32(dr + 4, CALL2(GET_CS, (u32)(s32)rds16(env), (u32)(s32)rds16(env + 2)));
    wr32(dr + 8, CALL2(GET_CE, (u32)(s32)(s16)(rd16(env + 4) + rd16(env) - 1),
                              (u32)(s32)(s16)(rd16(env + 2) + rd16(env + 6) - 1)));
    wr32(dr + 12, CALL2(GET_OFS, (u32)(s32)rds16(env + 8), (u32)(s32)rds16(env + 10)));
    wr32(dr + 16, CALL3(GET_MODE, rd8(env + 23), rd8(env + 22), rd16(env + 20)));
    wr32(dr + 20, CALL1(GET_TW, env + 12));
    wr32(dr + 24, 0xE6000000u);
    u32 n = 7;
    if (rd8(env + 24)) {                         /* effacement du fond : rectangle de la zone de dessin */
        u16 x = rd16(env), y = rd16(env + 2), w = rd16(env + 4), h = rd16(env + 6);
        s16 vw = rds16(GPU_VRAM_W), vh = rds16(GPU_VRAM_H);
        w = (s16)w < 0 ? 0 : (vw - 1 < (s16)w ? (u16)(vw - 1) : w);
        h = (s16)h < 0 ? 0 : (vh - 1 < (s16)h ? (u16)(vh - 1) : h);
        u32 rgb = (u32)rd8(env + 27) << 16 | (u32)rd8(env + 26) << 8 | rd8(env + 25);
        if ((x & 0x3f) || (w & 0x3f)) {          /* pas aligné sur 64 : rectangle plein (relatif au décalage) */
            x -= rd16(env + 8); y -= rd16(env + 10);
            wr32(dr + 28, 0x60000000u | rgb);
        } else
            wr32(dr + 28, 0x02000000u | rgb);    /* remplissage de la mémoire vidéo */
        wr32(dr + 32, x | (u32)y << 16);
        wr32(dr + 36, w | (u32)h << 16);
        n = 10;
    }
    wr8(dr + 3, n - 1);
}

/* 0x80029F2C : pose l'environnement de dessin (paquet mis en file) et en garde une copie */
#define SET_DRAW_ENV 0x8002AA34u
static u32 PutDrawEnv(u32 env) {
    if (rd8(GPU_DEBUG) >= 2) CALL2(rd32(GPU_PRINTF), S_PUTDRAWENV, env);
    CALL2(SET_DRAW_ENV, env + 28, env);
    wr32(env + 28, rd32(env + 28) | 0x00ffffff);
    CALL4(gpu_fn(GT_ADDQUE2), gpu_fn(GT_OTAG_CMD), env + 28, 64, 0);
    for (u32 i = 0; i < 92; i += 4) wr32(GPU_DRAWENV + i, rd32(env + i));
    /* registres laissés par la copie (mots +76, +84, +88 de env) */
    A1 = rd32(env + 76); V1 = rd32(env + 84); A0 = rd32(env + 88);
    return env;
}

/* 0x8002A184 : pose l'environnement d'affichage : position dans la mémoire vidéo, puis (s'ils ont changé depuis le
 * dernier appel) zone de l'écran utilisée et mode vidéo ; en garde une copie */
#define GET_DISP_X  0x8002AF7Cu    /* x de l'affichage, retourné si l'image est inversée (SetGraphReverse) */
#define GPU_REVERSE 0x8004E393u    /* u8 : image inversée (SetGraphReverse) */
#define MEMCPY      0x80044D10u
#define S_PUTDISPENV 0x800115ACu   /* "PutDispEnv(%08x)..." */
static int rect_same(u32 a, u32 b) {
    for (int i = 0; i < 8; i += 2) if (rds16(a + i) != rds16(b + i)) return 0;
    return 1;
}
static u32 PutDispEnv(u32 env) {
    if (rd8(GPU_DEBUG) >= 2) CALL2(rd32(GPU_PRINTF), S_PUTDISPENV, env);
    u32 cmd;
    if (gpu_new()) {
        u32 x = CALL1(GET_DISP_X, env);
        cmd = (rd16(env + 2) & 0xfff) << 12 | (x & 0xfff);
    } else
        cmd = (rd16(env + 2) & 0x3ff) << 10 | (rd16(env) & 0x3ff);
    CALL1(gpu_fn(GT_CTL), cmd | 0x05000000u);              /* début de la zone affichée */

    if (!rect_same(GPU_DISPENV + 8, env + 8)) {            /* zone de l'écran (screen) changée */
        u32 pal = CALL0(GET_VIDEO_MODE);
        wr8(env + 18, (u8)pal);
        pal &= 0xff;
        s32 x1 = rds16(env + 8) * 10 + 608;
        s32 y1 = rds16(env + 10) + (pal ? 19 : 16);
        s32 sw = rds16(env + 12), sh = rds16(env + 14);
        s32 x2 = sw ? x1 + sw * 10 : x1 + 2560;
        s32 y2 = sh ? y1 + sh : y1 + 240;
        x1 = x1 < 500 ? 500 : (x1 < 3291 ? x1 : 3290);
        x2 = x2 < x1 + 80 ? x1 + 80 : (x2 < 3291 ? x2 : 3290);
        if (y1 < 16) y1 = 16;
        else if (rd8(env + 18)) { if (y1 >= 311) y1 = 310; }
        else if (y1 >= 257) y1 = 256;
        if (y2 >= y1 + 2) {
            if (rd8(env + 18)) { if (y2 >= 313) y2 = 312; }
            else if (y2 >= 259) y2 = 258;
        } else y2 = y1 + 2;
        CALL1(gpu_fn(GT_CTL), ((u32)x2 & 0xfff) << 12 | 0x06000000u | ((u32)x1 & 0xfff));   /* plage horizontale */
        CALL1(gpu_fn(GT_CTL), ((u32)y2 & 0x3ff) << 10 | 0x07000000u | ((u32)y1 & 0x3ff));   /* plage verticale */
    }
    if (rd32(GPU_DISPENV + 16) != rd32(env + 16) || !rect_same(GPU_DISPENV, env)) {   /* mode d'affichage */
        u32 pal = CALL0(GET_VIDEO_MODE);
        wr8(env + 18, (u8)pal);
        u32 m = 0x08000000u;
        if ((pal & 0xff) == 1) m |= 0x08;
        if (rd8(env + 17)) m |= 0x10;                      /* 24 bits */
        if (rd8(env + 16)) m |= 0x20;                      /* entrelacé */
        if (rd8(GPU_REVERSE)) m |= 0x80;
        s16 w = rds16(env + 4), h = rds16(env + 6);
        if (w >= 281) m |= w < 353 ? 0x01 : w < 401 ? 0x40 : w < 561 ? 0x02 : 0x03;   /* largeur 320..640 */
        if (rd8(env + 18) ? h >= 289 : h >= 257) m |= 0x24;                           /* 480 lignes */
        CALL1(gpu_fn(GT_CTL), m);
    }
    CALL3(MEMCPY, GPU_DISPENV, env, 20);
    return env;
}

/* ------------------------------------------------------------------ images, synchronisation, masque */

/* 0x800297B0 */
static u32 GetGraphDebug(void) { return rd8(GPU_DEBUG); }

/* 0x80029A4C : remplit un rectangle de la mémoire vidéo d'une couleur */
static u32 ClearImage(u32 rect, u32 r, u32 g, u32 b) {
    CALL2(CHECK_RECT, S_CLEARIMAGE, rect);
    return CALL4(gpu_fn(GT_ADDQUE2), gpu_fn(GT_CLEAR_CMD), rect, 8, (b & 0xff) << 16 | (g & 0xff) << 8 | (r & 0xff));
}

/* 0x80029BE0 : lit un rectangle de la mémoire vidéo vers la RAM */
static u32 StoreImage(u32 rect, u32 p) {
    CALL2(CHECK_RECT, S_STOREIMAGE, rect);
    return CALL4(gpu_fn(GT_ADDQUE2), gpu_fn(GT_STORE_CMD), rect, 8, p);
}

/* 0x80029C44 : copie un rectangle de la mémoire vidéo en (x, y) ; -1 si le rectangle est vide */
static u32 MoveImage(u32 rect, u32 x, u32 y) {
    CALL2(CHECK_RECT, S_MOVEIMAGE, rect);
    if (rds16(rect + 4) == 0 || rds16(rect + 6) == 0) return (u32)-1;
    wr32(GPU_MOVE_PKT + 12, y << 16 | (x & 0xffff));
    wr32(GPU_MOVE_PKT + 8, rd32(rect));
    wr32(GPU_MOVE_PKT + 16, rd32(rect + 4));
    return CALL4(gpu_fn(GT_ADDQUE2), gpu_fn(GT_OTAG_CMD), GPU_MOVE_PKT, 20, 0);
}

/* 0x80029E58 : dessine tout de suite une primitive (attend la fin du dessin, puis l'envoie au GPU) */
static void DrawPrim(u32 p) {
    u32 len = rd8(p + 3);
    CALL1(gpu_fn(GT_SYNC), 0);
    CALL2(gpu_fn(GT_CWB), p + 4, len);
}

/* 0x800298B8 : attend la fin du dessin (mode 0) ou rend le nombre de commandes en attente (mode 1) */
static u32 DrawSync(u32 mode) {
    if (rd8(GPU_DEBUG) >= 2) CALL2(rd32(GPU_PRINTF), S_DRAWSYNC, mode);
    return CALL1(gpu_fn(GT_SYNC), mode);
}

/* 0x8002981C : affichage allumé (1) ou éteint (0) ; éteindre oublie le DISPENV gardé */
#define GPU_MEMSET 0x8002C460u
static void SetDispMask(u32 mask) {
    if (rd8(GPU_DEBUG) >= 2) CALL2(rd32(GPU_PRINTF), S_SETDISPMSK, mask);
    if (!mask) CALL3(GPU_MEMSET, GPU_DISPENV, (u32)-1, 20);
    CALL1(gpu_fn(GT_CTL), mask ? 0x03000000u : 0x03000001u);
}

/* 0x8002C460 : remplit n octets (memset interne de la libgpu) */
static void gpu_memset(u32 p, u32 c, u32 n) {
    for (; n; n--) wr8(p++, (u8)c);
}

/* ------------------------------------------------------------------ libgs */
#define PSDIDX      0x8005AE7Cu    /* s16 : tampon de dessin actif (0 ou 1) */

/* 0x8002E228 */
static u32 GsGetActiveBuff(void) { return (u32)(s32)rds16(PSDIDX); }

/* 0x8002E34C : centre de l'écran pour la projection du GTE (OFX, OFY) */
static void SetGeomOffset(u32 x, u32 y) { gte_write_ctrl(24, x << 16); gte_write_ctrl(25, y << 16); }

/* 0x8002E628 : système de coordonnées base, rattaché à super (0 ou 1 : le monde) ; matrice identité */
#define GS_IDMATRIX 0x80059160u    /* MATRIX : identité */
static void GsInitCoordinate2(u32 super, u32 base) {
    for (u32 i = 0; i < 32; i += 4) wr32(base + 4 + i, rd32(GS_IDMATRIX + i));
    wr32(base + 72, super);
    wr32(base, 0);                               /* drapeau : matrice à recalculer */
    if (super != 0 && super != 1) wr32(super + 76, base);
}

/* 0x8002E6D0 : matrice locale -> écran dans le GTE (rotation et translation) */
static void GsSetLsMatrix(u32 m) { CALL1(SET_ROT_MATRIX, m); CALL1(SET_TRANS_MATRIX, m); }

/* ------------------------------------------------------------------ libgte */
#define RATAN_TABLE 0x8004CFACu    /* s16[1025] : atan(i / 1024), 4096 par tour (0..512) */

/* 0x80025630 : angle du vecteur (x, y), 4096 par tour */
static u32 ratan2(s32 y, s32 x) {
    int neg_x = 0, neg_y = 0;
    if (x < 0) { neg_x = 1; x = (s32)(0u - (u32)x); }
    if (y < 0) { neg_y = 1; y = (s32)(0u - (u32)y); }
    if (x == 0 && y == 0) return 0;
    s32 q, a;
    if (y < x) {
        q = (y & 0x7fe00000) ? y / (x >> 10) : (s32)((u32)y << 10) / x;
        a = rds16(RATAN_TABLE + (u32)q * 2);
    } else {
        q = (x & 0x7fe00000) ? x / (y >> 10) : (s32)((u32)x << 10) / y;
        a = 1024 - rds16(RATAN_TABLE + (u32)q * 2);
    }
    if (neg_x) a = 2048 - a;
    if (neg_y) a = -a;
    return (u32)a;
}

/* ------------------------------------------------------------------ accès bas niveau au GPU (fonctions de la table
 * GPU_TABLE) : registres du GPU et du DMA par des pointeurs gardés en RAM */
#define GPU_GP0     0x8004E460u    /* -> 1F801810 : données / commandes du GPU */
#define GPU_GP1     0x8004E464u    /* -> 1F801814 : contrôle / état du GPU */
#define DMA2_MADR   0x8004E468u    /* -> DMA 2 (GPU) : adresse */
#define DMA2_BCR    0x8004E46Cu    /*    taille des blocs */
#define DMA2_CHCR   0x8004E470u    /*    commande (bit 24 : en cours) */
#define DMA6_MADR   0x8004E474u    /* -> DMA 6 (effacement des tables d'ordre) */
#define DMA6_BCR    0x8004E478u
#define DMA6_CHCR   0x8004E47Cu
#define DMA_DPCR    0x8004E480u    /* -> 1F8010F0 : priorités / activation des canaux */
#define GPU_CTL_LOG 0x80054E44u    /* u8[256] : dernier octet bas écrit pour chaque commande de contrôle */
#define GPU_PKT     0x80054E00u    /* paquet de remplissage de ClearImage (envoyé par DMA en liste) */
#define SET_ALARM   0x8002C1E4u    /* arme le délai d'attente du GPU */
#define GPU_TIMEOUT 0x8002C218u    /* délai dépassé ? (affiche « GPU timeout ») */
#define GPU_GET_INFO 0x8002B920u
#define GPU_DMA_LIST 0x8002B8D4u
#define GP_READY_CMD 0x04000000u   /* état GP1 : prêt à recevoir une commande */
#define GP_READY_VRAM 0x08000000u  /* état GP1 : prêt à envoyer la mémoire vidéo */

static u32 gp0_rd(void)       { return rd32(rd32(GPU_GP0)); }
static void gp0_wr(u32 v)     { wr32(rd32(GPU_GP0), v); }
static u32 gp1_rd(void)       { return rd32(rd32(GPU_GP1)); }
static void gp1_wr(u32 v)     { wr32(rd32(GPU_GP1), v); }

/* 0x8002B848 : écrit un mot de contrôle (GP1) et note son octet bas */
static void gpu_ctl(u32 w) {
    gp1_wr(w);
    wr8(GPU_CTL_LOG + (w >> 24), (u8)w);
}

/* 0x8002B884 : envoie n mots au GPU, un par un (DMA arrêté) ; renvoie 0 */
static u32 gpu_cwb(u32 p, u32 n) {
    gp1_wr(0x04000000u);
    for (; n; n--, p += 4) gp0_wr(rd32(p));
    return 0;
}

/* 0x8002B8D4 : lance le DMA 2 en liste chaînée (table d'ordre ou paquets) */
static void gpu_dma_list(u32 p) {
    gp1_wr(0x04000002u);
    wr32(rd32(DMA2_MADR), p);
    wr32(rd32(DMA2_BCR), 0);
    wr32(rd32(DMA2_CHCR), 0x01000401u);
}

/* 0x8002C384 : type de GPU (0 ancien, 1 ou 2 nouveaux, 3 ou 4 : GPU de la machine de développement) */
static u32 gpu_version(u32 mode) {
    gp1_wr(0x10000007u);
    if ((gp0_rd() & 0x00ffffff) == 2) {
        if (!(mode & 8)) return 3;
        gp1_wr(0x09000001u);
        return 4;
    }
    gp0_wr(0xE1001000u | (gp1_rd() & 0x3fff));
    gp0_rd();
    if (!(gp1_rd() & 0x1000)) return 0;
    if (!(mode & 8)) return 1;
    gp1_wr(0x20000504u);
    return 2;
}

/* 0x8002B044 : efface une table d'ordre de n entrées par le DMA 6 (chaînée à l'envers) ; n, ou -1 si délai dépassé */
static u32 gpu_clear_otag(u32 ot, u32 n) {
    wr32(rd32(DMA_DPCR), rd32(rd32(DMA_DPCR)) | 0x08000000u);
    wr32(rd32(DMA6_CHCR), 0);
    wr32(rd32(DMA6_MADR), ot + (n << 2) - 4);
    wr32(rd32(DMA6_BCR), n);
    wr32(rd32(DMA6_CHCR), 0x11000002u);
    CALL0(SET_ALARM);
    while (rd32(rd32(DMA6_CHCR)) & 0x01000000u)
        if (CALL0(GPU_TIMEOUT)) return (u32)-1;
    return n;
}

/* 0x8002B12C : remplit un rectangle de la mémoire vidéo (commande de ClearImage) ; rect est borné sur place.
 * Couleur : rgb + bit 31 (remplissage avec masque) */
static u32 gpu_clear(u32 rect, u32 color) {
    wr16(rect + 4, (u16)clamp_vram((u32)(s32)rds16(rect + 4), rds16(GPU_VRAM_W)));
    wr16(rect + 6, (u16)clamp_vram((u32)(s32)rds16(rect + 6), rds16(GPU_VRAM_H)));
    if ((rd16(rect) & 0x3f) || (rd16(rect + 4) & 0x3f)) {
        /* pas aligné : rectangle plein dessiné sans zone ni décalage, puis zone et décalage remis */
        wr32(GPU_PKT, ((GPU_PKT + 0x24) & 0x00ffffff) | 0x08000000u);
        wr32(GPU_PKT + 16, 0xE6000000u);
        wr32(GPU_PKT + 4, 0xE3000000u);
        wr32(GPU_PKT + 8, 0xE4FFFFFFu);
        wr32(GPU_PKT + 12, 0xE5000000u);
        u32 st = gp1_rd();
        wr32(GPU_PKT + 24, (color & 0x00ffffff) | 0x60000000u);
        wr32(GPU_PKT + 20, (st & 0x7ff) | (color >> 31) << 10 | 0xE1000000u);
        wr32(GPU_PKT + 28, rd32(rect));
        wr32(GPU_PKT + 36, 0x03FFFFFFu);
        wr32(GPU_PKT + 32, rd32(rect + 4));
        wr32(GPU_PKT + 40, CALL1(GPU_GET_INFO, 3) | 0xE3000000u);
        wr32(GPU_PKT + 44, CALL1(GPU_GET_INFO, 4) | 0xE4000000u);
        wr32(GPU_PKT + 48, CALL1(GPU_GET_INFO, 5) | 0xE5000000u);
    } else {
        /* aligné : commande 02 (remplissage de la mémoire vidéo) */
        wr32(GPU_PKT, 0x05FFFFFFu);
        wr32(GPU_PKT + 4, 0xE6000000u);
        u32 st = gp1_rd();
        wr32(GPU_PKT + 12, (color & 0x00ffffff) | 0x02000000u);
        wr32(GPU_PKT + 8, (st & 0x7ff) | (color >> 31) << 10 | 0xE1000000u);
        wr32(GPU_PKT + 16, rd32(rect));
        wr32(GPU_PKT + 20, rd32(rect + 4));
    }
    CALL1(GPU_DMA_LIST, GPU_PKT);
    return 0;
}

/* borne la taille d'un rectangle d'image (0..largeur, 0..hauteur de la mémoire vidéo) ; rend le nombre de pixels
 * + 1 (arrondi pour la division par 2 : nombre de mots = n / 2, blocs de 16 mots = n / 32) */
static s32 image_size(u32 rect) {
    s16 w = rds16(rect + 4), vw = rds16(GPU_VRAM_W);
    wr16(rect + 4, (u16)(w < 0 ? 0 : vw < w ? vw : w));
    s16 h = rds16(rect + 6), vh = rds16(GPU_VRAM_H);
    h = h < 0 ? 0 : vh < h ? vh : h;
    wr16(rect + 6, (u16)h);
    u32 n = (u32)((s32)rds16(rect + 4) * h) + 1;
    return (s32)(n + (n >> 31));
}
/* attend que le GPU soit prêt (bit de l'état GP1) ; 0 si délai dépassé */
static int gpu_wait(u32 bit) {
    if (gp1_rd() & bit) return 1;
    do { if (CALL0(GPU_TIMEOUT)) return 0; } while (!(gp1_rd() & bit));
    return 1;
}

/* 0x8002B388 : envoie une image en mémoire vidéo (commande de LoadImage) : le reste à la main, les blocs de 16 mots
 * par DMA ; -1 si l'image est vide ou délai dépassé */
static u32 gpu_load_image(u32 rect, u32 p) {
    CALL0(SET_ALARM);
    s32 n = image_size(rect), words = n >> 1, nblk = n >> 5;
    if (words <= 0) return (u32)-1;
    s32 rest = words - nblk * 16;
    if (!gpu_wait(GP_READY_CMD)) return (u32)-1;
    gp1_wr(0x04000000u);
    gp0_wr(0x01000000u);                          /* vide le cache de textures */
    gp0_wr(0xA0000000u);                          /* RAM -> mémoire vidéo */
    gp0_wr(rd32(rect));
    gp0_wr(rd32(rect + 4));
    for (; rest; rest--, p += 4) gp0_wr(rd32(p));
    if (nblk) {
        gp1_wr(0x04000002u);
        wr32(rd32(DMA2_MADR), p);
        wr32(rd32(DMA2_BCR), (u32)nblk << 16 | 0x10);
        wr32(rd32(DMA2_CHCR), 0x01000201u);
    }
    return 0;
}

/* 0x8002B5C4 : lit une image de la mémoire vidéo (commande de StoreImage), même découpage */
static u32 gpu_store_image(u32 rect, u32 p) {
    CALL0(SET_ALARM);
    s32 n = image_size(rect), words = n >> 1, nblk = n >> 5;
    if (words <= 0) return (u32)-1;
    s32 rest = words - nblk * 16;
    if (!gpu_wait(GP_READY_CMD)) return (u32)-1;
    gp1_wr(0x04000000u);
    gp0_wr(0x01000000u);
    gp0_wr(0xC0000000u);                          /* mémoire vidéo -> RAM */
    gp0_wr(rd32(rect));
    gp0_wr(rd32(rect + 4));
    if (!gpu_wait(GP_READY_VRAM)) return (u32)-1;
    for (; rest; rest--, p += 4) wr32(p, gp0_rd());
    if (nblk) {
        gp1_wr(0x04000003u);
        wr32(rd32(DMA2_MADR), p);
        wr32(rd32(DMA2_BCR), (u32)nblk << 16 | 0x10);
        wr32(rd32(DMA2_CHCR), 0x01000200u);
    }
    return 0;
}

/* ------------------------------------------------------------------ libgs : tampons d'affichage */
#define PSDCNT      0x8005AE78u    /* s32 : compteur d'images (jamais 0) */
#define GS_OFS_BY_ENV 0x8005AE84u  /* s16 : décalage du dessin par l'environnement (1) ou par le GTE (0) */
#define PSDBASEX    0x80058370u    /* s16[2] : x de chaque tampon dans la mémoire vidéo */
#define PSDBASEY    0x80058374u    /* s16[2] : y */
#define GS_POSITION 0x80058E08u    /* s16 offx, offy : origine de l'écran (GsSetOrign) */
#define GS_LIGHTWS  0x80058E70u    /* MATRIX : lumières -> monde */
#define GS_DRAWENV  0x80058EE0u    /* DRAWENV de la libgs */
#define GS_DISPENV  0x80058F40u    /* DISPENV de la libgs */
#define GS_GEOM_OFS 0x80058F58u    /* s16 x, y : décalage posé dans le GTE */
#define GS_LIGHTMAT 0x80058F60u    /* MATRIX : copie de GS_LIGHTWS à l'initialisation */
#define GS_DISP_W   0x80059150u    /* s32 : largeur de l'écran */
#define GS_DISP_H   0x80059158u    /* s32 : hauteur */
#define GS_WSMATRIX 0x80059288u    /* MATRIX : monde -> écran */
#define GS_CLIP     0x800592B0u    /* RECT : zone de dessin (GsSetClip2) */
#define GS_CLEAR    0x80054F60u    /* 2 x 16 octets : paquets d'effacement (BLK_FILL) de chaque tampon */
#define PUT_DRAW_ENV 0x80029F2Cu
#define PUT_DISP_ENV 0x8002A184u
#define SET_DISP_MASK 0x8002981Cu
#define ADD_PRIM     0x80028D3Cu
#define SET_GEOM_OFFSET 0x8002E34Cu
#define GS_SET_DRAW_BUFF_CLIP   0x8002E36Cu
#define GS_SET_DRAW_BUFF_OFFSET 0x8002E238u

static u32 psd(u32 tab) { return tab + (u32)rds16(PSDIDX) * 2; }   /* entrée du tampon actif */

/* 0x8002E36C : zone de dessin = GS_CLIP, dans le tampon actif */
static void GsSetDrawBuffClip(void) {
    wr16(GS_DRAWENV + 4, rd16(GS_CLIP + 4));
    wr16(GS_DRAWENV + 6, rd16(GS_CLIP + 6));
    wr16(GS_DRAWENV, (u16)(rds16(GS_CLIP) + rds16(psd(PSDBASEX))));
    wr16(GS_DRAWENV + 2, (u16)(rds16(GS_CLIP + 2) + rds16(psd(PSDBASEY))));
    CALL1(PUT_DRAW_ENV, GS_DRAWENV);
}

/* 0x8002E4F4 : zone de dessin = rect, dans le tampon actif */
static void GsSetClip(u32 rect) {
    wr16(GS_DRAWENV, (u16)(rds16(rect) + rds16(psd(PSDBASEX))));
    wr16(GS_DRAWENV + 2, (u16)(rds16(rect + 2) + rds16(psd(PSDBASEY))));
    wr16(GS_DRAWENV + 4, rd16(rect + 4));
    wr16(GS_DRAWENV + 6, rd16(rect + 6));
    CALL1(PUT_DRAW_ENV, GS_DRAWENV);
}

/* décalage du dessin (x, y) : par l'environnement de dessin, ou par le GTE (l'autre tampon, curieusement) */
static void gs_draw_offset(u32 x, u32 y) {
    if (rds16(GS_OFS_BY_ENV)) {
        wr16(GS_GEOM_OFS + 2, 0); wr16(GS_GEOM_OFS, 0);
        wr16(GS_DRAWENV + 8, (u16)(rd16(psd(PSDBASEX)) + x));
        wr16(GS_DRAWENV + 10, (u16)(rd16(psd(PSDBASEY)) + y));
        CALL1(PUT_DRAW_ENV, GS_DRAWENV);
        return;
    }
    int other = rds16(PSDIDX) == 0;
    u32 gx = x + (u32)(s32)rds16(PSDBASEX + other * 2);
    u32 gy = y + (u32)(s32)rds16(PSDBASEY + other * 2);
    CALL2(SET_GEOM_OFFSET, gx, gy);
    wr16(GS_GEOM_OFS, (u16)gx); wr16(GS_GEOM_OFS + 2, (u16)gy);
}
/* 0x8002E238 : décalage du dessin = origine de l'écran (GS_POSITION) */
static void GsSetDrawBuffOffset(void) {
    if (rds16(GS_OFS_BY_ENV)) gs_draw_offset(rd16(GS_POSITION), rd16(GS_POSITION + 2));
    else gs_draw_offset((u32)(s32)rds16(GS_POSITION), (u32)(s32)rds16(GS_POSITION + 2));
}
/* 0x8002E3FC : décalage du dessin = (x, y) */
static void GsSetOffset(u32 x, u32 y) { gs_draw_offset(x, y); }

/* 0x8002E574 : échange les tampons : affiche celui qui vient d'être dessiné, dessine dans l'autre */
static void GsSwapDispBuff(void) {
    wr16(GS_DISPENV, rd16(psd(PSDBASEX)));
    wr16(GS_DISPENV + 2, rd16(psd(PSDBASEY)));
    CALL1(PUT_DISP_ENV, GS_DISPENV);
    CALL1(SET_DISP_MASK, 1);
    u32 n = rd32(PSDCNT) + 1;
    wr32(PSDCNT, n ? n : 1);
    wr16(PSDIDX, rds16(PSDIDX) == 0);
    CALL0(GS_SET_DRAW_BUFF_CLIP);
    CALL0(GS_SET_DRAW_BUFF_OFFSET);
}

/* 0x8002E0EC : met en tête de la table d'ordre ot l'effacement du tampon actif à la couleur (r, g, b) */
static void GsSortClear(u32 r, u32 g, u32 b, u32 ot) {
    u32 pk = GS_CLEAR + (u32)rds16(PSDIDX) * 16;
    wr8(pk + 4, (u8)r); wr8(pk + 5, (u8)g); wr8(pk + 6, (u8)b);
    wr16(pk + 8, rd16(psd(PSDBASEX)));
    wr16(pk + 14, (u16)rd32(GS_DISP_H));
    wr16(pk + 10, rd16(psd(PSDBASEY)));
    s32 w = rds32(GS_DISP_W);
    if (rd8(GS_DISPENV + 17)) {                   /* 24 bits : 1,5 fois plus de pixels 16 bits */
        u32 t = (u32)(w * 3);
        w = (s32)(t + (t >> 31)) >> 1;
    }
    wr16(pk + 12, (u16)w);
    CALL2(ADD_PRIM, rd32(ot + 16), pk);
}

/* ------------------------------------------------------------------ libgte / libgs : matrices */

/* produit de matrices par le GTE : m0 (dans le GTE) * colonnes de m1 ; résultat écrit dans out */
static void mul_matrix(u32 m0, u32 m1, u32 out) {
    for (int i = 0; i < 5; i++) gte_write_ctrl(i, rd32(m0 + 4 * i));
    u32 c[3][3];
    gte_write_data(0, rd16(m1) | (rd32(m1 + 4) & 0xffff0000u));       /* colonne 0 : m[0][0], m[1][0], m[2][0] */
    gte_write_data(1, rd32(m1 + 12));
    gte_command(0x4A486012);                                          /* MVMVA */
    u32 v0 = rd16(m1 + 2) | rd32(m1 + 8) << 16, z0 = (u32)(s32)rds16(m1 + 14);   /* colonne 1 */
    c[0][0] = gte_read_data(9); c[0][1] = gte_read_data(10); c[0][2] = gte_read_data(11);
    gte_write_data(0, v0); gte_write_data(1, z0);
    gte_command(0x4A486012);
    u32 v1 = rd16(m1 + 4) | (rd32(m1 + 8) & 0xffff0000u), z1 = rd32(m1 + 16);   /* colonne 2 */
    c[1][0] = gte_read_data(9); c[1][1] = gte_read_data(10); c[1][2] = gte_read_data(11);
    gte_write_data(0, v1); gte_write_data(1, z1);
    gte_command(0x4A486012);
    wr32(out, c[1][0] << 16 | (c[0][0] & 0xffff));
    wr32(out + 12, c[1][2] << 16 | (c[0][2] & 0xffff));
    c[2][0] = gte_read_data(9); c[2][1] = gte_read_data(10);
    wr32(out + 4, (c[2][0] & 0xffff) | c[0][1] << 16);
    wr32(out + 8, c[2][1] << 16 | (c[1][1] & 0xffff));
    wr32(out + 16, gte_read_data(11));
}
/* 0x8002EB20 : m0 = m0 * m1 (rotations) ; renvoie m0 */
static u32 MulMatrix(u32 m0, u32 m1)  { mul_matrix(m0, m1, m0); return m0; }
/* 0x8002EC30 : m1 = m0 * m1 ; renvoie m1 */
static u32 MulMatrix2(u32 m0, u32 m1) { mul_matrix(m0, m1, m1); return m1; }

#define APPLY_MATRIX_LV 0x8001FD4Cu
#define MUL_MATRIX      0x8002EB20u
#define MUL_MATRIX2     0x8002EC30u
#define PUSH_MATRIX     0x8001FEACu
#define POP_MATRIX      0x8001FF4Cu
#define SET_LIGHT_MATRIX 0x8002ED40u

/* 0x8002E864 : m2 = m1 * m2, translations comprises */
static void GsMulCoord2(u32 m1, u32 m2) {
    SP -= 48;
    u32 t = SP + 16;
    CALL3(APPLY_MATRIX_LV, m1, m2 + 20, t);
    CALL2(MUL_MATRIX2, m1, m2);
    for (int i = 0; i < 12; i += 4) wr32(m2 + 20 + i, rd32(t + i) + rd32(m1 + 20 + i));
    SP += 48;
}
/* 0x8002E8E8 : m1 = m1 * m2, translations comprises */
static void GsMulCoord3(u32 m1, u32 m2) {
    SP -= 48;
    u32 t = SP + 16;
    CALL3(APPLY_MATRIX_LV, m1, m2 + 20, t);
    CALL2(MUL_MATRIX, m1, m2);
    for (int i = 0; i < 12; i += 4) wr32(m1 + 20 + i, rd32(t + i) + rd32(m1 + 20 + i));
    SP += 48;
}
/* 0x8002E700 : matrice des lumières du GTE = GS_LIGHTWS * m (la matrice du GTE est gardée autour du calcul) */
static void GsSetLightMatrix(u32 m) {
    SP -= 64;
    u32 lm = SP + 16;
    for (int i = 0; i < 32; i += 4) wr32(lm + i, rd32(GS_LIGHTWS + i));
    CALL0(PUSH_MATRIX);
    CALL2(MUL_MATRIX, lm, m);
    CALL0(POP_MATRIX);
    CALL1(SET_LIGHT_MATRIX, lm);
    SP += 64;
}

/* ------------------------------------------------------------------ libgpu : remise à zéro et file d'attente */
#define GPU_QUE_MODE 0x8004E391u   /* u8 : commandes mises en file (1) ou exécutées tout de suite (0) */
#define GPU_BUSY_FLAG 0x8004E398u  /* s32 : mis à 1 à chaque commande ajoutée */
#define GPU_QUE_HOLD 0x8004E39Cu   /* s32 : file retenue (pas d'exécution immédiate) */
#define GPU_VRAM_WS  0x8004E410u   /* s32[5] : largeur de la mémoire vidéo selon le type de GPU */
#define GPU_VRAM_HS  0x8004E424u   /* s32[5] : hauteur */
#define GPU_CUR      0x8004E484u   /* commande en cours : fonction, argument, données */
#define GPU_QUE_WR   0x8004E494u   /* s32 : file (64 entrées) : prochaine entrée à écrire */
#define GPU_QUE_RD   0x8004E498u   /* s32 : prochaine entrée à exécuter */
#define GPU_QUE_MASK 0x8004E49Cu   /* masque des interruptions gardé pendant l'ajout */
#define GPU_RST_MASK 0x8004E4A4u   /* masque des interruptions gardé pendant la remise à zéro */
#define GPU_QUEUE    0x800592E8u   /* 64 x 96 octets : fonction, argument, données, copie de l'argument (84 o.) */
#define SET_INTR_MASK  0x8003C190u /* libetc : pose le masque des interruptions, rend l'ancien */
#define DMA_CALLBACK   0x8003C074u /* libetc : DMACallback(canal, fonction) */
#define RESET_CALLBACK 0x8003C014u
#define GPU_CW         0x8003CB3Cu /* BIOS : GPU_cw */
#define PRINTF         0x80044D50u
#define GPU_EXEQUE     0x8002BC54u /* exécute la commande suivante de la file (aussi appelée par le DMA) */
#define GPU_RESET      0x8002BF40u
#define GPU_VERSION    0x8002C384u
#define S_RESETGRAPH0  0x80011410u /* "ResetGraph:jtb=%08x,env=%08x" */
#define S_RESETGRAPH   0x80011430u /* "ResetGraph(%d)..." */
#define GPU_LIB_ID     0x8004E348u /* adresse affichée par ResetGraph (identifiant de la bibliothèque) */
#define GPU_T_RESET    0x34        /* table : remise à zéro du GPU */

/* 0x8002BF40 : remise à zéro du GPU et de la file (mode 0, 5 : complète ; 1, 3 : commandes seulement) ;
 * en mode 0, rend le type de GPU */
static u32 gpu_lib_reset(u32 mode) {
    wr32(GPU_RST_MASK, CALL1(SET_INTR_MASK, 0));
    wr32(GPU_QUE_RD, 0);
    wr32(GPU_QUE_WR, rd32(GPU_QUE_RD));
    switch (mode & 7) {
    case 0: case 5:
        wr32(rd32(DMA2_CHCR), 0x401);
        wr32(rd32(DMA_DPCR), rd32(rd32(DMA_DPCR)) | 0x800);
        gp1_wr(0);                                            /* remise à zéro complète du GPU */
        CALL3(GPU_MEMSET, GPU_CTL_LOG, 0, 256);
        CALL3(GPU_MEMSET, GPU_QUEUE, 0, 64 * 96);
        break;
    case 1: case 3:
        wr32(rd32(DMA2_CHCR), 0x401);
        wr32(rd32(DMA_DPCR), rd32(rd32(DMA_DPCR)) | 0x800);
        gp1_wr(0x02000000u);                                  /* acquitte l'interruption */
        gp1_wr(0x01000000u);                                  /* vide la file de commandes */
        break;
    }
    CALL1(SET_INTR_MASK, rd32(GPU_RST_MASK));
    if (mode & 7) return 0;
    return CALL1(GPU_VERSION, mode);
}

/* 0x800293F8 : remise à zéro de la bibliothèque graphique (0 : tout, 1 : commandes en cours, 3 : tout avec message,
 * 5 : tout sans message) */
static u32 ResetGraph(u32 mode) {
    switch (mode & 7) {
    case 0: case 3:
        CALL3(PRINTF, S_RESETGRAPH0, GPU_LIB_ID, GPU_TYPE);
        /* puis comme 5 */
    case 5: {
        CALL3(GPU_MEMSET, GPU_TYPE, 0, 128);
        CALL0(RESET_CALLBACK);
        CALL1(GPU_CW, rd32(GPU_TABLE) & 0x00ffffff);
        u32 t = CALL1(GPU_RESET, mode);
        wr8(GPU_TYPE, (u8)t);
        wr8(GPU_QUE_MODE, 1);
        t &= 0xff;
        wr16(GPU_VRAM_W, (u16)rd32(GPU_VRAM_WS + t * 4));
        wr16(GPU_VRAM_H, (u16)rd32(GPU_VRAM_HS + t * 4));
        CALL3(GPU_MEMSET, GPU_DRAWENV, (u32)-1, 92);
        CALL3(GPU_MEMSET, GPU_DISPENV, (u32)-1, 20);
        return rd8(GPU_TYPE);
    }
    default:
        if (rd8(GPU_DEBUG) >= 2) CALL2(rd32(GPU_PRINTF), S_RESETGRAPH, mode);
        return CALL1(gpu_fn(GPU_T_RESET), 1);
    }
}

static u32 que_entry(void) { return GPU_QUEUE + rd32(GPU_QUE_WR) * 96; }

/* 0x8002B974 : ajoute une commande (fonction func, argument arg de size octets copié, données data) à la file du GPU,
 * ou l'exécute tout de suite si rien n'est en cours ; rend le nombre de commandes en attente (-1 : délai dépassé) */
static u32 gpu_addque2(u32 func, u32 arg, s32 size, u32 data) {
    CALL0(SET_ALARM);
    while (((rd32(GPU_QUE_WR) + 1) & 0x3f) == rd32(GPU_QUE_RD)) {   /* file pleine : fait avancer */
        if (CALL0(GPU_TIMEOUT)) return (u32)-1;
        CALL0(GPU_EXEQUE);
    }
    wr32(GPU_QUE_MASK, CALL1(SET_INTR_MASK, 0));
    wr32(GPU_BUSY_FLAG, 1);
    if (!rd8(GPU_QUE_MODE) ||
        (rd32(GPU_QUE_WR) == rd32(GPU_QUE_RD) && !(rd32(rd32(DMA2_CHCR)) & 0x01000000u) && !rd32(GPU_QUE_HOLD))) {
        while (!(gp1_rd() & GP_READY_CMD)) ;                         /* attend que le GPU soit prêt */
        CALL2(func, arg, data);
        wr32(GPU_CUR, func); wr32(GPU_CUR + 4, arg); wr32(GPU_CUR + 8, data);
        CALL1(SET_INTR_MASK, rd32(GPU_QUE_MASK));
        return 0;
    }
    CALL2(DMA_CALLBACK, 2, GPU_EXEQUE);
    if (size) {
        for (s32 i = 0; i < size / 4; i++) wr32(que_entry() + 12 + i * 4, rd32(arg + i * 4));
        wr32(que_entry() + 4, que_entry() + 12);
    } else
        wr32(que_entry() + 4, arg);
    wr32(que_entry() + 8, data);
    wr32(que_entry(), func);
    wr32(GPU_QUE_WR, (rd32(GPU_QUE_WR) + 1) & 0x3f);
    CALL1(SET_INTR_MASK, rd32(GPU_QUE_MASK));
    CALL0(GPU_EXEQUE);
    return (rd32(GPU_QUE_WR) - rd32(GPU_QUE_RD)) & 0x3f;
}

/* 0x8002C09C : mode 0 : attend que la file soit vide et le GPU libre (-1 : délai dépassé) ;
 * sinon : nombre de commandes en attente (1 s'il n'y en a plus mais que le GPU travaille encore) */
static u32 gpu_sync(u32 mode) {
    if (mode == 0) {
        CALL0(SET_ALARM);
        while (rd32(GPU_QUE_WR) != rd32(GPU_QUE_RD)) {
            CALL0(GPU_EXEQUE);
            if (CALL0(GPU_TIMEOUT)) return (u32)-1;
        }
        while ((rd32(rd32(DMA2_CHCR)) & 0x01000000u) || !(gp1_rd() & GP_READY_CMD))
            if (CALL0(GPU_TIMEOUT)) return (u32)-1;
        return 0;
    }
    u32 n = (rd32(GPU_QUE_WR) - rd32(GPU_QUE_RD)) & 0x3f;
    if (n) CALL0(GPU_EXEQUE);
    if (!(rd32(rd32(DMA2_CHCR)) & 0x01000000u) && (gp1_rd() & GP_READY_CMD)) return n;
    return n ? n : 1;
}

/* ------------------------------------------------------------------ libgs : initialisation */
#define GS_INIT_PARAMS 0x8002DE88u
#define RESET_GRAPH  0x800293F8u

/* 0x8002DE88 : paramètres de l'écran (largeur w, hauteur h) et matrices de départ (identité, monde, lumières),
 * paquets d'effacement des deux tampons, origine et zone de dessin à zéro */
static void gs_init_params(u32 w, u32 h) {
    wr32(GS_DISP_H, h & 0xffff);
    wr32(GS_DISP_W, w & 0xffff);
    s32 W = rds32(GS_DISP_W), H = rds32(GS_DISP_H);
    s32 aspect = (s32)((u32)H << 14) / W;                     /* rapport hauteur / largeur (1.14) */
    for (int i = 2; i < 16; i += 2) if (i != 8) wr16(GS_IDMATRIX + i, 0);
    wr32(GS_IDMATRIX + 28, 0); wr32(GS_IDMATRIX + 24, 0); wr32(GS_IDMATRIX + 20, 0);
    wr16(GS_IDMATRIX, 4096); wr16(GS_IDMATRIX + 8, 4096); wr16(GS_IDMATRIX + 16, 4096);
    for (int i = 0; i < 32; i += 4) wr32(GS_WSMATRIX + i, rd32(GS_IDMATRIX + i));
    for (int i = 0; i < 32; i += 4) wr32(GS_LIGHTWS + i, rd32(GS_IDMATRIX + i));
    wr16(GS_LIGHTWS + 16, 0); wr16(GS_LIGHTWS + 8, 0); wr16(GS_LIGHTWS, 0);
    for (int i = 0; i < 32; i += 4) wr32(GS_LIGHTMAT + i, rd32(GS_LIGHTWS + i));
    for (int i = 0; i < 8; i += 2) wr16(0x8005839Cu + i, 0);  /* (inconnu, 4 x s16) */
    wr16(GS_POSITION + 2, 0); wr16(GS_POSITION, 0);
    wr16(GS_CLIP + 2, 0); wr16(GS_CLIP, 0);
    wr16(GS_WSMATRIX + 8, (u16)(aspect / 3));                 /* m[1][1] : pixels non carrés */
    wr8(GS_CLEAR + 7, 2); wr8(GS_CLEAR + 16 + 7, 2);          /* code BLK_FILL */
    wr16(GS_CLIP + 4, (u16)W); wr16(GS_CLIP + 6, (u16)H);
    wr8(GS_CLEAR + 3, 3); wr8(GS_CLEAR + 16 + 3, 3);          /* longueur */
    wr32(PSDCNT, 1);
}

/* 0x8002DCA0 : initialise le GPU (ResetGraph), l'environnement de dessin (sans décalage, tramage dith) et
 * d'affichage (w x h, entrelacé si intmode & 1, 24 bits si vram24) ; intmode & 4 : décalage par l'environnement */
static void GsInitGraph2(u32 w, u32 h, u32 intmode, u32 dith, u32 vram24) {
    CALL1(RESET_GRAPH, ((intmode >> 4) & 3) == 3 ? 3 : 0);
    wr16(GS_DRAWENV + 10, 0); wr16(GS_DRAWENV + 8, 0);
    wr16(GS_DRAWENV + 18, 0); wr16(GS_DRAWENV + 16, 0); wr16(GS_DRAWENV + 14, 0); wr16(GS_DRAWENV + 12, 0);
    wr16(GS_DRAWENV + 20, 0);
    wr8(GS_DRAWENV + 22, (u8)dith); wr8(GS_DRAWENV + 23, 0); wr8(GS_DRAWENV + 24, 0);
    CALL1(PUT_DRAW_ENV, GS_DRAWENV);
    wr16(GS_DISPENV, 0); wr16(GS_DISPENV + 2, 0); wr16(GS_DISPENV + 4, (u16)w); wr16(GS_DISPENV + 6, (u16)h);
    for (int i = 8; i < 16; i += 2) wr16(GS_DISPENV + i, 0);
    if (CALL0(GET_VIDEO_MODE) == 1) {                         /* PAL : image descendue de 24 lignes */
        wr16(GS_DISPENV + 10, 24);
        wr8(GS_DISPENV + 18, 1);
    }
    wr8(GS_DISPENV + 16, intmode & 1);
    wr16(GS_OFS_BY_ENV, intmode & 4);
    wr8(GS_DISPENV + 17, (u8)vram24);
    CALL1(PUT_DISP_ENV, GS_DISPENV);
}

/* 0x8002DC28 : initialisation graphique de la libgs (écran w x h) */
#define GS_INIT_3D     0x8002F7D4u
#define GS_INIT_GRAPH2 0x8002DCA0u
static void GsInitGraph(u32 w, u32 h, u32 intmode, u32 dith, u32 vram24) {
    w &= 0xffff; h &= 0xffff;
    wr32(SP + 16, vram24 & 0xffff);            /* 5e argument (SP : cadre de 40 octets posé par l'adaptateur) */
    CALL4(GS_INIT_GRAPH2, w, h, intmode & 0xffff, dith & 0xffff);
    CALL0(GS_INIT_3D);
    wr16(PSDIDX, 0);
    CALL2(GS_INIT_PARAMS, w, h);
    CALL0(GS_SET_DRAW_BUFF_CLIP);
    CALL0(GS_SET_DRAW_BUFF_OFFSET);
}

/* ------------------------------------------------------------------ libgs : modèles TMD */
#define TMD_VERT   0x80054F4Cu     /* adresse des sommets de l'objet choisi */
#define TMD_NORM   0x80054F50u     /* adresse des normales */
#define TMD_PRIM   0x80054F54u     /* prochaine primitive à décoder */
#define TMD_NPRIM  0x80054F58u     /* nombre de primitives de l'objet */
#define TMD_UNPACK     0x8002CAA8u /* décode une primitive dans un paquet, rend sa taille en octets (< 0 : fin) */
#define GET_GRAPH_DEBUG 0x800297B0u
#define S_TMD          0x80011638u /* "analizing TMD..." */
#define S_TMD_HEAD     0x8001164Cu /* "id=%08X, flags=%d, nobj=%d, objid=%d" */
#define S_TMD_VERT     0x80011674u /* "vert=%08X, nvert=%d" */
#define S_TMD_NORM     0x8001168Cu /* "norm=%08X, nnorm=%d" */
#define S_TMD_PRIM     0x800116A4u /* "prim=%08X, nprim=%d" */

/* 0x8002C910 : objet n du modèle TMD tmd : adresses des primitives, sommets et normales ; rend le nombre de
 * primitives (avec des messages au niveau de débogage 2) */
static u32 tmd_get_object(u32 tmd, u32 n, u32 prim_out, u32 vert_out, u32 norm_out) {
    u32 objs = tmd + 12, o = objs + n * 28;    /* en-tête de 12 octets, puis 28 octets par objet */
    if (CALL0(GET_GRAPH_DEBUG) == 2) CALL1(PRINTF, S_TMD);
    if (CALL0(GET_GRAPH_DEBUG) == 2) {
        SP -= 56;
        wr32(SP + 16, n);
        CALL4(PRINTF, S_TMD_HEAD, rd32(tmd), rd32(tmd + 4), rd32(tmd + 8));
        SP += 56;
    }
    if (CALL0(GET_GRAPH_DEBUG) == 2) CALL3(PRINTF, S_TMD_VERT, rd32(o), rd32(o + 4));
    if (CALL0(GET_GRAPH_DEBUG) == 2) CALL3(PRINTF, S_TMD_NORM, rd32(o + 8), rd32(o + 12));
    if (CALL0(GET_GRAPH_DEBUG) == 2) CALL3(PRINTF, S_TMD_PRIM, rd32(o + 16), rd32(o + 20));
    wr32(vert_out, objs + rd32(o));
    wr32(norm_out, objs + rd32(o + 8));
    wr32(prim_out, objs + rd32(o + 16));
    return rd32(o + 20);
}

/* 0x8002C504 : choisit l'objet n du modèle tmd pour le décodage ; rend son nombre de primitives */
#define TMD_GET_OBJECT 0x8002C910u
static u32 tmd_open_object(u32 tmd, u32 n) {
    SP -= 32;
    wr32(SP + 16, TMD_NORM);
    u32 r = CALL4(TMD_GET_OBJECT, tmd, n, TMD_PRIM, TMD_VERT);
    SP += 32;
    wr32(TMD_NPRIM, r);
    return r;
}

/* 0x8002C544 : décode la primitive suivante de l'objet choisi dans out : indices (+104 sommets, +112 normales)
 * remplacés par les coordonnées (+32 quatre sommets, +64 quatre normales, 8 octets chacun) ; rend out, 0 à la fin */
static u32 tmd_next_prim(u32 out) {
    s32 len = (s32)CALL2(TMD_UNPACK, rd32(TMD_PRIM), out);
    if (len < 0) return 0;
    u32 vert = rd32(TMD_VERT), norm = rd32(TMD_NORM);
    wr32(out + 96, vert);
    wr32(out + 100, norm);
    for (int i = 0; i < 4; i++) {
        u32 nv = norm + rd16(out + 112 + 2 * i) * 8;
        for (int k = 0; k < 6; k += 2) wr16(out + 64 + 8 * i + k, rd16(nv + k));
    }
    wr32(TMD_PRIM, rd32(TMD_PRIM) + (u32)len);
    for (int i = 0; i < 4; i++) {
        u32 vv = vert + rd16(out + 104 + 2 * i) * 8;
        for (int k = 0; k < 6; k += 2) wr16(out + 32 + 8 * i + k, rd16(vv + k));
    }
    return out;
}

/* ------------------------------------------------------------------ divers */
#define ENTER_CRITICAL 0x8003CBFCu
#define EXIT_CRITICAL  0x8003CC0Cu
#define FLUSH_CACHE    0x8003CB2Cu
#define HOOK_SAVE_RA   0x800505BCu /* adresse de retour gardée pendant l'installation */
#define HOOK_CODE      0x80025818u /* 14 mots de code recopiés (fin à 0x80025850) */

/* 0x800257B0 : installe un petit gestionnaire d'exception (14 mots de code du jeu, recopiés à l'adresse donnée
 * par la table C0 du BIOS, entrée 6), en section critique */
static void install_exception_hook(void) {
    wr32(HOOK_SAVE_RA, RA);
    CALL0(ENTER_CRITICAL);
    T1 = 0x56;                                     /* BIOS B(56h) : GetC0Table (numéro passé dans t1) */
    u32 dst = rd32(CALL0(0xB0) + 24);
    for (u32 src = HOOK_CODE; src != HOOK_CODE + 56; src += 4, dst += 4) wr32(dst, rd32(src));
    CALL0(FLUSH_CACHE);
    CALL0(EXIT_CRITICAL);
}

/* ------------------------------------------------------------------ rendu 3D (assembleur dans le jeu)
 * Commandes du GTE utilisées (mots d'instruction complets) */
#define GTE_RTPT  0x4A280030u      /* projette 3 sommets */
#define GTE_RTPS  0x4A180001u      /* projette 1 sommet */
#define GTE_NCLIP 0x4B400006u      /* sens de la face (MAC0 > 0 : visible) */
#define GTE_AVSZ3 0x4B58002Du      /* profondeur moyenne de 3 sommets (OTZ) */
#define GTE_AVSZ4 0x4B68002Eu      /* de 4 sommets */
#define GTE_NCCS  0x4B08041Bu      /* éclairage d'une normale (couleur RGBC) */
#define GTE_NCCT  0x4B18043Fu      /* éclairage de 3 normales */
#define GS_TMD_SEMI 0x8005AAE8u    /* u32 : 1 = primitives semi-transparentes (bit 1 du code) */

/* entrée de la table d'ordre pour la profondeur OTZ du GTE (ot : GsOT, +4 table, +8 décalage) */
static u32 ot_entry(u32 ot, u32 shift) {
    u32 z = (gte_read_data(7) - rd32(ot + 8)) >> (shift & 31);
    return rd32(ot + 4) + (z & 0xffff) * 4;
}
/* chaîne le paquet p (longueur dans code) dans l'entrée e */
static void ot_link(u32 e, u32 p, u32 code) {
    u32 next = rd32(e);
    wr32(p, code | (next & 0x00ffffff));
    wr32(e, (next & 0xff000000) | (p & 0x00ffffff));
}
/* sommet ou normale d'un TMD : base + indice * 8 */
static u32 tmd_vec(u32 base, u32 idx) { return base + (idx & 0xffff) * 8; }
static void gte_load_vec(int r, u32 a) { gte_load(2 * r, a); gte_load(2 * r + 1, a + 4); }

/* 0x800265B8 : triangles ombrés éclairés d'un TMD (20 octets : +4 couleur, +8..+16 sommet << 16 | normale) ->
 * POLY_G3 en out ; faces cachées, trop proches ou hors écran sautées ; rend la fin des paquets */
static u32 tmd_sort_g3(u32 src, u32 vert, u32 norm, u32 out, u32 n, u32 shift, u32 ot) {
    for (; n; n--, src += 20) {
        u32 i0 = rd32(src + 8), i1 = rd32(src + 12), i2 = rd32(src + 16);
        gte_load_vec(0, tmd_vec(vert, i0 >> 16)); gte_load_vec(1, tmd_vec(vert, i1 >> 16));
        gte_load_vec(2, tmd_vec(vert, i2 >> 16));
        gte_command(GTE_RTPT);
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_NCLIP);
        gte_write_data(6, rd32(src + 4) | rd32(GS_TMD_SEMI) << 25);
        if ((s32)gte_read_data(24) <= 0) continue;
        gte_command(GTE_AVSZ3);
        gte_load_vec(0, tmd_vec(norm, i0)); gte_load_vec(1, tmd_vec(norm, i1)); gte_load_vec(2, tmd_vec(norm, i2));
        u32 e = ot_entry(ot, shift);
        gte_command(GTE_NCCT);
        ot_link(e, out, 0x06000000u);
        wr32(out + 8, gte_read_data(12)); wr32(out + 16, gte_read_data(13)); wr32(out + 24, gte_read_data(14));
        wr32(out + 4, gte_read_data(20)); wr32(out + 12, gte_read_data(21)); wr32(out + 20, gte_read_data(22));
        out += 28;
    }
    return out;
}

/* 0x80026BD4 : quadrilatères ombrés éclairés (24 octets : +4 couleur, +8..+20 sommet << 16 | normale) -> POLY_G4 */
static u32 tmd_sort_g4(u32 src, u32 vert, u32 norm, u32 out, u32 n, u32 shift, u32 ot) {
    for (; n; n--, src += 24) {
        u32 i0 = rd32(src + 8), i1 = rd32(src + 12), i2 = rd32(src + 16);
        gte_load_vec(0, tmd_vec(vert, i0 >> 16)); gte_load_vec(1, tmd_vec(vert, i1 >> 16));
        gte_load_vec(2, tmd_vec(vert, i2 >> 16));
        gte_command(GTE_RTPT);
        u32 i3 = rd32(src + 20);
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_NCLIP);
        gte_load_vec(0, tmd_vec(vert, i3 >> 16));
        if ((s32)gte_read_data(24) <= 0) continue;
        wr32(out + 8, gte_read_data(12)); wr32(out + 16, gte_read_data(13)); wr32(out + 24, gte_read_data(14));
        gte_command(GTE_RTPS);                                     /* 4e sommet */
        gte_write_data(6, rd32(src + 4) | rd32(GS_TMD_SEMI) << 25);
        gte_load_vec(1, tmd_vec(norm, i1)); gte_load_vec(2, tmd_vec(norm, i2));
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_AVSZ4);
        gte_load_vec(0, tmd_vec(norm, i3));
        u32 e = ot_entry(ot, shift);
        gte_command(GTE_NCCS);                                     /* couleur du 4e sommet */
        wr32(out + 28, gte_read_data(22));
        gte_load_vec(0, tmd_vec(norm, i0));
        gte_command(GTE_NCCT);
        ot_link(e, out, 0x08000000u);
        wr32(out + 32, gte_read_data(14));
        wr32(out + 4, gte_read_data(20)); wr32(out + 12, gte_read_data(21)); wr32(out + 20, gte_read_data(22));
        out += 36;
    }
    return out;
}

/* 0x80026FA0 : quadrilatères texturés plats sans éclairage (32 octets : +4..+16 UV/CLUT/page, +20 couleur,
 * +24 sommets 1 et 0, +28 sommet 2, +30 sommet 3) -> POLY_FT4 */
static u32 tmd_sort_ft4(u32 src, u32 vert, u32 out, u32 n, u32 shift, u32 ot) {
    for (; n; n--) {
        u32 v01 = rd32(src + 24);
        gte_load_vec(0, tmd_vec(vert, v01)); gte_load_vec(1, tmd_vec(vert, v01 >> 16));
        gte_load_vec(2, tmd_vec(vert, rd16(src + 28)));
        gte_command(GTE_RTPT);
        u32 code = ((u32)(s32)rds8(src + 3) | rd32(GS_TMD_SEMI) << 1) >> 1 << 25;
        wr32(out + 4, (rd32(src + 20) & 0x00ffffff) | code);      /* couleur et code (écrits même si sautée) */
        u32 s = src;
        src += 32;
        u32 v3 = tmd_vec(vert, rd16(s + 30));
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_NCLIP);
        gte_load_vec(0, v3);
        if ((s32)gte_read_data(24) <= 0) continue;
        wr32(out + 8, gte_read_data(12)); wr32(out + 16, gte_read_data(13)); wr32(out + 24, gte_read_data(14));
        gte_command(GTE_RTPS);
        wr32(out + 12, rd32(s + 4)); wr32(out + 20, rd32(s + 8)); wr32(out + 28, rd32(s + 12)); wr32(out + 36, rd32(s + 16));
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_AVSZ4);
        u32 e = ot_entry(ot, shift);
        wr32(out + 32, gte_read_data(14));
        ot_link(e, out, 0x09000000u);
        out += 40;
    }
    return out;
}

/* 0x80027994 : quadrilatères texturés ombrés éclairés (36 octets : +3 code, +4..+16 UV/CLUT/page, +20..+32 sommet
 * << 16 | normale) -> POLY_GT4 (couleur de base gris moyen) */
static u32 tmd_sort_gt4(u32 src, u32 vert, u32 norm, u32 out, u32 n, u32 shift, u32 ot) {
    for (; n; n--, src += 36) {
        u32 i0 = rd32(src + 20), i1 = rd32(src + 24), i2 = rd32(src + 28);
        gte_load_vec(0, tmd_vec(vert, i0 >> 16)); gte_load_vec(1, tmd_vec(vert, i1 >> 16));
        gte_load_vec(2, tmd_vec(vert, i2 >> 16));
        gte_command(GTE_RTPT);
        gte_write_data(6, ((u32)(s32)rds8(src + 3) | rd32(GS_TMD_SEMI) << 1) << 24 | 0x00808080u);
        u32 i3 = rd32(src + 32);
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_NCLIP);
        gte_load_vec(0, tmd_vec(vert, i3 >> 16));
        if ((s32)gte_read_data(24) <= 0) continue;
        wr32(out + 8, gte_read_data(12)); wr32(out + 20, gte_read_data(13)); wr32(out + 32, gte_read_data(14));
        gte_command(GTE_RTPS);
        gte_load_vec(1, tmd_vec(norm, i1)); gte_load_vec(2, tmd_vec(norm, i2));
        if ((s32)gte_read_ctrl(31) < 0) continue;
        gte_command(GTE_AVSZ4);
        gte_load_vec(0, tmd_vec(norm, i3));
        u32 e = ot_entry(ot, shift);
        gte_command(GTE_NCCS);
        wr32(out + 12, rd32(src + 4)); wr32(out + 24, rd32(src + 8)); wr32(out + 36, rd32(src + 12)); wr32(out + 48, rd32(src + 16));
        wr32(out + 40, gte_read_data(22));
        gte_load_vec(0, tmd_vec(norm, i0));
        gte_command(GTE_NCCT);
        ot_link(e, out, 0x0C000000u);
        wr32(out + 44, gte_read_data(14));
        wr32(out + 4, gte_read_data(20)); wr32(out + 16, gte_read_data(21)); wr32(out + 28, gte_read_data(22));
        out += 52;
    }
    return out;
}

/* 0x80025198 (entrée 0x80025190) : découpe récursive d'un triangle ombré texturé trop grand en 4 (milieux des côtés),
 * jusqu'à la profondeur demandée ; chaque feuille devient 4 POLY_GT3.
 * face : +0 profondeur, +4 largeur, +8 hauteur de l'écran, +12 CLUT, +14 page, +19 code, +20 entrée de table d'ordre.
 * buf (88 octets par niveau) : +0/+24/+48 milieux AB, BC, CA (sommets de 24 octets : +0 xyz, +8 UV, +12 couleur,
 * +16 xy écran, +20 z écran), +72/+76/+80 adresses des sommets A, B, C, +84 adresse de retour gardée. */
static u32 subdiv_gt3_prim(u32 p, u32 f, u32 v0, u32 v1, u32 v2) {   /* = 0x8002559C (POLY_GT3, voir prims.c) */
    wr32(p + 12, rd16(v0 + 8) | (u32)rd16(f + 12) << 16);
    wr32(p + 24, rd16(v1 + 8) | (u32)rd16(f + 14) << 16);
    wr32(p + 36, rd16(v2 + 8));
    wr8(v0 + 15, rd8(f + 19));
    wr32(p + 8, rd32(v0 + 16)); wr32(p + 20, rd32(v1 + 16)); wr32(p + 32, rd32(v2 + 16));
    u32 ot = rd32(f + 20), next = rd32(ot);
    wr32(ot, p & 0x00ffffff);
    wr32(p + 4, rd32(v0 + 12)); wr32(p + 16, rd32(v1 + 12)); wr32(p + 28, rd32(v2 + 12));
    wr32(p, next | 9u << 24);
    return p + 40;
}
/* toutes les valeurs v[i] du même côté de lim (cmp < 0 : toutes plus petites, > 0 : toutes plus grandes) */
static int all_beyond(s32 a, s32 b, s32 c, s32 lim, int above) {
    return above ? (lim < a && lim < b && lim < c) : (a < lim && b < lim && c < lim);
}
static u32 subdiv_gt3(u32 p, u32 f, u32 depth, u32 buf, u32 ret) {
    u32 A = rd32(buf + 72), B = rd32(buf + 76), C = rd32(buf + 80);
    u32 near = (u32)((s32)gte_read_ctrl(26) >> 1);                    /* H / 2 */
    if (rd32(A + 20) < near && rd32(B + 20) < near && rd32(C + 20) < near) return p;   /* trop proche */
    s32 hw = (s32)(rd32(f + 4) >> 1), hh = (s32)(rd32(f + 8) >> 1);
    s32 ox = (s32)gte_read_ctrl(24) >> 16, oy = (s32)gte_read_ctrl(25) >> 16;
    s32 xa = rds16(A + 16), xb = rds16(B + 16), xc = rds16(C + 16);
    s32 ya = rds16(A + 18), yb = rds16(B + 18), yc = rds16(C + 18);
    if (all_beyond(xa, xb, xc, ox + hw, 1) || all_beyond(xa, xb, xc, ox - hw, 0) ||
        all_beyond(ya, yb, yc, oy + hh, 1) || all_beyond(ya, yb, yc, oy - hh, 0)) return p;   /* hors écran */
    u32 mAB = buf, mBC = buf + 24, mCA = buf + 48;
    for (int k = 0; k < 6; k += 2) {                                   /* milieux des côtés */
        s32 a = rds16(A + k), b = rds16(B + k), c = rds16(C + k);
        wr16(mAB + k, (u16)((a + b) >> 1)); wr16(mBC + k, (u16)((b + c) >> 1)); wr16(mCA + k, (u16)((c + a) >> 1));
    }
    gte_load_vec(0, mAB); gte_load_vec(1, mBC); gte_load_vec(2, mCA);
    static const u8 bytes[5] = { 8, 9, 12, 13, 14 };                   /* UV et couleur */
    for (int i = 0; i < 5; i++) {
        u32 k = bytes[i], a = rd8(A + k), b = rd8(B + k), c = rd8(C + k);
        wr8(mAB + k, (u8)((a + b) >> 1)); wr8(mBC + k, (u8)((b + c) >> 1)); wr8(mCA + k, (u8)((c + a) >> 1));
        if (i == 0) gte_command(GTE_RTPT);
    }
    if (rd32(f) == depth + 1) {                                        /* dernier niveau : 4 triangles */
        wr32(mAB + 16, gte_read_data(12)); wr32(mBC + 16, gte_read_data(13)); wr32(mCA + 16, gte_read_data(14));
        p = subdiv_gt3_prim(p, f, B, mBC, mAB);
        p = subdiv_gt3_prim(p, f, mAB, mBC, mCA);
        p = subdiv_gt3_prim(p, f, A, mAB, mCA);
        return subdiv_gt3_prim(p, f, C, mCA, mBC);
    }
    wr32(mAB + 20, gte_read_data(17)); wr32(mBC + 20, gte_read_data(18)); wr32(mCA + 20, gte_read_data(19));
    wr32(mAB + 16, gte_read_data(12)); wr32(mBC + 16, gte_read_data(13)); wr32(mCA + 16, gte_read_data(14));
    u32 nb = buf + 88;
    wr32(nb + 84, ret);
    const u32 tri[4][3] = { { A, mAB, mCA }, { B, mBC, mAB }, { C, mCA, mBC }, { mAB, mBC, mCA } };
    for (int i = 0; i < 4; i++) {
        wr32(nb + 72, tri[i][0]); wr32(nb + 76, tri[i][1]); wr32(nb + 80, tri[i][2]);
        p = subdiv_gt3(p, f, depth + 1, nb, 0x80025524u + 32 * i);    /* adresse de retour de chaque jal */
    }
    return p;
}

/* ------------------------------------------------------------------ registres -> C */
static void GetClut_(void)       { V0 = GetClut((s32)A0, (s32)A1); }
static void GetTPage_(void)      { V0 = GetTPage(A0, A1, A2, A3); }
static void AddPrim_(void)       { AddPrim(A0, A1); }
static void SetPolyFT4_(void)    { SetPolyFT4(A0); }
static void SetPolyGT4_(void)    { SetPolyGT4(A0); }
static void SetSprt_(void)       { SetSprt(A0); }
static void get_mode_(void)      { V0 = get_mode(A0, A1, A2); }
static void get_cs_(void)        { V0 = get_cs(A0, A1); }
static void get_ce_(void)        { V0 = get_ce(A0, A1); }
static void get_ofs_(void)       { V0 = get_ofs(A0, A1); }
static void get_tw_(void)        { V0 = get_tw(A0); }
static void SetDrawTPage_(void)  { SetDrawTPage(A0, A1, A2, A3); }
static void SetDrawMode_(void)   { SetDrawMode(A0, A1, A2, A3, game_arg(4)); }
static void SetDefDispEnv_(void) { V0 = SetDefDispEnv(A0, A1, A2, A3, game_arg(4)); }
static void SetDefDrawEnv_(void) { V0 = SetDefDrawEnv(A0, A1, A2, A3, (s32)game_arg(4)); }
static void SetDrawEnv_(void)    { SetDrawEnv(A0, A1); }
static void PutDrawEnv_(void)    { V0 = PutDrawEnv(A0); }
static void GetGraphDebug_(void) { V0 = GetGraphDebug(); }
static void StoreImage_(void)    { V0 = StoreImage(A0, A1); }
static void MoveImage_(void)     { V0 = MoveImage(A0, A1, A2); }
static void DrawPrim_(void)      { DrawPrim(A0); }
static void DrawSync_(void)      { V0 = DrawSync(A0); }
static void SetDispMask_(void)   { SetDispMask(A0); }
static void gpu_memset_(void)    { gpu_memset(A0, A1, A2); }
static void GsGetActiveBuff_(void)   { V0 = GsGetActiveBuff(); }
static void SetGeomOffset_(void)     { SetGeomOffset(A0, A1); }
static void GsInitCoordinate2_(void) { GsInitCoordinate2(A0, A1); }
static void GsSetLsMatrix_(void)     { GsSetLsMatrix(A0); }
static void ratan2_(void)            { V0 = ratan2((s32)A0, (s32)A1); }
static void PutDispEnv_(void)        { V0 = PutDispEnv(A0); }
static void gpu_ctl_(void)           { gpu_ctl(A0); }
static void gpu_dma_list_(void)      { gpu_dma_list(A0); }
static void gpu_clear_otag_(void)    { V0 = gpu_clear_otag(A0, A1); }
static void gpu_clear_(void)         { V0 = gpu_clear(A0, A1); }
static void gpu_load_image_(void)    { V0 = gpu_load_image(A0, A1); }
static void gpu_store_image_(void)   { V0 = gpu_store_image(A0, A1); }
static void GsSetDrawBuffClip_(void)   { GsSetDrawBuffClip(); }
static void GsSetClip_(void)           { GsSetClip(A0); }
static void GsSetDrawBuffOffset_(void) { GsSetDrawBuffOffset(); }
static void GsSetOffset_(void)         { GsSetOffset(A0, A1); }
static void GsSwapDispBuff_(void)      { GsSwapDispBuff(); }
static void GsSortClear_(void)         { GsSortClear(A0, A1, A2, A3); }
static void MulMatrix_(void)           { V0 = MulMatrix(A0, A1); }
static void MulMatrix2_(void)          { V0 = MulMatrix2(A0, A1); }
static void GsMulCoord2_(void)         { GsMulCoord2(A0, A1); }
static void GsMulCoord3_(void)         { GsMulCoord3(A0, A1); }
static void GsSetLightMatrix_(void)    { GsSetLightMatrix(A0); }
static void gpu_reset_(void)           { V0 = gpu_lib_reset(A0); }
static void ResetGraph_(void)          { SP -= 32; V0 = ResetGraph(A0); SP += 32; }
static void gpu_addque2_(void)         { V0 = gpu_addque2(A0, A1, (s32)A2, A3); }
static void gpu_sync_(void)            { V0 = gpu_sync(A0); }
static void gs_init_params_(void)      { gs_init_params(A0, A1); }
static void ClearImage_(void)          { V0 = ClearImage(A0, A1, A2, A3); }
static void gpu_cwb_(void)             { V0 = gpu_cwb(A0, A1); }
static void gpu_version_(void)         { V0 = gpu_version(A0); }
static void tmd_open_object_(void)     { V0 = tmd_open_object(A0, A1); }
static void GsInitGraph_(void)         { u32 v = game_arg(4); SP -= 40; GsInitGraph(A0, A1, A2, A3, v); SP += 40; }
static void install_exception_hook_(void) { install_exception_hook(); }
static void GsInitGraph2_(void)        { u32 v = game_arg(4) & 0xffff; SP -= 48; GsInitGraph2(A0, A1, A2, A3, v); SP += 48; }
static void tmd_get_object_(void)      { V0 = tmd_get_object(A0, A1, A2, A3, game_arg(4)); }
static void tmd_next_prim_(void)       { V0 = tmd_next_prim(A0); }
static void tmd_sort_g3_(void)  { V0 = tmd_sort_g3(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void tmd_sort_g4_(void)  { V0 = tmd_sort_g4(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void tmd_sort_ft4_(void) { V0 = tmd_sort_ft4(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void tmd_sort_gt4_(void) { V0 = tmd_sort_gt4(A0, A1, A2, A3, game_arg(4), game_arg(5), game_arg(6)); }
static void subdiv_gt3_(void)   { V0 = A0 = subdiv_gt3(A0, A1, A2, A3, RA); }
static void subdiv_gt3_top_(void) {                 /* entrée 0x80025190 : profondeur 0, buf = face + 96 */
    A2 = 0; A3 = A1 + 96;
    V0 = A0 = subdiv_gt3(A0, A1, A2, A3, RA);
}

const GameFn game_main_c[] = {
    { 0x80028BDC,  6, 0x37FCFDB4, GetClut_,       "GetClut",       OUT_V0, 6 },
    { 0x80028B0C, 52, 0x873AA6F7, GetTPage_,      "GetTPage",      OUT_V0, 49 },
    { 0x80028D3C, 15, 0x0F341E11, AddPrim_,       "AddPrim",       0,      15 },
    { 0x80028EA4,  5, 0xF1B17704, SetPolyFT4_,    "SetPolyFT4",    0,      5 },
    { 0x80028ECC,  5, 0xD6234AE7, SetPolyGT4_,    "SetPolyGT4",    0,      5 },
    { 0x80028F08,  5, 0x718FB0A7, SetSprt_,       "SetSprt",       0,      5 },
    { 0x8002ACC4, 22, 0xAF5AC865, get_mode_,      "get_mode",      OUT_V0, 14 },
    { 0x8002AD1C, 51, 0x55FEB6A4, get_cs_,        "get_cs",        OUT_V0, 45 },
    { 0x8002ADE8, 51, 0xE456C32B, get_ce_,        "get_ce",        OUT_V0, 45 },
    { 0x8002AEB4, 17, 0xA9A3C0AB, get_ofs_,       "get_ofs",       OUT_V0, 15 },
    { 0x8002AEF8, 33, 0x1D056090, get_tw_,        "get_tw",        OUT_V0, 31 },
    { 0x80029014, 45, 0xC033BE28, SetDrawTPage_,  "SetDrawTPage",  0,      43 },
    { 0x8002A7C4, 22, 0x32561E65, SetDrawMode_,   "SetDrawMode",   0,      42 },
    { 0x8002803C, 15, 0x24D1491F, SetDefDispEnv_, "SetDefDispEnv", OUT_V0, 15 },
    { 0x80027F6C, 52, 0xE15E3ADD, SetDefDrawEnv_, "SetDefDrawEnv", OUT_V0, 63 },
    { 0x8002AA34,164, 0xC5DCC2F5, SetDrawEnv_,    "SetDrawEnv",    0,      272 },
    { 0x80029F2C, 65, 0x12C9E768, PutDrawEnv_,    "PutDrawEnv",    OUT_V0 | OUT_V1 | OUT_A0 | (1u << 5), 530 },
    { 0x800297B0,  4, 0x4820C0E0, GetGraphDebug_, "GetGraphDebug", OUT_V0, 4 },
    { 0x80029BE0, 25, 0xFED91E8F, StoreImage_,    "StoreImage",    OUT_V0, 405 },
    { 0x80029C44, 49, 0xAE7F087A, MoveImage_,     "MoveImage",     OUT_V0, 222 },
    { 0x80029E58, 24, 0x8F7BC4EB, DrawPrim_,      "DrawPrim",      0,      133 },
    { 0x800298B8, 27, 0xCAEF5C98, DrawSync_,      "DrawSync",      OUT_V0, 97 },
    { 0x8002981C, 39, 0x3D07D3F6, SetDispMask_,   "SetDispMask",   0,      46 },
    { 0x8002C460, 11, 0x9C29AF92, gpu_memset_,    "gpu_memset",    0,      87 },
    { 0x8002E228,  4, 0x2CBCE371, GsGetActiveBuff_,   "GsGetActiveBuff",   OUT_V0, 4 },
    { 0x8002E34C,  6, 0x054D7E9F, SetGeomOffset_,     "SetGeomOffset",     0,      6 },
    { 0x8002E628, 31, 0xAC56F303, GsInitCoordinate2_, "GsInitCoordinate2", 0,      25 },
    { 0x8002E6D0, 12, 0x7ED1031E, GsSetLsMatrix_,     "GsSetLsMatrix",     0,      32 },
    { 0x80025630, 96, 0xF1D71ACC, ratan2_,            "ratan2",            OUT_V0, 16 },
    { 0x8002A184,298, 0xE51B9D17, PutDispEnv_,        "PutDispEnv",        OUT_V0, 300 },
    { 0x8002B848, 10, 0x95B07063, gpu_ctl_,           "gpu_ctl",           0,      10 },
    { 0x8002B8D4, 19, 0xBD2098C2, gpu_dma_list_,      "gpu_dma_list",      0,      19 },
    { 0x8002B044, 58, 0x66589C5B, gpu_clear_otag_,    "gpu_clear_otag",    OUT_V0, 84 },
    { 0x8002B12C,151, 0xBB8AEA4E, gpu_clear_,         "gpu_clear",         OUT_V0, 150 },
    { 0x8002B388,143, 0x93D73C10, gpu_load_image_,    "gpu_load_image",    OUT_V0, 150 },
    { 0x8002B5C4,161, 0xA1C28AB7, gpu_store_image_,   "gpu_store_image",   OUT_V0, 229 },
    { 0x8002E36C, 36, 0x533620CD, GsSetDrawBuffClip_,   "GsSetDrawBuffClip",   0, 497 },
    { 0x8002E4F4, 32, 0xCE5892BF, GsSetClip_,           "GsSetClip",           0, 493 },
    { 0x8002E238, 69, 0x23258297, GsSetDrawBuffOffset_, "GsSetDrawBuffOffset", 0, 503 },
    { 0x8002E3FC, 62, 0x2ACD102D, GsSetOffset_,         "GsSetOffset",         0, 501 },
    { 0x8002E574, 45, 0xA978FE5A, GsSwapDispBuff_,      "GsSwapDispBuff",      0, 1390 },
    { 0x8002E0EC, 79, 0xB5D6E531, GsSortClear_,         "GsSortClear",         0, 81 },
    { 0x8002EB20, 67, 0x8E90BCC8, MulMatrix_,           "MulMatrix",      OUT_V0, 67 },
    { 0x8002EC30, 67, 0x71B3DCEB, MulMatrix2_,          "MulMatrix2",     OUT_V0, 67 },
    { 0x8002E864, 33, 0x1FFA6AAC, GsMulCoord2_,         "GsMulCoord2",         0, 160 },
    { 0x8002E8E8, 33, 0xDF2F9F8D, GsMulCoord3_,         "GsMulCoord3",         0, 161 },
    { 0x8002E700, 39, 0x4DCDAF2B, GsSetLightMatrix_,    "GsSetLightMatrix",    0, 180 },
    { 0x8002BF40, 87, 0x13A87633, gpu_reset_,           "gpu_lib_reset",      OUT_V0, 63 },
    { 0x800293F8, 97, 0x936B83E2, ResetGraph_,          "ResetGraph",     OUT_V0, 1045 },
    { 0x8002B974,184, 0x9410054F, gpu_addque2_,         "gpu_addque2",    OUT_V0, 192 },
    { 0x8002C09C, 82, 0x4152C82E, gpu_sync_,            "gpu_sync",       OUT_V0, 77 },
    { 0x80029A4C, 37, 0xC909DB8F, ClearImage_,          "ClearImage",     OUT_V0, 344 },
    { 0x8002B884, 20, 0xA796382A, gpu_cwb_,             "gpu_cwb",        OUT_V0, 32 },
    { 0x8002C384, 55, 0xD967F765, gpu_version_,         "gpu_version",    OUT_V0, 20 },
    { 0x8002C504, 16, 0x836C4755, tmd_open_object_,     "tmd_open_object", OUT_V0, 97 },
    { 0x8002DC28, 30, 0xFF9CBF4D, GsInitGraph_,         "GsInitGraph",         0, 30 },
    { 0x800257B0, 26, 0x49DFF30B, install_exception_hook_, "install_exception_hook", 0, 1955 },
    { 0x8002DCA0, 92, 0x6E846929, GsInitGraph2_,        "GsInitGraph2",        0, 38942 },
    { 0x8002DE88,153, 0xC2E92B0B, gs_init_params_,      "gs_init_params",      0, 149 },
    { 0x8002C910,102, 0x2E4C8E11, tmd_get_object_,      "tmd_get_object", OUT_V0, 81 },
    { 0x8002C544,171, 0x553FD3CA, tmd_next_prim_,       "tmd_next_prim",  OUT_V0, 778 },
    { 0x800265B8,100, 0x1B5ACB68, tmd_sort_g3_,         "tmd_sort_g3",    OUT_V0, 1334 },
    { 0x80026BD4,120, 0xFB7CFF65, tmd_sort_g4_,         "tmd_sort_g4",    OUT_V0, 298 },
    { 0x80026FA0,104, 0xD50028F2, tmd_sort_ft4_,        "tmd_sort_ft4",   OUT_V0, 1506 },
    { 0x80027994,131, 0x3D856497, tmd_sort_gt4_,        "tmd_sort_gt4",   OUT_V0, 432 },
    { 0x80025198,257, 0x77186934, subdiv_gt3_,          "subdiv_gt3",     OUT_V0 | OUT_A0, 578 },
    { 0x80025190,  2, 0x1A4832D7, subdiv_gt3_top_,      "subdiv_gt3_top", OUT_V0 | OUT_A0 | (1u << 6) | (1u << 7), 1504 },
    { 0 } };
