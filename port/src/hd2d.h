/* Textes redessinés : éléments 2D du jeu refaits en vectoriel (recettes de port/tools/hd2d.py). */
#ifndef HD2D_H
#define HD2D_H
typedef struct {
    unsigned sum;                 /* empreinte des couleurs décodées de l'élément (FNV-1a sur les texels) */
    short w, h;                   /* taille de l'élément en texels */
    const short *pts;             /* points des contours : x * 2 + (1 si sur la courbe), y ; en 1/32 de texel */
    const unsigned short *cnt;    /* nombre de points de chaque contour */
    short ncont;
    const unsigned short *rows;   /* couleur de remplissage de chaque ligne de texels (bandes, dégradés) */
    unsigned short shadow;        /* couleur de l'ombre et du contour */
    signed char sdx, sdy;         /* décalage de l'ombre en texels */
    unsigned char orad;
    signed char wgt;              /* graisse : remplissage grossi (+) ou aminci (-) en 1/16 de texel */           /* rayon du contour en 1/16 de texel */
} Hd2dRecette;
extern const Hd2dRecette hd2d_recettes[];
extern const int hd2d_nrecettes;
int hd2d_find(unsigned sum, int w, int h);                 /* indice de la recette, -1 si aucune */
const unsigned short *hd2d_image(int i, int F);            /* image (w F x h F, couleurs 15 bits, 0 = transparent) */
#endif
