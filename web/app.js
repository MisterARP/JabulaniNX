import { openXiso } from './xiso.js';
import { TEXTS } from './texts.js';

// The supported edition: its hashes and the disc's files, as in installer/game.json.
const GAME = await (await fetch('game.json')).json();
const $ = (id) => document.getElementById(id);
const all = (q) => document.querySelectorAll(q);
const saved = { get: (k) => { try { return localStorage.getItem(k); } catch { return null; } }, set: (k, v) => { try { localStorage.setItem(k, v); } catch { /* private window */ } } };
const pause = (ms) => new Promise((r) => setTimeout(r, ms));

// ---- languages
let lang = [saved.get('jnx-lang'), ...(navigator.languages || []).map((l) => l.slice(0, 2).toLowerCase()), 'en'].find((l) => TEXTS[l]);
const t = (key, ...args) => TEXTS[lang][key].replace(/\{(\d)\}/g, (_, i) => args[i]);

// ---- what is going on
// The packages known to work, by the ID in their header, so that a renamed file is recognised too. Any other package of
// this game is taken as well, and shown as not tried.
const PACKS = GAME.packs;
const files = { iso: null, dlc: null, squad: null };  // iso: path -> Blob; dlc and squad: the files
const told = { iso: ['isoNone'], dlc: ['many'], squad: ['one'] };  // what each box says: a text's key and its values
let mode = saved.get('jnx-mode') === 'up' ? 'up' : 'new';  // the whole port, or an update for a console that has it
let view = 'pick', have = null, state = null, message = null, asking = false;

// ---- the program on the PC (installer/install.py), which also serves this page itself
const HERE = location.hostname === '127.0.0.1';
const PROGRAM = HERE ? '' : 'http://127.0.0.1:20100';
async function ask(path, init = {}) {
  const r = await fetch(PROGRAM + path, { ...init, headers: { 'X-JNX': '1', ...init.headers }, ...(HERE ? {} : { mode: 'cors', targetAddressSpace: 'loopback' }) });
  const body = await r.json();
  if (!r.ok) throw Object.assign(new Error(body.error), { answered: true });
  return body;
}
const post = (path, data) => ask(path, { method: 'POST', body: JSON.stringify(data), headers: { 'Content-Type': 'application/json' } });
const missing = () => (have ? have.missing : Object.keys(GAME.disc));

// ---- the line-up
const MEN = ['iso', 'dlc', 'squad', 'kit', 'base', 'codegen', 'optimise', 'shaders', 'build', 'package', 'card'];
const PLAYS = { check: 'iso', send: 'iso', tools: 'base', cache: 'shaders' };  // steps that are another player's
function lineup() {
  const ready = new Set(), at = state && (view === 'work' || view === 'done' || view === 'play') ? PLAYS[state.step] || state.step : null;
  if (mode === 'up' || files.iso || (have && !missing().length)) ready.add('iso');
  if (files.dlc || have?.dlc.some((p) => p.type === 2)) ready.add('dlc');
  if (files.squad || have?.dlc.some((p) => p.type === 1)) ready.add('squad');
  const built = view === 'done' || view === 'play' || at === 'card';
  const upTo = built ? MEN.indexOf('card') : at ? MEN.indexOf(at) : 3;
  for (const m of MEN.slice(3, upTo)) ready.add(m);
  if (view === 'play') ready.add('card');
  const ball = view === 'play' ? null : built ? 'card' : at || (ready.has('iso') ? 'kit' : 'iso');
  return { ready, ball };
}

function draw() {
  document.documentElement.lang = lang;
  document.title = t('title');
  for (const s of all('[data-view]')) s.hidden = s.dataset.view !== view;
  const { ready, ball } = lineup();
  MEN.forEach((m) => {
    const e = document.querySelector(`[data-man="${m}"]`);
    e.classList.toggle('ready', ready.has(m));
    e.classList.toggle('turn', m === ball);
    e.title = ready.has(m) ? t('ready') : m === ball ? t('playing') : '';
  });
  // the optional players do not hold the score back: at the end they count as ready
  const score = view === 'play' ? 11 : ready.size;
  $('score').textContent = score;
  $('bug').setAttribute('aria-label', t('score', score));
  $('clock').textContent = $('where').textContent = t(view === 'play' ? 'final' : view === 'work' ? 'auto' : 'you');
  for (const box of ['iso', 'dlc', 'squad']) {
    const [key, ...args] = told[box];
    $(`t-${box}`).textContent = t(key, ...args);
    document.querySelector(`[data-drop="${box}"]`).className = `drop ${['isoOk', 'accepted', 'acceptedOne', 'onPc'].includes(key) ? 'ok' : ['isoNone', 'many', 'one', 'checking'].includes(key) ? '' : 'bad'}`;
  }
  for (const b of all('[data-mode]')) b.setAttribute('aria-pressed', b.dataset.mode === mode);
  for (const e of all('[data-only]')) e.hidden = e.dataset.only !== mode;
  const up = mode === 'up';
  $('go').textContent = t(up ? 'goUp' : 'go');
  $('n1').textContent = t(up ? 'n1Up' : 'n1');
  $('r1').textContent = t(up ? 'r1Up' : 'r1');
  $('byHand').textContent = t(have?.missing.length ? 'byHandUp' : 'byHand');
  list('dlc');
  list('squad');
  $('go').disabled = !ready.has('iso') || asking;
  $('msg').textContent = message ? t(...message) : '';
  $('retry').hidden = !(message && view === 'work');
  if (view === 'work' && state) {
    $('workH').textContent = t(state.step === 'send' ? 'sending' : `s_${state.step || 'check'}`);
    $('workX').textContent = t(`x_${{ tools: 'base', cache: 'shaders' }[state.step] || state.step || 'check'}`);
    $('workP').textContent = t(state.step === 'send' ? 'sendP' : state.step === 'card' ? 'cardP' : 'workP');
    $('bar').hidden = !!message;
    if (state.total) $('bar').value = state.done / state.total; else $('bar').removeAttribute('value');
    $('percent').textContent = state.total ? `${Math.floor(state.done / state.total * 100)} %` : '';
    const min = state.since ? Math.max(0, Math.floor((state.now - state.since) / 60)) : 0;
    $('clock2').textContent = state.since ? t('elapsed', Math.floor(min / 60), min % 60) : '';
  }
  if (have) $('where2').textContent = have.folder;
}

function speak(to) {
  lang = to;
  for (const e of all('[data-t]')) e.innerHTML = TEXTS[lang][e.dataset.t];
  for (const b of all('[data-lang]')) b.setAttribute('aria-pressed', b.dataset.lang === lang);
  $('faq').innerHTML = TEXTS[lang].faq.map(([q, a]) => `<details><summary>${q}</summary><p>${a}</p></details>`).join('');
  $('howSteps').innerHTML = [['n1', 'check'], ['n4', 'kit'], ['n5', 'base'], ['n6', 'codegen'], ['n7', 'optimise'], ['n8', 'shaders'], ['n9', 'build'], ['n10', 'package']]
    .map(([n, x]) => `<li value="${n.slice(1)}"><b>${TEXTS[lang][n]}</b> ${TEXTS[lang][`x_${x}`]}</li>`).join('');
  draw();
  if (view === 'done') look();
}

const show = (v, m = null) => { view = v; message = m; draw(); };

// ---- the player's files
async function sha256(blob) {
  const hash = await crypto.subtle.digest('SHA-256', await blob.arrayBuffer());
  return [...new Uint8Array(hash)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

async function disc(open) {
  files.iso = null;
  told.iso = ['checking'];
  draw();
  try {
    const found = await open();
    const says = !found ? ['notIso'] : Object.keys(GAME.sha256).some((n) => !found.has(n)) ? ['notGame'] : await (async () => {
      for (const [name, hash] of Object.entries(GAME.sha256)) if (await sha256(found.get(name)) !== hash) return ['edition', name];
      // Only the disc's own files go on: a folder someone played from can also hold saves, a profile or logs.
      const wrong = Object.entries(GAME.disc).filter(([n, size]) => found.get(n)?.size !== size).map(([n]) => n);
      return wrong.length ? ['wrong', wrong.slice(0, 3).join(', ') + (wrong.length > 3 ? '…' : '')] : null;
    })();
    if (!says) files.iso = new Map(Object.keys(GAME.disc).map((n) => [n, found.get(n)]));
    told.iso = says || ['isoOk'];
  } catch (e) {
    told.iso = ['unread', e.message];
  }
  draw();
}

function extracted(list) {
  const root = [...list].map((f) => f.webkitRelativePath).filter((p) => /(^|\/)default\.xex$/i.test(p)).sort((a, b) => a.length - b.length)[0];
  const from = root ? root.length - 'default.xex'.length : 0;
  return new Map([...list].map((f) => [f.webkitRelativePath.slice(from), f]));
}

// An Xbox 360 package (STFS) says what it is: 2 = downloadable content, 1 = a save, which is what the squads file is.
const ids = new Map();  // file -> its package's ID
async function kind(file) {
  const v = new DataView(await file.slice(0, 0x364).arrayBuffer());
  if (v.byteLength < 0x364 || !['CON ', 'LIVE', 'PIRS'].includes(String.fromCharCode(...new Uint8Array(v.buffer, 0, 4)))) return null;
  const type = { 1: 'squad', 2: 'dlc' }[v.getUint32(0x344)], title = v.getUint32(0x360);
  // EA's squads file names no game in its header: its inner file, "Squads0 20100612123506", tells it from other saves.
  if (type === 'squad' ? ![0, 0x454108e4].includes(title) || !/Squads\d \d{14}/.test(await file.slice(0, 1 << 16).text()) : title !== 0x454108e4) return null;
  ids.set(file, [...new Uint8Array(v.buffer, 0x32c, 20)].map((b) => b.toString(16).padStart(2, '0')).join(''));
  return type || null;
}

async function packs(box, list) {
  if (!list.length) return;
  let refused = null;
  const good = box === 'dlc' ? [...files.dlc || []] : [];
  for (const f of list) {
    const k = await kind(f).catch(() => null);
    if (k !== box) refused = [k === 'squad' ? 'isSquad' : k === 'dlc' ? 'isDlc' : 'notPack', f.name];
    else if (box === 'squad') good.splice(0, 1, f);
    else if (!good.some((g) => ids.get(g) === ids.get(f))) good.push(f);
  }
  if (good.length) files[box] = good;
  told[box] = refused || (box === 'squad' ? ['acceptedOne', good[0].name] : ['accepted', good.length]);
  draw();
}

// The names under a box: the known packages, marked once they are in, and whatever else was put in.
function list(box) {
  const here = (have ? have.dlc : []).filter((p) => (p.type === 2 ? 'dlc' : 'squad') === box);
  const mine = (files[box] || []).map((f) => ({ id: ids.get(f), name: f.name }));
  const inside = [...mine, ...(box === 'squad' && mine.length ? [] : here)];
  const known = PACKS[box];
  const rows = [...known.map((p) => ({ name: p.name, what: p[lang], id: p.id, code: p.file, ok: inside.some((i) => i.id === p.id) })),
    ...inside.filter((i, n) => !known.some((p) => p.id === i.id) && inside.findIndex((o) => o.id === i.id) === n)
      .map((i) => ({ name: i.name, what: t(box === 'squad' ? 'ownSquad' : 'untried'), id: i.id, code: box === 'dlc' ? i.id.toUpperCase() : '', ok: true }))];
  $(`l-${box}`).replaceChildren(...rows.map((r) => {
    const li = document.createElement('li');
    li.className = r.ok ? 'in' : '';
    for (const [tag, text] of [['b', r.name], ['span', r.what], ['code', r.code]]) {
      if (!text) continue;
      const e = document.createElement(tag);
      e.textContent = text;
      li.append(e);
    }
    if (r.ok) li.setAttribute('aria-label', `${r.name}: ${t('ready')}`);
    return li;
  }));
}

// dropped anywhere: each file goes to its own box
async function sort(dropped) {
  const by = { squad: [], dlc: [], other: [] };
  for (const f of dropped) by[await kind(f).catch(() => null) || 'other'].push(f);
  for (const box of ['dlc', 'squad']) if (by[box].length) await packs(box, by[box]);
  if (by.other.length && mode === 'new') await disc(() => openXiso(by.other[0]));
}

// ---- handing over and building
const PIECE = 16 << 20;
async function send() {
  const list = (mode === 'up' ? [] : missing()).map((n) => [`game_root/${n}`, files.iso?.get(n)]);
  if (list.some(([, b]) => !b)) { show('pick'); return false; }
  for (const box of ['dlc', 'squad']) for (const f of files[box] || []) list.push([`dlc/${f.name.replace(/[^\w .()[\]-]/g, '_')}`, f]);
  state = { step: 'send', done: 0, total: list.reduce((n, [, b]) => n + b.size, 0) };
  show('work');
  for (const [name, blob] of list) {
    for (let at = 0; at < blob.size; at += PIECE) {
      const part = blob.slice(at, at + PIECE);
      for (let tries = 1; ; tries++) {
        try {
          await ask(`/put?name=${encodeURIComponent(name)}&at=${at}&size=${blob.size}`, { method: 'POST', body: part, headers: { 'Content-Type': 'application/octet-stream' } });
          break;
        } catch (e) {  // the connection dropped: the program takes the same piece again
          if (e.answered || tries === 5) throw e;
          await new Promise((r) => setTimeout(r, 1000 * tries));
        }
      }
      state.done += part.size;
      draw();
    }
  }
  return true;
}

const NEED = 26;  // GB: the tools, the code, the compiled files and the result; the disc's files come on top
async function start() {
  if (asking) return;
  asking = true;
  try {
    if (!HERE && !/Windows/.test(navigator.userAgent)) { show('pick', ['windows']); return; }
    try {
      have = await ask('/have');
    } catch {
      if (HERE) { show('pick', ['lost']); return; }
      show('helper');
      $('bat').click();
      for (have = null; !have;) {
        await pause(1500);
        if (view !== 'helper') return;
        have = await ask('/have').catch(() => null);
      }
    }
    saved.set('jnx-program', '1');
    state = await ask('/state');
    if (!state.job) {
      const need = NEED + (mode === 'up' ? 0 : missing().reduce((n, f) => n + GAME.disc[f], 0) / 2 ** 30);
      if (!have.ready && have.free / 2 ** 30 < need) { show('pick', ['space', Math.ceil(need), have.folder.slice(0, 2)]); return; }
      // an update takes the few files it needs from the card, unless the PC still has them
      const card = mode === 'up' && !have.kept ? (await ask('/cards')).find((c) => c.game) : null;
      if (mode === 'up' && !have.kept && !card) { show('pick', ['noPort']); return; }
      try {
        if (!await send()) return;
      } catch (e) {
        show('work', ['sendFail', e.message]);
        return;
      }
      await post('/start', mode === 'up' ? { update: true, drive: card?.drive } : {});
    }
    show('work');
    await follow();
  } catch (e) {
    show('work', e.answered ? ['failed', e.message] : ['lost']);
  } finally {
    asking = false;
    draw();
  }
}

async function follow() {
  for (let misses = 0; ;) {
    try {
      state = await ask('/state');
      misses = 0;
    } catch {
      if (++misses < 8) { await pause(1000); continue; }
      show('work', ['lost']);
      return;
    }
    if (state.error) { show('work', ['failed', state.error]); return; }
    if (!state.job) {
      have = await ask('/have');
      if (state.finished === 'card') show('play'); else { show('done'); await look(); }
      return;
    }
    draw();
    await pause(1000);
  }
}

async function look() {
  const found = await ask('/cards').catch(() => []);
  // an update alone is of no use on a card without the game
  const fits = found.filter((c) => c.game || !have?.missing.length);
  $('cards').replaceChildren(...fits.map((c) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.className = 'btn big';
    b.textContent = t('cardOf', c.drive, Math.round(c.size / 1e9)) + (c.switch ? `, ${t('cardSwitch')}` : '');
    b.addEventListener('click', async () => {
      try {
        await post('/card', { drive: c.drive });
        state = { step: 'card', done: 0, total: 0 };
        show('work');
        await follow();
      } catch (e) { show('done', e.answered ? ['failed', e.message] : ['lost']); }
    });
    return b;
  }));
  if (!fits.length) $('cards').textContent = t(found.length ? 'noPort' : 'noCards');
}

// ---- controls
for (const b of all('[data-lang]')) b.addEventListener('click', () => { saved.set('jnx-lang', b.dataset.lang); speak(b.dataset.lang); });
$('iso').addEventListener('change', () => { if ($('iso').files[0]) disc(() => openXiso($('iso').files[0])); });
$('folder').addEventListener('change', () => { if ($('folder').files.length) disc(async () => extracted($('folder').files)); });
for (const box of ['dlc', 'squad']) $(box).addEventListener('change', () => packs(box, [...$(box).files]));
for (const m of all('label.man')) m.addEventListener('click', (e) => { if (view !== 'pick' || (mode === 'up' && m.dataset.man === 'iso')) e.preventDefault(); });
for (const b of all('[data-mode]')) b.addEventListener('click', () => { mode = b.dataset.mode; saved.set('jnx-mode', mode); message = null; draw(); });
addEventListener('dragover', (e) => { e.preventDefault(); document.body.classList.toggle('over', view === 'pick'); });
addEventListener('dragleave', (e) => { if (!e.relatedTarget) document.body.classList.remove('over'); });
addEventListener('drop', (e) => {
  e.preventDefault();
  document.body.classList.remove('over');
  if (view === 'pick') sort([...e.dataTransfer.files]);
});
$('go').addEventListener('click', start);
$('again').addEventListener('click', () => {
  if (state?.step === 'card') { show('done'); look(); } else start();
});
$('back').addEventListener('click', () => show('pick'));
$('look').addEventListener('click', look);
$('change').addEventListener('click', () => show('pick'));
$('more').addEventListener('click', () => { show('done'); look(); });

speak(lang);
// The program may already be at work, or hold the disc's files from another day. From the public page it is only asked
// when it was used before: the browser has the visitor's permission then.
if (HERE || saved.get('jnx-program')) {
  try {
    have = await ask('/have');
    state = await ask('/state');
    if (!missing().length) told.iso = ['onPc'];
    for (const p of have.dlc) told[p.type === 2 ? 'dlc' : 'squad'] = ['onPc'];
    if (state.job) { show('work'); await follow(); } else if (have.ready && !state.error) { show('done'); await look(); } else draw();
  } catch { /* it is not open: that is for later */ }
}
