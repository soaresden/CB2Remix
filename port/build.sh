#!/bin/sh
# Compile cb2native.exe (Windows, clang de llvm-mingw). Aucune donnée du jeu : le BIOS et le disque sont ceux du joueur.
#   CC=/chemin/clang ./build.sh
# Si build/gen/rc_table.c existe (code du jeu recompilé en C par « cb2native --gen-c build/gen », sur la machine du
# joueur), il est compilé avec : les blocs traduits remplacent l'interpréteur. Sinon : interpréteur seul.
cd "$(dirname "$0")"
CC=${CC:-clang}
mkdir -p build
if [ -f build/gen/rc_table.c ] && [ -z "$NO_RECOMP" ]; then
    mkdir -p build/obj
    pids=""
    for f in build/gen/rc_*.c; do
        o=build/obj/$(basename "$f" .c).o
        if [ ! -f "$o" ] || [ "$f" -nt "$o" ] || [ src/recomp.h -nt "$o" ]; then
            "$CC" -O2 -w -Isrc -c "$f" -o "$o" & pids="$pids $!"
        fi
    done
    for p in $pids; do wait "$p" || exit 1; done
    GEN="build/obj/rc_*.o"
else
    GEN="stub/rc_none.c"
fi
# fonctions lisibles : GAME_ONLY="src/game/a.c src/game/b.c" pour n'en compiler que certaines (travail en parallèle)
GAMEF=${GAME_ONLY:-src/game/*.c}
OUT=${OUT:-build/cb2native.exe}
LISTE=${OUT%.exe}_liste.c
# la liste des tables (une par fichier de src/game) est refaite à chaque compilation
{
    echo "/* Généré par build.sh : les tables de fonctions lisibles de src/game. */"
    echo '#include "game.h"'
    T=$(cat $GAMEF | sed -n 's/^const GameFn \(game_[A-Za-z0-9_]*\)\[\].*/\1/p')
    for t in $T; do echo "extern const GameFn $t[];"; done
    printf 'const GameFn *const game_tables[] = {'; for t in $T; do printf ' %s,' "$t"; done; echo ' 0 };'
} > "$LISTE"
"$CC" -O2 -Wall -Wno-unused-function -Wno-misleading-indentation -Isrc -o "$OUT" src/*.c $GAMEF "$LISTE" $GEN -lgdi32 -luser32 -lwinmm "$@"
