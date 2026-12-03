/* Overlay MAIN_SEL.BIN (menus de sélection), suite : modèle 3D animé du rider (table d'objets de la libgs, parties
 * d'animation), lumières de la scène, rider débloqué suivant, textures de la tenue, panneau de l'élément choisi
 * (circuit / épreuve : nom, records qui défilent, pièces du cadre, modèle 3D de l'élément) et fondu d'une palette.
 *
 * Mêmes conventions que main_sel_a.c / main_sel_c.c : deux GsOT de 20 octets indexées par le tampon actif,
 * primitives remplies à la main (POLY_FT4 de 40 octets).
 *
 * Pas traduites : les boucles d'écran qui appellent 0x8005BFD0 (fin d'image : attend le GPU et la VSync) à chaque
 * image : 0x80064300 (présentation du rider qui tourne sur lui-même), 0x800650A8, 0x8006A998. */
#include "../game.h"

/* --- fonctions de l'exe */
#define GET_TPAGE           0x80028B0Cu   /* GetTPage(tp, abr, x, y) */
#define GET_CLUT            0x80028BDCu   /* GetClut(x, y) */
#define DRAW_SYNC           0x800298B8u
#define LOAD_IMAGE          0x80029B7Cu   /* LoadImage(rect, pixels) */
#define STORE_IMAGE         0x80029BE0u   /* StoreImage(rect, pixels) */
#define MOVE_IMAGE          0x80029C44u   /* MoveImage(rect, x, y) */
#define GS_GET_ACTIVE_BUFF  0x8002E228u   /* tampon actif (0 ou 1) */
#define ROT_MATRIX          0x8002077Cu   /* RotMatrix(rotation, m) */
#define TRANS_MATRIX        0x8002004Cu   /* TransMatrix(m, v) */
#define GS_SET_LS_MATRIX    0x8002E6D0u   /* GsSetLsMatrix(m) */
#define GS_SET_LIGHT_MATRIX 0x8002E700u   /* GsSetLightMatrix(m) */
#define GS_SET_FLAT_LIGHT   0x8002EF40u   /* GsSetFlatLight(id, &GsF_LIGHT) */
#define GS_SET_AMBIENT      0x8002F710u   /* GsSetAmbient(r, g, b) */
#define GS_GET_LS           0x80030268u   /* GsGetLs(coord, m) */
#define GS_SORT_OBJECT4     0x800329D8u   /* GsSortObject4(objet, ot, décalage, zone de travail) */
#define SPRINTF             0x80044D60u

/* --- fonctions de l'overlay */
#define MS_LOAD_TIM         0x8005DB60u   /* main_sel_load_tim (image TIM) */
#define DRAW_TEXT           0x8005E784u   /* main_sel_draw_text (ot, prim, texte, x, y, surligné, ?) */
#define MS_PANEL_BAR        0x80066BC8u   /* main_sel_panel_bar (ots, p, x, y, mode) */
#define MS_PANEL_FRAME      0x80066E3Cu   /* main_sel_panel_frame (ots, p, x, y, mode) */
#define MS_PANEL_BOX        0x80067280u   /* main_sel_panel_box (ots, p, x, y, mode) */
#define MS_PANEL_A1         0x80068234u   /* inconnues : contenu du panneau selon le mode (ots, p, y) */
#define MS_PANEL_A2         0x80068618u
#define MS_PANEL_B1         0x80068954u
#define MS_PANEL_B2         0x80068D8Cu
#define MS_PANEL_C1         0x800690C0u
#define MS_PANEL_C2         0x800692E8u
#define MS_RECORD_MARK      0x800694B4u   /* inconnue : marque posée à côté d'un record (ots, p, y) */
#define MS_ANIM_START       0x80064B60u   /* main_sel_anim_start (plus bas) */
#define MS_ITEM_RECORDS     0x80067678u   /* main_sel_item_records (plus bas) */
#define MS_PANEL_TAG        0x800674A4u   /* main_sel_panel_tag (plus bas) */
#define MS_RECORD_PIECES    0x80067EC8u   /* main_sel_record_pieces (plus bas) */
#define MS_DRAW_ITEM_MODEL  0x80069688u   /* main_sel_draw_item_model (plus bas) */
#define MS_SET_ITEM_LIGHTS  0x80069B4Cu   /* main_sel_set_item_lights (plus bas) */
#define MS_OBJ_TABLE_INIT   0x800750B0u   /* prépare la table d'objets (table, objets, coords, params, nombre) */
#define MS_ANIM_UPDATE      0x800751C0u   /* applique une image d'animation aux objets (image, données, table,
                                             ANIM_AFF4, tmd, mode) ; renvoie la suite des données */

/* --- variables (exe) */
#define GAME_MODE        0x80057420u   /* s32 : mode de jeu */
#define G_HIDDEN_OUTFIT  0x8005742Au   /* s16 : tenue cachée débloquée */
#define ITEMS_FLAG       0x8005742Eu   /* s16 : non nul : pas d'étiquette sous les records */
#define RIDERS_UNLOCKED  0x80057440u   /* u16 : bit i = rider i débloqué (7 riders) */
#define REC_MARK(k)      (0x80057448u + 2u * (k))   /* u16 : bit i = marque du record k de l'élément i */
#define REC_BASE         0x800579B0u   /* fiches de 192 octets par élément : +0 u32 temps, +0x24 s16, +0x48 s16 */
#define GS_PACKET_P      0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define GS_IDMATRIX      0x80059160u   /* MATRIX : matrice de départ (unité) */

/* --- variables (overlay) */
#define REF_A            0x8007A514u   /* s16[10] : valeurs de référence de chaque élément (« %5d ») */
#define REF_B            0x8007A528u   /* s16[10] : (« %2d.%1d ») */
#define REF_C            0x8007A53Cu   /* s16[10] : (« %2d.%1d ») */
#define REF_TIME         0x8007A550u   /* s16[10][3] : temps de référence (minutes, secondes, millièmes) */
#define FMT_5D           0x8007A58Cu   /* « %5d » */
#define FMT_DEC          0x8007A590u   /* « %2d.%1d » */
#define FMT_TIME         0x8007A598u   /* temps « m'ss'mmm » */
#define ANIM_AFF4        0x8007AFF4u   /* table passée à MS_ANIM_UPDATE (inconnue) */
#define ITEM_NAMES       0x8007B028u   /* u32[] : texte du nom de chaque élément */
#define ITEM_NAME_ALT    0x8007B068u   /* s16[] : nom à montrer (mode 0, autre élément que le premier) */
#define FADE_STEP        0x8007B07Cu   /* s16 : étape du fondu de palette (0..4 ; 5 = palette à relire) */
#define RIDER_CHAR       0x8007B310u   /* s16[] : personnage de chaque rider */
#define MS_COORD         0x8007B3B4u   /* GsCOORDINATE2 : repère du modèle (racine des objets) */
#define OBJ_TABLE        0x8007B404u   /* table d'objets (en-tête) */
#define OBJS             0x8007B410u   /* GsDOBJ2[30] : +4 repère, +8 TMD, +12 numéro (-1 : libre) */
#define OBJ_COORDS       0x8007B5F0u   /* GsCOORDINATE2[30] (+72 : repère parent) */
#define OBJ_PARAMS       0x8007BF50u   /* GsCOORD2PARAM[30] */
#define RIDER_POS        0x8007C400u   /* VECTOR : position du modèle du rider */
#define RIDER_ROT        0x8007C410u   /* SVECTOR : rotation du modèle du rider */
#define MS_PART_W1       0x8007C418u   /* s16[7][2] : nombre d'images de chaque partie d'animation */
#define MS_PART_W3       0x8007C434u   /* s16[7][2] : première image de chaque partie */
#define MS_PARTS         0x8007C450u   /* u32[7][2] : données de chaque partie d'animation */
#define MS_ANIM_A        0x8007C488u   /* u32[4][3] : 1re image TIM de chaque tenue */
#define MS_ANIM_B        0x8007C4B8u   /* u32[4][3] : 2e image TIM de chaque tenue */
#define MS_MODEL_TMD     0x8007C4E8u   /* u32[7] : TMD de chaque modèle */
#define ANIM_PTR         0x8007C53Cu   /* u32 : position dans les données de l'animation en cours */
#define ANIM_FRAME       0x8007C540u   /* s16 : image de l'animation en cours */
#define COUNT_UP         0x8007C54Cu   /* u32 : compteur des records qui défilent (+256 par image, 360000 au plus) */
#define PANEL_PRIM       0x8007C55Cu   /* u32 : primitive en cours (panneau) */
#define ITEM_SHOWN       0x8007C588u   /* s16 : élément montré dans le panneau */
#define ITEM_PREV        0x8007C58Cu   /* s16 : élément montré à l'image précédente */
#define MS_ITEM_FIRST    0x8007C594u   /* s16 : premier élément */
#define MS_ITEM_OBJ      0x8007C598u   /* u32 : GsDOBJ2[n] des modèles des éléments */
#define MS_ITEM_COORD    0x8007C59Cu   /* u32 : GsCOORDINATE2[n] (80 octets) */
#define MS_ITEM_LIGHTS   0x8007C5A0u   /* 3 lumières de 16 octets par élément */
#define ITEM_POS         0x8007C780u   /* VECTOR : position du modèle de l'élément */
#define ITEM_ROT         0x8007C790u   /* SVECTOR : rotation du modèle de l'élément */
#define PAL_SAVE         0x8007C798u   /* palette d'origine (lue en mémoire vidéo) */
#define PAL_WORK         0x8007CB98u   /* palette assombrie */

/* chaîne la primitive p en tête de l'entrée (off = octets) de la table d'ordre du tampon buf */
static void ot_add(u32 ots, s16 buf, u32 off, u32 p) {
    u32 ot = ots + (u32)(s32)buf * 20;
    u32 tag = rd32(ot + 4) + off;
    wr32(p, (rd32(p) & 0xff000000u) | (rd32(tag) & 0x00ffffffu));
    tag = rd32(ot + 4) + off;
    wr32(tag, (rd32(tag) & 0xff000000u) | (p & 0x00ffffffu));
}

/* appel avec des arguments 5 à 7 posés dans le cadre de pile déjà réservé (SP + 16…) */
static u32 call_stack(u32 fn, u32 a, u32 b, u32 c, u32 d, int n, u32 e, u32 f, u32 g) {
    if (n > 4) wr32(SP + 16, e);
    if (n > 5) wr32(SP + 20, f);
    if (n > 6) wr32(SP + 24, g);
    return CALL4(fn, a, b, c, d);
}
static u32 sx(u32 v) { return (u32)(s32)(s16)v; }   /* argument s16 étendu */
static u32 umin(u32 v, u32 lim) { return v < lim ? v : lim; }

/* ======================================================================================================== */
/* 0x80063E7C : rider débloqué suivant (dir < 0) ou précédent (dir >= 0) de rider, parmi les riders débloqués ; selon
 * le mode, la liste fait le tour (modes 2 à 5 et 8 : tous ; mode 7 : sans le rider 6 ; autres : les quatre premiers) */
static u32 main_sel_next_rider(u32 rider, u32 dir) {
    SP -= 16;
    u32 list = SP;                                   /* s16[7] : riders débloqués, puis -1 */
    s32 n = 0, k = 0;
    for (s32 i = 0; i < 7; i++) {
        wr16(list + 2 * i, 0xffff);
        if ((rd16(RIDERS_UNLOCKED) >> i) & 1) wr16(list + 2 * n++, (u16)i);
    }
    while (rds16(list + 2 * k) != (s16)rider) k++;
    s32 mode = rds32(GAME_MODE);
    int all = mode == 2 || mode == 8 || mode == 5 || mode == 3 || mode == 4;
    if ((s16)dir >= 0) {
        k--;
        if (k < 0) {
            if (all || mode == 7) {                  /* le dernier débloqué */
                k = 6;
                while (rds16(list + 2 * k) <= 0) k--;
                if (mode == 7 && rds16(list + 2 * k) == 6) k--;
            } else
                k = 3;
        }
    } else {
        k++;
        if (all) {
            if (k >= 7) k = 0;
            if (rds16(list + 2 * k) < 0) k = 0;
        } else if (mode == 7) {
            if (rds16(list + 2 * k) == 6) k = 0;
            if (rds16(list + 2 * k) < 0) k = 0;
        } else if (k >= 4)
            k = 0;
    }
    s16 r = rds16(list + 2 * k);
    SP += 16;
    return (u32)(s32)r;
}

/* 0x800640AC : charge les deux images TIM de la tenue choisie (sel[0], sel[1]) du personnage ch, puis fait tourner
 * sel[0] fois les trois blocs 48 x 32 de sa texture en mémoire vidéo (x = 512 + 64 ch, y 160 -> 224 -> 192 -> 160) ;
 * pas de rotation pour la tenue cachée des personnages 2 et 3 (hors mode 0) */
static void main_sel_rider_textures(u32 sel, u32 ch_) {
    SP -= 6192;
    s32 ch = (s16)ch_;
    CALL1(MS_LOAD_TIM, rd32(MS_ANIM_A + 12 * (u32)ch + 4 * (u32)(s32)rds16(sel)));
    CALL1(MS_LOAD_TIM, rd32(MS_ANIM_B + 12 * (u32)ch + 4 * (u32)(s32)rds16(sel + 2)));
    if (!(rds16(G_HIDDEN_OUTFIT) != 0 && rd32(GAME_MODE) != 0 && (u16)(ch_ - 2) < 2)) {
        u32 rect = SP + 6160, pix = SP + 16;
        u32 x = (u32)(ch * 64 + 512);
        wr16(rect, (u16)x); wr16(rect + 4, 48); wr16(rect + 6, 32);
        for (s32 i = 0; i < rds16(sel); i++) {
            wr16(rect + 2, 160); CALL2(STORE_IMAGE, rect, pix);
            wr16(rect + 2, 192); CALL3(MOVE_IMAGE, rect, x, 160);
            wr16(rect + 2, 224); CALL3(MOVE_IMAGE, rect, x, 192);
            CALL2(LOAD_IMAGE, rect, pix);
        }
    }
    SP += 6192;
}

/* 0x80064234 : trois lumières plates (dessus, face, dessous : gris 96, 64, 32) et lumière ambiante 2048 */
static void main_sel_set_lights(void) {
    static const s32 vy[3] = { 1, 0, -1 };
    static const u8 grey[3] = { 96, 64, 32 };
    SP -= 80;
    u32 l = SP + 16;                                 /* GsF_LIGHT[3] : vx, vy, vz, r, g, b */
    for (int i = 0; i < 3; i++) {
        wr32(l + 16 * i, 0); wr32(l + 16 * i + 4, (u32)vy[i]); wr32(l + 16 * i + 8, 1);
        wr8(l + 16 * i + 12, grey[i]); wr8(l + 16 * i + 13, grey[i]); wr8(l + 16 * i + 14, grey[i]);
    }
    for (u32 i = 0; i < 3; i++) CALL2(GS_SET_FLAT_LIGHT, i, l + 16 * i);
    CALL3(GS_SET_AMBIENT, 2048, 2048, 2048);
    SP += 80;
}

/* 0x80064B60 : commence la partie d'animation part (0 ou 1) du personnage ch */
static void main_sel_anim_start(u32 ch_, u32 part_) {
    u32 ch = (u32)(s32)(s16)ch_, part = (u32)(s32)(s16)part_;
    wr32(ANIM_PTR, rd32(MS_PARTS + 8 * ch + 4 * part) + 8);
    wr16(ANIM_FRAME, rd16(MS_PART_W3 + 4 * ch + 2 * part));
}

/* 0x80064A08 : prépare le modèle animé du personnage ch : table de 30 objets, première image de l'animation, objet
 * racine (le premier sans parent) accroché au repère MS_COORD, partie d'animation 0 */
static void main_sel_model_init(u32 ch_) {
    SP -= 48;
    s32 ch = (s16)ch_;
    call_stack(MS_OBJ_TABLE_INIT, OBJ_TABLE, OBJS, OBJ_COORDS, OBJ_PARAMS, 5, 30, 0, 0);
    call_stack(MS_ANIM_UPDATE, 0, rd32(MS_PARTS + 8 * (u32)ch) + 8, OBJ_TABLE, ANIM_AFF4, 6,
               rd32(MS_MODEL_TMD + 4 * (u32)ch) + 4, 0, 0);
    u32 root = 0;
    for (u32 i = 0; i < 30; i++)
        if (rd32(OBJS + 16 * i + 12) != 0xffffffffu && rd32(rd32(OBJS + 16 * i + 4) + 72) == 0) { root = i; break; }
    wr32(rd32(OBJS + 16 * root + 4) + 72, MS_COORD);
    CALL2(MS_ANIM_START, (u32)ch, 0);
    SP += 48;
}

/* 0x80064BC4 : dessine le modèle 3D du personnage ch (position pos, rotation rot) ; si still est nul, avance d'abord
 * l'animation (partie part) d'une image et renvoie 1 tant qu'elle n'est pas finie (0 à la dernière image, qui reste) */
static u32 main_sel_draw_rider_model(u32 ots, u32 ch_, u32 part_, u32 still, u32 pos, u32 rot) {
    SP -= 96;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    s32 ch = (s16)ch_, part = (s16)part_;
    if ((still & 0xffff) == 0)
        wr32(ANIM_PTR, call_stack(MS_ANIM_UPDATE, sx(rd16(ANIM_FRAME)), rd32(ANIM_PTR), OBJ_TABLE, ANIM_AFF4, 6,
                                  rd32(MS_MODEL_TMD + 4 * (u32)ch) + 4, 2, 0));
    u32 m = SP + 24;                                 /* MATRIX */
    for (u32 k = 0; k < 32; k += 4) wr32(m + k, rd32(GS_IDMATRIX + k));
    CALL2(ROT_MATRIX, rot, m);
    for (u32 k = 0; k < 32; k += 4) wr32(MS_COORD + 4 + k, rd32(m + k));
    wr32(MS_COORD + 24, rd32(pos)); wr32(MS_COORD + 28, rd32(pos + 4)); wr32(MS_COORD + 32, rd32(pos + 8));
    wr32(MS_COORD, 0);
    u32 ot = ots + (u32)(s32)buf * 20;
    for (u32 i = 0; i < 30; i++) {
        u32 obj = OBJS + 16 * i;
        wr32(rd32(obj + 4), 0);                      /* repère à recalculer */
        if (rd32(obj + 12) == 0xffffffffu || rd32(obj + 8) == 0) continue;
        CALL2(GS_GET_LS, rd32(obj + 4), m);
        CALL1(GS_SET_LS_MATRIX, m);
        CALL1(GS_SET_LIGHT_MATRIX, m);
        CALL4(GS_SORT_OBJECT4, obj, ot, 1, 0x1F800000u);
    }
    u32 r = 0;
    if ((still & 0xffff) == 0) {
        u16 f = rd16(ANIM_FRAME);
        wr16(ANIM_FRAME, (u16)(f + 1));
        u32 o = 4 * (u32)ch + 2 * (u32)part;
        if ((s32)(s16)(f + 1) == rds16(MS_PART_W3 + o) + rds16(MS_PART_W1 + o)) wr16(ANIM_FRAME, f);
        else r = 1;
    }
    SP += 96;
    return r;
}

/* ======================================================================================================== */
static u32 item_name(s32 i) { return rd32(ITEM_NAMES + 4 * (u32)i); }

/* 0x800667A4 : panneau de l'élément choisi (circuit, épreuve…) en hauteur y : cadre (si framed), bandeau, boîte,
 * nom de l'élément, contenu selon le mode, puis son modèle 3D ; renvoie la primitive suivante */
static u32 main_sel_item_panel(u32 ots, u32 p, u32 y, u32 mode, u32 framed) {
    SP -= 56;
    if ((s16)framed != 0) p = call_stack(MS_PANEL_FRAME, ots, p, 8, sx(y + 16), 5, 10, 0, 0);
    p = call_stack(MS_PANEL_BAR, ots, p, 3, sx(y + 15), 5, 10, 0, 0);
    p = call_stack(MS_PANEL_BOX, ots, p, 83, sx(y + 23), 5, 10, 0, 0);
    u32 ys = sx(y), ty = sx(y + 80);
    s32 shown = rds16(ITEM_SHOWN);
    switch ((s16)mode) {
    case 0:
        if (shown == rds16(MS_ITEM_FIRST)) {
            p = call_stack(DRAW_TEXT, ots, p, item_name(shown), 16, 7, ty, 1, 1);
            p = CALL3(MS_ITEM_RECORDS, ots, p, ys);
            p = CALL3(MS_RECORD_PIECES, ots, p, ys);
        } else {
            s32 alt = rds16(ITEM_NAME_ALT + 2 * (u32)(s32)rds16(MS_ITEM_FIRST));
            p = call_stack(DRAW_TEXT, ots, p, item_name(alt), 16, 7, ty, 1, 1);
            p = CALL3(MS_PANEL_A1, ots, p, ys);
            p = CALL3(MS_PANEL_A2, ots, p, ys);
        }
        break;
    case 2: case 3: case 4:
        p = call_stack(DRAW_TEXT, ots, p, item_name(shown), 16, 7, ty, 1, 1);
        p = CALL3(MS_ITEM_RECORDS, ots, p, ys);
        p = CALL3(MS_RECORD_PIECES, ots, p, ys);
        if (rds16(ITEMS_FLAG) == 0) p = CALL3(MS_PANEL_TAG, ots, p, ys);
        break;
    case 5:
        p = call_stack(DRAW_TEXT, ots, p, item_name(shown), 16, 7, ty, 1, 1);
        p = CALL3(MS_PANEL_A1, ots, p, ys);
        p = CALL3(MS_PANEL_A2, ots, p, ys);
        p = CALL3(MS_PANEL_TAG, ots, p, ys);
        break;
    case 7:
        p = call_stack(DRAW_TEXT, ots, p, item_name(shown), 16, 7, ty, 1, 1);
        p = CALL3(MS_PANEL_B1, ots, p, ys);
        p = CALL3(MS_PANEL_B2, ots, p, ys);
        p = CALL3(MS_PANEL_TAG, ots, p, ys);
        break;
    case 8:
        p = call_stack(DRAW_TEXT, ots, p, item_name(shown), 16, 7, ty, 1, 1);
        p = CALL3(MS_PANEL_C1, ots, p, ys);
        p = CALL3(MS_PANEL_C2, ots, p, ys);
        break;
    default:
        break;
    }
    wr32(GS_PACKET_P, p);
    CALL3(MS_DRAW_ITEM_MODEL, ots, ITEM_POS, ITEM_ROT);
    SP += 56;
    return rd32(GS_PACKET_P);
}

/* 0x800674A4 : étiquette du panneau (40 x 16, page 384,0, palette 864,466) en (90, y + 80), au fond de la table
 * d'ordre (entrée 8188) ; renvoie la primitive suivante */
static u32 main_sel_panel_tag(u32 ots, u32 p, u32 y) {
    SP -= 40;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    wr32(PANEL_PRIM, p);
    wr8(p + 3, 9); wr8(p + 7, 0x2C);
    wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 384, 0));
    wr16(p + 14, (u16)CALL2(GET_CLUT, 864, 466));
    wr8(p + 12, 208); wr8(p + 13, 100); wr8(p + 20, 248); wr8(p + 21, 100);
    wr8(p + 28, 208); wr8(p + 29, 116); wr8(p + 36, 248); wr8(p + 37, 116);
    wr16(p + 8, 90);  wr16(p + 10, (u16)(y + 80)); wr16(p + 16, 130); wr16(p + 18, (u16)(y + 80));
    wr16(p + 24, 90); wr16(p + 26, (u16)(y + 96)); wr16(p + 32, 130); wr16(p + 34, (u16)(y + 96));
    wr8(p + 4, 127); wr8(p + 5, 127); wr8(p + 6, 127);
    ot_add(ots, buf, 32752, p);
    SP += 40;
    return p + 40;
}

/* écrit le temps t (millièmes) en « m'ss'mmm » dans le tampon txt */
static void format_time(u32 txt, u32 t) {
    u32 min = t / 60000, sec = t / 1000;
    call_stack(SPRINTF, txt, FMT_TIME, sx(min), sx(sec - min * 60), 5, sx(t - sec * 1000), 0, 0);
}
/* écrit v (s16) en « dizaines.unités » (« %2d.%1d ») */
static void format_dec(u32 txt, u32 v) {
    s32 a = (s16)v, q = a / 10;
    CALL4(SPRINTF, txt, FMT_DEC, sx((u32)q), sx((u32)(a - q * 10)));
}

/* 0x80067678 : records de l'élément montré, qui défilent depuis 0 (COUNT_UP, remis à zéro quand l'élément change) :
 * trois valeurs de référence, le temps record, deux autres records (avec leur marque), le temps de référence ;
 * renvoie la primitive suivante */
static u32 main_sel_item_records(u32 ots, u32 p, u32 y) {
    SP -= 232;
    u32 txt = SP + 32;                               /* tampon du texte */
    s32 item = rds16(ITEM_SHOWN);
    if (rds16(ITEM_PREV) != item) { wr32(COUNT_UP, 0); wr16(ITEM_PREV, (u16)item); }
    u32 i2 = 2 * (u32)item, rec = REC_BASE + 192 * (u32)item;

    CALL3(SPRINTF, txt, FMT_5D, sx(umin(sx(rd16(REF_A + i2)), rd32(COUNT_UP) * 3)));
    p = call_stack(DRAW_TEXT, ots, p, txt, 256, 7, sx(y + 23), 1, 1);
    format_dec(txt, umin(sx(rd16(REF_B + i2)), rd32(COUNT_UP) >> 3));
    p = call_stack(DRAW_TEXT, ots, p, txt, 264, 7, sx(y + 43), 1, 1);
    format_dec(txt, umin(sx(rd16(REF_C + i2)), rd32(COUNT_UP) / 9));
    p = call_stack(DRAW_TEXT, ots, p, txt, 264, 7, sx(y + 63), 1, 1);

    format_time(txt, umin(rd32(rec), rd32(COUNT_UP) * 70));
    p = call_stack(DRAW_TEXT, ots, p, txt, 245, 7, sx(y + 111), 1, 1);
    if ((rd16(REC_MARK(0)) >> (item & 31)) & 1) p = CALL3(MS_RECORD_MARK, ots, p, sx(y + 111));

    CALL3(SPRINTF, txt, FMT_5D, sx(umin(sx(rd16(rec + 0x24)), rd32(COUNT_UP) * 2)));
    p = call_stack(DRAW_TEXT, ots, p, txt, 251, 7, sx(y + 128), 1, 1);
    if ((rd16(REC_MARK(1)) >> (item & 31)) & 1) p = CALL3(MS_RECORD_MARK, ots, p, sx(y + 128));

    CALL3(SPRINTF, txt, FMT_5D, sx(umin(sx(rd16(rec + 0x48)), rd32(COUNT_UP) * 2)));
    p = call_stack(DRAW_TEXT, ots, p, txt, 251, 7, sx(y + 146), 1, 1);
    if ((rd16(REC_MARK(2)) >> (item & 31)) & 1) p = CALL3(MS_RECORD_MARK, ots, p, sx(y + 146));

    u32 d = REF_TIME + 6 * (u32)item;
    u32 ref = sx(rd16(d)) * 60000 + sx(rd16(d + 2)) * 1000 + sx(rd16(d + 4));
    format_time(txt, umin(ref, rd32(COUNT_UP) * 70));
    p = call_stack(DRAW_TEXT, ots, p, txt, 227, 7, sx(y + 184), 1, 1);

    u32 c = rd32(COUNT_UP) + 256;
    wr32(COUNT_UP, c > 360000 ? 360000 : c);
    SP += 232;
    return p;
}

/* 0x80067EC8 : trois pièces du cadre des records (104 de large, page 384,0, palettes 768/800/816,468) en x = 48,
 * y + (-112, -42, 38), au fond de la table d'ordre (entrée 8188) ; renvoie la primitive suivante */
static u32 main_sel_record_pieces(u32 ots, u32 p, u32 y) {
    static const s16 cx[3] = { 768, 800, 816 }, v[3] = { 0, 70, 150 }, h[3] = { 70, 80, 34 }, py[3] = { -112, -42, 38 };
    const u32 u = 0, w = 104, px = 48;
    SP -= 136;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    for (int i = 0; i < 3; i++) {
        wr32(PANEL_PRIM, p);
        wr8(p + 3, 9); wr8(p + 7, 0x2C);
        wr16(p + 22, (u16)CALL4(GET_TPAGE, 0, 0, 384, 0));
        wr16(p + 14, (u16)CALL2(GET_CLUT, (u32)(s32)cx[i], 468));
        wr8(p + 12, (u8)u);       wr8(p + 13, (u8)v[i]);
        wr8(p + 20, (u8)(u + w)); wr8(p + 21, (u8)v[i]);
        wr8(p + 28, (u8)u);       wr8(p + 29, (u8)(v[i] + h[i]));
        wr8(p + 36, (u8)(u + w)); wr8(p + 37, (u8)(v[i] + h[i]));
        u32 y0 = (u32)py[i] + y, y1 = y + (u32)py[i] + (u32)h[i];
        wr16(p + 8, (u16)px);        wr16(p + 10, (u16)y0);
        wr16(p + 16, (u16)(px + w)); wr16(p + 18, (u16)y0);
        wr16(p + 24, (u16)px);       wr16(p + 26, (u16)y1);
        wr16(p + 32, (u16)(px + w)); wr16(p + 34, (u16)y1);
        wr8(p + 4, 127); wr8(p + 5, 127); wr8(p + 6, 127);
        ot_add(ots, buf, 32752, p);
        p += 40;
    }
    SP += 136;
    return p;
}

/* 0x80069B4C : trois lumières plates lights[0..2] et lumière ambiante 4096 / n */
static void main_sel_set_item_lights(u32 lights, u32 n) {
    SP -= 32;
    for (u32 i = 0; i < 3; i++) CALL2(GS_SET_FLAT_LIGHT, i, lights + 16 * i);
    u32 a = (u32)(4096 / (s32)(s16)n);              /* n nul : break 7 dans le code d'origine (jamais vu) */
    CALL3(GS_SET_AMBIENT, a, a, a);
    SP += 32;
}

/* 0x80069688 : dessine le modèle 3D de l'élément montré (position pos, rotation rot), avec ses lumières */
static void main_sel_draw_item_model(u32 ots, u32 pos, u32 rot) {
    SP -= 104;
    s16 buf = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    u32 item = (u32)(rds16(ITEM_SHOWN) - rds16(MS_ITEM_FIRST));
    CALL2(MS_SET_ITEM_LIGHTS, MS_ITEM_LIGHTS + 48 * item, 4);
    u32 m = SP + 16, ls = SP + 48;                   /* MATRIX du modèle, MATRIX locale -> écran */
    for (u32 k = 0; k < 32; k += 4) wr32(m + k, rd32(GS_IDMATRIX + k));
    CALL2(ROT_MATRIX, rot, m);
    CALL2(TRANS_MATRIX, m, pos);
    u32 coord = rd32(MS_ITEM_COORD) + 80 * item;
    for (u32 k = 0; k < 32; k += 4) wr32(coord + 4 + k, rd32(m + k));
    wr32(coord, 0);
    CALL2(GS_GET_LS, coord, ls);
    CALL1(GS_SET_LS_MATRIX, ls);
    CALL1(GS_SET_LIGHT_MATRIX, ls);
    CALL4(GS_SORT_OBJECT4, rd32(MS_ITEM_OBJ) + 16 * item, ots + (u32)(s32)buf * 20, 1, 0x1F800000u);
    SP += 104;
}

/* une composante (masque mask) de la couleur c, rapprochée de target de k quarts de l'écart */
static u32 fade_part(u32 c, u32 mask, u32 target, s32 k) {
    u32 v = c & mask;
    s32 d = (s32)(target - v) / 4;
    if (k > 0) v += (u32)k * (u32)d;
    return v & mask;
}

/* 0x8006986C : une étape du fondu de la palette (ligne 454, x 768..1023) : à l'étape 0 la palette est relue en
 * mémoire vidéo ; chaque couleur non nulle va vers (r 0, v 16, b 0) de k quarts (k = étape, ou 4 - étape si dir = 1) ;
 * après la 5e étape la palette d'origine est remise et la fonction renvoie 0, sinon dir */
static u32 main_sel_fade_palette(u32 dir) {
    SP -= 40;
    u32 rect = SP + 16;
    wr16(rect, 768); wr16(rect + 2, 454); wr16(rect + 4, 256); wr16(rect + 6, 1);
    if (rds16(FADE_STEP) == 5) {
        CALL2(STORE_IMAGE, rect, PAL_SAVE);
        CALL1(DRAW_SYNC, 0);
        wr16(FADE_STEP, 0);
    }
    s32 k = (s16)((s16)dir == 1 ? (u16)(4 - rd16(FADE_STEP)) : rd16(FADE_STEP));
    for (u32 i = 0; i < 256; i++) {
        u32 dst = PAL_WORK + 4 * i, src = PAL_SAVE + 4 * i;
        wr32(dst, 0);
        for (u32 sh = 0; sh < 32; sh += 16) {        /* les deux couleurs 16 bits du mot */
            u32 c = rd32(src) << sh;
            if ((c & 0xffff0000u) == 0) continue;
            u32 out = fade_part(c, 0x7C000000u, 0, k) | fade_part(c, 0x03E00000u, 0x02000000u, k) |
                      fade_part(c, 0x001F0000u, 0, k);
            wr32(dst, rd32(dst) | (out >> sh));
        }
    }
    u16 step = (u16)(rd16(FADE_STEP) + 1);
    wr16(FADE_STEP, step);
    u32 r;
    if ((s16)step >= 5) { CALL2(LOAD_IMAGE, rect, PAL_SAVE); r = 0; }
    else { CALL2(LOAD_IMAGE, rect, PAL_WORK); r = dir; }
    SP += 40;
    return sx(r);
}

static void main_sel_next_rider_(void)       { V0 = main_sel_next_rider(A0, A1); }
static void main_sel_rider_textures_(void)   { main_sel_rider_textures(A0, A1); }
static void main_sel_set_lights_(void)       { main_sel_set_lights(); }
static void main_sel_anim_start_(void)       { main_sel_anim_start(A0, A1); }
static void main_sel_model_init_(void)       { main_sel_model_init(A0); }
static void main_sel_draw_rider_model_(void) { V0 = main_sel_draw_rider_model(A0, A1, A2, A3, game_arg(4), game_arg(5)); }
static void main_sel_item_panel_(void)       { V0 = main_sel_item_panel(A0, A1, A2, A3, game_arg(4)); }
static void main_sel_panel_tag_(void)        { V0 = main_sel_panel_tag(A0, A1, A2); }
static void main_sel_item_records_(void)     { V0 = main_sel_item_records(A0, A1, A2); }
static void main_sel_record_pieces_(void)    { V0 = main_sel_record_pieces(A0, A1, A2); }
static void main_sel_set_item_lights_(void)  { main_sel_set_item_lights(A0, A1); }
static void main_sel_draw_item_model_(void)  { main_sel_draw_item_model(A0, A1, A2); }
static void main_sel_fade_palette_(void)     { V0 = main_sel_fade_palette(A0); }

const GameFn game_main_sel_d[] = {
    { 0x80063E7C, 140, 0xC8A3DFA6, main_sel_next_rider_,       "main_sel_next_rider",       OUT_V0, 190 },
    { 0x800640AC,  98, 0xAF158BC0, main_sel_rider_textures_,   "main_sel_rider_textures",   0,      1948 },
    { 0x80064234,  51, 0xB5C6D2C7, main_sel_set_lights_,       "main_sel_set_lights",       0,      787 },
    { 0x80064A08,  86, 0x13C4BCD7, main_sel_model_init_,       "main_sel_model_init",       0,      57544 },
    { 0x80064B60,  25, 0xE63C6A5D, main_sel_anim_start_,       "main_sel_anim_start",       0,      25 },
    { 0x80064BC4, 181, 0x76129DB0, main_sel_draw_rider_model_, "main_sel_draw_rider_model", OUT_V0, 64975 },
    { 0x800667A4, 265, 0x5CC583D6, main_sel_item_panel_,       "main_sel_item_panel",       OUT_V0, 61308 },
    { 0x800674A4, 117, 0x200B0FFB, main_sel_panel_tag_,        "main_sel_panel_tag",        OUT_V0, 176 },
    { 0x80067678, 532, 0xF82DD1A0, main_sel_item_records_,     "main_sel_item_records",     OUT_V0, 14469 },
    { 0x80067EC8, 219, 0x210A6CEF, main_sel_record_pieces_,    "main_sel_record_pieces",    OUT_V0, 672 },
    { 0x80069688, 121, 0x45AC77FB, main_sel_draw_item_model_,  "main_sel_draw_item_model",  0,      44522 },
    { 0x8006986C, 184, 0x2383E8BA, main_sel_fade_palette_,     "main_sel_fade_palette",     OUT_V0, 36193 },
    { 0x80069B4C,  45, 0xDF777472, main_sel_set_item_lights_,  "main_sel_set_item_lights",  0,      777 },
    { 0 } };
