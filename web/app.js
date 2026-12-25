import { openXiso } from './xiso.js';

// The supported edition: its hashes and the disc's files, as in installer/game.json.
const GAME = await (await fetch('game.json')).json();
const $ = (id) => document.getElementById(id);
const canWrite = 'showDirectoryPicker' in window;
let files = null;  // path -> Blob, once checked
let card = null;   // the card's root folder
let busy = false;

function say(id, text, kind = '') {
  $(id).textContent = text;
  $(id).className = `result ${kind}`;
}

function buttons() {
  $('card').disabled = busy;
  $('data').disabled = busy || !files || !card;
  $('built').disabled = busy || !card;
  $('iso').disabled = $('folder').disabled = busy;
}

async function sha256(blob) {
  const hash = await crypto.subtle.digest('SHA-256', await blob.arrayBuffer());
  return [...new Uint8Array(hash)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

async function check(open) {
  files = null;
  buttons();
  say('check', 'Checking…');
  try {
    const found = await open();
    if (!found) throw new Error('This file is not an Xbox 360 disc image.');
    if (Object.keys(GAME.sha256).some((n) => !found.has(n))) throw new Error('This is not 2010 FIFA World Cup South Africa: default.xex or fifadllzf.xex is missing.');
    for (const [name, hash] of Object.entries(GAME.sha256)) {
      if (await sha256(found.get(name)) !== hash) throw new Error(`${name} is from another edition, or damaged. The port only works with Title ID 454108E4 version 0.0.0.1, with English and French.`);
    }
    // Only the disc's own files go on: a folder someone played from can also hold saves, a profile or logs.
    const wrong = Object.entries(GAME.disc).filter(([n, size]) => found.get(n)?.size !== size).map(([n]) => n);
    if (wrong.length) throw new Error(`This copy is incomplete or changed: ${wrong.slice(0, 3).join(', ')}${wrong.length > 3 ? ` and ${wrong.length - 3} more` : ''}.`);
    files = new Map(Object.keys(GAME.disc).map((n) => [n, found.get(n)]));
    say('check', 'This is the supported edition. Go on with step 2.', 'ok');
  } catch (e) {
    say('check', e.message, 'bad');
  }
  buttons();
}

async function walk(dir, path = '', out = new Map()) {
  for await (const entry of dir.values()) {
    if (entry.kind === 'directory') await walk(entry, `${path}${entry.name}/`, out);
    else out.set(path + entry.name, await entry.getFile());
  }
  return out;
}

async function place(root, path) {
  const parts = path.split('/');
  const name = parts.pop();
  let dir = root;
  for (const p of parts) dir = await dir.getDirectoryHandle(p, { create: true });
  return { dir, name };
}

async function copy(root, list) {
  let total = 0, done = 0;
  const todo = [];
  for (const [path, blob, replace] of list) {
    const { dir, name } = await place(root, path);
    let same = false;
    if (!replace) {
      try { same = (await (await dir.getFileHandle(name)).getFile()).size === blob.size; } catch { /* not there yet */ }
    }
    if (!same) { todo.push([dir, name, blob]); total += blob.size; }
  }
  $('bar').hidden = false;
  $('bar').value = 0;
  for (const [dir, name, blob] of todo) {
    // written to a temporary file and moved into place on close, so a stopped copy never leaves half a file
    const out = await (await dir.getFileHandle(name, { create: true })).createWritable();
    try {
      for (let at = 0; at < blob.size; at += 8 << 20) {
        const part = blob.slice(at, at + (8 << 20));
        await out.write(part);
        done += part.size;
        $('bar').value = total ? done / total : 1;
        say('copy', `Copying ${name}: ${(done / 1e9).toFixed(1)} of ${(total / 1e9).toFixed(1)} GB`);
      }
      await out.close();
    } catch (e) {
      await out.abort().catch(() => {});
      throw e;
    }
  }
}

async function task(run) {
  if (busy) return;
  busy = true;
  buttons();
  try {
    await run();
  } catch (e) {
    if (e.name !== 'AbortError') {
      say('copy', e.name === 'QuotaExceededError' ? 'The card is full. Free some space and start again: finished files are kept.'
        : `The copy stopped (${e.message}). Start again to go on: finished files are kept.`, 'bad');
    }
  }
  $('bar').hidden = true;
  busy = false;
  buttons();
}

$('iso').addEventListener('change', () => {
  const file = $('iso').files[0];
  if (file) check(() => openXiso(file));
});
if (canWrite) {
  $('sd-yes').hidden = false;
  $('folder').hidden = false;
  $('folder').addEventListener('click', async () => {
    let dir;
    try { dir = await window.showDirectoryPicker({ id: 'game' }); } catch { return; }
    check(() => walk(dir));
  });
  $('card').addEventListener('click', () => task(async () => {
    card = await window.showDirectoryPicker({ id: 'card', mode: 'readwrite' });
    say('copy', files ? `Card: ${card.name || 'chosen'}.` : `Card: ${card.name || 'chosen'}. Check your copy in step 1 to copy its data.`);
  }));
  $('data').addEventListener('click', () => task(async () => {
    await copy(card, [...files].map(([path, blob]) => [`switch/jabulaninx/game_root/${path}`, blob, false]));
    say('copy', 'The game data is on the card. When your PC finishes, add the files it built.', 'ok');
  }));
  $('built').addEventListener('click', () => task(async () => {
    const built = await findBuilt(await window.showDirectoryPicker({ id: 'output' }));
    if (!built) {
      say('copy', 'jabulaninx.nro and deko3d_shaders.bin are not there. Choose the “output” folder in the builder\'s folder.', 'bad');
      return;
    }
    await copy(card, built.map(([name, blob]) => [`switch/jabulaninx/${name}`, blob, name !== 'jabulaninx.toml']));
    say('copy', 'The port is on the card.', 'ok');
  }));
} else {
  $('sd-no').hidden = false;
}

async function findBuilt(dir) {
  for (const path of [[], ['jabulaninx'], ['switch', 'jabulaninx'], ['output', 'switch', 'jabulaninx']]) {
    try {
      let d = dir;
      for (const p of path) d = await d.getDirectoryHandle(p);
      const get = async (n) => [n, await (await d.getFileHandle(n)).getFile()];
      const out = [await get('jabulaninx.nro'), await get('deko3d_shaders.bin')];
      try { out.push(await get('jabulaninx.toml')); } catch { /* the port writes it on its first start */ }
      return out;
    } catch { /* not in this one */ }
  }
  return null;
}
buttons();
