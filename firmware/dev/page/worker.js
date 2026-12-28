// MAGPIE's own code, compiled for the browser, playing one note at a time. In a worker, so the page never waits for it.
importScripts('wasi.js', 'measure.js', 'numbers.js');
let x = null;
const ready = (async () => {
  const bytes = await (await fetch('magpie.wasm')).arrayBuffer();
  const {instance} = await WebAssembly.instantiate(bytes, {wasi_snapshot_preview1: magpieWasi(() => x.memory)});
  x = instance.exports;
  x._initialize();
})();

function load(file, text, knobs) {
  const all = new TextEncoder().encode(file + '\n' + Object.entries(knobs).map(([k, v]) => `${k}=${v}\n`).join('') + '\n' + text);
  if (all.length > 80000) return {line: 0, wrong: 'THE FILE IS TOO LONG'};
  const at = x.dev_text();
  new Uint8Array(x.memory.buffer, at, all.length).set(all);
  const back = x.dev_load(all.length), m = new Uint8Array(x.memory.buffer);
  let e = back;
  while (m[e]) e++;
  return JSON.parse(new TextDecoder().decode(m.slice(back, e)));
}
function play(note, hit, held, seconds) {
  const n = x.dev_play(note, hit, held, seconds);
  return new Float32Array(x.memory.buffer, x.dev_sound(), n).slice();
}

const jobs = {
  // each note: {note, hit, held, seconds}
  play({file, text, knobs, notes}) {
    const about = load(file, text, knobs);
    return {about, sounds: about.wrong ? [] : notes.map((n) => play(n.note, n.hit, n.held, n.seconds))};
  },
  // Tries one number at 21 places between lo and hi, then closer in, and keeps whichever is nearest to the recordings.
  fit({file, text, knobs, which, lo, hi, real}) {
    const score = (v) => {
      const n = Numbers.find(text).flatMap((l) => l.numbers)[which];
      const about = load(file, Numbers.put(text, n, v), knobs);
      if (about.wrong) return Infinity;
      let sum = 0;
      for (const r of real) sum += Measure.compare(r.measured, Measure.measure(play(r.note, r.hit, r.held, r.seconds), r.measured.what, Measure.hzOf(r.note))).total;
      return sum / real.length;
    };
    const was = Numbers.find(text).flatMap((l) => l.numbers)[which].value;
    let best = {v: was, s: score(was)};
    const first = best.s;
    for (let pass = 0; pass < 3; pass++) {
      const step = (hi - lo) / 20;
      for (let i = 0; i <= 20; i++) { const v = +Numbers.tidy(lo + step * i), s = score(v); if (s < best.s - 1e-6) best = {v, s}; }
      lo = Math.max(0, best.v - step); hi = best.v + step;
    }
    return {value: best.v, before: first, after: best.s};
  },
};
self.onmessage = async ({data: {id, job, ...ask}}) => {
  try {
    await ready;
    const answer = jobs[job](ask);
    self.postMessage({id, answer}, answer.sounds ? answer.sounds.map((s) => s.buffer) : []);
  } catch (e) { self.postMessage({id, trouble: e.message || String(e)}); }
};
