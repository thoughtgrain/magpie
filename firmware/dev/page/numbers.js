// The numbers in a synth file that aren't on a knob. Each one is found in its line, so it can be given a slider and
// put back in the same place. Nothing else about the file is touched, comments and spacing included.
(function (home) {
  'use strict';
  const NOT_SUMS = /^\s*(#|$|(name|about|by|voices|knob|choice|sample|set|from|later|picture|touch|second|lean)\b(?!\s*=))/i;
  const NUMBER = /(?<![\w.])(\d+\.?\d*|\.\d+)(?![\w.]|\s*[/]\s*\d+[a-z])/g;

  // [{line, code, about, numbers: [{at, end, text, value}]}], in the order they're in the file. at and end are places in the whole text.
  function find(text) {
    const out = [];
    let from = 0, about = [];
    text.split('\n').forEach((code, line) => {
      if (/^\s*#/.test(code)) about.push(code.replace(/^\s*#\s?/, ''));
      else if (!code.trim()) about = [];
      else if (!NOT_SUMS.test(code) && code.includes('=')) {
        const eq = code.indexOf('='), end = code.includes('#') ? code.indexOf('#') : code.length;
        const numbers = [...code.slice(0, end).matchAll(NUMBER)].filter((m) => m.index > eq)
          .map((m) => ({at: from + m.index, end: from + m.index + m[0].length, text: m[0], value: +m[0]}));
        if (numbers.length) out.push({line, from, code, name: code.slice(0, eq).trim(), about: about.join(' '), numbers});
        about = [];
      }
      from += code.length + 1;
    });
    return out;
  }

  // Four figures are enough to hear, and they keep the file readable.
  function tidy(v) {
    if (!Number.isFinite(v)) return '0';
    const s = String(+v.toPrecision(4));
    return s.includes('e') ? v.toFixed(8).replace(/0+$/, '').replace(/\.$/, '') : s;
  }

  // From a third of it to three times it. Nothing has no third, so it goes from 0 to 1.
  const range = (v) => (v === 0 ? [0, 1] : [v / 3, v * 3]);

  const put = (text, n, v) => text.slice(0, n.at) + tidy(Math.max(0, v)) + text.slice(n.end);  // a minus is the line's own, not the number's

  home.Numbers = {find, tidy, range, put};
})(typeof self !== 'undefined' ? self : globalThis);
