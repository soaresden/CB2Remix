#ifndef RECORD_H
#define RECORD_H
#include "psx.h"

/* Enregistrement vidéo + son en mode test (--record F-G:dossier[:LxH], record.c) : images 60 i/s sur une toile fixe
 * (1920 x 1080 par défaut) et le mixage final du son, des images F à G. */
typedef const u32 *(*RecGrab)(double t, int *w, int *h);   /* rend l'image affichée à l'instant t (VBlank, fractionnaire) */
int  record_parse(const char *arg);
int  record_wants(int f);                                   /* image f dans la plage enregistrée */
void record_vblank(int f, int wide, RecGrab grab, const s16 *snd, int n);
void record_close(void);

#endif
