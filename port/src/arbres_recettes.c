/* Généré par port/tools/arbres.py : recettes des arbres redessinés (empreintes et paramètres entiers, rien du jeu).
 * sum, w, h, kind, seed, aig, dens, neige, frange, ombre ; en commentaire : scores de l'ajustement (iou, dcol). */
#include "arbres.h"
const ArbreRecette arbres_recettes[] = {
    { 0xe37f75ccu, 64, 64, 1, 1, 4, 4, 9, 1, 1 },   /* haie 64x64 : iou 0.994 dcol 1.52 */
    { 0x3a372c84u, 64, 128, 0, 2, 4, 4, 9, 1, 1 },   /* sapin 64x128 : iou 0.952 dcol 1.99 */
    { 0xd3b405c9u, 64, 128, 0, 3, 4, 2, 7, 1, 1 },   /* sapin 64x128 : iou 0.954 dcol 2.07 */
    { 0x46d157edu, 64, 64, 1, 4, 4, 3, 9, 1, 1 },   /* haie 64x64 : iou 0.995 dcol 1.75 */
    { 0x0ba70ac1u, 64, 128, 0, 5, 4, 2, 7, 1, 1 },   /* sapin 64x128 : iou 0.978 dcol 2.07 */
};
const int arbres_nrecettes = sizeof arbres_recettes / sizeof *arbres_recettes;
