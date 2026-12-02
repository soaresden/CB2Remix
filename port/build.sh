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
"$CC" -O2 -Wall -Wno-unused-function -Wno-misleading-indentation -Isrc -o build/cb2native.exe src/*.c $GEN -lgdi32 -luser32 -lwinmm "$@"
