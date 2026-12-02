/* Bibliothèque graphique de Sony (libgpu), telle que liée dans l'exe de Cool Boarders 2 (SCES_009.92).
 * Les noms viennent des messages de débogage de la bibliothèque (« ClearOTagR(%08x,%d)... »). */
#include "../game.h"

/* variables de la libgpu (exe) */
#define GPU_TABLE    0x8004E388u   /* pointeur vers la table des fonctions bas niveau (file d'attente, effacements…) */
#define GPU_PRINTF   0x8004E38Cu   /* pointeur vers la fonction d'affichage des messages (printf) */
#define GPU_TYPE     0x8004E390u   /* u8 : type de GPU */
#define GPU_DEBUG    0x8004E392u   /* u8 : niveau de débogage (SetGraphDebug) */
#define GPU_VRAM_W   0x8004E394u   /* s16 : largeur de la mémoire vidéo (1024) */
#define GPU_VRAM_H   0x8004E396u   /* s16 : hauteur (512) */
#define GPU_OT_END   0x8004E44Cu   /* primitive vide qui termine toute table d'ordre */
#define GPU_ALARM    0x8004E4A8u   /* VSync limite pour l'attente du GPU (« GPU timeout ») */
#define GPU_ALARM_N  0x8004E4ACu
/* fonctions bas niveau (table GPU_TABLE) */
#define GT_ADDQUE2   0x08          /* ajoute une commande à la file du GPU (fonction, argument, taille, données) */
#define GT_OTAG_CMD  0x18          /* commande « dessiner une table d'ordre » */
#define GT_LOAD_CMD  0x20          /* commande « envoyer une image » */
#define GT_CLEAR_OT  0x2C          /* efface une table d'ordre à l'envers (par le DMA 6) */
/* chaînes de la libgpu (exe) */
#define S_BAD_RECT   0x800114E0u   /* "%s:bad RECT" */
#define S_RECT_NAME  0x80011500u   /* "%s:" */
#define S_RECT       0x800114ECu   /* "(%d,%d)-(%d,%d)" */
#define S_LOADIMAGE  0x80011510u   /* "LoadImage" */
#define S_CLEAROTAG  0x80011534u   /* "ClearOTag(%08x,%d)..." */
#define S_CLEAROTAGR 0x8001154Cu   /* "ClearOTagR(%08x,%d)..." */
#define S_DRAWOTAG   0x80011564u   /* "DrawOTag(%08x)..." */
#define VSYNC        0x8003BE30u

static u32 gpu_fn(u32 off) { return rd32(rd32(GPU_TABLE) + off); }

/* 0x800297A0 */
static u32 GetGraphType(void) { return rd8(GPU_TYPE); }

/* 0x80029924 : vérifie un rectangle de la mémoire vidéo (au niveau de débogage 1 : seulement s'il déborde ; au
 * niveau 2 : toujours affiché) */
static void checkRECT(u32 name, u32 rect) {
    s16 x = rds16(rect), y = rds16(rect + 2), w = rds16(rect + 4), h = rds16(rect + 6);
    u32 fmt;
    switch (rd8(GPU_DEBUG)) {
    case 1: {
        s16 vw = rds16(GPU_VRAM_W), vh = rds16(GPU_VRAM_H);
        if (w <= vw && x + w <= vw && y <= vh && y + h <= vh && w > 0 && x >= 0 && y >= 0 && h > 0) return;
        fmt = S_BAD_RECT;
        break;
    }
    case 2: fmt = S_RECT_NAME; break;
    default: return;
    }
    CALL2(rd32(GPU_PRINTF), fmt, name);
    SP -= 32;                                   /* 5e argument sur la pile */
    wr32(SP + 16, (u32)(s32)h);
    CALL4(rd32(GPU_PRINTF), S_RECT, (u32)(s32)x, (u32)(s32)y, (u32)(s32)w);
    SP += 32;
}

/* 0x80029B7C : envoie une image en mémoire vidéo (rect : x, y, w, h ; p : pixels en RAM) */
static u32 LoadImage(u32 rect, u32 p) {
    checkRECT(S_LOADIMAGE, rect);
    return CALL4(gpu_fn(GT_ADDQUE2), gpu_fn(GT_LOAD_CMD), rect, 8, p);
}

/* 0x80029D08 : prépare une table d'ordre de n entrées, chaînées dans l'ordre ; renvoie la dernière */
static u32 ClearOTag(u32 ot, u32 n) {
    if (rd8(GPU_DEBUG) >= 2) CALL3(rd32(GPU_PRINTF), S_CLEAROTAG, ot, n);
    u32 p = ot;
    for (; --n; p += 4) wr32(p, (p + 4) & 0x00ffffff);
    wr32(p, GPU_OT_END & 0x00ffffff);
    return p;
}

/* 0x80029DC0 : même chose à l'envers (chaînée de la fin vers le début, par le DMA) ; renvoie ot */
static u32 ClearOTagR(u32 ot, u32 n) {
    if (rd8(GPU_DEBUG) >= 2) CALL3(rd32(GPU_PRINTF), S_CLEAROTAGR, ot, n);
    CALL2(gpu_fn(GT_CLEAR_OT), ot, n);
    wr32(ot, GPU_OT_END & 0x00ffffff);
    return ot;
}

/* 0x80029EB8 : fait dessiner une table d'ordre (mise en file) */
static u32 DrawOTag(u32 p) {
    if (rd8(GPU_DEBUG) >= 2) CALL2(rd32(GPU_PRINTF), S_DRAWOTAG, p);
    return CALL4(gpu_fn(GT_ADDQUE2), gpu_fn(GT_OTAG_CMD), p, 0, 0);
}

/* 0x8002C1E4 : arme le délai d'attente du GPU (240 VBlank) */
static void set_alarm(void) {
    wr32(GPU_ALARM, CALL1(VSYNC, (u32)-1) + 240);
    wr32(GPU_ALARM_N, 0);
}

static void GetGraphType_(void) { V0 = GetGraphType(); }
static void checkRECT_(void)    { checkRECT(A0, A1); }
static void LoadImage_(void)    { V0 = LoadImage(A0, A1); }
static void ClearOTag_(void)    { V0 = ClearOTag(A0, A1); }
static void ClearOTagR_(void)   { V0 = ClearOTagR(A0, A1); }
static void DrawOTag_(void)     { V0 = DrawOTag(A0); }
static void set_alarm_(void)    { set_alarm(); }

const GameFn game_libgpu[] = {
    { 0x800297A0,  4, 0xA41B5E7F, GetGraphType_, "GetGraphType", OUT_V0, 4 },
    { 0x80029924, 74, 0xF62E1851, checkRECT_,    "checkRECT",    0,      19 },
    { 0x80029B7C, 25, 0xABA3FB7F, LoadImage_,    "LoadImage",    OUT_V0, 335 },
    { 0x80029D08, 46, 0x0E907F22, ClearOTag_,    "ClearOTag",    OUT_V0, 25 },
    { 0x80029DC0, 38, 0x647D029E, ClearOTagR_,   "ClearOTagR",   OUT_V0, 114 },
    { 0x80029EB8, 29, 0xD5C33B52, DrawOTag_,     "DrawOTag",     OUT_V0, 178 },
    { 0x8002C1E4, 13, 0x5FABB5EE, set_alarm_,    "set_alarm",    0,      39 },
    { 0 } };
