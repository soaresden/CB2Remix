// CB2 Remix – what the Costume Editor and the Board Editor work from: the PC game's folder first (cb2native.exe, the
// player's disc, the port's memory card, cb2native.ini, customcostumes/, customboards/), or anything dropped in their
// zone (a disc, a memory card, a raw board save, a .cb2skin.json, a .cb2board.png, an image, a folder). Everything is
// read here, in the browser; nothing is sent. With Chrome / Edge and the folder's write permission, « Save into the
// game » writes the exported outfit or board into customcostumes/ or customboards/ (and nothing else, ever).
(() => {
  const $ = (s) => document.querySelector(s), $$ = (s) => [...document.querySelectorAll(s)], t = I18N.t;
  const App = window.CB2App, S = App.S, Wz = window.CB2Wizard, BD = App.BD, { RIDERS } = CB2;
  const mk = (tag, cls, txt) => { const e = document.createElement(tag); if (cls) e.className = cls; if (txt != null) e.textContent = txt; return e; };
  const ext = (n) => (/\.([^.\\/]+)$/.exec(n) || ['', ''])[1].toLowerCase();
  const DISC = ['chd', 'cue', 'iso', 'img', 'bin'], IMG = ['png', 'jpg', 'jpeg', 'webp', 'gif'], CARD = ['mcd', 'srm', 'mcr', 'mc'];
  let G = null;   // the game's folder: { name, handle, discs, memo, elsewhere, card, ini, costumes, boards, exe }
  let note = '';  // what the last drop did

  // ---------- what a file is (by its content when the name is not enough)
  async function kind(f) {
    const n = f.name.toLowerCase(), e = ext(n);
    if (e === 'json' || e === 'cb2skin') return 'skin';
    if (e === 'ini') return 'ini';
    if (n === 'disque.txt') return 'memo';
    if (IMG.includes(e)) return 'image';
    if (f.size === 131072) { const h = new Uint8Array(await f.slice(0, 2).arrayBuffer()); if (h[0] === 0x4d && h[1] === 0x43) return 'card'; }
    if (f.size === 0x4000) { const h = new Uint8Array(await f.slice(0x200, 0x208).arrayBuffer()); if (String.fromCharCode(...h) === 'ORGBOARD') return 'raw'; }
    if (e === 'bin' && f.size <= 1048576) return 'bios';   // the PlayStation BIOS (512 KB) that RUNME.bat keeps next to the game
    if (DISC.includes(e)) return 'disc';
    return 'other';
  }
  // PNG text chunks (cb2name, cb2style, cb2type of a .cb2board.png)
  function pngText(u8) {
    const out = {}, dv = new DataView(u8.buffer, u8.byteOffset, u8.length);
    for (let o = 8; o + 12 <= u8.length;) {
      const n = dv.getUint32(o), ty = String.fromCharCode(...u8.subarray(o + 4, o + 8));
      if (ty === 'tEXt') { const d = u8.subarray(o + 8, o + 8 + n), z = d.indexOf(0); if (z > 0) out[String.fromCharCode(...d.subarray(0, z))] = String.fromCharCode(...d.subarray(z + 1)); }
      if (ty === 'IEND') break; o += 12 + n;
    }
    return out;
  }
  const styleOf = (s) => { const k = String(s || '').toLowerCase().replace(/[^a-z0-9]/g, ''); return k === 'allaround' || k === '1' ? 1 : k === 'alpine' || k === '2' ? 2 : 0; };
  const typeOf = (s) => { const m = /([1-3])\s*$/.exec(String(s || '')); return m ? +m[1] - 1 : 0; };
  const loadImg = (blob) => new Promise((ok, ko) => { const i = new Image(); i.onload = () => ok(i); i.onerror = () => ko(new Error(t('gBadImage'))); i.src = URL.createObjectURL(blob); });
  // a board file -> { rgba, style, type, name } (PNG: 128 x 64, or covered like the port does; card; raw 16 KB save)
  async function readBoard(f, k) {
    const u8 = new Uint8Array(await f.arrayBuffer()), base = f.name.replace(/\.cb2board\.png$|\.[^.]+$/i, '');
    if (k === 'image') {
      const tx = ext(f.name) === 'png' ? pngText(u8) : {}, im = await loadImg(f), c = mk('canvas'); c.width = Board.W; c.height = Board.H; const x = c.getContext('2d');
      const sc = Math.max(Board.W / im.width, Board.H / im.height); x.imageSmoothingEnabled = im.width !== Board.W || im.height !== Board.H;
      x.drawImage(im, (Board.W - im.width * sc) / 2, (Board.H - im.height * sc) / 2, im.width * sc, im.height * sc);
      return { rgba: x.getImageData(0, 0, Board.W, Board.H).data, style: styleOf(tx.cb2style), type: typeOf(tx.cb2type), name: tx.cb2name || base, board: !!tx.cb2name || (im.width === Board.W && im.height === Board.H) };
    }
    const file = k === 'card' ? Board.readFile(u8, Board.NAMES.eu) || Board.readFile(u8, Board.NAMES.us) : u8;
    if (!file) return null;
    const d = Board.decode(file); return { ...d, name: base, board: true };
  }
  const parseIni = (txt) => { const r = { board: null, off: [] }; for (const l of txt.split(/\r?\n/)) { if (l.startsWith('planche_perso=')) r.board = l.slice(14).trim(); if (l.startsWith('tenue_coupee=')) r.off.push(l.slice(13).trim()); } return r; };

  // ---------- files dropped (or picked) in an editor
  const here = () => (Wz.W.mode === 'studio' ? Wz.W.pos.studio : Wz.W.step);
  const show = (step) => { if (Wz.W.mode === 'studio' && here() !== step) Wz.go(step, 'studio'); };
  async function take(files) {
    const discs = [], notes = [], where = here(); let to = null;
    for (const f of files) {
      let k; try { k = await kind(f); } catch (e) { notes.push(f.name + ' : ' + e.message); continue; }
      try {
        if (k === 'disc') discs.push(f);
        else if (k === 'skin') { const j = JSON.parse(await f.text()); await App.applySkin(j, { file: f.name }); notes.push(t('gSkinLoaded', f.name)); to = to || 'costumes'; }
        else if (k === 'card') { BD.setCard(new Uint8Array(await f.arrayBuffer()), f.name); notes.push(t('gCardLoaded', f.name)); to = to || 'boards'; }
        else if (k === 'raw') { BD.load({ ...(await readBoard(f, k)), file: null }); notes.push(t('gBoardLoaded', f.name)); to = to || 'boards'; }
        else if (k === 'image') {
          const b = await readBoard(f, k);
          if (b.board || where === 'boards') { if (b.board) { BD.load({ ...b, file: null }); notes.push(t('gBoardLoaded', f.name)); } else { BD.importImage(f, 0); notes.push(t('gImgPlace', f.name)); } to = to || 'boards'; }
          else { await App.importTex(f); notes.push(t('gImgTex', f.name)); to = to || 'costumes'; }
        }
        else if (k === 'ini') { if (G) { G.ini = parseIni(await f.text()); lists(); } notes.push(t('gIniRead', f.name)); }
        else if (k === 'bios') notes.push(t('gBios', f.name));
        else if (k === 'memo') notes.push(t('gMemoAlone'));
        else notes.push(t('gUnknown', f.name));
      } catch (e) { notes.push(f.name + ' : ' + e.message); }
    }
    if (discs.length) { notes.unshift(t('gDiscReading')); note = notes.join(' · '); status(); await Wz.addFiles(discs, discs.map((f) => f.name)); notes.shift(); }
    note = notes.join(' · '); status();
    if (to && to !== where) show(to);
  }

  // ---------- the game's folder: a list of { path (relative, '/'), get() -> File }
  async function fromHandle(h) {
    const out = [];
    for await (const [n, e] of h.entries()) {
      if (e.kind === 'file') out.push({ path: n, get: () => e.getFile(), h: e });
      else if (/^custom(costumes|boards)$/i.test(n)) for await (const [n2, e2] of e.entries()) if (e2.kind === 'file') out.push({ path: n.toLowerCase() + '/' + n2, get: () => e2.getFile(), h: e2 });
    }
    return out;
  }
  function fromInput(files) {   // <input webkitdirectory>: "folder/sub/name"
    const out = []; let name = '';
    for (const f of files) {
      const p = (f.webkitRelativePath || f.name).split('/'); name = name || (p.length > 1 ? p[0] : ''); const r = p.slice(p.length > 1 ? 1 : 0);
      if (r.length === 1 || (r.length === 2 && /^custom(costumes|boards)$/i.test(r[0]))) out.push({ path: r.length === 2 ? r[0].toLowerCase() + '/' + r[1] : r[0], get: async () => f });
    }
    return { name, list: out };
  }
  async function fromEntry(d) {   // drag and drop without file handles (Firefox, Safari)
    const all = (dir) => new Promise((ok) => { const r = dir.createReader(), acc = []; const step = () => r.readEntries((es) => { if (!es.length) return ok(acc); acc.push(...es); step(); }, () => ok(acc)); step(); });
    const file = (e) => new Promise((ok, ko) => e.file(ok, ko)), out = [];
    for (const e of await all(d)) {
      if (e.isFile) out.push({ path: e.name, get: () => file(e) });
      else if (/^custom(costumes|boards)$/i.test(e.name)) for (const e2 of await all(e)) if (e2.isFile) out.push({ path: e.name.toLowerCase() + '/' + e2.name, get: () => file(e2) });
    }
    return out;
  }
  async function useFolder(list, name, handle) {
    G = { name, handle: handle || null, discs: [], memo: '', elsewhere: '', card: null, ini: null, costumes: [], boards: [], exe: false };
    note = t('gReadingFolder'); status();
    const top = list.filter((x) => !x.path.includes('/')), low = (x) => x.path.toLowerCase();
    G.exe = top.some((x) => low(x) === 'cb2native.exe');
    const memoE = top.find((x) => low(x) === 'disque.txt'), iniE = top.find((x) => low(x) === 'cb2native.ini'), cardE = top.find((x) => low(x) === 'carte_memoire_1.mcd');
    if (memoE) G.memo = (await (await memoE.get()).text()).replace(/^﻿/, '').trim();
    if (iniE) G.ini = parseIni(await (await iniE.get()).text());
    // the disc, like RUNME.bat: the one named in disque.txt, then a Remix, then the others (not the BIOS, not a .cue's tracks)
    const files = []; for (const x of top) if (DISC.includes(ext(x.path))) { const f = await x.get(); if (!(ext(f.name) === 'bin' && f.size <= 1048576)) files.push(f); }
    const memoName = G.memo.split(/[\\/]/).pop();
    const order = files.map((f) => f.name).sort((a, b) => (/remix/i.test(b) - /remix/i.test(a)) || a.localeCompare(b));
    if (memoName && order.includes(memoName)) order.unshift(memoName);
    else if (memoName) G.elsewhere = memoName;
    G.discs = files;
    // the port's memory card: its « Original board » (read only: the card is never written)
    if (cardE) { const f = await cardE.get(), c = new Uint8Array(await f.arrayBuffer()); if (Board.cardOK(c)) { G.card = f.name; BD.setCard(c, f.name); } }
    for (const x of list.filter((y) => low(y).startsWith('customcostumes/'))) {
      const f = await x.get(); if (!/\.(json|cb2skin)$/i.test(f.name)) continue;
      try { const j = JSON.parse(await f.text()); if (j.format !== 'cb2skin') continue;
        G.costumes.push({ file: f.name, j, name: j.name || f.name, rider: (RIDERS.find((r) => r.id === j.rider) || { name: j.rider }).name, slot: j.slot }); } catch (e) {}
    }
    for (const x of list.filter((y) => low(y).startsWith('customboards/'))) {
      const f = await x.get(), e = ext(f.name); if (!IMG.includes(e) && !CARD.includes(e) && f.size !== 0x4000) continue;
      try { const k = await kind(f), b = await readBoard(f, k); if (b) G.boards.push({ ...b, file: f.name }); } catch (e2) {}
    }
    const by = (a, b) => a.file.localeCompare(b.file, undefined, { sensitivity: 'base' }); G.costumes.sort(by); G.boards.sort(by);
    const active = G.ini && G.ini.board ? G.boards.find((b) => b.file === G.ini.board) : null;
    if (active) BD.load(active);
    note = !G.exe && !files.length && !G.costumes.length && !G.boards.length && !G.card ? t('gNotGame') : '';
    lists(); labels(); status();
    if (files.length) await Wz.setDiscs(files, order);
    status();
  }
  async function pickFolder() {
    if (window.showDirectoryPicker) {
      let h; try { h = await showDirectoryPicker({ id: 'cb2game', mode: 'readwrite' }); } catch (e) { if (e.name !== 'AbortError') { note = e.message; status(); } return; }
      try { await useFolder(await fromHandle(h), h.name, h); } catch (e) { note = t('error', e.message); status(); }
      return;
    }
    $('#gDirIn').click();
  }
  $('#gDirIn').onchange = (e) => { const r = fromInput([...e.target.files]); e.target.value = ''; if (r.list.length) useFolder(r.list, r.name, null); };
  $$('.gfold').forEach((b) => (b.onclick = pickFolder));
  $$('.sfile').forEach((f) => (f.onchange = (e) => { const fs = [...e.target.files]; e.target.value = ''; take(fs); }));

  // drag and drop: anywhere on an editor's pane (the board faces keep their own image drop), and on the installer's disc zone
  function onDrop(e) {
    e.preventDefault(); $$('.hov').forEach((x) => x.classList.remove('hov'));
    const dt = e.dataTransfer, items = [...(dt.items || [])].filter((i) => i.kind === 'file'), files = [...dt.files];
    const hs = items.map((i) => (i.getAsFileSystemHandle ? i.getAsFileSystemHandle().catch(() => null) : null));   // asked during the event
    const es = items.map((i) => (i.webkitGetAsEntry ? i.webkitGetAsEntry() : null));
    (async () => {
      for (let k = 0; k < items.length; k++) {
        const h = hs[k] && (await hs[k]);
        if (h && h.kind === 'directory') return useFolder(await fromHandle(h), h.name, h);
        if (!h && es[k] && es[k].isDirectory) return useFolder(await fromEntry(es[k]), es[k].name, null);
      }
      take(files);
    })().catch((err) => { note = t('error', err.message); status(); });
  }
  for (const id of ['#p-costumes', '#p-boards']) {
    const p = $(id), bar = p.querySelector('.gbar');
    p.addEventListener('dragover', (e) => { if (![...e.dataTransfer.types].includes('Files')) return; e.preventDefault(); bar.classList.add('hov'); });
    p.addEventListener('dragleave', (e) => { if (!p.contains(e.relatedTarget)) bar.classList.remove('hov'); });
    p.addEventListener('drop', onDrop);
  }
  // the installer's disc zone: a dropped folder is the game's folder; files go on as before (wizard.js)
  $('#drop').addEventListener('drop', (e) => { const it = [...(e.dataTransfer.items || [])].filter((i) => i.kind === 'file');
    const dir = it.some((i) => { const en = i.webkitGetAsEntry && i.webkitGetAsEntry(); return en && en.isDirectory; });
    if (!dir) return; e.stopImmediatePropagation(); onDrop(e); }, true);

  // ---------- the folder's outfits and boards, listed to reopen them
  function lists() {
    const gc = $('#gCos'), gb = $('#gBrd'); gc.innerHTML = ''; gb.innerHTML = '';
    gc.hidden = gb.hidden = !G;
    if (!G) return;
    gc.append(mk('h3', null, t('gInFolder', 'customcostumes')));
    if (!G.costumes.length) gc.append(mk('p', 'mut small', t('gNoSkins')));
    for (const c of G.costumes) {
      const b = mk('button'); b.type = 'button'; const off = G.ini && G.ini.off.includes(c.file);
      b.append(mk('span', null, c.name), mk('small', null, c.rider + (off ? ' · ' + t('gCosOff') : '')));
      b.style.flexDirection = 'column'; b.style.alignItems = 'flex-start'; b.title = c.file;
      b.onclick = async () => { try { await App.applySkin(c.j, { file: c.file }); note = t('gSkinLoaded', c.file); } catch (e) { note = c.file + ' : ' + e.message; } status(); };
      gc.append(b);
    }
    gb.append(mk('h3', null, t('gInFolder', 'customboards')));
    if (!G.boards.length) gb.append(mk('p', 'mut small', t('gNoBoards')));
    for (const x of G.boards) {
      const b = mk('button'); b.type = 'button'; b.title = x.file; const c = mk('canvas'); c.width = Board.W; c.height = Board.H;
      c.getContext('2d').putImageData(new ImageData(new Uint8ClampedArray(x.rgba), Board.W, Board.H), 0, 0);
      const on = G.ini && G.ini.board === x.file, tx = mk('span'); tx.append(mk('span', null, x.name), mk('br'), mk('small', null, Board.STYLES[x.style] + ' · Type-' + (x.type + 1) + (on ? ' · ' + t('gBrdOn') : '')));
      b.append(c, tx); b.onclick = () => { BD.load(x); show('boards'); }; gb.append(b);
    }
  }
  // ---------- one status line in every zone: the folder, the disc, the card; or what to drop
  function status() {
    const d = S.disc ? S.file.name : '';
    for (const p of $$('.gstat')) p.textContent = '';
    const line = (p) => {
      const add = (txt, cls, bold) => { if (p.childNodes.length) p.append(' · '); const e = mk('span', cls); if (bold) e.append(mk('b', null, bold), ' '); e.append(txt); p.append(e); };
      if (G) {
        p.append(mk('b', null, t('gFolderName', G.name)));
        if (d) add(d, null, t('gDisc'));
        else if (Wz.W.busy) add(t('wReading'));
        else add(G.elsewhere ? t('gElsewhere', G.elsewhere) : t('gNoDisc'), 'warn');
        add(t('gCounts', G.costumes.length, G.boards.length) + (G.card ? ' · ' + G.card : ''));
      } else if (p.closest('.wfold')) { /* the installer lists the discs itself */ }
      else if (d) add(d, null, t('gDisc'));
      else if (!note) add(t('gNothing'));
      if (note) add(note, 'nt');
    };
    $$('.gstat').forEach(line);
  }
  // « Save into the game » (folder with write access) or « Download for the PC port » (and where to put the file)
  function labels() {
    const w = !!(G && G.handle);
    $('#skinPC').textContent = w ? t('gSaveGame') : t('pcDl'); $('#bPC').textContent = w ? t('gSaveGame') : t('pcDl');
    $('#skinWhere').textContent = w ? t('gWhere', 'customcostumes', G.name) : t('pcSkinWhere');
    $('#brdWhere').textContent = w ? t('gWhere', 'customboards', G.name) : t('pcBoardWhere');
  }
  S.out = async (blob, name, dir) => {
    if (!G || !G.handle) { App.dl(blob, name); return { how: 'dl', name }; }
    try {
      const h = G.handle; let p = h.queryPermission ? await h.queryPermission({ mode: 'readwrite' }) : 'granted';
      if (p !== 'granted' && h.requestPermission) p = await h.requestPermission({ mode: 'readwrite' });
      if (p !== 'granted') throw new Error(t('gNoPerm'));
      const d = await h.getDirectoryHandle(dir, { create: true });
      let exists = false; try { await d.getFileHandle(name); exists = true; } catch (e) {}
      if (exists && !(await S.dialog(t('gReplaceTitle'), t('gReplace', name, dir), [[t('cancel'), false], [t('gReplaceBtn'), true, true]]))) return { how: 'cancel' };
      const fh = await d.getFileHandle(name, { create: true }), w = await fh.createWritable(); await w.write(blob); await w.close();
      // the lists follow
      if (dir === 'customcostumes') { const j = JSON.parse(await blob.text()), c = { file: name, j, name: j.name || name, rider: (RIDERS.find((r) => r.id === j.rider) || { name: j.rider }).name, slot: j.slot };
        G.costumes = G.costumes.filter((x) => x.file !== name).concat(c); }
      else { const f = new File([blob], name), b = await readBoard(f, 'image'); G.boards = G.boards.filter((x) => x.file !== name).concat({ ...b, file: name }); }
      lists(); note = t('gSaved', name, dir); status();
      return { how: 'game', name, dir };
    } catch (e) { App.dl(blob, name); return { how: 'dl', name, err: e.message }; }
  };
  document.addEventListener('cb2:discs', status);
  document.addEventListener('cb2:screen', status);
  I18N.onChange(() => { lists(); labels(); status(); });
  labels(); status();
  window.CB2Studio = { take, useFolder, fromHandle, get G() { return G; } };   // for tests (tools/dev, the page's console)
})();
