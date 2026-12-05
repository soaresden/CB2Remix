# Cool Boarders 2 : Europe (SCES-00992) et USA (SCUS-94358)

Comparaison des deux disques, faite à partir des CHD (intégrité vérifiée par `chdman verify` sur les deux).

## En bref

| | Europe | USA |
|---|---|---|
| Exécutable | `SCES_009.92` | `SCUS_943.58` |
| Date de compilation (chaîne dans l'exe) | 11/11/1997 13:36 | 17/09/1997 09:44 |
| Pistes audio (musiques) | 19 (`BGMA` … `BGMS`) | 20 (`BGMA` … `BGMT`) |
| Fichiers du disque | 380 | 379 |
| Sauvegardes | `BESCES-00992…` | `BASCUS-94358…` |

La version européenne est **la plus récente** (près de deux mois après) : c'est une adaptation de la version américaine.

## Musiques

Bandes-son presque entièrement différentes : sur 19 et 20 pistes, **2 enregistrements seulement sont identiques**
(empreinte SHA-1 du son) :

| Europe | USA | Durée |
|---|---|---|
| `BGML` | `BGMM` | 67 s |
| `BGMS` | `BGMT` | 15 s (presque silencieuse) |

Toutes les autres pistes sont propres à chaque version ; les musiques américaines sont nettement plus fortes
(niveau moyen 1,5 à 3 fois plus élevé). Seule l'européenne contient le code `CdGetToc2` et la chaîne `track=%d,%d` : elle
lit la table des pistes du CD.

### Comment les deux versions lancent leurs musiques (vu dans le portage natif, décembre 2026)

- Fonction « joue la plage N » : 0x800171B4 en Europe, 0x80017074 aux USA. Numéros fixes passés par les overlays :
  menus 3 (MAIN_SEL) et 2 (MODE_SEL) dans les deux versions ; 16 / 17 (courses) et 18 (ENDING) en Europe = 17 / 18 et
  19 aux USA. Liste des courses (mode 5, mélangée) : plages 4 à 12 dans les deux versions (liste par défaut
  0x80048030 en Europe, 0x80047CF8 aux USA). Le Big Air lance la 13 européenne = 14 américaine (même enregistrement).
  La plage 13 américaine (`BGML`) n'est lancée par aucun numéro fixe et n'est pas dans la liste des courses.
- Au lecteur : `Setloc` sur le début de la plage (position du fichier `/CDDA/BGMx.DA`, INDEX 01) puis `Play` sans
  paramètre, mode 0x04 (rapports de position, sans arrêt automatique en fin de plage) ; la fin est vue quand la
  position rapportée dépasse la fin de la plage (une seconde plus tôt si 0x80048044 est mis, en Europe), et le jeu
  relance alors la plage (boucle) ou la suivante de la liste.
- Durées très différentes d'une version à l'autre pour le même rôle (menu 3 : 203 s en Europe, 125 s aux USA).
- Niveaux : mesurer le niveau efficace avec un pas régulier ne marche pas (un secteur sur 24 = 0,32 s, souvent un
  temps de la mesure : 5 718 ou 5 109 pour la même plage selon le départ, 4 821 avec un sur 5) ; tirer les places au
  hasard. Les plages de course américaines restent 1,5 à 3 fois plus fortes.
- Le portage natif joue les deux versions (`port/README.md`) et peut jouer, pendant une partie sur un disque, les
  musiques de l'autre (correspondance ci-dessus, positions rendues au jeu à la même proportion de la plage, niveau
  égalisé plage par plage).

## Code

| Binaire | Fonctions | Code identique |
|---|---|---|
| exécutable | 418 / 415 | 97 % |
| overlays de course (SBC1, SBC2, VS, OMT, BP, HP, FREE, TM, COMB) | même nombre dans les deux versions | 92 à 95 % |
| MAIN_SEL / MODE_SEL / INIT | même nombre | 91 % / 88 % / 43 % |
| **Total** | 3228 fonctions européennes | **93 %** identiques |

(Comparaison des instructions sans les adresses, qui se décalent forcément.)

Ce qui change :

- **Adaptation au 50 Hz** : des seuils exprimés en images passent de 114 à 137, de 113 à 136, etc. (rapport 6/5,
  60 → 50 images par seconde). Concerne les figures en l'air (`<overlay>_playerAirControl`, modifiée dans les 8 modes de
  course) et les chocs (`sbc2_racerBumpResponse`, qui a aussi quelques instructions en plus en Europe).
- **Structure du rider** : de nombreux champs sont environ 0x418 octets plus loin en Europe (ex. 4024 → 5072).
- Textes de la carte mémoire (majuscules aux USA : « No Memory Card! », « Save Successful. »…).
- Les replays de démonstration (`DATA/DEMO/*.DEM`, 20 % d'octets différents) ont été refaits, logique si la physique est
  recalée au 50 Hz.

## Fichiers propres à chaque version

| Europe seulement | USA seulement |
|---|---|
| `ETC/CB2T1E.FBD`, `ETC/CB2T2E.FBD` | `ETC/CB2T1A.FBD`, `ETC/CB2T2A.FBD` |
| `MOVIE/OPMOVIEE.STR`, `SBCMOVE.STR`, `STAFFE.STR` | `MOVIE/OPMOVIEA.STR`, `SBCMOVA.STR`, `STAFFA.STR` |
| `ETC/RANK.DAT`, `LOAD/NOTICE.FBD` | `CDDA/BGMT.DA` |

## Écran titre

Deux fichiers par version dans `ETC/` : `CB2T1E.FBD` / `CB2T1A.FBD` (écran titre) et `CB2T2E.FBD` / `CB2T2A.FBD` (le
même écran quand deux consoles sont reliées par le câble). Format FBD : en-tête de 10 mots de 16 bits (`FB`, 1,
rectangle de la palette, rectangle de l'image dans la mémoire vidéo), la palette, puis l'image.

| | Europe (`…E.FBD`) | USA (`…A.FBD`) |
|---|---|---|
| Image | 320 × 256, 8 bits, en (864, 0) de la mémoire vidéo | 320 × 240, 8 bits, même place |
| Palette | 256 couleurs en (768, 511) | même place |
| Contenu | logo dessiné en couleurs (flamme, « 2 » doré) sur fond noir, copyright de UEP Systems 1997-1998 | photo d'un surfeur en plein saut, logo blanc en lettres droites, mention de marque de SCEA et copyright 1997 |

Deux écrans entièrement différents, mais rangés de la même façon (même place dans la mémoire vidéo, même palette de
256 couleurs, même largeur) : seule la hauteur change avec la norme vidéo, 256 lignes en PAL et 240 en NTSC, qui
prennent la même hauteur sur une télévision.

## Panneaux publicitaires

La version américaine affiche des panneaux d'une marque de barres chocolatées sur deux parcours ; la version
européenne les a remplacés ou enlevés. Repéré en comparant les textures des parcours (`DATA/CRSFBD/*.FBD`, 512 × 512
mots en (512, 0) de la mémoire vidéo, textures 4 bits, palettes à partir de la ligne 448) et les modèles
(`DATA/CRS/CRS_*.DAT`, paquets de polygones qui donnent pour chaque face sa palette et sa page de texture) :

- **Half-pipe** (`CRSFBD/HS.FBD`, 4,7 % d'octets différents) : les panneaux américains sont aux mêmes places que
  leurs remplaçants européens (silhouette de surfeur marquée « spoon », « Bust a Trick! »), mêmes palettes. Le
  parcours américain a en plus 6 objets (panneaux « spoon » et de la marque, textures (768..831, 384..447), palettes
  (928, 449) et (944, 449)) ; dans le fichier européen ces textures et palettes sont vides (transparentes) : les
  objets sont encore dans le modèle européen, mais invisibles.
- **White Resort** (`CRSFBD/AS3.FBD`, Free Style) : l'Europe a retiré les deux panneaux de la marque du modèle du
  parcours (`CRS_AS3.DAT`) et rangé autrement les textures libérées ; leurs palettes américaines sont (944, 451) et
  (960, 451), vides dans le fichier européen.
- `CRSFBD/TS.FBD` : mêmes remplacements, en place (mêmes palettes) ; pas retrouvé dans quel mode ce fichier est
  chargé (Board Park : `BS.FBD`, Big Air et Contest Master : `OM` / `SBC00.FBD`).

Le portage natif (onglet VERSIONS du menu, `port/README.md`) peut montrer l'écran titre et les panneaux de l'autre
version : le lecteur CD émulé sert au jeu, à la place des secteurs de ces fichiers, ceux du disque de l'autre version
(l'image du titre mise à la hauteur, une ligne sur 15 doublée ou une sur 16 sautée, sans lissage). Pour la ville,
seul le disque américain peut être changé (palettes vides prises du fichier européen : panneaux transparents) ; le
modèle du parcours, qui porte aussi les collisions, n'est pas touché, donc pas de panneaux américains sur le disque
européen.

## Musique de chargement

Pendant certains chargements, le jeu joue une courte boucle musicale qui n'est pas une piste CD : c'est le son 8 d'une
banque de sons (`.VB`, ADPCM du SPU), joué sur la voix 23 par la fonction des effets sonores (0x80015D18 en Europe,
0x80015C8C aux USA). Le lecteur CD est alors occupé à lire les fichiers : aucune piste audio ne joue pendant ces
chargements.

| Banque | Chargement | Europe | USA |
|---|---|---|---|
| `SOUND/ETC/SEL_SE.VB` (menus), hauteur 0x1000 (44,1 kHz) | avant le menu principal (Europe seulement) | 7,5 s en boucle | 4,5 s d'intro puis 6 s en boucle |
| `SOUND/ETC/SBC_SEL.VB` (choix du parcours), hauteur 0xDC9 (≈ 38 kHz) | avant une course | ≈ 4,4 s en boucle | ≈ 1 s d'intro puis ≈ 3 s en boucle |

Dans les deux banques, le son 8 commence à 0x8490 du fichier, et tout ce qui le précède (sons 0 à 7) est identique
d'une version à l'autre : la différence entre les fichiers est cette seule musique. Le son américain du menu, plus
long, ne tient pas dans la banque européenne telle quelle (ni l'inverse sans couper l'intro).

L'option « Musiques » de l'autre version du portage (onglet SON) ne remplace que les pistes CD : elle ne change donc
pas ces musiques, et il n'y a pas de chargement où une piste CD manquerait d'équivalent. L'option « Musique de
chargement » de l'onglet VERSIONS s'en charge : quand la voix 23 part sur le début d'un de ces sons, le SPU fait
entendre le son 8 de l'autre disque (même banque), décodé à la même hauteur et avec l'enveloppe de la voix ; l'état du
jeu ne change pas (même empreinte `--hash`). Vérifié par corrélation avec les sons décodés des disques : 1,00 pour le
menu (disque européen, son américain), 0,97 pour la course (disque américain, son européen).

## Autres différences

- Parcours (`DATA/CRS/*.DAT`, 17 fichiers, et `DATA/CRS/VS/*`) : tailles et contenus différents (jusqu'à 28 % des octets
  sur un fichier de même taille) ; à étudier (réglages au 50 Hz ? IA ?).
- Graphismes : quasiment identiques (menus 0,2 %, effets 0,2 %), sauf le half-pipe (`CRSFBD/HS.FBD`, 4,7 %) et l'écran
  d'avertissement (`LOAD/WARNING.FBD`, 14 %).
- Sons : `SOUND/ETC/SBC_SEL.VB`, `SEL_SE.VB`, `SOUND/SBC/SBC1SE.VB`, `SESBCRNK.VB` différents.
- Logo de l'éditeur (`ETC/PRESENTS.DAT`) : 53 Ko en Europe, 13 Ko aux USA.

## Conséquences pour le projet

- Le Remix est fait pour la version européenne ; 93 % du code étant commun, un portage vers la version américaine est
  possible, mais toutes les adresses changent et la structure du rider est décalée.
- La décompilation peut viser les deux versions avec le même découpage : mêmes fonctions, adresses différentes.
- Mettre les musiques américaines dans le Remix européen (ou l'inverse) est techniquement faisable à partir des deux
  disques du joueur (remplacement des pistes audio), sans rien distribuer.
