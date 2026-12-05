// CB2 Remix – the installer: one full screen, one pane per step, ◀ / ▶ at the bottom (also ← → and a swipe).
// 1 Original or Remix, 2 PSX or PC, then only what applies: the disc (ident.js; just checked for the original),
// the mods (app.js's panel, Remix only), the costume and board editors (app.js), the result.
// The patch itself is app.js's (#patchGo: same engine, same output, same configuration code).
(() => {
  const $ = (s) => document.querySelector(s), $$ = (s) => [...document.querySelectorAll(s)], t = I18N.t, App = window.CB2App, Id = CB2Id;
  const KIT = 'https://github.com/soaresden/Cb2Remix/releases/latest/download/CoolBoarders2_PC.zip';   // the PC kit, link that never changes
  const W = { entries: [], infos: [], problems: [], gen: 0, busy: false, step: 'want', want: null, target: null, bato: null, base: null, made: null, seen: new Set(['want']),
    mode: 'wizard', pos: { about: 'decompilation', studio: 'costumes' } };
  // three sequences of screens on the same ◀ ▶ bar: the installer (its path depends on the answers), "About" (the old
  // home page's panes) and the Remix tab (the costume and board editors, outside the installer)
  const ABOUT = ['decompilation', 'portage', 'remix', 'touches', 'chantier', 'jouer'], STUDIO = ['costumes', 'boards'];
  const NAME = { want: 'sWant', target: 'sTarget', bato: 'sBato', discs: 'sDiscs', mods: 'sMods', costumes: 'sCostumes', boards: 'sBoards', result: 'sResult',
    decompilation: 'home_n1', portage: 'home_n2', remix: 'home_n3', touches: 'home_n4', chantier: 'home_n5', jouer: 'home_n6', home: 'sInstall' };
  const mk = (tag, cls, txt) => { const e = document.createElement(tag); if (cls) e.className = cls; if (txt != null) e.textContent = txt; return e; };
  const size = (n) => n >= 1e9 ? (n / 1073741824).toFixed(2).replace('.', t('wDec')) + ' ' + t('wGB') : Math.round(n / 1048576) + ' ' + t('wMB');
  const isOrig = (r) => !!r && Id.ORIGINAL.includes(r.state);
  const onBato = () => W.want === 'remix' && W.target === 'psx' && W.bato === 'yes';   // the console patches its own disc
  const patching = () => W.want === 'remix' && isOrig(W.base) && !onBato();            // a disc is created at the end
  // discs the chosen path can use: any Cool Boarders 2 to just check it (original), an original or remixed one (Remix)
  const usable = () => { const ok = W.infos.filter((r) => !r.pending && !r.err && r.region); return W.want === 'orig' ? ok.sort((a, b) => (Id.usable(a) ? 0 : 1) - (Id.usable(b) ? 0 : 1)) : Id.best(ok); };

  // ---------- the path
  // Original + PSX: nothing to do. Remix + PSX asks "Batocera?": yes = the console's own patcher (mods chosen here,
  // no disc to drop), no = the disc built in the browser. PC: the disc (checked, or remixed here), editors, the kit.
  function flow() {
    const f = ['want', 'target'];
    if (!W.want || !W.target) return f;
    if (W.want === 'orig' && W.target === 'psx') return [...f, 'result'];
    if (W.want === 'remix' && W.target === 'psx') { f.push('bato'); if (!W.bato) return f; }
    if (onBato()) return [...f, 'mods', 'result'];
    f.push('discs');
    if (W.want === 'remix' && (!W.base || W.base.state === 'original')) f.push('mods');
    if (W.target === 'pc' || (W.want === 'remix' && (!W.base || W.base.state === 'original'))) f.push('costumes');
    f.push('boards', 'result');
    return f;
  }
  const seq = () => (W.mode === 'about' ? ABOUT : W.mode === 'studio' ? STUDIO : flow());
  const cur = () => (W.mode === 'wizard' ? W.step : W.pos[W.mode]);
  const can = (s) => W.mode !== 'wizard' || ({ want: !!W.want, target: !!W.target, bato: !!W.bato, discs: !!W.base && !W.busy }[s] ?? true);   // may leave step s forward
  function nav() {
    const f = seq(), c = cur(), i = f.indexOf(c), out = W.mode !== 'wizard' && i === 0, prev = out ? 'home' : f[i - 1], next = f[i + 1];
    const p = $('#wPrev'), n = $('#wNext');
    p.hidden = !prev; p.textContent = prev ? '◀ ' + t(NAME[prev]) : '';
    n.hidden = !next; n.textContent = next ? t(NAME[next]) + ' ▶' : ''; n.disabled = !can(c);
    const dots = $('#dots'); dots.innerHTML = '';
    f.forEach((s, k) => { const li = mk('li', k === i ? 'on' : k < i && W.mode === 'wizard' ? 'done' : ''), b = mk('button'); b.type = 'button'; b.title = b.ariaLabel = (k + 1) + ' · ' + t(NAME[s]);
      b.disabled = k === i || (W.mode === 'wizard' && !(k < i || (W.seen.has(s) && f.slice(i, k).every(can)))); b.onclick = () => go(s); li.append(b); dots.append(li); });
    if (i >= 0) dots.children[i].setAttribute('aria-current', 'step');
    const A = $('#assistant'); A.dataset.mode = W.mode; A.dataset.target = W.mode === 'studio' ? 'all' : W.target || ''; A.classList.toggle('hasdisc', !!App.S.disc);
    $$('.hb[data-mode]').forEach((b) => b.classList.toggle('on', b.dataset.mode === W.mode));
    $('#aboutBtn').classList.toggle('on', W.mode === 'about');
    $$('#aboutMenu [data-go]').forEach((b) => b.classList.toggle('on', W.mode === 'about' && b.dataset.go === c));
    $$('#aboutMenu [data-studio]').forEach((b) => b.classList.toggle('on', W.mode === 'studio' && b.dataset.studio === c));
  }
  async function go(step, mode = W.mode) {
    const f0 = seq(), c0 = cur(); W.mode = mode;
    const f = seq(), dir = mode !== 'wizard' || f0 !== f ? 'in-r' : f.indexOf(step) >= f.indexOf(c0) ? 'in-r' : 'in-l';
    if (mode === 'wizard') { W.step = step; W.seen.add(step); } else W.pos[mode] = step;
    App.S.target = mode === 'studio' ? 'all' : W.target;
    if (mode === 'wizard' && ['mods', 'costumes', 'boards', 'result'].includes(step) && W.base && !onBato()) await prepare();
    if (mode === 'studio' && W.base && App.S.info !== W.base) await App.useDisc(W.base);
    if (mode === 'studio' && !App.S.disc) await App.noDisc();   // no disc: mannequin and blank board
    for (const p of $$('.pane')) { const on = p.dataset.step === step; p.hidden = !on; p.classList.remove('in-r', 'in-l'); if (on) { void p.offsetWidth; p.classList.add(dir); } }
    render(); nav();
    if (mode === 'wizard') history.replaceState(null, '', location.pathname + location.search + (step === 'want' ? '' : '#' + Seed.encode(App.S.cfg)));
    else history.replaceState(null, '', '#' + (mode === 'studio' ? (step === 'boards' ? 'planches' : 'costumes') : step));
    document.dispatchEvent(new CustomEvent('cb2:screen', { detail: { mode, step } }));
  }
  const next = () => { const f = seq(), c = cur(), i = f.indexOf(c); if (i >= 0 && i + 1 < f.length && can(c)) go(f[i + 1]); };
  const back = () => { const f = seq(), i = f.indexOf(cur()); if (i > 0) go(f[i - 1]); else if (W.mode !== 'wizard') go(W.step, 'wizard'); };
  $('#wPrev').onclick = back; $('#wNext').onclick = next;
  const busyUI = () => !$('#extra').hidden || !$('#aboutMenu').hidden || [...$$('.modal')].some((m) => m.style.display === 'flex') || /^(INPUT|TEXTAREA|SELECT|VIDEO)$/.test((document.activeElement || {}).tagName || '');
  document.addEventListener('keydown', (e) => { if (busyUI() || e.altKey || e.ctrlKey || e.metaKey) return; if (e.key === 'ArrowRight') next(); else if (e.key === 'ArrowLeft') back(); });
  { let x0 = null, y0 = 0; const P = $('#panes');   // swipe (not over the drawing surfaces)
    P.addEventListener('touchstart', (e) => { x0 = e.target.closest('canvas, input[type=range], .paged, .bigchoice, video') ? null : e.touches[0].clientX; y0 = e.touches[0].clientY; }, { passive: true });
    P.addEventListener('touchend', (e) => { if (x0 == null) return; const dx = e.changedTouches[0].clientX - x0, dy = e.changedTouches[0].clientY - y0; x0 = null;
      if (Math.abs(dx) > 70 && Math.abs(dy) < 60) (dx < 0 ? next : back)(); }, { passive: true }); }

  // ---------- header: Installer, Remix (editors), About menu; old home page anchors (#portage, #remix…) and #costumes / #planches
  $$('.hb[data-mode]').forEach((b) => (b.onclick = () => (b.dataset.mode === 'studio' ? go(W.pos.studio, 'studio') : go(W.step, 'wizard'))));
  const menu = $('#aboutMenu'), mbtn = $('#aboutBtn');
  const menuShow = (on) => { menu.hidden = !on; mbtn.setAttribute('aria-expanded', on); };
  mbtn.onclick = (e) => { e.stopPropagation(); menuShow(menu.hidden); };
  document.addEventListener('click', (e) => { if (!menu.hidden && !e.target.closest('.menu')) menuShow(false); });
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape' && !menu.hidden) { menuShow(false); mbtn.focus(); } });
  menu.addEventListener('click', (e) => { const b = e.target.closest('[data-go], [data-open], [data-studio], a'); if (!b) return; menuShow(false); if (b.dataset.go) go(b.dataset.go, 'about'); if (b.dataset.studio) go(b.dataset.studio, 'studio'); });
  function route(h) {   // -> true if the anchor names a screen
    h = (h || '').replace(/^#/, '');
    if (ABOUT.includes(h)) { go(h, 'about'); return true; }
    if (h === 'costumes' || h === 'planches' || h === 'studio') { go(h === 'planches' ? 'boards' : 'costumes', 'studio'); return true; }
    if (h === 'accueil' || h === 'assistant' || h === 'installer') { go(h === 'accueil' ? 'want' : W.step, 'wizard'); return true; }
    return false;
  }
  addEventListener('hashchange', () => route(location.hash));
  document.addEventListener('click', (e) => { const a = e.target.closest('a[href^="#"]'); if (a && !a.closest('#extra') && route(a.getAttribute('href'))) e.preventDefault(); });

  // the chosen disc becomes the page's disc (editors, patch); the USA .chd gives its music to a European .chd
  async function prepare() {
    if (App.S.info !== W.base) { await App.useDisc(W.base); W.made = null; }
    const us = W.base.region === 'pal' && W.base.kind === 'chd' ? W.infos.find((r) => !r.err && !r.pending && r.region === 'us' && r.kind === 'chd' && r.audio > 0) : null;
    if ((App.S.us || null) !== (us ? us.disc : null)) App.setUS(us);
    W.us = us;
  }

  // ---------- 1, 2: what and where
  const unmake = () => { if (!W.made) return; W.made = null; App.S.patchedName = null; $('#patchStatus').textContent = ''; };   // another choice: the disc made is not this one
  $$('#p-want .choice').forEach((b) => (b.onclick = () => { W.want = b.dataset.want; unmake(); if (W.base && !usable().includes(W.base)) W.base = usable()[0] || null; render(); nav(); next(); }));
  $$('#p-target .choice').forEach((b) => (b.onclick = () => { W.target = b.dataset.target; unmake(); render(); nav(); next(); }));
  $$('#p-bato .choice').forEach((b) => (b.onclick = () => { W.bato = b.dataset.bato; unmake(); render(); nav(); next(); }));

  // ---------- 3: the disc(s)
  const drop = $('#drop');
  drop.ondragover = (e) => { e.preventDefault(); drop.classList.add('hov'); };
  drop.ondragleave = () => drop.classList.remove('hov');
  drop.ondrop = (e) => { e.preventDefault(); drop.classList.remove('hov'); addFiles([...e.dataTransfer.files]); };
  $('#file').onchange = (e) => { const fs = [...e.target.files]; e.target.value = ''; addFiles(fs); };
  async function addFiles(list, prefer) {   // prefer: names of the discs to use first (the editors' drop zone, the game's folder)
    if (!list.length) return;
    if (prefer) { W.prefer = prefer; W.base = null; }
    for (const f of list) W.entries.push({ name: f.name, size: f.size, file: f, text: Id.ext(f.name) === 'cue' && f.size < 1e6 ? await f.text() : null });
    await regroup();
  }
  const keyOf = (it) => [it.main.name, it.main.size, it.cue ? it.cue.name : '', it.audioHave, it.missing.length].join('|');
  async function regroup() {
    const gen = ++W.gen, { items, problems } = Id.group(W.entries), old = W.infos;
    W.problems = problems;
    W.infos = items.map((it) => { const o = old.find((r) => r.key === keyOf(it)); return o ? Object.assign(o, { item: it }) : { item: it, key: keyOf(it), name: it.main.name, size: it.main.size, pending: true }; });
    W.busy = true; renderDiscs(); nav();
    for (let i = 0; i < W.infos.length; i++) {
      if (!W.infos[i].pending) continue;
      const r = await Id.identify(W.infos[i].item); if (gen !== W.gen) return;
      r.key = keyOf(r.item); W.infos[i] = r; renderDiscs();
    }
    W.busy = false;
    const list = usable();
    if (!list.includes(W.base)) W.base = (W.prefer || []).map((n) => list.find((r) => r.item.main.name === n || (r.item.cue && r.item.cue.name === n))).find(Boolean) || list[0] || null;
    if (W.base && App.S.info !== W.base) await App.useDisc(W.base);
    renderDiscs(); if (W.mode === 'studio') render(); nav();
    document.dispatchEvent(new CustomEvent('cb2:discs'));
  }
  // the PC game's folder (studio.js): its discs replace the ones dropped before, chosen like RUNME.bat does
  async function setDiscs(list, prefer) { W.entries = []; W.base = null; W.prefer = prefer; if (list.length) await addFiles(list); else await regroup(); }
  function removeInfo(r) {
    const gone = new Set([r.item.main, r.item.cue].filter(Boolean));
    if (r.item.cue) { const names = new Set(Id.parseCue(r.item.cue.text || '').map((f) => f.name.toLowerCase())); W.entries.forEach((e) => names.has(e.name.toLowerCase()) && gone.add(e)); }
    W.entries = W.entries.filter((e) => !gone.has(e)); regroup();
  }
  function removeProblem(p) { W.entries = W.entries.filter((e) => !(e.name === p.name || (p.code === 'audioTracks' && e.name.startsWith(p.name)))); regroup(); }
    $('#w1Clear').onclick = () => { W.entries = []; W.base = null; regroup(); };

  const regionTag = (r) => (r.region === 'us' ? t('wUS') : t('wPAL'));
  function formatTag(r) {
    if (r.kind === 'chd') return 'CHD'; if (r.kind === 'iso') return 'ISO';
    if (r.item.cue) return r.item.cueFiles > 1 ? t('wBinCueN', r.item.cueFiles) : 'BIN/CUE';
    return t('wBinAlone');
  }
  function stateOf(r) { // [css class, text]
    if (r.pending) return ['wait', t('wReading')];
    if (r.err === 'notDisc') return ['bad', t('wNotDisc')];
    if (r.err === 'notCB2') return ['bad', t('wNotCB2', r.exe || '?')];
    if (W.want === 'orig' && isOrig(r)) return ['ok', r.region === 'us' ? t('wStOrigUS') : t('wStOrigOK')];
    return { original: ['ok', t('wStOrig')], 'original-us': ['ok', t('wStOrigUS')], remix: ['remix', r.cfg ? t('stRemixCfg', r.cfg) : t('stRemix')], 'remix-us': ['remix', t('stRemixUS')] }[r.state] || ['warn', t('wStOther')];
  }
  function notesOf(r) {
    const n = [];
    if (r.item.cue) n.push(t('wNoteCue', r.item.cue.name));
    if (r.item.missing.length) n.push(t('wNoteMissing', r.item.missing.join(', ')));
    if (r.pending || r.err) return n;
    if (r.kind === 'iso') n.push(t('wNoteIso'));
    else if (!r.audio) n.push(t('wNoteNoAudio'));
    if (W.want === 'orig') { if (!isOrig(r)) n.push(r.state === 'other' ? t('wNoteOtherPC') : t('wNoteRemixedPC')); return n; }
    if (r.state === 'other') n.push(t('wNoteOther'));
    if (r.state === 'original-us') n.push(t('wNoteUS'));
    if (r.state === 'remix' || r.state === 'remix-us') n.push(t('wNoteRemixed'));
    return n;
  }
  function card(r, onRemove) {
    const [cls, st] = stateOf(r), c = mk('div', 'dcard ' + cls), h = mk('div', 'dh');
    h.append(mk('b', null, r.name)); if (onRemove) { const x = mk('button', 'x', '×'); x.type = 'button'; x.title = x.ariaLabel = t('wRemove'); x.onclick = (e) => { e.stopPropagation(); onRemove(); }; h.append(x); }
    c.append(h);
    const g = mk('div', 'tags');
    if (!r.pending && !r.err) g.append(mk('span', 'reg', regionTag(r)), mk('span', null, formatTag(r)));
    if (!r.pending) { g.append(mk('span', null, size(r.size))); c.append(g); }
    c.append(mk('p', 'st', st));
    const ns = notesOf(r); if (ns.length) { const u = mk('ul'); ns.forEach((x) => u.append(mk('li', null, x))); c.append(u); }
    return c;
  }
  function whatFor(r) {
    if (W.want === 'orig') return t('wDoCheck');
    if (r.state === 'original') return t('wDoRemix');
    if (r.state === 'original-us') return t('wDoRemixUS');
    return W.target === 'pc' ? t('wDoPlayPC') : t('wDoPlay');
  }
  function renderDiscs() {
    const box = $('#dcards'); box.innerHTML = '';
    const list = usable(), pick = list.length > 1 && !W.busy;
    for (const r of W.infos) {
      const c = card(r, () => removeInfo(r));
      if (list.includes(r)) {
        c.append(mk('p', 'what', '→ ' + whatFor(r)));
        if (pick) { c.classList.add('pickable'); c.classList.toggle('sel', r === W.base); c.tabIndex = 0; c.setAttribute('role', 'radio'); c.setAttribute('aria-checked', r === W.base);
          c.onclick = () => { if (W.base !== r) unmake(); W.base = r; renderDiscs(); nav(); };
          c.onkeydown = (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); c.onclick(); } }; }
      }
      box.append(c);
    }
    for (const p of W.problems) {
      const c = mk('div', 'dcard bad'), h = mk('div', 'dh'), x = mk('button', 'x', '×'); x.type = 'button'; x.title = x.ariaLabel = t('wRemove'); x.onclick = () => removeProblem(p);
      h.append(mk('b', null, p.code === 'audioTracks' ? p.name + ' (Track …)' : p.name), x); c.append(h);
      c.append(mk('p', 'st', { cueNoData: t('wPbCueNoData', (p.missing || []).join(', ')), cueEmpty: t('wPbCueEmpty'), badExt: t('wPbBadExt'), audioTracks: t('wPbTracks', p.n) }[p.code]));
      box.append(c);
    }
    const any = W.infos.length + W.problems.length;
    $('#w1Clear').hidden = !any;
    $('#drop').classList.toggle('small', !!any);
    const pal = list.filter((r) => r.region === 'pal').length, us = list.filter((r) => r.region === 'us').length;
    $('#w1Sum').textContent = !any ? '' : W.busy ? t('wReading') : list.length ? t('wSumOK', pal, us) + (pick ? ' ' + t('wPickBase') : '') : t('wSumNone');
  }

  // ---------- 4: mods (tabs Mods / Music / Outfits, lists cut into pages that fit the pane)
  function pager(box, bar, items) {
    const P = { page: 0 };
    P.layout = () => {
      const all = items(); bar.hidden = true; if (!all.length || !box.clientHeight) return;
      const cs = getComputedStyle(box), gap = parseFloat(cs.rowGap) || 8, cellH = parseFloat(box.dataset.cell) || 100, minW = parseFloat(box.dataset.minw) || 300;
      const cols = Math.max(1, Math.floor((box.clientWidth + gap) / (minW + gap)));
      bar.hidden = false; const H = box.clientHeight;
      const rows = Math.max(1, Math.floor((H + gap) / (cellH + gap))), per = cols * rows, pages = Math.ceil(all.length / per);
      P.page = Math.max(0, Math.min(P.page, pages - 1));
      box.style.gridTemplateColumns = `repeat(${cols},minmax(0,1fr))`; box.style.gridAutoRows = cellH + 'px';
      if (box.dataset.flow === 'column') { box.style.gridAutoFlow = 'column'; box.style.gridTemplateRows = `repeat(${rows},${cellH}px)`; }   // a rider's outfits read down a column
      all.forEach((it, i) => (it.style.display = Math.floor(i / per) === P.page ? '' : 'none'));
      bar.hidden = pages < 2; bar.querySelector('span').textContent = (P.page + 1) + ' / ' + pages;
      bar.querySelector('.pp').disabled = P.page === 0; bar.querySelector('.pn').disabled = P.page >= pages - 1;
    };
    bar.querySelector('.pp').onclick = () => { P.page--; P.layout(); };
    bar.querySelector('.pn').onclick = () => { P.page++; P.layout(); };
    new ResizeObserver(() => P.layout()).observe(box);
    new MutationObserver(() => P.layout()).observe(box, { childList: true });
    return P;
  }
  const modPager = pager($('#modList'), $('#modPager'), () => [...$('#modList').children]);
  const skinPager = pager($('#skinList'), $('#skinPager'), () => [...$('#skinList').querySelectorAll(':scope > .skgrp > *, :scope > span')]);
  $('#modList').dataset.cell = 104; $('#modList').dataset.minw = 330;
  $('#skinList').dataset.cell = 48; $('#skinList').dataset.minw = 240; $('#skinList').dataset.flow = 'column';
  $('#modList').addEventListener('click', (e) => { // a mod's text: the whole description (cards show 3 lines)
    const p = e.target.closest('.mod p'); if (!p) return; e.preventDefault();
    App.S.dialog(p.parentElement.querySelector('b').textContent, p.textContent, [[t('ok'), true, true]]);
  });
  $$('.mtabs button[data-mt]').forEach((b) => (b.onclick = () => {
    $$('.mtabs button[data-mt]').forEach((x) => { x.classList.toggle('on', x === b); x.setAttribute('aria-selected', x === b); });
    $$('.mpanel').forEach((p) => (p.hidden = p.dataset.mt !== b.dataset.mt));
    modPager.layout(); skinPager.layout();
  }));
  function renderMods() {
    const bato = onBato(), sk = $('.mtabs [data-mt=skins]');
    $('#w3Base').textContent = bato ? t('wForBato') : t('wForDisc', W.base.name);
    sk.hidden = bato; if (bato && sk.classList.contains('on')) $('.mtabs [data-mt=mods]').click();
    const ok = bato || !!W.us, mus = $('#usMus');
    mus.disabled = !ok; mus.closest('label').classList.toggle('mut', !ok);
    if (!ok && App.S.cfg.usMusic) { App.S.cfg.usMusic = false; App.cfgChanged(); }
    const notes = [bato ? t('wMusBato') : ok ? t('wMusOK', W.us.name) : W.infos.some((r) => !r.err && r.region === 'us') ? t('wMusNeedChd') : t('wMusNo')];
    if (W.target === 'pc') notes.push(t('wMusPC'));
    $('#wMusNote').textContent = notes.join(' ');
    App.patchState(); requestAnimationFrame(() => { modPager.layout(); skinPager.layout(); });
  }

  // ---------- 5, 6: costume and board editors (app.js); PC: files for customcostumes/ and customboards/
  function renderEditors() {
    const pc = W.target === 'pc', all = W.mode === 'studio';
    $('#cosText').textContent = all ? t(App.S.disc ? 'cosTextAll' : 'cosTextNoDisc') : pc ? t('cosTextPC') : t('cosTextPSX');
    $('#brdText').textContent = all ? t(App.S.disc ? 'brdTextAll' : 'brdTextNoDisc') : pc ? t('brdTextPC') : t('brdTextPSX');
    $('#btnBuild').hidden = !all;   // installer: the edited costumes go into the disc of the last step; Remix tab: the workshop's own build
  }

  // ---------- last: create / where to put it / the PC kit
  const sumRow = (k, v) => { const li = mk('li'); li.append(mk('b', null, k), mk('span', null, v)); return li; };
  const outExt = (r) => (r.kind === 'chd' ? '.chd' : r.kind === 'iso' ? '.iso' : r.item.cue ? '.bin + .cue' : '.bin');
  const li = (html) => { const e = mk('li'); e.innerHTML = html; return e; };
  const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  function renderResult() {
    const b = W.base, S = App.S, p = patching(), u = $('#wSummary'); u.innerHTML = '';
    const origPSX = W.want === 'orig' && W.target === 'psx', bato = onBato();
    $('#w4Title').textContent = origPSX ? t('oPsxTitle') : bato ? t('wBatoTitle') : p ? t('w4Make') : t('w4Ready');
    u.hidden = origPSX; $('#wMake').hidden = !p;
    if (bato) {
      const c = batoCfg();
      u.append(sumRow(t('wSumTarget'), t('wantRemix') + ' · ' + t('w2Psx') + ' · Batocera'));
      u.append(sumRow(t('wSumMods'), t('summary', c.mods.length, App.MODS.length) + ' · ' + Seed.encode(c)));
      u.append(sumRow(t('wSumMusic'), c.usMusic ? t('musUS').replace(/\s*\(.*\)$/, '') : t('musEU')));
    } else if (!origPSX) {
      u.append(sumRow(t('wSumDisc'), b.name + ' — ' + regionTag(b) + ' · ' + formatTag(b)));
      u.append(sumRow(t('wSumTarget'), (W.want === 'orig' ? t('wantOrig') : t('wantRemix')) + ' · ' + (W.target === 'pc' ? t('w2Pc') : t('w2Psx'))));
      if (p && b.state === 'original') {
        u.append(sumRow(t('wSumMods'), t('summary', S.cfg.mods.length, App.MODS.length) + ' · ' + Seed.encode(S.cfg)));
        u.append(sumRow(t('wSumMusic'), S.cfg.usMusic && W.us ? t('musUS').replace(/\s*\(.*\)$/, '') : t('musEU')));
        const ed = W.target === 'psx' ? Object.values(S.slots).filter((x) => x.dirty).length : 0;
        u.append(sumRow(t('wSumSkins'), String(S.cfg.skins.length) + (ed ? ' + ' + t('wSumEdited', ed) : '')));
      } else if (p) u.append(sumRow(t('wSumMods'), t('wRemixUS')));
      else if (W.want === 'remix') u.append(sumRow(t('wSumMods'), t('wAlready')));
      if (p) u.append(sumRow(t('wSumOut'), t('wOutSame', outExt(b))));
      if (p) App.patchState();
    }
    renderAfter();
  }
  document.addEventListener('cb2:patched', (e) => { W.made = e.detail.name; W.code = e.detail.code; if (W.step === 'result') renderAfter(); });
  const folded = (ul) => { const d = mk('details', 'more'); d.open = !matchMedia('(max-width: 640px), (max-height: 600px)').matches;   // phone: details on demand
    d.append(mk('summary', null, t('wMoreNotes')), ul); return d; };
  // Batocera: the console's own patcher (batocera/mkpygame.py copies it into the site), with the code written into it
  const batoCfg = () => ({ ...App.S.cfg, skins: [] });   // ready-made outfits: the site's disc only
  const save = (blob, name) => { const a = mk('a'); a.href = URL.createObjectURL(blob); a.download = name; document.body.append(a); a.click(); a.remove(); setTimeout(() => URL.revokeObjectURL(a.href), 4000); };
  async function batoDownload(btn) {
    const code = Seed.encode(batoCfg()), st = $('#batoMsg');
    btn.disabled = true; st.textContent = t('wBatoMaking');
    try {
      const r = await fetch('CB2_Remix_Patcher.pygame', { cache: 'no-cache' });
      if (!r.ok) throw new Error('HTTP ' + r.status);
      const src = await r.text();
      if (src.split('SITE_CODE = ""').length !== 2) throw new Error('SITE_CODE');
      save(new Blob([src.replace('SITE_CODE = ""', 'SITE_CODE = "' + code + '"')], { type: 'application/octet-stream' }), 'CB2_Remix_Patcher.pygame');
      st.textContent = t('wBatoDone', code);
    } catch (e) { st.textContent = t('wBatoFail', e.message); }
    btn.disabled = false;
  }
  function renderBato(box) {
    const g = mk('div', 'guide'), code = Seed.encode(batoCfg()); g.append(mk('h3', null, t('wBatoGuide'))); box.append(g);
    const btn = mk('button', 'cta kit', t('wBatoBtn')); btn.type = 'button'; btn.onclick = () => batoDownload(btn); g.append(btn);
    const alt = mk('button', 'linkish', t('wBatoCodeOnly')); alt.type = 'button';
    alt.onclick = () => save(new Blob([code + '\n'], { type: 'text/plain' }), 'cb2remix_code.txt'); g.append(alt);
    const msg = mk('p', 'mut small', ''); msg.id = 'batoMsg'; msg.setAttribute('aria-live', 'polite'); g.append(msg);
    const ol = mk('ol'); ol.append(li(t('wBatoS1')), li(t('wBatoS2')), li(t('wBatoS3'))); g.append(ol);
    const ul = mk('ul'); ul.className = 'notes';
    ul.append(li(t('wBatoDisc')), li(t('wBatoCode', code)));
    if (batoCfg().usMusic) ul.append(li(t('wBatoUS')));
    ul.append(li(t('wBatoLog')), li(t('wBatoNo')));
    g.append(folded(ul));
  }
  function renderAfter() {
    const box = $('#wAfter'), b = W.base, p = patching(); box.innerHTML = '';
    if (onBato()) return renderBato(box);
    if (W.want === 'orig' && W.target === 'psx') {   // nothing to do
      const g = mk('div', 'guide'); g.append(mk('p', 'big', t('oPsxText')));
      const btn = mk('button', 'pri', t('oPsxToPc')); btn.type = 'button'; btn.onclick = () => { W.target = 'pc'; go('discs'); };
      g.append(btn); box.append(g); return;
    }
    const disc = esc(W.made || b.name), binCue = b.kind === 'bin' && !!b.item.cue;
    if (W.target === 'psx') {
      if (p && !W.made) return;
      const g = mk('div', 'guide'); g.append(mk('h3', null, p ? t('wPsxDone') : t('wPsxReady')));
      const ul = mk('ul');
      ul.append(li(t('wPsxBato', disc)), li(t('wPsxEmu')));
      if (b.kind === 'bin') ul.append(li(t('wPsxBin')));
      if (b.kind === 'iso') ul.append(li(t('wNoteIso')));
      if (p) ul.append(li(t('wPsxKeep')));
      g.append(ul); box.append(g); return;
    }
    // PC: the kit (GitHub release, always the same link: cb2native.exe + RUNME.bat), the disc, the player's BIOS
    const g = mk('div', 'guide'); g.append(mk('h3', null, t('wPcGuide'))); box.append(g);
    if (p && !W.made) { g.append(mk('p', 'mut', t('wPcMakeFirst'))); return; }
    const btn = mk('a', 'cta kit', t('wPcKitBtn')); btn.href = KIT; btn.setAttribute('download', ''); g.append(btn);
    const ol = mk('ol'), us = b.region === 'us';
    ol.append(li(t('wPcS1')), li(t('wPcS2', disc, binCue, p || W.want === 'remix', us)), li(t('wPcS3')));
    g.append(ol);
    const ul = mk('ul'); ul.className = 'notes';
    ul.append(li(t(us ? 'wPcBiosUS' : 'wPcBiosPAL') + ' ' + t('wPcAsk')));
    ul.append(li(t('wPcCustom')), li(t('wPcCard')), li(t('wPcMenu')));
    const other = W.infos.find((r) => !r.err && !r.pending && r.region && r.region !== b.region);
    if (other) ul.append(li(other.audio ? t('wPcOther', esc(other.name), other.region === 'us' ? 'US' : 'PAL') : t('wPcOtherNoAudio', esc(other.name))));
    if (b.kind === 'iso') ul.append(li(t('wPcIso')));
    g.append(folded(ul));
  }

  function render() {
    const s = cur();
    $$('#p-want .choice').forEach((b) => b.classList.toggle('sel', b.dataset.want === W.want));
    $$('#p-target .choice').forEach((b) => b.classList.toggle('sel', b.dataset.target === W.target));
    $$('#p-bato .choice').forEach((b) => b.classList.toggle('sel', b.dataset.bato === W.bato));
    if (s === 'discs') { $('#w1Text').textContent = W.want === 'orig' ? t('w1TextOrig') : t('w1TextRemix'); renderDiscs(); }
    if (s === 'mods') renderMods();
    if (s === 'costumes' || s === 'boards') renderEditors();
    if (s === 'result') renderResult();
  }

  // ---------- news and tools: a sheet over the installer
  const sheet = (id) => { $('#extra').hidden = false; document.body.classList.add('sheet'); const el = id && document.getElementById(id); $('#extra').scrollTop = el ? el.offsetTop - 10 : 0; };
  const unsheet = () => { $('#extra').hidden = true; document.body.classList.remove('sheet'); };
  $$('[data-open]').forEach((b) => (b.onclick = () => sheet(b.dataset.open === 'news' ? 'news' : 'more')));
  $('#xclose').onclick = unsheet;
  document.addEventListener('keydown', (e) => { if (e.key === 'Escape' && !$('#extra').hidden && ![...$$('.modal')].some((m) => m.style.display === 'flex')) unsheet(); });
  $$('#extra a[href="#assistant"]').forEach((a) => (a.onclick = (e) => { e.preventDefault(); unsheet(); if (!W.want) { W.want = 'remix'; go('target'); } }));
  $$('#extra a[href="#news"]').forEach((a) => (a.onclick = (e) => { e.preventDefault(); sheet('news'); }));

  I18N.onChange(() => { if (W.made && App.S.patchedName === W.made) $('#patchStatus').textContent = t('patchDone', W.made) + (W.code ? '\n' + t('cfgCode') + ' : ' + W.code : '');   // app.js writes it once
    render(); nav(); });
  if (!route(location.hash)) go('want');
  window.CB2Wizard = { W, addFiles, setDiscs, go, flow, render };   // for tests (tools/dev, the page's console)
})();
