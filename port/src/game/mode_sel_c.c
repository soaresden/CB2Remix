/* Overlay MODE_SEL.BIN (écran de choix du mode) : suite du lecteur de film (séquences .STR du CD), boucle de décodage
 * façon exemple de Sony (strSync) ; le reste du lecteur est dans mode_sel_b.c.
 * Pas réécrites (elles attendent le CD, le GPU ou la VSync, la vérification ne peut pas les exécuter d'un bloc) :
 *   0x8005BB5C  boucle d'un écran du menu (appelle la fin d'image à chaque image) ;
 *   0x8005CB7C  fin d'image : DrawSync, VSync(VSYNC_RATE), échange des tampons, échange par le câble ;
 *   0x800687B0  joue un film (fichier pris dans une petite table de l'overlay) ;
 *   0x80068830  boucle de lecture d'un film (VSync à chaque image, arrêt par un bouton) ;
 *   0x80068C58  mise en route du flux (DrawSync, StSetRing, StSetStream, puis 0x80068D14) ;
 *   0x80068D14  positionne le CD et lance la lecture en flux (CdControl en boucle jusqu'à réussite) ;
 *   0x80068F10  strNextVlc : image suivante (jusqu'à 2000 x mode_sel_str_next, qui attend le CD) puis DecDCTvlc2.
 * 0x8006FD50 (DecDCTvlc2) est déjà dans mode_sel_b.c (207 mots décrits : le 208e garde l'état du décodeur). */
#include "../game.h"

/* DECENV (0x80072248, voir mode_sel_b.c) : +0 vlcbuf[2], +8 vlcid, +12 imgbuf[2], +20 imgid, +24 rect[2] (RECT),
 * +40 rectid, +44 slice (RECT), +52 isdone */
#define DE_RECT     24
#define DE_RECTID   40
#define DE_SLICE    44
#define DE_ISDONE   52

/* 0x800690C8 : attend que le MDEC ait fini l'image en cours (isdone, posé par l'interruption de fin de tranche) ;
 * au bout de 0x7FFFFFFF tours, fait comme si elle était finie (passe à l'autre zone d'affichage). Remet isdone à 0
 * (strSync de l'exemple de Sony). Sur les parcours de test l'image est toujours déjà finie à l'appel. */
static void mode_sel_str_sync(u32 dec) {
    if (rd32(dec + DE_ISDONE) == 0) {
        u32 cnt = 0x7FFFFFFFu;
        do {
            if (cnt == 0) {                            /* délai dépassé */
                wr32(dec + DE_ISDONE, 1);
                u32 r = rd32(dec + DE_RECTID) == 0;
                wr32(dec + DE_RECTID, r);
                wr16(dec + DE_SLICE, rd16(dec + DE_RECT + r * 8));
                wr16(dec + DE_SLICE + 2, (u16)(rd16(dec + DE_RECT + r * 8 + 2) + 8));
            }
            cnt--;
        } while (rd32(dec + DE_ISDONE) == 0);
    }
    wr32(dec + DE_ISDONE, 0);
}
static void mode_sel_str_sync_(void) { mode_sel_str_sync(A0); }

const GameFn game_mode_sel_c[] = {
    { 0x800690C8, 31, 0x05EB5B46, mode_sel_str_sync_, "mode_sel_str_sync", 0, 6 },
    { 0 } };
