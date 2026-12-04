/* Overlay MODE_SEL.BIN (écran de choix du mode) : restes de la troisième campagne : fin d'une image du menu
 * (manettes, VSync, échange des tampons de la libgs, échange par le câble de liaison). */
#include "../game.h"

/* ------------------------------------------------------------------ fonctions de l'exe */
#define LINK_RESET      0x8001BFD4u   /* link_reset (main) : après un échange par câble sans liaison */
#define FNT_FLUSH       0x80028414u   /* FntFlush(id) : affiche le texte de la police de débogage */
#define DRAW_SYNC       0x800298B8u   /* DrawSync(mode) */
#define GS_SORT_CLEAR   0x8002E0ECu   /* GsSortClear(r, g, b, ot) */
#define GS_GET_ACTIVE_BUFF 0x8002E228u /* numéro du tampon actif (0/1) */
#define GS_SWAP_DISP_BUFF 0x8002E574u
#define GS_DRAW_OT      0x8002F758u   /* GsDrawOt(ot) */
#define GS_CLEAR_OT     0x8002F77Cu   /* GsClearOt(offset, point, ot) */
#define GS_SET_WORK_BASE 0x8002F820u  /* GsSetWorkBase(p) : zone où écrire les primitives */
#define VSYNC           0x8003BE30u   /* VSync(mode) : n > 1 attend n VBlank */

/* ------------------------------------------------------------------ fonctions de l'overlay */
#define MODE_SEL_READ_PADS 0x8005CCE4u /* mode_sel_read_pads (mode_sel_a.c) */
#define LINK_EXCHANGE   0x8006F448u   /* mode_sel_link_exchange (valeur, envoi, réception, marque) */
#define LINK_RX_TAG     0x8006F5ACu   /* mode_sel_link_rx_tag : 1er octet du dernier paquet reçu */

/* ------------------------------------------------------------------ variables */
#define PLAYER          0x80057408u   /* rider choisi et tenue du joueur 1 ; joueur 2 en +10 */
#define LINK_STATE      0x8005AE9Cu   /* s32 : état du câble (-1 : pas d'autre console) */
#define PACKET_BUF      0x80071AD8u   /* 2 pointeurs : zones de primitives des deux tampons */
#define FNT_FLUSH_ON    0x80071AE0u   /* s16 : texte de débogage à afficher */
#define VSYNC_RATE      0x80071AFCu   /* s16 : VSync entre deux images (2) */
#define LINK_TX_TAG     0x80071B00u   /* u8 : marque envoyée par le câble à chaque image */
#define LINK_RX_LAST    0x80071B04u   /* u8 : dernière marque reçue (0xFF : pas d'échange par le câble) */

/* 0x8005CB7C : fin d'une image du menu : manettes, texte de débogage, attente du dessin et de VSYNC_RATE VBlank,
 * échange des tampons, table d'ordre envoyée (effacée en noir) puis la suivante préparée ; échange avec l'autre
 * console par le câble si elle répond (sinon plus d'échange) */
static void mode_sel_end_frame(u32 ots) {
    SP -= 32;
    s16 db = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL0(MODE_SEL_READ_PADS);
    if (rds16(FNT_FLUSH_ON)) CALL1(FNT_FLUSH, (u32)-1);
    CALL1(DRAW_SYNC, 0);
    CALL1(VSYNC, (u32)(s32)rds16(VSYNC_RATE));
    CALL0(GS_SWAP_DISP_BUFF);
    u32 ot = ots + 20 * (u32)(s32)db;
    CALL4(GS_SORT_CLEAR, 0, 0, 0, ot);
    CALL1(GS_DRAW_OT, ot);
    db = (s16)CALL0(GS_GET_ACTIVE_BUFF);
    CALL3(GS_CLEAR_OT, 0, 0, ots + 20 * (u32)(s32)db);
    CALL1(GS_SET_WORK_BASE, rd32(PACKET_BUF + 4 * (u32)(s32)db));
    if (rd8(LINK_RX_LAST) != 0xFF) {
        if (rds32(LINK_STATE) == -1) {
            wr8(LINK_TX_TAG, 0xFF);
            CALL4(LINK_EXCHANGE, 0, PLAYER, PLAYER + 10, 0xFF);
            CALL0(LINK_RESET);
        } else {
            CALL4(LINK_EXCHANGE, 0, PLAYER, PLAYER + 10, rd8(LINK_TX_TAG));
            wr8(LINK_RX_LAST, (u8)CALL0(LINK_RX_TAG));
        }
    }
    SP += 32;
}
static void mode_sel_end_frame_(void) { mode_sel_end_frame(A0); }

/* Non faite : 0x80068F10 (image suivante du film décodée, strNextVlc) : mode_sel_str_next attend que le CD ait rempli
 * l'anneau du flux (2000 essais de StGetNext), « trop longue » à chaque appel.
 * Non faites (attentes et boucles d'écran) : 0x8005AEAC (entrée) et 0x8005BB5C (boucles du menu), 0x800687B0 et
 * 0x80068830 (lecture d'un film entier), 0x80068C58 et 0x80068D14 (départ du flux : CdControl jusqu'à réussite, VSync(3)).
 * 0x8006FD50 (208 mots) : c'est DecDCTvlc2 de mode_sel_b.c (207 mots, le 208e est un nop après la fin). */

const GameFn game_mode_sel_d[] = {
    { 0x8005CB7C,  90, 0x61418B16, mode_sel_end_frame_,    "mode_sel_end_frame",    0,      300 },
    { 0 } };
