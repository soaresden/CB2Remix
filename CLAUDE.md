# CB2Remix (site) — notes pour Claude

Site GitHub Pages du Cool Boarders 2 Remix : patch du disque du joueur dans le navigateur (`disc.js`, même moteur que
`remix/modular.py` du dépôt `soaresden/cb2-decomp`), page Progression (`progress.js`, lit une sauvegarde), éditeur de
planches / skins, textes FR/EN (`i18n.js`). **Tout le contexte, les règles et la routine de publication sont dans
`CLAUDE.md` de cb2-decomp** (répondre en français, aucune donnée du jeu ici, JS = Python vérifié à chaque version).

- `patches.js` : `window.REMIX_MODS={version:'NN',pkg:'<base64>'}` = `remix/cb2remix_mods.json.gz` de cb2-decomp.
- `seed.js` : code de configuration (IDS dans le même ordre que `modular.IDS` ; ne jamais réordonner).
- `app.js` : liste des mods proposés (`MODS`, sans 'lift' ni 'sign').
- `screens/` : captures d'écran prises dans l'émulateur (`tools/dev/lr.py` de cb2-decomp).
