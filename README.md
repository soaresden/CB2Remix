# Cool Boarders 2 : décompilation et portage PC

Décompilation de **Cool Boarders 2** (PlayStation, version PAL **SCES-00992**) et portage natif pour Windows.

Site : **https://soaresden.github.io/Cb2Remix/**

Le dépôt a deux branches :

| Branche | Contenu |
|---|---|
| `main` | la décompilation (`decomp.py`, `config/`, `include/`), les notes (`docs/`), le portage natif (`port/`), l'accueil du site (`site/`) |
| [`remix`](https://github.com/soaresden/Cb2Remix/tree/remix) | `main` + le **Remix** : les mods (`remix/`), `make_remix.py`, les patcheurs Batocera / PC (`batocera/`), le patcheur du site (`site/remix/`, en ligne sous [/remix/](https://soaresden.github.io/Cb2Remix/remix/)) |

**Aucune donnée du jeu n'est dans ce dépôt.** Tout part de ton disque : CHD ou BIN de *Cool Boarders 2 (Europe)*.

## Décompilation

```
pip install -r requirements.txt
sudo apt install binutils-mips-linux-gnu        # assembleur MIPS (sous Windows : dans WSL)
```

1. Mettre l'exécutable et les overlays du disque dans `iso/` (`iso/SCES_009.92`, `iso/INIT.BIN` … `iso/ENDING.BIN`) : la
   page « Extracteur CB2 » le fait depuis le CHD, ou bien `make_remix.py --keep` les laisse dans `work/fs/`.
2. `python3 decomp.py split` : découpe avec splat dans `asm/`.
3. `python3 decomp.py check` : assemble, relie et compare chaque binaire à l'original (`15/15 identiques`).

| Chemin | Contenu |
|---|---|
| `config/<binaire>.yaml` | découpage splat de chaque binaire |
| `config/symbols.<binaire>.txt` | noms des fonctions et variables (à enrichir) |
| `include/macro.inc` | macros de l'assembleur généré |
| `asm/`, `linker/`, `build/`, `assets/`, `work/`, `iso/` | générés ou issus du disque, jamais commités |

Repères :

- Exe : en-tête PS-X EXE de 0x800 ; adresse = offset fichier + 0x8000F800. `.rodata` de 0x80010000 à 0x80012134, code
  jusqu'à 0x80045684, données jusqu'à 0x80050800, puis `.bss` jusqu'à 0x8005AEA8. Bibliothèques Sony PsyQ datées de fin 1996.
- `main()` (0x800121F8) charge la table des fichiers (`g_fileTable`, 0x800583E8), puis boucle : chargement d'un overlay et
  appel de son point d'entrée 0x8005AEAC. Chaque overlay (menus, courses, half-pipe…) commence par son numéro.
- Les zones « mortes » utilisées par le Remix sont des fonctions Sony jamais appelées : `SetGraphReverse` / `SetGraphDebug`
  (0x8002957C) et `DrawOTagEnv` (0x8002A030).

## Portage natif (Windows)

`port/` : une machine PS1 en C (processeur, GTE, GPU logiciel, MDEC, CD qui lit directement le `.chd`) et le code du jeu
recompilé en C par-dessus, avec la décompilation lisible dans `port/src/game/`. Résolution interne x2 à x4, 16:9,
images fluides en course, textes redessinés en vectoriel, menu intégré. Détails : [port/README.md](port/README.md).

## Vérifications

- `tools/cb2disc.py` (lecture CHD/BIN, écriture CHD) : relu correctement par chdman, testé en BIN et en CHD (cdlz, cdzl).
