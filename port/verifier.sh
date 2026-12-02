#!/bin/sh
# Vérifie les fonctions lisibles (src/game) d'un exe, appel par appel, sur un parcours de test (démarrage, film,
# menus, descente du Big Air en Compétition), avec le disque du Remix et le disque d'origine du joueur.
#   CB2_BIOS=scph5502.bin CB2_REMIX=remix.chd CB2_ORIG=origine.chd ./verifier.sh [build/cb2native.exe]
# Affiche, pour chaque disque, les écarts (lignes LISIBLE) et le bilan de chaque fonction lisible appelée.
cd "$(dirname "$0")"
EXE=${1:-build/cb2native.exe}
RACE="--press 2200-2206:START --press 2400-2406:START --press 2600-2606:START --press 2900-2906:CROSS --press 3200-3206:CROSS --press 4450-4456:START --press 4700-4706:START --press 4900-4906:START --press 5200-5206:START --press 5300-5700:CROSS"
T=$(mktemp -d)
"$EXE" --bios "$CB2_BIOS" --headless 5600 $RACE --verifier "$CB2_REMIX" > "$T/r" 2>&1 &
"$EXE" --bios "$CB2_BIOS" --headless 5600 $RACE --verifier "$CB2_ORIG" > "$T/o" 2>&1
wait
for d in r o; do
    [ $d = r ] && echo "== disque du Remix" || echo "== disque d'origine"
    grep -a "^LISIBLE\|^  [A-Za-z_][A-Za-z0-9_]* *[0-9a-f]\{8\}  appels" "$T/$d" | grep -av "appels        0 "
    grep -a "^image 5600" "$T/$d" >/dev/null || { echo "!! la partie ne va pas au bout :"; tail -3 "$T/$d"; }
done
rm -rf "$T"
