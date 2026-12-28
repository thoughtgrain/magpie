// MAGPIE's own code, compiled for the browser, playing one note at a time. In a worker, so the page never waits for it.
//
// A sound is {file, text, changes}. For one written as a file, text is all of it. For one of the C++ engines, file is its
// name, text is empty, and changes has the numbers that aren't what the code says: {which: value}. preset is the text of a
// preset to play it with, if there is one.
importScripts('wasi.js', 'measure.js', 'numbers.js', 'presets.js');
let x = null, plain = null;
const ready = (async () => {
  const bytes = await (await fetch('magpie.wasm')).arrayBuffer();
  const {instance} = await WebAssembly.instantiate(bytes, {wasi_snapshot_preview1: magpieWasi(() => x.memory)});
  x = instance.exports;
  x._initialize();
  plain = table().slice();
})();
const table = () => new Float32Array(x.memory.buffer, x.dev_numbers(), x.dev_number_count());

function load({file, text, changes, preset}, knobs) {
  const now = table();
  now.set(plain);
  for (const [i, v] of Object.entries(changes)) now[i] = v;
  const all = new TextEncoder().encode(file + '\n' + (preset ? Presets.settings_only(preset).map((l) => '|' + preset.split('\n')[l.at] + '\n').join('') : '') + Object.entries(knobs).map(([k, v]) => `${k}=${v}\n`).join('') + '\n' + text);
  if (all.length > 80000) return {line: 0, wrong: 'THE FILE IS TOO LONG'};
  const at = x.dev_text();
  new Uint8Array(x.memory.buffer, at, all.length).set(all);
  const back = x.dev_load(all.length), m = new Uint8Array(x.memory.buffer);
  let e = back;
  while (m[e]) e++;
  return JSON.parse(new TextDecoder().decode(m.slice(back, e)));
}
function play(n) {
  if (n.dry) { const at = x.dev_dry(n.dry.length); new Float32Array(x.memory.buffer, at, n.dry.length).set(n.dry); }
  const count = x.dev_play(n.note, n.hit, n.held, n.seconds);
  return new Float32Array(x.memory.buffer, x.dev_sound(), count).slice();
}
// STRIKE has eight drums, and its knobs are for the one that's picked. DRUM goes first, or the others would turn the wrong ones.
const knobs_for = (n, knobs) => (n.drum === undefined ? knobs : {DRUM: n.drum, ...Object.fromEntries(Object.entries(knobs).filter(([k]) => k !== 'DRUM'))});
function all_of(sound, knobs, notes) {
  let about = null, key = null;
  const sounds = [];
  for (const n of notes) {
    const k = knobs_for(n, knobs), id = JSON.stringify(k);
    if (id !== key) { about = load(sound, k); key = id; }
    if (about.wrong) return {about, sounds: []};
    sounds.push(play(n));
  }
  return {about, sounds};
}
const with_number = (sound, which, v) => (sound.text
  ? {...sound, text: Numbers.put(sound.text, Numbers.find(sound.text).flatMap((l) => l.numbers)[which], v)}
  : {...sound, changes: {...sound.changes, [which]: v}});

const jobs = {
  play({sound, knobs, notes}) { return all_of(sound, knobs, notes); },
  // Tries one number at 21 places between lo and hi, then closer in, and keeps whichever is nearest to the recordings.
  fit({sound, knobs, which, value, lo, hi, notes, real}) {
    const score = (v) => {
      const {about, sounds} = all_of(with_number(sound, which, v), knobs, notes);
      if (about.wrong) return Infinity;
      return sounds.reduce((s, o, i) => s + Measure.compare(real[i], Measure.measure(o, real[i].what, real[i].ours)).total, 0) / real.length;
    };
    let best = {v: value, s: score(value)};
    const first = best.s;
    for (let pass = 0; pass < 3; pass++) {
      const step = (hi - lo) / 20;
      for (let i = 0; i <= 20; i++) { const v = +Numbers.tidy(lo + step * i), s = score(v); if (s < best.s - 1e-6) best = {v, s}; }
      lo = Math.max(0, best.v - step); hi = best.v + step;
    }
    return {value: best.v, before: first, after: best.s};
  },
  // How much each of these numbers changes what you're hearing now: 0 for not at all. Each is moved by a tenth.
  weigh({sound, knobs, note, numbers}) {
    const one = (s) => all_of(s, knobs, [note]).sounds[0], far = (a, b) => { let d = 0, t = 0; for (let i = 0; i < a.length; i += 2) { d += Math.abs(a[i] - b[i]); t += Math.abs(a[i]); } return d / (t || 1); };
    const plainly = one(sound);
    if (!plainly) return {weights: numbers.map(() => 1)};
    const noise = far(plainly, one(sound));  // some sounds are never the same twice
    return {weights: numbers.map(({which, value}) => { const o = one(with_number(sound, which, value ? value * 1.1 : 0.1)); return o ? Math.max(0, far(plainly, o) - noise * 1.15) : 1; })};
  },
};
self.onmessage = async ({data: {id, job, ...ask}}) => {
  try {
    await ready;
    const answer = jobs[job](ask);
    self.postMessage({id, answer}, answer.sounds ? answer.sounds.map((s) => s.buffer) : []);
  } catch (e) { self.postMessage({id, trouble: e.message || String(e)}); }
};
