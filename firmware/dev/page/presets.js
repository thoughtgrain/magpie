// Reading and changing presets/*.preset. No page in here, so the checks use it too.
//
// A file is kept as pieces of its own text: everything before the first `name`, and then a piece for each preset. Changing
// one changes a line in its piece, so comments, blank lines and the order of everything else come out as they went in.
(function (home) {
  'use strict';
  const KINDS = ['BASS', 'LEAD', 'PAD', 'KEYS', 'PLUCK', 'MALLET', 'KIT', 'BREAK', 'TEXTURE', 'ODD'];
  const TOUCH = ['INTO', 'HOLD', 'TIME', 'HIT', 'PRESS', 'TAIL'];
  const WORDS = ['name', 'is', 'set', 'touch', 'drum', 'kit', 'second', 'join', 'lean', 'by', 'about', 'from'];

  function split(text) {
    const at = [...text.matchAll(/^name[ \t]/gim)].map((m) => m.index);
    return {head: text.slice(0, at[0] ?? text.length), list: at.map((a, i) => text.slice(a, at[i + 1] ?? text.length))};
  }
  const join = ({head, list}) => list.reduce((all, p) => (all && !all.endsWith('\n') ? all + '\n' : all) + p, head);
  const from = (text) => (/^from[ \t]+(\S+)/im.exec(text)?.[1] ?? '').toLowerCase();

  // Its lines: [{at, word, part, label, value}]. part is 'all', a drum from 1 to 8, or 'touch', 'second', 'join' or 'lean'.
  function lines(piece) {
    let part = 'all';
    return piece.split('\n').map((raw, at) => {
      const s = raw.replace(/#.*/, '').trim(), m = /^(\S+)\s*(.*)$/.exec(s);
      if (!m) return {at, word: '', part, label: '', value: ''};
      const word = m[1].toLowerCase(), rest = m[2];
      if (word === 'drum') part = +rest;
      if (word === 'kit') part = 'all';
      if (word === 'second') part = 'second';
      const cut = /^(.*\S)\s+(\S+)$/.exec(rest), pair = ['set', 'touch', 'join', 'lean'].includes(word);
      return {at, word, part: word === 'set' ? part : pair ? word : part, label: pair ? (cut?.[1] ?? '').toUpperCase() : '', value: pair ? (cut?.[2] ?? '') : rest};
    });
  }
  const read = (piece) => {
    const all = lines(piece), one = (w) => all.find((l) => l.word === w)?.value.toUpperCase() ?? '';
    return {name: one('name').slice(0, 20), kind: one('is'), second: one('second'), leans: all.some((l) => l.word === 'lean'), settings: all.filter((l) => l.label)};
  };
  const same = (part, label) => (l) => l.part === part && l.label === label;
  // The last one wins, as it does in MAGPIE. A drum that doesn't say has what's said for all of them.
  const get = (piece, part, label) => { const all = lines(piece); return (all.findLast(same(part, label)) ?? (typeof part === 'number' ? all.findLast(same('all', label)) : undefined))?.value; };
  const has = (piece, part, label) => lines(piece).some(same(part, label));

  // Sets one line, adding it where it belongs when it isn't there. null takes it out.
  function put(piece, part, label, value) {
    const rows = piece.split('\n'), all = lines(piece), was = all.findLast(same(part, label));
    if (was && value === null) { rows.splice(was.at, 1); return put(rows.join('\n'), part, label, null); }
    if (value === null) return piece;
    if (was) { rows[was.at] = rows[was.at].replace(/^(\s*\S+\s+.*?\s)\S+(\s*(?:#.*)?)$/, (_, a, b) => a + value + b); return rows.join('\n'); }
    const word = ['touch', 'join', 'lean'].includes(part) ? part : 'set', add = [`${word} ${label} ${value}`];
    let after = all.findLast((l) => l.part === part && l.label) ?? (typeof part === 'number' ? all.findLast((l) => l.word === 'drum' && l.part === part) : undefined);
    if (!after && part === 'all') after = all.findLast((l) => ['name', 'is', 'by', 'about'].includes(l.word));  // ahead of the drums
    if (!after) { after = all.findLast((l) => l.word); if (typeof part === 'number') add.unshift(`drum ${part}`); }
    rows.splice(after.at + 1, 0, ...add);
    return rows.join('\n');
  }
  // name and is, which have one line each
  function word(piece, which, value) {
    const rows = piece.split('\n'), was = lines(piece).find((l) => l.word === which);
    if (was) rows[was.at] = `${which} ${value}`; else rows.splice(1, 0, `${which} ${value}`);
    return rows.join('\n');
  }
  const settings_only = (piece) => lines(piece).filter((l) => l.word && !['name', 'from', 'by', 'about', 'is'].includes(l.word));

  // What's wrong with it, or ''. MAGPIE stops reading a file at the first bad line, so one would lose all the presets after it.
  function wrong(piece, knobs, kinds) {
    const {name, kind} = read(piece);
    if (!name) return 'It needs a name.';
    if (kinds && !KINDS.includes(kind)) return `It needs a kind: ${KINDS.join(', ').toLowerCase()}.`;
    for (const l of lines(piece)) {
      if (!l.word) continue;
      const here = `Line ${l.at + 1}`;
      if (!WORDS.includes(l.word) || l.word === 'from') return `${here} begins with “${l.word}”, which a preset doesn’t use.`;
      if (l.word === 'name' && l.at) return `${here} starts another preset.`;
      if (l.word === 'drum' && !(l.part >= 1 && l.part <= 8)) return `${here}: drum goes from 1 to 8.`;
      if (['set', 'touch', 'join', 'lean'].includes(l.word) && !l.label) return `${here} needs a name and a value, like set DECAY 900.`;
      if (l.word === 'touch' && !TOUCH.includes(l.label)) return `${here}: touch has ${TOUCH.join(', ')}.`;
      if (l.word !== 'set' || l.part === 'second' || !knobs) continue;
      const k = knobs.find((q) => q.name === l.label);
      if (!k) return `${here}: there’s no knob called ${l.label}.`;
      if (l.label === 'MODEL' && typeof l.part === 'number') continue;  // each drum has its own list, and files too
      if (k.names ? !k.names.some((n) => n.toUpperCase() === l.value.toUpperCase()) : !Number.isFinite(+l.value) || +l.value < k.lo - 1e-3 || +l.value > k.hi + 1e-3) return `${here}: ${l.label} can’t be ${l.value}.` + (k.names ? '' : ` It goes from ${k.lo} to ${k.hi}.`);
    }
    return '';
  }
  // Every setting that isn't the same in two of them: [{part, label, was, now}]
  function changes(a, b) {
    const key = (l) => `${l.part}|${l.label}`, of = (p) => new Map(read(p).settings.map((l) => [key(l), l])), x = of(a), y = of(b), out = [];
    for (const k of new Set([...x.keys(), ...y.keys()])) { const p = x.get(k), q = y.get(k); if (p?.value !== q?.value) out.push({part: (p ?? q).part, label: (p ?? q).label, was: p?.value ?? null, now: q?.value ?? null}); }
    return out;
  }
  home.Presets = {KINDS, TOUCH, split, join, from, lines, read, get, has, put, word, settings_only, wrong, changes};
})(typeof self !== 'undefined' ? self : globalThis);
