/* Bibliothèque du son de Sony (libspu), telle que liée dans l'exe. */
#include "../game.h"

/* 0x8003F0E0 : courte attente entre deux accès au SPU (boucle de calcul sur la pile, sans effet) ; seul son temps
 * compte, déclaré comme coût */
static void _spu_Fw1ts(void) { }

const GameFn game_libspu[] = {
    { 0x8003F0E0, 24, 0x809263B6, _spu_Fw1ts, "_spu_Fw1ts", 0, 3614 },
    { 0 } };
