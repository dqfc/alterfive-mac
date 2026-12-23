// The page around the game: loading, keys and mouse, the save folder in localStorage, file dialogs. The game is in web.c.
'use strict';
const $ = i => document.getElementById(i), canvas = $('canvas'), BUILD = '848d8ff63a27';
const msg = t => { $('msg').textContent = t; };
let M, running = false, over = false, audio;

/* ---- messages over the game */
function box(title, text, buttons = [['OK']]) {
  $('bt').textContent = title; $('bx').textContent = text; $('bb').replaceChildren(...buttons.map(([t, f], i) => {
    const b = document.createElement('button'); b.textContent = t; if (i) b.className = 'b';
    b.onclick = () => { $('box').hidden = true; canvas.focus(); f && f(); }; return b;
  }));
  $('box').hidden = false; $('bb').firstChild.focus();
}
let noteT; function note(...c) { $('note').replaceChildren(...c); $('note').hidden = false; clearTimeout(noteT); noteT = setTimeout(() => { $('note').hidden = true; }, 9000); }
function dead(t) { if (over) return; over = true; if (running) flush(true); $('start').hidden = true; box('The game stopped', t + '\n\nYour last save is kept.', [['Start again', () => location.reload()]]); }

/* ---- the save folder: files in localStorage, packed by the game's own zlib, 15 bits to a character (5 million characters fit) */
const PRE = 'af:', seen = new Map(); let fullSaid = false;
const skip = n => /(^|\/)(log\.txt|crash\.txt)$|\.tmp$|^backup-/.test(n);
function toText(b) { let o = '', v = 0, n = 0, a = []; for (let i = 0; i < b.length; i++) { v = v << 8 | b[i]; n += 8; if (n >= 15) { n -= 15; a.push((v >> n & 32767) + 32); v &= (1 << n) - 1; if (a.length > 8000) { o += String.fromCharCode(...a); a = []; } } } if (n) a.push((v << 15 - n & 32767) + 32); return o + String.fromCharCode(...a); }
function toBytes(s, at, len) { const b = new Uint8Array(len); let v = 0, n = 0, k = 0; for (let i = at; i < s.length && k < len; i++) { v = v << 15 | s.charCodeAt(i) - 32; n += 15; while (n >= 8 && k < len) { n -= 8; b[k++] = v >> n & 255; } v &= (1 << n) - 1; } if (k < len) throw Error('cut short'); return b; }
function put(b) { const p = M._malloc(b.length || 1); M.HEAPU8.set(b, p); return p; }
function take(p) { const n = M.HEAPU32[p >> 2], b = M.HEAPU8.slice(p + 4, p + 4 + n); M._free(p); return b; }
function store(name, data) {
  const p = put(data), z = M._web_pack(p, data.length); M._free(p); if (!z) throw Error('pack'); const b = take(z);
  localStorage.setItem(PRE + name, '1,' + data.length + ',' + b.length + ',' + toText(b));
}
function load(name) {
  const s = localStorage.getItem(PRE + name), m = /^1,(\d+),(\d+),/.exec(s); if (!m) throw Error('unknown form');
  const b = toBytes(s, m[0].length, +m[2]), p = put(b), u = M._web_unpack(p, b.length, +m[1]); M._free(p); if (!u) throw Error('damaged'); return take(u);
}
function walk(dir, pre, out) { for (const n of M.FS.readdir(dir)) { if (n === '.' || n === '..') continue; const p = dir + '/' + n, s = M.FS.stat(p); if (M.FS.isDir(s.mode)) walk(p, pre + n + '/', out); else out.push([pre + n, p, s]); } return out; }
/* a file is stored once it has not changed for a round (it may be half written), or at once when the game says it is done */
function flush(now) {
  if (!M || !running) return; const have = new Set();
  for (const [n, p, s] of walk('/save', '', [])) {
    if (skip(n)) continue; have.add(n); const k = +s.mtime + ':' + s.size, e = seen.get(n) || {}; seen.set(n, e);
    if (e.stored === k) continue; if (!now && e.last !== k) { e.last = k; continue; }
    try { store(n, M.FS.readFile(p)); e.stored = e.last = k; }
    catch (x) { console.error('save', n, x); if (!fullSaid) { fullSaid = true; box('Saving failed', 'The browser has no room left for ' + n + ' (' + (x.name || x) + '). Use Export in the game\'s options to keep a copy of your save as a file.'); } }
  }
  for (const n of [...seen.keys()]) if (!have.has(n)) { seen.delete(n); localStorage.removeItem(PRE + n); }
}
function restore() {
  M.FS.mkdirTree('/save'); M.FS.mkdirTree('/out'); M.FS.mkdirTree('/in'); const bad = [];
  for (const k of Object.keys(localStorage)) if (k.startsWith(PRE)) {
    const n = k.slice(PRE.length), p = '/save/' + n;
    try { const d = load(n); M.FS.mkdirTree(p.slice(0, p.lastIndexOf('/'))); M.FS.writeFile(p, d); const s = M.FS.stat(p); seen.set(n, { stored: +s.mtime + ':' + s.size }); }
    catch (x) { console.error(n, x); bad.push(n); localStorage.setItem('af-damaged:' + n, localStorage.getItem(k)); }
  }
  return bad;
}
/* what the game writes to /out (exports, F12 pictures) becomes a download */
const outs = new Map();
function downloads() {
  for (const [n, p, s] of walk('/out', '', [])) {
    if (/\.tmp$/.test(n)) continue; const k = +s.mtime + ':' + s.size; if (!s.size || outs.get(p) !== k) { outs.set(p, k); continue; }
    outs.delete(p); const a = document.createElement('a'); a.href = URL.createObjectURL(new Blob([M.FS.readFile(p)])); a.download = n.split('/').pop(); a.click(); setTimeout(() => URL.revokeObjectURL(a.href), 60000); M.FS.unlink(p);
  }
}

/* ---- settings: config.ini, which the game reads when it starts */
const INI = '/save/config.ini';
const iniText = p => new TextDecoder().decode(M.FS.readFile(p));
function iniRead(t) { const o = {}; let sec = ''; for (const l of t.split(/\r?\n/)) { const s = /^\s*\[(.*?)\]/.exec(l), m = /^\s*(\w+)\s*=\s*(-?\d+)/.exec(l); if (s) sec = s[1]; else if (m && sec === 'video') o[m[1]] = +m[2]; } return o; }
/* changes only the values, so notes and unknown lines in the file stay */
function iniWrite(t, v) {
  const left = new Set(Object.keys(v)), out = []; let sec = ''; const rest = () => { if (sec === 'video') { for (const k of left) out.push(k + '=' + v[k]); left.clear(); } };
  for (const l of t.replace(/\s+$/, '').split(/\r?\n/)) { const s = /^\s*\[(.*?)\]/.exec(l), m = /^\s*(\w+)\s*=/.exec(l); if (s) { rest(); sec = s[1]; } if (m && sec === 'video' && m[1] in v) { if (left.delete(m[1])) out.push(m[1] + '=' + v[m[1]]); } else out.push(l); }
  rest(); if (left.size) { out.push('[video]'); sec = 'video'; rest(); } return out.join('\n') + '\n';
}
function pickOption(sel, value, label) { if (![...sel.options].some(o => o.value === value)) sel.add(new Option(label, value)); sel.value = value; }
function cfgFill(o) {
  const f = $('cfg').elements; pickOption(f.fps_limit, String(o.fps_limit ?? 60), (o.fps_limit ?? 60) + ' FPS'); f.show_fps.checked = !!(o.show_fps ?? 1); f.show_cps.checked = !!o.show_cps;
  const own = o.render_width >= 320 && o.render_height >= 200; pickOption(f.render, own ? o.render_width + 'x' + o.render_height : '0', o.render_width + ' x ' + o.render_height);
}
function cfgOpen() { cfgFill(iniRead(iniText(M.FS.analyzePath(INI).exists ? INI : '/app/config.ini'))); $('start').hidden = true; $('cfg').hidden = false; $('cfg').elements.fps_limit.focus(); }
function cfgClose() { $('cfg').hidden = true; $('start').hidden = false; $('set').focus(); }
function cfgSave(e) {
  e.preventDefault(); const f = $('cfg').elements, [w, h] = f.render.value === '0' ? [0, 0] : f.render.value.split('x').map(Number);
  const t = iniWrite(iniText(M.FS.analyzePath(INI).exists ? INI : '/app/config.ini'), { fps_limit: +f.fps_limit.value, show_fps: +f.show_fps.checked, show_cps: +f.show_cps.checked, render_width: w, render_height: h });
  M.FS.writeFile(INI, t); try { store('config.ini', new TextEncoder().encode(t)); } catch (x) { console.error(x); return box('Settings', 'The browser could not keep the settings (' + (x.name || x) + '). They count for this time only.', [['OK', cfgClose]]); } cfgClose();
}

/* ---- the PC version's player: a save exported there. It has the player's ID in it, by which the server knows a linked player, together
   with the name, icons and progress, which the server takes from the game. import.c checks it, and swaps it in when the game starts */
const PEND = '/save/import_pending';
function pcClear() { if (M.FS.analyzePath(PEND).exists) for (const [, p] of walk(PEND, '', [])) M.FS.unlink(p); for (const k of Object.keys(localStorage)) if (k.startsWith(PRE + 'import_pending/')) localStorage.removeItem(k); }
async function pcTake(file) {
  pcClear(); M.FS.writeFile('/in/pc.afsave', new Uint8Array(await file.arrayBuffer())); let bad; try { bad = M.ccall('web_import', 'string', ['string'], ['/in/pc.afsave']); } finally { M.FS.unlink('/in/pc.afsave'); }
  if (bad) { pcClear(); throw bad; } const t = new TextDecoder().decode(M.FS.readFile(PEND + '/CCGameManager.dat')), v = k => (RegExp('<k(?:ey)?>' + k + '</k(?:ey)?>\\s*<s(?:tring)?>([^<]*)<').exec(t) || [])[1];
  if (!v('playerUDID')) { pcClear(); throw 'This save has no player ID in it.'; } return v('playerName') || 'the player in this file';
}
function pcKeep() { const f = walk(PEND, 'import_pending/', []).sort((a, b) => a[0].endsWith('/ready') - b[0].endsWith('/ready')); try { for (const [n, p] of f) store(n, M.FS.readFile(p)); } catch (x) { pcClear(); throw x; } }
function pcPick() {
  const f = document.createElement('input'); f.type = 'file'; f.accept = '.afsave,.zip';
  f.onchange = async () => {
    let name; try { name = await pcTake(f.files[0]); } catch (x) { console.error(x); return box('Use my PC player', typeof x === 'string' ? x : 'The file could not be read.', [['Choose again', pcPick], ['Cancel']]); }
    box('Use my PC player', 'Play here as ' + name + '?\n\nThis replaces the progress, name, icons and levels saved in this browser. It cannot be undone.', [['Replace', () => {
      try { pcKeep(); } catch (x) { console.error(x); return box('Use my PC player', 'The browser could not keep the file (' + (x.name || x) + '). Nothing was changed.'); } location.reload();
    }], ['Cancel', pcClear]]);
  };
  box('Use my PC player', 'In the PC version, open the options and choose Export. Bring the .afsave file it makes to this device and choose it here.\n\nYou will be the same player online, with your name, icons, progress and levels.\n\nKeep the file to yourself: whoever has it can play as you.', [['Choose file', () => { f.click(); }], ['Cancel']]);
}

/* ---- what the game asks for */
const hooks = {
  afFullscreen() { if (document.fullscreenElement) document.exitFullscreen(); else full(); },
  afOpen(u) { const w = window.open(u, '_blank'); if (w) { try { w.opener = null; } catch { } return; } const a = document.createElement('a'); a.href = u; a.target = '_blank'; a.rel = 'noopener'; a.textContent = u.split('#')[0]; note('Open: ', a); },
  afBox(t, s) { if (/crash/.test(t)) dead(s); else box(t, s); },
  afQuit(reload) { over = true; flush(true); if (reload) location.reload(); else box('AlterFive GDPS', 'Your game is saved. You can close this tab.', [['Play again', () => location.reload()]]); },
  afPick(title, ext, buf, flag) {
    const done = (ok, name) => { if (ok) M.stringToUTF8(name, buf, 300); Atomics.store(M.HEAP32, flag >> 2, ok ? 1 : 2); };
    const f = document.createElement('input'); f.type = 'file'; f.accept = ext === 'afsave' ? '.afsave,.zip' : '.' + ext; let on = true;
    const end = (ok, n) => { if (on) { on = false; $('box').hidden = true; canvas.focus(); done(ok, n); } };
    f.onchange = async () => { const x = f.files[0]; if (!x) return end(false); try { const p = '/in/' + x.name.replace(/[^\w. -]/g, '_').slice(-100); M.FS.writeFile(p, new Uint8Array(await x.arrayBuffer())); end(true, p); } catch (e) { console.error(e); end(false); } };
    box(title, 'Choose a .' + ext + ' file.', [['Cancel', () => end(false)]]);
    const b = document.createElement('button'); b.textContent = 'Choose file'; b.onclick = () => f.click(); $('bb').prepend(b); $('bb').lastChild.className = 'b'; b.focus();
  },
  afAudio(at, size) {
    if (!audio) return false;
    let out = audio.destination; if (self.AF_MUTE) { out = audio.createGain(); out.gain.value = 0; out.connect(audio.destination); }   // test runs
    audio.audioWorklet.addModule('audio.js?' + BUILD).then(() => { new AudioWorkletNode(audio, 'af', { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { mem: M.HEAPU8.buffer, at, size } }).connect(out); audio.resume(); }).catch(e => console.error('sound', e));
    return true;
  },
};

/* ---- keys, mouse, touch: the messages Windows would send */
const WM = { down: 0x100, up: 0x101, char: 0x102, sysdown: 0x104, move: 0x200, ldown: 0x201, lup: 0x202, wheel: 0x20a, active: 6 };
const post = (m, w, l) => { if (running && !over) M._web_msg(m, w, l | 0); };
const VK = { Backspace: 8, Tab: 9, Enter: 13, NumpadEnter: 13, ShiftLeft: 16, ShiftRight: 16, ControlLeft: 17, ControlRight: 17, AltLeft: 18, AltRight: 18, Escape: 27, Space: 32, ArrowLeft: 37, ArrowUp: 38, ArrowRight: 39, ArrowDown: 40, Delete: 46, F3: 114, F5: 116, F11: 122, F12: 123 };
function vkey(e) {
  if (VK[e.code]) return VK[e.code]; const d = /^Digit(\d)$/.exec(e.code); if (d) return 48 + +d[1];
  const c = e.key.length === 1 ? e.key.toUpperCase() : ''; if (/^[A-Z]$/.test(c)) return c.charCodeAt(0); if (c === ';' || c === ':') return 186;
  const k = /^Key([A-Z])$/.exec(e.code); return k ? k[1].charCodeAt(0) : /^\d$/.test(c) ? c.charCodeAt(0) : 0;
}
const held = new Map();
function keys() {
  addEventListener('keydown', e => {
    if (over || !$('box').hidden) return; const v = vkey(e), ctrl = e.ctrlKey || e.metaKey;
    if (ctrl && (/^[rwtnlRWTNL]$/.test(e.key) || (e.shiftKey && /^[ij]$/i.test(e.key)))) return;   // the browser's own
    if (v !== 122 && !e.metaKey) e.preventDefault(); else return;
    if (v) { held.set(e.code, v); post(e.altKey && !ctrl && v !== 18 ? WM.sysdown : WM.down, v, e.repeat ? 1 << 30 : 0); }
    if (ctrl) return; const c = e.key === 'Backspace' ? 8 : e.key === 'Enter' ? 13 : e.key.length === 1 ? e.key.charCodeAt(0) : 0;
    if (c === 8 || c === 13 || (c >= 32 && c < 127)) post(WM.char, c, 0);
  });
  addEventListener('keyup', e => { const v = held.get(e.code); if (v) { held.delete(e.code); post(WM.up, v, 0xC0000000); } });
  const at = e => { const r = canvas.getBoundingClientRect(), k = devicePixelRatio, f = v => Math.max(-32000, Math.min(32000, Math.floor(v * k))) & 0xffff; return f(e.clientX - r.left) | f(e.clientY - r.top) << 16; };
  let finger = null;
  canvas.addEventListener('pointerdown', e => { if (e.button || finger !== null) return; e.preventDefault(); canvas.focus(); finger = e.pointerId; try { canvas.setPointerCapture(finger); } catch { } post(WM.ldown, 0, at(e)); audio && audio.state !== 'running' && audio.resume(); });
  canvas.addEventListener('pointermove', e => { if (e.pointerId === finger) post(WM.move, 0, at(e)); });
  for (const t of ['pointerup', 'pointercancel']) canvas.addEventListener(t, e => { if (e.pointerId === finger) { finger = null; post(WM.lup, 0, at(e)); } });
  canvas.addEventListener('contextmenu', e => e.preventDefault());
  canvas.addEventListener('wheel', e => { e.preventDefault(); const d = Math.round(-e.deltaY * (e.deltaMode ? 40 : 1.2)); if (d) post(WM.wheel, (Math.max(-3000, Math.min(3000, d)) & 0xffff) << 16 | (e.ctrlKey ? 8 : 0), at(e)); }, { passive: false });
  addEventListener('blur', () => { held.clear(); post(WM.active, 0, 0); }); addEventListener('focus', () => post(WM.active, 1, 0));
}
function size() { if (M) M._web_size(Math.round(canvas.clientWidth * devicePixelRatio), Math.round(canvas.clientHeight * devicePixelRatio), Math.round(screen.height * devicePixelRatio)); }
/* full screen, with Esc kept for the game where the browser allows it (hold it to leave) */
async function full() { try { await document.documentElement.requestFullscreen({ navigationUI: 'hide' }); if (navigator.keyboard && navigator.keyboard.lock) await navigator.keyboard.lock(['Escape']); } catch (e) { console.warn('full screen', e); } }

/* ---- hidden or closed: the game pauses and writes its save, which then goes to localStorage */
function hide(h) { if (!running || over) return; M._web_hidden(h ? 1 : 0); if (h) { const t = setInterval(() => { if (M._web_done()) { clearInterval(t); flush(true); } }, 50); if (audio) setTimeout(() => document.hidden && audio.suspend(), 300); } else if (audio) audio.resume(); }
function closing() { if (!running || over) return; if (!document.hidden) M._web_hidden(1); for (const t = performance.now(); !M._web_done() && performance.now() - t < 2500;) M._web_pump(); flush(true); }

/* ---- start */
async function get(u, step) {
  const r = await fetch(u); if (!r.ok) throw Error(u + ': ' + r.status); const n = +r.headers.get('Content-Length') || 0, rd = r.body.getReader(), a = []; let k = 0;
  for (; ;) { const { done, value } = await rd.read(); if (done) break; a.push(value); k += value.length; step(k, n); }
  const b = new Uint8Array(k); k = 0; for (const x of a) { b.set(x, k); k += x.length; } return b;
}
async function start() {
  if (!crossOriginIsolated) {
    if (!isSecureContext || !('serviceWorker' in navigator)) throw Error('This browser does not allow the game\'s threads here (a private window, or not https).');
    await navigator.serviceWorker.register('sw.js'); await navigator.serviceWorker.ready;
    const n = +sessionStorage.getItem('af-tries') || 0; if (n > 2) throw Error('The browser refused the headers the game\'s threads need.');
    sessionStorage.setItem('af-tries', n + 1); location.reload(); return new Promise(() => { });
  }
  sessionStorage.removeItem('af-tries'); if ('serviceWorker' in navigator) navigator.serviceWorker.register('sw.js').catch(() => { });
  if (navigator.locks && !await new Promise(ok => navigator.locks.request('alterfive', { ifAvailable: true }, l => { ok(!!l); return l && new Promise(() => { }); }))) throw Error('The game is already open in another tab.');
  if (navigator.storage && navigator.storage.persist) navigator.storage.persist();
  let a = 0, b = 0; const bar = () => { $('bar').value = a * .5 + b * .5; };
  const pack = get('assets.pack?' + BUILD, (k, n) => { a = Math.min(1, k / (n || 8e6)); bar(); }), wasm = get('game.wasm?' + BUILD, (k, n) => { b = Math.min(1, k / (n || 2e7)); bar(); });
  await new Promise((ok, no) => { const s = document.createElement('script'); s.src = 'game.js?' + BUILD; s.onload = ok; s.onerror = () => no(Error('game.js')); document.head.append(s); });
  const p = await pack, w = await wasm; msg('Starting...');
  M = await AlterFive({ ...hooks, canvas, noInitialRun: true, wasmBinary: w, print: t => console.log(t), printErr: t => console.log(t), onAbort: r => dead(String(r)) });
  M.canvas = canvas; if (self.AF_MUTE) self.AF_M = M;
  const n = new DataView(p.buffer).getUint32(0, true), idx = JSON.parse(new TextDecoder().decode(p.subarray(4, 4 + n))), at = put(p.subarray(4 + n)); M.FS.mkdirTree('/app/data');
  for (const [name, o, l] of idx.files) { if (name.startsWith('app/')) M.FS.writeFile('/' + name, p.subarray(4 + n + o, 4 + n + o + l)); else M.ccall('web_add', null, ['string', 'number', 'number'], [name, at + o, l]); }
  for (const s of idx.music) M.ccall('web_add', null, ['string', 'number', 'number'], [s, 0, 0]);
  if (self.AF_RELAY) M.ccall('web_set_relay', null, ['string'], [new URL(self.AF_RELAY, location.href).href]);
  const bad = restore(); if (bad.length) await new Promise(ok => box('Part of your save could not be read', bad.join(', ') + '. The damaged copy is kept in the browser, and the game starts without it.', [['OK', ok]]));
  $('bar').hidden = true; msg(self.AF_RELAY ? '' : 'Online features are off: no relay is set up.'); $('go').hidden = false; $('full').focus();
}
function play(fs) {
  if (running) return; if (fs) full();
  try { audio = new AudioContext({ sampleRate: 44100, latencyHint: 'interactive' }); } catch (e) { console.warn('sound', e); }
  $('start').hidden = true; canvas.focus(); keys(); size(); new ResizeObserver(size).observe(canvas); running = true; M.callMain([]);
  setInterval(() => { if (!over) { try { flush(false); downloads(); } catch (e) { console.error(e); } } }, 1000);
  document.addEventListener('visibilitychange', () => hide(document.hidden)); addEventListener('pagehide', closing);
}
$('full').onclick = () => play(true); $('play').onclick = () => play(false);
$('set').onclick = cfgOpen; $('cfg').onsubmit = cfgSave; $('cfgcancel').onclick = cfgClose; $('pc').onclick = pcPick; $('cfgreset').onclick = () => cfgFill(iniRead(iniText('/app/config.ini')));
addEventListener('error', e => { if (running && /RuntimeError|unreachable|out of bounds|call stack/i.test(e.message || '')) dead(e.message); });
start().catch(e => { console.error(e); $('bar').hidden = true; msg('The game could not start.\n' + (e.message || e)); });
