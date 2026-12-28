// The dev harness's page. measure.js does the measuring, numbers.js finds the numbers in a file, worker.js plays
// MAGPIE's synths, and harness.py, on the same computer, has the files, the builds and the way to the unit.
{
const $ = (id) => document.getElementById(id);
const el = (tag, set = {}, ...inside) => { const e = Object.assign(document.createElement(tag), set); e.append(...inside); return e; };
const M = Measure, N = Numbers;
const KEY = document.querySelector('meta[name=key]').content;

/* ------------------------------------------------------------ asking the harness */

async function ask(path, {method = 'GET', body} = {}) {
  let r;
  try { r = await fetch('/api/' + path, {method, headers: {'X-Key': KEY}, body: body === undefined || body instanceof Uint8Array || body instanceof Blob ? body : JSON.stringify(body)}); }
  catch { throw new Error('The harness has stopped. Start it again with make harness, and reload this page.'); }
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
const KEYS = [['SHIFT', B.SHIFT], ['ERASE', B.ERASE], ['PAD BANK', B.PADBANK], ['NOTE REPEAT', B.NOTEREPEAT], ['SAMPLE', B.SAMPLE], ['SEQ', B.SEQ], ['PAD FX', B.PADFX], ['KNOB FX', B.KNOBFX],
  ['CHOP', B.CHOP], ['MUTE', B.MUTE], ['LOOP', B.LOOP], ['16 LEVELS', B.LEVELS], ['SAMPLE SELECT', B.SELECT], ['TAP TEMPO', B.TAP], ['SAMPLE REC', B.SREC, 'rec'], ['SEQ REC', B.QREC, 'rec'],
  ['−', B.MINUS], ['+', B.PLUS], ['STOP', B.STOP], ['PLAY', B.PLAY]];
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
[['K1', 0, 64], ['K2', 1, 64], ['K3', 2, 64], ['FADER', 4, 64], ['VOLUME', 3, 100]].forEach(([name, k, v]) => {
  const r = el('input', {type: 'range', min: 0, max: 127, value: v, id: 'turn' + k}), o = el('span', {textContent: v});
  r.addEventListener('input', () => { o.textContent = r.value; send(5, k, +r.value); });
  $('turns').append(el('label', {htmlFor: r.id, textContent: name}), r, o);
});
{
  const turn = (n) => () => send(6, 0, n);
  const left = el('button', {type: 'button', textContent: '◀ back', onclick: turn(-1)}), right = el('button', {type: 'button', textContent: 'on ▶', onclick: turn(1)});
  const push = el('button', {type: 'button', textContent: 'push', onclick: () => { send(3, B.PUSH, 0); send(4, B.PUSH, 0); }});
  const all = el('div', {className: 'seg'}, left, push, right);
  all.setAttribute('role', 'group'); all.setAttribute('aria-label', 'Encoder');
  $('turns').append(el('span', {textContent: 'ENCODER'}), all, el('span'));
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
  $('unitnote').textContent = showing === 'here' ? 'This is the last build, running in the page. It makes sound here, and there’s no SD card.' : linked ? 'Right-click holds a button or pad down. The sound comes out of the MPC.' : '';
  $('send').disabled = showing === 'unit' && !linked;
  $('send').textContent = showing === 'here' ? 'Send to this computer’s MAGPIE' : 'Send to the MPC';
}
document.querySelectorAll('[data-show]').forEach((b) => b.addEventListener('click', () => show(b.dataset.show)));

// MAGPIE in the page, the way the browser version runs it.
async function start_here() {
  if (here) { here.audio.resume(); return; }
  const audio = new AudioContext({sampleRate: M.RATE});
  let x = null;
  const {instance} = await WebAssembly.instantiate(await (await fetch('magpie.wasm')).arrayBuffer(), {wasi_snapshot_preview1: magpieWasi(() => x.memory)});
  x = instance.exports; x._initialize(); x.magpie_init();
  here = {x, audio};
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
    $('about').textContent = about;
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
  } else if (what === 'r') { const wrong = new TextDecoder().decode(body); tell(wrong ? 'The MPC wouldn’t take it. ' + in_words(wrong) : ''); }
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
    } catch { linked = false; $('about').textContent = 'The harness has stopped. Start it again with make harness, and reload this page.'; look(); }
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

/* ------------------------------------------------------------ testing, building, sending */

let watching = false;
async function watch_job() {
  if (watching) return;
  watching = true;
  let at = 0;
  $('out').textContent = '';
  for (;;) {
    let j;
    try { j = await ask('job/' + at); } catch (e) { $('job').textContent = e.message; break; }
    if (j.text) { const low = $('out').scrollHeight - $('out').scrollTop - $('out').clientHeight < 40; $('out').append(j.text); if (low) $('out').scrollTop = $('out').scrollHeight; }
    at = j.at;
    const now = j.doing ? j.doing + '…' : j.ended;
    if ($('job').textContent !== now) $('job').textContent = now;
    $('stop').hidden = !j.doing;
    document.querySelectorAll('[data-job]').forEach((b) => { b.disabled = !!j.doing; });
    if (!j.doing) break;
    await new Promise((f) => setTimeout(f, 400));
  }
  watching = false;
}
document.querySelectorAll('[data-job]').forEach((b) => b.addEventListener('click', async () => {
  try {
    if (S.text !== S.saved && b.dataset.job !== 'push' && !await save()) return;  // it's the files on disk that are tested and built
    await post('job', {what: b.dataset.job.split(',')});
    watch_job();
  } catch (e) { $('job').textContent = e.message; }
}));
$('stop').addEventListener('click', () => post('job/stop').catch(() => {}));
$('unitlog').addEventListener('click', async () => { try { $('out').textContent = (await ask('unit/log')).text; $('job').textContent = 'From the unit.'; } catch (e) { $('job').textContent = e.message; } });

/* ------------------------------------------------------------ the synth */

const S = {file: '', text: '', saved: '', stamp: '', knobs: {}, about: null, was: [], real: [], pick: null, moment: 0, ours: new Map()};
const worker = new Worker('worker.js'), waiting = new Map();
let asked = 0;
worker.onmessage = ({data}) => { const w = waiting.get(data.id); waiting.delete(data.id); data.trouble ? w[1](new Error(data.trouble)) : w[0](data.answer); };
const work = (job, more) => new Promise((yes, no) => { const id = ++asked; waiting.set(id, [yes, no]); worker.postMessage({id, job, file: S.file, text: S.text, knobs: S.knobs, ...more}); });
const tell = (s) => { if ($('wrong').textContent !== s) $('wrong').textContent = s; };
const in_words = (s) => { const [n, ...rest] = s.split(' · '), w = (rest.length ? rest.join(', ') : n).toLowerCase(); return (rest.length && +n ? `Line ${n}: ` : '') + w[0].toUpperCase() + w.slice(1) + (/[?.!]$/.test(w) ? '' : '.'); };
const numbers = () => N.find(S.text).flatMap((l) => l.numbers);

async function open(file) {
  if (S.text !== S.saved && !confirm(`${S.file} has changes that aren't saved. Leave them?`)) { $('file').value = S.file; return; }
  try {
    const {text, stamp} = await ask('module/' + file);
    Object.assign(S, {file, text, saved: text, stamp, knobs: {}, was: [], real: [], pick: null, moment: 0, about: null, ours: new Map()});
  } catch (e) { tell(e.message); return; }
  $('file').value = file;
  try { localStorage.setItem('file', file); } catch { /* it opens the first one next time */ }
  tell('');
  draw_numbers(); draw_text(); draw_recordings();
  await play();
  await recordings();
}
async function save() {
  try {
    if (!S.text.endsWith('\n')) S.text += '\n';
    const {stamp} = await ask('module/' + S.file, {method: 'PUT', body: {text: S.text, stamp: S.stamp}});
    S.stamp = stamp; S.saved = S.text;
    marks(); tell('');
    return true;
  } catch (e) { tell(e.message); return false; }
}
$('file').addEventListener('change', () => open($('file').value));
$('save').addEventListener('click', save);
addEventListener('beforeunload', (e) => { if (S.text !== S.saved) e.preventDefault(); });

// Every change to the file comes through here.
function change(text, {keep = true, from = ''} = {}) {
  if (text === S.text) return;
  if (keep) S.was.push(S.text);
  S.text = text;
  if (from !== 'number') draw_numbers();
  if (from !== 'text') draw_text();
  marks(); play(); if ($('auto').checked) send_soon();
}
$('undo').addEventListener('click', () => { if (S.was.length) change(S.was.pop(), {keep: false}); });
$('text').addEventListener('input', settled(() => change($('text').value, {from: 'text'}), 350));
const draw_text = () => { if ($('text').value !== S.text) $('text').value = S.text; };

function marks() {
  $('save').disabled = S.text === S.saved;
  $('undo').disabled = !S.was.length;
  document.title = (S.text === S.saved ? '' : '• ') + 'MAGPIE dev harness';
  const first = N.find(S.saved).flatMap((l) => l.numbers), now = numbers();
  document.querySelectorAll('#numbers .row').forEach((r, i) => { const same = first.length === now.length && first[i]?.value === now[i]?.value; r.classList.toggle('moved', !same); });
}

function draw_numbers() {
  let which = 0;
  $('numbers').replaceChildren(...N.find(S.text).map((l) => {
    const code = el('code'), marks_ = [], box = el('div', {className: 'line'});
    box.dataset.has = (l.code + ' ' + l.about).toLowerCase();
    if (l.about) box.append(el('p', {textContent: l.about}));
    const base = l.numbers[0].at - l.code.indexOf(l.numbers[0].text, l.code.indexOf('='));
    let at = 0;
    for (const n of l.numbers) { const m = el('mark', {textContent: n.text}); code.append(l.code.slice(at, n.at - base), m); at = n.end - base; marks_.push(m); }
    code.append(l.code.slice(at));
    box.append(code);
    l.numbers.forEach((n, i) => {
      const me = which++, [lo, hi] = N.range(n.value), id = 'n' + me;
      const slide = el('input', {type: 'range', min: 0, max: 1000, step: 1, id, value: (n.value - lo) / (hi - lo) * 1000}), type = el('input', {type: 'number', step: 'any', value: n.text, ariaLabel: `${l.name}, ${n.text}`});
      const fit = el('button', {type: 'button', textContent: 'Fit', ariaLabel: `Fit ${l.name}, ${n.text}`});
      let before = null;
      const to = (v, done) => {
        const cur = numbers()[me];
        if (!cur || !Number.isFinite(v)) return;
        if (before === null) before = S.text;
        const next = N.put(S.text, cur, v);
        change(next, {keep: false, from: 'number'});
        marks_[i].textContent = numbers()[me].text;
        if (done) { if (before !== S.text) S.was.push(before); before = null; marks(); }
      };
      slide.addEventListener('input', () => { const v = lo + (hi - lo) * slide.value / 1000; type.value = N.tidy(v); to(v); });
      slide.addEventListener('change', () => to(+type.value, true));
      type.addEventListener('change', () => { slide.value = (+type.value - lo) / (hi - lo) * 1000; to(+type.value, true); });
      fit.addEventListener('click', () => fit_one(me, lo, hi, fit, l.name));
      const row = el('div', {className: 'row'}, el('label', {htmlFor: id, textContent: n.text}), slide, type, fit);
      row.addEventListener('focusin', () => marks_[i].classList.add('on')); row.addEventListener('focusout', () => marks_[i].classList.remove('on'));
      row.addEventListener('pointerenter', () => marks_[i].classList.add('on')); row.addEventListener('pointerleave', () => marks_[i].classList.remove('on'));
      box.append(row);
    });
    return box;
  }));
  sift(); marks(); can_fit();
}
const sift = () => { const s = $('find').value.trim().toLowerCase(); document.querySelectorAll('.line').forEach((l) => { l.hidden = !l.dataset.has.includes(s); }); };
$('find').addEventListener('input', sift);
const can_fit = () => { const on = S.real.some((r) => r.use && r.m); document.querySelectorAll('#numbers button').forEach((b) => { b.disabled = !on; b.title = on ? '' : 'Add a recording first'; }); };

async function fit_one(which, lo, hi, b, name) {
  const real = S.real.filter((r) => r.use && r.m).map((r) => ({note: r.note, hit: r.hit, held: r.held, seconds: r.seconds, measured: r.m})), was = S.text;
  document.querySelectorAll('#numbers button').forEach((q) => { q.disabled = true; });
  b.textContent = '…';
  tell(`Trying values for ${name}…`);
  try {
    const f = await work('fit', {which, lo, hi, real});
    if (S.text !== was) tell('The file changed while that was running, so nothing was done with it.');
    else if (f.after < f.before - 0.005) {
      const old = numbers()[which].text;
      change(N.put(S.text, numbers()[which], f.value));
      tell(`${name}: ${old} is now ${N.tidy(f.value)}. It's ${f.after.toFixed(2)} dB away on average, and was ${f.before.toFixed(2)}. Undo puts it back.`);
    } else tell(`${name}: nothing nearby is closer than what it has.`);
  } catch (e) { tell(e.message); }
  draw_numbers();
}

function draw_knobs() {
  if (!S.about || S.about.wrong) return;
  const names = S.about.knobs.map((k) => k.name).join();
  if ($('knobs').dataset.for === S.file + names + S.text.split('\n').filter((l) => /^\s*(knob|choice|set)\b/.test(l)).join()) return;
  $('knobs').dataset.for = S.file + names + S.text.split('\n').filter((l) => /^\s*(knob|choice|set)\b/.test(l)).join();
  $('knobs').replaceChildren(...S.about.knobs.map((k, i) => {
    const id = 'k' + i, set = (v) => { S.knobs[k.name] = v; play(); if ($('auto').checked) send_soon(); };
    if (k.names) {
      const s = el('select', {id}, ...k.names.map((n, v) => el('option', {value: v, textContent: n})));
      s.value = k.value;
      s.addEventListener('change', () => set(+s.value));
      return el('div', {className: 'row'}, el('label', {htmlFor: id, textContent: k.name}), s);
    }
    const log = k.lo > 0 && k.hi / k.lo > 30, place = (v) => (log ? Math.log(v / k.lo) / Math.log(k.hi / k.lo) : (v - k.lo) / (k.hi - k.lo)) * 1000, value = (p) => (log ? k.lo * (k.hi / k.lo) ** (p / 1000) : k.lo + (k.hi - k.lo) * p / 1000);
    const r = el('input', {type: 'range', id, min: 0, max: 1000, value: place(k.value)}), o = el('output', {textContent: k.text});
    r.addEventListener('input', () => { set(+value(+r.value).toPrecision(5)); });
    k.show = o;
    S.show ??= {}; S.show[k.name] = o;
    return el('div', {className: 'row'}, el('label', {htmlFor: id, textContent: k.name}), r, o);
  }));
}

// Plays the file again for every recording, or one note if there are none. Only the newest change matters.
let busy = false, again = false;
const PLAIN = {name: null, note: 0, hit: 0.8, held: 1.5, seconds: 2.5};
async function play() {
  if (busy) { again = true; return; }
  busy = true;
  do {
    again = false;
    const file = S.file, notes = S.real.length ? S.real : [PLAIN];
    try {
      const got = await work('play', {notes: notes.map(({note, hit, held, seconds}) => ({note, hit, held, seconds}))});
      if (file !== S.file) continue;
      if (got.about.wrong) { tell(in_words(`${got.about.line} · ${got.about.wrong}`)); continue; }
      if (/^Line \d/.test($('wrong').textContent)) tell('');
      S.about = got.about;
      draw_knobs();
      for (const k of S.about.knobs) if (S.show?.[k.name]) S.show[k.name].textContent = k.text;
      notes.forEach((r, i) => { S.ours.set(r.name, got.sounds[i]); if (r.m) r.c = M.compare(r.m, r.o = M.measure(got.sounds[i], r.m.what, M.hzOf(r.note))); });
      scores(); draw_results();
    } catch (e) { tell(e.message); }
  } while (again);
  busy = false;
}

function send_file() {
  const all = S.file + '\n' + Object.entries(S.knobs).map(([k, v]) => `${k}=${v}\n`).join('') + '\n' + S.text;
  if (showing === 'here' && here) {
    const b = new TextEncoder().encode(S.file + '\n' + S.text), x = here.x;
    if (b.length > 40000) return;
    new Uint8Array(x.memory.buffer, x.magpie_typed(), b.length).set(b);
    const p = x.magpie_module(b.length), m = new Uint8Array(x.memory.buffer); let e = p; while (m[e]) e++;
    const wrong = new TextDecoder().decode(m.slice(p, e));
    tell(wrong ? in_words(wrong) : '');
  } else if (linked) toUnit('m', new TextEncoder().encode(all));
}
const send_soon = settled(send_file, 200);
$('send').addEventListener('click', send_file);

/* ------------------------------------------------------------ recordings */

const speakers = {ctx: null, now: []};
async function decode(bytes) {
  const b = await new OfflineAudioContext(1, 1, M.RATE).decodeAudioData(bytes), x = new Float32Array(Math.min(b.length, M.RATE * 12));
  for (let c = 0; c < b.numberOfChannels; c++) { const d = b.getChannelData(c); for (let i = 0; i < x.length; i++) x[i] += d[i] / b.numberOfChannels; }
  return x;
}
const drum = () => S.file.endsWith('.drm');
function again_measured(r) {
  const nominal = M.hzOf(r.note), real = r.hz && Math.abs(M.noteOf(r.hz) - r.note) < 0.6 ? r.hz : nominal;
  r.m = M.measure(r.x, drum() ? 'drum' : 'synth', real);
  r.cents = drum() || !r.hz || real === nominal ? null : Math.round(1200 * Math.log2(r.hz / nominal));
}
async function recordings() {
  const file = S.file;
  let got;
  try { got = await ask('recordings/' + file); } catch (e) { tell(e.message); return; }
  for (const name of got.files) {
    if (file !== S.file) return;
    const old = S.real.find((r) => r.name === name);
    if (old) continue;
    try {
      const x = await decode(await ask(`recordings/${file}/${encodeURIComponent(name)}`)), hz = drum() ? null : M.pitch(x), left = (x.length - M.onset(x)) / M.RATE;
      const r = {name, x, hz, note: hz ? Math.min(60, Math.max(-36, Math.round(M.noteOf(hz)))) : 0, hit: 0.8, use: true, seconds: Math.min(8, Math.max(0.3, +left.toFixed(2))), ...got.notes[name]};
      r.held ??= r.seconds;
      again_measured(r);
      S.real.push(r);
    } catch { tell(`I couldn't read ${name} as a sound.`); }
  }
  if (file !== S.file) return;
  S.pick ??= S.real[0]?.name ?? null;
  draw_recordings(); can_fit(); play();
}
async function add(files) {
  const file = S.file;
  for (const f of files) {
    const name = f.name.replace(/[^\w .()#+-]/g, '_');
    try { await ask(`recordings/${file}/${encodeURIComponent(name)}`, {method: 'PUT', body: f}); S.real = S.real.filter((r) => r.name !== name); }
    catch (e) { tell(`${f.name}: ${e.message}`); }
  }
  recordings();
}
const keep_notes = settled(() => ask(`recordings/${S.file}/notes`, {method: 'PUT', body: Object.fromEntries(S.real.map((r) => [r.name, {note: r.note, hit: r.hit, held: r.held, use: r.use}]))}).catch((e) => tell(e.message)), 400);
$('files').addEventListener('change', (e) => { add([...e.target.files]); e.target.value = ''; });
for (const w of ['dragover', 'dragenter']) $('drop').addEventListener(w, (e) => { e.preventDefault(); $('drop').classList.add('over'); });
$('drop').addEventListener('dragleave', () => $('drop').classList.remove('over'));
$('drop').addEventListener('drop', (e) => { e.preventDefault(); $('drop').classList.remove('over'); add([...e.dataTransfer.files]); });

function draw_recordings() {
  $('recordings').replaceChildren(...S.real.map((r) => {
    const box = el('div', {className: 'take'}), pick = el('button', {type: 'button', className: 'name', textContent: r.name, title: r.name});
    box.dataset.name = r.name;
    pick.addEventListener('click', () => { S.pick = r.name; S.moment = 0; scores(); draw_results(); });
    const changed = () => { again_measured(r); keep_notes(); play(); can_fit(); };
    const note = el('select', {}, ...Array.from({length: 97}, (_, i) => el('option', {value: i - 36, textContent: M.nameOf(i - 36)})));
    note.value = r.note; note.addEventListener('change', () => { r.note = +note.value; changed(); });
    const number = (k, step, max, times = 1) => { const n = el('input', {type: 'number', min: 0, max, step, value: +(r[k] * times).toFixed(2)}); n.addEventListener('change', () => { if (n.value !== '' && +n.value >= 0) { r[k] = Math.min(max, +n.value) / times; changed(); } }); return n; };
    const use = el('input', {type: 'checkbox', checked: r.use}); use.addEventListener('change', () => { r.use = use.checked; changed(); });
    box.append(pick, ...(drum() ? [] : [el('label', {textContent: 'Note'}, note)]), el('label', {textContent: 'How hard, %'}, number('hit', 5, 100, 100)), ...(drum() ? [] : [el('label', {textContent: 'Held, s'}, number('held', 0.1, 12))]), el('label', {className: 'tick'}, use, 'Fit to it'));
    return box;
  }));
  scores(); draw_results();
}
function scores() {
  document.querySelectorAll('.take').forEach((b) => {
    const r = S.real.find((q) => q.name === b.dataset.name), n = b.querySelector('.name');
    b.classList.toggle('on', r.name === S.pick);
    n.setAttribute('aria-pressed', r.name === S.pick);
    n.textContent = r.name + (r.c ? ` · ${r.c.tone.toFixed(1)} dB` : '');
  });
}

/* ------------------------------------------------------------ the scopes */

const W = 640, svg = (h, inside, label) => `<svg viewBox="0 0 ${W} ${h}" role="img" aria-label="${label}">${inside}</svg>`;
const path = (pts) => pts.map(([x, y], i) => `${i ? 'L' : 'M'}${x.toFixed(1)},${y.toFixed(1)}`).join('');
const signed = (v) => (v > 0 ? '+' : v < 0 ? '−' : '') + Math.abs(v).toFixed(1);

function draw_results() {
  const r = S.real.find((q) => q.name === S.pick), c = r?.c;
  $('results').hidden = !c;
  if (!c) return;
  const is_drum = r.m.what === 'drum', t = Math.min(S.moment, c.levels.length - 1), row = c.levels[t], seconds = r.m.moments[t];
  const word = c.tone < 3 ? 'Very close.' : c.tone < 7 ? 'Close, but you could tell them apart.' : 'Some way off.';
  const says = `<b>${c.tone.toFixed(1)} dB</b> away on average, ${is_drum ? 'over the pitches in it' : 'for each overtone'}, and <b>${c.fades.toFixed(1)} dB</b> as it fades. ${word}` + (r.cents === null || Math.abs(r.cents) < 3 ? '' : ` The recording is ${Math.abs(r.cents)} cents ${r.cents < 0 ? 'flat' : 'sharp'}.`);
  if ($('score').innerHTML !== says) $('score').innerHTML = says;
  if ($('moments').dataset.for !== r.name + t + c.levels.length) {
    $('moments').dataset.for = r.name + t + c.levels.length;
    const had = $('moments').contains(document.activeElement);
    $('moments').replaceChildren(...r.m.moments.map((s, i) => { const b = el('button', {type: 'button', textContent: s === 0 ? 'the hit' : `${s} s`, onclick: () => { S.moment = i; draw_results(); }}); b.setAttribute('aria-pressed', i === t); return b; }));
    if (had) $('moments').children[t].focus();
  }
  $('tonecap').textContent = (is_drum ? 'How loud each pitch is' : 'How loud each overtone is') + (seconds ? `, ${seconds} seconds in` : '') + '. The number is how far off MAGPIE is, in dB';
  const top = Math.max(...row.map((v) => v.real ?? -200)), H = 190, w = W / row.length, high = (v) => Math.max(1, (Math.max(-60, v - top) + 60) * 2.5);
  const label = (k) => (is_drum ? (k % 3 ? '' : M.THIRDS[k] < 950 ? Math.round(M.THIRDS[k]) : (M.THIRDS[k] / 1000).toFixed(1).replace('.0', '') + 'k') : k ? `×${k + 1}` : 'note');
  $('tone').innerHTML = svg(H, row.map((v, k) => {
    const a = v.real === null ? 0 : high(v.real), b = v.ours === null ? 0 : high(v.ours), q = v.counts ? '' : ' quiet';
    return `<rect class="r${q}" x="${k * w + 3}" y="${H - 18 - a}" width="${w / 2 - 4}" height="${a}"/><rect class="o${q}" x="${k * w + w / 2}" y="${H - 18 - b}" width="${w / 2 - 4}" height="${b}"/>` +
      (v.counts && !is_drum && Math.abs(v.diff) >= 0.5 ? `<text class="d" x="${k * w + w / 2 - 0.5}" y="${Math.max(10, H - 22 - Math.max(a, b))}" text-anchor="middle">${signed(Math.round(v.diff))}</text>`.replace('.0<', '<') : '') + `<text x="${k * w + w / 2}" y="${H - 5}" text-anchor="middle">${label(k)}</text>`;
  }).join(''), `${is_drum ? 'Pitches' : 'Overtones'} of the recording and of MAGPIE, side by side. They're in the table below.`);
  // the wave: a few turns of it, slid to where the two match best
  const ours = S.ours.get(r.name), span = Math.min(4096, Math.round(is_drum ? 1800 : M.RATE / M.hzOf(r.note) * 4)), a0 = r.m.start + Math.round(seconds * M.RATE), b0 = r.o.start + Math.round(seconds * M.RATE), most = is_drum ? 200 : Math.ceil(M.RATE / M.hzOf(r.note));
  let slide = 0, best = -Infinity;
  for (let d = 0; d < most; d++) { let s = 0; for (let i = 0; i < span; i += 2) s += (r.x[a0 + i] || 0) * (ours[b0 + i + d] || 0); if (s > best) { best = s; slide = d; } }
  const cut = (x, from) => Array.from({length: 401}, (_, i) => x[from + Math.round(i / 400 * span)] || 0), A = cut(r.x, a0), O = cut(ours, b0 + slide), peak = (v) => Math.max(1e-6, ...v.map(Math.abs)), at = (v) => { const p = peak(v); return path(v.map((y, i) => [i / 400 * W, 75 - y / p * 64])); };
  $('wave').innerHTML = svg(150, `<line class="grid" x1="0" x2="${W}" y1="75" y2="75"/><path class="rl" d="${at(A)}"/><path class="ol" d="${at(O)}"/>`, 'The recording’s wave as a wide line, with MAGPIE’s as a thin line on top.');
  // the fade
  const n = Math.min(r.m.fade.length, 800), hi = Math.max(...r.m.fade), y = (v) => 8 + Math.min(60, Math.max(0, hi - v)) * 2.1, x = (i) => 28 + i / n * (W - 28), every = n > 400 ? 100 : n > 150 ? 50 : 10;
  let grid = '';
  for (const d of [0, 20, 40, 60]) grid += `<line class="grid" x1="28" x2="${W}" y1="${y(hi - d)}" y2="${y(hi - d)}"/><text x="0" y="${y(hi - d) + 4}">${d ? '−' + d : 0}</text>`;
  for (let i = 0; i < n; i += every) grid += `<text x="${x(i)}" y="150">${i / 100}${i ? '' : ' s'}</text>`;
  $('fade').innerHTML = svg(154, grid + `<path class="rl" d="${path(r.m.fade.slice(0, n).map((v, i) => [x(i), y(v)]))}"/><path class="ol" d="${path(r.o.fade.slice(0, n).map((v, i) => [x(i), y(v - c.lift)]))}"/>`, `How loud each is as the note fades, from 0 to ${(n / 100).toFixed(1)} seconds.`);
  const head = `<tr><th scope="col">${is_drum ? 'Pitch' : 'Overtone'}</th><th scope="col">Recording</th><th scope="col">MAGPIE</th><th scope="col">Difference</th></tr>`;
  $('table').innerHTML = `<table>${head}${row.map((v, k) => `<tr><th scope="row">${is_drum ? Math.round(M.THIRDS[k]) + ' Hz' : k ? k + 1 + ' × the note' : 'the note'}</th><td>${v.real === null ? '' : signed(v.real - top)}</td><td>${v.ours === null ? '' : signed(v.ours - top)}</td><td>${v.counts ? signed(v.diff) : 'too quiet'}</td></tr>`).join('')}</table>`;
}

document.querySelectorAll('[data-hear]').forEach((b) => b.addEventListener('click', () => {
  const r = S.real.find((q) => q.name === S.pick), ctx = speakers.ctx ??= new AudioContext();
  ctx.resume();
  speakers.now.forEach((s) => s.stop()); speakers.now = [];
  let top = 0; for (const v of r.x) top = Math.max(top, Math.abs(v));
  const real = [r.x, r.m.start, 0.7 / top], ours = [S.ours.get(r.name), r.o.start, 0.7 / top * 10 ** (-r.c.lift / 20)];
  let when = ctx.currentTime + 0.03;
  for (const [x, start, gain] of {ours: [ours], real: [real], both: [ours, real]}[b.dataset.hear]) {
    const buf = ctx.createBuffer(1, x.length, M.RATE), s = ctx.createBufferSource(), g = ctx.createGain();
    buf.copyToChannel(x, 0); s.buffer = buf; g.gain.value = Math.min(gain, 20); s.connect(g).connect(ctx.destination);
    const long = Math.min(b.dataset.hear === 'both' ? 2 : 8, (x.length - start) / M.RATE);
    s.start(when, start / M.RATE, long); when += long + 0.25; speakers.now.push(s);
  }
}));

/* ------------------------------------------------------------ start */

(async () => {
  try {
    const all = await ask('everything');
    $('ssh').value = all.pretend ? 'a pretend MPC Sample' : all.ssh;
    $('ssh').readOnly = all.pretend;
    $('file').append(...all.modules.map((m) => el('option', {value: m, textContent: m})));
    listen();
    if (all.job) watch_job();
    let last = null;
    try { last = localStorage.getItem('file'); } catch { /* the first one, then */ }
    await open(all.modules.includes(last) ? last : all.modules.includes('tines.syn') ? 'tines.syn' : all.modules[0]);
  } catch (e) { $('about').textContent = e.message; }
})();
}
