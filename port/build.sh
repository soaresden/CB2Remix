#!/bin/sh
# Compile cb2native.exe (Windows, clang de llvm-mingw). Aucune donnée du jeu : le BIOS et le disque sont ceux du joueur.
#   CC=/chemin/clang ./build.sh
cd "$(dirname "$0")"
CC=${CC:-clang}
mkdir -p build
"$CC" -O2 -Wall -Wno-unused-function -Wno-misleading-indentation -o build/cb2native.exe src/*.c -lgdi32 -luser32 -lwinmm "$@"
