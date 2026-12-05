// CB2 Remix – the assistant's step 1: the files the player drops (.chd, .iso, .bin / .img, .cue) are grouped into discs
// (a .cue with the .bin files it names) and each disc is identified: Cool Boarders 2 PAL (SCES-00992) or USA
// (SCUS-94358), original, already remixed (CB2REMIX mark of sector 16, or the Remix's exe), modified, or another game.
// Nothing leaves the browser. Also runs under Node (tools/dev/wizard_ident.js): global Disc / window.REMIX* as in jsmods.js.
(function (root) {
  const isNode = typeof module !== 'undefined' && module.exports;
  const G = () => (typeof window !== 'undefined' ? window : root);
  const DiscAPI = () => (isNode ? require('./disc.js') : root.Disc);

  // ---- Remix deltas of patches.js (CB2D: original exe crc32 at 8, size at 12), gzip + base64
  const _P = {};
  async function remixPatch(us) {
    const k = us ? 'REMIX_US' : 'REMIX';
    if (!_P[k]) { const b = Uint8Array.from(atob(G()[k].delta), (c) => c.charCodeAt(0));
      _P[k] = new Uint8Array(await new Response(new Blob([b]).stream().pipeThrough(new DecompressionStream('gzip'))).arrayBuffer()); }
    return _P[k];
  }
  const u32 = (P, o) => (P[o] | (P[o + 1] << 8) | (P[o + 2] << 16) | (P[o + 3] << 24)) >>> 0;
  function remixLoc(exe) { // Remix extras (competition textures of Gray / Snowman), null on a non-Remix exe
    const o = 0x800 + 0x8004f900 - 0x80010000, bcd = (b) => (b >> 4) * 10 + (b & 15);
    const L = ['gray', 'snow', 'eg', 'es'].reduce((m, k, i) => { const p = o + i * 8; const lba = (bcd(exe[p]) * 60 + bcd(exe[p + 1])) * 75 + bcd(exe[p + 2]) - 150; const size = exe[p + 4] | (exe[p + 5] << 8) | (exe[p + 6] << 16); m[k] = { lba, size }; return m; }, {});
    return L.eg.size ? L : null;
  }

  // ---- grouping: .cue + its .bin files
  const ext = (n) => ((/\.([^.\\/]+)$/.exec(n) || [])[1] || '').toLowerCase();
  const DISC_EXT = ['chd', 'bin', 'img', 'iso'];
  function parseCue(text) { // -> [{name, kind, tracks: [{n, type}]}]
    const files = []; let cur = null;
    for (const line of String(text).split(/\r?\n/)) {
      let m = /^\s*FILE\s+(?:"([^"]+)"|(\S+))\s+(\S+)/i.exec(line);
      if (m) { cur = { name: (m[1] || m[2]).split(/[\\/]/).pop(), kind: m[3].toUpperCase(), tracks: [] }; files.push(cur); continue; }
      m = /^\s*TRACK\s+(\d+)\s+(\S+)/i.exec(line);
      if (m && cur) cur.tracks.push({ n: +m[1], type: m[2].toUpperCase() });
    }
    return files;
  }
  // entries: [{name, size, file, text (contents, .cue only)}] -> {items: [disc to open], problems: [what can't be used]}
  // item: {main (the entry to open), cue, cueFiles, missing: [names], audioTotal, audioHave}
  function group(entries) {
    const items = [], problems = [], used = new Set(), byName = new Map();
    const seen = new Set(); entries = entries.filter((e) => { const k = e.name.toLowerCase() + '|' + e.size; if (seen.has(k)) return false; seen.add(k); return true; });
    for (const e of entries) if (ext(e.name) !== 'cue') byName.set(e.name.toLowerCase(), e);
    const audioOf = (f) => f.tracks.filter((t) => t.type === 'AUDIO').length;
    for (const c of entries.filter((e) => ext(e.name) === 'cue')) {
      const files = parseCue(c.text || '');
      if (!files.length) { problems.push({ name: c.name, code: 'cueEmpty' }); continue; }
      const data = files.find((f) => f.tracks.some((t) => t.type !== 'AUDIO')) || files[0];
      for (const f of files) { const e = byName.get(f.name.toLowerCase()); if (e) used.add(e); }
      const missing = files.filter((f) => !byName.has(f.name.toLowerCase())).map((f) => f.name);
      const main = byName.get(data.name.toLowerCase());
      if (!main) { problems.push({ name: c.name, code: 'cueNoData', missing }); continue; }
      const audioTotal = files.reduce((n, f) => n + audioOf(f), 0);
      const audioHave = audioTotal - files.filter((f) => !byName.has(f.name.toLowerCase())).reduce((n, f) => n + audioOf(f), 0);
      items.push({ main, cue: c, cueFiles: files.length, missing, audioTotal, audioHave });
    }
    const tracks = new Map();   // "(Track NN)" audio files dropped without their .cue, grouped by disc name
    for (const e of entries) {
      const x = ext(e.name); if (x === 'cue' || used.has(e)) continue;
      if (!DISC_EXT.includes(x)) { problems.push({ name: e.name, code: 'badExt' }); continue; }
      const m = /^(.*?)\s*\(Track 0*(\d+)\)/i.exec(e.name);
      if ((x === 'bin' || x === 'img') && m && +m[2] > 1) { const k = m[1]; if (!tracks.has(k)) tracks.set(k, []); tracks.get(k).push(+m[2]); continue; }
      items.push({ main: e, cue: null, cueFiles: 0, missing: [], audioTotal: null, audioHave: null });
    }
    for (const [k, ns] of tracks) problems.push({ name: k, code: 'audioTracks', n: ns.length });
    return { items, problems };
  }

  // ---- identification of one disc (same rules as the patch panel always used)
  // -> {item, name, size, file, disc, kind, region 'pal'|'us', exe, state, cfg, loc, audio, err 'notDisc'|'notCB2'}
  // state: 'original' | 'remix' (cfg: its configuration code, when marked) | 'original-us' | 'remix-us' | 'other'
  async function identify(item) {
    const f = item.main.file, read = async (a, b) => new Uint8Array(await f.slice(a, b).arrayBuffer());
    const r = { item, name: item.main.name, size: item.main.size, file: f, disc: null, kind: null, region: null, exe: null, state: null, cfg: null, loc: null, audio: 0, err: null };
    let d;
    try { d = await DiscAPI().open(read, item.main.size, item.main.name); } catch (e) { r.err = 'notDisc'; r.errMsg = e.message; return r; }
    r.disc = d; r.kind = d.kind;
    const exeName = await d.bootExe(); r.exe = exeName.slice(1);
    r.region = exeName === '/SCUS_943.58' ? 'us' : exeName === '/SCES_009.92' ? 'pal' : null;
    if (!r.region || !d.files[exeName] || !d.files['/DATA/CHR/FR/1P/FRM1.PMD']) { r.err = 'notCB2'; return r; }
    r.state = 'other';
    try {
      r.cfg = await d.readConfig();
      if (r.cfg) { r.state = 'remix'; r.loc = remixLoc(await d.readFile('/SCES_009.92')); }
      else {
        const exe = await d.readFile(exeName);
        if (r.region === 'us') {
          const P = await remixPatch(true), o = 0x800 + 0x8004f538 - 0x80010000;
          r.state = (exe[o] | exe[o + 1] | exe[o + 2] | exe[o + 3]) ? 'remix-us' : exe.length === u32(P, 12) && d.crc32(exe) === u32(P, 8) ? 'original-us' : 'other';
        } else {
          r.loc = remixLoc(exe);
          if (r.loc) r.state = 'remix';
          else { const P = await remixPatch(); if (exe.length === u32(P, 12) && d.crc32(exe) === u32(P, 8)) r.state = 'original'; }
        }
      }
    } catch (e) { r.loc = null; }
    try { r.audio = item.cue && item.cueFiles > 1 ? item.audioHave : d.audioTracks().length; } catch (e) { r.audio = 0; }
    return r;
  }

  // ---- what the assistant can do with a disc
  const ORIGINAL = ['original', 'original-us'], REMIXED = ['remix', 'remix-us'];
  const usable = (r) => !r.err && (ORIGINAL.includes(r.state) || REMIXED.includes(r.state));
  // best disc first: original PAL (.chd, then .bin, then .iso), original USA, then the remixed ones
  function rank(r) {
    const s = { original: 0, 'original-us': 1, remix: 2, 'remix-us': 3 }[r.state] ?? 9, k = { chd: 0, bin: 1, iso: 2 }[r.kind] ?? 3;
    return s * 10 + k + (r.audio ? 0 : 0.5);
  }
  const best = (list) => list.filter(usable).sort((a, b) => rank(a) - rank(b));

  const api = { remixPatch, remixLoc, u32, ext, parseCue, group, identify, usable, best, ORIGINAL, REMIXED };
  if (isNode) module.exports = api; else root.CB2Id = api;
})(this);
