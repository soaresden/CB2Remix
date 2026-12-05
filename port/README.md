# Cool Boarders 2 Remix natif (Windows)

Un exécutable Windows qui fait tourner Cool Boarders 2 (et le Remix) sans émulateur à installer, avec à terme un menu
intégré (interrupteurs du Remix en direct, résolution, 16:9, 60 images/s…), dans l'esprit des portages PC de jeux
décompilés.

**Aucune donnée du jeu ici** : l'exe lit le `.chd` (ou `.bin/.cue`, `.bin`, `.iso`, voir « Formats du disque ») et le
BIOS **du joueur** au lancement.

## État (5 décembre 2026)

La « machine » PS1 en C, et le code du jeu recompilé en C par-dessus.

- **code du jeu recompilé MIPS → C** (voir plus bas) ; processeur R3000A interprété pour ce qui n'est pas encore
  traduit ; GTE (calculs 3D) ;
- interruptions, DMA, timers, manette (clavier + manette XInput) ;
- lecteur CD (lecture du `.chd` v5 directement : zlib, LZMA, FLAC ; ou `.bin/.cue` à un ou plusieurs `.bin`, `.bin`
  seul, `.iso`) ;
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
- **sensation de vitesse** (réglage du même nom, x2 à x4, coupé par défaut et en mode d'origine F2 ; `--vitesse` ;
  `src/vitesse.c`) : « je descends vite et je me prends de la neige dans la figure », peint sur l'image affichée
  seulement (`--hash` identique avec ou sans), en plus des particules du jeu. Rien ne dépend des adresses du jeu (même
  code pour les deux versions) : le mouvement de la caméra est tiré des matrices que le jeu donne au GTE (les morceaux
  du décor ont tous la même rotation ; d'une image à l'autre, l'origine d'un morceau fixe passe de t à R t - d : la
  médiane des écarts donne le déplacement d, donc la vitesse, la verticale, le virage, les sauts et les réceptions) ; le
  rider est l'objet à l'échelle ~0,17 le plus proche (son sommet le plus bas : la planche). Particules procédurales dans
  l'espace de la caméra : flocons immobiles dans le monde qui arrivent sur la caméra et la frôlent (plus nombreux et
  plus étirés avec la vitesse : traînée = trajet pendant l'obturateur, flou de mise au point pour ceux tout près) ;
  poudreuse soulevée par la planche (plus forte dans les virages, vers l'extérieur, et aux freinages ; ombrée : dessus
  éclairé, dessous bleuté), bouffée en anneau à la réception d'un saut ; au plus 4 flocons collés sur l'objectif
  (étoile laiteuse qui fond en goutte floue au bord irrégulier, poussée vers le bord) ; léger flou radial depuis le
  point de fuite et vignettage selon la vitesse. La profondeur notée par fx.c cache les particules derrière le décor
  et laisse l'interface nette. Réglages fins pour les essais : `VIT_TUNE="nom=valeur,..."` (liste en tête de
  `vitesse.c`), `VIT_PROF=1` (temps par image) ou `2` (temps processeur sur un seul cœur). Coût mesuré en x4
  (1280 x 1020, processeur 16 fils, descente du Big Air) : 2 à 3,7 ms par image affichée (médiane 3,7), dont
  profondeur et copie 0,8, flou 1,2, traînées 1,4 (pointes dans les grosses gerbes), gouttes 0,4 ; tout est réparti
  sur les cœurs, une traînée ne parcourt que les pixels de sa capsule, le flou travaille par blocs de 2 x 2 pixels et
  prend ses échantillons dans une image moitié.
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
- **affichage et qualité automatique** (5 décembre 2026 ; mesures en fenêtre affichée, `PERF=1` sur la sortie d'erreur,
  `--client LxH` impose la taille de la zone d'affichage en test). Mesuré au départ d'une course x4, images fluides,
  neige, éclairage, textures lissées, zone 1536 x 864, machine chargée à 80-100 % par d'autres compilations : chaque
  image affichée coûtait 29 à 31 ms au fil principal (dessin x4 de l'image interpolée 15 ms, copie du fond 4 ms, fx 3 à
  4 ms, attente du rafraîchissement 4 ms, étirement + copie dans la fenêtre 2 ms) et chaque VBlank émulé 10,7 ms, dont
  5,7 ms d'image agrandie dessinée pour rien (le mode fluide redessine l'image enregistrée) : 23 à 30 images affichées/s.
  Correctifs : l'image agrandie n'est plus dessinée quand l'affichage interpolé la remplace (marquée périmée, refaite
  depuis la mémoire vidéo d'origine agrandie telle quelle si l'affichage y revient : chargements, films) ; fond de
  l'image interpolée copié par bandes sur tous les cœurs sans division par pixel ; conversion 15 → 32 bits en
  parallèle ; **présentation sur un fil à part** (deux images : étirement GDI, copie dans la fenêtre et `DwmFlush` ne
  retiennent plus le fil principal) ; pixels réels de l'écran (`SetProcessDPIAware` : plus d'agrandissement flou par
  Windows à 125 %). Même scène après : 18,7 ms de travail par image (dessin 14,8, fx 2,7, le reste < 1 ms), 5,6 ms
  par VBlank (image agrandie 0,1) ; images affichées : scène chargée 23-30 → 37/s, moyenne 35 → 54/s, légère 37 → 92/s ;
  le présentateur prend 7 ms par image en 1536 x 864 et 9 ms en 1920 x 1080 (étirement 2,5, copie 1,2, attente du
  rafraîchissement 5,4), sans retenir le fil principal. Mêmes scènes, mêmes effets : x3 49 / 66 / 117 images/s,
  x2 69 / 76 / 123. Le dessin logiciel x4
  (1 200 primitives, 1,3 million de pixels) reste le mur sur ce processeur chargé, d'où la **qualité automatique**
  (onglet CONFORT, clé `qualite_auto`, activée par défaut) : quand le fil principal dépasse son budget (16,7 ms par image
  affichée en mode fluide, 90 % d'un VBlank sinon) pendant 2 s, un cran de moins dans l'ordre images intermédiaires,
  éclairage, neige, rendu x4 → x3 (seuls les réglages activés comptent) ; nettement en dessous (moitié du budget)
  pendant 5 s, un cran de plus, après un délai de 10 s qui double à chaque rechute (au plus 5 min). Les réglages du
  joueur ne changent pas ; chaque pas est noté dans `cb2native.log` et affiché en bas du menu F1 (« Réglage
  automatique en cours : … ») ;
- son : SPU (24 voix ADPCM, enveloppes ADSR), musique des pistes CD, audio XA des vidéos ;
- carte mémoire (`carte_memoire_1.mcd` à côté de l'exe ; une carte `.srm` / `.mcd` de Batocera s'y copie telle quelle) ;
- fenêtre Windows, cadence PAL 50 Hz (NTSC 60 Hz pour le disque américain), plein écran (Alt+Entrée ou F11), accéléré (Tab maintenu) ;
- **graphismes d'origine / nouveaux à la volée** (F2, ou clic du stick droit seul à la manette, comme les remasters) :
  d'origine = rendu x1, sommets et placage de la console, textes du jeu ; la cadence et le format ne changent pas ;
  un bandeau indique le mode pendant 2 secondes ;
- **menu intégré** (F1 ou Échap ; L3+R3 à la manette) : les interrupteurs de l'écran REMIX (onglets COMP FREE AIR PIPE
  PARK GAME, lus et écrits en direct dans la mémoire du jeu : 16:9 et chocs tout de suite, les autres à la scène
  suivante), l'affichage (plein écran, format auto/4:3/16:9 — auto suit l'option 16:9 du Remix —, lissage, résolution
  interne, taille de fenêtre, fonds des courses réalistes ou d'origine, neige poudreuse, éclairage réaliste, sensation de vitesse ; chaque
  ligne montre un aperçu « sans / avec » : l'image en cours du jeu redessinée hors écran avec l'option coupée puis mise,
  en détail agrandi pour les textures, les sommets ou la neige), le volume,
  l'onglet CONFORT (passer l'intro, jauge de charge des figures, sauvegarde rapide, musique des menus continue, qualité
  automatique) et l'onglet VERSIONS (contenus de
  l'autre version, plus bas). Réglages gardés dans `cb2native.ini`. La fenêtre prend le format de
  l'image (16:9 : même hauteur, plus large) ; en 16:9, les courses (3D calculée en 16:9 par le jeu) prennent toute la
  largeur, et les **écrans 2D sont recomposés à la largeur de l'écran** (`src/large.c` ; case « Écrans 2D en 16:9 »
  de l'onglet AFFICHAGE, `ecrans_2d_16_9=` dans l'ini, `--no-large` ; pas en graphismes d'origine, F2) : la dernière
  image du jeu est reprise sous forme de primitives et redessinée plus large, le fond est prolongé (un mur en carreaux
  est répété dans sa grille, un aplat ou un dégradé sans texture est étendu, une image — sol de neige, porte, photo de
  l'écran titre américain — est continuée d'après ses bords : couleur et grain de chaque ligne, lissés entre lignes
  voisines, jamais étirée ni en miroir) ; les éléments posés dessus restent où ils sont (un groupe collé à un bord suit
  le nouveau bord). Les vidéos et les images 24 bits posées telles quelles (écrans « Now Loading ») restent en 4:3 avec
  des bandes noires. Le jeu ne voit rien de tout cela et rien du jeu n'est stocké : le contenu vient de la mémoire
  vidéo du joueur au moment de l'image ;
- **sauvegarde rapide** (F5 ; la recharger : Maj+F5 ou F9 ; manette : stick droit enfoncé + LB / + RB ; ou l'onglet
  CONFORT du menu) : l'état complet de la machine émulée (processeur, GTE, RAM, scratchpad, interruptions, DMA,
  timers, mémoire vidéo et GPU, SPU et sa mémoire, lecteur CD avec l'audio XA en cours, MDEC, échange avec la manette)
  dans `cb2native_rapide.etat` à côté de l'exe (une place, 4 Mo ; `src/etat.c`). Chaque module décrit son état par une
  fonction `X_state(io)` qui sert à l'écriture comme à la lecture. Le fichier est écrit en entier puis renommé (jamais à
  moitié écrit) ; il porte les tailles des structures de l'exe et une empreinte du disque : celui d'un autre disque ou
  d'un autre exe est refusé, et un fichier abîmé ne change rien (l'état d'avant est remis). Pas dedans : la carte
  mémoire (recharger un état ne remet pas une ancienne carte à la place de celle du joueur), le BIOS et le disque, les
  caches d'affichage (refaits). L'état se prend entre deux images, quand aucune fonction lisible n'est en cours (rien
  sur la pile du C) : en course, dans l'image même ; si une fonction lisible tient plusieurs images (fin d'image des
  menus), les fonctions lisibles sont mises de côté au bout de 2 images (le code d'origine traduit fait le même calcul)
  jusqu'à ce que l'état soit pris ; pendant un chargement, à la fin de celui-ci (jusqu'à 2 s). Un bandeau confirme
  pendant 2 s. Vérifié : un état pris pendant le film d'ouverture, dans les menus, en sélection du rider ou en course
  puis rechargé redonne au bit près la même partie (`--hash`, 700 à 4 000 images) que la partie continue, en code
  traduit comme avec `--exec blocs` ; prendre un état ne change pas la partie (même `--hash` que sans, sauf quand les
  fonctions lisibles ont été mises de côté) ;
- **jauge de charge des figures** (onglet CONFORT, coupée par défaut, clé `jauge_figures`) : pendant l'élan d'un saut
  (rider accroupi, saut tenu), une petite croix en bas à gauche de l'image montre la rotation demandée : haut / bas =
  avant / arrière, droite / gauche = de côté ; graduation tous les 10 (un tour), branche pleine à 50 ; le centre est
  jaune pendant l'élan, la jauge reste 0,4 s après le départ du saut. Lue dans le bloc du rider du joueur (mêmes champs
  dans SBC1, SBC2, FREE, BP et OMT, voir `air_jump_state` et `air_spin_keys` de `src/game/sbc1_g2.c`) : +26 état du
  saut (2 élan, 3 départ), +1860 rotation avant (+1 par image du jeu avec haut tenu, -1 avec bas, remise à 0 quand la
  direction est lâchée), +1864 rotation de côté (droite +, gauche -), +1876 images où le saut est tenu ; mêmes places
  que dans la version US. Vérifié au Big Air (`--trace-jauge`). Dessinée par l'exe, rien n'est écrit dans le jeu ; pas
  au Half Pipe (le jeu n'y a pas cette charge) ;
- **passer l'intro** (onglet CONFORT, coupé par défaut, clé `passer_intro`, au lancement suivant) : démarrage direct à
  l'écran titre, sans l'écran d'avertissement (carte mémoire, copie), la présentation (« presents », logo UEP) ni le
  film d'ouverture. Les trois appels (INIT 0x8005AF54 et 0x8005BA0C, MODE_SEL 0x800687B0 film 0) sont reconnus quand le
  processeur entre dans la fonction (adresse de retour et mot `jal` de l'appelant, propre à l'overlay chargé) et
  rendent la main tout de suite ; la mémoire du jeu n'est pas retouchée et le reste du démarrage est le même (lecture de
  la carte mémoire, table des fichiers, réglages). Les fichiers que le jeu lit d'habitude pendant l'intro (environ
  6 s au rythme du lecteur) se lisent en accéléré (comme Tab) jusqu'à l'écran titre : 3 s environ après le lancement ;
- **musique des menus continue** (onglet CONFORT, activée par défaut, clé `musique_menus_continue`) : le jeu relance
  la musique d'un menu depuis le début à chaque changement d'écran (piste 2 au menu des modes, piste 3 sur les écrans
  du rider, de la tenue, de la planche et du parcours ; à chaque retour d'une course, après chaque écoute à la radio).
  Quand il redemande Play depuis le début d'une de ces deux pistes, le lecteur reprend là où elle en serait si elle
  n'avait jamais été coupée (dernier secteur joué + temps écoulé, en boucle sur la durée de la piste), sauf si elle
  venait de finir (le jeu la reboucle : départ du début). Les rapports de position restent vrais : le jeu voit la fin
  de la piste au bon moment. La radio de l'écran du choix (Free Style) ne change que la musique de la course (« The
  Siren » = piste 4, « Two Point Five » = piste 5…, RANDOM = liste mélangée des pistes 4 à 12) : les menus gardent
  leur piste 3 (`src/cdrom.c`) ;
- **journal** `cb2native.log` à côté de l'exe (refait à chaque lancement) : réglages, cadence toutes les 5 s (images du
  jeu et affichées par seconde, pire écart, temps d'affichage, taille de la fenêtre), saccades de plus de 100 ms, et
  blocages (plus de 2 s sans image : adresse du processeur émulé, fonction lisible en cours), notés par une
  surveillance à part. Test en fenêtre : `--fenetre-test N:dossier:pas` (boutons de `--press` / `--hasard`, image
  affichée enregistrée toutes les « pas » images avec une ligne dans `dossier/info.txt`, sortie à l'image N).

Vérifié : BIOS → logo UEP → film d'intro → écran titre du Remix → menus → descente du Big Air en Compétition.

Pas encore : réverbération et bruit du SPU.

## Version américaine (SCUS-94358) et musiques de l'autre version

L'exe reconnaît la version du disque à son exe de démarrage (ligne BOOT de `SYSTEM.CNF`, `src/version.c`) :

- **Europe** (`SCES_009.92`, Remix compris) : tout est comme avant (PAL 50 Hz, 314 lignes, VBlank à la ligne 288) ;
  même `--hash` qu'avant ces changements sur la descente du Big Air (5 700 images).
- **USA** (`SCUS_943.58`) : NTSC 60 Hz (263 lignes, VBlank à la ligne 240, fenêtre cadencée à 60 images/s), lecteur
  « SCEA » (démarrage complet par le BIOS avec `--logo`), BIOS américain cherché d'abord (`scph1001.bin`,
  `scph5501.bin`, `scph7001.bin`, `scph7501.bin`, `scph101.bin`, puis les PAL), overlays à 0x8005AB68 (bandes noires
  du 16:9). Les **fonctions lisibles** (`src/game`) sont coupées : elles sont écrites pour les adresses européennes
  (variables, appels ; leur contrôle de taille et de CRC empêche déjà qu'elles prennent la place du code américain, et
  aucune n'est appelée sur ce disque). Le **code recompilé** sert aux deux versions : un bloc n'est pris que si ses
  mots sont exactement ceux en mémoire, il suffit donc de noter aussi les blocs de la version américaine (en jouant, ils
  s'ajoutent à `cb2native_blocs.bin`) puis de refaire `recomp.sh` ; un même exe contient les blocs des deux versions.
  Le menu du Remix (onglets COMP…GAME, adresses européennes) n'est proposé que sur le disque européen ; le Remix
  américain (`docs/remix_usa.md`, branche `remix`) se joue avec ses propres écrans.
  Vérifié : film d'intro, écran titre, menus, Tour Competition, descente du Big Air (`--exec recomp` et `--exec blocs`
  donnent le même `--hash` ; 99,9995 % des blocs exécutés en C après la collecte), aussi le démarrage complet par le
  BIOS `scph1001.bin`, et en fenêtre : 60,0 images du jeu par seconde en menus et en course.
  Correspondance des adresses entre versions : `tools/port_usa.py` (utilisé par le Remix américain) ; ici pas besoin :
  le recompilateur travaille sur les mots du code, quelle que soit la version.

**Musiques de l'autre version** (onglet SON du menu, ligne « Musiques » ; `.ini` : `musiques_autre_version=1` et
`musiques_de=chemin` ; en test : `--musiques-de autre_disque.chd`) : pendant une partie sur un disque, les pistes CD de
l'autre version sont lues directement dans son `.chd` (ou `.bin/.cue`, `.bin` complet), sans rien copier. Sans chemin,
l'exe cherche l'autre version parmi les `.chd` / `.cue` / `.bin` au nom de Cool Boarders 2 du dossier du disque, puis de
celui de l'exe (une image sans pistes audio, `.iso` ou « (Track 01).bin » seul, est écartée). C'est aussi le moyen
d'avoir de la musique en jouant sur un `.iso`.

- Correspondance des pistes (appels de musique des deux versions, comme `cb2disc.compose_soundtrack`) : 2 à 12 mêmes
  numéros (menus 2 et 3, liste des courses 4 à 12), Europe 13..20 = USA 14..21 ; la piste 13 américaine (pas
  d'équivalent européen, jamais lancée par un numéro fixe) prend la 13 européenne.
- Le jeu lance une piste (Play) : le lecteur joue à la place la piste correspondante de l'autre disque, à la même
  proportion de la piste. Les durées diffèrent (menu 3 : 125 s aux USA, 203 s en Europe) : la position rendue au jeu
  (rapports, GetlocP, fin de piste) est celle de sa propre piste à la même proportion, pour qu'il voie la fin quand la
  musique de l'autre disque finit (boucle, piste suivante de la liste des courses).
- Niveau égalisé : gain = niveau efficace (RMS) de la piste du jeu / celui de la piste jouée (entre 1/4 et 2), mesuré
  sur les deux disques à la première lecture de la piste (4 secteurs de suite à une place tirée dans chacune de 128
  tranches : un pas régulier tombe toujours sur le même temps de la mesure et se trompe de 15 % ; 40 à 80 ms, une
  fois par piste). Les musiques de course américaines sont 1,5 à 3 fois plus fortes que les européennes : dans le jeu
  européen elles sont baissées d'autant, et les européennes montées (2 au plus) dans le jeu américain.
- Changement possible en pleine musique (reprise à la même place). Seules les positions de lecture que le jeu garde en
  mémoire changent : sur la descente du Big Air avec les musiques américaines, l'empreinte de l'image 5 700 (RAM,
  registres, cycles) est la même que sans.
- Vérifié par corrélation avec les pistes des disques : menu 2 de l'autre version retrouvé dans le son produit
  (0,96 à 0,97), boucle de la piste 3 (plus courte) relancée par le jeu à la fin de la musique américaine, changement
  à la volée retrouvé à la bonne position. À confirmer à l'oreille.

**Contenus de l'autre version** (onglet VERSIONS du menu, tout coupé par défaut ; code : `src/regions.c`, enquête :
`docs/pal_vs_usa.md`) : avec l'autre disque trouvé comme pour les musiques (même chemin, même recherche), trois
lignes au choix, « d'origine » ou « de la version US / PAL » :

- **Écran titre** (`ecran_titre_autre_version=1`) : `ETC/CB2T1x.FBD` et `CB2T2x.FBD` de l'autre disque ; l'image
  (320 × 240 aux USA, 320 × 256 en Europe) est mise à la hauteur de celle du jeu en doublant une ligne sur 15 ou en
  sautant une sur 16 (pas de lissage ; même hauteur à l'écran, proportions gardées).
- **Panneaux publicitaires** (`panneaux_autre_version=1`) : textures du half-pipe (`DATA/CRSFBD/HS.FBD`) et
  `TS.FBD` de l'autre disque ; sur le disque américain, palettes des deux panneaux du White Resort (`AS3.FBD`) prises
  du fichier européen (panneaux effacés). Sur le disque européen, pas de panneaux américains au White Resort : la
  version européenne les a retirés du modèle du parcours, qui n'est pas touché.
- **Musique de chargement** (`musique_chargement_autre_version=1`) : le son 8 des banques `SEL_SE.VB` et
  `SBC_SEL.VB` (boucle des chargements, jouée par le SPU et non par le CD) est remplacé, à l'écoute seulement, par
  celui de l'autre disque.

Écran titre et panneaux : le lecteur CD émulé sert au jeu, à la place des secteurs de ces fichiers, ceux préparés au
lancement depuis l'autre disque (mêmes tailles) ; la musique : le SPU fait entendre l'autre son sur la voix qui joue
celui du jeu, sans changer son état. Changement pris en compte à la prochaine lecture du fichier (écran titre suivant,
course suivante). Options coupées : rien n'est préparé, même `--hash` qu'avant ; musique seule : même `--hash` aussi.

## Recompilation MIPS → C

Le code du jeu vient du disque du joueur : le C qui en sort est fabriqué sur sa machine (`build/gen/`, ignoré par git)
et l'exe qui le contient ne se distribue pas.

1. **Collecte** : pendant une partie, chaque bloc exécuté par l'interpréteur est noté avec ses mots de code tels qu'ils
   sont en mémoire (overlays et retouches du Remix compris), ainsi que les blocs qu'on atteint par ses branchements.
   En fenêtre : `cb2native_blocs.bin` à côté de l'exe, complété à chaque partie ; en test : `--collect fichier`.
2. **Traduction** : `CC=/chemin/clang ./recomp.sh cb2native_blocs.bin` écrit une fonction C par bloc (`build/gen/rc_*.c`,
   avec l'assembleur d'origine en commentaire) et recompile l'exe avec (une dizaine de secondes pour 13 000 blocs).
   Plusieurs versions d'un bloc à la même adresse (overlays, version américaine) sont numérotées depuis la première,
   même quand elles tombent sur deux fichiers (sinon la table renvoyait à un nom absent : erreur de compilation, vue
   avec les 46 705 blocs des deux versions).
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

Mettre `scph5502.bin` (BIOS PAL ; pour la version américaine : `scph1001.bin` ou un autre BIOS américain) à côté de
`cb2native.exe`, puis glisser le `.chd` du Remix sur l'exe (ou le mettre
dans le même dossier ; sans argument l'exe prend un `.chd`, sinon un `.cue`, un `.bin`, un `.iso`, « Remix » d'abord).

### Kit pour les joueurs (zip d'une version GitHub)

`python tools/kit.py` (après `build.sh`) → `build/CoolBoarders2_PC_<commit>.zip` : `cb2native.exe`, `kit/RUNME.bat`,
`kit/RUNME.ps1`, `kit/LISEZMOI.txt` (FR/EN), `VERSION.txt` et les dossiers vides `customcostumes/` et `customboards/`
(chacun avec son `LISEZMOI.txt`), **sans aucune donnée du jeu** (le script refuse disques,
BIOS, images, sons). `RUNME.bat` appelle `RUNME.ps1` (Windows PowerShell 5.1, BOM ajouté par `kit.py`) : il trouve
le disque (argument glissé, dernier disque joué retenu dans `disque.txt`, disques du dossier en écartant BIOS et pistes
d'un `.cue`, Remix d'abord ; liste de choix s'il y en a plusieurs, sinon fenêtre « Ouvrir »), demande le BIOS s'il
manque (512 Ko, copié sous le nom attendu par l'exe), puis lance l'exe. `RUNME.ps1 -Essai` écrit ce qu'il ferait,
sans fenêtre ni lancement (tests).

### Tenues et planches perso (`src/custom.c`)

Deux dossiers à côté de l'exe, lus au lancement (onglet PERSO du menu F1 : ce qui est chargé, aperçu ; les fichiers
lus et les erreurs vont dans `cb2native.log`) :

- `customcostumes/*.cb2skin.json` : les tenues du site du Remix (format des fichiers « Enregistrer la tenue » et de
  `skins/*.cb2skin.json` : v1 `png` 128 x 256, v2 `recipe`). Le calcul du site (`configuredSectors` de `app.js` :
  `fromRGBA` + `writeFBD`, texture de Compétition de Gray et Snowman sur un disque du Remix, textures de l'écran
  WEAR dans `TITLE/CHR.DAT`) est porté en C avec les arrondis de JavaScript ; les secteurs obtenus sont servis à la
  place de ceux du disque (`cdrom.c`), le `.chd` n'est jamais modifié. Chaque tenue s'active ou se coupe dans
  l'onglet PERSO (`tenue_coupee=` dans `cb2native.ini`).
- `customboards/` : planche PNG 128 x 64 (`*.cb2board.png` ou l'« Exporter PNG » de l'éditeur du site ; tEXt
  facultatifs `cb2name`, `cb2style` = Free Style / All-Around / Alpine, `cb2type` = Type-1..3 ; autre taille :
  recadrée comme le site), carte mémoire du site (128 Ko) ou sauvegarde brute de 16 Ko. Celle choisie dans l'onglet
  PERSO (`planche_perso=` dans `cb2native.ini` ; la première par défaut) est écrite comme `Board.writeFile` dans une
  copie de la carte du joueur que voit le jeu (`sio.c`) : c'est la planche « Original » (`BESCES-00992BOARD1`,
  `BASCUS-94358BOARD1` sur le disque américain). Les secteurs qui diffèrent de la carte du joueur ne sont jamais
  écrits dans son `.mcd`. Dans le jeu : OPTIONS > BOARD EDIT, puis l'outil Load de l'éditeur.

Dossiers vides ou absents : même `--hash` qu'avant. En test (`--headless`), les dossiers ne sont lus qu'avec
`--perso dossier/` ; `--perso-dump f` écrit les secteurs servis (`[u32 lba][2048 octets]`, triés) et la carte vue par
le jeu (`f.mcd`, et `f.K.mcd` pour chaque planche) : comparés octet pour octet au moteur du site (node, `app.js` /
`board.js`) : 6 et 39 tenues sur le disque européen d'origine, 39 tenues sur un Remix complet (2 367 secteurs, 0 écart),
5 planches de formats différents.

### Formats du disque

Mêmes formats pour le disque européen (SCES-00992) et américain (SCUS-94358) ; `--toc disque` affiche le format, la
table des pistes et ce qui manque.

| Format | Lu | Ce qui manque |
|---|---|---|
| `.chd` (v5 : cdlz, cdzl, cdfl) | directement | rien |
| `.cue` + un `.bin` | `.cue` (`INDEX 00/01`, `PREGAP`) | rien |
| `.cue` + un `.bin` par piste (Redump : « (Track 01).bin »…) | idem, un fichier par ligne `FILE` | rien |
| `.bin` seul, disque complet | table des pistes refaite d'après les fichiers `/CDDA/BGMx.DA` du disque (début de chaque piste, prégap de 2 s) ; un `.cue` du dossier qui cite le `.bin` est pris s'il existe | rien |
| « (Track 01).bin » seul | idem | la musique (pistes CD absentes) |
| `.iso` (2 048 octets par secteur) | secteurs bruts refaits : synchro, en-tête, sous-en-têtes d'après le système de fichiers, EDC/ECC | la musique (19 / 20 pistes CD) et le son des trois films (XA) |
| `.cue` avec `MODE1/2048` (`.iso`) + `.wav` | `.iso` comme ci-dessus, `.wav` comme pistes audio (`FILE … WAVE`, aussi `MOTOROLA`) | le son des films |

Mesuré (5 600 images : démarrage, film d'intro, menus, film SBC, Tour Competition, descente) sur les deux versions :
les `.cue` à un ou plusieurs `.bin`, le `.bin` seul (complet ou piste 1 seule) et le `.iso` donnent **le même `--hash`**
(RAM et registres à chaque image) que le `.chd` ; même son au bit près pour le BIN/CUE à plusieurs fichiers ; aussi sur
15 000 images au hasard (`--hasard`), et pour le Remix écrit par les patcheurs dans chaque format (`.cue` à un ou
plusieurs `.bin`, `.cue` de la seule piste de données, `.iso`) contre le Remix `.chd`. Un `.cue` de la seule piste de
données reçoit les pistes audio d'après les `*.DA` (absentes, muettes), pour que le jeu voie la même table. Le `.iso`
se joue donc entièrement, films compris (le jeu lit les films en secteurs de 2 340 octets : sous-en-têtes et EDC/ECC
refaits identiques au disque). Ce qu'il perd, mesuré au son enregistré (`--wav`, niveau efficace) : film d'intro
4 413 → 0 (muet), film SBC 4 685 → 642 (seulement les bruitages), musique des menus 3 876 → 855, descente 4 591 →
2 159 (bruitages sans musique). Pourquoi : un `.iso` ne garde que les 2 048 octets de données de chaque secteur de la
piste 1 ; les musiques sont des pistes audio CD (absentes), et le son des films est en secteurs XA mode 2 forme 2
(2 324 octets dont l'`.iso` n'a que le début : pas décodés, muets plutôt que du bruit ; leurs données restent lisibles,
le Remix range des fichiers à la fin des films). Un bandeau le dit au lancement (10 s)
et le journal `cb2native.log` aussi ; pour la musique, mettre l'autre version du jeu à côté (onglet SON).

Touches : flèches, X = croix, C = rond, S = carré, D = triangle, Entrée = START, Retour arrière = SELECT,
Q/E = L1/R1, A/Z = L2/R2, Échap = quitter. Une manette Xbox (XInput) marche aussi.
F1 ou Échap : menu (manette : L3+R3) ; F2 : graphismes d'origine / nouveaux (clic du stick droit seul) ; F5 : sauvegarde
rapide (stick droit enfoncé + LB) ; Maj+F5 ou F9 : la recharger (stick droit enfoncé + RB) ; Alt+Entrée ou F11 : plein
écran ; Tab maintenu : accéléré.

Tests sans fenêtre : `cb2native.exe --headless 3000 --press 2200-2206:START --shot 2300:titre.png --wav son.wav disque.chd`
(`--toc` : format et table des pistes du disque, puis sortie ; `--no-cd-audio` coupe la musique pour n'écouter que les voix du SPU, `--trace` journalise CD / SPU / carte,
`--card f.mcd` branche une carte, `--perso dossier/` lit ses tenues et planches perso, `--musiques-de autre.chd` joue les musiques de l'autre version, `--menu-key F:onglet:ligne` actionne une ligne du menu à l'image F,
`--menu-shot onglet img.png` capture le menu à la fin, `--scale N` rend en xN ; sans fenêtre, x1 par défaut ; `--no-subpixel` garde les sommets entiers, `--no-perspective` le placage affine, `--no-ciel` les fonds d'origine (pixels) ;
`--savestate F:etat` prend une sauvegarde rapide juste après l'image F, `--loadstate etat` part d'une sauvegarde
rapide et reprend à son image (`--hash` : même empreinte que la partie continue) ; `--passer-intro`, `--jauge`,
`--trace-jauge` (état du saut et charges du rider à chaque image), `--ecran F:img.png` capture la fenêtre entière,
jauge comprise ; en test en fenêtre, `--savestate F:etat` fait comme F5 à l'image F et `--loadstate etat` comme F9 à
l'image 2). `--record F-G:dossier[:LxH]` enregistre les images F à G (`video.rgb` rgb24 à 60 i/s sur une toile 1920 x 1080,
4:3 au milieu ou 16:9 plein cadre selon la scène, images intermédiaires avec `--interp`) et le mixage final du son
(`audio.wav`) ; `src/record.c`. La vidéo promo du site se monte d'une commande avec `tools/promo.py` (ffmpeg : séquences
scriptées, cartons, comparaison avant / après, logo final).
