// Assistant du site, étape 1 sous Node : regroupe et identifie les fichiers donnés comme le ferait la page.
// node tools/dev/wizard_ident.js disque.chd jeu.cue jeu.bin …   (env CB2_SITE = site/remix)
const SITE = process.env.CB2_SITE || __dirname + '/../../site/remix';
const fs = require('fs'), path = require('path');
global.window = {}; require(SITE + '/patches.js');
const Id = require(SITE + '/ident.js');
const fileOf = (p) => { const fd = fs.openSync(p, 'r'), size = fs.fstatSync(fd).size;
  return { size, slice: (a, b) => ({ arrayBuffer: async () => { b = Math.min(b, size); const buf = Buffer.alloc(Math.max(0, b - a)); fs.readSync(fd, buf, 0, buf.length, a); return buf.buffer.slice(buf.byteOffset, buf.byteOffset + buf.length); } }) }; };
(async () => {
  const entries = process.argv.slice(2).map((p) => { const name = path.basename(p), f = fileOf(p);
    return { name, size: f.size, file: f, text: Id.ext(name) === 'cue' ? fs.readFileSync(p, 'latin1') : null }; });
  const { items, problems } = Id.group(entries);
  for (const p of problems) console.log('PROBLÈME', p.code, p.name, JSON.stringify(p.missing || p.n || ''));
  const infos = [];
  for (const it of items) { const r = await Id.identify(it); infos.push(r);
    console.log(r.name, '|', r.err || [r.region, r.kind, r.state, r.cfg || '-', 'audio=' + r.audio, it.cue ? 'cue:' + it.cue.name + ' (' + it.cueFiles + ' fichiers, manque ' + it.missing.length + ')' : ''].join(' ')); }
  console.log('meilleur :', (Id.best(infos)[0] || {}).name || '(aucun)');
})().catch((e) => { console.error(e); process.exit(1); });
