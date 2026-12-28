// A name for a number in the code, from what's around it: `tight = 1.45 - 0.9 * PCT("TENSION")` has "tight", where it
// starts, and "tight", for each TENSION. Two parts: what it's for, and what it does there. It's a guess, and a dial can
// be given a better one.
(function (home) {
  'use strict';
  const WORDS = {hz: 'pitch', f: 'pitch', y: 'output', s: 'sample', env: 'envelope', e: 'envelope', amp: 'loudness', fb: 'feedback', fc: 'cutoff', q: 'ring', t: 'time', et: 'time', dec: 'DECAY', tk: 'time', out: 'output', p: 'pressure', m: 'model',
    vel: 'how hard', hit: 'how hard', age: 'time', rng: 'noise', noise: 'noise', lfo: 'wobble', phase: 'wobble', phase_: 'wobble', snap: 'SNAP', tone: 'TONE', drv: 'drive', secs: 'delay', damp: 'damping', sum: 'mix', gain: 'gain', g: 'gain', st: 'semitones', cents: 'tuning', note: 'note', press: 'pressure', modv: 'FM depth', self: 'FM feedback', det: 'detune', pg: 'layer level', hits: 'how hard', len: 'length', sq: 'square', l: 'left', r: 'right'};
  // What each place in a call is for. {n} is a name from another place in it.
  const CALLS = {
    set_hz: ['cutoff'], lowpass: [null, 'lowpass cutoff', 'lowpass ring'], highpass: [null, 'highpass cutoff'], bandpass: [null, 'bandpass centre', 'bandpass ring'], svf: ['filter cutoff', 'filter ring'],
    envelope: ['attack, ms', 'decay, ms', 'sustain', 'release, ms'], sine: ['pitch'], saw: ['pitch'], square: ['pitch'], triangle: ['pitch'], osc: [null, 'pitch'], ms_samples: ['time, ms'], coef_ms: ['time, ms'], delay: [null, 'delay time'], smooth: [null, 'smoothing'], hold: [null, 'how often'],
  };
  const LIMITS = {max: 'at least', min: 'at most', clampf: [null, 'at least', 'at most'], clamp: [null, 'at least', 'at most'], limit: [null, 'at least', 'at most']};

  function word(s) {
    if (!s) return '';
    let m = /(?:PCT|V)\("([^"]+)"/.exec(s) || /\bv\((\w+?)_?\)/.exec(s) || /\bpct\((\w+?)_?\)/.exec(s) || /touch\[k(\w+)\]/.exec(s);
    if (m) return m[1].toUpperCase();
    s = s.replace(/^[\s(+\-*/!]+/, '').replace(/\[[^\]]*\]/g, '');
    m = /^(?:std::|[a-z]\w*(?:\.|->))*([a-zA-Z_]\w*)/.exec(s);
    if (!m) return '';
    const w = m[1].replace(/_$/, '');
    if (/^\s*\(/.test(s.slice(m[0].length)) || /^k[A-Z]/.test(w)) return '';  // a sum of its own, or a constant like the sample rate
    if (/^(static|float|double|const|auto|int|std|if|for|return|size|static_cast)$/.test(w)) return '';
    return WORDS[w] ?? w.replace(/_/g, ' ').replace(/([a-z])(\d)$/, '$1 $2');
  }
  // The calls a place is inside of, nearest first: [{name, arg, args}]. args are the texts of its places.
  function calls(code, at) {
    const out = [];
    let depth = 0, end = at;
    for (let i = at - 1; i >= 0; i--) {
      if (code[i] === ')' || code[i] === ']' || code[i] === '}') depth++;
      else if (code[i] === '(' || code[i] === '[' || code[i] === '{') {
        if (depth) { depth--; continue; }
        let d = 0, from = i + 1, arg = 0;
        const args = [];
        for (let k = i + 1; k <= code.length; k++) {
          const c = code[k];
          if (c === undefined || (d === 0 && /[)\]}]/.test(c))) { args.push([from, k]); break; }
          if (/[([{]/.test(c)) d++; else if (/[)\]}]/.test(c)) d--; else if (c === ',' && d === 0) { args.push([from, k]); from = k + 1; }
        }
        arg = args.findIndex(([a, b]) => at >= a && at < b);
        const name = code[i] === '(' ? (/([\w.:>\-[\]]+)$/.exec(code.slice(0, i))?.[1] ?? '') : '';
        out.push({name, arg, args: args.map(([a, b]) => code.slice(a, b).trim()), open: i});
        end = i;
      } else if (code[i] === ';' && !depth) break;
    }
    return out;
  }
  // What's being given a value here.
  function target(code, at) {
    let best = '', depth = 0;
    for (let i = at - 1; i >= 0; i--) {
      const c = code[i];
      if (/[)\]}]/.test(c)) depth++; else if (/[([{]/.test(c)) { if (depth) depth--; }
      else if (c === ';' && !depth) break;
      else if (c === '=' && !depth && !/[=!<>]/.test(code[i - 1]) && code[i + 1] !== '=') { best = /([\w.\->[\]]+)\s*[-+*/]?$/.exec(code.slice(0, i))?.[1] ?? ''; break; }
    }
    return best;
  }

  // code: the line. at: where the number starts in it, and long: how much of it is the number.
  function name(code, at, long) {
    const goes = word(target(code, at)), inside = calls(code, at), before = code.slice(0, at).trimEnd(), after = code.slice(at + long).trimStart(), op = before.slice(-1), next = after[0];
    const right = word(after.slice(1)), left = word(/([\w.:>\-]+(?:\([^()]*\)|\[[^\]]*\])*)\s*[-+*/^]$/.exec(before)?.[1]);
    let what = goes, how = '';
    const [c] = inside, call = c?.name.split(/[.:>]/).pop() ?? '', alone = c && c.args[c.arg]?.length <= long + 1;
    const holds = (k) => word(c.args[k]) || goes;
    if (c && (call === 'lerp' || call === 'mix') && c.arg < 2 && c.args.length === 3) how = `at ${c.arg ? 'full' : 'no'} ${word(c.args[2]) || 'travel'}`;
    else if (c && alone && LIMITS[call]) { const w = Array.isArray(LIMITS[call]) ? LIMITS[call][c.arg] : LIMITS[call]; if (w) { what = holds(call === 'max' || call === 'min' ? (c.arg ? 0 : 1) : 0) || what; how = w; } }
    else if (c && call === 'pow' && c.arg === 0 && alone) how = 'curve';
    if (!how) {
      if (op === '*' && left && next !== '*' && next !== '/') how = `with ${left}`;
      else if (next === '*' && right) how = `with ${right}`;
      else if (op === '/' && left) how = left === 'time' ? 'how long' : `${left} scale`;
      else if (next === '/' && right) how = `per ${right}`;
      else if (op === '^') how = 'curve';
      else if (next === '^') how = 'curve';
      else if (op === '<' || op === '>' || next === '<' || next === '>') how = 'switches at';
      else if (op === '?' || op === ':') how = op === '?' ? 'if so' : 'if not';
      else if (next === '+' || next === '-') how = 'starts at';
      else if ((op === '+' || op === '-') && (left || goes)) how = op === '+' ? 'plus' : 'minus';
    }
    // somewhere in a call that says what it's for: a filter's cutoff, an envelope's attack
    for (const q of inside) {
      const n = q.name.split(/[.:>]/).pop(), key = n === 'set' && /svf|filt/.test(q.name) ? 'svf' : n, w = CALLS[key]?.[q.arg];
      if (w) { what = w; break; }
      if (n === 'exp' && /-\s*t\w*\b|-\s*\w*t\b/.test(q.args[0])) { what = `${goes || 'sound'} fall`; if (/^with time/.test(how)) how = 'speed'; break; }
      if (n === 'softclip' || n === 'soft') { how ||= 'push'; }
    }
    if (!what) what = right || left || 'level';
    if (how === `with ${what}`) how = 'amount';
    return [what, how || (/,|cutoff|ring|centre|sustain/.test(what) ? '' : 'amount')];
  }
  // Turning cents into octaves, a percentage into a fraction, a turn into an angle: these aren't there to be tuned.
  function dull(code, at, long, value) {
    const before = code.slice(0, at).trimEnd(), after = code.slice(at + long).trimStart(), over = before.endsWith('/');
    return [6.283185, 1.570796, 3.141593, 44.1].some((v) => Math.abs(value - v) < 1e-4) || (over && (value === 100 || value === 1200 || value === 12 || value === 1000)) || (value === 0.01 && before.endsWith('*')) || (value === 0 && /^\s*[,)]/.test(after)) || (value === 0.001 && /^\^/.test(after));
  }
  // MAGPIE's names are all in capitals, for its small screen. On a page they're easier to read like this: RHODES BARK is
  // Rhodes Bark. Only what's shown goes through here. The files, and what's sent to the MPC, keep the capitals.
  const KEEP = new Set('EQ FM CZ CR BD SD HH PWM LFO DSP MPC SSH USB FX APX SOS HP LP BP ADSR ASR EDO TET WAV AIFF FLAC OGG'.split(' ')), OWN = {HZ: 'Hz'}, SMALL = new Set('THE OF AND TO FROM WITH FOR'.split(' '));
  const shown = (text) => text.replace(/(?<=\d)(ND|RD|TH|ST)\b/g, (w) => w.toLowerCase()).replace(/(?<![\w])[A-Z][A-Z'’]+(?![a-z_])/g, (w, at) => {
    if (KEEP.has(w)) return w;
    if (SMALL.has(w) && /[A-Z0-9,] $/.test(text.slice(0, at))) return w.toLowerCase();
    return OWN[w] ?? w[0] + w.slice(1).toLowerCase();
  });
  home.Names = {name, dull, shown};
})(typeof self !== 'undefined' ? self : globalThis);
