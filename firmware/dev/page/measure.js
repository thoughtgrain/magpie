// Measuring a sound, and comparing two. No page in here, so the worker and the tests use it too.
//
// A synth is compared by its overtones: how loud each multiple of the note is, at a few moments as the note goes on.
// A drum has no overtones to speak of, and what comes out of an effect depends on what went in, so those are
// compared by how loud each third of an octave is instead.
// Both are compared by how they fade too. The two are made equally loud first, so level doesn't count.
(function (home) {
  'use strict';
  const RATE = 44100, WINDOW = 8192, SIZE = 32768, HOP = 441;
  const MOMENTS = [0.05, 0.25, 0.6, 1.2, 2.4];     // seconds after the note begins
  const HITS = [0, 0.06, 0.2];                     // a drum is over sooner
  const TAILS = [0, 0.15, 0.4, 0.9, 1.8, 3.5];     // an effect goes on after the sound that went in
  const OVERTONES = 16, NEAR = 45;                 // dB below the loudest: quieter ones don't count

  const dB = (x) => 20 * Math.log10(Math.max(x, 1e-7));
  const mean = (a) => (a.length ? a.reduce((s, x) => s + x, 0) / a.length : 0);
  const hzOf = (note) => 130.8127826502993 * 2 ** (note / 12);  // 0 is C3, as in MAGPIE
  const noteOf = (hz) => 12 * Math.log2(hz / 130.8127826502993);
  const NAMES = ['C', 'C♯', 'D', 'D♯', 'E', 'F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B'];
  const nameOf = (note) => NAMES[((note % 12) + 12) % 12] + (3 + Math.floor(note / 12));

  // In place, and the length has to be a power of two.
  function fft(re, im) {
    const n = re.length;
    for (let i = 1, j = 0; i < n; i++) {
      let bit = n >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (let len = 2; len <= n; len <<= 1) {
      const w = -2 * Math.PI / len, half = len >> 1, cos = new Float64Array(half), sin = new Float64Array(half);
      for (let k = 0; k < half; k++) { cos[k] = Math.cos(w * k); sin[k] = Math.sin(w * k); }
      for (let i = 0; i < n; i += len)
        for (let k = 0; k < half; k++) {
          const a = i + k, b = a + half, x = re[b] * cos[k] - im[b] * sin[k], y = re[b] * sin[k] + im[b] * cos[k];
          re[b] = re[a] - x; im[b] = im[a] - y; re[a] += x; im[a] += y;
        }
    }
  }

  // How loud each pitch is around one moment: a level for every 1.35 Hz. A sine at full scale reads 1.
  function spectrum(x, from, window = WINDOW) {
    const re = new Float64Array(SIZE), im = new Float64Array(SIZE);
    let sum = 0;
    for (let i = 0; i < window; i++) {
      const w = 0.5 - 0.5 * Math.cos(2 * Math.PI * (i + 0.5) / window);
      re[i] = (x[from + i] || 0) * w; sum += w;
    }
    fft(re, im);
    const out = new Float64Array(SIZE / 2);
    for (let i = 0; i < out.length; i++) out[i] = 2 * Math.hypot(re[i], im[i]) / sum;
    return out;
  }

  // Where the sound begins: the first moment it's a twentieth as loud as it gets.
  function onset(x) {
    let top = 0;
    for (const v of x) top = Math.max(top, Math.abs(v));
    if (top < 1e-5) return 0;
    let i = 0;
    while (i < x.length && Math.abs(x[i]) < top * 0.05) i++;
    return Math.max(0, i - 44);
  }

  // The note's pitch, by how far along the wave has to slide before it matches itself. Null when nothing repeats.
  function pitch(x) {
    const n = 8192, from = Math.min(onset(x) + 4410, Math.max(0, x.length - n)), re = new Float64Array(n * 2), im = new Float64Array(n * 2);
    let m = 0;
    for (let i = 0; i < n; i++) m += (x[from + i] || 0) / n;
    for (let i = 0; i < n; i++) re[i] = (x[from + i] || 0) - m;
    const power = new Float64Array(n + 1);
    for (let i = 0; i < n; i++) power[i + 1] = power[i] + re[i] * re[i];
    if (power[n] < 1e-6) return null;
    fft(re, im);
    for (let i = 0; i < re.length; i++) { re[i] = re[i] * re[i] + im[i] * im[i]; im[i] = 0; }
    fft(re, im);
    const match = (lag) => 2 * (re[lag] / re.length) / (power[n - lag] + power[n] - power[lag] + 1e-12);
    let best = 0;
    const lo = 10, hi = 1700;  // 4,410 Hz down to 26
    let lag = lo;
    while (lag < hi && match(lag) > 0) lag++;  // off the first slope: a wave always matches itself where it stands
    const peaks = [];
    for (; lag < hi; lag++) if (match(lag) > match(lag - 1) && match(lag) >= match(lag + 1)) { peaks.push([lag, match(lag)]); best = Math.max(best, match(lag)); }
    if (best < 0.5) return null;
    const [at] = peaks.find(([, v]) => v > best * 0.93);  // the first good one: the later ones are octaves down
    const a = match(at - 1), b = match(at), c = match(at + 1);
    return RATE / (at + 0.5 * (a - c) / (a - 2 * b + c || 1));
  }

  // Each multiple of the note, in dB. It looks a little to each side, because strings and tines aren't quite in tune with themselves.
  function overtones(x, from, hz) {
    const window = Math.max(WINDOW, Math.min(SIZE, 2 ** Math.ceil(Math.log2(RATE / hz * 6))));  // six waves at least
    const s = spectrum(x, from, window), out = [];
    for (let n = 1; n <= OVERTONES; n++) {
      const at = hz * n * SIZE / RATE, wide = Math.min(hz * 0.3, Math.max(hz * n * 0.012, RATE / window)) * SIZE / RATE;
      let top = 0;
      if (at + wide < s.length) for (let i = Math.max(1, Math.round(at - wide)); i <= at + wide; i++) top = Math.max(top, s[i]);
      out.push(at + wide < s.length ? dB(top) : null);
    }
    return out;
  }

  const THIRDS = Array.from({length: 27}, (_, i) => 40 * 2 ** (i / 3));
  function thirds(x, from) {
    const s = spectrum(x, from, 4096);
    return THIRDS.map((hz) => {
      let sum = 0;
      for (let i = Math.max(1, Math.ceil(hz * 2 ** (-1 / 6) * SIZE / RATE)); i < Math.min(s.length, hz * 2 ** (1 / 6) * SIZE / RATE); i++) sum += s[i] * s[i];
      return dB(Math.sqrt(sum / 8));
    });
  }

  // How loud it is every hundredth of a second, in dB.
  function fade(x, from) {
    const out = [];
    for (let i = from; i + HOP <= x.length; i += HOP) {
      let s = 0;
      for (let k = i; k < i + HOP; k++) s += x[k] * x[k];
      out.push(dB(Math.sqrt(s / HOP)));
    }
    return out;
  }

  // The whole sound as a picture: how loud each pitch is, in dB, a column for each step in time and a row for each step in
  // pitch from low to high. bright is where the middle of the sound is in Hz, or null once it's too quiet to say.
  const LOW = 40, HIGH = 16000;
  function journey(x, from, seconds, cols = 240, rows = 72) {
    const n = 2048, re = new Float64Array(n), im = new Float64Array(n), out = new Float32Array(cols * rows), bright = [], loud = [];
    const bin = (r) => LOW * (HIGH / LOW) ** (r / rows) * n / RATE;
    for (let c = 0; c < cols; c++) {
      const mid = from + Math.round(c / cols * seconds * RATE);  // from here on, or the start would show before it happens
      for (let i = 0; i < n; i++) { re[i] = (x[mid + i] || 0) * (0.5 - 0.5 * Math.cos(2 * Math.PI * (i + 0.5) / n)); im[i] = 0; }
      fft(re, im);
      const level = (i) => 4 * Math.hypot(re[i], im[i]) / n;
      let sum = 0, by = 0, power = 0;
      for (let i = 2; i < n / 2; i++) { const v = level(i); sum += v; by += v * i; power += v * v; }
      bright.push(sum ? by / sum * RATE / n : 0); loud.push(dB(Math.sqrt(power)));
      for (let r = 0; r < rows; r++) {
        const a = bin(r), b = bin(r + 1);
        let top = 0;
        if (b - a < 1) { const i = Math.floor(a), f = a - i; top = level(i) * (1 - f) + level(i + 1) * f; }
        else for (let i = Math.ceil(a); i < b && i < n / 2; i++) top = Math.max(top, level(i));
        out[r * cols + c] = dB(top);
      }
    }
    const most = Math.max(...loud);
    return {cols, rows, seconds, levels: out, top: out.reduce((a, b) => Math.max(a, b), -200), bright: bright.map((v, i) => (loud[i] > most - 50 ? v : null)), loud: loud.map((v) => v - most)};
  }
  // How long until it's this far below its loudest, for good. Null if it never is.
  function gone(x, from, by) {
    const f = fade(x, from), top = Math.max(...f);
    let i = f.length;
    while (i > 0 && f[i - 1] < top - by) i--;
    return i === f.length ? null : i / 100;
  }

  // Everything about a sound that the comparison needs. what: 'synth', 'drum' or 'effect'.
  function measure(x, what, hz) {
    const start = onset(x), drum = what !== 'synth', left = (x.length - start) / RATE;
    const moments = ({synth: MOMENTS, drum: HITS, effect: TAILS}[what]).filter((t, i) => i === 0 || t + 0.1 < left);
    return {start, what, hz, moments, seconds: left, fade: fade(x, start),
      levels: moments.map((t) => (drum ? thirds(x, start + Math.round(t * RATE)) : overtones(x, start + Math.round(t * RATE), hz)))};
  }

  // Two of those. diff is how much louder ours is, in dB; null where the recording is too quiet for it to matter.
  // For a sound against itself before a change, own is true. One may be over long before the other, so then they're made
  // equally loud at each moment, moments where one is over are left out, and fades has the rest. loud is how much louder it begins.
  function compare(real, ours, own = false) {
    const most = (d) => (own ? Math.max(-NEAR, Math.min(NEAR, d)) : d);
    const loudest = Math.max(...real.levels[0].filter((v) => v !== null)), pairs = [], tops = ours.levels.map((r) => Math.max(...r.filter((q) => q !== null)));
    const levels = real.levels.map((row, t) => row.map((v, k) => {
      const o = ours.levels[t]?.[k];
      const top = Math.max(...row.filter((q) => q !== null));
      const counts = v !== null && o !== null && o !== undefined && v > top - NEAR && v > loudest - 70 && !(own && tops[t] < Math.max(...tops) - 60);
      if (counts) pairs.push(o - v);
      return {real: v, ours: o ?? null, counts};
    }));
    if (own) for (const row of levels) { const by = mean(row.filter((c) => c.counts).map((c) => c.ours - c.real)); for (const c of row) if (c.ours !== null) c.ours -= by; }
    if (own) pairs.splice(0, pairs.length, ...levels.flat().filter((c) => c.counts).map((c) => c.ours - c.real));
    const gain = mean(pairs), begins = (f) => Math.max(...f.slice(0, 10)), loud = begins(ours.fade) - begins(real.fade);  // ours is this much louder overall, so that much is taken off
    for (const row of levels) for (const c of row) { if (c.ours !== null) c.ours -= gain; c.diff = c.counts ? most(c.ours - c.real) : null; }
    const peak = Math.max(...real.fade), n = Math.min(real.fade.length, ours.fade.length), off = [];
    const lift = own ? loud : mean(real.fade.slice(0, 20).map((v, i) => (ours.fade[i] ?? v) - v));
    for (let i = 0; i < n; i++) if (real.fade[i] > peak - 50) off.push(Math.abs(most(ours.fade[i] - lift - real.fade[i])));
    const tone = mean(pairs.map((d) => Math.abs(most(d - gain)))), fades = mean(off);
    return {levels, gain, loud, lift, tone, fades, total: 0.7 * tone + 0.3 * fades, counted: pairs.length};
  }

  home.Measure = {RATE, MOMENTS, HITS, OVERTONES, THIRDS, dB, hzOf, noteOf, nameOf, onset, pitch, spectrum, overtones, measure, compare, journey, gone, LOW, HIGH};
})(typeof self !== 'undefined' ? self : globalThis);
