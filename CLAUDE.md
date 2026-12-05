# Cool Boarders 2 Remix — notes pour Claude

Un seul dépôt GitHub, `soaresden/Cb2Remix` (ex-`cb2-decomp` ; l'ancien dépôt du site a été fusionné dedans le
5 décembre 2026) :

- branche **`main`** : la décompilation de Cool Boarders 2 (PAL, SCES-00992, PlayStation), les notes (`docs/`), le
  portage natif Windows (`port/`) et l'accueil du site (`site/index.html`) ;
- branche **`remix`** : `main` + le **Remix**, un ensemble de mods livré sous forme de patch (`remix/`, `batocera/`,
  `make_remix.py`, `skins/`, `tools/dev/` complet, `docs/modular.md`) et le patcheur du site (`site/remix/`).
  Travailler le Remix sur `remix` (worktree conseillé : `git worktree add ../cb2-remix remix`) ; faire passer `main`
  dans `remix` par `git merge main` (le retrait des fichiers du Remix sur `main` est déjà marqué comme fusionné).

Site (GitHub Pages, `.github/workflows/pages.yml`, à chaque push de `site/**` sur l'une des deux branches) :
https://soaresden.github.io/Cb2Remix/ = `site/` de `main` ; https://soaresden.github.io/Cb2Remix/remix/ = `site/remix/`
de `remix` (le patcheur). Version du Remix : `remix/VERSION` (91) sur `remix`. Historique détaillé, version par
version : **`docs/modular.md`** (branche `remix` ; à lire avant de toucher un mod ; ajouter une entrée « vNN : »).

## Règles du propriétaire (toujours en vigueur)

- **Répondre en français.**
- **Jamais de données du jeu dans un dépôt** (.chd .bin .cue .iso, sons, images, palettes, fichiers du disque) :
  seulement du code, des recettes et des paramètres entiers. Tout ce qui vient du jeu est copié ou calculé **depuis le
  disque du joueur** au moment du patch (ops `sec` avec segments `[0, len, adresse disque]`, ops calculées comme
  `crewmenu`, `crewtex`, `recolor`…). Les polices ajoutées sont libres (OFL/GPL, voir `remix/fonts/LICENSE.txt`).
- Pas d'identifiant de modèle dans les commits. Trailer des commits :
  `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>` (+ la ligne `Claude-Session:` fournie par la session).
- Pousser sur `main` (décomp, portage, accueil du site) et sur `remix` (mods, patcheur) du dépôt unique.
- « Continue jusqu'à ce que je te dise d'arrêter » : enchaîner les demandes, tester dans l'émulateur, publier.
- Le propriétaire teste sur Batocera (TV, manette) et sur PC. Il écoute les sons quand on lui envoie une page HTML
  (Claude ne peut pas écouter : décoder, mesurer, comparer par corrélation, et lui faire confirmer à l'oreille).

## Routine de publication du Remix (branche `remix`, après chaque changement)

1. Modifier `remix/<mod>.py` (et `remix/modular.py` / `site/remix/disc.js` si une nouvelle sorte d'op est nécessaire :
   **les deux moteurs doivent rester identiques**).
2. `CB2_CHD=/chemin/pal.chd python3 tools/dev/build_package.py` → `remix/cb2remix_mods.json.gz`
   (rejoue les `ops()` / `merge()` de chaque module ; idempotent).
3. Tester dans l'émulateur (`tools/dev/mkcfg.py` + `tools/dev/lr.py`, voir plus bas).
4. Monter `remix/VERSION`, puis embarquer le paquet dans le site :
   `site/remix/patches.js` → regex `window.REMIX_MODS={version:'NN',pkg:'<base64 du .json.gz>'}`.
5. Vérifier JS = Python : `node tools/dev/jsmods.js > js.out; python3 tools/dev/pymd5.py > py.out; diff js.out py.out`
   (doit être identique ; env `CB2_SITE` = `site/remix`, `CB2_CHD`).
6. `python3 batocera/mkpygame.py` → `build/CB2_Remix_Patcher.pygame` (Batocera) et `build/CB2_Remix_Patcher_PC.zip`
   (PC : même programme + `LANCER.bat` + `LISEZMOI.txt`). Les envoyer au propriétaire.
7. Doc : entrée vNN dans `docs/modular.md` (et `docs/competition.md` etc. si besoin) ; textes FR/EN du site dans
   `site/remix/i18n.js` (et `index.html`, `progress.js`, `screens/` si l'écran change).
8. Commit + push de la branche `remix` (le site se met à jour tout seul).

## Architecture

- `tools/cb2disc.py` : lecture/écriture du disque (CHD, BIN/CUE), `Disc.read_file`, `read_user`, `write_patched`.
- `remix/modular.py` : moteur du Remix modulaire (FEATURES, `apply(disc, pkg, feats)`, code de configuration
  `CB2-XXXX-XXXX`, ops). Ops : `w` (mot, avec ancien mot vérifié), `b`, `bs` (octets, segments), `append`, `padto`,
  `rec` (enregistrement de répertoire), `sec` (secteur entier : segments copiés du disque ou octets), `crewmenu`,
  `crewtex`, `cgpmd`, `cgfbd`, `icons`, `face`, `fcopy`. Partie embarquable copiée dans le patcheur pygame.
- `site/remix/disc.js` : le même moteur en JavaScript (site).
- `remix/*.py` : un module par mod / correctif (crew, options, toggles, boost, radar, bpletters, bossout, endvoice,
  bamjump, titlesign, wearprev, skipq, voices, snowtod, …). Chacun a un en-tête qui explique le mécanisme.
- `remix/asm.py` : mini-assembleur MIPS (vérifie les immédiats 16 bits depuis v78). Le code des mods va dans des
  **fonctions mortes** vérifiées (aucun appel/saut/pointeur, labels compris) des fichiers du jeu.
- `remix/options.py` + `remix/toggles.py` : écran REMIX dans le jeu (onglets COMP FREE AIR PIPE PARK GAME) ; mot
  sauvegardé 0x80057438 (bit à 1 = coupé ; INV inverse certains bits) ; ses 32 bits sont tous pris : la signature de
  l'écran titre utilise le bit 15 de 0x80057440 (ligne 32). Bloc des interrupteurs copié à 0x801F2000.
- `batocera/pygame_template.py` + `mkpygame.py` : patcheur autonome (Batocera ou PC, détecte `/userdata/roms`).
- `port/` : portage natif Windows en cours (`cb2native.exe`, voir `port/README.md`) : machine PS1 en C (processeur,
  GTE, GPU logiciel, MDEC, CD avec lecture directe du `.chd`), menu intégré, code du jeu recompilé en C par blocs
  (`port/recomp.sh` depuis les blocs notés en jouant ; C généré dans `port/build/gen`, jamais commité).
  Décompilation lisible : `port/src/game/*.c` (1 618 fonctions dont 572 copies entre overlays de course,
  `tools/copies.py` ; vérifiées appel par appel contre le code d'origine, `PARCOURS=tous port/verifier.sh`, guide
  `port/src/game/LISEZMOI.md`).
  Compilation : `CC=.../clang port/build.sh` ; tests : `--headless N --press F-G:START --shot F:img.png` ;
  `--exec blocs` et `--exec recomp` doivent donner les mêmes `--hash`.
- `docs/` : enquêtes et notes (racer, competition, progression, pal_vs_usa, remix_usa, boards…).

## Tests dans l'émulateur (`tools/dev/`)

- `mkcfg.py TAG feat1,feat2,…` : disque de test `$CB2_WORK/m_TAG.bin/.cue` (piste de données patchée + `pal.bin`
  pour l'audio ; il faut `pal_t1.bin`, `pal.bin`, `pal.cue` du joueur dans `$CB2_WORK`).
- `lr.py` : front-end libretro minimal (Beetle PSX `mednafen_psx_libretro.so`, BIOS dans `$CB2_EMU/sys`) :
  `Emu().load(cue)`, `run(n, buttons, buttons2)`, `shot`, `save/loadst`, `ram_bytes`, `ram_write`, `e.rec=[]` (audio
  44,1 kHz stéréo). Boutons : CROSS CIRCLE SQUARE TRIANGLE START SELECT UP DOWN LEFT RIGHT L1 R1 L2 R2.
- Lire `CP0.Regs` dans l'état (`lr._state`) : CAUSE/EPC pour repérer un plantage (ExcCode 4 = adresse invalide).
- Pièges vus : écrire en RAM basse (0x8000E000) casse les chargements ; la pile de la fin de Compétition descend
  jusqu'aux données de Snowman (0x801F4000) → pas de cadre de pile dans les routines appelées là ; les copies d'images
  de l'aperçu WEAR ne doivent pas toucher 0x801F2000 (bloc des interrupteurs) ; zones libres vérifiées au motif :
  0x801DA800..0x801E8000 dans les menus.
- Vitesses des sons : table des jeux de sons 0x80047C0C (16 octets : fichier, table de positions, nombre, hauteur ;
  0x22D = 6 kHz, 0x5CE = 16 kHz). Les noms de fichiers : table de INIT 0x8005F6C8. `remix/sndsets.json`.

## Repères mémoire utiles

g_rider 0x80057408, veste 0x8005740C (J2 : 0x80057412 / 0x80057416), mode 0x80057420, manche 0x80057458, place finale
0x80057460 ; overlays chargés à 0x8005AEA8 ; table des fichiers 0x800583E8 (8 octets : MSF + taille) ; file de
chargement CD func_80013BD0. Curseur de l'écran des modes 0x80070B2C. Alias Jicchi/Nick/Kelly : crew.ALIASV
0x8001FBC4, ALIAS2 0x8001FC98. Voir les modules pour le reste.

## État au 5 décembre 2026 (v91)

- v91 : `touches` : le PRESS START rose de la Compétition (écran de l'épreuve, résultats) devient un grand bouton START
  (case et palette des effets, aucun code) ; la démo montre la Croix et le bouton START (police 8 × 12 des courses).
- v90 : `touches` sur l'écran titre : « Press X Button or Start Button » avec la Croix bleue et un bouton START
  (fonction du titre de MODE_SEL réécrite dans ses 28 mots, 5 caractères libres de la police redessinés).
- v89 : vraies touches PlayStation en couleur (`remix/touches.py` : Croix bleue, Carré rose, Triangle vert, Rond rouge,
  bulles HARD / MIRROR / H+M de la télé ; appliqué avant `hardmirror` ; bit 23 du code).
- v88 : choix du rider rapide (`remix/ridersel.py` : plus de glissement ni de présentation, barres pleines, Haut / Bas
  change de rangée avec crew) et planches en liste 2D à la place du carrousel et de DESIGN (`remix/boardlist.py`, sans
  ligne MAX).
- v87 : vues de caméra BASSE et LOINTAINE dans le cycle de Triangle (`remix/camview.py`, vue gardée à 0x8002E860).
- v86 : compteur de vitesse dans toutes les épreuves, km/h ou mph (`remix/speedo.py`, bits 14 et 13 de 0x80057440,
  lignes 33 et 34 de l'écran REMIX). Portage : bandes noires en 16:9 hors des courses (menus, chargements, vidéos),
  montagne du Big Air corrigée (table des sommets précis à 8 places), trous des images intermédiaires.

- Dernières versions : v78 2e tenue recolorée de Jicchi/Nick/Kelly ; v79 plantage des tenues cachées de Cindy/Irin
  corrigé ; v80 lettre M du Board Park + navigation BOARD ; v82 JUMP AT MAX au Big Air Master + message 16:9 ;
  v84 signature « Mod by soaresden - 11-2026 » réglable dans le jeu (onglet GAME, pas sur le site) ; v85 fin de
  Compétition avec Boss/Gray/Snowman (« great » + leur cri) ; patcheur PC (même .chd que Batocera).
- À confirmer par le propriétaire : cri de Boss/Gray/Snowman audible à la fin (vérifié par les appels, pas à
  l'oreille) ; lettre M attrapable en descente.
- Vérifié le 2 décembre 2026 : patcheur PC v85 sous un vrai Windows 11 (`LANCER.bat`, Python 3.13 sans `py` ni
  pygame : mode console) : Remix créé en 5 s, secteurs identiques au patch de l'atelier (plus la marque CB2REMIX du
  secteur 16, EDC/ECC justes), le .chd démarre et se joue dans Beetle PSX.
- Atelier sous Windows : `build_package.py` y redonne le même paquet sauf les lettres rendues par police (mods max,
  crew, options, sign, sign_r : quelques pixels d'écart, Pillow/FreeType différents) ; à la publication, ne reprendre
  du paquet reconstruit que les mods modifiés. Comparer jsmods/pymd5 avec `diff --strip-trailing-cr`.
- Idée en suspens : ralentir la voix « chipmunk » de Snowman (c'est la hauteur d'origine du jeu, 6 kHz).
- Jicchi, Nick, Kelly ne sont pas jouables en Compétition (crew.MODES) : pas de fin de Compétition avec eux.
