#!/bin/sh
# Traduit en C les blocs du jeu notés pendant les parties (fichier de la machine du joueur, jamais dans un dépôt), puis
# recompile cb2native.exe avec ce code. Les blocs pas encore notés restent faits par l'interpréteur (et sont notés).
#   CC=/chemin/clang ./recomp.sh chemin/cb2native_blocs.bin
cd "$(dirname "$0")"
[ -n "$1" ] || { echo "usage : ./recomp.sh cb2native_blocs.bin" >&2; exit 1; }
[ -x build/cb2native.exe ] || NO_RECOMP=1 ./build.sh || exit 1
rm -rf build/gen build/obj && mkdir -p build/gen
./build/cb2native.exe --collect "$1" --gen-c build/gen && ./build.sh
