# Décompilation lisible de Cool Boarders 2 (PAL, SCES-00992)

Chaque fichier de ce dossier réécrit en C lisible des fonctions du jeu (exe `SCES_009.92` ou overlays `*.BIN`). Une
fonction lisible prend la place du code d'origine **seulement si les octets du code en mémoire sont exactement ceux
qu'elle décrit** (taille et CRC32) : une fonction retouchée par le Remix, ou un autre overlay chargé à la même adresse,
garde le code d'origine traduit. Le C lisible tourne sur la machine du jeu : registres MIPS, mémoire par adresses PS1,
appels aux fonctions pas encore réécrites.

**Aucune donnée du jeu ici** : seulement du code, des adresses, des tailles, des CRC et des constantes entières (comme
dans le reste du dépôt). Pas de tableau d'octets copié du jeu, pas de texte du jeu recopié (une chaîne se désigne par
son adresse, avec au plus quelques mots en commentaire pour dire ce que c'est).

## Forme d'un fichier

```c
/* Ce que regroupe ce fichier (bibliothèque de Sony, partie du jeu…), programme d'origine. */
#include "../game.h"

#define GPU_DEBUG 0x8004E392u   /* u8 : niveau de débogage (SetGraphDebug) */

/* 0x80029D08 : ce que fait la fonction, en français */
static u32 ClearOTag(u32 ot, u32 n) {
    ...
}
static void ClearOTag_(void) { V0 = ClearOTag(A0, A1); }   /* registres -> C */

const GameFn game_libgpu[] = {      /* nom unique : game_<fichier> ; build.sh la trouve tout seul */
    /* adresse, taille (mots), CRC32, adaptateur, nom, registres de sortie, coût (instructions d'origine par appel) */
    { 0x80029D08, 46, 0x0E907F22, ClearOTag_, "ClearOTag", OUT_V0, 25 },
    { 0 } };
```

- Adresse, taille et CRC : `python3 tools/fonctions.py FS dis ADRESSE [--ovl sbc1]` (FS = fichiers du disque du
  joueur, par ex. `cb2-decomp/work/fs`). Le nom est celui de la bibliothèque de Sony quand on le reconnaît (messages de
  débogage, voir les chaînes en commentaire du désassemblage), sinon un nom qui dit ce que fait la fonction ; pour les
  overlays, préfixe du programme (`sbc1_…`).
- **Registres de sortie** (`out`) : `OUT_V0` si la fonction renvoie quelque chose, `OUT_A0`, `1u << 8` (t0) etc. pour
  les routines en assembleur qui rendent un registre à leur appelant. Les registres temporaires (at, v0, v1, a0..a3,
  t0..t9) ne sont comparés que s'ils sont déclarés ; s0..s8, gp, sp et ra doivent revenir comme le code d'origine
  les rend (le C lisible ne touche aucun registre de lui-même ; `game_call` pose seulement les arguments qu'on lui
  donne et l'adresse de retour).
- **Cadre de pile** : abaisser SP de la taille du cadre d'origine dès l'entrée (`SP -= n` … `SP += n`) quand la
  fonction appelle d'autres fonctions : certaines appelées lisent des mots de pile jamais écrits (bourrage d'un
  SVECTOR chargé par lwc2…), et le BIOS note SP lors d'un appel système.
- **Coût** : nombre moyen d'instructions d'origine par appel, donné par `--verifier` (« origine N instr./appel ») ; il
  garde la cadence du jeu (les interruptions et le matériel avancent d'autant).

## Outils de game.h

- Registres : `A0..A3` (arguments), `V0`, `V1`, `T0..T2` (`P->cpu.r[n]` pour les autres), `SP`, `RA`.
  5e argument et suivants : `game_arg(4)`, `game_arg(5)`… (sur la pile de l'appelant).
- Mémoire : `rd8 rds8 rd16 rds16 rd32 rds32`, `wr8 wr16 wr32` (adresses PS1 ; `lb`/`lh` = versions signées).
- Appels : `CALL0(f)` … `CALL4(f, a, b, c, d)` renvoient V0 (version lisible de f si elle existe, sinon code d'origine
  traduit). Plus de 4 arguments : `SP -= 24; wr32(SP + 16, e); wr32(SP + 20, f); CALL4(...); SP += 24;`. Pointeurs de
  fonction (`jalr`) : `CALLn(rd32(adresse_du_pointeur), ...)`. Appel système : `game_syscall(n)`.
  Une appelée qui range son adresse de retour en RAM (InitGeom, découpeurs récursifs…) : `CALLRn(retour, f, ...)`
  avec l'adresse de retour du code d'origine (adresse du `jal` + 8).
  Une variable locale dont l'adresse est passée à une autre fonction doit vivre sur la pile du jeu
  (`SP -= taille`, puis `SP + k`, et rendre SP à la fin).
- GTE : `gte_read_data(r)`, `gte_write_data(r, v)`, `gte_read_ctrl(r)`, `gte_write_ctrl(r, v)`, `gte_load(r, adr)`
  (= `lwc2`), `wr32(adr, gte_read_data(r))` (= `swc2`), `gte_command(mot_de_l_instruction)`.
- Coprocesseur 0 : `COP0(12)` (SR).

## Pièges du MIPS (R3000A)

- Instruction de délai : celle qui suit un saut ou un branchement s'exécute toujours, avant la cible (même si le
  branchement n'est pas pris).
- Chargement retardé : la valeur d'un `lw`/`lh`… n'est visible qu'une instruction plus tard (le compilateur met un `nop`).
- `lb`/`lh` étendent le signe, `lbu`/`lhu` non ; `slt`/`slti` signés, `sltu`/`sltiu` non signés (l'immédiat est quand
  même étendu en signe) ; `sra` arithmétique, `srl` logique ; `andi`/`ori`/`xori` : immédiat sans signe.
- `div` : quotient dans LO, reste dans HI, arrondi vers zéro (comme C) ; le compilateur ajoute `break 7` si diviseur nul.
- `mult` : produit 64 bits ; `mflo` = les 32 bits bas.
- Une fonction en assembleur peut prendre ses arguments ailleurs que dans A0..A3 (t0, t1…) et rendre des résultats dans
  n'importe quel registre : lire le code de l'appelant au besoin.
- Pas de fonction qui attend une interruption (VSync, fin d'un transfert, boucle sur un compteur mis à jour par une
  interruption) : la vérification exécute chaque appel d'un bloc, sans interruption, et la déclare « trop longue ».

## Vérifier

```sh
OUT=build/moi.exe GAME_ONLY="src/game/mon_fichier.c" CC=/chemin/clang ./build.sh
CB2_BIOS=... CB2_REMIX=... CB2_ORIG=... ./verifier.sh build/moi.exe
```

Pour chaque fonction appelée : nombre d'appels, appels vérifiés (40 au plus), écarts. Un écart affiche le premier
registre ou octet de RAM différent ; l'état produit par le code d'origine est alors remis (la partie continue juste).
Une fonction n'est bonne que vérifiée sans écart sur les deux disques où elle est appelée ; une fonction jamais
appelée sur le parcours de test n'a pas sa place ici (elle ne serait pas vérifiée).

- Pendant l'appel vérifié d'une fonction, tout ce qu'elle appelle est le code d'origine (et ces appels ne sont pas
  comptés) : `verifier.sh` fait donc des passes suivantes (`--verifier-seulement a,b,…`) pour les fonctions restées
  à « vérifiés 0 », les autres tournant en version lisible.
- Pas comparés : la pile morte (16 Ko sous le SP d'entrée) et le bloc où le BIOS sauve les registres à chaque
  exception (TCB du fil courant, 0xC0 octets : réécrit à la suivante).
- Une version lisible qui ne revient pas (plus de 20 millions de blocs pendant sa vérification) compte comme écart.
- Le code d'origine est exécuté d'un bloc, sans interruption : une fonction qui attend le CD, la carte mémoire, la
  VSync ou la fin d'un transfert est « trop longue » et ne peut pas être vérifiée.
