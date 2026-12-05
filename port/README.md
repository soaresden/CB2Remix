# Cool Boarders 2 Remix natif (Windows)

Un exécutable Windows qui fait tourner Cool Boarders 2 (et le Remix) sans émulateur à installer, avec à terme un menu
intégré (interrupteurs du Remix en direct, résolution, 16:9, 60 images/s…), dans l'esprit des portages PC de jeux
décompilés.

**Aucune donnée du jeu ici** : l'exe lit le `.chd` (ou `.bin/.cue`) et le BIOS **du joueur** au lancement.

## État (2 décembre 2026)

La « machine » PS1 en C, et le code du jeu recompilé en C par-dessus.

- **code du jeu recompilé MIPS → C** (voir plus bas) ; processeur R3000A interprété pour ce qui n'est pas encore
  traduit ; GTE (calculs 3D) ;
- interruptions, DMA, timers, manette (clavier + manette XInput) ;
- lecteur CD (lecture du `.chd` v5 directement : zlib, LZMA, FLAC ; ou `.bin/.cue`) ;
- GPU logiciel (polygones, textures, transparences, transferts), MDEC (vidéos) ;
- **rendu en haute résolution** x2, x3 ou x4 (réglage « Résolution interne ») : chaque primitive est dessinée deux fois,
  dans la mémoire vidéo d'origine (exacte, le jeu la relit : textures, palettes, copies) et dans une copie agrandie qui
  sert seulement à l'affichage. Arêtes des polygones et placage des textures deviennent fins ; les textures restent
  celles du jeu ; les sprites, transferts et films (24 bits) gardent leurs pixels d'origine, agrandis. La copie agrandie
  est dessinée par lots sur plusieurs cœurs (bandes de 8 lignes), sans changer l'image. Mesuré pendant une descente du
  Big Air (processeur 16 cœurs) : x1 220 images/s, x2 et x3 125, x4 85 à 100 (il en faut 50) ;
- **précision sous-pixel des sommets** (comme le PGXP des émulateurs ; réglage « Précision des sommets ») : à chaque
  projection du GTE (RTPS/RTPT), la position d'écran exacte, avant l'arrondi à l'entier, est gardée dans une table
  indexée par le mot SXY produit ; quand ce mot arrive au GPU comme sommet de polygone, le GPU reprend la position
  exacte (au 1/256 de pixel). Les polygones ne sautent plus d'un pixel à l'autre. Table de 32 768 cases de 8 places
  (une entrée sert 4 VBlank) ; plusieurs sommets peuvent tomber sur le même pixel (le centre de l'écran reçoit ceux du
  rider et des objets) : la table en garde plusieurs (un seul par profondeur, à 5 % près) et le GPU prend pour chaque
  sommet du polygone celui dont la profondeur s'accorde avec les autres sommets. Descente du Big Air : 99,8 % des sommets retrouvés, 92 % tombent exactement sur
  l'entier du matériel, les autres à 1 près ; pas de coût mesurable ;
- **perspective des textures** (réglage « Perspective des textures ») : la table garde aussi la profondeur de chaque
  sommet (SZ exact) ; le GPU interpole 1/z, u/z et v/z puis divise à chaque pixel, au lieu du placage affine de la
  console qui fait « gondoler » les textures des grands polygones proches (piste, banderoles). Un polygone n'est
  corrigé que si tous ses sommets ont une profondeur (quadrilatère entier, sinon la texture casserait le long de la
  diagonale) et si ses profondeurs restent cohérentes (rapport de 8 au plus, de 2,5 quand un sommet avait plusieurs
  candidats : sinon la montagne du fond du Big Air tourbillonnait) ; les UV restent dans ceux du polygone ;
- **neige poudreuse** et **éclairage réaliste** (réglages du même nom, x2 à x4, coupés par défaut ; `--neige`,
  `--eclairage` en test ; `src/fx.c`) : effets de l'image agrandie seulement (mémoire vidéo d'origine et état du jeu
  intacts : `--hash` identique avec ou sans). Pendant le dessin, chaque pixel opaque note à part sa profondeur (1/z) et
  sa matière ; la table du GTE garde aussi, par sommet, sa position dans l'espace de la caméra et dans le modèle.
  *Neige* : polygones reconnus à leurs texels (blancs, gris ou bleutés, peu saturés) et à leurs couleurs de sommets ;
  grands triangles seulement (pas le casque du rider), le ciel (dôme centré sur la caméra) écarté. Par triangle, la
  normale, la caméra et le soleil sont ramenés dans les coordonnées du modèle ; en chaque pixel, la position exacte
  sur la surface donne un relief (bruit de gradient, 3 tailles tournées : mottes, grains, grain fin) éclairé par le
  soleil et le ciel, un grain de blancheur et des paillettes (un cristal par cellule, avec sa facette au hasard : il
  brille quand elle renvoie le soleil vers l'œil, donc selon le regard, pas au hasard). L'ombrage *module la couleur
  du jeu* (neige blanche du White Resort, bleu-gris de Freezing Point… : la teinte moyenne d'une zone reste la même à
  1 ou 2 près sur 255) ; un creux tire à peine vers le bleu ; paillettes au-dessus du blanc avec un petit halo. Le
  bruit est collé à la surface (pas de « nage » quand la caméra bouge) ; chaque détail s'efface avant d'être plus fin
  que 2 pixels (pas de scintillement) ; le tramage de la neige est fait au pixel agrandi (la grille 4 x 4 de la console
  disparaît). Les morceaux du décor ont chacun leur repère : un triangle à cheval sur deux morceaux (sommets dans deux
  repères) est refait dans le repère de l'un d'eux grâce au passage caméra -> modèle noté sur les triangles cohérents
  de la même image. Calcul différé : un pixel de neige ne note que le numéro de son triangle, seuls les pixels restés
  visibles sont calculés à la fin du lot, et en x3 / x4 un calcul sert un bloc de 2 x 1 / 2 x 2 pixels agrandis.
  *Éclairage* : occlusion ambiante tirée de la profondeur (grille d'un point tous les 2 à 4 pixels, 8 échantillons
  en spirale comparés au plan de la surface : un sol plat ne s'ombre pas lui-même, un objet posé dessus oui ; flou qui
  respecte les profondeurs), brume selon la distance, couleur suivie sur le ciel. La retouche d'une image déjà
  retouchée (le jeu dessine une image toutes les 2 VBlank) est reprise telle quelle. Le rider et ce qu'il porte (planche
  blanche, gerbes) sont reconnus à leur échelle modèle -> caméra (~0,17 contre 0,5 à 1 pour le décor) : ni relief ni
  occlusion sur eux. Limites : le sol redécoupé par le jeu tout près de la caméra (sommets sans GTE) garde la texture
  d'origine ; les plaques de neige collées au rider n'ont que la couleur de la neige. Mémoire : 2 tampons de 64 Mo en x4.
  Mesuré pendant une descente du Big Air (processeur 16 cœurs, déjà chargé par d'autres programmes : chiffres à
  ±20 %) : en x4, 100 à 125 VBlank/s avec les deux effets (120 à 175 sans) ; en images fluides, 50 à 57 images
  interpolées/s en x4 (55 à 74 sans, même bruit de mesure) et 82/s en x3 (111 sans).
- **images fluides** (réglage « Images par seconde ») : en course, le jeu ne calcule et ne dessine qu'une image toutes
  les 2 VBlank (25 images/s, physique réglée « par image », donc impossible à accélérer). L'émulation garde sa cadence
  et l'affichage suit le rafraîchissement de l'écran (60 Hz ou plus, attente par `DwmFlush`) : chaque image du jeu est
  enregistrée (liste de primitives) et redessinée à l'instant voulu, chaque sommet glissant depuis sa position dans
  l'image précédente. Identité d'un sommet d'une image à l'autre : adresse d'où le jeu l'a chargé dans le GTE (`lwc2`),
  ses coordonnées dans le modèle et son rang parmi les sommets identiques (97 % retrouvés en course, déplacement moyen
  1,7 pixel) ; positions comparées par rapport au coin de chaque image (double tampon). Deux sommets au même endroit
  glissent de la même façon ; un sommet non retrouvé (le jeu redécoupe le sol près de la caméra) suit un champ de
  glissement lisse calculé sur toute l'image (grille 24 x 24), sinon des fentes s'ouvrent entre les triangles ;
  les triangles sans sommet reconnu dessinés avant le dernier triangle 3D (sol découpé par le jeu tout près de la
  caméra) suivent aussi ce champ, l'interface (dessinée après) reste fixe ; l'effacement de toute l'image est sauté quand
  on fait glisser : les trous laissés aux bords montrent l'image d'origine ;
  changement de plan (sommets qui sautent loin) : pas de glissement. L'image redessinée part de la mémoire vidéo du
  moment où l'image du jeu est apparue (fond et textures : le jeu peut charger d'autres textures avant le prochain
  affichage). Prix : une image du jeu de retard (40 ms). Les images qui contiennent des transferts vers la zone de
  dessin (films), et l'image affichée quand le jeu y dessine ou y transfère directement (écrans de chargement),
  s'affichent telles quelles. Hors course (menus à 50 images/s), l'image est identique à l'originale ;
- son : SPU (24 voix ADPCM, enveloppes ADSR), musique des pistes CD, audio XA des vidéos ;
- carte mémoire (`carte_memoire_1.mcd` à côté de l'exe ; une carte `.srm` / `.mcd` de Batocera s'y copie telle quelle) ;
- fenêtre Windows, cadence PAL 50 Hz, plein écran (Alt+Entrée ou F11), accéléré (Tab maintenu) ;
- **menu intégré** (F1 ou Échap ; L3+R3 à la manette) : les interrupteurs de l'écran REMIX (onglets COMP FREE AIR
  PIPE PARK GAME, lus et écrits en direct dans la mémoire du jeu : 16:9 et chocs tout de suite, les autres à la scène
  suivante), l'affichage (plein écran, format auto/4:3/16:9 — auto suit l'option 16:9 du Remix —, lissage, résolution
  interne, taille de fenêtre) et le volume. Réglages gardés dans `cb2native.ini`. La fenêtre prend le format de
  l'image (16:9 : même hauteur, plus large) ; en 16:9, seules les courses (3D calculée en 16:9 par le jeu) prennent toute
  la largeur : chargements, vidéos, écran titre et menus restent en 4:3, avec des bandes noires sur les côtés ;
- **journal** `cb2native.log` à côté de l'exe (refait à chaque lancement) : réglages, cadence toutes les 5 s (images du
  jeu et affichées par seconde, pire écart, temps d'affichage, taille de la fenêtre), saccades de plus de 100 ms, et
  blocages (plus de 2 s sans image : adresse du processeur émulé, fonction lisible en cours), notés par une
  surveillance à part. Test en fenêtre : `--fenetre-test N:dossier:pas` (boutons de `--press` / `--hasard`, image
  affichée enregistrée toutes les « pas » images avec une ligne dans `dossier/info.txt`, sortie à l'image N).

Vérifié : BIOS → logo UEP → film d'intro → écran titre du Remix → menus → descente du Big Air en Compétition.

Pas encore : réverbération et bruit du SPU.

## Recompilation MIPS → C

Le code du jeu vient du disque du joueur : le C qui en sort est fabriqué sur sa machine (`build/gen/`, ignoré par git)
et l'exe qui le contient ne se distribue pas.

1. **Collecte** : pendant une partie, chaque bloc exécuté par l'interpréteur est noté avec ses mots de code tels qu'ils
   sont en mémoire (overlays et retouches du Remix compris), ainsi que les blocs qu'on atteint par ses branchements.
   En fenêtre : `cb2native_blocs.bin` à côté de l'exe, complété à chaque partie ; en test : `--collect fichier`.
2. **Traduction** : `CC=/chemin/clang ./recomp.sh cb2native_blocs.bin` écrit une fonction C par bloc (`build/gen/rc_*.c`,
   avec l'assembleur d'origine en commentaire) et recompile l'exe avec (une dizaine de secondes pour 13 000 blocs).
3. **Exécution** : au début de chaque bloc, l'exe prend la fonction dont les mots d'origine sont exactement ceux en
   mémoire (plusieurs overlays partagent les mêmes adresses ; une retouche du Remix en direct change de version) ;
   sinon l'interpréteur fait le bloc, et le note pour la prochaine traduction.

Un bloc va jusqu'au premier saut ou branchement et son instruction de délai (64 instructions au plus) ; les
interruptions sont regardées entre deux blocs. Le C généré reproduit l'interpréteur par blocs à l'identique (chargements
retardés, cycles comptés avant chaque accès au matériel, exceptions) : `--exec blocs` et `--exec recomp` donnent la même
partie au bit près (`--hash` : empreinte de la RAM et des registres à chaque image). Vérifié sur 5 600 images (démarrage,
film, menus, descente du Big Air), aussi avec une retouche de code par le menu en pleine partie ; 99,9998 % des blocs
exécutés le sont en C. Vitesse sur cette partie : 12,7 s au lieu de 19 s avec l'interpréteur d'origine (en course, le
rendu graphique compte plus que le processeur). `--exec interp` garde l'ancien interpréteur instruction par
instruction.
À vérifier à l'oreille : l'audio des vidéos (XA) sort environ 1,45 fois plus fort que dans Beetle (même forme d'onde,
corrélation 0,995).

## Décompilation lisible

`src/game/*.c` : fonctions du jeu réécrites à la main en C lisible (noms, structures, commentaires en français ; guide
dans `src/game/LISEZMOI.md`). Une fonction lisible prend la place du code d'origine seulement si les octets en mémoire
sont exactement ceux qu'elle décrit (taille et CRC32) : une fonction retouchée par le Remix, ou un autre overlay chargé
à la même adresse, garde le code d'origine traduit. Aucune donnée du jeu dans ces fichiers (adresses, tailles, CRC et
constantes entières seulement).

État (4 décembre 2026) : **1 618 fonctions, 232 283 mots de code d'origine**, dont 1 046 écrites à la main et 572
copies d'une fonction d'un overlay de course dans un autre (`tools/copies.py`, même code aux adresses près) :
bibliothèques de Sony (libgpu, libgs, libgte, libcd, libspu, libetc, libcard, libc), exe du jeu (sons, CD-DA, file de
lecture du CD, tas, manettes, câble, textes, chargements), overlays INIT, MAIN_SEL (dont la carte mémoire et le
tableau des figures), MODE_SEL, et les courses SBC1, SBC2, FREE, BP, HP et OMT (caméra, physique, contrôle en l'air,
collisions, adversaires, tableau des résultats, décor et ciel…). Sur le chemin principal (du démarrage à une descente), environ 85 % du code exécuté passe
par une version lisible ; sur l'ensemble du code du jeu (tous les overlays, tous les modes), c'est bien moins (de
l'ordre d'un quart). Une fonction lisible peut durer plusieurs images (fin d'image avec VSync, écran qui
attend une touche) : à chaque VBlank pris pendant qu'elle tourne, l'exe fait son travail d'une image (affichage, son,
manette, cadence). Pas réécrites : les boucles qui attendent elles-mêmes la VSync, le lecteur ou la carte mémoire
(elles ne se vérifient pas d'un bloc), les entrées des overlays.

**Vérification** (`--verifier`, `verifier.sh`) : pour chaque appel vérifié (les 40 premiers de chaque fonction, puis
un sur 64), le code d'origine est exécuté d'un bloc depuis l'état d'entrée, accès au matériel notés ; puis, depuis le
même état, la version lisible, accès au matériel rejoués ; registres de sortie et registres préservés, GTE, RAM et
scratchpad doivent être identiques (sauf la pile morte et la zone où le BIOS sauve les registres). Passes suivantes
(`--verifier-seulement`) pour les fonctions appelées seulement pendant l'appel vérifié d'une autre ; « couvert » :
part du code d'origine exécutée pendant les appels vérifiés. `PARCOURS=tous ./verifier.sh` : descente du Big Air et
cinq parcours de 15 000 images aux boutons tirés au hasard (`--hasard F-G:graine` : menus, modes, descentes ; ils
passent par SBC1, SBC2, FREE, BP, HP et OMT), sur le disque du Remix et sur le disque d'origine. Un appel dont le code
d'origine dépasse 20 millions de blocs (attente) n'est pas vérifié ; après trois, la fonction ne l'est plus.
Chaque fonction compte un coût moyen d'instructions d'origine (cadence du jeu) : le calcul est le même, la cadence peut
glisser de quelques images (pendant les chargements) par rapport à `--sans-lisible`.

Outils : `python tools/fonctions.py FS dis ADRESSE [--ovl X]` (désassemblage avec labels, chaînes et adresses
calculées), `liste`, `tout` ; `--couverture liste résultat` (fonctions appelées avec leur code d'origine).

## Compiler

```sh
CC=/chemin/vers/clang ./build.sh        # llvm-mingw ; donne build/cb2native.exe
```

## Lancer

Mettre `scph5502.bin` (BIOS PAL) à côté de `cb2native.exe`, puis glisser le `.chd` du Remix sur l'exe (ou le mettre
dans le même dossier).

Touches : flèches, X = croix, C = rond, S = carré, D = triangle, Entrée = START, Retour arrière = SELECT,
Q/E = L1/R1, A/Z = L2/R2, Échap = quitter. Une manette Xbox (XInput) marche aussi.

Tests sans fenêtre : `cb2native.exe --headless 3000 --press 2200-2206:START --shot 2300:titre.png --wav son.wav disque.chd`
(`--no-cd-audio` coupe la musique pour n'écouter que les voix du SPU, `--trace` journalise CD / SPU / carte,
`--card f.mcd` branche une carte, `--menu-key F:onglet:ligne` actionne une ligne du menu à l'image F,
`--menu-shot onglet img.png` capture le menu à la fin, `--scale N` rend en xN ; sans fenêtre, x1 par défaut ; `--no-subpixel` garde les sommets entiers, `--no-perspective` le placage affine).
