// JS = Python check, site side (CB2Remix disc.js + patches.js): node tools/dev/jsmods.js > js.out; python3 tools/dev/pymd5.py > py.out; diff
const SITE = process.env.CB2_SITE || __dirname + '/../../site/remix', CHD = process.env.CB2_CHD || '/home/user/work/cb2/pal.chd';
const fs = require('fs'), zlib = require('zlib'), Disc = require(SITE + '/disc.js');
global.window = {}; require(SITE + '/patches.js');
(async () => {
  const fd = fs.openSync(CHD, 'r'), size = fs.fstatSync(fd).size;
  const read = async (a, b) => { const buf = Buffer.alloc(b - a); fs.readSync(fd, buf, 0, b - a, a); return new Uint8Array(buf); };
  const d = await Disc.open(read, size, 'pal.chd');
  const pkg = JSON.parse(zlib.gunzipSync(Buffer.from(window.REMIX_MODS.pkg, 'base64')).toString());
  for (const feats of [['unlock','special','hardmirror','riders','outfits','max','air','ramming','bam','progress','skipq','crew','rear','news','hplive','options','radar','speedo','camview','ridersel','boardlist','touches','sign'], ['crew','rear','news','hplive','options','radar','speedo','camview','ridersel','boardlist','touches','sign'], ['unlock','special','hardmirror','riders','outfits','max','air','ramming','bam','progress','skipq']]) {
    const r = await d.applyMods(pkg, feats);

    const h = require('crypto').createHash('md5'); const keys = Object.keys(r).map(Number).sort((a, b) => a - b);
    for (const k of keys) { const s = r[k]; const u = s instanceof Uint8Array ? s : s.data; h.update(Buffer.from(u)); }
    console.log(feats.join('+'), keys.length, h.digest('hex'));
  }
})().catch((e) => { console.error(e); process.exit(1); });
