#ifndef CHD_H
#define CHD_H
#include "psx.h"

typedef struct Chd Chd;
typedef struct { int number; u32 frames, pregap; int pregap_stored, audio; } ChdTrack;

Chd *chd_open(const char *path, ChdTrack *tracks, int *ntracks);
void chd_close(Chd *c);
int  chd_read_frame(Chd *c, u32 frame, u8 *out2352);   /* numéro de trame dans le CHD (pistes alignées sur 4 trames) */

#endif
