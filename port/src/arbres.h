/* Arbres redessinés : les textures des sapins et des haies des parcours (quadrilatères texturés du décor 3D, 4 bits avec
 * palette) sont reconnues à l'empreinte de leurs texels (comme les textes de hd2d) et refaites en haute résolution par
 * un générateur de conifère (étages de branches, aiguilles, neige posée dessus, tronc, ombres), guidé par les texels de
 * la texture d'origine lus dans la mémoire vidéo du joueur : même silhouette, mêmes couleurs, même neige, rien du jeu
 * dans le dépôt (seulement des empreintes et des paramètres entiers, port/tools/arbres.py). */
#ifndef ARBRES_H
#define ARBRES_H
typedef struct {
    unsigned sum;                 /* empreinte FNV-1a des texels décodés (15 bits) du rectangle, ligne par ligne */
    short w, h;                   /* taille du rectangle en texels */
    unsigned char kind;           /* 0 sapin (tronc au milieu, branches qui tombent vers l'extérieur), 1 haie (branches dans tous les sens) */
    unsigned char seed;           /* graine du hasard (reproductible) */
    unsigned char aig;            /* longueur des aiguilles, en 1/4 de texel (points de l'image fine) */
    unsigned char dens;           /* densité des aiguilles, en coups par texel opaque */
    unsigned char neige;          /* rayon des paquets de neige, en 1/16 de texel */
    unsigned char frange;         /* dépassement permis des aiguilles hors de la silhouette, en points */
    unsigned char ombre;          /* ombre portée sous la neige : 0 aucune, 1 un point, 2 deux points */
} ArbreRecette;
extern const ArbreRecette arbres_recettes[];
extern const int arbres_nrecettes;
int arbres_find(unsigned sum, int w, int h);                                  /* indice de la recette, -1 si aucune */
unsigned arbres_sum(const unsigned short *tex, int w, int h);                 /* empreinte d'un rectangle de texels décodés */
/* image fine du rectangle : (w F) x (h F) couleurs 15 bits, 0 = transparent, F dans {4, 2, 1} ; tex : les w x h texels
 * décodés (0 = transparent), utilisés seulement si l'image n'est pas déjà en cache (passer 0 pour ne rien calculer) */
const unsigned short *arbres_image(int rec, int F, const unsigned short *tex);
int arbres_cached(int rec, int F);
/* rendu direct (outil et ajustement) : image (w F) x (h F) à libérer par l'appelant, et scores contre l'original :
 * iou (recouvrement des silhouettes, en 1/1000) et dcol (écart moyen de couleur des texels opaques, sur 31, en 1/100) */
unsigned short *arbres_render(const unsigned short *tex, int w, int h, int F, const ArbreRecette *r);
void arbres_score(const unsigned short *tex, int w, int h, const unsigned short *img, int F, int *iou, int *dcol);
#endif
