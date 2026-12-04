#!/bin/sh
# Vérifie les fonctions lisibles (src/game) d'un exe, appel par appel, avec le disque du Remix et le disque d'origine
# du joueur, sur un ou plusieurs parcours de test :
#   course  : démarrage, film, menus, descente du Big Air en Compétition (5600 images) ;
#   hasardN : boutons tirés au hasard (graine N) pendant 15000 images (menus, modes, descentes…) ; avec les coûts
#     actuels, hasard5 passe par BP, SBC1 et SBC2, hasard7 par SBC1 et SBC2, hasard10 par HP, hasard29 par FREE,
#     hasard33 par OMT (un changement de coût change la cadence, donc le chemin : le revérifier).
#   CB2_BIOS=scph5502.bin CB2_REMIX=remix.chd CB2_ORIG=origine.chd [PARCOURS="course hasard7"] ./verifier.sh [exe]
# SEUL="src/game/x.c …" : ne vérifie que les fonctions de ces fichiers (les autres tournent en version lisible, sans
# vérification : la cadence, donc le chemin des parcours au hasard, reste proche de celle de l'exe complet).
# PARCOURS=tous : course hasard5 hasard7 hasard10 hasard29 hasard33. LIMITE : secondes au plus par partie (3600).
# Affiche, par parcours et par disque, les écarts (lignes LISIBLE) et le bilan de chaque fonction lisible appelée
# (« couvert » : part des instructions d'origine exécutées pendant les appels vérifiés).
# Pendant l'appel vérifié d'une fonction, tout ce qu'elle appelle est le code d'origine : une fonction appelée
# seulement de là reste à « vérifiés 0 ». Les passes suivantes (« passe 2 »…) ne vérifient que celles-là, les autres
# tournant en version lisible.
cd "$(dirname "$0")"
EXE=${1:-build/cb2native.exe}
PARCOURS=${PARCOURS:-course}
[ "$PARCOURS" = tous ] && PARCOURS="course hasard5 hasard7 hasard10 hasard29 hasard33"
T=$(mktemp -d)
opts() {   # options du parcours $1
    case $1 in
    course) echo "--headless 5600 --press 2200-2206:START --press 2400-2406:START --press 2600-2606:START --press 2900-2906:CROSS --press 3200-3206:CROSS --press 4450-4456:START --press 4700-4706:START --press 4900-4906:START --press 5200-5206:START --press 5300-5700:CROSS" ;;
    hasard*) echo "--headless 15000 --press 2200-2206:START --hasard 2300-15000:${1#hasard}" ;;
    esac
}
fin() { case $1 in course) echo 5600 ;; *) echo 15000 ;; esac; }
run() {   # parcours, disque, fichier de sortie, options de vérification
    timeout ${LIMITE:-3600} "$EXE" --bios "$CB2_BIOS" $(opts "$1") $4 "$2" > "$3" 2>&1   # LIMITE : secondes au plus par partie
}
# noms des fonctions pas encore vérifiées (ni trop longues), séparés par des virgules (les appels faits pendant une
# vérification ne sont pas comptés : une fonction appelée seulement de là a « appels 0 »)
# SEUL : noms des fonctions des tables de ces fichiers (séparés par des virgules), et filtre des lignes de bilan
NOMS=; [ -n "$SEUL" ] && NOMS=$(sed -n 's/^ *{ *0x[0-9A-Fa-f]\{8\}, *[0-9]*, *0x[0-9A-Fa-f]\{8\}, *[A-Za-z0-9_]*, *"\([A-Za-z0-9_]*\)".*/\1/p' $SEUL | paste -sd,)
garde() { if [ -n "$SEUL" ]; then awk -v n="$NOMS" 'BEGIN { k = split(n, t, ","); for (i = 1; i <= k; i++) ok[t[i]] = 1 } !/appels/ || ok[$1]'; else cat; fi; }
reste() { grep -a "^  [A-Za-z_][A-Za-z0-9_]* *[0-9a-f]\{8\}  appels" "$1" | garde | grep -av "trop longue" | awk '$6 == 0 { printf "%s%s", s, $1; s = "," }'; }
show() {   # sortie, image finale attendue
    grep -a "^LISIBLE\|^  [A-Za-z_][A-Za-z0-9_]* *[0-9a-f]\{8\}  appels" "$1" | garde | grep -av "appels        0 "
    grep -a "^image $2" "$1" >/dev/null || { echo "!! la partie ne va pas au bout :"; tail -3 "$1"; }
}
for p in $PARCOURS; do
    F=$(fin $p)
    V1=--verifier; [ -n "$SEUL" ] && V1="--verifier-seulement ${NOMS:-aucune}"
    run $p "$CB2_REMIX" "$T/r1" "$V1" & run $p "$CB2_ORIG" "$T/o1" "$V1"; wait
    echo "== $p, disque du Remix"; show "$T/r1" $F
    echo "== $p, disque d'origine"; show "$T/o1" $F
    PR=; PO=
    for n in 2 3 4; do
        q=$((n - 1)); R=$(reste "$T/r$q"); O=$(reste "$T/o$q")
        [ "$R" = "$PR" ] && R=; [ "$O" = "$PO" ] && O=     # rien de nouveau vérifié à la passe précédente
        [ -z "$R$O" ] && break
        PR=$R; PO=$O
        [ -n "$R" ] && { run $p "$CB2_REMIX" "$T/r$n" "--verifier-seulement $R" & }
        [ -n "$O" ] && run $p "$CB2_ORIG" "$T/o$n" "--verifier-seulement $O"
        wait
        [ -n "$R" ] && { echo "== $p, disque du Remix, passe $n"; show "$T/r$n" $F; } || : > "$T/r$n"
        [ -n "$O" ] && { echo "== $p, disque d'origine, passe $n"; show "$T/o$n" $F; } || : > "$T/o$n"
    done
done
rm -rf "$T"
