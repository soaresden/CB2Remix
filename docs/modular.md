# Remix modulaire : un interrupteur par mod, et un code de configuration

`remix/modular.py` découpe le Remix (v23) en 11 mods indépendants. Le site (onglet Patchs), `make_remix.py --config` et le
patcheur Batocera utilisent le même paquet (`remix/cb2remix_mods.json.gz`, 31 Ko) et donnent **le même fichier, à l'octet
près**.

| id | Mod | Ce que ça touche |
|---|---|---|
| `unlock` | Tout débloqué | INIT (valeurs de départ), MAIN_SEL 0x80063EA8 (riders sélectionnables avec une ancienne sauvegarde) |
| `special` | Planches SPECIAL partout | MAIN_SEL 0x8005B0C4 + lectures de 0x80057442 |
| `hardmirror` | Hard + Mirror | exe 0x8004F878–0x8004F89F, MODE_SEL (dont 0x800647DC : 3e ligne de la télé), étiquette « H+M L1+R1+X » dans `TITLE/MODE_SEL.FBD` |
| `riders` | Boss, Gray et Snowman en championnat (Snowman avec ses animations et son squelette, v29 : remix/snowtod.py ; voix de Gray et Snowman en Boarder Cross, v32 : remix/voices.py) | caves de l'exe, MAIN_SEL, SBC1/SBC2, ENEMY1, EFCT_SBC (plaques), LOCTBL, paquets de modèles, voix de Boss (fin du film d'intro coupée) |
| `outfits` | Tenues cachées de Cindy et Irin | MAIN_SEL (grandit : déplacé à la fin de SBCMOVE.STR, coupée), exe |
| `max` | Stats MAX | MAIN_SEL + écrans de course |
| `air` | Figures en l'air | overlays de course |
| `ramming` | Chocs en Boarder Cross | exe 0x80028BF4–0x80028D3C, SBC2 |
| `bam` | Big Air Master | TM |
| `lift` | *Retiré en v25 (le joueur préfère la célébration et le replay d'origine) ; gardé dans les codes.* | (FREE 0x8005D5A4 — voir `freestyle_lift.md`) |
| `progress` | Progression dans le jeu (SELECT sur l'écran des modes) | fin de MODE_SEL (82 secteurs : déplacé à la fin de STAFFE.STR, coupé), crochet 0x800643B4, début du tas de MODE_SEL (exe 0x800100B4) — voir `progression.md` |
| `skipq` | Compétition sans qualifications | exe 0x800291CC–0x8002934B, SBC1 0x8005B058 (docs/competition.md) |

Écran titre : « REMIX » à côté du « 2 » (`remix/title.py`, dans `ETC/CB2T1E.FBD` et `CB2T2E.FBD`) dès qu'un mod est choisi
(`brand`, ajouté automatiquement ; avec `riders` les deux fichiers sont déplacés et leurs copies le portent déjà).

`max` et `air` partagent la lecture de la manette (`input`, ajoutée automatiquement). Sans `air`, les sauts du code
partagé vers la partie « contrôle en l'air » retournent directement au jeu (`input_noair`).

## Vérifications

- tous les mods = build de référence (v22 : 806 secteurs identiques) ; aucun mod = disque d'origine ;
- moteur JS (`disc.js` `applyMods`) = moteur Python sur plusieurs combinaisons ;
- émulateur (Beetle PSX) : chaque mod seul et « tous sauf un » (18 images) démarrent, passent les menus et jouent une
  manche de compétition ;
- « 100 % à gagner » (tout sauf `unlock` et `special`) : 4 riders seulement sur une nouvelle partie (0x80057440 = 0xF),
  miroir et hard verrouillés, R1 : MAX présent (rider), ligne MAX sur l'écran BOARD.

## Le paquet

Opérations par mod, relatives au disque d'origine : mots de 32 bits (`w`, avec la valeur d'origine vérifiée), octets
(`bs` : copiés depuis le fichier d'origine ou nouveaux), ajout à la fin d'un fichier (`append`), entrées de répertoire
(`rec`), secteurs entiers (`sec`, copies depuis le disque + octets nouveaux), image 4 bits recomposée à partir de
rectangles de l'image d'origine (`px4`), portraits décodés d'une vidéo du disque du joueur (`face`, mod `crew`).
Aucune donnée du jeu n'y est stockée : ce qui vient du jeu est copié depuis le disque du joueur.

Régénération (après un changement du Remix) : `make_remix.py --release` (écrit aussi `build/patches.js` avec
`window.REMIX_MODS`), ou :

```
python3 remix/modular.py PAL.chd "Remix v16.chd" PAL_fs remix/cb2remix.delta.gz remix/cb2remix_mods.json.gz
```

## Code de configuration

`CB2-XXXX-XXXX` : 1 octet de version, 2 octets de mods (bit i = i-ème mod du tableau ci-dessus), 1 octet d'options
(bit 0 : musiques US ; bits 1-3 réservés : intro, 60 Hz), jusqu’à 8 octets de tenues du Prêt-à-porter (bit i = entrée i de
`skins/index.json` du site), octets nuls de fin retirés, puis 1 octet de contrôle (crc32 & 255), en base32 Crockford.
Exemples : `CB2-07ZG-FX0` = Remix complet, `CB2-07Y0-EDR` = 100 % à gagner (avec la page de progression et l'arrivée express), `CB2-040B-W` =
aucun mod. Les codes d'avant la v18 (sans le bit `progress`) restent valables.

Le code est écrit dans le disque construit (descripteur de volume, secteur 16, octet 900, zone inutilisée par le jeu) :
le site et le patcheur reconnaissent un jeu déjà patché et affichent son code.

```
python3 make_remix.py original.chd --config CB2-07Y0-6BG      # (les tenues : avec le site)
python3 CB2_Remix_Patcher.pygame source.chd dest.chd --code CB2-07Y0-6BG [--us usa.chd]
```

Sur Batocera, le patcheur ouvre un écran d'interrupteurs (croix haut/bas, A = cocher, START = construire) et part du
code de `cb2remix_code.txt` (à côté du .pygame) s'il existe ; il y enregistre le dernier code utilisé.

## Intro

Les films d'intro européen (`OPMOVIEE.STR`) et américain (`OPMOVIEA.STR`) ont exactement la même taille : c'est le
même film ré-encodé. Le choix de l'intro n'apporte donc rien ; le champ est réservé dans le code (pour « sans intro »
plus tard : le film est lancé par INIT, table de 4 chemins à 0x8005F700).

## Télé du menu : Hard + Mirror (v17)

Sur l'écran de sélection de mode, la télé affiche des aides en images (texture page (704,256) de `TITLE/MODE_SEL.FBD`,
80×24 pixels) : « HARD L1+X » (si le Hard est débloqué), « MIRROR R1+X » (si le Mirror l'est) et une troisième,
« GHOST L2+X », que le jeu n'affiche jamais (`func_80064798`, case 2 : toujours éteinte). La v17 :
- redessine cette 3e image en « H+M L1+R1+X » avec les lettres des deux autres (recette `remix.HM_LABEL`, appliquée au
  fichier du joueur : aucun pixel du jeu n'est stocké) ;
- l'affiche sur Competition comme la ligne HARD (0x800647DC : `j 0x80064820` → `j 0x800647E4`), donc seulement quand le
  Hard est débloqué : en « 100 % à gagner », le Hard + Mirror se débloque avec le Hard.

## Planche MAX (dans le mod `max`, v23, ligne MAX en v24)

Écran BOARD : une ligne **MAX** sous SPECIAL (sous TYPE-3 tant que la SPECIAL du style est verrouillée). Bas sur la
dernière ligne la choisit (le jeu, lui, ne bouge pas), Haut la quitte (Haut est retiré de la manette tant que MAX est
choisie, puis jusqu'à ce qu'il soit relâché, pour que le curseur du jeu reste en place). « MAX » est le début du
graphisme MAXSPEED de l'écran, recadré, orange quand la ligne est choisie ; le libellé du type n'est plus surligné
(le test « planche d'origine » de la boucle des libellés répond oui) ; les barres passent à 10/10/10.
Écran DESIGN : avec MAX, Gauche / Droite parcourent les **21 motifs** du jeu (0-17 : les 6 de chaque style, 18-20 : les
SPECIAL) au lieu des 6 du style, le carrousel montre les voisins dans toute la liste, « MAX : 21 DESIGNS » en bas.
Le numéro de motif est global dans le jeu : une course charge le motif n de BOARD.DAT quelle que soit la planche
(vérifié dans l'émulateur), voir docs/boards.md.

Course : la table des planches (10 octets par planche : vitesse max, réactivité, stabilité × 3 variantes selon le mode ;
0x800988B0 dans FREE, une copie dans chacun des 9 modes de course) reçoit, à l'entrée du mode de course (exe
0x8001228C, appel du point d'entrée de l'overlay), à la ligne de la planche du joueur (0x8005740A), les meilleures
valeurs du jeu : 165/157/196, 100/110/80, 80/88/80. Code dans `func_8002815C` et `func_8001B774` (fonctions mortes de
l'exe), voir remix/boardmax.py. Un concurrent de l'ordinateur qui aurait la même planche en profite aussi.

## Jicchi, Nick et Kelly jouables (`crew`, v26)

Code et données : `remix/crew.py` ; ses opérations sont calculées par `generate()` directement (hors build de
référence et hors delta). Les trois riders sont des **alias** : le jeu garde un numéro de rider normal (BASE : Jicchi
→ Yaggi, Nick → Jin, Kelly → Cindy, pour les animations, voix, etc.) et une variable ALIAS (1 à 3) dit qu'il s'agit
en fait de Jicchi / Nick / Kelly. Modes autorisés (0x80057420) : 2 Free Style, 3 VS, 5 Big Air, 7 Halfpipe,
8 Board Park (pas 0/1 Compétition ; pas 6 Big Air Master, réservé à Yaggi : y choisir Kelly chargeait à l'infini, v56).

| Partie | Accroche |
|---|---|
| liste de l'écran BOARDER | appels de `func_80063E7C` : JICCHI NICK KELLY après IRIN ; curseur alias ACUR (écran BOARDER) copié depuis ALIAS à l'ouverture (`cinit`, 0x80060218) et vers ALIAS à la validation (`ccom`, 0x800605A8) |
| portrait / nom | `func_80063324` / `func_800637A4` appelées normalement, puis la primitive (v0 − 0x28) est dirigée vers les nouvelles images |
| barres de stats | lignes de D_8007B328 : `sll v0, v0, 2` → STATS (affichage seulement) |
| fichiers en course | `func_8001D1B8` (modèle +0x10, texture +0x24) et `func_8001D694` (Halfpipe… : texture +0x20) : `jal func_80013BD0` → nouveaux fichiers |
| paramètres de course | `sll v0, R, 4` avant le pointeur de paramètres des overlays à un joueur (FREE, TM, HP, BP, OMT, COMB) → les paramètres du rider de l'ordinateur (table de SBC2, places 4 à 6) |

- Code dans des fonctions jamais appelées de l'exe (aucun `jal`, aucun pointeur, aucun saut dedans, vérifié dans tous
  les fichiers) ; données à 0x8001FBC4.
- Nouveaux fichiers (modèle et texture des trois riders, `remix/cpurider.py`) : à la fin du film d'intro, juste avant
  les secteurs du mod `riders` (le film est raccourci de 167 secteurs, avec les modèles du menu). Table de fichiers dans l'exe (MSF + taille),
  numéro de fichier = (entrée − 0x800583E8) / 8 (négatif). Secteurs : copies depuis PLAYER0.DAT / ENEMY1 / ENEMY2 ;
  seuls les octets recalculés du modèle (palette, page, u) sont écrits.
- Portraits : fiches profil de la vidéo `MOVIE/SBCMOVE.STR` (images 318, 344, 330), décodées par le patcheur
  (`mdec_decode`, MDEC version 2, entiers seulement : `disc.js` donne les mêmes octets), détourées, réduites à 64×64
  (affichées en 64×80), 94 couleurs + un contour sombre (fond blanc ou noir
  rempli depuis les bords, halo de compression rongé sur 2 pixels, points isolés retirés). Écrites dans `TITLE/MAIN_SEL.FBD`, zone que les écrans du menu n'utilisent pas
  (VRAM x 832..1023, y 320..383) : visages à x 832 / 864 / 896, palettes en x 928 lignes 320..322, noms (dessinés
  par le Remix, 48×32, 4 bits, palette des noms du jeu en 768,464) à x 960 / 972 / 984, y 352.
- Modèle 3D du menu : celui de la fin du jeu (ENDING/S_CHR/ED_CHR41/51/61.DAT : TMD de 16 parties = les 13 du menu,
  mains à part, planche en plus ; texture dans ENDING/ENDING.FBD, Jicchi x 512 palette 485, Nick 576/486, Kelly
  640/487). L'opération `crewmenu` du patcheur en fait un modèle de menu (mains jointes aux avant-bras, planche
  retirée, 3040 plus bas, texture placée dans la colonne du rider de base), déjà « mappé » pour 0x801C2000, avec sa
  texture (64x256, 8 bits) et sa palette : un fichier par rider (64 004 octets) à la fin du film d'intro.
  Dans le menu, 0x801C1E00..0x801EDD00 est libre (copie de MAIN_SEL.FBD déjà envoyée en VRAM). Les deux appels de
  `func_80064A08` (modèle du rider de l'écran BOARDER) passent par `mdl` : pour un alias, le fichier est demandé à
  la file de lecture du jeu (`func_80013C94` = mode données, `func_80013BD0` vers 0x801C2000), suivie chaque image
  (`func_80013CE0`, depuis l'habillage du portrait) ; une fois là (mot de fin), la colonne et la palette du rider de
  base sont sauvées (StoreImage 0x80029BE0, vers 0x801D2000), celles de l'alias envoyées (LoadImage 0x80029B7C) et le
  modèle est construit avec le pointeur de l'alias à la place de celui de la table 0x8007C4E8 ; en revenant à un
  autre rider, la sauvegarde est remise. L'écran WEAR n'envoie pas ses textures tant qu'un alias est affiché.
- Récompense des 100 % : `acomp` reprend la formule de la page de progression (0x80057440 bits 4..6, 0x80057442
  bits 0..2, 0x80057448/4A/4C = 0x3ff, 0x80057444 et 0x80057446 non nuls, 0x8005743C et 0x8005743E ≥ 10) ; `aval`
  et `amode` passent par elle, donc tant que le jeu n'est pas fini les trois alias restent gris dans la rangée de
  têtes et le curseur les saute. Avec `unlock` (mot 0x2403007F en 0x80063EA8), ils sont disponibles d'office.
  L'annonce (CONGRATULATIONS) est faite par le mod `news`.
- Voix : celles du rider de base, jouées plus graves ou plus aiguës (v55 : voir plus bas, la voix SPU du rider ; ce
  qui suit décrit l'ancien crochet, retiré). La fonction de son de l'exe `func_80015D18`
  (a0 hauteur, a1 voix SPU, a2 échantillon, a3 volume) passe par `vp` : en course (overlay 8), pour la voix 20
  (0x100000) à la hauteur normale 0x5CE, avec un alias pour ce rider de base dans un mode permis, la hauteur devient
  celle de l'alias (Jicchi −1,5, Nick −4, Kelly +3 demi-tons : 1363, 1179, 1767). Pas `aval` ici : son test du mod
  `unlock` lit MAIN_SEL, absent en course. Vérifié dans l'émulateur (appel forcé : 0x5CE avec Jin, 0x49B avec Nick).
- Classements (`remix/crewrank.py`) : les records gardent le numéro de l'alias (7, 8, 9) et les écrans RANKING montrent
  sa tête. La fonction de record de FREE (0x80089F34), HP (0x80089754) et OMT (0x80087450) copie le rider reçu dans un
  registre à son début : ce « addu sX, aY, zero » saute vers `rr`, qui met 6 + ALIAS quand l'alias est choisi pour ce
  rider de base dans un mode permis. Le dessin d'un record (même code dans FREE, HP, BP, OMT, MODE_SEL ×3, MAIN_SEL ×3) :
  icône 16 × 16 par une table de 7 mots (u, v, palette, sur la pile en sp + 0x38) et page de texture par une autre
  (sp + 0x58, 0x17 = VRAM (448, 256), pleine) ; pour 7..9, `ia` donne le mot d'une table à nous et `tb` la page 7
  (VRAM (448, 0), vide sur ces écrans) où les trois têtes (12 × 16) et leurs palettes (480, 0..2) sont envoyées par
  LoadImage à chaque dessin ; dans MAIN_SEL, les têtes de la rangée BOARDER déjà en VRAM (960, 324), page 0x1F. Le test
  « rider < 5 » (pas d'étiquette de planche pour Boss, Gray, Snowman) passe par `bc`, qui compte les alias comme 0..2.
  Les têtes viennent de TITLE/MAIN_SEL.FBD (opération `icons`), copiées dans chaque overlay par la nouvelle opération
  `fcopy` (octets d'un fichier tel qu'il est déjà modifié). Vérifié : record de half-pipe battu avec Kelly (octet 9,
  sa tête au classement), records forcés à 7/8/9 au classement d'avant course (MAIN_SEL) et de fin de half-pipe.
- 2 joueurs (mode 3, Free Style à deux, overlay VS) : l'écran BOARDER est le même qu'à un joueur, ouvert pour le
  joueur 1 puis pour le joueur 2 (manette 2) ; `func_80060200(a0, a1 = joueur)`, le joueur reste dans s6 jusqu'à la
  validation. ALIAS2 (0x8001FC98) est l'alias du joueur 2 : `cinit` prend le rider 0x80057412 et ALIAS2 quand a1 ≠ 0,
  `ccom` range ACUR dans ALIAS2 quand s6 ≠ 0. Hub à deux : noms du joueur 2 en 0x8005FFF0 / 0x80060080 (`nwH2`),
  changement rapide du joueur 2 en 0x8005FD48 (`navH2`). Course : `LoadRaceRiders` charge en VS le modèle VS/1P du
  joueur 1 (0x8001D3AC, case +0x10), le modèle VS/2P du joueur 2 (0x8001D3E8, +0x14) et sa texture (0x8001D644, +0x28) ;
  `ld` reconnaît la case et prend pour le joueur 2 une copie de modèle à lui (`remix/vs2p.py` : les fichiers VS/2P sont
  ceux de VS/1P avec chaque palette 7 lignes plus bas et u + 128, sauf les polygones de la page 8 à v < 64 : v + 64 ;
  vérifié identique sur les 5 modèles VS et 3 modèles FR du jeu), trois fichiers de plus à la fin du film d'intro
  (ENT3, IDX3). Stats : `vs_initRacers` (VS 0x80064DFC, rider dans s2, numéro du coureur en sp + 0x408 : 0 = joueur 1,
  1 = joueur 2) passe par `rpv`.
- Place dans l'exe : les blocs de code sont répartis dans les fonctions mortes ; `place()` refuse désormais une branche
  conditionnelle vers une autre zone (son décalage 16 bits serait tronqué : c'était le cas de `mdl`, `strip`, `nav`,
  qui ne marchaient que parce que leurs morceaux tombaient côte à côte). 25 petites fonctions mortes de plus (1 280
  octets), vérifiées contre tous les sauts, branches et pointeurs de tous les fichiers.
- Vérifié dans l'émulateur (2 manettes) : joueur 1 Jicchi, joueur 2 Nick (écran BOARDER « 2P », portraits, modèles
  3D du menu, hub « 1P JICCHI / 2P NICK »), course à deux avec les bons modèles et textures, et les paramètres de course
  de chacun (pointeur +0x54 des coureurs) ; Free Style à un joueur inchangé.
- Limites : animations et nom en course sont ceux du rider de base.
- Versus, vérifié dans le code (v28) : la seule « voix » d'une course est le grognement de collision du rider (canal
  0x100000 à 0x5CE, échantillons 0xD / 0xE de la banque de voix : FREE `func_80074768`, SBC2 `func_800746F4`) ; dans
  VS, un seul appel (`func_80073BF0`, collision entre les deux riders, un seul échantillon, sans joueur) : pas de voix
  propre au joueur 2 à transposer (`vp` applique celle de l'alias du joueur 1). Le relais `func_8007E62C` (VS) /
  `func_8007F134` (FREE) n'est appelé par personne. L'écran RESULTS du VS n'a ni noms ni têtes (« 1P / 2P » et scores).
- Vérifié : émulateur (verrouillé / 100 % / `unlock` sans progression), Free Style, Big Air, Halfpipe, Board Park ; crew seul et avec tous les mods) ; JS = Python ;
  patcheur Batocera = build Python.

## Vue arrière (`rear`, v26)

Code : `remix/rear.py` (opérations calculées par `generate()`). Les courses règlent leur caméra à chaque image par
`GsSetView2` (libgs, exe 0x80030984), qui écrit GsWSMATRIX (0x80058E20) ; la vue est relative au rider (l'origine
du monde est le rider). Rond maintenu (0x8004FBF0, bit 0x20) dans un overlay de course (mot 0 de l'overlay = 8, sauf
ENDING) : à la fin de `GsSetView2`, GsWSMATRIX et sa copie de travail (0x80059220) tournent de 180° autour de l'axe
vertical de la caméra passant par le rider (lignes X et Z opposées, v33) : la caméra passe devant le rider et regarde
derrière lui avec le même angle par rapport à la pente. La caméra de course suit la pente (0 à 5° sur le plat,
jusqu'à ~34° dans les descentes) ; la v26 tournait autour de la verticale du monde (colonnes opposées) : dans les
grandes descentes, la caméra devant le rider regardait encore vers le bas et ne montrait que la neige. Vérifié sur la
piste de la manche 2 (descentes, plat, porte de checkpoint visible derrière). Code dans deux fonctions mortes de l'exe
(0x800280B8, 0x8002E7D0).
Limite : le jeu ne dessine que la piste devant le rider, des trous blancs peuvent apparaître au loin derrière.
`GsSetRefView2` (0x8002F830) n'est pas la caméra de course : il est appelé des dizaines de fois par image pour
d'autres rendus.
- Rangée de têtes (v26) : en bas de l'écran BOARDER, 10 têtes 16x16 dans l'ordre de la liste (YAGGI JIN CINDY IRIN
  JICCHI NICK KELLY BOSS GRAY SNOWMAN), celle du curseur plus grande, celles des riders non disponibles en gris
  (bits de 0x80057440, ou tous si le mot du mod `unlock` est là ; Jicchi/Nick/Kelly selon le mode), en 2 rangées de 5
  sous le titre BOARDER. Têtes faites par
  le patcheur à partir des portraits du menu (opération `icons`, 4 bits, VRAM x 960 y 324, palettes x 928 lignes
  340..343) ; dix POLY_FT4 écrits par `strip` et chaînés juste après le nom tagué (le menu dessine avec l'origine au
  centre de l'écran : +160, +120).

## Annonces de déblocage (`news`, v26)

Code et données : `remix/news.py`.

- La boucle principale de l'exe (0x80012260…) charge chaque overlay puis appelle `func_8001B668`, l'entrée de
  l'overlay, `func_8001B718`. Ces deux appels deviennent `npre` / `npost` (exe, fonctions mortes 0x8001E630 et
  suivante, état sur 32 octets : VALID, MASK, CNT, SNAP) :
  - `npost` : en quittant un menu (mot 0 de l'overlay : 5 = MODE_SEL, 6 = MAIN_SEL), SNAP = les mots de progression
    0x8005743C..0x8005744F (ceux de la carte mémoire), VALID = 1 ;
  - `npre` : en entrant dans un menu, ce qui est apparu depuis SNAP (bits passés de 0 à 1) s'ajoute à MASK :
    0x7440 bits 4..6 (Boss, Gray, Snowman), 0x7442 bits 0..2 (planches SPECIAL), 0x7444 / 0x7446 (Mirror, Hard),
    0x743C / 0x743E en hausse (pistes), 0x7448 / 4A / 4C (trophées).
  Ce qui se passe pendant les courses (overlays 8) est donc annoncé ; une carte mémoire chargée dans un menu ne
  l'est pas (SNAP est pris en quittant le menu). Au démarrage, VALID = 0 : rien jusqu'à la première sortie de menu.
- Affichage : le hub de MAIN_SEL (BOARDER / COURSE / BOARD / OPTIONS / START), où l'on revient par SELECT après une
  course (EXIT passe par le titre et MODE_SEL : l'annonce attend le hub). Son appel par image de `func_8005BFD0`
  (0x8005B280) devient `nhub` (fonctions mortes de MAIN_SEL : 0x8007586C, 0x80079F3C, 0x80075118 ; table et textes
  en 0x80077E2C et 0x80078F54). Une ligne par élément, texte du jeu (`func_8005E784`), couleur des lettres qui pulse
  de l'or au blanc (32 images), cadre sombre (TILE) placé comme dans `crew` (la dernière lettre est déplacée),
  pendant 210 images du hub (7 s), puis MASK = 0. Si la progression atteint 100 % (`ncomp`, formule de
  `remix/progress.py`) : CONGRATULATIONS, puis JICCHI NICK KELLY UNLOCKED si `crew` est là (sa table BASE en
  0x8001FBD4), sinon GAME COMPLETED.
- Vérifié : émulateur (Snowman + trophée simulés pendant une course puis SELECT ; tout à 100 % : 11 lignes ;
  premier passage au hub sans annonce) ; JS = Python.

## Notes du half-pipe en direct (`hplive`, v26)

Code : `remix/hplive.py` (HP.BIN seulement).

- Le score du half-pipe vient d'accumulateurs du run (D_8009AC48..D_8009AC6B) changés en cinq notes de 0 à 100 dixièmes
  par `func_8006A81C` (total, pour le classement et le test de Gray ≥ 37,6) et `func_8006A5C4` (panneau de fin) :
  figures = AC5C / 20, amplitude = AC62 / 8, rotation = (min(AC5E, 7000) + AC60) / 95, réception = min(AC48 × 10, 100) −
  AC64, mérite technique = min(somme / 4, 100) − 3 (AC68 + AC69 + AC6A + AC6B), chacune bornée à 0..100.
- Le panneau dessine une ligne par `func_80086E50` (OT, prim, ligne, note, x, y) et le total par `func_800871B8`
  (OT, prim, total, x + 16, y) ; entrée d'OT = *(*(D_8009BE4C) + 4) + 0xC, primitives en D_80058E0C, page de texture
  du panneau (4 bits, x 320, y 0) posée par un DR_MODE chaîné en dernier.
- La boucle principale du run (`func_8005BFF0`) appelle `func_800757EC` à chaque image (0x8005C2FC) : l'appel passe par
  `hpj` (fonction morte `func_8006AFFC`), qui calcule les cinq notes comme le jeu (sans réécrire AC5E), dessine les
  lignes en haut à droite (x 112, y 28, tous les 12 px), le total, un cadre sombre semi-transparent (TILE 0x62, mode
  de mélange du panneau) et le DR_MODE.
- Vérifié dans l'émulateur : le total monte pendant le run (0 → 1,0 → 2,1 → 3,3 → 5,0 → 6,2) et les cinq notes de la
  fin du run sont celles de l'écran de fin (0,4 / 1,4 / 4,4 / 0,0 / 0,0 ; 6,2).

## Options dans le jeu (`options`, v26)

v37 : le panneau (R1 maintenu) devient un écran REMIX, dans le style de l'écran OPTIONS du jeu : entrée « REMIX » sous
le panneau OPTIONS de l'écran des modes (Bas depuis OPTIONS = curseur 5 du jeu, 0x80070B2C ; Haut pour revenir ; X
ouvre), fond noir, titre en haut à gauche, trois onglets RACE / RIDERS / GAME (Gauche / Droite), Haut / Bas, X bascule,
Triangle ou Rond revient. L'entrée de la manette : la routine de MODE_SEL `func_8005CCE4` (appelée en 0x8005CB94) passe
par `pw`, qui garde les mots de la manette (0x800832BA..C5) et les vide tant que REMIX a la main (le menu du jeu ne
bouge pas). `pw` n'agit que si l'écran des modes est dessiné (compteur `alive` remis à 2 par `opt` à chaque image) :
l'écran OPTIONS du jeu n'est pas touché. MODE_SEL grandit d'un secteur (84, toggles.SCREEN : données et code de
l'écran ; son tas commence 0x800 plus loin).

Code : `remix/options.py` (MODE_SEL + six fonctions mortes de l'exe réservées) ; tests dans `rear.py`, `hplive.py`,
`news.py`.

- Les interrupteurs sont des bits de 0x80057438 (bit à 1 = coupé) : 1 vue arrière, 2 notes du half-pipe en direct,
  4 annonces de déblocage, 8 figures en l'air (`air`), 16 chocs en Boarder Cross (`ramming`), 32 écran large (à 1 =
  actif : coupé par défaut), 64 ligne du radar (`radar`), 128 classement (`radar`), puis les autres mods (section
  suivante) et UNLOCK EVERYTHING (bit 18 depuis la v36 ; 17 = FALLS AS A NUMBER) : le mot 0x80057438 entier. Cet octet fait partie
  du bloc 0x80057434..0x8005744D copié dans la sauvegarde mais n'est jamais lu par le jeu (docs/progression.md) : le
  réglage suit la carte mémoire. À 0, tout est actif comme avant.
- `rear`, `hplive`, `news` lisent leur bit. `air` et `ramming` sont coupés là où leur code vit, dans l'exe (toujours
  en mémoire) : à chaque image de l'écran de choix du mode, `oap` donne aux mots de PATCH leur valeur « actif » ou
  « coupé » (air : les branches de md 0x8004FA44, ax 0x8004FAC8, rm 0x8004FB28 rendues inconditionnelles ; ramming :
  l'entrée de `kc` 0x80028BF4 devient un saut vers la réponse de collision du jeu), seulement si le mot vaut déjà l'une
  des deux valeurs (mod absent : rien n'est touché), puis FlushCache.
- Écran large : l'échelle X de la matrice 0x80059288 (identité recopiée par l'init libgs `func_8002DE88`, puis
  seulement lue par les fonctions de vue) passe de 0x1000 à 0xC00 : le jeu calcule lui-même un champ 16:9, à afficher
  étiré en 16:9 (sans le « widescreen hack » de l'émulateur). Valeur reprise du code DuckStation de PeterDelta pour ce
  disque (SCES-00992 : A7059288 10000C00, github.com/PeterDelta/PCSX2). Vérifié : course de Free Style en 16:9.
- UNLOCK EVERYTHING (dernière ligne, bit 256 = fait, affiché ON) : une action, pas un interrupteur. Premier R2 : mot
  `conf` à 1, trois lignes d'avertissement sous le panneau (`owr`) ; second R2 (`ounl`, dans l'exe) : le bloc de
  progression reçoit les valeurs d'une partie à 100 % (0x743C/0x743E = 10, 0x7440 |= 0x7F, 0x7442 |= 7,
  0x7444/0x7446 = 1, 0x7448/0x744A/0x744C = 0x3FF), bit 256 mis, `conf` remis à 0. Bouger le curseur annule
  l'avertissement. La sauvegarde garde le tout (pas de retour arrière). Sert à essayer tous les modes et toutes les
  options d'un coup ; débloque aussi Jicchi, Nick et Kelly (porte 100 % de `crew`).
- Tampon de primitives du panneau : 0x801F8000 + 0x2000 par image (0x801F0000..0x801FF000 n'est pas touché sur cet
  écran). À 0x800 il débordait sur celui de l'autre image (3 images sur 60) ; à 0x1000, l'avertissement (0xB9C
  octets sans lui, plus de 0x1000 avec) figeait le jeu.
- Écran de choix du mode : l'appel de `func_80028BDC` en 0x800643E4 (fonction de la télé, chaque image) passe par
  `opt`. R1 maintenu : panneau REMIX OPTIONS (texte du jeu `func_80012CA0`, cadre sombre) ; L1 descend le curseur
  (ligne dorée), R2 bascule la ligne.
- Vérifié dans l'émulateur : curseur et bascules ; mots de l'exe changés et remis (air, ramming) ; course de Free
  Style avec air et ramming coupés ; notes du half-pipe absentes avec le bit 2 ; vue arrière normale avec le bit 1 ;
  annonce non lancée avec le bit 4. Pas encore vérifié : l'octet relu après un vrai enregistrement puis chargement de
  la carte.

## Tous les mods réglables dans le jeu (`options` + `remix/toggles.py`, v28)

- Le panneau REMIX OPTIONS a 18 lignes (10 visibles, la liste défile avec le curseur) ; ligne i = bit i du mot
  0x80057438 (32 bits : 0x80057438..0x8005743B sont sauvegardés et jamais lus par le jeu). Bits 0..7 : vue arrière,
  notes du half-pipe, annonces, figures en l'air, chocs, 16:9, ligne du radar, classement ; 8..16 : `special`,
  `hardmirror`, `riders`, `outfits`, `max`, `bam`, `progress`, `skipq`, `crew` ; 17 : FALLS AS A NUMBER (v36) ; 18 : UNLOCK EVERYTHING (fait).
- Les « sites » de chaque mod (`remix/toggle_sites.py`, 232 mots) : les mots du jeu qu'il change et que le jeu atteint
  (instructions remplacées, données), pas son code dans des fonctions mortes (que plus rien n'atteint une fois les
  sites remis). Trouvés une fois depuis le désassemblage (fonction morte = aucun appel, saut ni pointeur dans aucun
  fichier ; plus les zones que les mods déclarent). Exclus : les débuts de tas de MAIN_SEL / MODE_SEL (0x8001003C,
  0x800100B8, 0x800100B4 : ces fichiers ont grandi) et l'appel de l'overlay 0x8001228C (déjà pris par `max`, chaîné).
- La table (groupe par mod et par fichier : bit, sorte, nombre, adresse et mot témoins ; entrées : index du mot,
  mot d'origine, et pour l'exe le mot modifié) et la routine `tap` sont à la fin de MODE_SEL, qui grandit d'un
  secteur de plus (`padto` à 83 secteurs d'abord : même adresse avec ou sans la page de progression ; son tas commence
  ensuite, mot 0x800100B4 écrit tel quel). À chaque image de l'écran des modes, `tins` (code des options) copie le
  bloc en 0x801F2000 (RAM libre dans toutes les scènes : vérifié avec un motif à travers les menus, le Free Style, le
  2 joueurs, le half-pipe et la Compétition ; la page de progression dessine donc maintenant en 0x801F4000 / 6000) et
  remplace, dans l'exe en mémoire seulement, l'appel de l'overlay de la boucle principale (0x8001228C) par `jal tap`,
  après avoir gardé l'appel qui y était (celui du jeu, ou celui de `max`) en 0x801F3FFC.
- `tap`, à chaque scène avant l'overlay : groupe d'un overlay, mod coupé, et l'overlay qui vient d'être chargé a
  encore le mot modifié au premier site (il arrive modifié du disque) → mots d'origine remis ; groupe de l'exe, si le
  mod est sur le disque (un mot de son propre code est là) → chaque site reçoit son mot modifié ou d'origine selon
  l'interrupteur ; puis FlushCache et l'appel gardé (ou l'overlay directement si `max` est coupé). Un mod coupé prend
  donc effet en quittant l'écran des modes.
- Restent en place même coupés (sans effet sur le jeu) : les fichiers ajoutés (modèles, voix, textures), les
  couleurs et plaques de nom échangées Boss / Jicchi de `riders` dans ENEMY1 / EFCT_SBC, l'indice de la télé de
  `hardmirror`, le code des mods dans les fonctions mortes.
- Vérifié dans l'émulateur : défilement ; MAX coupé (MAIN_SEL : les 33 mots d'origine, plus de « R1 : MAX ») ;
  SPECIAL, riders et Jicchi/Nick/Kelly coupés (mots de l'exe et de MAIN_SEL d'origine, écran BOARDER du jeu, course
  du Free Style) ; remis (mots modifiés) ; page de progression.

## Classement et radar de course (`radar`, v27)

Code : `remix/radar.py` (SBC2.BIN, deux fonctions mortes : code dans `func_8007D614`, données dans `func_8007BEB8`).

- Boules des chutes (v35) : la rangée de boules du bas à gauche (sprites 8 × 8 du modèle n° 8 de D_8009ABE0, dessinés
  par `func_80078E58`, appelée en 0x8006D12C avec x -0x98, y 0x68) passait sous la ligne. Avec la ligne active,
  `rfall` (dans `func_8007BEB8`, après les données) leur donne y -0x7C : en haut à gauche, à la place de la barre
  d'origine, au-dessus de TIME. Ligne coupée : à leur place d'origine. Trouvé en neutralisant une à une, en mémoire,
  les fonctions qui utilisent ces modèles.
- Les boules comptent le champ rider + 0xCDE (`func_8006D0C0` le passe en a3) : une grosse boule par dizaine, une
  petite par unité. v36 : option FALLS AS A NUMBER (bit 17 des options ; UNLOCK EVERYTHING passe au bit 18) : une seule
  boule et « x13 » dans la police du HUD de SBC2 (`func_8008AFC8`). `rfall` garde HI et LO (le `mult` de l'appelant est
  en cours pendant l'appel : `mfhi` / `mthi`, `mflo` / `mtlo`).

- La barre de progression du Boarder Cross de la Compétition (en haut à gauche, S … F) est dessinée par
  `func_8006D2A4` de SBC2 (appelée en 0x8005F56C avec le tableau des coureurs D_8009146C, 8 × 0x1288 octets) :
  bande translucide (TILE 0x62, x -0x90, y -0x78, 0x70 × 0xD, rectangle en sp + 0x18), puis par coureur un carré 4×4
  à x = -0x90 + (0x70 - 4) × `func_8007E4B0`(piste, coureur + 0) / 255, y = -0x78 + 1 + place, couleur de la table
  D_8008DD88 (rouge, vert, bleu, jaune, magenta, cyan, blanc, noir) selon la place (coureur + 3), chaque carré dans
  sa propre entrée de l'ordering table (3, 4, …, les plus basses dessinées en dernier), celui du joueur clignotant
  (sp + 0x70) ; enfin la bande et les lettres S et F. Coureur + 0x58 = place dans la course (1 à 8).
- Places de l'effectif de la Compétition : YAGGI JIN CINDY IRIN JICCHI NICK KELLY BOSS ; le joueur a la place
  `g_rider` (Boss, Gray ou Snowman joueur remplacent Jicchi, Nick ou Kelly).
- Crochet : 0x8006D410 (« addu s3, zero, zero », début de la boucle) → `rad`. Option coupée (bit 64 de 0x80057438) :
  retour à la boucle d'origine. Sinon : la bande devient une longue ligne sombre en bas de l'écran (x -0x8C, y 112,
  0x110 × 6 ; la place et la vitesse finissent en y 108, l'écran en 123 ; S et F suivent ses bouts ; son gris vient de
  sp + 0x7C, mot libre du cadre de pile, lu en 0x8006D58C à la place du 0xFF d'origine, 0xFF option coupée), les dix
  têtes de la rangée du menu BOARDER (YAGGI JIN CINDY IRIN JICCHI NICK KELLY BOSS GRAY SNOWMAN, faites par les
  opérations `face` et `icons` du mod crew dans TITLE/MAIN_SEL.FBD, recopiées ici par `fcopy` ; le mod les répète
  pour marcher seul) envoyées à chaque image par LoadImage en VRAM (768, 472) (4 bits) et leurs palettes en
  (768.., 490) : zone vide pendant la course, vérifiée sur les 8 pistes de la Compétition. Par coureur : SPRT 16×16
  (ordinateur : tête de sa place ; joueur : tête de `g_rider`, ou de l'alias du mod crew s'il est choisi pour ce
  mode, même test que la voix) posé sur la ligne en y 107, le joueur entouré d'un contour jaune qui clignote comme le carré d'origine, et un DR_TPAGE
  de la page des têtes en tête de chaque entrée (le texte du HUD, S et F compris, change la page dans les mêmes
  entrées). Retour en 0x8006D540 avec s2 (primitives) et s6 (entrée suivante) comme la boucle les laisse.
- Classement (bit 128 coupé), dessiné par `rank` avant la ligne, dans l'entrée 3 de l'ordering table comme le texte
  du HUD : trois rangées (la place devant le joueur, la sienne, celle derrière ; 1er à 3e quand il mène, 6e à 8e quand
  il est dernier ; place = coureur + 0x58) en x 76, y -24, 18 pixels d'écart : la place (« 1ST »…, texte de SBC2
  `func_8008AFC8` avec la police D_8009BBC0, couleur par `func_8008B354` : or, argent, bronze, blanc, qui scintille avec
  VSync(-1)), la tête (contour jaune pour le joueur) et l'écart avec le joueur en secondes (« -1.2 » devant, « +0.8 » derrière,
  rien sur sa rangée, « -- » sans mesure), sur
  un cadre sombre translucide (TILE 0x62 précédé d'une page en mode moitié-moitié). Le texte prend ses primitives à
  D_80058E0C, que la fonction de la barre garde dans s2 et réécrit à la fin : `rtext` les synchronise autour de
  l'appel (sans ça, les deux se recouvraient et le jeu se figeait). Mots libres du cadre de pile pendant `rad` : 0x24,
  0x2C, 0x5C, 0x64, 0x6C, 0x74 (0x7C : gris de la ligne). Ligne coupée (bit 64) : retour à la boucle d'origine avec
  ses registres (s1 = primitive + 0xA, a2 = 0xFF000000, s7 = 0xFFFFFF) ; les deux coupés : rien n'est changé.
- Écarts, chronométrés par portes : coureur + 0 est le segment de la piste (un peu moins d'une seconde chacun) ;
  `rgate` note pour chaque coureur le compteur de VSync (16 bits) à son entrée dans chaque segment, dans un anneau de
  32 mots ((segment + 1) << 16 | compte) par coureur, dans deux fonctions mortes de SBC2 utilisées comme RAM
  (0x8006C488 : coureurs 0 à 3, 0x80074F48 : 4 à 7), vidées quand le panneau n'a pas été dessiné depuis 30 images
  (nouvelle course, recommencer). Devant : (entrée du joueur dans son segment) - (entrée de l'autre dans ce segment) ;
  derrière : (entrée de l'autre dans son segment) - (entrée du joueur dans ce segment) ; en 1/50 s, affiché en
  dixièmes. Précis à l'image, mis à jour à chaque porte, comme les temps intermédiaires d'une vraie course.
- Première version en haut à gauche (barre plus haute, deux rangées) : têtes trop serrées sur 112 pixels ; la ligne du
  bas en fait 272.
- Vérifié dans l'émulateur : têtes et contour en course, option coupée (barre et carrés d'origine en haut), alias
  (tête de Jicchi pour le joueur), zone de VRAM vide sur les 8 pistes. COMB.BIN a une barre du même genre à 2 coureurs
  (`func_8006C884`), pas modifiée.

## Boost de figures (`radar`, v43 : `remix/boost.py`)

À la SSX / Speed Freaks, dans le Boarder Cross de la Compétition. Ligne SSX STYLE BOOST de l'onglet RACE de l'écran
REMIX (bit 19 des options, actif par défaut ; le tableau des onglets passe à 16 octets par onglet, RACE en a 9).

- **Jauge** (0..480) : en l'air (rider + 0x3E ≠ 0), +1 par image de jeu (25 / s), +2 tant qu'une figure joue
  (mouvement + 0x6C4 ≠ 47, le saut simple), +1 tant qu'une touche de figure est tenue (L1 L2 R1 Triangle Rond Carré) ;
  ces points restent « en attente » (en blanc translucide dans la barre) et ne comptent qu'à une réception propre
  (10 images sans chute, + 0x740), avec 25 de bonus après 15 images en l'air ; une chute les perd. Exemple mesuré :
  un saut avec grab de 17 images = 41 + 25.
- **R2 au sol** (jauge > 0, pas de chute) : la vitesse du rider (+ 0x48F0, trois mots, environ 400 × son déplacement par
  image) augmente de 1/32 à chaque image tant que le déplacement reste sous 310 (vitesse de pointe normale ~ 230) :
  une vraie accélération, que la caméra suit (v43..v47 ajoutaient la moitié du déplacement à la position après la
  physique : la caméra le montrait par à-coups). Jauge − 4 par image (une jauge pleine = 120 images, 4,8 s).
  Mesuré (v48) : +35 % de distance sur 120 images, montée de 220 à ~315 par image en une seconde, compteur 123 km/h.
- **Barre** sous les temps (x −140, y −54, 80 × 6, entrée 4 de la table d'ordre) : bord clair, fond noir, jauge à la
  couleur du rider (table par `g_rider`), traits aux quarts ; pleine, elle clignote en blanc ; elle flashe à chaque gain.
- **Traînée** (entrée 12, avant le HUD) : les 8 dernières positions projetées par la vue (GsWSMATRIX 0x80058E20,
  translation 0x80058E34 : le rider est l'origine du monde, mêmes unités que la position ; sx = x · H / z, H = caméra
  + 0xA) ; un ruban translucide (moitié-moitié, DR_TPAGE) qui s'affine en s'éloignant du rider, un cœur plus clair,
  coupé à z = 60. Avec la caméra de poursuite, il part de la planche vers le bas de l'écran (la trace est entre le
  rider et la caméra) ; en vue arrière il s'étire derrière. Plus 10 traits de vitesse (POLY_F3) qui partent du rider.
- Une avance de plus de 4000 en une image (nouvelle course, recommencer) remet tout à zéro.

Où : le code (3,4 Ko) tourne en RAM statique (0x801F3100, au-dessus de l'aide de snowtod ; ses variables en 0x801F3F40,
sous B_PTR). SBC1 l'installe à chaque démarrage (l'appel de func_8001BFD4 en 0x8005AEC0 passe par `bins`, rangé
avec l'image dans quatre fonctions mortes de SBC1 : func_8007E4D8, func_80073F20, func_8005EF1C, func_8006FAD8) :
la 1re épreuve passe toujours avant le Boarder Cross. SBC2 : l'appel de la fonction des chutes (0x8005F33C, une fois
par image, après la physique) passe par `btr` (fin de la fonction morte de données du radar) : `bmain` si l'image
est là (mot MAGIC), sinon la fonction d'origine ; `bmain` garde a0..a3 et finit par elle.

v45 : l'entrée REMIX sous le panneau OPTIONS et le titre de l'écran REMIX sont le REMIX de l'écran titre (`title.word` :
Noto Sans Black Italic, dégradé doré, contour, penché), en petit (taille 16 → 60 × 25), calculé à la construction en
16 couleurs, envoyé chaque image dans la VRAM libre de l'écran des modes (x 448, y 0 ; palette en y 64) et dessiné en
SPRT avec son DR_TPAGE (`dlogo`) ; atténué quand le curseur est ailleurs, il pulse quand le curseur est dessus.

v46 : dans l'écran REMIX, « TRIANGLE BACK » devient un triangle dessiné (deux POLY_F3 : contour vert façon bouton PlayStation, `dtri`, la police du menu n'a pas ce signe) suivi de BACK, et REAR VIEW (CIRCLE) devient REAR VIEW (O).

v47 : l'aide de l'écran REMIX montre des flèches gauche / droite dessinées (deux POLY_F3 de plus dans `dtri`) à la place de « L R » : les onglets se changent avec la croix.

v49 : **MAX pendant la pose** (`remix/maxanim.py`) : après le choix de la tenue, le rider prend la pose et dit sa
réplique ; ces images dessinent les barres avec deux autres copies de la boucle (MAIN_SEL 0x80061300, 0x80061910 :
`lh a0, 0(a1)` → `maxv`) et quatre lectures fixes (0x800644B4, 0x8006450C, 0x8006484C, 0x800648A4 : `addu v0, s2, v0`
→ `maxw`, qui fait aussi la lecture ; le `lh v1, 0(v0)` suivant devient un nop, car le mot d'après, `addiu v0, zero, 1`,
passait avant la routine). Les barres restaient à la valeur du rider. **Boost** : couleur du blouson (Yaggi rose,
Jin orange, Cindy rouge, Irin bleu clair, Boss or, Gray argent, Snowman rouge).

## RETRY en Compétition (v50, `radar` : `remix/boost.py`)

Ligne RETRY ROUND (3 PER CUP) de l'onglet RACE (bit 20, active par défaut). Dans le jeu, RETRY sur l'écran GAME OVER
d'un Boarder Cross remet tout le championnat à zéro (manche = -1, effectif réinitialisé, retour au panneau de départ).
Ici : au premier passage de la boucle de course de chaque Boarder Cross (`bsnap`, avant `bmain`), l'état du
championnat (0x80057458..0x800579A3 : manche, épreuve, …, l'effectif 8 × 0xA8) est copié en 0x801F2AB0 (RAM libre dans
toutes les scènes, vérifié) ; à la sortie de SBC2 (`sbc2_entry` 0x8005B084, code de sortie → `rtr` → `rrest`), si la
manche vaut -1 (RETRY choisi) en Compétition, option active, copie prise et moins de 3 essais utilisés (0x801F3FEC) :
l'état est remis, mode 0 et épreuve 0, et la sortie prend le chemin d'une manche gagnée (0x8005B1A0 :
`func_8005B220`, `func_8001C748(ctx, 1)`) : la manche recommence à son écran « 1st STAGE » (SELECT la passe avec
`skipq`). Le compteur d'essais est remis à 0 au début de SBC1 sur une nouvelle coupe (manche 0, épreuve 0, sauf
après un RETRY : SNAPR = 2). Vérifié dans l'émulateur : échec, RETRY → round 1 rejoué (Big Air puis Boarder Cross),
essais 1/3. (Relancer seulement le Boarder Cross par `func_8001C748(ctx, 2)` laissait l'écran « 2nd STAGE » sans ses
images.)

## Ligne MAX dans le style des planches (v50, `remix/maxlabel.py`)

Les libellés TYPE-1…SPECIAL sont des images 4 bits 64 × 16 (VRAM 320..383 × 496..511 de MAIN_SEL.FBD, palette
0x71FC), dessinées en POLY_FT4 64 × 22 (0x7F7F7F choisi, 0x323232 sinon). Un « MAX » dans ce style (lettres blanches,
ombre orange à gauche, contour sombre, Noto Sans Black Italic) est calculé à la construction avec les indices de cette
palette, écrit dans MAIN_SEL.FBD en VRAM (1000, 360) (place libre), et `msp` saute à `mspl`, qui chaîne le même
POLY_FT4 que le jeu (table d'ordre *(a0 + 0x14 × D_8005AE7C + 4) + 0x34, comme func_8005CC78).

v51 : **couleur du boost selon la tenue portée** : `bcol` lit `g_rider` (0x80057408) et `g_jacket` (0x8005740C) et
prend la couleur dominante de cette veste dans une table rider × veste (6) relevée dans l'émulateur sur l'écran
BOARDWEAR (tenues cachées de Cindy et Irin : vestes 3..5, l'écolière d'Irin en bleu ; vestes sombres en gris acier pour
que la traînée se voie), rangée dans SBC2 après `rtr` (0x8007C760 : index d'octets, 0x8007C7B0 : palette).
**Sauvegarde après chaque round** : l'écran de résultats du Boarder Cross n'ajoutait la ligne SAVE (sauvegarde de la
coupe en cours, reprise par LOAD dans le menu Compétition, `func_8008601C`) qu'après les rounds 3 et 6 (SBC2
0x8008262C `beq v1, 2` / `5`) : un `b` la propose après chaque round. **Écran REMIX** : le X de l'aide est dessiné en
bleu (deux barres de deux POLY_F3, table `crx` après `tri`).

v52 : **STOP dans la pause du Big Air Master** (`remix/bamstop.py`, mod `bam`) : la session dure 60 s (TM compte ses
images dans D_8009B954, 25 par seconde, -1 pendant l'essai d'entraînement ; fin à 0x5DC). Le menu de pause
(Continue / Restart / Exit, choix écrit dans D_8009B950 via `bx`, exe 0x8002934C) : « Exit » devient « Stop » ; pendant
la session, `bx` met le compteur à 0x5DC et revient sur le chemin de Continue (0x8005CCE8 : la pause se ferme) : le jeu
termine la session lui-même comme à la fin du temps (YOUR GRADE IS…, puis le classement TRICK MASTER). Pendant
l'entraînement, il quitte comme avant. Vérifié dans l'émulateur. (Jusqu'à la v51, Exit rendait le code de fin 5.)

v53 : **Big Air Master, note en direct et NEXT sans nom** (`remix/bamlive.py`, mod `bam`). La note de fin
(func_8007461C) vaut g = min(max(niveau − 1, 0) / 2, 10), niveau = D_8009CF10 (numéro de la figure à faire) ; Gray se
débloque à g = 10 (func_800893C4 : 10 − g = 0), donc à partir de la 21e figure. Sous TIME / COOL / UNCOOL : « GRADE g/10 »
et « GRAY IN n » (figures restantes) ou « GRAY OK! », pour savoir quand Stop suffit pour Gray. La colonne NEXT (`tl`)
appelle la boîte de figure par `nxw`, qui lève un drapeau ; l'appel de la ligne du nom (0x80075908, func_8006A820)
passe par `nnm`, qui la saute pendant ce temps : la figure suivante ne montre que ses touches. Les deux lignes sont
écrites avec la police du jeu (0x8008FFF4) dans l'emplacement de table d'ordre suivant celui de `tl` (qui décale tout ce
qui est lié dans le sien). Code dans la fonction morte func_8007EDA4 de TM. Vérifié dans l'émulateur.

v54 : **Big Air Master** : la note est dessinée comme sur l'écran de fin (le sprite du nom de la note, table
D_80093A18 de 11 entrées de 10 octets, routine func_800133B0, taille normale) en haut à droite, avec « GRAY IN n » /
« GRAY OK! » dessous ; NEXT garde son libellé et les touches. **Musique du menu** : charger le modèle de Jicchi, Nick ou
Kelly passe le lecteur en mode données (func_80013C94), ce qui arrêtait la musique CD de l'écran BOARDER pour de bon
(mesuré dans l'émulateur : volume 6500 → 0) ; `mpoll` la relance à la fin du chargement comme l'entrée de MAIN_SEL
(func_800171B4(3, 2)) : le volume reste à ~6700. Pour la place : `crew` reçoit deux fonctions mortes de l'exe que le mod
options gardait sans s'en servir (0x8001829C, 0x80031180), et `place` de crew essaie toutes les répartitions.

v55 : **voix de Jicchi, Nick et Kelly** : jusqu'à la v54, `vp` changeait la hauteur de la voix 20 de la fonction son de
l'exe (0x80015D18) : c'est la voix des bruits et de la foule (échantillon 0x21…), pas celle du rider. La voix du rider
est jouée par chaque overlay de course sur sa propre voix SPU (0x400000), avec une hauteur rangée dans son bloc de voix
au début de la course (`addiu v0, zero, 0x5CE` puis `sw` : FREE 0x8007EBA4, TM 0x8007E420, HP 0x8007DCE8, BP 0x8007C700,
OMT 0x8007CD70, COMB 0x8007E51C). Ces mots deviennent `jal apitch`, qui rend la hauteur de l'alias quand il est le rider
choisi dans un mode permis (sinon 0x5CE) ; le crochet de 0x80015D18 est retiré (la foule retrouve sa hauteur). Vérifié
dans l'émulateur : Nick en Free Style 1179, Kelly en half-pipe 1767.

v56 : **Big Air Master réservé à Yaggi** : ce mode n'a pas d'écran de choix du rider (le jeu y met Yaggi). Le mode 6
était dans `MODES` de `crew` : si Jicchi, Nick ou Kelly restait choisi d'un autre mode, le chargement du Big Air Master
prenait les fichiers de l'alias et ne finissait jamais (Kelly). Le bit 6 est retiré ; vérifié dans l'émulateur (ALIAS
forcé à Kelly, la session démarre avec Yaggi).

v57 : **Boss en tenue noire** (`remix/bossout.py`, mod `crew`). La tenue « squelette » noire du Boss de l'ordinateur
est déjà sur le disque en texture de joueur : FR/FBD3/BOSS1.FBD (fichier 0xD9), que le jeu ne prenait que pour le
joueur 2 quand les deux joueurs choisissent Boss en VS (texture = 0xD8 + joueur).
- Écran WEAR : MAIN_SEL ne l'ouvrait que pour les riders 0..3 (`slti v0, v0, 4` en 0x80060508, 0x800616F4, 0x80062310 :
  5 maintenant). Pour Boss, une seule rangée comme les ensembles du jeu : `ensd` (0x80061DE8) prend le chemin du
  libellé d'ensemble, `ensu` (0x80062198) ignore haut / bas, `ensr` (0x80061FFC, 0x800620CC) bascule la tenue 0 / 1
  dans les curseurs veste et pantalon ; validée comme g_jacket.
- Aperçu : func_800640AC (envoi des textures du WEAR, tables des riders 0..3 seulement) est sauté pour Boss (`ensp`) ;
  la tenue va dans BOUT (0x8001FCA8) et le modèle est reconstruit par `mdl` de crew, qui appelle désormais `bossk` au
  lieu de `aval` : modèle de menu 4 quand Boss porte la tenue noire. Ce modèle est fait par le patcheur comme ceux des
  alias, depuis le modèle de fin de Boss (ENDING/S_CHR/ED_CHR71.DAT, texture ENDING.FBD x 704, y 256, palette 484),
  mis dans la colonne VRAM du Boss du menu (x 640, y 256, palette 484). Sa tête est tournée d'un demi-tour (option
  `flip` de crewmenu) et ses cheveux retirés (option `drop` : 60 primitives texturées dans un carré blanc, u 96..127,
  v 0..31, que la fin du jeu remplit elle-même ; le Boss du joueur est chauve). `bossk` demande aussi le modèle à
  l'avance quand Boss est sous le curseur (le menu montre l'autre en attendant). Tables de crew à 4 modèles (DATA2) ;
  PENDING / DUMMY passés dans DATA (0x8001FCA0).
- Courses : les chargements de texture du rider du joueur (crochets ld24 / ld20 de crew en 0x8001D55C, 0x8001D644,
  0x8001D938) passent par `bt…` : le fichier 0xD8 / 0xD9 de Boss est xoré avec la tenue du joueur (le joueur 2 en VS
  garde l'autre si les deux prennent Boss). Compétition (mod `riders`, `tex`) : les riders 4..6 prennent
  0xD0 + 2 × rider + (3 veste + pantalon) / 4 & 1 ; avant, une veste / un pantalon laissés par un autre rider leur
  donnaient un autre fichier (Boss après Yaggi veste 2 / pantalon 2 prenait SNOW0).
- Place : code avec les routines de crew (`place`), plus deux fonctions PsyQ jamais appelées (0x80028F94..0x80029014,
  0x8002F5E0..0x8002F644 : aucune référence à aucune adresse de leur corps). Écarté : 0x80025820 (gestionnaire
  d'exceptions, recopié au démarrage) et 0x8001FA98 (entrée au milieu, 0x8001FAAC, 9 appels). La fin de l'exe à partir de
  0x800505B8 est effacée au démarrage (BSS) : rien à y mettre.
- Couleur du boost : gris acier pour la tenue noire.
- Vérifié dans l'émulateur : WEAR (bascule, aperçu, validation), Free Style (BOSS0 / BOSS1 selon la tenue), Compétition
  (Big Air en noir), Jicchi en Free Style inchangé.

v58 : **tenue inédite de Cindy** (`remix/cgrider.py`, mod `crew`). `ENDING/S_CHR/ED_CHRCG.DAT` est un modèle de la fin
que le jeu ne charge jamais (aucun chemin dans la table des fichiers) : c'est Cindy (elle lit l'emplacement de texture
de Cindy dans la fin, x 384 de ENDING.FBD, palettes 480 / 481 : visage, cheveux, veste rouge, pantalon beige, chaussures
rouges tombent juste), plus fine, à talons, queue de cheval, sans planche (15 pièces).
- Menu : 7e tenue de Cindy sur l'écran WEAR (rangée des vestes, 0..6 ; 3..5 : ses tenues cachées du mod `outfits`), dans
  les modes où la course la charge (Free Style, Big Air, Halfpipe, Board Park ; pas en Compétition ni en VS). Modèle de
  menu 5 de crew : `crewmenu` gagne `pal2` (pièces sur la 2e ligne de palette : hanches, jambes, comme le modèle de fin
  de Cindy) et `copy` (le carré u 96..127, v 0..31, blanc dans ENDING.FBD — la fin le remplit — reçoit des cheveux :
  sa frange). Les chunks de menu ont leurs palettes en 0x7600 (2 lignes) ; la sauvegarde de la colonne du rider de base
  passe à MENU_SAVE + 0x404 ; rectangles VRAM courts (COLXY, CLUTYH) et construits par `rcol` / `rclut`.
  `bossk` rend 5 pour Cindy quand BOUT = 6 ; `ensr` fait défiler sa rangée de vestes ; `ensp` montre ce modèle pour la
  tenue 6 et remet celui de Cindy pour les autres. Validée, la tenue devient veste 3 + tenue cachée (mod `outfits`).
- Course : `ldg` (crochet `ld` de crew) charge ses deux fichiers à la place de ceux de Cindy (rider 2, tenue cachée,
  veste 3) ; entrées de fichiers en 0x8001C1A0 (copie morte de la boucle de func_8001C748).
  - Modèle (`cg_pmd`, fait par le patcheur) : les 12 objets de FR/1P/FRFM1.PMD. Ses 15 pièces sont mises dans la pose de
    course de Cindy : pour chaque pièce, la transformation qui envoie la pièce de fin de Cindy (ED_CHR21) sur son objet
    de course (−90° autour de y, échelle 0,59, puis centre / axe principal / longueur) — 15 petites matrices entières
    calculées à la génération (`cgrider.params`). Ses pieds vont avec la planche (objet 3, bottes de Cindy retirées),
    ses semelles noires (18 triangles plats) sont laissées de côté.
  - Taille : le jeu garde le modèle du joueur dans un tampon à la taille du plus gros (Irin, 41 664 octets) ; le modèle
    de fin donnait 80 Ko (blocage à l'écran de chargement : vérifié à 61 et 57 Ko, passe à 40 Ko). Simplification par
    fusions d'arêtes (erreur quadrique, sommets existants, bords des pièces gardés, pas de triangle retourné ; liste de
    paires de sommets dans le paquet, `cgrider.decimation`), puis triangles réunis en quads (type 0x13, deux triangles
    qui partagent une arête et ses UV : le GPU dessine les mêmes) : 35 600 octets.
  - Texture (`cg_fbd`) : ses UV lisent la texture 8 bits de la fin (128 × 256) ; la course veut 4 bits : pièces qui
    partagent des texels regroupées, 16 couleurs par groupe (médiane, entiers seulement), une palette par groupe
    (lignes 493 / 494).
  - Le tout en entiers : disc.js fait les mêmes octets (vérifié).
- Vérifié dans l'émulateur : WEAR (7 tenues en Free Style, 6 en Compétition), Free Style et Halfpipe avec elle, Jicchi
  et Boss en noir inchangés. Non testé : VS, Big Air, Board Park.

v59 : **tenue inédite de Cindy retirée** (`bossout.CG_ON = False`). En course, le modèle converti était trop maigre et
couvert de traînées sombres sur les jambes : pas présentable. La 7e tenue n'est plus proposée (WEAR : 6 tenues), le
menu ne précharge plus son modèle, ses fichiers de course ne sont plus construits. Le code (cgrider.py, cg_* de
modular.py et disc.js, ldg, modèle de menu 5) reste, inactif, pour une reprise.

v60 : **lettres R-E-M-I-X du Board Park** (`remix/bpletters.py`, mod `crew`), à la manière des lettres S-K-A-T-E de Tony
Hawk's : Jicchi, Nick et Kelly ne se gagnent plus avec les 100 % mais en ramassant en une descente les cinq lettres qui
flottent dans le Board Park.
- BP.BIN : la boucle principale appelle à chaque image une fonction vide (func_80074344, 0x8005C31C, comme celle de HP
  qu'utilise hplive) : l'appel passe par `rlx` (fonctions mortes 0x8006EA48..0x8006EE54, `rproj` 0x8006AB74, `rq`
  0x800943B8 ; images en 0x8008ECAC / 0x80093FDC / 0x80070A64 ; tables et variables 0x8007CF1C).
- Rider : D_8009FE24[0], position + 0x2C / 0x30 / 0x34 (32 bits, un rider fait ~265 de haut, y vers le bas), caméra
  + 0x6D8 (H = + 0xA = 150). Projection comme la traînée du boost : (GsWSMATRIX 0x80058E20 (lettre − rider)) >> 12 +
  translation 0x80058E34, écran = x H / z, y H / z (vérifié : le rider tombe sur ses pieds).
- Lettres placées sur une descente enregistrée dans l'émulateur : sur la neige au début, en haut du 1er saut, sur la
  neige, en haut du 2e saut, dans le bowl de la fin (150 au-dessus de la position enregistrée). Prise à moins de 450 sur
  les trois axes (un son) ; dessinées jusqu'à 14 000 (POLY_FT4, demi-taille 220 H / z), images dans la police du logo
  REMIX (remix/fonts, pas un fichier du jeu), 24 × 22, 4 bits, envoyées en VRAM libre (x 384, y 0 ; palette 448, 192).
- Rangée REMIX en haut à gauche (prises en clair, les autres sombres) ; une nouvelle descente (la position saute) remet
  à zéro ; les cinq : bit 31 du mot sauvegardé 0x80057438 (les interrupteurs du mod options utilisent 0..20), la rangée
  clignote, et le MASK du mod news reçoit 0x10000 : bandeau JICCHI NICK KELLY UNLOCKED au retour au menu.
- `acomp` de crew lit ce bit (ou le mot du mod unlock) au lieu de la formule des 100 % ; news : les 100 % donnent
  CONGRATULATIONS + GAME COMPLETED seulement ; UNLOCK EVERYTHING (options) pose aussi le bit 31.
- Vérifié dans l'émulateur : les cinq prises dans l'ordre, bit posé, bandeau au hub, Jicchi choisissable ; sans les
  lettres (progression à 100 %), les trois restent gris ; RESTART remet les lettres à zéro.

v61 : **lettres R-E-M-I-X refaites** (`remix/bpletters.py`).
- Parcours décodé (DATA/CRS/CRS_BS.DAT, partie 1 « CJ ») : 234 sections de 0x38 octets (position monde x, y, z comme
  les riders ; liens ; deux listes d'index ; objets TMD 1-based de la partie 0 : piste, décor, objets, terrain ; sommets
  relatifs à la section). La hauteur du rider = celle des triangles piste + terrain (vérifié sur une descente
  enregistrée, à l'unité près). Objets repérés : portes de slalom (sections 12..28), glissière métallique (52, 53),
  tronc (130..137, voie gauche de l'îlot d'arbres), demi-tube en bois (142..150, voie droite), parking avec deux
  semi-remorques, bus et taxis (186..201). Les camions, troncs et rails sont des murs pour le jeu (on les longe).
- Lettres : R derrière la porte de la section 21, E / M en haut des deux grands sauts, I juste après le bout du tronc,
  X sur le toit du premier camion (prise en le longeant : rayon 900 en x / z, 2300 en y). Rayons par lettre (table de
  16 octets : x, y, z, rayon x / z, rayon y).
- Les lettres tournent (demi-largeur = demi-taille × cos, 32 pas, phase par lettre ; largeur négative = image miroir).
- Écran d'objectifs 300 images au départ de chaque descente et quand les cinq sont prises : GRAB THE LETTERS R E M I X /
  TO UNLOCK JICCHI NICK KELLY / STATUS: LOCKED (rouge) ou UNLOCKED (vert), avec la routine de texte de BP
  (func_80086F14 : OT, prims, chaîne, x, y en pile ; SPRT 8 × 12 de la police ASCII en VRAM x 320, y 256, palette
  992, 460), sprites recolorés, puis un DR_MODE (0xE1000415) lié en dernier. Code `rov` en 0x800931BC, `rli`
  (LoadImage) avec `rproj` en 0x8006AA7C ; tables 0x8007CED4..0x8007D084 (trois fonctions mortes de suite).
- Sons (mesurés en différence de deux descentes identiques dans l'émulateur) : 0x13 à chaque lettre (court, aigu),
  0x12 pour les cinq ; 0x11, 0x15, 0x16 ne s'entendent pas.
- Écran REMIX, onglet RIDERS : interrupteur 21 PARK ICONS JICCHI NICK KELLY (bit posé = lettres absentes). Place : le bloc
  `di1` coupé en deux, les tables tri / crx / lclut déplacées au début de DATA.
- Vérifié : les cinq prises (lettres posées sur la trajectoire du pilote automatique), bit 31, UNLOCKED en vert,
  rangée allumée ; positions réelles calculées sur la géométrie du parcours.

v62 : lettres revues après retour du joueur : on **monte sur les camions** (rampe à l'arrière de la remorque) et on
**glisse sur les rails / troncs** (L1 / R1 une fois dessus). Dans l'émulateur : un rider passé par la rampe roule sur
le toit (y 154390..154520 à z −296800..−298100, la neige 156155 dessous) — X y est maintenant posé (rayon 450 partout)
et ramassé en test (code v61 injecté dans un état du parking). E passe sur la glissière métallique près de son bout
(dessus 47483 à z −96400, rayon y 500 : la neige est 660 plus bas), I sur le tronc près de son bout (dessus 126933 à
z −246100, rayon y 400) : on ne les prend qu'en glissant dessus. M reste en haut du 2e grand saut, R derrière la porte.
(Monter sur un rail n'a pas pu être automatisé : le pilote le longe.)

v63 : **écran REMIX par mode de jeu** (`remix/options.py`) : six onglets COMP, FREE, AIR, PIPE, PARK, GAME au lieu de
RACE / RIDERS / GAME ; chaque onglet de mode liste les options qui jouent dans ce mode (vue arrière, contrôle aérien
dans plusieurs : c'est le même bit, partagé), GAME les réglages de tout le jeu. Les réglages restent dans le mot
sauvegardé 0x80057438 (un seul mot libre dans la sauvegarde : pas de valeurs séparées par mode).
- Place : MODE_SEL passe à 85 secteurs (`toggles.SCREEN` = 0x1000 octets, le tas du menu démarre 0x800 plus loin ;
  vérifié : Board Park et une course Free Style démarrent) ; pointeurs des lignes en demi-mots.

v64 : **réglages par mode** : VUE ARRIÈRE et CONTRÔLE AÉRIEN, les seules options présentes dans plusieurs modes, ont
un bit par mode dans les bits libres du mot sauvegardé (REAR VIEW : COMP 22, FREE 23, AIR 24, PIPE 25, PARK 26 ; AIR
CONTROL : COMP 3, FREE 27, AIR 28, PIPE 29, PARK 30) ; le reste est global (onglet GAME, ou option d'un seul mode).
`pmd` (appelé par `opt` à chaque image de l'écran des modes, avant `oap`) lit le curseur (0x80070B2C : 0 COMP, 1 BIG
AIR, 2 HALFPIPE, 3 FREE STYLE, 4 BOARD PARK ; table `pmt`) : la vue arrière du mode sous le curseur va dans le bit 0
(lu par le mod rear en course), son contrôle aérien dans le bit 3 de `fx` (l'octet des drapeaux que lit `oap` pour
les mots de l'exe). Vérifié : FREE coupé → bit 0 posé et mot 0x8004FA44 à sa valeur « off » curseur sur FREE,
valeurs « on » sur les autres modes ; onglets FREE OFF / OFF, les autres ON.
Site : la page Progression lit le mot 0x80057438 (déblocage des lettres, bit 31, et les réglages de l'écran REMIX
par onglet). Sauvegarde de coupe après chaque round : déjà en place depuis la v51 (`boost.SAVE_SITE`).

v65 : **Jicchi / Nick / Kelly : un seul réglage**, dans l'onglet PARK : JICCHI NICK KELLY PARK ICONS (bit 16 : les
riders et les lettres du Board Park ensemble ; `bpletters.OPT_BIT` passe de 21 à 16). **Entrée PROGRESS** sur l'écran
des modes, sous le logo REMIX (police du menu) : Bas depuis REMIX la choisit (si le mod progress est là : son hook
0x800643B4 n'est plus `jal func_8002E228`, et son interrupteur 14 est actif), X affiche la page de progression (`pw`
met SELECT dans les mots de manette du jeu tant que `pg` vaut 1), Triangle / Rond / X la ferme. Vérifié.

v66 : **boost SSX en Free Style** (`remix/boost.py`, `free_ops`) : FREE.BIN a la même boucle de course que SBC2 (son
appel de func_8006D274 en 0x8005EFAC, s0 = le rider) et les champs du rider décalés de 8 octets à partir de ~0x4800
(vitesse en + 0x48E8). L'entrée de FREE (appel de func_8001BFD4 en 0x8005AED0) copie sa propre image du boost
(`image(FREE_P)` : sans l'instantané / RETRY de la coupe) à BASE, depuis 10 fonctions mortes de FREE (les mêmes que
BP) ; `bft` (0x80093A44) range s0 dans FREE_SLOT (0x801F3FFC) et saute à bmain ; tables de vestes après bft.
Interrupteur propre : bit 21 (SSX STYLE BOOST, onglet FREE ; le bit des PARK ICONS jusqu'à la v64). Vérifié : jauge
pleine, 120 images avec R2 → 30 % de distance en plus (140 km/h contre 103), jauge 480 → 377, traînée affichée ;
Boarder Cross identique mot pour mot.

v67 : **PROGRESS en logo vert** (même police et même style que le logo REMIX, `title.word(colors=, outline=)`,
`options.logo('PROGRESS', 10, …)`, VRAM libre du menu x 384, y 0, palette 384, 64 ; dim, ou pulsant quand choisi) ;
**SELECT n'ouvre plus la page** : `pw` retire le bit SELECT des mots de manette du jeu à chaque image, l'entrée PROGRESS
le remet tant que la page est ouverte (ligne 14 : PROGRESS PAGE (MENU)). **Onglets** : noms espacés régulièrement
entre le bord gauche des lignes et la colonne ON / OFF (table `tabx`) ; COMP réordonné (la course : vue arrière, boost,
figures en l'air, classement, radar, chutes, chocs « KNOCK RIDERS DOWN » ; puis la coupe : RETRY, qualifications,
Hard + Mirror, Boss / Gray / Snowman).

v70 : **sortie du Free Style réparée** : depuis la v66, quitter une course de Free Style bloquait le chargement (tous
les riders) : le boost rangeait le pointeur du rider en 0x801F3FFC = `toggles.NEXTA` (l'appel d'origine que le bloc
des interrupteurs rappelle au chargement de l'overlay suivant) ; il est maintenant en 0x801F3FF8. Vérifié : Exit avec
Kelly → retour au titre. **Couleur du boost** : la table suit la veste enregistrée (l'écran WEAR les montre dans
l'ordre 0, 2, 1 : vestes 1 et 2 inversées jusqu'ici, la veste camouflage de Jin donnait du jaune) et les alias
(Jicchi, Nick, Kelly : `crew.ALIASV`) ont leurs couleurs (Kelly : bleu glacier). **Boost plus franc** : vitesse + 1/8
par image (avant 1/32) jusqu'au plafond 340 (avant 310) : 103 → 169 km/h en une seconde. **Barre du Free Style**
sous les points de TOTAL TRICK (elle était cachée derrière l'étiquette). **Lettres du Board Park** : M à la
séparation des pistes devant le premier sapin de l'îlot, I sur le toit du camion, X juste avant le saut final
(section 222) sur la droite.

v71 : **boost absent du replay** : bmain sort quand le mot d'état de la boucle de course vaut 6 (replay ; 2 en course) —
FREE 0x8009E230, SBC2 0x8009144C (même code dans les deux : `sw` juste avant `jal func_80015D18(0x5CE, …)`). Les
directions des traits de vitesse quittent l'image à BASE (pleine) pour l'overlay (SBC2 après JPAL, FREE après les
tables de vestes). **Chutes en chiffres en Free Style** (`radar.free_fall_ops`) : même `rfall` sur l'appel des billes
de FREE (0x8006D2C8), routines de texte du HUD de FREE trouvées par leur code (0x800942E4 / 0x80094670, police
D_800A3FB8), code coupé en quatre petites fonctions mortes ; la ligne FALLS AS A NUMBER (bit 17) est aussi dans
l'onglet FREE. Vérifié : une bille + « x3 » ; replay sans barre.

v72 : **musique du menu qui ne redémarre plus sur Jicchi / Nick / Kelly** : la lecture de leur modèle 3D sur le CD
coupait la musique (CD audio), relancée depuis le début (`MUSIC(3, 2)`, v54). Maintenant `mreq` appelle la pause des
courses du jeu (func_800173F0 : position courante gardée en D_800509CC, CdlGetlocP) avant la lecture, et `mpoll`
remet le mode « report » (CdControl(CdlSetmode, 4)) puis la reprise du jeu (func_800174F8 : CdlPlay depuis la
position). Mesuré : plus de redémarrage (le niveau ne repart pas sur l'intro) ; il reste un silence d'environ 0,3 s
pendant la lecture.

v73 : **Big Air Master** : « GRAY IN n » / « GRAY OK! » (bamlive) passe en haut à gauche sous UNCOOL (x -150, y -56) :
en haut à droite, sous le nom de la note, il était coupé par les combos. Notes du Big Air Master relevées : le
compteur D_8009B954 vaut -1 pendant l'essai (PRACTICE) et passe à 0 au « GO!! » de la session (func_8005BBDC, appelée
en 0x800749D8 quand le niveau D_8009CF10 vaut 0) ; Pause → Restart pendant l'essai le relance. STOP (bamstop) en
session : TIME passe à 1'00"040, YOUR GRADE IS…, puis le classement TRICK MASTER avec 1'00"040 (vérifié, niveau 114
→ GRAY).

v74 : « GRAY IN n » du Big Air Master revient en haut à droite sous le nom de la note, 16 pixels plus haut (y -76)
qu'en v53..v72 (il mordait sur les noms de figures) ; EXIT sous SAVE après une manche gagnée (voir competition.md).

v75 : **STOP du Big Air Master réparé pour les longues sessions** : la session ne dure pas 60 s fixes. D_80094288 est
la limite en millisecondes (60000 au départ), rallongée par les figures réussies (func_8005F960, appelée chaque image
avec le temps écoulé D_8009B954 × 40) ; le gros compteur en haut au milieu = (limite − écoulé) / 1000, et la session
finit quand il atteint 0. Jusqu'à la v74, STOP mettait l'écoulé à 60 s : après une longue session (limite de 25 min),
la limite restait au-dessus, le jeu continuait comme après Continue et le compteur affichait 999. Maintenant STOP met
la limite à 0 : la session finit tout de suite, avec le vrai temps (TIME n'est plus forcé à 1'00"). Vérifié : limite
900000 ms (compteur 894), STOP → compteur 0, « YOUR GRADE IS… », TIME 0'07"640.

v76 : **boost à 2 joueurs** (Free Style 2P, VS.BIN ; `boost.vs_ops`). La fonction du HUD de chaque joueur
(func_8005F354, s0 = son rider, appelée pour chacun à chaque image) appelle func_8006C150 en 0x8005F464 : l'appel
passe par `bvt`, qui reconnaît le joueur (rider == D_800A3668[1] : joueur 2) et remplit VS_CUR (0x801F3E80 : rider,
mots de travail VARS / VARS2, mot de manette 0x800A2810 / 0x800A2812 (relevés dans l'émulateur), rider / veste
0x80057408 / 0x80057412, alias crew.ALIASV / ALIAS2), puis bmain (image `image(VS_P)` copiée à l'entrée de VS depuis
quatre fonctions mortes de VS). Barre sous les points de chaque moitié d'écran ; mot d'état de la course de VS
0x8009DABC (replay) ; même interrupteur que le Free Style (bit 21). Vérifié : jauges pleines, R2 du joueur 1 seul →
+41 % de distance pour lui seul, jauge 480 → 377 ; idem pour le joueur 2.

v78 : **2e tenue pour Jicchi, Nick et Kelly** (mod crew ; `crew.RECOLOR`, `modular.recolor`, `modular.crew_tex`).
Ils n'avaient qu'une tenue ; la 2e est la même recolorée : jaune de Jicchi → vert, bleu de Nick → rouge, bleu ciel de
Kelly → violet (peau, cheveux, visage et planche gardés). Une règle = des tests linéaires sur la couleur 15 bits
(a r + b g + c b + t > 0, tous vrais) puis une matrice (canal = ligne · (r, g, b) >> 4) ; le noir (transparent) reste.
- Écran WEAR : les crochets « ensemble » du Boss (bossout.ensd / ensu / ensr / ensp) passent par `ensa`, qui rend 4
  pour le Boss ou l'alias (crew.ACUR) de Jicchi / Nick / Kelly ; gauche / droite basculent la veste et le pantalon 0 / 1.
  ensp écrit BOUT = 0x10 + (veste & 1) (le Boss garde 0 / 1 : bossk ne voit la tenue noire que pour BOUT = 1).
  Avant, la flèche droite chargeait les vestes du rider de base sur le modèle de l'alias (textures mélangées).
- Aperçu : le fichier du modèle de menu (crewmenu) porte la palette recolorée à 0xFA10 (M_CLUT2, M_SIZE 0xFC10) ;
  mshow envoie M_CLUT ou M_CLUT2 et note k + 8 dans MENU_SAVE pour la 2e tenue (munsh et wup effacent le bit 3).
- Courses : trois fichiers de texture de plus (['crewtex', ...] : la texture du rider CPU comme cpurider.texture, palettes
  0..31 sauf 22 et 23, celles de la planche, recolorées), aux entrées ENTO = ENTG (0x8001C1A0 : celles de la tenue de fin
  de Cindy, coupée depuis la v59 ; son chemin ldg est désactivé avec elle). Le chargeur ld / ldq prend ENTO + alias − 1
  quand la veste est impaire (t9 = veste & 1, posé par les crochets bt du Boss, ceux des chargements de texture),
  joueur 2 compris (veste 0x80057416).
- Boost : lignes 10..12 de JACKETS = [base, 2e tenue] × 3 (vert, rouge ; Kelly en « peri », plus de place pour une couleur).
- asm.py vérifie maintenant que les immédiats tiennent sur 16 bits : un `addiu a1, a1, -0x8410` passait tronqué.
Vérifié : WEAR des trois (bascule bleu ↔ violet, jaune ↔ vert, bleu ↔ rouge), Free Style (Kelly violette, Jicchi vert,
barres de boost assorties), 2 joueurs (Kelly tenue 1 + Nick tenue 2 rouge), Boss (tatoué ↔ noir) et Cindy (ses tenues
cachées) inchangés.

v79 : **tenues cachées de Cindy / Irin : plus de plantage au chargement** (mods outfits + options). L'aperçu des tenues
cachées sur l'écran WEAR (wearprev) copiait les TIM du menu à 0x801F2000 / 0x801F7000, là où le mod options garde le
bloc des interrupteurs (toggles : copié à 0x801F2000 sur l'écran des modes, `tap` appelé à chaque changement de scène).
Après un aperçu de tenue cachée, la scène suivante sautait dans l'image : exception « instruction réservée » (CAUSE 0x28,
EPC 0x801F202C, relevés dans l'état de l'émulateur), BIOS en boucle, écran « Now Loading » figé — dans tous les modes,
avec n'importe quelle tenue cachée vue en aperçu. Les copies vont maintenant à 0x801DB000 / 0x801E0000 (après MENU_SAVE
de crew ; 0x801DA800..0x801E8000 vérifié intact dans les menus avec un motif). Vérifié : Irin en tenue cachée en Board
Park et en Free Style, Cindy en tenue cachée en Free Style.

v80 : **lettre M du Board Park avant la séparation des pistes** (-146750, z -216400 : milieu de la piste unique, sections
125 / 126, 3000 avant la fourche de la section 127 vers 128 / 140 ; sol 121483 calculé sur les triangles piste + terrain).
En v70..v79 elle était devant le premier sapin de l'îlot, impossible à attraper. **Écran BOARD : Bas ne saute plus
de TYPE-2 / TYPE-3 à MAX** : maxb tourne dans la boucle des libellés, après que le jeu a déjà bougé son curseur pour ce
même appui ; il voyait donc le curseur déjà sur la dernière ligne et prenait MAX tout de suite (TYPE-3, ou SPECIAL,
sauté). Maintenant MAX n'est pris que si le curseur était déjà sur la dernière ligne à l'image d'avant (PREVCUR
0x801E7FF0, écrit par maxb à chaque image, dans ses 10 nop ; `boardmax.fix_down`). Vérifié : Bas TYPE-1 → 2 → 3 →
SPECIAL → MAX, Haut remonte. Half-pipe avec tenue cachée (Irin), 2e tenue (Kelly) et veste de Jin : chargent (v79).

v82 : **Big Air Master : plus de stats MAX du rider, et JUMP AT MAX** (Big Air Master = TM.BIN ; OMT.BIN est le Big
Air Contest, qui a un écran BOARDER et garde le MAX : la v81 l'avait retiré là par erreur). Le drapeau MAX (R1 sur l'écran BOARDER, 0x8002957C) est global :
choisi dans un autre mode, il passait au Big Air Master, qui n'a pas d'écran BOARDER. Le crochet `maxc_s0` de TM.BIN
(0x80063C38) est retiré (aussi de toggle_sites). À sa place `bamjump` (mod bam, `remix/bamjump.py`) : le premier mot de
la ligne de paramètres du rider (16 octets par rider, D_80094300 dans TM, la même table que les autres overlays) est la
**puissance du saut** : 4096 Yaggi, 3072 Jin / Cindy / Snowman, 3584 Irin, 5120 Boss / Gray, exactement les barres JUMP
de l'écran BOARDER. Mesuré dans l'émulateur : 8192 au lieu de 4096 → 105 images en l'air au lieu de 58 ; les autres
champs (0x4, 0x8, 0xA, 0xC, 0xE) ne changent pas le saut. `jmx` (dans le code mort func_8007EDA4 de TM, après bamlive)
écrit 8192 dans la ligne quand le bit 0 des réglages est à 0 : nouvelle ligne REMIX « BIG AIR MASTER JUMP AT MAX »
(onglet AIR, active au départ). 5120 (le meilleur du jeu) donnait trop peu d'air en plus (56 / 30 / 32 images contre
62 / 50 / 42). Le bit 0 était une copie de travail de la vue arrière du mode (écrite par `pmd`) : elle va dans l'octet
0x8005744E (remis à 0 au démarrage, hors sauvegarde, jamais lu par le jeu), que `rear` lit. **Message 16:9** : en
activant WIDESCREEN 16:9 sur l'écran REMIX, trois lignes sous la liste (conf = 2, le même emplacement que
l'avertissement d'UNLOCK EVERYTHING) : SET YOUR EMULATOR TO 16:9 / FOR THIS GAME. ON A REAL TV, / SET THE TV TO 16:9
(WIDE). Vérifié : onglet AIR, message, ligne de Yaggi à 8192 (4096 réglage coupé), vue arrière en Free Style.

v83 : **signature sur l'écran titre** (nouveau mod `sign`, coché par défaut, bit 18 du code de configuration) :
« Mod by soaresden - 11-2026 » sous le copyright (y 229, centré, Liberation Sans 10 px gris clair, chaque pixel mélangé
au noir puis ramené à la couleur la plus proche de la palette de l'image ; `title.sign`). Comme le mot REMIX, il est
calculé au moment de construire le paquet, sans aucun pixel du jeu. Deux jeux d'opérations (`remix/titlesign.py`) :
`sign` ('bs' sur CB2T1E / CB2T2E à leur place, après ceux de BRAND) et `sign_r` (les secteurs entiers des copies
déplacées par `riders`, qui portent déjà le mot : copies du disque du joueur + les nouveaux pixels) ; apply() (Python et
JS) prend `sign_r` à la place de `sign` quand `riders` est coché. Vérifié dans l'émulateur avec et sans `riders`.

v84 : **signature réglable dans le jeu, plus sur le site**. `sign` n'est plus une case du patcheur (gardé dans IDS comme
retiré, les anciens codes restent valides) : la signature est dessinée avec n'importe quel mod (comme le mot REMIX ;
`sign` ou `sign_r` selon `riders`). Nouvelle ligne de l'écran REMIX, onglet GAME : SIGNATURE ON TITLE SCREEN (active au
départ). Aucun bit libre dans 0x80057438 : la ligne 32 est le bit 15 du masque des riders 0x80057440 (sauvegardé,
remis à 0 par une nouvelle partie ; le jeu et les mods ne testent que ses bits 0..9), à 1 = coupé ; l'affichage et la
bascule de l'écran REMIX le traitent à part (di4 / po6). L'écran titre est affiché par MODE_SEL à partir de copies des
images en mémoire (emplacements de scène 0x801FFFA4 / 0x801FFFA8, renvoyées en VRAM chaque fois que le titre revient,
relevé dans l'émulateur) : à chaque image de l'écran des modes, `sgn` en retire les 9 lignes de la signature (128
pixels, remplacées par le fond) quand le réglage est coupé, après les avoir copiées à 0x801E4000 (marque 0x801E7FE0), et
les remet quand il est réactivé. Au démarrage le titre vient avant le chargement de la sauvegarde : il est toujours
signé. MODE_SEL grandit d'un secteur (86, `toggles.SCREEN` 0x1800 ; voices.RESERVE = 96). Vérifié : réglage coupé puis
Triangle → titre sans signature ; réactivé → signature revenue.

v85 : **fin de la Compétition avec Boss, Gray ou Snowman** (mod `riders`, `remix/endvoice.py`). L'annonce du champion
(ENDING) joue dans la banque VOENDING (jeu de sons 42, 16 kHz) le son n° g_rider (0..3 : Yaggi, Jin, Cindy, Irin) puis
le n° g_rider + 7 (7..10 : leurs célébrations « yaaah », « yoshaa », « what did you expect », « yahoo » ; 4..6 =
« first / second / third », identifiés à l'oreille par le joueur). Boss, Gray, Snowman (4..6) tombaient sur « first /
second / third » puis sur des sons inexistants. Maintenant VOENDING reçoit 4 sons de plus, copiés du disque du joueur :
le « great » du commentateur (SBC2ND0 n° 12) et un cri de chacun (Big Air : Boss n° 38 « yeah », Gray n° 33, Snowman
n° 33), joués à 6 kHz (hauteur 0x22D de leurs banques ; les vitesses des banques sont lues dans la table 0x80047C0C).
Le dernier mot de la table de positions de VOENDING (dans l'exe) devient la nouvelle taille (envoyée au SPU) ; `endn` /
`endc` (fonctions mortes func_80061544 et, pour les données, func_80062664 d'ENDING) jouent « great » à la place du
nom et le cri à la place de la célébration, en échangeant le temps de l'appel la table D_800592E0 et la hauteur
D_80058300 de la banque. Sans cadre de pile : la pile de la fin descend jusqu'aux données de Snowman (TOD à
0x801F4000) ; 32 octets de plus faisaient planter le podium avec Snowman (relevé dans l'émulateur). Le fichier agrandi
va avant le TOD de Snowman à la fin du générique (raccourci d'environ 0,2 s de plus). Vérifié : avec Boss, Gray,
Snowman et Yaggi, les deux appels (nom, célébration) passent par la routine, sans plantage, table et hauteur rendues ;
« great » entendu dans l'enregistrement à la place du nom. Jicchi, Nick et Kelly ne sont pas jouables en Compétition.

v86 : **compteur de vitesse dans toutes les épreuves, en km/h ou mph** (nouveau mod `speedo`, `remix/speedo.py`, bit 19
du code de configuration). Chaque overlay de course a la routine riderSpeed (par rider, à chaque image) : d = distance
horizontale parcourue en une image du jeu (positions +0x84/+0x8C et +0xDC/+0xE4), gardée en +0x1E0 ; quand son
argument `show` n'est pas nul elle dessine aussi km/h = d·90000/170500·100/110 (~0,48 d) avec NUM (3 chiffres rouges)
et le sprite 0 du HUD (UNIT, « km/h »). draw_shadows(a0 = état, a1 = show) ne le passe qu'au joueur, en course et hors
caméra 3 ; les boucles de course passent -1 en Boarder Cross (SBC2), Free Style (FREE) et course à deux (VS), 0
ailleurs (SBC1, BP, HP, OMT, TM), alors que le sprite est chargé partout. Trois crochets par overlay, code dans une
fonction morte vérifiée (début de la cave : la chaîne "MPH") :
S = draw_shadows+0x10 (`move s5, a1` → `j sps`, le `sw s1, 28(sp)` reste en délai) : s5 = -1 si l'interrupteur est
mis (pas dans VS, toujours affiché) ; N = riderSpeed+0xE8 (`jal NUM` → `jal spn`) : en mph a1 = (d·19542)>>16 (km/h du
jeu / 1,609) ; U = riderSpeed+0xF8 (`jal UNIT` → `jal spu`) : en mph le texte « MPH » avec la routine de texte du HUD
PRINT(entrée, police, chaîne, x, y+4, 0), coloré en vert (40, 190, 90) par FONT_COLOR = PRINT+0x38C (identique dans
tous les overlays, vérifié), remis à 128 ensuite. Le corps de riderSpeed est vérifié identique d'un overlay à l'autre
(jal et immédiats des addiu masqués). Interrupteurs : bits du masque des riders 0x80057440 (sauvegardé) : bit 14 à 1 =
compteur comme le jeu d'origine (ligne 33 SPEEDOMETER), bit 13 à 1 = mph (ligne 34 SPEED IN MPH, affichage inversé :
MPH_SHOWN) ; l'écran REMIX bascule le bit 47 - ligne pour les lignes ≥ 32. L'image du jeu dure 1/25 s : le km/h du jeu
vaut environ 1,4 fois la vitesse réelle ; le mod garde la formule du jeu (celle que les joueurs voient déjà en Boarder
Cross). Vérifié dans l'émulateur : km/h, mph et coupé dans SBC1, FREE, BP, HP, OMT ; course de half-pipe réelle depuis
le disque patché (« 63 MPH », « 101 km/h ») ; lignes et bits de l'écran REMIX. JS = Python avec `speedo`.

v87 : **deux vues de caméra de plus** (nouveau mod `camview`, `remix/camview.py`, bit 20 du code de configuration).
Triangle (le bouton de caméra du jeu) fait défiler NORMALE → BASSE → LOINTAINE → subjective → NORMALE, dans toutes les
épreuves à un joueur (SBC1, SBC2, FREE, BP, HP, OMT, TM ; pas la course à deux VS). La caméra du rider (+0x6D8) : mode
(+0), distance de projection (+10), hauteur au sol (+0x84), hauteur en l'air (+0x86), recul (+0x14) ; la caméra qui
suit fait aller sa hauteur courante (+0x11C) de 5 par image vers -[+0x84] au sol, de 10 vers -[+0x86] en l'air. Mode 0
du jeu : 150, 350, 200, 512 ; BASSE : 120, 60, 512 ; LOINTAINE : 450, 300, 700 (essayés en RAM dans BP, FREE, HP, OMT).
next_camera (0 → 1 → 0, appelé par le bouton ou par les changements du jeu : chute ou freinage en subjective) et
set_camera_mode sont à la même place relative dans les 7 overlays (set = next + 0x6C, épilogue = set + 0x284 ; têtes et
épilogues vérifiés). Crochets, code dans la fonction morte de `speedo.py` après le code du compteur (cave + 0xF0, la
place juste suffisante dans SBC1) : C = next_camera+0 → `j ncm` (le `lw a1, 0x6D8(a0)` passe en délai) : en mode 0, si
Triangle vient d'être appuyé (pad +0x80, précédent +0xD8, mot des boutons de caméra de l'overlay, comme le jeu) et la
vue est NORMALE ou BASSE, la vue avance et la caméra reste en mode 0 (pas de transition) ; sinon la vue revient à
NORMALE et next_camera continue comme dans le jeu. M = épilogue de set_camera_mode (`lw ra` / `lw s0` → `j scm` / nop,
s0 = caméra) : en mode 0 avec BASSE ou LOINTAINE, ses hauteurs (et son recul) remplacent ceux du mode, et la hauteur
courante passe tout de suite à la nouvelle (sinon 2,6 s pour monter). La vue est gardée dans le dernier mot de la
fonction morte 0x8002E7D0 de l'exe (0x8002E860, son `nop` : 0 au démarrage ; rear.py s'arrête à 0x8002E834) : elle
reste d'une course à l'autre. Mots des boutons : SBC1 0x8008E9E4, SBC2 0x800913CC, FREE 0x8009E1FC, BP 0x8009DA08,
HP 0x80099838, OMT 0x80099D34, TM 0x8009B91C (0x10 = Triangle partout). Vérifié : cycle complet en RAM dans BP, FREE,
HP, OMT, et au Half-pipe depuis le disque patché avec tous les mods ; le jeu d'origine refuse lui aussi Triangle au
compte à rebours, en l'air et au Big Air de la Compétition. JS = Python avec `camview`.

v88 : **choix du rider rapide** et **planches en liste 2D** (deux nouveaux mods, bits 21 et 22 du code de
configuration ; cochés par défaut comme les autres, après `camview` dans l'ordre d'application).
- `ridersel` (`remix/ridersel.py`) : écran BOARDER (MAIN_SEL, sel_drawBoarderStats 0x80061020) sans glissement (le
  rider change dès la 1re image : 0x80061540 `li v0, 4` → 1, 0x800615C0 `li v1, 10` → 1, 0x80061558 `sw zero`), barres
  de stats pleines en une image (+ 0x400 au lieu de + 8 en 0x800612DC, 0x80061494, 0x800618EC), plus de présentation
  (appels de func_80064300 en 0x80061700 et 0x8006231C → nop ; sa place, jusqu'à 0x800643D4 où crew change un mot,
  reçoit le code). Haut / Bas (avec crew) : la lecture des appuis 0x80061628 devient `jal rpad`, qui injecte Gauche /
  Droite jusqu'à 5 cases (même colonne, autre rangée de la grille 2 x 5), en sautant les riders verrouillés ; état
  dans sp + 0x44 du cadre (0x5250 << 16 | ...), remis à 0 à la fin.
- `boardlist` (`remix/boardlist.py`) : écran BOARD (func_8006A998) : 0x8006AB74 `jal func_8006B2D0` (carrousel) →
  `jal blist`, 0x8006AB88 `jal func_8006CED4` (DESIGN) → `addiu v0, zero, 1`. Une liste verticale (motif à plat en
  POLY_FT4 depuis l'image déjà en VRAM + nom du style et du type) : Haut / Bas la planche, Gauche / Droite le motif,
  X valide, Triangle / Rond annulent. Planches SPECIAL selon le bit du style de 0x80057442 ou le mot du mod special
  (0x3405FFFF en 0x8006C5C8, lu en mémoire pour suivre l'écran REMIX), planche perso (modes 2, 5, 7, 8), mode 7 limité
  au style de la planche, 2 joueurs. Code dans les deux fonctions mortes, entre les mots que changent max et special.
  Limite : pas de ligne MAX (le drapeau du mod max est dans son code, pas à une adresse fixe).
Paquet : reconstruit sous Windows, seules les ops de `ridersel` et `boardlist` (et la liste des mods) en sont reprises ;
le reste est le paquet v87 à l'identique (crew, max, sign, sign_r redonnent quelques pixels d'écart sous Windows,
options identique). JS = Python avec les deux mods (tous les mods, chacun seul, ensemble, avec crew + max + special
+ options). Vérifié dans l'émulateur avec la configuration par défaut du site : rider changé tout de suite, retour au
menu sans présentation, liste des planches (motif changé, SPECIAL choisie : planche 3, motif 18), course Free Style
lancée. `batocera/mkpygame.py` écrit maintenant le `.pygame` en fins de ligne LF même sous Windows.

v89 : **vraies touches PlayStation** (nouveau mod `touches`,
`remix/touches.py`, bit 23 du code de configuration). Les petits boutons Triangle, Croix, Carré, Rond du jeu (cellules
4 bits de 16 × 16 : disque de 15 px + une rangée et une colonne vides ; une palette de 16 couleurs par bouton) sont
redessinés par le code : bouton sombre (contour, haut plus clair, petit reflet), symbole anticrénelé par
suréchantillonnage 8 × 8 sur 7 niveaux de la palette, Croix bleue, Carré rose, Triangle vert, Rond rouge ; index 15
transparent. Seulement des ops `bs` avec les octets dessinés (aucune donnée du jeu) ; chaque cellule et chaque palette
d'origine est vérifiée par crc32 au moment de générer le paquet. Où : MODE_SEL.FBD (764, 256..304 ; palettes
848..896, 459 ; la palette du Triangle y est une palette de feu, jamais affichée : remplacée aussi), MAIN_SEL.FBD (564,
448..496 ; 896..944, 466), ENDING.FBD (484..496, 352 ; 864..912, 462), EDIT.FBD (332 / 336, 160 ; 848 / 864, 460),
EFCT_BP/FR/HP/SBC/TM.FBD (444, 384 / 400 ; 992 / 976, 469, dans le bloc de palettes de l'en-tête) et EFCT_BP (328 /
332, 112 ; 928 / 944, 467). Plus la Croix des bulles de la télé (HARD L1+X, MIRROR R1+X, GHOST L1+R1+X ; page 704,256,
boutons en u 139 / 137 / 135, v 98 / 125 / 151) : palette 800,459 partagée avec les lettres, donc gris de la bulle
(index 1..5) et Croix bleue dans les entrées 9..11 (l'ancienne Croix cyan, rien d'autre ne s'en sert) et 13..15
(libres) ; la 1re colonne (contour) est gardée pour n'écrire que des octets entiers. `touches` passe AVANT
`hardmirror` (ordre de `apply` et de `disc.js`) : l'étiquette H+M recopie la Croix de la bulle HARD, déjà redessinée.
Vérifié dans l'émulateur : bulles de la télé avec unlock (± hardmirror), cellules et palettes neuves en VRAM à l'écran
des modes, au choix du rider, dans l'éditeur de planche et en course (Free Style) ; seuls les octets prévus changent
avec tous les mods (les autres écarts sont l'étiquette H+M) ; JS = Python avec `touches`.

v90 : **`touches` sur l'écran titre** : « Press X Button or Start Button » montre la
Croix bleue et un bouton START. La ligne est dessinée par
la fonction du titre de MODE_SEL (func_80068740, 28 mots, seul appel `jal` en 0x8005B1C4 avec `addiu a0, sp, 0x18` :
vérifié ; compteur de clignotement 0x80072238, 20 images allumée / 21 éteinte) avec la routine de texte du menu
(func_80067880 : police 8 × 12 de MODE_SEL.FBD, page 512,0, v 0x30 + 12 × rangée, 16 caractères par rangée depuis
' ' ; une seule palette 992,460, une rampe de gris). Croix : le « X » de la chaîne (0x80070604, seule référence
TITLE_FN + 0x54 ; les copies des overlays de course, pause et démo, ne bougent pas) devient une espace, et la fonction,
réécrite dans ses propres 28 mots (même clignotement), appelle aussi la routine des boutons du menu (func_80067B44,
celle des questions de la carte mémoire : masque 0x40 = la Croix redessinée par `touches`, 764,272 / palette 864,459,
chargée avec MODE_SEL.FBD à l'écran titre) en x 0x54, y 0xAE, sur la place du X. Le contexte (a0) est recalculé après
l'appel du texte (`addiu a0, sp, 0x38`) pour libérer un mot : le `lw ra` de la fin doit être suivi d'une instruction
avant `jr ra` (créneau de chargement du R3000 ; sinon `jr` part sur l'ancien `ra` et le GPU se bloque à la 2e image
dessinée, vu dans l'émulateur). START : les cinq caractères '{', '|', '}', '~' et 0x7F de la police (aucune chaîne de
MODE_SEL ni des mods ne s'en sert ; 0x7F est une case vide), rangée 5, colonnes 11..15 (VRAM 534..543, 0x6C..0x77),
sont redessinés en un bouton START de 40 × 12 (pilule sombre au contour clair, mot START en lettres 5 × 7, dans les
gris de la palette de la police, index 15 transparent ; suréchantillonnage 8 × 8) et « Start » dans la chaîne pointe
sur eux. Ops : `w` dans MODE_SEL.BIN (mots changés de la fonction, mots de la chaîne ; la fonction d'origine, son
appel et la chaîne sont vérifiés, crc32 0xE2317D96 pour la fonction) et 12 `bs` dans MODE_SEL.FBD (les rangées de la
police ; crc32 0x452D7BAC des cinq cases d'origine, palette vérifiée : des gris, index 15 = 0). Aucune donnée du jeu,
aucun nouveau type d'op. Vérifié dans l'émulateur, `touches` seul et tous les mods : clignotement intact, X et START
entrent toujours dans le menu ; aucune op d'un autre mod sur ces mots (les écarts d'`inter` dans MODE_SEL.FBD et
STAFFE.STR viennent du déplacement de ces fichiers par les autres mods) ; JS = Python.

v91 : **`touches` : bouton START partout où le jeu demande START** (et la Croix dans la démo). Inventaire : toutes les
chaînes de l'exe et des overlays (« Press X Button or Start Button » : MODE_SEL, titre fait en v90, et les 9 overlays de
course, la démo ; « Hit any Button. » de MODE_SEL / MAIN_SEL et le sprite « Push Any Button » de MODE_SEL.FBD ne
demandent aucun bouton précis : gardés), toutes les images des menus et des courses (MODE_SEL, MAIN_SEL, ENDING, EDIT,
CB2T1E/2E, ENEMY, EFCT_*) et en jouant (Compétition, Big Air Contest, démo). Deux sortes :
- **PRESS START rose** (sprite 80 × 16, 4 bits, palette 864,465) : écran de l'épreuve de la Compétition (« TOUR
  COMPETITION / ROUND n / 1st STAGE … », écran de chargement `func_80014450` de l'exe, appelé seulement pour l'overlay 7
  ; enregistrement 0x800101B0 : page 320,0, u 0x80 v 0x98, dessiné en 0xE0, 0x40, luminosité qui pulse de 0x40 à 0x81 ;
  case dans EFCT_S1.FBD en 352,152, la palette vient d'EFCT_SBC chargé avec lui) et résultats d'épreuve (« 1st STAGE
  RESULT » ; enregistrements SBC1 0x8008C072, SBC2 0x8008E684, OMT 0x80093A4A, COMB 0x80099CA2 : page 384,256, u 0x58 v
  0xA0 ; case dans EFCT_BP/FR/HP/SBC/TM en 406,416). La CLUT 0x7476 n'est employée dans les effets que par ces
  enregistrements (cherché dans tous les fichiers ; ceux de MAIN_SEL se servent de la palette de MAIN_SEL.FBD) : elle
  devient une rampe de gris (15 niveaux, index 15 transparent comme avant) et les deux cases un grand bouton START de 64 ×
  16 (pilule sombre comme celle du titre, à la hauteur du texte remplacé, lettres grasses 8 × 10 à traits de 2 px,
  `big_pill_rgb`), au milieu de la case de 80 × 16 : même place, même pulsation, aucun code changé. La 40 × 12 du titre
  reste là où le texte d'origine est en petite police.
- **Démo** (« DEMO PLAY ») : « Press X Button or Start Button » est écrit par la routine de texte des overlays de course
  (`func_80094378` de FREE, police du créneau 0x800A3FC4 = 1 : 8 × 12, 16 caractères par rangée depuis ' ', VRAM 320,256
  des effets, palette 992,460 ; c'est la police de MODE_SEL, mêmes cases, même crc 0x452D7BAC ; teintée en bleu par la
  démo, 0x40 0x40 0x80). '{' '|' '}' '~' 0x7F deviennent la pilule START 40 × 12 du titre (`pill_cells`) et « ␣X␣ »
  devient '@' '^' '`' (flèches et accent circonflexe, aucune chaîne des courses ne s'en sert : vérifié), redessinés en
  un bouton Croix de 12 × 12 centré sur le X, dans les gris de la police (la teinte de la démo le rend bleu). La chaîne
  garde sa longueur : même centrage, même clignotement. (Le créneau 0, police 8 × 8 en 320,336, n'est pas celui de la
  démo : première tentative sur lui, vue sans effet dans l'émulateur.)
Ops : `bs` dans EFCT_S1 et les cinq EFCT (cases, palette 864,465), `w` sur la chaîne des neuf overlays ; chaque case,
palette et chaîne d'origine est vérifiée (crc32) ; aucune donnée du jeu, aucun nouveau type d'op. Vérifié dans
l'émulateur, `touches` seul et tous les mods (avec `skipq`, la ligne jaune « SELECT TO SKIP TO RACE » reste sous le
bouton) : écran de l'épreuve, résultats, démo ; avec tous les mods, toutes les ops de `touches` sont présentes dans le
disque produit (sauf la bulle GHOST remplacée par H+M, comme en v89) ; JS = Python. Pas fait : la version américaine
(`touches` n'y est pas porté).

v92 : **Boss en tenue noire : tête remise dans le bon sens, sans les lunettes cyan** (mod `crew`, `crew.BOSS_MENU`). Sur
les écrans BOARDER et WEAR, le Boss noir avait « les yeux chelous » : en tournant, deux verres cyan cerclés de blanc
dépassaient de chaque côté de la tête. Le modèle de fin ED_CHR71 porte, en plus du visage (lunettes rouges peintes,
nez, bouche : faces en +z), une seconde paire de lunettes, 6 triangles à part (212..217 de la tête, texture u 64..95,
v 112..143 d'ENDING.FBD : monture blanche, verres cyan), plantée à l'arrière du crâne (z −176..−359). La v57 avait en
plus tourné la tête d'un demi-tour (`flip`) : à tort. Le modèle de fin regarde vers +z comme les modèles du menu
(plastron du squelette, u 0..47 : sternum et clavicules, sur les faces en +z ; dos, u 48..95 : colonne, en −z ; bras
croisés de l'animation du menu du même côté, comme Jicchi / Nick / Kelly) : le visage se retrouvait au-dessus du dos
et les lunettes cyan devant, au-dessus des bras croisés. Maintenant : plus de `flip` pour Boss (l'option reste dans le
moteur) et les triangles 212..217 rejoignent les cheveux dans `drop`. Visage aux lunettes rouges devant (comme son
portrait), sangle peinte derrière. Aucun code du jeu changé, aucun nouveau type d'op, moteurs inchangés ; dans le
paquet, seuls les paramètres de l'op `crewmenu` d'ED_CHR71 changent (vérifié : `crew.ops()` régénéré = paquet, aux
lettres rendues par police près). Vérifié dans Beetle PSX (tous les mods) : WEAR, la tête suit le corps sous tous les
angles (face avec les bras croisés, profil, dos), plus de verres cyan ; BOARDER après validation de la tenue, idem ;
Boss tatoué inchangé (modèle du jeu). Les courses ne sont pas concernées (BOSS1.FBD, modèle de course du jeu).

v93 : **Boss en tenue noire : la tête du Boss tatoué du menu** (mod `crew`, `crew.BOSS_MENU`, `modular.head_merge`). Sur
BOARDER et WEAR, le Boss noir gardait « double lunette » et une tête « pas propre » à x4 : la tête du modèle de fin
ED_CHR71 est un autre maillage (138 sommets, 218 triangles, contre 79 / 148 pour la tête du menu) qui reprend la même
zone de visage de la texture (u 0..63, v 48..111) avec ses propres coordonnées : la bande des lunettes peintes
(verres jaune-vert, monture rouge, branche noire, v 48..55) est reprise par plusieurs groupes de facettes (visage,
tempes, arrière du crâne), d'où deux paires un peu décalées ; crâne et nuque, eux, venaient de la texture de fin
(autre palette), plus grossiers et tachés.
Maintenant le Boss noir est **le modèle de menu du Boss du jeu** (TITLE/CHR.DAT, entrée 38 : 13 parties, celui du Boss
tatoué, même animation, chauve, une seule paire de lunettes peinte sur le visage) avec la texture de son modèle de fin
(ENDING.FBD x 704, y 256 : même disposition que la texture du menu, combinaison squelette noire sur le corps), sauf
les texels de la tête (u 0..63 v 48..111 et u 96..127 v 32..47, vérifié : aucun texel du corps dedans, aucun de la tête
dehors) repris de la texture du menu (MAIN_SEL.FBD x 640, y 256, palette 768,484). Une seule palette de 256 pour la
colonne : `head_merge` garde les indices utilisés hors de la tête (138), donne à une couleur de la tête déjà présente
son indice, et aux autres (132) les 118 indices libres ; les 14 en trop, les plus proches d'une couleur du corps (écart
d'une unité sur un canal 5 bits), prennent cette couleur. Tête identique au Boss tatoué à 95,5 % des texels, le reste
à une unité près ; texture du corps identique à la v92 au texel près
(le corps prend le maillage du menu, à la même disposition).
Moteurs : l'op `crewmenu` prend deux paramètres de plus, `entry` (entrée de l'archive où lire le TMD, 0 par défaut) et
`head` ([fichier, x, y, x palette, y palette, rectangles]) ; même code dans `modular.py` et `disc.js` (JS = Python
vérifié). Aucun code du jeu changé, aucun nouveau type d'op ; dans le paquet, seule l'op `crewmenu` du Boss change
(paramètre `drop` de la v92 retiré) ; sur le disque, seuls ses 21 secteurs changent.
Vérifié dans Beetle PSX (tous les mods) et dans le portage à x4 : WEAR (dos, face, profil), BOARDER après validation de
la tenue, Big Air de la Compétition en noir (modèle de course BOSS1 : images du portage identiques à la v92) ; Boss
tatoué identique à la v92 (images du portage identiques).
