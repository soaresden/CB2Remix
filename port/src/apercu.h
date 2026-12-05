/* Aperçu « sans / avec » d'une option d'affichage, dans le menu intégré (apercu.c, onglet AFFICHAGE). */
#ifndef APERCU_H
#define APERCU_H
#ifdef _WIN32
#include <windows.h>

/* À chaque dessin du menu, pour la ligne choisie de l'onglet AFFICHAGE : recalcule les deux images (option coupée,
 * option mise) si la ligne, l'image du jeu ou un réglage a changé (coût : deux rendus de l'image, sinon rien).
 * wide : format 16:9 demandé ; en_course : une course est en cours (l'image 16:9 est alors étirée, sinon bandes). */
void apercu_maj(int ligne, int wide, int en_course);
/* dessine la colonne de l'aperçu dans (x0, y0)-(x1, y1) : les deux images et leurs étiquettes, une note ; police /
 * petite : polices du menu ; lisse : lissage de l'image (réglage du menu) */
void apercu_dessine(HDC dc, int x0, int y0, int x1, int y1, HFONT police, HFONT petite, int lisse);
/* durée du dernier calcul, en millisecondes (journal, tests) */
double apercu_ms(void);
void apercu_oublie(void);              /* force le recalcul au prochain dessin (tests) */

#endif
#endif
