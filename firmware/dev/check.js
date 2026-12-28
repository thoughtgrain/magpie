// Checks the harness's measuring against sounds whose answers are known, and that its copy of MAGPIE plays every file.
//   node dev/check.js      from firmware/, after make dev-web
const fs = require('fs'), path = require('path'), vm = require('vm');
const here = __dirname, root = path.join(here, '..');
require('./page/measure.js'); require('./page/numbers.js'); require('./page/presets.js'); require('./page/names.js');
const M = globalThis.Measure, N = globalThis.Numbers, P = globalThis.Presets;
let bad = 0;
const check = (ok, what) => { if (!ok) { bad++; console.log('✕', what); } };
const near = (a, b, by, what) => check(Math.abs(a - b) <= by, `${what}: ${a} should be ${b}`);
const tone = (hz, levels, seconds, half = 0.5, start = 0.1) => {  // overtones at these levels in dB, halving every `half` seconds
  const x = new Float32Array(M.RATE * seconds);
  for (let i = Math.round(start * M.RATE); i < x.length; i++) {
    const t = i / M.RATE - start;
    levels.forEach((l, k) => { if (l !== null) x[i] += 0.2 * 10 ** (l / 20) * Math.sin(2 * Math.PI * hz * (k + 1) * t + k) * 0.5 ** (t / half); });
  }
  return x;
};
const levels = [0, -6, -20, -13, null, -30, -38];
for (const hz of [41.2, 82.4, 130.8, 261.6, 440, 1046.5]) {
  const x = tone(hz, levels, 3);
  near(M.pitch(x) / hz, 1, 0.003, `pitch of ${hz}`);
  const o = M.overtones(x, M.onset(x) + 2205, hz);
  levels.forEach((l, k) => { if (l !== null) near(o[k] - o[0], l, 0.35, `${hz} Hz, overtone ${k + 1}`); });
}
check(M.pitch(Float32Array.from({length: 44100}, () => Math.random() - 0.5)) === null, 'noise has no pitch');
{ // the same sound at another level is no different, and a known change is found
  const a = M.measure(tone(220, levels, 3), 'synth', 220), quiet = M.measure(tone(220, levels, 3).map((v) => v * 0.2), 'synth', 220);
  const same = M.compare(a, quiet);
  near(same.total, 0, 0.02, 'the same sound, quieter');
  const more = [...levels]; more[1] += 9;
  const c = M.compare(a, M.measure(tone(220, more, 3), 'synth', 220));
  near(c.levels[0][1].diff - c.levels[0][0].diff, 9, 0.3, 'an overtone turned up by 9 dB');
  const f = M.compare(a, M.measure(tone(220, levels, 3, 0.25), 'synth', 220));
  check(f.fades > 4, 'a shorter note fades differently');
  const short = M.compare(a, M.measure(tone(220, levels, 3, 0.04).map((v) => v * 0.5), 'synth', 220), true);
  near(short.loud, -6.5, 1, 'how much quieter a shorter note at half the level begins');
  near(short.tone, 0, 0.6, 'a shorter note has the same tone');
  check(short.fades > 20 && short.fades <= 45, `and fades much sooner (${short.fades})`);
}
{ // finding the numbers, and putting them back
  const text = '# How bright\nbright = 0.12 + voice * 0.0072  # not 5\nknob A 1 to 9 start 3\nchoice E 1/16, 1/8 start 1/8\nx2 = sine(2.5 * note) ^ .5\n';
  const all = N.find(text).flatMap((l) => l.numbers);
  check(all.map((n) => n.text).join() === '0.12,0.0072,2.5,.5', 'which numbers: ' + all.map((n) => n.text));
  check(N.put(text, all[1], 0.01).includes('voice * 0.01  # not 5'), 'putting one back');
  check(N.find(text)[0].about === 'How bright', 'the comment above');
  for (const [v, s] of [[1.70001, '1.7'], [0.0000123, '0.0000123'], [12345.6, '12350'], [0, '0']]) check(N.tidy(v) === s, `tidy ${v}: ${N.tidy(v)}`);
}
(async () => {
  const ctx = vm.createContext({console, performance, TextDecoder, TextEncoder, BigInt, crypto: globalThis.crypto, WebAssembly});
  vm.runInContext(fs.readFileSync(path.join(root, 'web/wasi.js'), 'utf8') + ';this.magpieWasi = magpieWasi', ctx);
  let x = null;
  const {instance} = await WebAssembly.instantiate(fs.readFileSync(path.join(root, 'build/dev/web/magpie.wasm')), {wasi_snapshot_preview1: ctx.magpieWasi(() => x.memory)});
  x = instance.exports; x._initialize();
  const load = (file, text, before = '') => {
    const b = new TextEncoder().encode(file + '\n' + before + '\n' + text);
    new Uint8Array(x.memory.buffer, x.dev_text(), b.length).set(b);
    const p = x.dev_load(b.length), m = new Uint8Array(x.memory.buffer); let e = p; while (m[e]) e++;
    return JSON.parse(new TextDecoder().decode(m.slice(p, e)));
  };
  const play = (...a) => { const n = x.dev_play(...a); return new Float32Array(x.memory.buffer, x.dev_sound(), n).slice(); };
  let files = 0, numbers = 0;
  for (const f of fs.readdirSync(path.join(root, 'modules')).filter((n) => /\.(syn|efx|drm)$/.test(n))) {
    const text = fs.readFileSync(path.join(root, 'modules', f), 'utf8'), about = load(f, text);
    if (about.wrong) { check(/ONLY SETS UP/.test(about.wrong), `${f}: ${about.wrong}`); continue; }
    files++;
    const at = x.dev_dry(22050);  // something for the effects to work on
    new Float32Array(x.memory.buffer, at, 22050).set(Float32Array.from({length: 22050}, (_, i) => Math.sin(i * 0.05) * Math.exp(-i / 6000) * 0.6));
    const s = play(0, 0.8, 0.8, 1.5);
    let top = 0; for (const v of s) top = Math.max(top, Math.abs(v));
    check(/^sample /m.test(text) || top > 0.005, `${f} makes no sound (${top})`);
    check(s.every(Number.isFinite), `${f} isn't finite`);
    for (const n of N.find(text).flatMap((l) => l.numbers)) { numbers++; check(text.slice(n.at, n.end) === n.text, `${f}: ${n.text}`); check(!load(f, N.put(text, n, n.value || 0.5)).wrong, `${f}: putting ${n.text} back broke it`); }
  }
  { // the C++ engines: each one plays, and the numbers found in it are the ones that are played
    const built = JSON.parse(fs.readFileSync(path.join(root, 'build/dev/web/numbers.json'), 'utf8')), table = () => new Float32Array(x.memory.buffer, x.dev_numbers(), x.dev_number_count());
    check(built.values.length === x.dev_number_count(), 'the table is as long as it should be');
    const plain = table().slice(), dry = Float32Array.from({length: 22050}, (_, i) => Math.sin(i * 0.04) * Math.exp(-i / 6000) * 0.6);
    for (const id of built.engines) {
      const about = load(id, '');
      check(!about.wrong, `${id}: ${about.wrong}`);
      const go = () => { load(id, ''); const at = x.dev_dry(dry.length); new Float32Array(x.memory.buffer, at, dry.length).set(dry); return play(0, 0.8, 0.5, 1); };
      const was = go();
      let top = 0; for (const v of was) top = Math.max(top, Math.abs(v));
      check(top > 0.005 && was.every(Number.isFinite), `${id} makes no sound`);
      table().set(plain.map((v) => v * 1.2));
      const now = go();
      table().set(plain);
      if (id !== 'eq' && id !== 'paraeq') check(now.some((v, i) => Math.abs(v - was[i]) > 1e-4), `${id}: its numbers change nothing`);
    }
    numbers += built.values.length; files += built.engines.length;
  }
  let presets = 0;
  { // the presets: every file comes back out as it went in, and every preset is one MAGPIE takes, and can be heard
    const dir = path.join(root, 'presets'), dry = Float32Array.from({length: 44100}, (_, i) => Math.sin(i * 0.04) * Math.exp(-(i % 11025) / 3000) * 0.6);
    const one = 'name A\nis KEYS\nset TABLE A GLASS  # why\ndrum 2\nset TUNE 3\n\n# next\n';
    check(P.put(one, 'all', 'TABLE A', 'PULSE') === one.replace('GLASS', 'PULSE'), 'changing one line of a preset');
    check(P.put(one, 2, 'DECAY', 9) === one.replace('TUNE 3', 'TUNE 3\nset DECAY 9'), 'adding a line for a drum');
    check(P.put(one, 5, 'TUNE', 1) === one.replace('TUNE 3', 'TUNE 3\ndrum 5\nset TUNE 1'), 'adding a drum');
    check(P.put(one, 'all', 'DRIVE', 1) === one.replace('# why', '# why\nset DRIVE 1'), 'adding a line for all of them');
    check(P.put(P.put(one, 'touch', 'HOLD', 5), 'touch', 'HOLD', null) === one, 'and taking one out');
    check(P.word(one, 'name', 'B').startsWith('name B\nis KEYS'), 'renaming');
    for (const [was, now] of [['RHODES BARK', 'Rhodes Bark'], ['OFF THE GRID', 'Off the Grid'], ['A.RATE', 'A.Rate'], ['EQ LOW', 'EQ Low'], ['MID HZ', 'Mid Hz'], ['12-TET', '12-TET'], ['3RD', '3rd'], ['Pick a dial', 'Pick a dial'], ['crsnare.drm', 'crsnare.drm']]) check(globalThis.Names.shown(was) === now, `${was} shows as ${globalThis.Names.shown(was)}`);
    for (const f of fs.readdirSync(dir).filter((n) => n.endsWith('.preset'))) {
      const text = fs.readFileSync(path.join(dir, f), 'utf8'), all = P.split(text), id = P.from(text), file = id.includes('.') ? fs.readFileSync(path.join(root, 'modules', id), 'utf8') : '';
      check(P.join(all) === text, `${f} doesn't come back out as it went in`);
      for (const piece of all.list) {
        presets++;
        const {name} = P.read(piece), at = x.dev_dry(dry.length);
        new Float32Array(x.memory.buffer, at, dry.length).set(dry);
        const about = load(id, file, P.settings_only(piece).map((l) => '|' + piece.split('\n')[l.at] + '\n').join(''));
        check(!about.wrong, `${id} ${name}: ${about.wrong}`);
        if (about.wrong) continue;
        const w = P.wrong(piece, about.knobs, /^is /m.test(text));
        check(!w, `${id} ${name}: ${w}`);
        for (const l of P.read(piece).settings.filter((q) => q.part === 'all' && !(id === 'strike'))) { const k = about.knobs.find((q) => q.name === l.label); check(k.names ? k.names[k.value].toUpperCase() === l.value.toUpperCase() : Math.abs(k.value - l.value) <= Math.max(0.6, Math.abs(l.value) * 0.02), `${id} ${name}: ${l.label} is ${k.text}, and should be ${l.value}`); }
        const s = play(id === 'strike' ? -1 : 0, 0.8, 0.8, 2);
        let top = 0; for (const v of s) top = Math.max(top, Math.abs(v));
        check(top > 0.002 && s.every(Number.isFinite), `${id} ${name} makes no sound (${top.toFixed(4)})`);
      }
    }
  }
  const tines = fs.readFileSync(path.join(root, 'modules/tines.syn'), 'utf8');
  load('tines.syn', tines);
  const n = M.pitch(play(12, 0.8, 1, 1.5));
  near(M.noteOf(n), 12, 0.15, 'tines plays the note it was asked for');
  const a = M.measure(play(0, 0.8, 1, 2), 'synth', M.hzOf(0)), b = M.measure(play(0, 0.8, 1, 2), 'synth', M.hzOf(0));
  near(M.compare(a, b).total, 0, 0.3, 'tines against itself');
  console.log(bad ? `${bad} wrong` : `the harness measures right: ${files} sounds play, ${numbers} numbers found, ${presets} presets read`);
  process.exit(bad ? 1 : 0);
})();
