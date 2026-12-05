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
    unsigned char orad;           /* rayon du contour en 1/16 de texel */
    signed char wgt;              /* graisse : remplissage grossi (+) ou aminci (-) en 1/16 de texel */
    short ew, eh, ox, oy;         /* élément porteur : taille, et position de la zone w x h dedans. Recette entière : ew = w,
                                     eh = h, ox = oy = 0. Recette partielle (texte incrusté dans une image : « Now Loading »,
                                     REMIX du titre) : l'empreinte porte sur la partie de la zone qui tombe dans l'élément
                                     (la zone peut déborder : texte à cheval sur deux images), le reste de l'image est gardé */
} Hd2dRecette;
extern const Hd2dRecette hd2d_recettes[];
extern const int hd2d_nrecettes;
typedef struct {                  /* colonne du HUD (correction d'affichage : le jeu ne change pas) : sur la ligne d'une
                                     étiquette ancre (recette sum, w x h), les cases cw x ch posées à x + dx + k pas
                                     (k < n) sont décalées de decal texels (valeurs SECT1-3 alignées sur celle de TIME) */
    unsigned sum; short w, h; short cw, ch, dx, pas, n, decal;
} Hd2dColonne;
extern const Hd2dColonne hd2d_colonnes[];
extern const int hd2d_ncolonnes;
int hd2d_find(unsigned sum, int w, int h);                 /* indice de la recette, -1 si aucune */
const unsigned short *hd2d_image(int i, int F);            /* image (w F x h F, couleurs 15 bits, 0 = transparent) */
int hd2d_partiels(const int **out);                        /* indices des recettes partielles (calculés une fois) */
#endif
