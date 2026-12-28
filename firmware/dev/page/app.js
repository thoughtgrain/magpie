// Glint's page. measure.js does the measuring, numbers.js finds the numbers in a file, worker.js plays
// MAGPIE's sounds, and glint.py, on the same computer, has the files, the builds and the way to the unit.
{
const $ = (id) => document.getElementById(id);
const soft = Names.shown;  // names without all the capitals
// raw is for words that have to be shown as they are: code, and the names of your own files
const el = (tag, {raw, ...set} = {}, ...inside) => { if (!raw) for (const k of ['textContent', 'ariaLabel', 'title', 'label', 'placeholder']) if (typeof set[k] === 'string') set[k] = soft(set[k]); const e = Object.assign(document.createElement(tag), set); e.append(...inside); return e; };
const M = Measure, N = Numbers, P = Presets;
const KEY = document.querySelector('meta[name=key]').content;

/* ------------------------------------------------------------ asking Glint */

async function ask(path, {method = 'GET', body} = {}) {
  let r;
  try { r = await fetch('/api/' + path, {method, headers: {'X-Key': KEY}, body: body === undefined || body instanceof Uint8Array || body instanceof Blob ? body : JSON.stringify(body)}); }
  catch { throw new Error('Glint has stopped. Start it again with make glint, and reload this page.'); }
  if (r.headers.get('Content-Type') === 'application/octet-stream') return r.arrayBuffer();
  if (r.headers.get('Content-Type') !== 'application/json') throw new Error(await r.text());
  const got = await r.json();
  if (got.trouble) throw new Error(got.trouble);
  return got;
}
const post = (path, body = {}) => ask(path, {method: 'POST', body});
const settled = (f, ms) => { let t; return (...a) => { clearTimeout(t); t = setTimeout(() => f(...a), ms); }; };

/* ------------------------------------------------------------ the panel */

const B = {SAMPLE: 0, SEQ: 1, PADFX: 2, KNOBFX: 3, SHIFT: 4, PADBANK: 5, ERASE: 6, NOTEREPEAT: 7, B1: 8, B2: 9, B3: 10, CHOP: 11, MUTE: 12, LOOP: 13, LEVELS: 14, SELECT: 15, TAP: 16, PUSH: 17, MINUS: 18, PLUS: 19, SREC: 20, QREC: 21, STOP: 22, PLAY: 23};
const KEYS = [['Shift', B.SHIFT], ['Erase', B.ERASE], ['Pad bank', B.PADBANK], ['Note repeat', B.NOTEREPEAT], ['Sample', B.SAMPLE], ['Seq', B.SEQ], ['Pad FX', B.PADFX], ['Knob FX', B.KNOBFX],
  ['Chop', B.CHOP], ['Mute', B.MUTE], ['Loop', B.LOOP], ['16 levels', B.LEVELS], ['Sample select', B.SELECT], ['Tap tempo', B.TAP], ['Sample rec', B.SREC, 'red'], ['Seq rec', B.QREC, 'red'],
  ['−', B.MINUS], ['+', B.PLUS], ['Stop', B.STOP], ['Play', B.PLAY]];
const PADKEYS = 'zxcvasdfqwer1234';
let showing = 'unit', linked = false, here = null;

function send(type, which, value) {
  if (showing === 'here') { here?.x.magpie_event(type, which, value, performance.now()); return; }
  if (linked) toUnit('e', new Uint8Array([type, which, value & 255, value >> 8 & 255]));
}
let line = Promise.resolve();  // one after another, or a press could overtake the one before it
function toUnit(what, body) {
  const b = new Uint8Array(5 + body.length);
  b[0] = what.charCodeAt(0);
  new DataView(b.buffer).setUint32(1, body.length, true);
  b.set(body, 5);
  return (line = line.then(() => ask('unit', {method: 'POST', body: b})).catch((e) => { $('about').textContent = e.message; }));
}
// Press and let go. A right-click holds it down until the next press, for things like SHIFT and a pad.
function pressable(b, down, up) {
  let held = false, on = false;
  const press = () => { if (!on) { on = true; down(); } }, let_go = () => { if (on && !held) { on = false; up(); } };
  b.addEventListener('pointerdown', (e) => { if (e.button) return; b.setPointerCapture(e.pointerId); if (held) { held = false; b.classList.remove('held'); return; } press(); });
  for (const w of ['pointerup', 'pointercancel']) b.addEventListener(w, let_go);
  b.addEventListener('contextmenu', (e) => { e.preventDefault(); held = !held; b.classList.toggle('held', held); held ? press() : let_go(); });
  b.addEventListener('keydown', (e) => { if ((e.key === 'Enter' || e.key === ' ') && !e.repeat) { e.preventDefault(); press(); } });
  b.addEventListener('keyup', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); let_go(); } });
  b.addEventListener('blur', let_go);
}
const button = ([name, id, cls = '']) => { const b = el('button', {type: 'button', textContent: name, className: cls}); b.dataset.b = id; pressable(b, () => send(3, id, 0), () => send(4, id, 0)); return b; };
$('softs').append(...[['B1', B.B1], ['B2', B.B2], ['B3', B.B3]].map(button));
$('keys').append(...KEYS.map(button));
$('pads').append(...[13, 14, 15, 16, 9, 10, 11, 12, 5, 6, 7, 8, 1, 2, 3, 4].map((p) => { const b = el('button', {type: 'button', textContent: p, ariaLabel: `Pad ${p}`}); b.dataset.p = p; pressable(b, () => send(0, p, 100), () => send(1, p, 0)); return b; }));
// K1 to K3 and the volume, drawn like the dials for the sound. These have a bottom and a top, like the real ones.
for (const [name, k, start] of [['K1', 0, 64], ['K2', 1, 64], ['K3', 2, 64], ['Volume', 3, 100]]) {
  const d = el('div', {className: 'dial', tabIndex: 0}), says = el('output', {textContent: start});
  let v = start, from = null;
  d.innerHTML = '<svg viewBox="0 0 56 56" aria-hidden="true"><circle class="cap" cx="28" cy="28" r="22"/><path class="hand" d="M28,9L28,19"/></svg>';
  d.setAttribute('role', 'slider'); d.setAttribute('aria-label', `${name} on the MPC`); d.setAttribute('aria-valuemin', 0); d.setAttribute('aria-valuemax', 127);
  const draw = () => { d.querySelector('.hand').setAttribute('transform', `rotate(${-135 + v / 127 * 270} 28 28)`); says.textContent = v; d.setAttribute('aria-valuenow', v); };
  const to = (n) => { n = Math.max(0, Math.min(127, Math.round(n))); if (n === v) return; v = n; draw(); send(5, k, v); };
  d.addEventListener('pointerdown', (e) => { if (e.button) return; e.preventDefault(); d.focus({preventScroll: true}); d.setPointerCapture(e.pointerId); from = {x: e.clientX, y: e.clientY, v}; });
  d.addEventListener('pointermove', (e) => { if (from) to(from.v + (e.clientX - from.x - (e.clientY - from.y)) * (e.shiftKey ? 0.2 : 0.8)); });
  for (const w of ['pointerup', 'pointercancel']) d.addEventListener(w, () => { from = null; });
  d.addEventListener('keydown', (e) => { const by = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 12, PageDown: -12, Home: -127, End: 127}[e.key]; if (by) { e.preventDefault(); to(v + by); } });
  draw();
  $('turns').append(el('div', {className: 'one'}, d, says, el('span', {className: 'say', textContent: name})));
}
{
  const fader = el('input', {type: 'range', min: 0, max: 127, value: 64, id: 'fader'});
  fader.addEventListener('input', () => send(5, 4, +fader.value));
  const turn = (n) => () => send(6, 0, n), step = (text, label, go) => el('button', {type: 'button', textContent: text, ariaLabel: label, onclick: go});
  const wheel = el('div', {className: 'wheel'}, step('‹', 'Encoder, back one', turn(-1)), step('Push', 'Encoder, push', () => { send(3, B.PUSH, 0); send(4, B.PUSH, 0); }), step('›', 'Encoder, on one', turn(1)));
  wheel.setAttribute('role', 'group'); wheel.setAttribute('aria-label', 'Encoder');
  $('slides').append(el('span', {textContent: 'Encoder'}), wheel, el('label', {htmlFor: 'fader', textContent: 'Fader'}), fader);
  $('screen').addEventListener('wheel', (e) => { e.preventDefault(); send(6, 0, e.deltaY > 0 ? 1 : -1); }, {passive: false});
}
// The keyboard plays the pads, unless you're typing or on a control of your own.
const down = new Set();
addEventListener('keydown', (e) => { if (e.repeat || e.ctrlKey || e.metaKey || e.altKey || e.target.closest('input,textarea,select,button,summary,pre')) return; const p = PADKEYS.indexOf(e.key.toLowerCase()) + 1; if (p) { down.add(p); send(0, p, 100); } });
addEventListener('keyup', (e) => { const p = PADKEYS.indexOf(e.key.toLowerCase()) + 1; if (down.delete(p)) send(1, p, 0); });

const glass = $('screen').getContext('2d', {alpha: false}), picture = glass.createImageData(320, 240);
picture.data.fill(255);
function lights(L) {
  document.querySelectorAll('[data-b]').forEach((b) => { b.dataset.l = L[+b.dataset.b]; });
  document.querySelectorAll('[data-p]').forEach((b) => {
    const o = 32 + (+b.dataset.p - 1) * 3, [r, g, bl] = [L[o], L[o + 1], L[o + 2]];
    b.style.background = r + g + bl > 8 ? `rgb(${r},${g},${bl})` : '';
    b.style.color = r * .3 + g * .59 + bl * .11 > 120 ? '#000' : '';
  });
}
function show(which) {
  showing = which;
  document.querySelectorAll('[data-show]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.show === which));
  if (which === 'here') start_here(); else if (linked) post('unit/again').catch(() => {});
  picture.data.fill(0); for (let i = 3; i < picture.data.length; i += 4) picture.data[i] = 255;
  glass.putImageData(picture, 0, 0);
  look();
}
function look() {
  $('dark').hidden = showing === 'here' || linked;
  $('stats').hidden = showing === 'here' || !linked;
  $('unitnote').textContent = showing === 'here' ? 'Your last build, running in the page, with sound. Changed numbers are in it straight away. There’s no SD card.' : linked ? 'Right-click holds a button or pad down. The sound comes out of the MPC.' : '';
  can_send();
}
document.querySelectorAll('[data-show]').forEach((b) => b.addEventListener('click', () => show(b.dataset.show)));

// MAGPIE in the page, the way the browser version runs it.
async function start_here() {
  if (here) { here.audio.resume(); return; }
  const audio = new AudioContext({sampleRate: M.RATE});
  let x = null;
  const {instance} = await WebAssembly.instantiate(await (await fetch('magpie.wasm')).arrayBuffer(), {wasi_snapshot_preview1: magpieWasi(() => x.memory)});
  x = instance.exports; x._initialize(); x.magpie_init();
  here = {x, audio, plain: new Float32Array(x.memory.buffer, x.dev_numbers(), x.dev_number_count()).slice()};
  numbers_here();
  const p = audio.createScriptProcessor(1024, 0, 2);
  p.onaudioprocess = ({outputBuffer: o}) => { const at = x.magpie_audio(1024), a = new Float32Array(x.memory.buffer, at, 2048), l = o.getChannelData(0), r = o.getChannelData(1); for (let i = 0; i < 1024; i++) { l[i] = a[2 * i]; r[i] = a[2 * i + 1]; } };
  p.connect(audio.destination);
  here.keep = p;
  let was = '';
  (function frame() {
    if (showing === 'here') {
      x.magpie_tick(performance.now());
      const at = x.magpie_frame(), px = new Uint32Array(x.memory.buffer, at, 76800), d = picture.data;
      for (let i = 0, j = 0; i < 76800; i++, j += 4) { const v = px[i]; d[j] = v >> 16 & 255; d[j + 1] = v >> 8 & 255; d[j + 2] = v & 255; }
      glass.putImageData(picture, 0, 0);
      const L = new Uint8Array(x.memory.buffer, x.magpie_lights(), 80), now = L.join();
      if (now !== was) lights(L);
      was = now;
    } else { was = ''; audio.suspend(); }
    requestAnimationFrame(frame);
  })();
}

/* ------------------------------------------------------------ what the unit says */

function from_unit(what, body) {
  const v = new DataView(body.buffer, body.byteOffset, body.length), words = () => JSON.parse(new TextDecoder().decode(body));
  if (what === 'c') {
    const {state, about} = words();
    linked = state === 'linked';
    if ($('about').textContent !== about) $('about').textContent = about;
    $('state').textContent = {off: 'Not connected', found: 'MPC connected', linked: 'Running on the MPC'}[state];
    $('dot').dataset.s = state;
    $('join').textContent = state === 'off' ? 'Connect' : 'Disconnect';
    $('join').dataset.on = state === 'off' ? '' : '1';
    $('giveback').hidden = !linked;
    look();
  } else if (what === 's' && showing === 'unit') {
    const [x, y, w, h] = [0, 2, 4, 6].map((o) => v.getUint16(o, true)), d = picture.data;
    let i = 0;
    for (let o = 8; o < body.length; o += 4)
      for (let n = body[o]; n > 0; n--, i++) { const j = ((y + Math.floor(i / w)) * 320 + x + i % w) * 4; d[j] = body[o + 1]; d[j + 1] = body[o + 2]; d[j + 2] = body[o + 3]; }
    if (i === w * h) glass.putImageData(picture, 0, 0);
  } else if (what === 'l' && showing === 'unit') lights(body);
  else if (what === 't') {
    const t = words(), rows = [['Processor', `${t.load}%`], ['DSP listed', `${t.budget}%`], ['Cores', t.cores], ['Clicks', t.held + t.late], ['Track', t.track], ['Sound', t.sound || 'empty']];
    $('stats').replaceChildren(...rows.map(([k, x]) => el('div', {}, el('dt', {textContent: k}), el('dd', {textContent: x}))));
  } else if (what === 'r') { const wrong = new TextDecoder().decode(body); tell(wrong ? 'The MPC wouldn’t take it. ' + in_words(wrong) : 'It’s on the track you’re on. Play the pads.'); }
}
async function listen() {
  for (;;) {
    try {
      const r = await fetch('/api/unit', {headers: {'X-Key': KEY}});
      if (!r.ok) throw new Error(await r.text());
      const from = r.body.getReader();
      let got = new Uint8Array(0);
      for (;;) {
        const {done, value} = await from.read();
        if (done) break;
        const all = new Uint8Array(got.length + value.length); all.set(got); all.set(value, got.length);
        let at = 0;
        while (all.length - at >= 5) {
          const n = new DataView(all.buffer).getUint32(at + 1, true);
          if (all.length - at < 5 + n) break;
          from_unit(String.fromCharCode(all[at]), all.slice(at + 5, at + 5 + n));
          at += 5 + n;
        }
        got = all.slice(at);
      }
    } catch { linked = false; $('about').textContent = 'Glint has stopped. Start it again with make glint, and reload this page.'; look(); }
    await new Promise((f) => setTimeout(f, 1500));
  }
}
$('connect').addEventListener('submit', async (e) => {
  e.preventDefault();
  $('join').disabled = true;
  try { await post($('join').dataset.on ? 'disconnect' : 'connect', {ssh: $('ssh').value}); } catch (err) { $('about').textContent = err.message; }
  $('join').disabled = false;
});
$('giveback').addEventListener('click', () => post('giveback').catch((e) => { $('about').textContent = e.message; }));

/* ------------------------------------------------------------ testing, building, pushing */

// Resolves with whether it worked.
let watching = null;
const watch_job = () => (watching ??= (async () => {
  let at = 0, good = false;
  $('out').textContent = '';
  for (;;) {
    let j;
    try { j = await ask('job/' + at); } catch (e) { $('job').textContent = e.message; break; }
    if (j.text) { const low = $('out').scrollHeight - $('out').scrollTop - $('out').clientHeight < 40; $('out').append(j.text); if (low) $('out').scrollTop = $('out').scrollHeight; }
    at = j.at;
    const now = j.doing ? j.doing + '…' : j.ended;
    if ($('job').textContent !== now) $('job').textContent = now;
    $('stop').hidden = $('busy').hidden = !j.doing;
    document.querySelectorAll('[data-job],#ship').forEach((b) => { b.disabled = !!j.doing; });
    if (!j.doing) { good = !/failed|^Stopped/.test(j.ended); if (/failed/.test(j.ended)) open_log(true); break; }
    await new Promise((f) => setTimeout(f, 400));
  }
  watching = null;
  return good;
})());
function open_log(on) { $('out').hidden = !on; $('showlog').textContent = on ? 'Hide the log' : 'Show the log'; $('showlog').setAttribute('aria-expanded', on); $('out').scrollTop = $('out').scrollHeight; }
$('showlog').addEventListener('click', () => open_log($('out').hidden));
async function job(what) {
  close_pops();
  if (what.includes('push') && $('dot').dataset.s !== 'linked' && $('dot').dataset.s !== 'found') { $('wire').open = true; $('about').textContent = 'Connect to your MPC first.'; $('ssh').focus(); return; }
  try {
    if (what[0] !== 'push' && !await save_all()) return;  // it's the files on disk that are tested and built
    await post('job', {what});
    const good = await watch_job();
    if (good && what.includes('build')) await read_code();
    if (good && what.includes('push')) send_sound();  // the one being worked on, onto the track, ready to play
  } catch (e) { $('job').textContent = e.message; }
}
$('ship').addEventListener('click', () => job([...($('first').checked ? ['test'] : []), 'build', 'push']));
document.querySelectorAll('[data-job]').forEach((b) => b.addEventListener('click', () => job([b.dataset.job])));
$('stop').addEventListener('click', () => post('job/stop').catch(() => {}));
$('unitlog').addEventListener('click', async () => { close_pops(); try { $('out').textContent = (await ask('unit/log')).text; $('job').textContent = 'This is the MPC’s log.'; open_log(true); } catch (e) { $('job').textContent = e.message; } });
const close_pops = (but) => document.querySelectorAll('.pop[open]').forEach((p) => { if (p !== but) p.open = false; });
addEventListener('pointerdown', (e) => close_pops(e.target.closest('.pop')));
addEventListener('keydown', (e) => { if (e.key !== 'Escape') return; const p = document.querySelector('.pop[open]'); if (p) { p.open = false; p.querySelector('summary').focus(); } });

/* ------------------------------------------------------------ the sounds, and their numbers */

// Every sound that's been opened, with what's been changed in it. A file has its text. An engine written in C++ has
// the numbers that aren't what the code says, by which they are.
// The engines share their changes, because some of them share code: ROOM and PLATE are the same room.
const sounds = new Map(), code = {changes: {}, history: []};
let S = null, C = {shape: '', same: true, engines: []};
const tell = (s) => { s = soft(s); if ($('tell').textContent !== s) $('tell').textContent = s; };
const in_words = (s) => { const [n, ...rest] = s.split(' · '), w = (rest.length ? rest.join(', ') : n).toLowerCase(); return (rest.length && +n ? `Line ${n}: ` : '') + w[0].toUpperCase() + w.slice(1) + (/[?.!]$/.test(w) ? '' : '.'); };
const DRUMS = ['Kick', 'Snare', 'Tom', 'Rim', 'Closed hat', 'Open hat', 'Clap', 'Percussion'];

// Its numbers, in the parts they belong to: [{title, about, rows: [{code, about, numbers: [{which, at, text, value, was}]}]}]
function parts(s) {
  if (s.file) {
    const was = N.find(s.saved).flatMap((l) => l.numbers), now = N.find(s.text), same = was.length === now.flatMap((l) => l.numbers).length;
    let which = 0;
    return [{title: '', about: '', rows: now.map((l) => ({code: l.code, about: l.about, numbers: l.numbers.map((n) => { const i = which++; return {which: i, at: n.at - l.from, text: n.text, value: n.value, was: same ? was[i].value : n.value}; })}))}];
  }
  return s.code.sections.map((p) => ({...p, rows: p.rows.map((r) => ({...r, numbers: r.numbers.map((n) => { const v = s.changes[n.i]; return {which: n.i, at: n.at, text: v === undefined ? n.text : N.tidy(v), long: n.long, value: v ?? +n.text, was: +n.text}; })}))}));
}
const numbers = (s) => parts(s).flatMap((p) => p.rows.flatMap((r) => r.numbers.map((n) => ({...n, part: p.title, code: r.code}))));
const moved = (s) => (s.file && !s.loaded ? [] : numbers(s).filter((n) => n.value !== n.was));
const with_names = (s, m) => { const all = new Map(named(s).map((n) => [n.which, n])); return m.map((n) => ({...n, called: caps(full_name(all.get(n.which)))})); };
const dirty = (s) => (s.file ? s.loaded && s.text !== s.saved : moved(s).length > 0);
const as_asked = (s) => ({file: s.id, text: s.file ? s.text : '', changes: s.file ? {} : {...s.changes}, preset: s.picked?.text});

function set_number(s, which, v) {
  v = Math.max(0, v);
  if (s.file) { s.text = N.put(s.text, N.find(s.text).flatMap((l) => l.numbers)[which], v); return; }
  const n = numbers(s).find((q) => q.which === which);
  v = +N.tidy(v);
  if (v === n.was) delete s.changes[which]; else s.changes[which] = v;
}
const snapshot = (s) => { const b = banks.get(s.id); return {text: s.text, changes: {...s.changes}, bank: b && {id: s.id, picked: s.picked, list: b.list.map((p) => [p, p.text])}}; };
const as_words = (w) => JSON.stringify([w.text, w.changes, w.bank?.list.map(([, t]) => t)]);
function keep(s, was) { if (as_words(was) !== as_words(snapshot(s))) s.history.push(was); }
function restore(w) {
  S.text = w.text; S.changes = w.changes;
  const b = w.bank && banks.get(w.bank.id);
  if (!b) return;
  b.list = w.bank.list.map(([p, t]) => { p.text = t; return p; });
  const s = sounds.get(w.bank.id);
  if (s) s.picked = w.bank.picked && b.list.includes(w.bank.picked) ? w.bank.picked : null;
  draw_banks(); draw_preset();
}
function altered({redraw = true} = {}) {
  if (S.picked) refresh_preset();
  if (refused && $('tell').textContent === soft(refused)) { refused = ''; tell(''); }
  if (redraw) draw_code(); else refresh_numbers();
  if (S.file && document.activeElement !== $('text')) $('text').value = S.text;
  draw_changes(); numbers_here(); play();
}
$('undo').addEventListener('click', () => { const w = S.history.pop(); if (w) { restore(w); altered(); } });

const baked = {};  // in the code, and not yet in the page's copy
async function read_code() {
  try {
    const first = !C.engines.length;
    C = await ask('code');
    // numbers saved into the code since the page's copy was built: it has to be told about those
    if (first && C.same) for (const n of C.engines.flatMap((e) => e.sections.flatMap((p) => p.rows.flatMap((r) => r.numbers)))) if (C.built[n.i] !== +n.text) baked[n.i] = +n.text;
    for (const e of C.engines) { const s = sounds.get(e.id); if (s) s.code = e; }
    if (S && !S.file) draw_code();
    if (!C.same) tell('The C++ code has changed since the page’s copy was built. Press Build, then reload the page, or the engines won’t play your numbers.');
  } catch (e) { tell(e.message); }
}
async function save_all() {
  const engines = Object.keys(code.changes).length ? [...sounds.values()].filter((s) => !s.file) : [], files = [...sounds.values()].filter((s) => s.file && dirty(s));
  try {
    for (const [id, b] of banks) if (text_of(b) !== b.saved) for (const p of b.list) if (p.text !== p.was) { const w = P.wrong(p.text, sounds.get(id)?.about_knobs, b.kinds); if (w) throw new Error(`${P.read(p.text).name || 'A preset'} can’t be saved yet. ${w}`); }
    for (const b of banks.values()) {
      const text = text_of(b);
      if (text === b.saved) continue;
      b.stamp = (await ask('presets/' + b.file, {method: 'PUT', body: {text, stamp: b.stamp}})).stamp;
      b.saved = text; b.kept = [...b.list];
      for (const p of b.list) p.was = p.text;
      const s = sounds.get(b.id); if (s) s.history = [];
    }
    for (const s of files) {
      if (!s.text.endsWith('\n')) s.text += '\n';
      s.stamp = (await ask('module/' + s.id, {method: 'PUT', body: {text: s.text, stamp: s.stamp}})).stamp;
      s.saved = s.text; s.history = [];
    }
    if (engines.length) {
      const all = {};
      for (const s of engines) for (const n of moved(s)) all[n.which] = {was: s.code.sections.flatMap((p) => p.rows.flatMap((r) => r.numbers)).find((q) => q.i === n.which).text, to: n.value};
      await ask('code', {method: 'PUT', body: all});
      // the page's own copy still has the old ones until it's built and loaded again, so it goes on being told
      Object.assign(baked, code.changes); code.changes = {}; code.history = [];
      await read_code();
    }
    draw_code(); draw_changes(); draw_banks(); draw_preset(); tell(''); play();
    return true;
  } catch (e) { refused = e.message; tell(refused); return false; }
}
let refused = '';  // why it wouldn't save, until something's changed

// The other MAGPIE, the one with the screen in the page, hears the same numbers.
function numbers_here() {
  if (!here) return;
  const t = new Float32Array(here.x.memory.buffer, here.x.dev_numbers(), here.plain.length);
  t.set(here.plain);
  for (const [i, v] of [...Object.entries(baked), ...Object.entries(code.changes)]) t[i] = v;
}

function draw_changes() {
  const seen = new Set(), all = [...sounds.values()].map((s) => [s, moved(s).filter((n) => s.file || (!seen.has(n.which) && seen.add(n.which)))]).filter(([s, m]) => m.length || (s.file && dirty(s))), kept = [...banks.values()].map((b) => [b, bank_changes(b)]).filter(([, m]) => m.length), count = all.reduce((n, [, m]) => n + Math.max(1, m.length), 0) + kept.reduce((n, [, m]) => n + m.length, 0);
  $('undo').disabled = !S?.history.length;
  const here_n = S ? Math.max(moved(S).length, dirty(S) ? 1 : 0) : 0;
  $('reset').disabled = !here_n; $('keepcode').disabled = !count; $('count').textContent = `${here_n} ${here_n === 1 ? 'change' : 'changes'}`;
  $('changed').hidden = !count;
  if (!count) $('changed').open = false;
  $('howmany').textContent = `${count} ${count === 1 ? 'change' : 'changes'}`;
  document.title = (count ? `(${count}) ` : '') + 'Glint';
  document.querySelectorAll('#sounds button').forEach((b) => { const s = sounds.get(b.dataset.id), n = (s ? Math.max(moved(s).length, dirty(s) ? 1 : 0) : 0) + (banks.has(b.dataset.id) ? bank_changes(banks.get(b.dataset.id)).length : 0); b.querySelector('small').textContent = n ? `${n} changed` : ''; });
  $('changes').replaceChildren(...all.flatMap(([s, m]) => [el('h4', {textContent: s.name}), ...(m.length ? with_names(s, m).map((n) => {
    const b = el('button', {type: 'button', textContent: 'Put back', ariaLabel: `Put ${n.text} back to ${n.was}`});
    b.addEventListener('click', () => { const w = snapshot(s); set_number(s, n.which, n.was); keep(s, w); s === S ? altered() : draw_changes(); });
    return el('div', {className: 'c'}, el('span', {textContent: `${n.called}: ${N.tidy(n.was)} is now ${n.text}`}), b);
  }) : [el('p', {className: 'hint', textContent: 'Its text has changed.'})]),
  (() => { const b = el('button', {type: 'button', textContent: `Put all of ${s.name}’s numbers back`}); b.addEventListener('click', () => { const w = snapshot(s); if (s.file) s.text = s.saved; else for (const n of m) set_number(s, n.which, n.was); keep(s, w); s === S ? altered() : draw_changes(); }); return b; })()]),
  ...kept.flatMap(([b, m]) => [el('h4', {textContent: `${title_of(b.id)} presets`}), ...m.map(({name, words, back}) => { const q = el('button', {type: 'button', textContent: 'Put back', ariaLabel: `Put ${name} back`}); q.addEventListener('click', () => { back(); }); return el('div', {className: 'c'}, el('span', {textContent: `${name}: ${words}`}), q); })]),
  el('p', {className: 'hint', textContent: 'Build and push writes these into the code. git can take them out again.'}));
}
addEventListener('beforeunload', (e) => { if ([...sounds.values()].some(dirty) || [...banks.values()].some((b) => text_of(b) !== b.saved)) e.preventDefault(); });

/* -------- the code, with every number something to drag */

const weights = new Map();
let chosen = null, dragging = false, view = 'dials', given = {};
const plain_code = (c) => c.replace(/\s*(\/\/|#).*$/, '');
const key_of = (s, n) => `${s.file ? s.id : 'engine'}|${n.part}|${plain_code(n.code).replace(/(?<![\w.])\d*\.?\d+f?/g, '#').replace(/\s+/g, ' ')}|${n.nth}`;
// Every number with a name: [what it's for, what it does there]
function named(s) {
  const out = [];
  for (const p of parts(s)) for (const r of p.rows) r.numbers.forEach((n, nth) => {
    const code = plain_code(r.code), long = n.long ?? n.text.length, one = {...n, nth, part: p.title, about: r.about || (/(?:\/\/|#)\s*(.*)$/.exec(r.code)?.[1] ?? ''), code: r.code, row: r, section: p, long};
    [one.what, one.how] = Names.name(code, n.at, long);
    one.dull = Names.dull(code, n.at, long, n.was);
    one.key = key_of(s, one);
    one.given = given[one.key];
    out.push(one);
  });
  return out;
}
const full_name = (n) => n.given ?? [n.what, n.how].filter(Boolean).join(', ');
const caps = (w) => w && w[0].toUpperCase() + w.slice(1);

/* the dials */
const TURN = 135, WIDEST = 4;  // all the way round is four times as much, or a quarter
const turned = (v, was) => (was ? Math.max(-1, Math.min(1, Math.log(Math.max(v, 1e-9) / was) / Math.log(WIDEST))) : Math.min(1, v) * 2 - 1);
const unturned = (a, was) => (was ? was * WIDEST ** a : (a + 1) / 2);
const spot = (deg, far) => { const q = (deg - 90) * Math.PI / 180; return `${(28 + far * Math.cos(q)).toFixed(2)},${(28 + far * Math.sin(q)).toFixed(2)}`; };
const wedge = (a) => (Math.abs(a) < 0.5 ? '' : `M28,28L${spot(Math.min(0, a), 22)}A22,22 0 0 1 ${spot(Math.max(0, a), 22)}Z`);
function dial(n) {
  const d = el('div', {className: 'dial', tabIndex: 0}), called = n.given ? [n.given, ''] : [n.what, n.how];
  const box = el('div', {className: 'one'}, d, el('output', {textContent: n.text}), el('span', {className: 'say'}, el('b', {textContent: called[0]}), ' ' + soft(called[1])));
  box.dataset.which = n.which;
  d.setAttribute('role', 'slider'); d.setAttribute('aria-label', soft(full_name(n))); d.setAttribute('aria-valuemin', -100); d.setAttribute('aria-valuemax', 100);
  d.innerHTML = `<svg viewBox="0 0 56 56" aria-hidden="true"><path class="home" d="M${spot(0, 28)}L${spot(0, 25)}"/><circle class="cap" cx="28" cy="28" r="22"/><path class="fill"/><path class="hand"/></svg>`;
  grip(d, n.which, {both: true});
  d.addEventListener('dblclick', () => put_back(n.which));
  return box;
}
function put_back(which) { const w = snapshot(S), n = numbers(S).find((q) => q.which === which); set_number(S, which, n.was); keep(S, w); altered({redraw: false}); }
const folded = new Set();  // sections that have been shut, by name
function section(id, title, about, inside) {
  const shut = S.id + id, d = el('details', {className: 'part', open: !folded.has(shut)}, el('summary', {}, el('h4', {textContent: title}), el('span', {className: 'hint', textContent: caps(about)})), inside);
  d.addEventListener('toggle', () => { d.open ? folded.delete(shut) : folded.add(shut); });
  return d;
}
function draw_dials() {
  const all = named(S).filter((n) => !n.dull), out = [];
  let part = null, grid = null;
  for (const n of all) {
    if (n.section !== part) { part = n.section; grid = el('div', {className: 'grid'}); out.push(section(part.title, part.title || 'Everything', part.about, grid)); }
    const one = dial(n);
    one.dataset.has = `${part.title} ${part.about} ${full_name(n)} ${n.about} ${n.code}`.toLowerCase();
    grid.append(one);
  }
  $('dials').replaceChildren(el('div', {id: 'most'}), ...out);
  draw_most();
}
// The ones that change the sound most, at the front. Only looked at again when a different sound is being heard, so they don't jump about.
function draw_most() {
  const w = weights.get(S.id), box = $('most');
  if (!box) return;
  const best = w ? named(S).filter((n) => !n.dull && w[n.which] > 0.01).sort((a, b) => w[b.which] - w[a.which]).slice(0, 8) : [];
  box.hidden = best.length < 3;
  box.replaceChildren(section('most', 'What changes it most', '', el('div', {className: 'grid'}, ...best.map((n) => { const d = dial(n); d.dataset.has = full_name(n).toLowerCase(); return d; }))));
  refresh_numbers();
}

/* snapshots: a sound's numbers, kept under a name to go back to */
let shots = {};
const keep_shots = () => ask('snapshots', {method: 'PUT', body: shots}).catch((e) => tell(e.message));
function draw_shots() {
  const s = S, mine = shots[s.id] ??= [], name = el('input', {type: 'text', placeholder: 'Name', ariaLabel: 'Name for this snapshot', spellcheck: false}), keep_it = el('button', {className: 'strong', textContent: 'Keep this one'});
  const form = el('form', {className: 'c'}, name, keep_it);
  form.addEventListener('submit', (e) => { e.preventDefault(); mine.push({name: name.value.trim() || `Snapshot ${mine.length + 1}`, numbers: s.file ? null : Object.fromEntries(named(s).filter((n) => n.value !== n.was).map((n) => [n.key, n.value])), text: s.file ? s.text : null}); keep_shots(); draw_shots(); });
  $('shots').replaceChildren(form, ...mine.map((q, i) => {
    const go = el('button', {type: 'button', raw: true, textContent: q.name}), gone = el('button', {type: 'button', raw: true, textContent: 'Remove', ariaLabel: `Remove ${q.name}`});
    go.addEventListener('click', () => {
      const w = snapshot(s);
      if (s.file) s.text = q.text; else for (const n of named(s)) { const v = q.numbers[n.key] ?? n.was; if (v !== n.value) set_number(s, n.which, v); }
      keep(s, w); close_pops(); altered(); draw_one(true); weigh_soon();
    });
    gone.addEventListener('click', () => { mine.splice(i, 1); keep_shots(); draw_shots(); });
    return el('div', {className: 'c'}, go, gone);
  }), ...(mine.length ? [] : [el('p', {className: 'hint', textContent: 'Keep the numbers as they are now, and come back to them after trying something else.'})]));
}
$('shotpop').addEventListener('toggle', () => { if ($('shotpop').open) draw_shots(); });
$('reset').addEventListener('click', () => { const s = S, w = snapshot(s); if (s.file) s.text = s.saved; else for (const n of moved(s)) set_number(s, n.which, n.was); keep(s, w); altered(); draw_one(true); weigh_soon(); });
$('keepcode').addEventListener('click', async () => { if (await save_all()) tell('Written into the code. The MPC has it after the next build.'); });

function draw_code() {
  if (chosen !== null && !numbers(S).some((n) => n.which === chosen)) chosen = null;
  $('dials').hidden = view !== 'dials'; $('code').hidden = view !== 'code'; $('textbox').hidden = view !== 'text'; $('bar').hidden = view === 'text';
  document.querySelectorAll('[data-view]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.view === view));
  if (view === 'dials') { draw_dials(); return; }
  if (view === 'text') { if ($('text').value !== S.text) $('text').value = S.text; $('hint').textContent = ''; return; }
  const ps = parts(S);
  $('code').replaceChildren(...ps.map((p) => {
    const box = el('div', {className: 'part'});
    if (p.title) box.append(el('h4', {textContent: p.title}));
    if (p.about) box.append(el('p', {textContent: p.about[0].toUpperCase() + p.about.slice(1)}));
    for (const r of p.rows) {
      const row = el('div', {className: 'row'}), note = r.code.search(/\s*(\/\/|#)/), ends = note < 0 ? r.code.length : note;
      row.dataset.has = `${p.title} ${p.about} ${r.about} ${r.code}`.toLowerCase();
      if (r.about) row.append(el('span', {className: 'why', textContent: r.about}));
      let at = 0;
      for (const n of r.numbers) { row.append(r.code.slice(at, n.at), chip(n, p.title || r.code.split('=')[0].trim())); at = n.at + (n.long ?? n.text.length); }
      row.append(r.code.slice(at, ends));
      if (note >= 0) row.append(el('span', {className: 'note', raw: true, textContent: r.code.slice(ends)}));
      box.append(row);
    }
    return box;
  }));
  refresh_numbers();
}
document.querySelectorAll('[data-view]').forEach((b) => b.addEventListener('click', () => { view = b.dataset.view; draw_code(); draw_one(true); }));
function chip(n, where) {
  const i = el('input', {className: 'n', type: 'text', inputMode: 'decimal', value: n.text, spellcheck: false, autocomplete: 'off'});
  i.dataset.which = n.which;
  i.setAttribute('role', 'spinbutton'); i.setAttribute('aria-label', soft(`${where}, ${n.text}`));
  grip(i, n.which, {typed: true});
  return i;
}
// Dragging, and the arrow keys, for a dial or for a number in the code.
function grip(i, which, {typed = false, both = false}) {
  let from = null, before = null;
  const find = () => numbers(S).find((q) => q.which === which), now = () => find().value;
  const to = (v) => { if (!Number.isFinite(v)) return; before ??= snapshot(S); set_number(S, which, v); altered({redraw: false}); };
  const done = () => { if (before) { keep(S, before); before = null; draw_changes(); weigh_soon(); } };
  i.addEventListener('pointerdown', (e) => { if (e.button || (typed && document.activeElement === i)) return; e.preventDefault(); i.setPointerCapture(e.pointerId); from = {x: e.clientX, y: e.clientY, v: now(), was: find().was, far: false}; if (!typed) i.focus({preventScroll: true}); });
  i.addEventListener('pointermove', (e) => {
    if (!from) return;
    const d = e.clientX - from.x - (both ? e.clientY - from.y : 0);
    if (!from.far && Math.abs(d) < 3) return;
    if (!from.far) { from.far = dragging = true; choose(which); }
    const slow = e.shiftKey ? 0.15 : 1;
    if (both) to(unturned(Math.max(-1, Math.min(1, turned(from.v, from.was) + d * slow / 110)), from.was));
    else to(from.v ? from.v * Math.exp(d * slow * 0.006) : Math.max(0, d) * 0.005);
  });
  const up = () => { if (!from) return; const was = from; from = null; dragging = false; if (was.far) done(); else { i.focus({preventScroll: true}); if (typed) i.select(); } };
  i.addEventListener('pointerup', up); i.addEventListener('pointercancel', up);
  i.addEventListener('focus', () => choose(which));
  i.addEventListener('keydown', (e) => {
    const step = {ArrowUp: 1.02, ArrowDown: 1 / 1.02, ArrowRight: typed ? 0 : 1.02, ArrowLeft: typed ? 0 : 1 / 1.02, PageUp: 1.2, PageDown: 1 / 1.2}[e.key];
    if (step) { e.preventDefault(); const v = now(); to(v ? v * (e.shiftKey ? step ** 5 : step) : step > 1 ? 0.01 : 0); if (typed) i.value = shown(which); }
    else if (e.key === 'Escape' && before) { restore(before); before = null; altered({redraw: false}); if (typed) i.value = shown(which); }
    else if (!typed && (e.key === 'Home' || e.key === 'Delete' || e.key === 'Backspace')) { e.preventDefault(); put_back(which); }
    else if (!typed && (/^[\d.]$/.test(e.key) || e.key === 'Enter')) { e.preventDefault(); $('type').focus(); $('type').select(); if (e.key !== 'Enter') $('type').value = e.key; }
    else if (typed && e.key === 'Enter') { to(parseFloat(i.value)); done(); i.value = shown(which); i.select(); }
  });
  i.addEventListener('keyup', (e) => { if (/^(Arrow|Page)/.test(e.key)) done(); });
  i.addEventListener('blur', () => { if (typed) { const v = parseFloat(i.value); if (Number.isFinite(v) && +N.tidy(v) !== now()) to(v); } done(); if (typed) i.value = shown(which); });
}
const shown = (which) => numbers(S).find((q) => q.which === which)?.text ?? '';
function refresh_numbers() {
  const all = new Map(numbers(S).map((n) => [n.which, n])), w = weights.get(S.id) ?? {};
  document.querySelectorAll('.n').forEach((i) => {
    const n = all.get(+i.dataset.which);
    if (!n) return;
    if (document.activeElement !== i || dragging) i.value = n.text;
    i.style.width = Math.max(3, n.text.length) * 8 + 12 + 'px';
    i.setAttribute('aria-valuenow', n.value);
    i.classList.toggle('moved', n.value !== n.was);
    const heavy = w[n.which];
    i.classList.toggle('still', heavy === 0 && n.value === n.was);
    i.style.setProperty('--w', heavy === undefined ? 0 : Math.min(1, Math.sqrt(heavy * 2)));
  });
  document.querySelectorAll('#dials .one').forEach((b) => {
    const n = all.get(+b.dataset.which);
    if (!n) return;
    const a = turned(n.value, n.was) * TURN, d = b.firstChild, heavy = w[n.which];
    b.classList.toggle('moved', n.value !== n.was); b.classList.toggle('still', heavy === 0 && n.value === n.was); b.classList.toggle('on', n.which === chosen);
    d.querySelector('.fill').setAttribute('d', wedge(a));
    d.querySelector('.hand').setAttribute('d', `M${spot(a, 19)}L${spot(a, 9)}`);
    b.children[1].textContent = n.text;
    d.setAttribute('aria-valuenow', Math.round(a / TURN * 100)); d.setAttribute('aria-valuetext', n.value === n.was ? n.text : `${n.text}, was ${N.tidy(n.was)}`);
  });
  sift(); draw_one();
}
function sift() {
  if (view === 'text') return;
  const s = $('find').value.trim().toLowerCase(), only = $('only').checked, w = weights.get(S.id) ?? {};
  let any = 0;
  const dead = (b, all) => only && !b.contains(document.activeElement) && all.every((i) => w[i.dataset.which] === 0 && !i.classList.contains('moved'));
  document.querySelectorAll(view === 'dials' ? '#dials .one' : '.row').forEach((r) => { r.hidden = dead(r, view === 'dials' ? [r] : [...r.querySelectorAll('.n')]) || !r.dataset.has.includes(s); any += !r.hidden; });
  document.querySelectorAll('#dials>.part,#code>.part').forEach((p) => { p.hidden = !p.querySelector('.one:not([hidden]),.row:not([hidden])'); });
  const help = !any ? (s ? 'Nothing has that in it.' : 'Nothing in here changes what you’re hearing yet. Turn a knob below, or show the rest.') : view === 'dials' ? 'Straight up is where each one started. Drag to turn, hold Shift to go slowly, double-click to put it back.' : 'Drag a number left or right, or click it and type. A thicker underline means it changes more of what you’re hearing.';
  if ($('hint').textContent !== help) $('hint').textContent = help;
}
$('find').addEventListener('input', sift); $('only').addEventListener('change', sift);

// The one that's been picked: its name, a place to type, and the line of code it's from.
function choose(which) { if (chosen === which) return; chosen = which; draw_one(true); document.querySelectorAll('#dials .one').forEach((b) => b.classList.toggle('on', +b.dataset.which === chosen)); }
function draw_one(fresh = false) {
  const n = chosen === null ? null : named(S).find((q) => q.which === chosen), box = $('one');
  box.classList.toggle('none', !n);
  if (!n) { box.dataset.which = ''; box.replaceChildren(el('p', {className: 'hint', textContent: view === 'dials' ? 'Pick a dial to see the line of code it’s from.' : 'Pick a number to see what it’s called.'})); return; }
  const can = S.takes.some((t) => t.use && t.m);
  if (fresh || box.dataset.which !== S.id + chosen) {
    box.dataset.which = S.id + chosen;
    const type = el('input', {type: 'text', id: 'type', inputMode: 'decimal', spellcheck: false, autocomplete: 'off', ariaLabel: `${full_name(n)}, type a value`}), back = el('button', {type: 'button', textContent: 'Put back', id: 'back'}), fit = el('button', {type: 'button', textContent: 'Fit to the recording', id: 'fit'});
    const name = el('input', {type: 'text', id: 'called', value: caps(soft(full_name(n))), spellcheck: false, autocomplete: 'off', ariaLabel: 'Name', title: 'Type a better name'});
    const typed = () => { const v = parseFloat(type.value); if (Number.isFinite(v) && +N.tidy(v) !== numbers(S).find((q) => q.which === chosen)?.value) { const w = snapshot(S); set_number(S, chosen, v); keep(S, w); altered({redraw: false}); weigh_soon(); } };
    type.addEventListener('keydown', (e) => { if (e.key === 'Enter') { typed(); type.select(); } });
    type.addEventListener('blur', () => { typed(); type.value = shown(chosen); });
    name.addEventListener('keydown', (e) => { if (e.key === 'Enter') name.blur(); });
    name.addEventListener('change', () => { const v = name.value.trim(), k = n.key; if (v && v !== caps(soft([n.what, n.how].filter(Boolean).join(', ')))) given[k] = v; else delete given[k]; ask('names', {method: 'PUT', body: given}).catch((e) => tell(e.message)); draw_code(); draw_one(true); });
    back.addEventListener('click', () => put_back(chosen));
    fit.addEventListener('click', () => { const [lo, hi] = N.range(numbers(S).find((q) => q.which === chosen).value); fit_one(lo, hi); });
    box.replaceChildren(name, type, back, fit, el('code', {id: 'line'}), el('p', {id: 'onep'}));
  }
  if (document.activeElement !== $('type')) $('type').value = n.text;
  const code = plain_code(n.code);
  $('line').replaceChildren(code.slice(0, n.at), el('mark', {textContent: n.text}), code.slice(n.at + n.long));
  $('back').disabled = n.value === n.was;
  $('fit').disabled = !can || fitting;
  $('onep').textContent = soft([n.about && caps(n.about) + (/[.!?]$/.test(n.about) ? '' : '.'), n.value === n.was ? '' : `It was ${N.tidy(n.was)}.`, can ? '' : 'Import a recording, and Fit can find the value that comes closest to it.'].filter(Boolean).join(' '));
}
let fitting = false;
async function fit_one(lo, hi) {
  const s = S, which = chosen, n = numbers(s).find((q) => q.which === which), takes = s.takes.filter((t) => t.use && t.m), was = snapshot(s);
  fitting = true; $('fit').disabled = true; $('fit').textContent = 'Trying values…';
  try {
    const f = await work('fit', {sound: with_baked(s), knobs: s.knobs, which, value: n.value, lo, hi, notes: takes.map(note_of), real: takes.map((t) => ({...t.m, ours: M.hzOf(t.note)}))});
    if (as_words(was) !== as_words(snapshot(s))) tell('Something changed while that was running, so the answer wasn’t used. Try it again.');
    else if (f.after < f.before - 0.005) { set_number(s, which, f.value); keep(s, was); tell(`${n.text} is now ${N.tidy(f.value)}. It’s ${f.after.toFixed(2)} dB away on average, and was ${f.before.toFixed(2)}.`); if (s === S) altered({redraw: false}); else draw_changes(); }
    else tell(`Nothing between ${N.tidy(lo)} and ${N.tidy(hi)} comes closer than ${n.text}.`);
  } catch (e) { tell(e.message); }
  fitting = false; draw_one(true);
}

// Which numbers change what you're hearing now. A few at a time, so it never gets in the way of playing.
let weighing = 0;
async function weigh() {
  const s = S, mine = ++weighing, note = note_of(current()), all = numbers(s), found = {};
  for (let i = 0; i < all.length; i += 6) {
    const some = all.slice(i, i + 6);
    let got;
    try { got = await work('weigh', {sound: with_baked(s), knobs: s.knobs, note: {...note, seconds: Math.min(1.2, note.seconds), held: Math.min(0.6, note.held)}, numbers: some.map(({which, value}) => ({which, value}))}); } catch { return; }
    if (mine !== weighing || s !== S) return;
    some.forEach((n, k) => { found[n.which] = got.weights[k] < 1e-6 ? 0 : got.weights[k]; });
  }
  const heard = JSON.stringify([s.knobs, note.note, note.drum, note.hit, s.pick, current().dry]);
  weights.set(s.id, found);
  if (view === 'dials' && s.heard !== heard && !dragging && !$('most')?.contains(document.activeElement)) { s.heard = heard; draw_most(); }
  else if (!dragging) refresh_numbers();
}
const weigh_soon = settled(weigh, 500);

$('text').addEventListener('input', settled(() => { const w = snapshot(S); S.text = $('text').value; keep(S, w); draw_changes(); play(); weigh_soon(); }, 350));

/* ------------------------------------------------------------ picking one */

function draw_library() {
  const groups = [['Synths', 'synth'], ['Drums', 'drum'], ['Effects', 'effect'], ['Your samples', 'sample']];
  $('sounds').replaceChildren(...groups.map(([title, group]) => el('div', {}, el('h3', {textContent: title}), ...library.filter((s) => s.group === group).map((s) => {
    const b = el('button', {type: 'button', title: s.about}, el('span', {textContent: s.name}), el('small'));
    b.dataset.id = s.id;
    b.addEventListener('click', () => open(s.id));
    return b;
  }))));
}
$('seek').addEventListener('input', () => { const q = $('seek').value.trim().toLowerCase(); document.querySelectorAll('#sounds button').forEach((b) => { const s = library.find((x) => x.id === b.dataset.id); b.hidden = !`${s.name} ${s.about} ${s.id}`.toLowerCase().includes(q); }); document.querySelectorAll('#sounds>div').forEach((d) => { d.hidden = !d.querySelector('button:not([hidden])'); }); sift_banks(); });
let library = [];
// The search only shows while it's being used. Enter opens the first one it finds.
function seek(on) {
  $('seek').hidden = !on; $('seekit').setAttribute('aria-expanded', on);
  if (on) $('seek').focus(); else if ($('seek').value) { $('seek').value = ''; $('seek').dispatchEvent(new Event('input')); }
}
$('seekit').addEventListener('pointerdown', (e) => e.preventDefault());  // or the field would lose focus and shut first
$('seekit').addEventListener('click', () => seek($('seek').hidden));
$('seek').addEventListener('blur', () => { if (!$('seek').value) seek(false); });
$('seek').addEventListener('keydown', (e) => {
  if (e.key === 'Escape') { e.stopPropagation(); seek(false); $('seekit').focus(); }
  if (e.key === 'Enter') { const b = document.querySelector($('banks').hidden ? '#sounds div:not([hidden]) button:not([hidden])' : '#banks details:not([hidden]) button:not([hidden])'); if (b) { b.click(); seek(false); b.focus(); } }
});
addEventListener('keydown', (e) => { if (e.key === '/' && !e.target.closest('input,textarea,select')) { e.preventDefault(); show_side('library', true); seek(true); } });

// Either side can be put away, and stays away the next time. [ is the list of sounds, and ] is the MPC.
const SIDES = {library: ['showlib', 'the list of sounds', '['], unit: ['showunit', 'the MPC', ']']};
function show_side(id, on, keep_it = true) {
  const [button, name, key] = SIDES[id], b = $(button);
  $(id).hidden = !on; b.setAttribute('aria-expanded', on); b.title = `${on ? 'Hide' : 'Show'} ${name} (${key})`;
  if (keep_it) try { localStorage.setItem('side-' + id, on ? 'yes' : 'no'); } catch { /* it's back the next time */ }
}
for (const [id, [button, , key]] of Object.entries(SIDES)) {
  let on = true;
  try { on = localStorage.getItem('side-' + id) !== 'no'; } catch { /* shown */ }
  show_side(id, on, false);
  $(button).addEventListener('click', () => show_side(id, $(id).hidden));
  addEventListener('keydown', (e) => { if (e.key === key && !e.ctrlKey && !e.metaKey && !e.altKey && !e.target.closest('input,textarea,select')) show_side(id, $(id).hidden); });
}

async function open(id, preset = null) {
  const about = library.find((s) => s.id === id);
  let s = sounds.get(id);
  if (!s) {
    s = {...about, text: '', saved: '', changes: {}, knobs: {}, history: [], takes: [], dries: [], pick: null, moment: 0, span: about.group === 'synth' ? 'close' : 'all', loaded: false,
      plain: {note: 0, drum: 0, dry: wet({group: about.group}) ? (about.group === 'sample' ? 'chord' : 'note') : null, hit: 0.8, held: about.group === 'synth' || about.group === 'sample' ? 1.5 : 0.3, seconds: about.group === 'drum' ? 1.5 : about.group === 'effect' ? 4 : 2.5}, picked: null, against: 'real'};
    if (s.file) {
      try { const got = await ask('module/' + id); s.text = s.saved = got.text; s.stamp = got.stamp; } catch (e) { tell(e.message); return; }
    } else {
      s.code = C.engines.find((e) => e.id === id) ?? {sections: [], file: ''};
      for (const k of ['changes', 'history']) Object.defineProperty(s, k, {get: () => code[k], set: (v) => { code[k] = v; }});
    }
    s.loaded = true;
    sounds.set(id, s);
  }
  S = s; chosen = null;
  if (preset) { s.picked = preset; s.knobs = {}; if (id === 'strike' && !s.takes.length) s.plain.kit = true; }
  try { localStorage.setItem('sound', id); } catch { /* it opens the first one next time */ }
  document.querySelectorAll('#sounds button').forEach((b) => { b.dataset.id === id ? b.setAttribute('aria-current', 'true') : b.removeAttribute('aria-current'); });
  $('name').textContent = soft(s.name);
  $('says').textContent = soft(s.about) || (s.file ? '' : s.group === 'sample' ? 'Plays a sample. Pick one to go into it below.' : 'Written in C++, in ' + s.code.file);
  $('astext').hidden = !s.file; if (view === 'text') view = 'dials';
  tell(''); $('main').scrollTop = 0; $('find').value = ''; $('knobs').replaceChildren(); knobs_drawn = null;
  s.heard = null;
  $('inside').hidden = s.group === 'sample'; $('against').dataset.for = '';
  draw_code(); draw_one(true); draw_changes(); draw_takes(); can_send(); draw_preset(); mark_bank();
  await play();
  if (!s.asked) { s.asked = true; await recordings(s); }
  weigh_soon();
}

/* ------------------------------------------------------------ the presets */

// A bank is one file of presets, the ones for one sound. Each preset is its own piece of that file's text, and `was` is what
// it says on disk, or null for a new one. sound.picked is the one being heard, and then the knobs change it.
const banks = new Map(), order = [];
let inside = [], drum_files = [];
const text_of = (b) => P.join({head: b.head, list: b.list.map((p) => p.text)});
const title_of = (id) => library.find((s) => s.id === id)?.name ?? id.toUpperCase();
const safe = (t) => t.replace(/[&<>"]/g, (c) => `&#${c.charCodeAt(0)};`);
const body_of = (piece) => { const last = P.lines(piece).findLast((l) => l.word); return piece.split('\n').slice(0, last.at + 1).join('\n') + '\n'; };  // without the comments after it, which are about the next one
const changed_preset = (p) => p.was === null || body_of(p.text) !== body_of(p.was);
const name_of = (p) => P.read(p.text).name;
function read_banks({files, inside: with_it}) {
  inside = with_it; drum_files = with_it.filter((f) => f.endsWith('.drm')).sort();
  for (const {file, text, stamp} of files) {
    const {head, list} = P.split(text), id = P.from(text), all = list.map((t) => ({text: t, was: t}));
    banks.set(id, {id, file, stamp, head, list: all, kept: [...all], saved: text, kinds: /^is /m.test(text)});
  }
}
// The bank for a sound. A sound that has none yet gets an empty one, and its file is made when it's saved.
function bank(s) {
  if (s.id.endsWith('.drm') || (s.file && !inside.includes(s.id))) return null;
  if (!banks.has(s.id)) { const head = `# ${s.name}\nfrom ${s.id.toUpperCase()}\n\n`; banks.set(s.id, {id: s.id, file: (s.group === 'effect' ? 'fx-' : '') + s.id.split('.')[0] + '.preset', head, list: [], kept: [], saved: head, kinds: s.group !== 'effect'}); }
  return banks.get(s.id);
}
const label_of = (c) => (typeof c.part === 'number' ? `${DRUMS[c.part - 1]} ` : {touch: 'touch ', second: 'second ', join: 'join ', lean: 'lean '}[c.part] ?? '') + c.label;
function preset_words(p) {
  if (p.was === null) return 'new';
  const a = P.read(p.was), b = P.read(p.text), all = P.changes(p.was, p.text), out = [];
  if (a.name !== b.name) out.push(`was called ${a.name}`);
  if (a.kind !== b.kind) out.push(`kind ${a.kind.toLowerCase()} is now ${b.kind.toLowerCase()}`);
  for (const c of all.slice(0, 5)) out.push(c.now === null ? `${label_of(c)} is taken out` : c.was === null ? `${label_of(c)} is now ${c.now}` : `${label_of(c)} ${c.was} is now ${c.now}`);
  if (all.length > 5) out.push(`${all.length - 5} more`);
  return out.join(', ') || 'its text has changed';
}
function bank_changes(b) {
  const back = (f) => () => { const s = sounds.get(b.id), w = s && snapshot(s); f(); if (s) { if (s.picked && !b.list.includes(s.picked)) s.picked = null; keep(s, w); } bank_moved(b); };
  return [...b.list.filter(changed_preset).map((p) => ({name: name_of(p), words: preset_words(p), back: back(() => { if (p.was === null) b.list = b.list.filter((q) => q !== p); else p.text = p.was; })})),
    ...b.kept.filter((p) => !b.list.includes(p)).map((p) => ({name: P.read(p.was).name, words: 'deleted', back: back(() => { p.text = p.was; const before = b.kept.slice(0, b.kept.indexOf(p)).findLast((q) => b.list.includes(q)); b.list.splice(before ? b.list.indexOf(before) + 1 : 0, 0, p); })}))];
}
function bank_moved(b) { draw_banks(); if (S.id === b.id) { draw_preset(); mark_bank(); altered({redraw: false}); weigh_soon(); } else draw_changes(); }

/* the list of every preset */
function draw_banks() {
  const open_ = new Set([...document.querySelectorAll('#banks details[open]')].map((d) => d.dataset.id));
  $('banks').replaceChildren(...library.filter((s) => banks.get(s.id)?.list.length).map((s) => {
    const b = banks.get(s.id), d = el('details', {open: open_.has(s.id)}, el('summary', {}, el('span', {textContent: s.name}), el('small', {textContent: b.list.length})), ...b.list.map((p) => {
      const {name, kind} = P.read(p.text), q = el('button', {type: 'button'}, el('span', {textContent: name}), el('small', {textContent: changed_preset(p) ? 'changed' : kind.toLowerCase(), className: changed_preset(p) ? 'on' : ''}));
      q.dataset.kind = kind; q.dataset.has = `${name} ${kind}`.toLowerCase(); q.preset = p;
      q.addEventListener('click', () => open(s.id, p));
      return q;
    }));
    d.dataset.id = s.id;
    return d;
  }));
  sift_banks(); mark_bank();
}
let sifted = false;
function sift_banks() {
  const q = $('seek').value.trim().toLowerCase(), kind = $('kind').value, on = !!(q || kind);
  let n = 0;
  document.querySelectorAll('#banks details').forEach((d) => {
    let any = 0;
    d.querySelectorAll('button').forEach((b) => { b.hidden = !(b.dataset.has.includes(q) && (!kind || b.dataset.kind === kind)); any += !b.hidden; });
    d.hidden = !any; n += any;
    d.querySelector('summary small').textContent = any;
    if (on) d.open = true; else if (sifted) d.open = d.dataset.id === S?.id;  // looking is over: only the one you're in stays open
  });
  sifted = on;
  $('total').textContent = `${n} ${n === 1 ? 'preset' : 'presets'}`;
}
function mark_bank() {
  document.querySelectorAll('#banks button').forEach((b) => { S?.picked && b.preset === S.picked ? b.setAttribute('aria-current', 'true') : b.removeAttribute('aria-current'); });
  const d = document.querySelector(`#banks details[data-id="${CSS.escape(S?.id ?? '')}"]`);
  if (d && !sifted) d.open = true;
}
$('kind').append(el('option', {value: '', textContent: 'Every kind'}), ...P.KINDS.map((k) => el('option', {value: k, textContent: caps(k.toLowerCase())})));
$('pkind').append(...P.KINDS.map((k) => el('option', {value: k, textContent: caps(k.toLowerCase())})));
$('kind').addEventListener('change', sift_banks);
document.querySelectorAll('[data-list]').forEach((b) => b.addEventListener('click', () => {
  const all = b.dataset.list === 'banks';
  document.querySelectorAll('[data-list]').forEach((q) => q.setAttribute('aria-pressed', q === b));
  $('banks').hidden = $('sift').hidden = !all; $('sounds').hidden = all;
  $('seek').placeholder = all ? 'Find a preset' : 'Find a sound'; document.querySelector('label[for=seek]').textContent = $('seek').placeholder;
  $('seekit').ariaLabel = $('seek').placeholder; $('seekit').title = $('seek').placeholder + ' (/)';
  if (all) document.querySelector('#banks [aria-current]')?.scrollIntoView({block: 'nearest'});
}));

/* the one that's picked */
function draw_preset() {
  const b = bank(S), p = S.picked;
  $('preset').hidden = !b;
  $('main').insertBefore($('outside'), p ? $('inside') : null);  // while a preset's picked, its settings are what you're here for
  $('outsideh').textContent = p ? 'What’s in this preset' : 'Knobs on the MPC';
  $('outsidep').textContent = p ? 'Every setting this sound has. Turning one changes the preset. The fainter ones aren’t in it, so they stay where the sound starts.' : 'Turn these to hear the sound at other settings. They don’t change what gets built' + (b ? ', unless you make a preset from them.' : '.');
  if (!b) return;
  const groups = new Map();
  b.list.forEach((q, i) => { const k = P.read(q.text).kind; if (!groups.has(k)) groups.set(k, []); groups.get(k).push(el('option', {value: i, textContent: name_of(q)})); });
  $('which').replaceChildren(el('option', {value: -1, textContent: b.list.length ? `None of the ${b.list.length}` : 'None yet'}), ...(groups.size > 1 ? [...groups].map(([k, all]) => { const g = el('optgroup', {label: caps(k.toLowerCase()) || 'Other'}); g.append(...all); return g; }) : [...groups.values()].flat()));
  $('which').value = b.list.indexOf(p);
  $('before').disabled = $('after').disabled = !b.list.length;
  $('make').hidden = !!p; $('presetedit').hidden = $('astextp').hidden = !p;
  if (p) { if (document.activeElement !== $('pname')) $('pname').value = soft(name_of(p)); $('pkind').hidden = $('pkindl').hidden = !b.kinds; }
  refresh_preset();
}
function refresh_preset() {
  const p = S.picked, b = banks.get(S.id);
  if (!b) return;
  if (!p) { $('presetsays').textContent = b.list.length ? '' : `There are no presets for ${soft(S.name)} yet.`; return; }
  const {kind, second, leans, settings} = P.read(p.text), n = settings.length;
  if ($('pkind').value !== kind) $('pkind').value = kind;
  $('pback').disabled = !changed_preset(p) || p.was === null;
  const twins = b.list.filter((q) => name_of(q) === name_of(p)).length > 1, wrong = P.wrong(p.text, S.about_knobs, b.kinds);
  const says = [`${n} ${n === 1 ? 'setting' : 'settings'}, in presets/${b.file}.`, changed_preset(p) ? caps(preset_words(p)) + '.' : '', twins ? 'Another preset here has the same name.' : '', second && second !== 'OFF' ? `It also has a second sound, ${second}, which you only hear on the MPC.` : '', leans ? 'Its lean settings only count on the MPC.' : '', wrong].filter(Boolean).map(soft).join(' ');
  if ($('presetsays').textContent !== says) $('presetsays').textContent = says;
  if (document.activeElement !== $('ptext')) $('ptext').value = p.text;
  const row = [...document.querySelectorAll('#banks [aria-current]')][0];
  if (row?.preset === p) { const m = row.querySelector('small'), on = changed_preset(p); m.textContent = on ? 'changed' : kind.toLowerCase(); m.className = on ? 'on' : ''; row.querySelector('span').textContent = soft(name_of(p)); }
}
const change_preset = (f) => { const w = snapshot(S); f(S.picked, banks.get(S.id)); keep(S, w); };
$('which').addEventListener('change', () => { const b = banks.get(S.id); pick(b.list[+$('which').value] ?? null); });
function pick(p) { S.knobs = {}; if (p) open(S.id, p); else { S.picked = null; draw_preset(); mark_bank(); can_send(); play(); weigh_soon(); } }
for (const [id, by] of [['before', -1], ['after', 1]]) $(id).addEventListener('click', () => { const {list} = banks.get(S.id), i = list.indexOf(S.picked); pick(list[i < 0 ? (by > 0 ? 0 : list.length - 1) : (i + by + list.length) % list.length]); });
const free_name = (b, name) => { const used = new Set(b.list.map(name_of)); let n = name.slice(0, 20), i = 2; while (used.has(n)) { const end = ` ${i++}`; n = name.slice(0, 20 - end.length).trimEnd() + end; } return n; };
function add_preset(b, text, after) {
  const w = snapshot(S), last = b.list.at(-1), p = {text, was: null, like: after && after.text}, at = after ? b.list.indexOf(after) + 1 : b.list.length;
  if (at && !b.list[at - 1].text.endsWith('\n\n') && !/\n#[^\n]*\n$/.test(b.list[at - 1].text)) p.text = '\n' + p.text;  // a blank line between them
  p.text = p.text.replace(/^\n/, '');
  if (at === b.list.length && last && !last.text.endsWith('\n\n')) last.text = last.text.replace(/\n*$/, '\n\n');
  b.list.splice(at, 0, p); S.picked = p; S.knobs = {}; keep(S, w);
  draw_banks(); draw_preset(); altered(); $('pname').focus(); $('pname').select();
}
$('copy').addEventListener('click', () => { const b = banks.get(S.id), p = S.picked; add_preset(b, P.word(body_of(p.text), 'name', free_name(b, name_of(p))) + '\n', p); });
$('make').addEventListener('click', () => {
  const b = bank(S), t = current();
  let text = `name ${free_name(b, `${S.name} NEW`)}\n` + (b.kinds ? `is ${S.id === 'strike' ? 'KIT' : S.group === 'sample' ? 'BREAK' : 'KEYS'}\n` : '');
  for (const k of S.about_knobs ?? []) {
    if (['TUNING', 'ROOT', 'DRUM'].includes(k.name) || (S.id === 'strike' && !(k.name in S.knobs))) continue;
    if (k.page >= 80 && k.value === k.start) continue;
    text = P.put(text, k.own ? t.drum + 1 : 'all', k.name, in_file(k, k.value));
  }
  add_preset(b, text + '\n', null);
});
$('gone').addEventListener('click', () => {
  const s = S, b = banks.get(s.id), p = s.picked, i = b.list.indexOf(p), rest = p.text.slice(body_of(p.text).length), w = snapshot(s);
  if (/#/.test(rest)) { if (i) b.list[i - 1].text += rest.replace(/^\n+/, ''); else b.head += rest.replace(/^\n+/, ''); }  // a comment after it is about the next one, so it stays
  b.list.splice(i, 1); s.picked = null; keep(s, w);
  draw_banks(); draw_preset(); altered({redraw: false}); tell(`${name_of(p)} is deleted. Undo brings it back.`); $('which').focus();
});
$('pback').addEventListener('click', () => { change_preset((p) => { p.text = p.was; }); draw_banks(); draw_preset(); altered({redraw: false}); weigh_soon(); });
$('pname').addEventListener('change', () => {
  const v = $('pname').value.replace(/#/g, '').trim().toUpperCase().slice(0, 20);
  if (v && v !== name_of(S.picked)) { change_preset((p) => { p.text = P.word(p.text, 'name', v); }); draw_banks(); }
  $('pname').value = soft(name_of(S.picked)); draw_preset(); draw_changes();
});
$('pname').addEventListener('keydown', (e) => { if (e.key === 'Enter') $('pname').blur(); });
$('pkind').addEventListener('change', () => { change_preset((p) => { p.text = P.word(p.text, 'is', $('pkind').value); }); draw_banks(); draw_preset(); draw_changes(); });
$('ptext').addEventListener('input', settled(() => { if (!S.picked) return; const v = $('ptext').value; if (!/^name[ \t]+\S/i.test(v)) { $('presetsays').textContent = 'The first line has to be name, and then its name.'; return; } change_preset((p) => { p.text = v.endsWith('\n') ? v : v + '\n'; }); draw_preset(); altered({redraw: false}); weigh_soon(); }, 400));

// How it sounded before the changes: the same note, with what's on disk. Null when nothing's changed.
let before_ = {key: '', got: null};
async function saved_one(s) {
  const numbers_too = dirty(s), p = s.picked, base = p && (p.was ?? p.like), preset_too = base && body_of(p.text) !== P.word(body_of(base), 'name', name_of(p));
  if (!numbers_too && !preset_too) return null;
  const n = note_of(current()), sound = {file: s.id, text: s.file ? s.saved : '', changes: s.file ? {} : {...baked}, preset: p ? base ?? p.text : undefined}, key = JSON.stringify([sound, s.knobs, {...n, dry: current().dry}]);
  if (before_.key !== key) {
    const got = await work('play', {sound, knobs: s.knobs, notes: [n]});
    if (got.about.wrong) return null;
    before_ = {key, got: {about: got.about, x: got.sounds[0], m: M.measure(got.sounds[0], what(s), M.hzOf(current().note))}};
  }
  return before_.got;
}

/* ------------------------------------------------------------ playing it */

const worker = new Worker('worker.js'), waiting = new Map();
let asked = 0;
worker.onmessage = ({data}) => { const w = waiting.get(data.id); waiting.delete(data.id); data.trouble ? w[1](new Error(data.trouble)) : w[0](data.answer); };
const work = (job_, more) => new Promise((yes, no) => { const id = ++asked; waiting.set(id, [yes, no]); worker.postMessage({id, job: job_, ...more}); });
const with_baked = (s) => { const a = as_asked(s); return s.file ? a : {...a, changes: {...baked, ...a.changes}}; };
const wet = (s) => s.group === 'effect' || s.group === 'sample';  // it needs something to go into it
const what = (s) => (s.group === 'sample' || (s.id === 'strike' && !s.takes.length && s.plain.kit) ? 'effect' : s.group);  // synth, drum or effect
const current = () => S.takes.find((t) => t.name === S.pick) ?? S.plain;
function note_of(t) {
  const n = {note: t.note, hit: t.hit, held: t.held, seconds: t.seconds};
  if (S.id === 'strike') { n.drum = t.drum; n.note = t.kit ? -1 : t.drum; if (t.kit) n.seconds = 4; }
  if (wet(S)) n.dry = into(t);
  return n;
}

// What goes into an effect, when there's no recording of your own to use.
const DRY = {click: 'A click', drum: 'A drum hit', note: 'A plucked note', chord: 'A plucked chord'}, made = {};
function into(t) {
  const own = S.dries.find((d) => d.name === t.dry);
  if (own) return own.x;
  return (made[t.dry] ??= (() => {
    const x = new Float32Array(M.RATE), pluck = (hz) => { let low = 0; for (let i = 0; i < x.length; i++) { const s = i / M.RATE, saw = 1 - 2 * ((s * hz) % 1), a = 0.05 + 0.5 * Math.exp(-s * 9); low += (saw - low) * a; x[i] += low * 0.28 * Math.exp(-s * 5) * Math.min(1, i / 40); } };
    if (t.dry === 'click') { x[20] = 0.9; x[21] = -0.5; }
    else if (t.dry === 'drum') { let turn = 0, seed = 1; for (let i = 0; i < x.length / 2; i++) { const s = i / M.RATE; turn += (50 + 170 * Math.exp(-s * 45)) / M.RATE; seed = (seed * 16807) % 2147483647; x[i] = 0.8 * Math.sin(2 * Math.PI * turn) * Math.exp(-s * 12) + (seed / 1073741823.5 - 1) * 0.35 * Math.exp(-s * 38); } }
    else for (const hz of t.dry === 'chord' ? [130.81, 164.81, 196, 246.94] : [130.81]) pluck(hz);
    return x;
  })());
}

// Plays it again for every recording, or one note if there are none. Only the newest change matters.
let busy = false, again = false;
async function play() {
  if (busy) { again = true; return; }
  busy = true;
  do {
    again = false;
    const s = S, takes = s.takes.length ? s.takes : [s.plain];
    try {
      const got = await work('play', {sound: with_baked(s), knobs: s.knobs, notes: takes.map(note_of)});
      if (s !== S) { again = true; continue; }
      if (got.about.wrong) { s.wrong = in_words(`${got.about.line} · ${got.about.wrong}`); tell(s.wrong); continue; }
      if (s.wrong && $('tell').textContent === soft(s.wrong)) tell('');
      s.wrong = '';
      const old = await saved_one(s);
      if (s !== S) { again = true; continue; }
      s.about_knobs = got.about.knobs;
      if (!again) draw_knobs(got.about, old?.about);  // or a knob that's been turned since would jump back
      takes.forEach((t, i) => { t.ours = got.sounds[i]; t.o = M.measure(t.ours, what(s), M.hzOf(t.note)); if (t.m) t.c = M.compare(t.m, t.o); t.saved = null; });
      if (old) { const t = current(); t.saved = {x: old.x, m: old.m, c: M.compare(old.m, t.o, true), name: 'Saved'}; }
      draw_results();
    } catch (e) { tell(e.message); }
  } while (again);
  busy = false;
}

// A knob that goes from a bottom to a top. The wedge is how far it's been turned from where it was.
const ARC = 135, round = (a) => a / 1000 * 2 * ARC - ARC;
function turner(label, {start, turned: moved_, done}) {
  const d = el('div', {className: 'dial', tabIndex: 0}), says = el('output');
  let at = 0, home = 0, from = null;
  d.setAttribute('role', 'slider'); d.setAttribute('aria-label', soft(label)); d.setAttribute('aria-valuemin', 0); d.setAttribute('aria-valuemax', 100);
  d.innerHTML = '<svg viewBox="0 0 56 56" aria-hidden="true"><path class="home"/><circle class="cap" cx="28" cy="28" r="22"/><path class="fill"/><path class="hand"/></svg>';
  const draw = (text) => {
    const a = round(at), h = round(home), q = (n) => d.querySelector(n);
    q('.home').setAttribute('d', `M${spot(h, 28)}L${spot(h, 25)}`); q('.hand').setAttribute('d', `M${spot(a, 19)}L${spot(a, 9)}`);
    const lo = Math.min(a, h), hi = Math.max(a, h);
    q('.fill').setAttribute('d', hi - lo < 0.5 ? '' : `M28,28L${spot(lo, 22)}A22,22 0 ${hi - lo > 180 ? 1 : 0} 1 ${spot(hi, 22)}Z`);
    d.setAttribute('aria-valuenow', Math.round(at / 10));
    if (text !== undefined) { says.textContent = soft(text); d.setAttribute('aria-valuetext', soft(text)); }
  };
  const to = (v) => { v = Math.max(0, Math.min(1000, v)); if (v !== at) { at = v; draw(); moved_(v); } };
  d.addEventListener('pointerdown', (e) => { if (e.button) return; e.preventDefault(); d.focus({preventScroll: true}); d.setPointerCapture(e.pointerId); from = {x: e.clientX, y: e.clientY, at}; });
  d.addEventListener('pointermove', (e) => { if (from) to(from.at + (e.clientX - from.x - (e.clientY - from.y)) * (e.shiftKey ? 0.8 : 4)); });
  for (const w of ['pointerup', 'pointercancel']) d.addEventListener(w, () => { if (from) { from = null; done(); } });
  d.addEventListener('dblclick', () => { start(); done(); });
  d.addEventListener('keydown', (e) => { const by = {ArrowUp: 10, ArrowRight: 10, ArrowDown: -10, ArrowLeft: -10, PageUp: 100, PageDown: -100, Home: -1000, End: 1000}[e.key]; if (by) { e.preventDefault(); to(at + by * (e.shiftKey ? 5 : 1)); } else if (e.key === 'Delete' || e.key === 'Backspace') { e.preventDefault(); start(); done(); } });
  d.addEventListener('keyup', (e) => { if (/^(Arrow|Page|Home|End)/.test(e.key)) done(); });
  return {box: el('div', {className: 'one'}, d, says, el('span', {className: 'say'}, el('b', {textContent: label}))), show: (v, was, text) => { if (!from) at = v; home = was; draw(text); }};
}
// A knob's value the way a preset has it: the name for a list, and as many figures as you could hear the difference of.
function in_file(k, v) {
  if (k.names) return k.names[Math.round(v)];
  const wide = k.hi - k.lo;
  return String(+(wide >= 90 ? (Math.abs(v) < 100 ? v.toFixed(k.lo > 0 && k.lo < 1 && v < 10 ? 1 : 0) : v.toPrecision(3)) : v.toFixed(wide > 4 ? 1 : 2)));
}
const TOUCHES = {INTO: 'What pressure changes', HOLD: 'How much pressure does', TIME: 'How slowly it follows', HIT: 'How much hitting harder does', PRESS: 'Pressure to loudness', TAIL: 'How long it rings on'};
let turning = null;
function draw_knobs(about, old) {
  const s = S, p = s.picked, drum = s.id === 'strike' ? current().drum + 1 : 0;
  const all = about.knobs.filter((k) => !(drum && k.name === 'DRUM')).map((k) => ({...k, part: k.own && drum ? drum : 'all'}));
  if (p && about.touch?.length) P.TOUCH.forEach((name, i) => { const t = about.touch[i], into = i === 0; if (into && !about.into.length) return; all.push({name, part: 'touch', page: 200, lo: 0, hi: into ? about.into.length - 1 : 100, value: into ? Math.max(0, about.into.indexOf(t.text)) : t.value, text: into ? t.text : String(Math.round(t.value)), start: undefined, help: TOUCHES[name], ...(into ? {names: about.into} : {})}); });
  for (const k of all) if (p && k.name === 'MODEL' && drum) { const v = (P.get(p.text, drum, 'MODEL') ?? '').toLowerCase(); k.names = [...k.names, ...drum_files]; const i = k.names.findIndex((n) => n.toLowerCase() === v); if (i >= 0) k.value = i; }
  const now = new Map(all.map((k) => [`${k.part === 'touch' ? 'touch ' : ''}${k.name}`, k])), id_of = (k) => `${k.part === 'touch' ? 'touch ' : ''}${k.name}`;
  const key = JSON.stringify([s.id, !!p, drum, all.map((k) => [k.name, k.lo, k.hi, k.names?.length])]);
  if (!knobs_drawn || knobs_drawn.key !== key) {
    const drawn = {key, all: new Map()}, titles = [[80, drum ? `This drum, ${DRUMS[drum - 1].toLowerCase()}` : 'The sound'], [90, 'More'], [100, 'EQ'], [200, 'Envelope'], [201, 'Touch']], grids = titles.map(() => []);
    const set = (k, v) => {
      if (S !== s) return;
      const q = s.picked;
      if (!q) { s.knobs[k.name] = v; play(); return; }
      turning ??= snapshot(s);
      const live = knobs_drawn.now.get(id_of(k)), said = k.part === 'touch' && !k.names ? String(Math.round(v)) : in_file(live, v);
      q.text = P.put(q.text, k.part, k.name, said.endsWith('.drm') ? said : said.toUpperCase());
      refresh_preset(); play();
    };
    const back = (k) => {
      if (!s.picked) { delete s.knobs[k.name]; play(); return; }
      turning ??= snapshot(s);
      const w = s.picked.was ?? s.picked.like, v = w && P.has(w, k.part, k.name) ? P.get(w, k.part, k.name) : null;
      s.picked.text = P.put(s.picked.text, k.part, k.name, v); refresh_preset(); play();
    };
    const done = () => { if (turning) { keep(s, turning); turning = null; draw_changes(); } weigh_soon(); };
    for (const k of all) {
      const help = k.help ? el('span', {className: 'hint', textContent: k.help}) : '';
      let one;
      if (k.names) {
        const q = el('select', {ariaLabel: k.name}, ...k.names.map((n, v) => el('option', {value: v, textContent: n})));
        q.addEventListener('change', () => { set(k, +q.value); done(); });
        const undo = el('button', {type: 'button', className: 'mend', textContent: 'Put back', ariaLabel: `Put ${k.name} back`, hidden: true}); undo.addEventListener('click', () => { back(k); done(); q.focus(); });
        one = {box: el('div', {className: 'one list'}, q, undo, el('span', {className: 'say'}, el('b', {textContent: k.name}), help)), show: (v, was) => { if (document.activeElement !== q || +q.value !== v) q.value = v; undo.hidden = v === was; undo.title = soft(`It was ${k.names[was] ?? ''}`); }};
      } else {
        const log = k.lo > 0 && k.hi / k.lo > 30, place = (v) => (log ? Math.log(Math.max(v, k.lo) / k.lo) / Math.log(k.hi / k.lo) : (v - k.lo) / (k.hi - k.lo)) * 1000, value = (a) => (log ? k.lo * (k.hi / k.lo) ** (a / 1000) : k.lo + (k.hi - k.lo) * a / 1000);
        const t = turner(k.name, {start: () => back(k), turned: (a) => set(k, +value(a).toPrecision(5)), done});
        t.box.lastChild.append(help);
        one = {box: t.box, show: (v, was, text) => t.show(place(v), place(was), text)};
      }
      one.box.dataset.knob = id_of(k);
      drawn.all.set(id_of(k), one);
      const in_ = k.part === 'touch' ? 4 : drum && !k.own ? 1 : titles.findIndex(([most]) => k.page < most);
      one.in_ = in_; one.list = !!k.names; grids[in_].push(one);
    }
    if (drum) titles[1] = [90, 'The whole kit'];
    // A group the preset has nothing in starts shut. Once you've opened or shut one, it stays that way.
    drawn.sets = grids.map((g, i) => {
      if (!g.length) return null;
      const title = titles[i][1], group = drum && i === 0 ? 'drum' : title, dials = g.filter((q) => !q.list).map((q) => q.box), lists = g.filter((q) => q.list).map((q) => q.box);
      const says = el('span', {className: 'hint'}), top = el('summary', {}, el('h4', {textContent: title}), says);
      const d = el('details', {className: 'part', open: groups_open.get(group) ?? (i === 0 || !p || all.some((k) => drawn.all.get(id_of(k)).in_ === i && P.get(p.text, k.part, k.name) !== undefined))}, top, ...(dials.length ? [el('div', {className: 'grid'}, ...dials)] : []), ...(lists.length ? [el('div', {className: 'lists'}, ...lists)] : []));
      top.addEventListener('click', () => groups_open.set(group, !d.open));
      return {d, says};
    });
    $('knobs').replaceChildren(...drawn.sets.filter(Boolean).map((q) => q.d));
    knobs_drawn = drawn;
  }
  knobs_drawn.now = now;
  for (const [id, k] of now) {
    const one = knobs_drawn.all.get(id);
    let was = k.value;
    if (p) {
      const a = P.get(p.text, k.part, k.name), base = p.was ?? p.like, b = base ? P.get(base, k.part, k.name) : a;
      if ((a ?? '').toUpperCase() !== (b ?? '').toUpperCase() && old) { const o = k.part === 'touch' ? null : old.about?.knobs.find((q) => q.name === k.name) ?? old.knobs?.find((q) => q.name === k.name), i = k.names?.findIndex((n) => n.toUpperCase() === (b ?? '').toUpperCase()); was = k.names && i >= 0 ? i : k.part === 'touch' ? (k.names ? 0 : b === undefined ? old.touch[P.TOUCH.indexOf(k.name)].value : +b) : o?.value ?? k.value; }
      one.box.classList.toggle('unset', a === undefined);
    } else if (k.name in s.knobs) was = k.start ?? k.value;
    one.show(k.value, was, k.text);
    one.box.classList.toggle('moved', was !== k.value);
  }
  knobs_drawn.sets.forEach((q, i) => {
    if (!q) return;
    const own = [...now].filter(([id]) => knobs_drawn.all.get(id).in_ === i).map(([, k]) => k), n = p ? own.filter((k) => P.get(p.text, k.part, k.name) !== undefined).length : 0, text = !p ? '' : n ? `${n} of ${own.length} set` : 'Not in this preset';
    if (q.says.textContent !== text) q.says.textContent = text;
  });
}
let knobs_drawn = null;
const groups_open = new Map();

/* -------- onto the track, without a build */

function can_send() {
  const some = S?.file || S?.picked, on = showing === 'here' ? !!here : linked;
  $('send').disabled = !on || (showing === 'unit' && !some);
  $('send').title = !on ? 'Connect, and push a build first' : showing === 'unit' && !some ? 'The numbers in a C++ engine only change on the MPC with a build' : '';
}
const preset_lines = () => (S.picked ? P.settings_only(S.picked.text).map((l) => S.picked.text.split('\n')[l.at]) : []);
function send_sound() {
  if (showing === 'here' && here) {
    const from = S.group === 'effect' ? '' : `from ${S.file ? S.id : S.name}\nname ${S.name}\n${preset_lines().join('\n')}\n`, x = here.x;
    if (!S.file && !from) { tell(`Add ${S.name} to a track in the page’s MAGPIE, with KNOB FX. Your numbers are already in it.`); return; }
    const take = (file, text) => {
      const b = new TextEncoder().encode(file + '\n' + text);
      new Uint8Array(x.memory.buffer, x.magpie_typed(), b.length).set(b);
      const p = x.magpie_module(b.length), m = new Uint8Array(x.memory.buffer); let e = p; while (m[e]) e++;
      return new TextDecoder().decode(m.slice(p, e));
    };
    const wrong = (S.file && take(S.id, S.text)) || (from && (!S.file || S.picked) && take('try.syn', from));
    tell(wrong ? in_words(wrong) : 'It’s on the track you’re on. Play the pads.');
  } else if (linked) toUnit('m', new TextEncoder().encode(S.id + '\n' + preset_lines().map((l) => `|${l}\n`).join('') + Object.entries(S.knobs).map(([k, v]) => `${k}=${v}\n`).join('') + '\n' + (S.file ? S.text : '')));
}
$('send').addEventListener('click', () => { close_pops(); send_sound(); });

/* ------------------------------------------------------------ recordings */

const speakers = {ctx: null, now: []}, DRY_FILE = 'dry - ';
async function decode(bytes) {
  const b = await new OfflineAudioContext(1, 1, M.RATE).decodeAudioData(bytes), x = new Float32Array(Math.min(b.length, M.RATE * 12));
  for (let c = 0; c < b.numberOfChannels; c++) { const d = b.getChannelData(c); for (let i = 0; i < x.length; i++) x[i] += d[i] / b.numberOfChannels; }
  return x;
}
function measured(s, t) {
  const nominal = M.hzOf(t.note), real = t.hz && Math.abs(M.noteOf(t.hz) - t.note) < 0.6 ? t.hz : nominal;
  t.m = M.measure(t.x, what(s), real);
  t.cents = s.group !== 'synth' || !t.hz || real === nominal ? null : Math.round(1200 * Math.log2(t.hz / nominal));
}
async function recordings(s) {
  let got;
  try { got = await ask('recordings/' + s.id); } catch (e) { tell(e.message); return; }
  for (const name of got.files) {
    if (s.takes.some((t) => t.name === name) || s.dries.some((d) => d.name === name)) continue;
    try {
      const x = await decode(await ask(`recordings/${s.id}/${encodeURIComponent(name)}`));
      if (name.startsWith(DRY_FILE)) { s.dries.push({name, x: x.slice(M.onset(x))}); continue; }
      const hz = s.group === 'synth' ? M.pitch(x) : null, left = (x.length - M.onset(x)) / M.RATE;
      const t = {name, x, hz, note: hz ? Math.min(60, Math.max(-36, Math.round(M.noteOf(hz)))) : 0, drum: 0, dry: s.plain.dry, hit: 0.8, use: true, seconds: Math.min(8, Math.max(0.3, +left.toFixed(2))), ...got.notes[name]};
      t.held ??= t.seconds;
      measured(s, t);
      s.takes.push(t);
    } catch { tell(`${name} couldn’t be read as a sound. Try it as a WAV.`); }
  }
  s.pick ??= s.takes[0]?.name ?? null;
  if (s !== S) return;
  draw_takes(); play(); weigh_soon();
}
async function add(files, dry) {
  const s = S;
  let last = null;
  for (const f of files) {
    const name = (dry ? DRY_FILE : '') + f.name.replace(/[^\w .()#+-]/g, '_');
    try { await ask(`recordings/${s.id}/${encodeURIComponent(name)}`, {method: 'PUT', body: f}); s.takes = s.takes.filter((t) => t.name !== name); s.dries = s.dries.filter((d) => d.name !== name); last = name; }
    catch (e) { tell(`${f.name}: ${e.message}`); }
  }
  if (last && !dry) s.pick = last;
  await recordings(s);
  if (last && dry) { current().dry = last; if (s === S) { draw_takes(); play(); keep_notes(); } }
}
const keep_notes = settled(() => { if (S.takes.length) ask(`recordings/${S.id}/notes`, {method: 'PUT', body: Object.fromEntries(S.takes.map(({name, note, drum, dry, hit, held, use}) => [name, {note, drum, dry, hit, held, use}]))}).catch((e) => tell(e.message)); }, 400);
for (const w of ['dragover', 'dragenter']) $('compare').addEventListener(w, (e) => { e.preventDefault(); $('takes').classList.add('over'); });
$('compare').addEventListener('dragleave', (e) => { if (!$('compare').contains(e.relatedTarget)) $('takes').classList.remove('over'); });
$('compare').addEventListener('drop', (e) => { e.preventDefault(); $('takes').classList.remove('over'); add([...e.dataTransfer.files], false); });

const picker = (label, dry) => { const f = el('input', {type: 'file', multiple: !dry, accept: '.wav,.aif,.aiff,.flac,.mp3,.ogg,.m4a,audio/*'}); f.addEventListener('change', () => { add([...f.files], dry); f.value = ''; }); return el('label', {className: 'pick'}, label, f); };
function draw_takes() {
  const s = S, t = current();
  $('takes').replaceChildren(...s.takes.map((q) => {
    const b = el('button', {type: 'button', raw: true, title: q.name}, el('span', {raw: true, textContent: q.name.replace(/\.\w+$/, '')}), el('small'));
    b.dataset.name = q.name; b.setAttribute('aria-pressed', q.name === s.pick);
    b.addEventListener('click', () => { s.pick = q.name; s.moment = 0; draw_takes(); draw_results(); weigh_soon(); });
    return b;
  }), picker(s.takes.length ? 'Add another' : 'Import a recording to compare', false), ...(s.takes.length ? [] : [el('span', {className: 'hint', textContent: {synth: 'One note of the real instrument in each file. You can drop them here.', drum: 'One hit in each file. You can drop them here.', effect: 'The real effect, with the same thing going into it as here.'}[what(s)]})]));
  const changed = () => { if (t.x) { measured(s, t); keep_notes(); } play(); weigh_soon(); draw_one(true); };
  const list = (label, k, options) => { const q = el('select', {}, ...options.map(([v, n]) => el('option', {value: v, textContent: n}))); q.value = t[k]; q.addEventListener('change', () => { t[k] = typeof options[0][0] === 'number' ? +q.value : q.value; changed(); }); return el('label', {}, label, q); };
  const number = (label, k, step, max, times = 1) => { const n = el('input', {type: 'number', min: 0, max, step, value: +(t[k] * times).toFixed(2)}); n.addEventListener('change', () => { if (n.value !== '' && +n.value >= 0) { t[k] = Math.min(max, +n.value) / times; changed(); } }); return el('label', {}, label, n); };
  const use = el('input', {type: 'checkbox', checked: t.use}); use.addEventListener('change', () => { t.use = use.checked; changed(); });
  const kit = el('input', {type: 'checkbox', checked: !!t.kit}); kit.addEventListener('change', () => { t.kit = kit.checked; changed(); });
  $('playing').replaceChildren(
    ...(s.id === 'strike' ? [list('Drum', 'drum', DRUMS.map((n, i) => [i, n])), ...(t.x ? [] : [el('label', {className: 'tick'}, kit, 'Hear the whole kit')])] : s.group === 'synth' || s.group === 'sample' ? [list('Note', 'note', Array.from({length: 97}, (_, i) => [i - 36, M.nameOf(i - 36)]))] : []),
    ...(wet(s) ? [list(s.group === 'sample' ? 'Sample' : 'Going into it', 'dry', [...Object.entries(DRY), ...s.dries.map((d) => [d.name, d.name.slice(DRY_FILE.length)])]), picker('Import a dry sound', true)] : []),
    ...(s.group === 'effect' ? [] : [number('How hard, %', 'hit', 5, 100, 100)]),
    ...(s.group === 'synth' || s.group === 'sample' ? [number('Held for, seconds', 'held', 0.1, 12)] : []),
    ...(t.x ? [el('label', {className: 'tick'}, use, 'Fit to this one')] : []));
}

/* ------------------------------------------------------------ the scopes */

const svg = (w, h, inside, label) => `<svg viewBox="0 0 ${w} ${h}" role="img" aria-label="${label}">${inside}</svg>`;
const path = (pts) => pts.map(([x, y], i) => `${i ? 'L' : 'M'}${x.toFixed(1)},${y.toFixed(1)}`).join('');
const signed = (v) => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v).toFixed(1);

// What MAGPIE's sound is up against: the recording, or how it was before you changed it.
function facing(t) {
  const real = t.x ? {x: t.x, m: t.m, c: t.c, name: 'Recording'} : null, other = (S.against === 'saved' && t.saved) || real || t.saved;
  return {...t, x: other?.x, m: other?.m, c: other?.c, other: other?.name, both: !!(real && t.saved)};
}
function draw_results() {
  const s = S, t = facing(current()), o = t.o, c = t.m ? t.c : null, saved = t.other === 'Saved';
  if (!o) return;
  $('against').hidden = !t.both;
  document.querySelectorAll('[data-against]').forEach((b) => b.setAttribute('aria-pressed', (b.dataset.against === 'saved') === saved));
  document.querySelectorAll('[data-hear]').forEach((b) => { if (b.dataset.hear === 'ours') return; b.hidden = !t.x; if (b.dataset.hear === 'real') b.textContent = saved ? 'Play the saved one' : 'Play the recording'; });
  document.querySelectorAll('#takes button').forEach((b) => { const q = s.takes.find((x) => x.name === b.dataset.name); b.querySelector('small').textContent = q?.c ? `${q.c.tone.toFixed(1)} dB` : ''; });
  const synth = s.group === 'synth', at_most = (c ? c.levels.length : o.levels.length) - 1, k = Math.min(s.moment, at_most), seconds = o.moments[k] ?? 0, wide = $('compare').clientWidth, two = wide >= 1080, full = Math.max(330, wide - 28), HALF = wide > 672 ? (wide - 12) / 2 - 28 : full, W = two ? HALF : full;
  const called = safe(soft(s.picked ? `${name_of(s.picked)} on ${s.name}` : s.name));
  const says = !c ? `This is ${called}. Turn something, or import a recording, and the two are compared here.` : saved ? (c.tone < 0.05 && c.fades < 0.05 && Math.abs(c.loud) < 0.05 ? 'Your changes don’t alter this note.' : `Your changes move it <b>${c.tone.toFixed(1)} dB</b> on average ${synth ? 'for each overtone' : 'across the pitches in it'}, and <b>${c.fades.toFixed(1)} dB</b> as it fades. It’s ${Math.abs(c.loud) < 0.3 ? 'as loud as before' : `${Math.abs(c.loud).toFixed(1)} dB ${c.loud > 0 ? 'louder' : 'quieter'}`} at the start.`) : `<b>${c.tone.toFixed(1)} dB</b> away on average ${synth ? 'for each overtone' : 'across the pitches in it'}, and <b>${c.fades.toFixed(1)} dB</b> as it fades. ${c.tone < 3 ? 'That’s very close.' : c.tone < 7 ? 'That’s close, but you could tell them apart.' : 'That’s some way off.'}` + (saved || !c || t.cents == null || Math.abs(t.cents) < 3 ? '' : ` The recording is ${Math.abs(t.cents)} cents ${t.cents < 0 ? 'flat' : 'sharp'}.`);
  if ($('score').innerHTML !== says) $('score').innerHTML = says;
  $('key').innerHTML = (c ? `<span><i></i>${t.other}</span>` : '') + `<span><i class="o"></i>${saved ? 'Now' : 'Magpie'}</span>`;
  document.querySelectorAll('[data-span]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.span === s.span));
  const key = s.id + t.name + k + at_most + t.other;
  if ($('moments').dataset.for !== key) {
    const had = $('moments').contains(document.activeElement);
    $('moments').dataset.for = key;
    $('moments').replaceChildren(...(t.m ?? o).moments.map((v, i) => { const b = el('button', {type: 'button', textContent: v === 0 ? 'the start' : `${v} s`, onclick: () => { s.moment = i; draw_results(); }}); b.setAttribute('aria-pressed', i === k); return b; }));
    if (had) $('moments').children[k]?.focus();
  }
  $('compare').classList.toggle('pairs', two);
  draw_wave($('mini'), t, seconds, 250, 86, synth);
  const watch = !!s.picked;
  $('watch').hidden = !watch;
  if (watch) draw_wave($('wwave'), t, seconds, 250, 96, synth);
  $('wsays').textContent = c && saved ? `${c.tone.toFixed(1)} dB from the saved one` : '';
  draw_time(t, seconds, W, watch ? Math.max(260, $('wtime').clientWidth) : 0);
  draw_wave($('wave'), t, seconds, W, two ? $('time').offsetHeight + $('timesays').offsetHeight + 6 : 190, synth);  // side by side, they end level
  $('mini').append(el('p', {textContent: c ? `${c.tone.toFixed(1)} dB ${saved ? 'from the saved one' : 'away'}` : 'MAGPIE'}));
  // how loud each overtone is, or each third of an octave
  const row = c ? c.levels[k] : o.levels[k].map((v) => ({real: null, ours: v, counts: true, diff: null})), top = Math.max(...row.map((v) => (c ? v.real : v.ours) ?? -200)), H = 190, w = HALF / row.length, high = (v) => (v === null ? 0 : Math.max(1, (Math.max(-60, v - top) + 60) * 2.4));
  $('tonecap').textContent = (synth ? 'Overtones' : 'Pitches') + (seconds ? `, ${seconds} seconds in` : ', at the start') + (c && synth ? '. Above each: how far off, in dB' : '');
  const label = (i) => (synth ? (w < 26 && i % 2 ? '' : i ? `×${i + 1}` : 'note') : i % 4 ? '' : M.THIRDS[i] < 950 ? Math.round(M.THIRDS[i]) : (M.THIRDS[i] / 1000).toFixed(1).replace('.0', '') + 'k');
  $('tone').innerHTML = svg(HALF, H, row.map((v, i) => {
    const a = high(v.real), b = high(v.ours), q = v.counts ? '' : ' q', bar = (cl, x, h, wd) => `<rect class="${cl}${q}" x="${x.toFixed(1)}" y="${(H - 18 - h).toFixed(1)}" width="${wd.toFixed(1)}" height="${h.toFixed(1)}" rx="1.5"/>`;
    return (c ? bar('r', i * w + 2, a, w / 2 - 2.5) + bar('o', i * w + w / 2, b, w / 2 - 2.5) : bar('o', i * w + 2, b, w - 5)) +
      (c && synth && w > 24 && v.counts && Math.abs(v.diff) >= 0.5 ? `<text class="d" x="${i * w + w / 2}" y="${Math.max(11, H - 22 - Math.max(a, b))}" text-anchor="middle">${(v.diff > 0 ? '+' : '−') + Math.round(Math.abs(v.diff))}</text>` : '') + `<text x="${i * w + w / 2}" y="${H - 4}" text-anchor="middle">${label(i)}</text>`;
  }).join(''), `${synth ? 'Overtones' : 'Pitches'}${c ? ` of ${saved ? 'the saved one and of it now' : 'the recording and of Magpie'}, side by side` : ' of Magpie'}. The table has the numbers.`);
  // how it fades
  const A = t.m?.fade, n = Math.min((A ?? o.fade).length, 800), hi = Math.max(...(A ?? o.fade)), y = (v) => 8 + Math.min(60, Math.max(0, hi - v)) * 2.6, x = (i) => 34 + i / n * (HALF - 34), every = n > 400 ? 100 : n > 150 ? 50 : 10;
  let grid = '';
  for (const d of [0, 20, 40, 60]) grid += `<line class="g" x1="34" x2="${HALF}" y1="${y(hi - d)}" y2="${y(hi - d)}"/><text x="0" y="${y(hi - d) + 4}">${d ? '−' + d : 0}</text>`;
  for (let i = 0; i < n - every / 3; i += every) grid += `<text x="${x(i)}" y="186">${i / 100}${i ? '' : ' s'}</text>`;
  $('fade').innerHTML = svg(HALF, 190, grid + (A ? `<path class="rl" d="${path(A.slice(0, n).map((v, i) => [x(i), y(v)]))}"/>` : '') + `<path class="ol" d="${path(o.fade.slice(0, n).map((v, i) => [x(i), y(v - (c?.lift ?? 0))]))}"/>`, `How loud ${A ? 'each is' : 'it is'} over ${(n / 100).toFixed(1)} seconds.`);
  const th = (q) => `<th scope="col">${q}</th>`;
  $('table').innerHTML = `<table><tr>${th(synth ? 'Overtone' : 'Pitch')}${c ? th(`${t.other}, dB`) : ''}${th(saved ? 'Now, dB' : 'Magpie, dB')}${c ? th('Difference') : ''}</tr>${row.map((v, i) => `<tr><th scope="row">${synth ? (i ? `${i + 1} times the note` : 'the note') : Math.round(M.THIRDS[i]) + ' Hz'}</th>${c ? `<td>${v.real === null ? '' : signed(v.real - top)}</td>` : ''}<td>${v.ours === null ? '' : signed(v.ours - top)}</td>${c ? `<td>${v.counts ? signed(v.diff) : 'too quiet'}</td>` : ''}</tr>`).join('')}</table>`;
}
document.querySelectorAll('[data-against]').forEach((b) => b.addEventListener('click', () => { S.against = b.dataset.against; draw_results(); }));
document.querySelectorAll('[data-span]').forEach((b) => b.addEventListener('click', () => { S.span = b.dataset.span; draw_results(); }));

// The whole sound from left to right, low pitches at the bottom, and brighter where it's louder. The line is where the
// middle of the sound is: when it falls, the sound is getting duller.
const SHADES = {o: [[16, 25, 74], [28, 70, 120], [62, 160, 160], [134, 234, 212], [245, 255, 250]], r: [[16, 25, 74], [45, 58, 130], [92, 106, 184], [160, 172, 232], [250, 250, 255]]};
const shade = (stops, v) => { const a = Math.max(0, Math.min(0.9999, v)) * (stops.length - 1), i = Math.floor(a), f = a - i; return stops[i].map((c, k) => c + (stops[i + 1][k] - c) * f); };
const in_hz = (hz) => (hz < 950 ? `${Math.round(hz / 10) * 10} Hz` : `${(hz / 1000).toFixed(1)} kHz`);
function draw_trips(into_, all, trips, long, seconds, W, H, L) {
  const high = (hz) => H - Math.log(Math.max(hz, M.LOW) / M.LOW) / Math.log(M.HIGH / M.LOW) * H, step = [0.05, 0.1, 0.2, 0.5, 1, 2].find((q) => long / q <= 8) ?? 2, small = H < 100 && W < 700;
  into_.replaceChildren(...all.map(([, , cl, name], n) => {
    const j = trips[n], c = el('canvas', {width: j.cols, height: j.rows}), g = c.getContext('2d'), px = g.createImageData(j.cols, j.rows), last = n === all.length - 1;
    for (let r = 0; r < j.rows; r++) for (let i = 0; i < j.cols; i++) { const at = ((j.rows - 1 - r) * j.cols + i) * 4, [a, b, d] = shade(SHADES[cl], 1 + (j.levels[r * j.cols + i] - j.top) / 66); px.data[at] = a; px.data[at + 1] = b; px.data[at + 2] = d; px.data[at + 3] = 255; }
    g.putImageData(px, 0, 0);
    const pts = [], x = (i) => L + i / j.cols * (W - L); let line = '';
    j.bright.forEach((v, i) => { if (v !== null) pts.push([x(i), high(v)]); else if (pts.length) { line += path(pts); pts.length = 0; } });
    line += path(pts);
    const now = L + seconds / long * (W - L);
    const over = (small ? [100, 10000] : [100, 1000, 10000]).map((hz) => `<text x="0" y="${high(hz) + 4}">${hz < 1000 ? hz : hz / 1000 + 'k'}</text><line class="g" x1="${L - 5}" x2="${L}" y1="${high(hz)}" y2="${high(hz)}"/>`).join('') + `<path class="tl under" d="${line}"/><path class="tl" d="${line}"/>` + (seconds && now < W ? `<line class="nowat" x1="${now}" x2="${now}" y1="0" y2="${H}"/>` : '') +
      (last ? Array.from({length: Math.floor(long / step) + 1}, (_, i) => `<text x="${L + i * step / long * (W - L)}" y="${H + 14}" ${i ? 'text-anchor="middle"' : ''}>${+(i * step).toFixed(2)}${i ? '' : ' s'}</text>`).join('') : '');
    const box = el('div', {className: 'trip'}, c, el('span', {className: 'tag', textContent: name}));
    c.setAttribute('aria-hidden', 'true');
    c.style.left = `${L / W * 100}%`; c.style.width = `${(1 - L / W) * 100}%`; c.style.height = `${H / (H + (last ? 18 : 6)) * 100}%`;
    box.insertAdjacentHTML('beforeend', svg(W, H + (last ? 18 : 6), over, `${name}, every pitch in it over ${long.toFixed(1)} seconds. The words below say how it goes.`));
    return box;
  }));
}
function draw_time(t, seconds, W, small) {
  const all = [[t.ours, t.o.start, 'o', t.other === 'Saved' ? 'Now' : 'Magpie'], ...(t.x ? [[t.x, t.m.start, 'r', t.other]] : [])];
  const heard = (x, from) => (M.gone(x, from, 60) ?? (x.length - from) / M.RATE) + 0.1, long = Math.max(0.3, Math.min(8, Math.max(...all.map(([x, from]) => Math.min(heard(x, from), (x.length - from - 2048) / M.RATE)))));
  const L = 40;
  const trips = all.map(([x, from]) => M.journey(x, from, long));
  draw_trips($('time'), all, trips, long, seconds, W, all.length > 1 ? 104 : 150, L);
  if (small) draw_trips($('wtime'), all, trips, long, seconds, small, all.length > 1 ? 44 : 78, L);
  const tale = (n) => {
    const j = trips[n], [x, from] = all[n], at = (sec) => j.bright[Math.min(j.cols - 1, Math.round(sec / long * j.cols))], a = at(0.03), end = [1, 0.5, 0.25].find((q) => q < long && at(q) !== null), b = end ? at(end) : null, off = M.gone(x, from, 20);
    return (a === null ? '' : b === null || b === undefined ? `starts at ${in_hz(a)}` : `starts at ${in_hz(a)} and is at ${in_hz(b)} after ${end === 1 ? 'a second' : `${end} seconds`}`) + (off === null ? ', and it’s still loud at the end' : `, and it’s 20 dB down after ${off.toFixed(2)} s`);
  };
  $('timesays').textContent = S.id === 'strike' && S.plain.kit && !S.takes.length ? 'The eight drums, half a second apart.' : all.length > 1 ? `${all[0][3]}: ${tale(0)}. ${all[1][3]}: ${tale(1)}.` : `The middle of the sound ${tale(0)}.`;
  $('timekey').innerHTML = '<span><i class="b"></i>How bright it is</span>';
}

function draw_wave(into_, t, seconds, W, H, synth) {
  const small = H < 150, mid = H / 2, edge = small ? 4 : 16, o0 = t.o.start, r0 = t.m?.start, grid = `<line class="g" x1="0" x2="${W}" y1="${mid}" y2="${mid}"/>`, peak = (v) => Math.max(1e-6, ...v.map(Math.abs));
  if (S.span === 'all') {  // the outline of the whole sound, highest and lowest in each step
    const long = Math.min(t.x ? t.x.length - r0 : Infinity, t.ours.length - o0), cols = 420, outline = (x, from) => { const hi = [], lo = []; for (let c = 0; c < cols; c++) { let a = 0, b = 0; for (let i = Math.floor(c / cols * long); i < (c + 1) / cols * long; i++) { const v = x[from + i] || 0; if (v > a) a = v; if (v < b) b = v; } hi.push(a); lo.push(b); } return [hi, lo]; };
    const draw = ([hi, lo], cl) => { const p = Math.max(peak(hi), peak(lo)), f = (v, i) => [i / (cols - 1) * W, mid - v / p * (mid - edge)]; return `<path class="${cl}" d="${path([...hi.map(f), ...lo.map(f).reverse()])}Z"/>`; };
    const here_ = (seconds * M.RATE) / long * W;
    into_.innerHTML = svg(W, H, grid + (t.x ? draw(outline(t.x, r0), 'r') : '') + draw(outline(t.ours, o0), 'oa') + (small ? [] : [0, 1, 2, 3]).map((q) => `<text x="${q / 4 * W + (q ? 0 : 1)}" y="${H - 2}">${(q / 4 * long / M.RATE).toFixed(2)} s</text>`).join('') + (!small && here_ > 2 && here_ < W ? `<line class="g" style="stroke:var(--faint)" x1="${here_}" x2="${here_}" y1="4" y2="${H - 16}" stroke-dasharray="3 4"/>` : ''), `The whole waveform${t.x ? `, the ${t.other.toLowerCase()} one behind and Magpie in front` : ''}, ${(long / M.RATE).toFixed(1)} seconds long.`);
    return;
  }
  const span = Math.min(8192, Math.round(synth ? M.RATE / M.hzOf(t.note) * 6 : 1800)), a = t.x ? r0 + Math.round(seconds * M.RATE) : 0, b = o0 + Math.round(seconds * M.RATE), most = t.x ? (synth ? Math.ceil(M.RATE / M.hzOf(t.note)) : 200) : 0;
  let slide = 0, best = -Infinity;  // the two are slid to where they match best
  for (let d = 0; d < most; d++) { let q = 0; for (let i = 0; i < span; i += 3) q += (t.x[a + i] || 0) * (t.ours[b + i + d] || 0); if (q > best) { best = q; slide = d; } }
  const line = (x, from) => { const v = Array.from({length: 601}, (_, i) => x[from + Math.round(i / 600 * span)] || 0), p = peak(v); return path(v.map((q, i) => [i / 600 * W, mid - q / p * (mid - edge)])); };
  into_.innerHTML = svg(W, H, grid + (t.x ? `<path class="rl" d="${line(t.x, a)}"/>` : '') + `<path class="ol" d="${line(t.ours, b + slide)}"/>` + (small ? '' : `<text x="0" y="${H - 2}">0</text><text x="${W}" y="${H - 2}" text-anchor="end">${(span / M.RATE * 1000).toFixed(span < 800 ? 1 : 0)} ms</text>`), `A close-up of the waveform${t.x ? `, the ${t.other.toLowerCase()} one as a wide line and Magpie now as a thin one on top` : ''}.`);
}
new ResizeObserver(settled(() => { if (S) draw_results(); }, 80)).observe($('compare'));

document.querySelectorAll('[data-hear]').forEach((b) => b.addEventListener('click', () => {
  const t = facing(current()), ctx = speakers.ctx ??= new AudioContext();
  if (!t.ours) return;
  ctx.resume();
  speakers.now.forEach((q) => q.stop()); speakers.now = [];
  const loud = (x) => { let p = 1e-4; for (const v of x) p = Math.max(p, Math.abs(v)); return p; };
  const ours = [t.ours, t.o.start, t.x ? 0.7 / loud(t.x) * 10 ** (-t.c.lift / 20) : 0.7 / loud(t.ours)], real = t.x ? [t.x, t.m.start, 0.7 / loud(t.x)] : null;
  let when = ctx.currentTime + 0.03;
  for (const [x, start, gain] of {ours: [ours], real: [real], both: [ours, real]}[b.dataset.hear]) {
    const buf = ctx.createBuffer(1, x.length, M.RATE), q = ctx.createBufferSource(), g = ctx.createGain();
    buf.copyToChannel(x, 0); q.buffer = buf; g.gain.value = Math.min(gain, 30); q.connect(g).connect(ctx.destination);
    const long = Math.min(b.dataset.hear === 'both' ? 2 : 8, (x.length - start) / M.RATE);
    q.start(when, start / M.RATE, long); when += long + 0.25; speakers.now.push(q);
  }
}));

/* ------------------------------------------------------------ start */

(async () => {
  try {
    const all = await ask('everything');
    $('ssh').value = all.pretend ? 'a pretend MPC Sample' : all.ssh;
    $('ssh').readOnly = all.pretend;
    try { $('first').checked = localStorage.getItem('first') !== 'no'; } catch { $('first').checked = true; }
    $('first').addEventListener('change', () => { try { localStorage.setItem('first', $('first').checked ? 'yes' : 'no'); } catch { /* on again next time */ } });
    given = await ask('names'); shots = await ask('snapshots');
    await read_code();
    const old = await ask('presets');
    library = [...C.engines.map((e) => ({id: e.id, name: e.name, about: '', file: false, group: e.id === 'strike' ? 'drum' : e.kind})),
      ...all.modules.filter((m) => !m.from).map((m) => ({id: m.file, name: m.name, about: m.about, file: true, group: {syn: 'synth', drm: 'drum', efx: 'effect'}[m.file.split('.').pop()]})),
      ...old.files.map((f) => P.from(f.text)).filter((id) => !id.includes('.') && !C.engines.some((e) => e.id === id)).map((id) => ({id, name: id.toUpperCase(), about: '', file: false, group: 'sample'}))].sort((a, b) => a.name.localeCompare(b.name));
    read_banks(old);
    draw_library(); draw_banks();
    listen();
    if (all.job) watch_job();
    let last = null;
    try { last = localStorage.getItem('sound'); } catch { /* the Rhodes, then */ }
    await open(library.some((s) => s.id === last) ? last : 'tines.syn');
  } catch (e) { tell(e.message); }
})();
}
